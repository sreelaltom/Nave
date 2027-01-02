// Sockets and HTTP message framing for the runtime operations. This C source
// follows operations.hpp, and heap.hpp explains how it serves both backends.
//
// All sockets are non-blocking. http_next waits for every connection of a server
// at once and returns one that holds a complete request, so that slow clients do
// not delay others. It answers malformed, oversized and overdue requests itself.
// Everything else about HTTP is written in Nave, in std/http.nave.
string network_source() {
    return R"NAVE(
#include <dlfcn.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
enum { N_WORKERS = 256, N_SOCKETS = 1024, N_HEAD_LIMIT = 32768, N_PART = 16384 };
enum { N_IDLE_TIME = 60000, N_REQUEST_TIME = 30000, N_DRAIN_TIME = 2000 };
// The program holds N_OPEN and N_READY. The other connections belong to a server.
enum { N_LISTENS = 1, N_OPEN, N_READY, N_READING, N_WRITING, N_DRAINING };
enum { N_CHUNKED = -1, N_TO_END = -2 };
typedef struct n_socket {
    int fd, state, server;
    int closing;            // Close after the response.
    int no_body, old;       // A HEAD request, and a request with HTTP/1.0.
    int asked;              // The client waits for a 100 response.
    long long id, deadline;
    n_bytes in, out;
    size_t gone;            // Bytes before the data of in that were used already.
    size_t sent;
    size_t scanned, head;   // Bytes searched for the end of the head, and its size.
    size_t body, raw;       // Decoded size of the body, and where the unused bytes start.
    long long length;       // Of the body, or one of the values above.
    void *tls;              // The encrypted connection, or NULL.
    void *context;          // What a listener encrypts its connections with, or NULL.
    n_bytes wire;           // Encrypted bytes of a server connection that were not sent yet.
    size_t wired;           // How many of them were sent.
} n_socket;

static long long n_now(n_ops *r) {
    struct timespec now;
    N_C(clock_gettime)(CLOCK_MONOTONIC, &now);
    return (long long)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}
// Move unused bytes back to the start of their memory.
static void n_settle(n_ops *r, n_socket *s) {
    if (!s->gone) return;
    s->in.data -= s->gone;
    s->in.capacity += s->gone;
    N_C(memmove)(s->in.data, s->in.data + s->gone, s->in.size);
    s->gone = 0;
}
// Ids are not repeated, so an old one cannot reach a newer connection.
static n_socket *n_new_socket(n_ops *r, int fd, int state) {
    for (int i = 0; i < N_SOCKETS; ++i) {
        if (r->sockets[i]) continue;
        n_socket *s = (n_socket *)N_C(malloc)(sizeof(n_socket));
        if (!s) { n_stop(r, "allocation failed"); return NULL; }
        for (size_t j = 0; j < sizeof(*s); ++j) ((char *)s)[j] = 0;
        s->fd = fd;
        s->state = state;
        s->id = ++r->socket_count * N_SOCKETS + i + 1;
        r->sockets[i] = s;
        if (i >= r->socket_top) r->socket_top = i + 1;
        return s;
    }
    N_C(close)(fd);
    r->error = "too many open connections";
    return NULL;
}
// The part of OpenSSL that clients and servers need. It reads and writes memory, and the
// sockets stay with the functions below, so that timeouts work as without it.
struct n_tls {
    void *context;
    char message[256];
    const void *(*TLS_client_method)(void);
    void *(*SSL_CTX_new)(const void *);
    void (*SSL_CTX_free)(void *);
    long (*SSL_CTX_ctrl)(void *, int, long, void *);
    void (*SSL_CTX_set_verify)(void *, int, void *);
    int (*SSL_CTX_set_default_verify_paths)(void *);
    void *(*SSL_new)(void *);
    void (*SSL_free)(void *);
    long (*SSL_ctrl)(void *, int, long, void *);
    int (*SSL_set1_host)(void *, const char *);
    void *(*SSL_get0_param)(void *);
    void (*SSL_set_bio)(void *, void *, void *);
    int (*SSL_connect)(void *);
    int (*SSL_read)(void *, void *, int);
    int (*SSL_write)(void *, const void *, int);
    int (*SSL_shutdown)(void *);
    int (*SSL_get_error)(const void *, int);
    void *(*SSL_get_rbio)(const void *);
    void *(*SSL_get_wbio)(const void *);
    long (*SSL_get_verify_result)(const void *);
    const void *(*BIO_s_mem)(void);
    void *(*BIO_new)(const void *);
    int (*BIO_free)(void *);
    int (*BIO_read)(void *, void *, int);
    int (*BIO_write)(void *, const void *, int);
    int (*X509_VERIFY_PARAM_set1_ip_asc)(void *, const char *);
    const char *(*X509_verify_cert_error_string)(long);
    void (*ERR_clear_error)(void);
    unsigned long (*ERR_peek_error)(void);
    const char *(*ERR_reason_error_string)(unsigned long);
    const void *(*TLS_server_method)(void);
    void (*SSL_set_accept_state)(void *);
    uint64_t (*SSL_CTX_set_options)(void *, uint64_t);
    int (*SSL_CTX_use_certificate)(void *, void *);
    int (*SSL_CTX_use_PrivateKey)(void *, void *);
    int (*SSL_CTX_check_private_key)(const void *);
    void *(*BIO_new_mem_buf)(const void *, int);
    void *(*PEM_read_bio_X509)(void *, void *, void *, void *);
    void *(*PEM_read_bio_PrivateKey)(void *, void *, void *, void *);
    void (*X509_free)(void *);
    void (*EVP_PKEY_free)(void *);
};
enum { N_TLS_VERIFY = 1, N_TLS_MODE = 33, N_TLS_NAME = 55, N_TLS_CHAIN = 89, N_TLS_OLDEST = 123, N_TLS_1_2 = 0x0303, N_TLS_NO_RENEGOTIATION = 1 << 30, N_TLS_RELEASE = 16 };
enum { N_TLS_WANT_READ = 2, N_TLS_ENDED = 6 };
static int n_tls_load(n_ops *r) {
    if (r->tls) return 1;
    void *library = N_C(dlopen)("libssl.so.3", RTLD_NOW | RTLD_LOCAL);
    if (!library) library = N_C(dlopen)("libssl.so.1.1", RTLD_NOW | RTLD_LOCAL);
    if (!library) { r->error = "the OpenSSL library libssl.so.3 is not installed"; return 0; }
    struct n_tls *t = (struct n_tls *)N_C(malloc)(sizeof(*t));
    if (!t) n_stop(r, "allocation failed");
    for (size_t i = 0; i < sizeof(*t); ++i) ((char *)t)[i] = 0;
#define N_FIND_TLS(name) { void *found = N_C(dlsym)(library, #name); \
        if (!found) { N_C(free)(t); r->error = "the OpenSSL library has no " #name; return 0; } \
        N_C(memcpy)(&t->name, &found, sizeof(found)); }
    N_FIND_TLS(TLS_client_method) N_FIND_TLS(SSL_CTX_new) N_FIND_TLS(SSL_CTX_free) N_FIND_TLS(SSL_CTX_ctrl) N_FIND_TLS(SSL_CTX_set_verify)
    N_FIND_TLS(SSL_CTX_set_default_verify_paths) N_FIND_TLS(SSL_new) N_FIND_TLS(SSL_free) N_FIND_TLS(SSL_ctrl) N_FIND_TLS(SSL_set1_host)
    N_FIND_TLS(SSL_get0_param) N_FIND_TLS(SSL_set_bio) N_FIND_TLS(SSL_connect) N_FIND_TLS(SSL_read) N_FIND_TLS(SSL_write) N_FIND_TLS(SSL_shutdown)
    N_FIND_TLS(SSL_get_error) N_FIND_TLS(SSL_get_rbio) N_FIND_TLS(SSL_get_wbio) N_FIND_TLS(SSL_get_verify_result) N_FIND_TLS(BIO_s_mem)
    N_FIND_TLS(BIO_new) N_FIND_TLS(BIO_free) N_FIND_TLS(BIO_read) N_FIND_TLS(BIO_write) N_FIND_TLS(X509_VERIFY_PARAM_set1_ip_asc)
    N_FIND_TLS(X509_verify_cert_error_string) N_FIND_TLS(ERR_clear_error) N_FIND_TLS(ERR_peek_error) N_FIND_TLS(ERR_reason_error_string)
    N_FIND_TLS(TLS_server_method) N_FIND_TLS(SSL_set_accept_state) N_FIND_TLS(SSL_CTX_set_options) N_FIND_TLS(SSL_CTX_use_certificate)
    N_FIND_TLS(SSL_CTX_use_PrivateKey) N_FIND_TLS(SSL_CTX_check_private_key) N_FIND_TLS(BIO_new_mem_buf) N_FIND_TLS(PEM_read_bio_X509)
    N_FIND_TLS(PEM_read_bio_PrivateKey) N_FIND_TLS(X509_free) N_FIND_TLS(EVP_PKEY_free)
    t->context = t->SSL_CTX_new(t->TLS_client_method());
    // Without all three, a connection could be read by others.
    if (!t->context || t->SSL_CTX_ctrl(t->context, N_TLS_OLDEST, N_TLS_1_2, NULL) != 1 || t->SSL_CTX_set_default_verify_paths(t->context) != 1) {
        if (t->context) t->SSL_CTX_free(t->context);
        N_C(free)(t);
        r->error = "the OpenSSL library could not be prepared";
        return 0;
    }
    t->SSL_CTX_set_verify(t->context, N_TLS_VERIFY, NULL);
    r->tls = t;
    return 1;
}
// Keep the reason for a failure, as the library gives no room for more text.
static int n_tls_failed(n_ops *r, void *tls) {
    struct n_tls *t = r->tls;
    long wrong = tls ? t->SSL_get_verify_result(tls) : 0;
    const char *reason = wrong ? t->X509_verify_cert_error_string(wrong) : t->ERR_reason_error_string(t->ERR_peek_error());
    const char *parts[2] = {wrong ? "the certificate was refused: " : "TLS failed: ", reason ? reason : "unknown reason"};
    size_t size = 0;
    for (int i = 0; i < 2; ++i)
        for (const char *p = parts[i]; *p && size + 1 < sizeof(t->message); ++p) t->message[size++] = *p;
    t->message[size] = 0;
    r->error = t->message;
    return 0;
}
static void n_end_socket(n_ops *r, int i) {
    n_socket *s = r->sockets[i];
    if (s->tls) {
        // Tell the other side that nothing is missing, if there is room to send it.
        char last[256];
        r->tls->ERR_clear_error();
        r->tls->SSL_shutdown(s->tls);
        int size = r->tls->BIO_read(r->tls->SSL_get_wbio(s->tls), last, sizeof(last));
        if (size > 0 && s->wired == s->wire.size) N_C(send)(s->fd, last, (size_t)size, MSG_NOSIGNAL);
        r->tls->SSL_free(s->tls);
    }
    if (s->context) r->tls->SSL_CTX_free(s->context);
    N_C(close)(s->fd);
    n_settle(r, s);
    N_C(free)(s->in.data);
    N_C(free)(s->out.data);
    N_C(free)(s->wire.data);
    N_C(free)(s);
    r->sockets[i] = NULL;
    while (r->socket_top && !r->sockets[r->socket_top - 1]) --r->socket_top;
}
static n_socket *n_socket_at(n_ops *r, long long id, int state) {
    r->error = NULL;
    if (!r->sockets) {
        r->sockets = (n_socket **)N_C(malloc)(N_SOCKETS * sizeof(n_socket *));
        if (!r->sockets) n_stop(r, "allocation failed");
        for (int i = 0; i < N_SOCKETS; ++i) r->sockets[i] = NULL;
    }
    n_socket *s = id > 0 ? r->sockets[(id - 1) % N_SOCKETS] : NULL;
    if (s && s->id == id && s->state == state) return s;
    if (id) r->error = "connection is not open";
    return NULL;
}
// Wait for an event until a deadline.
static int n_wait(n_ops *r, int fd, short events, long long deadline) {
    for (;;) {
        struct pollfd item = {fd, events, 0};
        long long left = deadline - n_now(r);
        int count = N_C(poll)(&item, 1, left < 0 ? 0 : left > INT_MAX ? INT_MAX : (int)left);
        if (count > 0) return 1;
        if (!count && left <= INT_MAX) { r->error = "timed out"; return 0; }
        if (count < 0 && N_ERRNO != EINTR) return n_failed(r);
    }
}
static int n_would_block(n_ops *r) { (void)r; int code = N_ERRNO; return code == EAGAIN || code == EWOULDBLOCK; }
static int n_push(n_ops *r, n_socket *s, const char *data, size_t size, long long deadline) {
    while (size) {
        ssize_t part = N_C(send)(s->fd, data, size, MSG_NOSIGNAL);
        if (part >= 0) { data += part; size -= (size_t)part; }
        else if (n_would_block(r)) { if (!n_wait(r, s->fd, POLLOUT, deadline)) return 0; }
        else if (N_ERRNO != EINTR) return n_failed(r);
    }
    return 1;
}
// Send what the library has encrypted.
static int n_tls_push(n_ops *r, n_socket *s, long long deadline) {
    char part[4096];
    void *from = r->tls->SSL_get_wbio(s->tls);
    for (;;) {
        int size = r->tls->BIO_read(from, part, sizeof(part));
        if (size <= 0) return 1;
        if (!n_push(r, s, part, (size_t)size, deadline)) return 0;
    }
}
// Give the library what has arrived: 1, -1 for an error or -2 when nothing has.
static int n_tls_pull(n_ops *r, n_socket *s) {
    char part[4096];
    ssize_t size;
    do size = N_C(recv)(s->fd, part, sizeof(part), 0); while (size < 0 && N_ERRNO == EINTR);
    if (size < 0) { if (n_would_block(r)) return -2; n_failed(r); return -1; }
    // Without a message about the end, something could be missing.
    if (!size) { r->error = "the connection was cut off"; return -1; }
    if (r->tls->BIO_write(r->tls->SSL_get_rbio(s->tls), part, (int)size) != size) n_stop(r, "allocation failed");
    return 1;
}
// Send what a server connection has encrypted, without waiting: 1 when all is sent, 0 when the
// other side must read first, and -1 for an error.
static int n_tls_move(n_ops *r, n_socket *s) {
    void *from = r->tls->SSL_get_wbio(s->tls);
    for (;;) {
        n_room(r, &s->wire, 4096);
        int size = r->tls->BIO_read(from, s->wire.data + s->wire.size, 4096);
        if (size <= 0) break;
        s->wire.size += (size_t)size;
    }
    while (s->wired < s->wire.size) {
        ssize_t part = N_C(send)(s->fd, s->wire.data + s->wired, s->wire.size - s->wired, MSG_NOSIGNAL);
        if (part > 0) { s->wired += (size_t)part; s->deadline = n_now(r) + N_REQUEST_TIME; }
        else if (part < 0 && n_would_block(r)) return 0;
        else if (!part || N_ERRNO != EINTR) { n_failed(r); return -1; }
    }
    s->wired = s->wire.size = 0;
    if (s->wire.capacity > 4 * N_PART) { N_C(free)(s->wire.data); s->wire.data = NULL; s->wire.capacity = 0; }
    return 1;
}
// The same for a server connection as n_tls_receive, which never waits. All that has arrived is read,
// as the system does not tell about bytes that the library already has.
static long long n_tls_take(n_ops *r, n_socket *s) {
    long long taken = 0;
    for (;;) {
        n_room(r, &s->in, N_PART);
        r->tls->ERR_clear_error();
        int size = r->tls->SSL_read(s->tls, s->in.data + s->in.size, N_PART);
        if (size > 0) { s->in.size += (size_t)size; taken += size; continue; }
        int code = r->tls->SSL_get_error(s->tls, size);
        if (code != N_TLS_ENDED && code != N_TLS_WANT_READ) n_tls_failed(r, s->tls);
        // This also sends the handshake, and the reason for a failure.
        if (n_tls_move(r, s) < 0) return -1;
        if (taken) return taken;
        if (code == N_TLS_ENDED) return 0;
        if (code != N_TLS_WANT_READ) return -1;
        int more = n_tls_pull(r, s);
        if (more < 0) return more;
    }
}
// Send bytes of a server connection without waiting, or keep them. Gives what n_tls_move gives.
static int n_tls_put(n_ops *r, n_socket *s, const char *data, size_t size) {
    while (size) {
        int part = size < N_PART ? (int)size : N_PART;
        r->tls->ERR_clear_error();
        if (r->tls->SSL_write(s->tls, data, part) != part) { n_tls_failed(r, s->tls); return -1; }
        data += part;
        size -= (size_t)part;
    }
    return n_tls_move(r, s);
}
static long long n_tls_receive(n_ops *r, n_socket *s) {
    for (;;) {
        r->tls->ERR_clear_error();
        int size = r->tls->SSL_read(s->tls, s->in.data + s->in.size, N_PART);
        if (size > 0) { s->in.size += (size_t)size; return size; }
        int code = r->tls->SSL_get_error(s->tls, size);
        if (code == N_TLS_ENDED) return 0;
        if (code != N_TLS_WANT_READ) { n_tls_failed(r, s->tls); return -1; }
        if (!n_tls_push(r, s, n_now(r) + N_REQUEST_TIME)) return -1;
        int more = n_tls_pull(r, s);
        if (more < 0) return more;
    }
}
// Connect or write, and wait for the other side when that is needed.
static int n_tls_run(n_ops *r, n_socket *s, const char *data, int size, long long deadline) {
    for (;;) {
        r->tls->ERR_clear_error();
        int done = data ? r->tls->SSL_write(s->tls, data, size) : r->tls->SSL_connect(s->tls);
        int code = done > 0 ? 0 : r->tls->SSL_get_error(s->tls, done);
        if (code && code != N_TLS_WANT_READ) n_tls_failed(r, s->tls);
        const char *error = code && code != N_TLS_WANT_READ ? r->error : NULL;
        // This also sends the reason for a failure to the other side.
        int sent = n_tls_push(r, s, deadline);
        if (error) { r->error = error; return 0; }
        if (!sent) return 0;
        if (!code) return 1;
        int more = n_tls_pull(r, s);
        if (more == -1 || (more == -2 && !n_wait(r, s->fd, POLLIN, deadline))) return 0;
    }
}
// Bytes received, 0 at the end, -1 for an error and -2 when nothing has arrived.
static long long n_receive(n_ops *r, n_socket *s) {
    n_settle(r, s);
    n_room(r, &s->in, N_PART);
    if (s->tls) return s->server ? n_tls_take(r, s) : n_tls_receive(r, s);
    ssize_t size;
    do size = N_C(recv)(s->fd, s->in.data + s->in.size, s->in.capacity - s->in.size, 0); while (size < 0 && N_ERRNO == EINTR);
    if (size < 0) { if (n_would_block(r)) return -2; n_failed(r); return -1; }
    s->in.size += (size_t)size;
    return size;
}
static void n_consume(n_ops *r, n_socket *s, size_t size) {
    // The rest is only moved before the next bytes arrive, so that many small parts cost little.
    s->in.data += size;
    s->in.size -= size;
    s->in.capacity -= size;
    s->gone += size;
    if (s->in.size) return;
    n_settle(r, s);
    if (s->in.capacity > 4 * N_PART) { N_C(free)(s->in.data); s->in.data = NULL; s->in.capacity = 0; }
}
static struct addrinfo *n_addresses(n_ops *r, const char *host, long long port, int passive) {
    struct addrinfo want, *found = NULL;
    for (size_t i = 0; i < sizeof(want); ++i) ((char *)&want)[i] = 0;
    want.ai_family = AF_UNSPEC;
    want.ai_socktype = SOCK_STREAM;
    want.ai_flags = (passive ? AI_PASSIVE : 0) | AI_NUMERICSERV;
    if (port < 0 || port > 65535) { r->error = "port must be 0 to 65535"; return NULL; }
    int code = N_C(getaddrinfo)(*host ? host : NULL, n_int_text(r, port), &want, &found);
    if (code) { r->error = code == EAI_SYSTEM ? N_C(strerror)(N_ERRNO) : N_C(gai_strerror)(code); return NULL; }
    return found;
}
static void n_option(n_ops *r, int fd, int level, int name) {
    int on = 1;
    (void)r;
    N_C(setsockopt)(fd, level, name, &on, sizeof(on));
}
N_OP(long long) n_op_net_listen(n_ops *r, const char *host, long long port) {
    n_socket_at(r, 0, 0);
    struct addrinfo *all = n_addresses(r, host, port, 1);
    if (!all) return 0;
    long long id = 0;
    for (struct addrinfo *a = all; a && !id; a = a->ai_next) {
        int fd = N_C(socket)(a->ai_family, a->ai_socktype | SOCK_NONBLOCK | SOCK_CLOEXEC, a->ai_protocol);
        if (fd < 0) { n_failed(r); continue; }
        n_option(r, fd, SOL_SOCKET, SO_REUSEADDR);
        if (N_C(bind)(fd, a->ai_addr, a->ai_addrlen) || N_C(listen)(fd, 1024)) { n_failed(r); N_C(close)(fd); continue; }
        n_socket *s = n_new_socket(r, fd, N_LISTENS);
        if (!s) break;
        id = s->id;
        r->error = NULL;
    }
    N_C(freeaddrinfo)(all);
    return id;
}
// The port of a listener, which the system chooses for port 0.
N_OP(long long) n_op_net_port(n_ops *r, long long id) {
    n_socket *s = n_socket_at(r, id, N_LISTENS);
    union { struct sockaddr any; struct sockaddr_in four; struct sockaddr_in6 six; struct sockaddr_storage space; } address;
    socklen_t size = sizeof(address);
    if (!s) return -1;
    if (N_C(getsockname)(s->fd, &address.any, &size)) return n_failed(r) - 1;
    const unsigned char *port = (const unsigned char *)(address.any.sa_family == AF_INET6 ? &address.six.sin6_port : &address.four.sin_port);
    return port[0] * 256 + port[1];
}
N_OP(long long) n_op_net_accept(n_ops *r, long long id, long long timeout) {
    n_socket *s = n_socket_at(r, id, N_LISTENS);
    long long deadline = n_now(r) + timeout;
    if (!s) return 0;
    for (;;) {
        if (!n_wait(r, s->fd, POLLIN, deadline)) return 0;
        int fd = N_C(accept4)(s->fd, NULL, NULL, SOCK_NONBLOCK | SOCK_CLOEXEC);
        if (fd < 0) {
            if (n_would_block(r) || N_ERRNO == EINTR || N_ERRNO == ECONNABORTED) continue;
            return n_failed(r);
        }
        n_option(r, fd, IPPROTO_TCP, TCP_NODELAY);
        n_socket *made = n_new_socket(r, fd, N_OPEN);
        return made ? made->id : 0;
    }
}
N_OP(long long) n_op_net_connect(n_ops *r, const char *host, long long port, long long timeout) {
    n_socket_at(r, 0, 0);
    struct addrinfo *all = n_addresses(r, host, port, 0);
    if (!all) return 0;
    long long id = 0, deadline = n_now(r) + timeout;
    for (struct addrinfo *a = all; a && !id; a = a->ai_next) {
        int fd = N_C(socket)(a->ai_family, a->ai_socktype | SOCK_NONBLOCK | SOCK_CLOEXEC, a->ai_protocol), code = 0;
        socklen_t size = sizeof(code);
        if (fd < 0) { n_failed(r); continue; }
        int ok = !N_C(connect)(fd, a->ai_addr, a->ai_addrlen);
        if (!ok && N_ERRNO == EINPROGRESS) {
            if (n_wait(r, fd, POLLOUT, deadline)) {
                N_C(getsockopt)(fd, SOL_SOCKET, SO_ERROR, &code, &size);
                if (code) r->error = N_C(strerror)(code);
                else ok = 1;
            }
        } else if (!ok) n_failed(r);
        if (!ok) { N_C(close)(fd); continue; }
        n_option(r, fd, IPPROTO_TCP, TCP_NODELAY);
        n_socket *s = n_new_socket(r, fd, N_OPEN);
        if (!s) break;
        id = s->id;
        r->error = NULL;
    }
    N_C(freeaddrinfo)(all);
    return id;
}
// The address of the other side, such as 127.0.0.1.
N_OP(const char *) n_op_net_peer(n_ops *r, long long id) {
    union { struct sockaddr any; struct sockaddr_storage space; } address;
    socklen_t size = sizeof(address);
    char host[NI_MAXHOST];
    n_socket *s = n_socket_at(r, id, N_OPEN);
    if (!s) s = n_socket_at(r, id, N_READY);
    if (!s) return "";
    if (N_C(getpeername)(s->fd, &address.any, &size)) { n_failed(r); return ""; }
    if (N_C(getnameinfo)(&address.any, size, host, sizeof(host), NULL, 0, NI_NUMERICHOST)) return "";
    return n_piece(r, host, N_C(strlen)(host));
}
// Wait until something arrives. 0 at the end or after an error.
static int n_more(n_ops *r, n_socket *s, long long deadline) {
    for (;;) {
        long long size = n_receive(r, s);
        if (size > 0) return 1;
        if (!size) { r->error = "end of input"; return 0; }
        if (size == -1 || !n_wait(r, s->fd, POLLIN, deadline)) return 0;
    }
}
// Up to limit bytes of whole characters.
N_OP(const char *) n_op_net_receive(n_ops *r, long long id, long long limit, long long timeout) {
    n_socket *s = n_socket_at(r, id, N_OPEN);
    long long deadline = n_now(r) + timeout;
    if (!s) return "";
    if (limit < 4) limit = 4;
    for (;;) {
        size_t size = 0;
        while (size < s->in.size) {
            const unsigned char *at = (const unsigned char *)s->in.data + size;
            size_t left = s->in.size - size, expected = *at < 0x80 ? 1 : *at < 0xe0 ? 2 : *at < 0xf0 ? 3 : 4;
            if (size + expected > (size_t)limit || left < expected) break;
            if (!n_sequence(at, left)) { r->error = *at ? "not valid UTF-8 text" : "contains a null byte"; return ""; }
            size += expected;
        }
        if (size) {
            const char *text = n_piece(r, s->in.data, size);
            n_consume(r, s, size);
            return text;
        }
        if (!n_more(r, s, deadline)) {
            if (s->in.size && r->error && r->error[0] == 'e') r->error = "not valid UTF-8 text";
            return "";
        }
    }
}
// Wait for a number of bytes that is known, as in protocols that state the size of each part.
static n_socket *n_whole(n_ops *r, long long id, long long size, long long timeout) {
    n_socket *s = n_socket_at(r, id, N_OPEN);
    if (s && size >= 0 && s->in.size >= (size_t)size) return s;
    long long deadline = n_now(r) + timeout;
    if (s && (size < 0 || size > 1ll << 30)) { r->error = "invalid size"; return NULL; }
    while (s && s->in.size < (size_t)size) if (!n_more(r, s, deadline)) return NULL;
    return s;
}
N_OP(const char *) n_op_net_take(n_ops *r, long long id, long long size, long long timeout) {
    n_socket *s = n_whole(r, id, size, timeout);
    if (!s || !size) return "";
    if (!n_valid(r, s->in.data, (size_t)size)) return "";
    const char *text = n_piece(r, s->in.data, (size_t)size);
    n_consume(r, s, (size_t)size);
    return text;
}
// A text that ends with a null byte, which is removed.
N_OP(const char *) n_op_net_take_zero(n_ops *r, long long id, long long timeout) {
    n_socket *s = n_socket_at(r, id, N_OPEN);
    long long deadline = -1;
    size_t size = 0;
    if (!s) return "";
    for (;; ++size) {
        if (size > 1048576) { r->error = "too long"; return ""; }
        if (size == s->in.size && deadline < 0) deadline = n_now(r) + timeout;
        if (size == s->in.size && !n_more(r, s, deadline)) return "";
        if (!s->in.data[size]) break;
    }
    const char *text = !size ? "" : n_valid(r, s->in.data, size) ? n_piece(r, s->in.data, size) : "";
    n_consume(r, s, size + 1);
    return text;
}
// A number of 1 to 7 bytes, the highest first, or the lowest first when size is negative. -1 for a failure.
N_OP(long long) n_op_net_take_int(n_ops *r, long long id, long long size, long long timeout) {
    long long count = size < 0 ? -size : size, value = 0;
    if (count < 1 || count > 7) { r->error = "invalid size"; return -1; }
    n_socket *s = n_whole(r, id, count, timeout);
    if (!s) return -1;
    for (long long i = 0; i < count; ++i) value = value << 8 | (unsigned char)s->in.data[size < 0 ? count - 1 - i : i];
    n_consume(r, s, (size_t)count);
    return value;
}
N_OP(const char *) n_op_net_receive_hex(n_ops *r, long long id, long long limit, long long timeout) {
    n_socket *s = n_socket_at(r, id, N_OPEN);
    if (!s || (!s->in.size && !n_more(r, s, n_now(r) + timeout))) return "";
    n_bytes part = {NULL, 0, 0};
    size_t size = s->in.size < (size_t)limit ? s->in.size : limit < 1 ? 1 : (size_t)limit;
    n_add(r, &part, s->in.data, size);
    n_consume(r, s, size);
    return n_hex(r, &part);
}
// A line of at most limit bytes without its line break.
N_OP(const char *) n_op_net_receive_line(n_ops *r, long long id, long long limit, long long timeout) {
    n_socket *s = n_socket_at(r, id, N_OPEN);
    long long deadline = n_now(r) + timeout;
    size_t at = 0;
    if (!s) return "";
    for (;;) {
        while (at < s->in.size && s->in.data[at] != '\n') ++at;
        int found = at < s->in.size;
        if ((long long)at > limit) { r->error = "line is too long"; return ""; }
        if (!found && n_more(r, s, deadline)) continue;
        if (!found && (!s->in.size || r->error[0] != 'e')) return "";
        size_t size = at && s->in.data[at - 1] == '\r' ? at - 1 : at;
        r->error = NULL;
        const char *line = n_valid(r, s->in.data, size) ? n_piece(r, s->in.data, size) : "";
        n_consume(r, s, at + (size_t)found);
        return line;
    }
}
static int n_send(n_ops *r, long long id, const char *data, size_t size, long long timeout) {
    n_socket *s = n_socket_at(r, id, N_OPEN);
    long long deadline = n_now(r) + timeout;
    if (!s) return 0;
    if (!s->tls) return n_push(r, s, data, size, deadline);
    while (size) {
        size_t part = size < N_PART ? size : N_PART;
        if (!n_tls_run(r, s, data, (int)part, deadline)) return 0;
        data += part;
        size -= part;
    }
    return 1;
}
// Encrypt a connection to a server, which must have a valid certificate for the host.
N_OP(int) n_op_net_secure(n_ops *r, long long id, const char *host, long long timeout) {
    n_socket *s = n_socket_at(r, id, N_OPEN);
    long long deadline = n_now(r) + timeout;
    if (!s) return 0;
    if (s->tls) { r->error = "the connection is encrypted already"; return 0; }
    // Anyone on the way could have sent this.
    if (s->in.size) { r->error = "data arrived before the connection was encrypted"; return 0; }
    // For the library, no name means any name, and a leading dot means any name below it.
    if (!*host || *host == '.') { r->error = "invalid host name"; return 0; }
    if (!n_tls_load(r)) return 0;
    struct n_tls *t = r->tls;
    t->ERR_clear_error();
    void *tls = t->SSL_new(t->context), *in = t->BIO_new(t->BIO_s_mem()), *out = t->BIO_new(t->BIO_s_mem());
    if (!tls || !in || !out) n_stop(r, "allocation failed");
    t->SSL_set_bio(tls, in, out);
    int number = t->X509_VERIFY_PARAM_set1_ip_asc(t->SSL_get0_param(tls), host) == 1;
    if (!number) {
        t->ERR_clear_error();
        if (t->SSL_set1_host(tls, host) != 1 || t->SSL_ctrl(tls, N_TLS_NAME, 0, (void *)host) != 1) {
            n_tls_failed(r, NULL);
            t->SSL_free(tls);
            return 0;
        }
    }
    s->tls = tls;
    return n_tls_run(r, s, NULL, 0, deadline);
}
// Encrypt the connections that a listener will accept. The certificate is that of the server, followed by
// those that lead to one that clients know, and both texts have the PEM form.
N_OP(int) n_op_http_secure(n_ops *r, long long id, const char *certificate, const char *key) {
    n_socket *s = n_socket_at(r, id, N_LISTENS);
    if (!s) return 0;
    if (s->context) { r->error = "the server is encrypted already"; return 0; }
    if (!n_tls_load(r)) return 0;
    struct n_tls *t = r->tls;
    t->ERR_clear_error();
    void *context = t->SSL_CTX_new(t->TLS_server_method());
    if (!context) return n_tls_failed(r, NULL);
    t->SSL_CTX_set_options(context, N_TLS_NO_RENEGOTIATION);
    t->SSL_CTX_ctrl(context, N_TLS_MODE, N_TLS_RELEASE, NULL);  // Idle connections keep no buffers.
    int ok = t->SSL_CTX_ctrl(context, N_TLS_OLDEST, N_TLS_1_2, NULL) == 1, count = 0;
    void *from = t->BIO_new_mem_buf(certificate, -1), *item;
    if (!from) n_stop(r, "allocation failed");
    // An empty password instead of NULL, so that the library does not ask for one.
    while (ok && (item = t->PEM_read_bio_X509(from, NULL, NULL, (void *)""))) {
        ok = count++ ? t->SSL_CTX_ctrl(context, N_TLS_CHAIN, 1, item) == 1 : t->SSL_CTX_use_certificate(context, item) == 1;
        t->X509_free(item);
    }
    t->BIO_free(from);
    if (ok && !count) { t->SSL_CTX_free(context); r->error = "the certificate is not a PEM certificate"; return 0; }
    if (ok) {
        t->ERR_clear_error();
        from = t->BIO_new_mem_buf(key, -1);
        if (!from) n_stop(r, "allocation failed");
        item = t->PEM_read_bio_PrivateKey(from, NULL, NULL, (void *)"");
        t->BIO_free(from);
        if (!item) { t->SSL_CTX_free(context); r->error = "the key is not a PEM private key without a password"; return 0; }
        ok = t->SSL_CTX_use_PrivateKey(context, item) == 1 && t->SSL_CTX_check_private_key(context) == 1;
        t->EVP_PKEY_free(item);
    }
    if (!ok) { n_tls_failed(r, NULL); t->SSL_CTX_free(context); return 0; }
    s->context = context;
    return 1;
}
// Start one worker, or give 0 for a failure. Only the worker returns with r->ready set.
static pid_t n_worker(n_ops *r, volatile char *ready) {
    pid_t parent = N_C(getpid)();
    *ready = 0;
    N_C(fflush)(NULL);
    pid_t made = N_C(fork)();
    if (made < 0) return n_failed(r);
    if (made) return made;
    // Workers end with the first process, also when it was killed.
    N_C(prctl)(PR_SET_PDEATHSIG, SIGTERM);
    if (N_C(getppid)() != parent) N_C(exit)(1);
    r->ready = ready;
    return 0;
}
static void n_pause(n_ops *r, long long milliseconds) {
    (void)r;
    struct timespec time = {milliseconds / 1000, milliseconds % 1000 * 1000000};
    N_C(nanosleep)(&time, NULL);
}
// Go on as several processes that share a listener. This returns in each of them. The first process only
// starts them, starts those again that fail, and ends when one of them ends by itself.
N_OP(int) n_op_http_workers(n_ops *r, long long id, long long count) {
    if (!n_socket_at(r, id, N_LISTENS)) return 0;
    if (!count) count = N_C(sysconf)(_SC_NPROCESSORS_ONLN);
    if (count < 1 || count > N_WORKERS) { r->error = "the number of workers is not from 0 to 256"; return 0; }
    if (r->ready) { r->error = "this is a worker already"; return 0; }
    // Connections and databases cannot be used by several processes.
    if (r->databases) { r->error = "open databases after starting workers"; return 0; }
    for (int i = 0; i < r->socket_top; ++i)
        if (r->sockets[i] && r->sockets[i]->state != N_LISTENS) { r->error = "open connections after starting workers"; return 0; }
    volatile char *ready = (volatile char *)N_C(mmap)(NULL, N_WORKERS, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if ((void *)ready == MAP_FAILED) return n_failed(r);
    // Connections wait in the system until their first bytes arrive, so that only a free worker takes them.
    n_option(r, n_socket_at(r, id, N_LISTENS)->fd, IPPROTO_TCP, TCP_DEFER_ACCEPT);
    pid_t workers[N_WORKERS] = {0}, ended = 0;
    int status = 0;
    // The first worker prepares everything alone, such as a new database. When it cannot, the program ends.
    workers[0] = n_worker(r, ready);
    if (!workers[0]) return r->ready != NULL;
    while (!*ready) {
        // It is left for the loop below when it had started.
        siginfo_t gone = {0};
        N_C(waitid)(P_PID, (id_t)workers[0], &gone, WEXITED | WNOHANG | WNOWAIT);
        if (gone.si_pid && !*ready) {
            N_C(waitpid)(workers[0], &status, 0);
            N_C(exit)(WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status));
        }
        n_pause(r, 1);
    }
    for (;;) {
        if (ended && WIFEXITED(status) && !WEXITSTATUS(status)) {
            for (int i = 0; i < count; ++i) if (workers[i]) N_C(kill)(workers[i], SIGTERM);
            for (int i = 0; i < count; ++i) if (workers[i]) N_C(waitpid)(workers[i], NULL, 0);
            N_C(exit)(0);
        }
        for (int i = 0; i < count; ++i) {
            if (workers[i]) continue;
            workers[i] = n_worker(r, ready + i);
            if (r->ready) return 1;
            if (!workers[i]) { n_pause(r, 1000); --i; }
        }
        do ended = N_C(waitpid)(-1, &status, 0); while (ended < 0 && N_ERRNO == EINTR);
        if (ended < 0) n_stop(r, "the workers are lost");
        for (int i = 0; i < count; ++i) {
            if (workers[i] != ended) continue;
            workers[i] = 0;
            if (WIFSIGNALED(status)) {
                char text[64];
                int size = N_C(snprintf)(text, sizeof(text), "nave: a worker was ended by signal %d\n", WTERMSIG(status));
                N_C(fwrite)(text, 1, (size_t)size, N_STREAM(stderr));
            }
            // One that failed before its first request would fail again at once.
            if (!ready[i]) { n_pause(r, 1000); ended = 0; }
        }
    }
}
N_OP(int) n_op_net_send(n_ops *r, long long id, const char *text, long long timeout) {
    return n_send(r, id, text, N_C(strlen)(text), timeout);
}
N_OP(int) n_op_net_send_hex(n_ops *r, long long id, const char *hex, long long timeout) {
    size_t size;
    const char *data = n_unhex(r, hex, &size);
    return n_send(r, id, data, size, timeout);
}
N_OP(int) n_op_net_close(n_ops *r, long long id) {
    n_socket *s = n_socket_at(r, id, N_OPEN);
    if (!s) s = n_socket_at(r, id, N_READY);
    if (!s) s = n_socket_at(r, id, N_LISTENS);
    if (!s) return 0;
    int i = (int)((id - 1) % N_SOCKETS);
    if (s->state == N_LISTENS)
        for (int j = r->socket_top; j-- > 0;)
            if (j < N_SOCKETS && r->sockets[j] && r->sockets[j]->state >= N_READY && r->sockets[j]->server == i + 1) n_end_socket(r, j);
    n_end_socket(r, i);
    return 1;
}

static int n_digit(char c) {
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}
static int n_name_character(char c) {
    if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) return 1;
    for (const char *p = "!#$%&'*+-.^_`|~"; *p; ++p) if (*p == c) return 1;
    return 0;
}
// Compare without regard to case. word has small letters.
static int n_same(const char *data, size_t size, const char *word) {
    for (; size && *word; ++data, ++word, --size) if ((*data >= 'A' && *data <= 'Z' ? *data + 32 : *data) != *word) return 0;
    return !size && !*word;
}
static int n_listed(const char *data, size_t size, const char *word) {
    size_t start = 0;
    for (size_t i = 0; i <= size; ++i) {
        if (i < size && data[i] != ',') continue;
        size_t from = start, to = i;
        while (from < to && (data[from] == ' ' || data[from] == '\t')) ++from;
        while (to > from && (data[to-1] == ' ' || data[to-1] == '\t')) --to;
        if (n_same(data + from, to - from, word)) return 1;
        start = i + 1;
    }
    return 0;
}
// Check the head of a message and find out how long its body is. Anything that
// other software could read differently is refused. Returns 0 or a status.
static int n_read_head(n_socket *s, int reply) {
    const char *d = s->in.data;
    size_t size = s->head - 2, at = 0;
    int hosts = 0, lengths = 0, encodings = 0, close = 0, keep = 0;
    for (size_t i = 0; i < size; ++i) {
        unsigned char c = (unsigned char)d[i];
        if (c == '\r' && d[i+1] == '\n') { ++i; continue; }
        if ((c < 32 && c != '\t') || c == 127) return 400;
    }
    while (d[at] != '\r') ++at;
    if (reply) {
        if (at < 12 || !n_same(d, 7, "http/1.") || n_digit(d[7]) < 0 || d[8] != ' ' || (at > 12 && d[12] != ' ')) return 400;
        for (int i = 9; i < 12; ++i) if (d[i] < '0' || d[i] > '9') return 400;
        s->old = d[7] == '0';
        if (d[9] == '1' || (d[9] == '2' && d[10] == '0' && d[11] == '4') || (d[9] == '3' && d[10] == '0' && d[11] == '4')) s->no_body = 1;
    } else {
        size_t a = 0, b;
        while (a < at && n_name_character(d[a])) ++a;
        if (!a || a == at || d[a] != ' ') return 400;
        for (b = a + 1; b < at && d[b] != ' '; ++b) if (d[b] == '\t') return 400;
        if (b == a + 1 || at - b != 9 || d[b+1] != 'H' || d[b+2] != 'T' || d[b+3] != 'T' || d[b+4] != 'P' || d[b+5] != '/' || d[b+7] != '.') return 400;
        if (d[b+6] != '1' || (d[b+8] != '0' && d[b+8] != '1')) return d[b+6] > '1' && d[b+6] <= '9' ? 505 : 400;
        s->old = d[b+8] == '0';
        s->no_body = a == 4 && d[0] == 'H' && d[1] == 'E' && d[2] == 'A' && d[3] == 'D';
    }
    s->length = reply ? N_TO_END : 0;
    for (at += 2; at < size;) {
        size_t name = at, from, to;
        while (n_name_character(d[at])) ++at;
        if (at == name || d[at] != ':') return 400;
        size_t count = at - name;
        from = ++at;
        while (d[at] != '\r') ++at;
        to = at;
        at += 2;
        while (from < to && (d[from] == ' ' || d[from] == '\t')) ++from;
        while (to > from && (d[to-1] == ' ' || d[to-1] == '\t')) --to;
        if (n_same(d + name, count, "host")) ++hosts;
        else if (n_same(d + name, count, "content-length")) {
            if (lengths++ || from == to || to - from > 18) return 400;
            s->length = 0;
            for (size_t i = from; i < to; ++i) {
                if (d[i] < '0' || d[i] > '9') return 400;
                s->length = s->length * 10 + (d[i] - '0');
            }
        } else if (n_same(d + name, count, "transfer-encoding")) {
            if (encodings++) return 400;
            if (!n_same(d + from, to - from, "chunked")) return 501;
        } else if (n_same(d + name, count, "connection")) {
            close |= n_listed(d + from, to - from, "close");
            keep |= n_listed(d + from, to - from, "keep-alive");
        } else if (!reply && n_same(d + name, count, "expect")) {
            if (!n_same(d + from, to - from, "100-continue")) return 417;
            s->asked = !s->old;
        }
    }
    if (encodings) {
        if (lengths || s->old) return 400;
        s->length = N_CHUNKED;
    }
    if (!reply && (hosts > 1 || (!hosts && !s->old))) return 400;
    s->closing = close || (s->old && !keep);
    if (reply && s->no_body) s->length = 0;
    return 0;
}
// Look for a complete message. 1 when there is one, 0 to wait for more, and
// otherwise the status that describes the problem. reply is 2 for HEAD requests.
static int n_frame(n_ops *r, n_socket *s, long long limit, int reply, int ended) {
    if (!s->head) {
        size_t blank = 0;
        while (!s->scanned && blank + 1 < s->in.size && s->in.data[blank] == '\r' && s->in.data[blank+1] == '\n') blank += 2;
        if (blank) n_consume(r, s, blank);
        size_t i = s->scanned;
        while (i + 3 < s->in.size && !(s->in.data[i] == '\r' && s->in.data[i+1] == '\n' && s->in.data[i+2] == '\r' && s->in.data[i+3] == '\n')) {
            ++i;
        }
        // A line feed alone is refused at once, as the end may never come.
        for (size_t j = s->scanned; j < i + 3 && j < s->in.size; ++j) if (s->in.data[j] == '\n' && (!j || s->in.data[j-1] != '\r')) return 400;
        if (i > N_HEAD_LIMIT) return 431;
        s->scanned = i;
        if (i + 3 >= s->in.size) return 0;
        s->head = i + 4;
        s->no_body = reply == 2;
        int status = n_read_head(s, reply);
        if (status) return status;
        if (s->length > limit) return 413;
        s->raw = s->head;
    }
    if (s->length >= 0) {
        if (s->in.size - s->head < (size_t)s->length) return 0;
        s->body = (size_t)s->length;
        s->raw = s->head + s->body;
        return 1;
    }
    if (s->length == N_TO_END) {
        if ((long long)(s->in.size - s->head) > limit) return 413;
        if (!ended) return 0;
        s->body = s->in.size - s->head;
        s->raw = s->in.size;
        s->closing = 1;
        return 1;
    }
    // Chunks are moved together as they arrive.
    int result = 0;
    size_t at = s->raw;
    char *d = s->in.data;
    for (;;) {
        size_t end = at, size = 0, digits = 0;
        while (end + 1 < s->in.size && d[end] != '\r' && d[end] != '\n' && end - at < 1024) ++end;
        if (end - at >= 1024) { result = 400; break; }
        if (end + 1 >= s->in.size) break;
        if (d[end] != '\r' || d[end+1] != '\n') { result = 400; break; }
        while (at + digits < end && n_digit(d[at + digits]) >= 0 && digits < 15) size = size * 16 + (size_t)n_digit(d[at + digits++]);
        if (!digits || (at + digits < end && d[at + digits] != ';')) { result = 400; break; }
        end += 2;
        if (!size) {
            // Fields after the last chunk are ignored.
            size_t line = end;
            for (;;) {
                size_t stop = line;
                while (stop + 1 < s->in.size && d[stop] != '\r' && d[stop] != '\n') ++stop;
                if (stop - end > 8192) { result = 431; break; }
                if (stop + 1 >= s->in.size) break;
                if (d[stop] != '\r' || d[stop+1] != '\n') { result = 400; break; }
                if (stop == line) { at = stop + 2; result = 1; break; }
                line = stop + 2;
            }
            break;
        }
        if ((long long)(s->body + size) > limit) { result = 413; break; }
        if (s->in.size < end + size + 2) break;
        if (d[end + size] != '\r' || d[end + size + 1] != '\n') { result = 400; break; }
        N_C(memmove)(d + s->head + s->body, d + end, size);
        s->body += size;
        at = end + size + 2;
    }
    size_t place = s->head + s->body;
    if (at > place) {
        N_C(memmove)(d + place, d + at, s->in.size - at);
        s->in.size -= at - place;
    }
    s->raw = place;
    return result;
}
static void n_reset(n_ops *r, n_socket *s) {
    n_consume(r, s, s->raw);
    s->scanned = s->head = s->body = s->raw = 0;
    s->length = s->asked = 0;
    s->state = N_READING;
    s->deadline = n_now(r) + (s->in.size ? N_REQUEST_TIME : N_IDLE_TIME);
}
// Send what can be sent now. Returns 0 if the connection was closed.
static int n_flush(n_ops *r, int i) {
    n_socket *s = r->sockets[i];
    if (s->tls) {
        int done = n_tls_put(r, s, s->out.data, s->out.size);
        s->out.size = 0;
        if (done > 0 && s->closing) {
            r->tls->ERR_clear_error();
            r->tls->SSL_shutdown(s->tls);
            done = n_tls_move(r, s);
        }
        if (!done) return 1;
        if (done < 0) { n_end_socket(r, i); return 0; }
    }
    while (s->sent < s->out.size) {
        ssize_t part = N_C(send)(s->fd, s->out.data + s->sent, s->out.size - s->sent, MSG_NOSIGNAL);
        if (part > 0) { s->sent += (size_t)part; s->deadline = n_now(r) + N_REQUEST_TIME; }
        else if (part < 0 && n_would_block(r)) return 1;
        else if (!part || N_ERRNO != EINTR) { n_failed(r); n_end_socket(r, i); return 0; }
    }
    s->sent = s->out.size = 0;
    if (s->out.capacity > 4 * N_PART) { N_C(free)(s->out.data); s->out.data = NULL; s->out.capacity = 0; }
    if (!s->closing) { n_reset(r, s); return 1; }
    // Closing with unread input would make the system discard the response.
    N_C(shutdown)(s->fd, SHUT_WR);
    s->state = N_DRAINING;
    s->deadline = n_now(r) + N_DRAIN_TIME;
    return 1;
}
static void n_add_text(n_ops *r, n_bytes *b, const char *text) { n_add(r, b, text, N_C(strlen)(text)); }
// head ends with a line break, and the lines about length and connection follow.
static int n_answer(n_ops *r, int i, const char *head, const char *body) {
    n_socket *s = r->sockets[i];
    size_t size = N_C(strlen)(body);
    int bare = head[9] == '1' || (head[9] == '2' && head[11] == '4' && head[10] == '0') || (head[9] == '3' && head[10] == '0' && head[11] == '4');
    n_add_text(r, &s->out, head);
    if (!bare) {
        n_add_text(r, &s->out, "Content-Length: ");
        n_add_text(r, &s->out, n_int_text(r, (long long)size));
        n_add_text(r, &s->out, "\r\n");
    }
    n_add_text(r, &s->out, s->closing ? "Connection: close\r\n\r\n" : s->old ? "Connection: keep-alive\r\n\r\n" : "\r\n");
    if (!bare && !s->no_body) n_add(r, &s->out, body, size);
    s->state = N_WRITING;
    s->deadline = n_now(r) + N_REQUEST_TIME;
    return n_flush(r, i);
}
static void n_refuse(n_ops *r, int i, int status) {
    const char *text = status == 408 ? "408 Request Timeout" : status == 413 ? "413 Content Too Large" : status == 417 ? "417 Expectation Failed" :
        status == 431 ? "431 Request Header Fields Too Large" : status == 501 ? "501 Not Implemented" :
        status == 505 ? "505 HTTP Version Not Supported" : "400 Bad Request";
    r->sockets[i]->closing = 1;
    const char *head = n_concat(r, n_concat(r, "HTTP/1.1 ", text), "\r\nContent-Type: text/plain; charset=utf-8\r\n");
    n_answer(r, i, head, n_concat(r, text + 4, "\n"));
}
// Look at new input of a server connection. Returns 1 if a request is complete.
static int n_advance(n_ops *r, int i, long long limit) {
    n_socket *s = r->sockets[i];
    int status = s->in.size ? n_frame(r, s, limit, 0, 0) : 0;
    if (status == 1 && (!n_valid(r, s->in.data, s->head) || !n_valid(r, s->in.data + s->head, s->body))) status = 400;
    if (status > 1) n_refuse(r, i, status);
    if (status == 1) s->state = N_READY;
    if (!status && s->head && s->asked) {
        s->asked = 0;
        const char *go = "HTTP/1.1 100 Continue\r\n\r\n";
        if (s->tls) n_tls_put(r, s, go, 25);
        else N_C(send)(s->fd, go, 25, MSG_NOSIGNAL);
    }
    return status == 1;
}
// Close the connection that has been idle longest, to make room.
static int n_evict(n_ops *r) {
    int oldest = -1;
    for (int i = 0; i < r->socket_top; ++i) {
        n_socket *s = r->sockets[i];
        if (s && ((s->state == N_READING && !s->in.size) || s->state == N_DRAINING) &&
            (oldest < 0 || s->deadline < r->sockets[oldest]->deadline)) oldest = i;
    }
    if (oldest >= 0) n_end_socket(r, oldest);
    return oldest >= 0;
}
// Make the encrypted side of a new server connection. The handshake runs while it is read.
static void n_tls_start(n_ops *r, n_socket *s, void *context) {
    struct n_tls *t = r->tls;
    t->ERR_clear_error();
    void *tls = t->SSL_new(context), *in = t->BIO_new(t->BIO_s_mem()), *out = t->BIO_new(t->BIO_s_mem());
    if (!tls || !in || !out) n_stop(r, "allocation failed");
    t->SSL_set_bio(tls, in, out);
    t->SSL_set_accept_state(tls);
    s->tls = tls;
}
static void n_accept_all(n_ops *r, int server) {
    n_socket *listener = r->sockets[server];
    // A worker takes one at a time, which leaves the others to workers that are free.
    for (int count = r->ready ? 63 : 0; count < 64; ++count) {
        int fd = N_C(accept4)(listener->fd, NULL, NULL, SOCK_NONBLOCK | SOCK_CLOEXEC);
        if (fd < 0) {
            int code = N_ERRNO;
            if (code == EINTR || code == ECONNABORTED) continue;
            // Out of descriptors or memory. Try again soon instead of at once.
            if (!n_would_block(r) && !n_evict(r)) listener->deadline = n_now(r) + 100;
            return;
        }
        n_option(r, fd, IPPROTO_TCP, TCP_NODELAY);
        if (r->socket_top == N_SOCKETS) {
            int full = 1;
            for (int i = 0; i < N_SOCKETS && full; ++i) full = r->sockets[i] != NULL;
            if (full && !n_evict(r)) { N_C(close)(fd); return; }
        }
        n_socket *s = n_new_socket(r, fd, N_READING);
        if (!s) return;
        s->server = server + 1;
        s->deadline = n_now(r) + N_IDLE_TIME;
        if (listener->context) n_tls_start(r, s, listener->context);
    }
}
// Serve the connections of a listener until one holds a complete request.
N_OP(long long) n_op_http_next(n_ops *r, long long id, long long limit) {
    struct pollfd items[N_SOCKETS];
    short places[N_SOCKETS];
    n_socket *listener = n_socket_at(r, id, N_LISTENS);
    int server = (int)((id - 1) % N_SOCKETS);
    if (!listener) return 0;
    if (r->ready) *r->ready = 1;
    int taken = 0;           // A worker reads a new connection before it takes another.
    for (;;) {
        // Start after the connection that was served last, so that each gets its turn.
        int top = r->socket_top, count = 0;
        for (int j = 1; j <= top; ++j) {
            int i = (r->turn + j) % top;
            n_socket *s = r->sockets[i];
            if (s && s->server == server + 1 && s->state == N_READING && s->in.size && n_advance(r, i, limit)) {
                r->turn = i;
                r->error = NULL;
                return s->id;
            }
        }
        long long now = n_now(r), deadline = now + N_IDLE_TIME;
        for (int i = 0; i < r->socket_top; ++i) {
            n_socket *s = r->sockets[i];
            short events = POLLIN;
            if (!s || (i != server && (s->server != server + 1 || s->state == N_READY))) continue;
            if (i == server) {
                if (s->deadline > now) { if (s->deadline < deadline) deadline = s->deadline; continue; }
            } else {
                if (s->deadline < deadline) deadline = s->deadline;
                if (s->state == N_WRITING) events = POLLOUT;
                else if (s->wired < s->wire.size) events |= POLLOUT;
            }
            items[count].fd = s->fd;
            items[count].events = events;
            items[count].revents = 0;
            places[count++] = (short)i;
        }
        int found = N_C(poll)(items, (nfds_t)count, deadline > now ? (int)(deadline - now) : 0);
        if (found < 0 && N_ERRNO != EINTR) return n_failed(r);
        now = n_now(r);
        for (int k = 0; k < count; ++k) {
            int i = places[k];
            n_socket *s = r->sockets[i];
            if (!s || s->fd != items[k].fd) continue;
            if (i == server) {
                if (found <= 0 || !items[k].revents) continue;
                taken = r->ready && !(taken && found > 1);
                if (taken || !r->ready) n_accept_all(r, server);
                continue;
            }
            if (found > 0 && items[k].revents) {
                if (s->state == N_WRITING) { n_flush(r, i); continue; }
                if (items[k].revents & POLLOUT && s->wired < s->wire.size && n_tls_move(r, s) < 0) { n_end_socket(r, i); continue; }
                int fresh = !s->in.size;
                long long size = n_receive(r, s);
                if (!size || size == -1) { n_end_socket(r, i); continue; }
                if (s->state == N_DRAINING) s->in.size = 0;
                else if (size > 0 && fresh) s->deadline = now + N_REQUEST_TIME;
            }
            if (s->deadline > now) continue;
            if (s->state == N_READING && s->in.size && !n_advance(r, i, limit)) {
                if (r->sockets[i] == s && s->state == N_READING) n_refuse(r, i, 408);
            } else if (s->state != N_READY) n_end_socket(r, i);
        }
    }
}
// Answer a request. A connection that is gone is not an error of the program.
N_OP(int) n_op_http_respond(n_ops *r, long long id, const char *head, const char *body) {
    n_socket *s = n_socket_at(r, id, N_READY);
    return s && s->server && n_answer(r, (int)((id - 1) % N_SOCKETS), head, body);
}
// Wait for a response on a connection to a server.
N_OP(int) n_op_http_receive(n_ops *r, long long id, int headless, long long limit, long long timeout) {
    n_socket *s = n_socket_at(r, id, N_OPEN);
    long long deadline = n_now(r) + timeout;
    int ended = 0;
    if (!s) return 0;
    for (;;) {
        int status = n_frame(r, s, limit, headless ? 2 : 1, ended);
        if (status == 1 && s->in.data[9] == '1' && s->in.data[10] == '0') {
            n_consume(r, s, s->raw);
            s->scanned = s->head = s->body = s->raw = 0;
            continue;
        }
        if (status == 1) {
            if (!n_valid(r, s->in.data, s->head) || !n_valid(r, s->in.data + s->head, s->body)) return 0;
            s->state = N_READY;
            r->error = NULL;
            return 1;
        }
        if (status) { r->error = status == 413 ? "response is too large" : "response is not valid HTTP"; return 0; }
        if (ended) { r->error = "connection ended before the response was complete"; return 0; }
        if (!n_more(r, s, deadline)) {
            if (r->error[0] != 'e') return 0;
            ended = 1;
        }
    }
}
// The first line, and then name:value for each field. Names get small letters
// and values lose the spaces around them.
N_OP(const char *) n_op_http_head(n_ops *r, long long id) {
    n_socket *s = n_socket_at(r, id, N_READY);
    if (!s) return "";
    const char *d = s->in.data;
    size_t at = 0, end = s->head - 4, size = 0;
    char *text = n_keep(r, s->head);
    while (at < end && d[at] != '\r') text[size++] = d[at++];
    while (at < end) {
        text[size++] = '\n';
        for (at += 2; d[at] != ':'; ++at) text[size++] = d[at] >= 'A' && d[at] <= 'Z' ? (char)(d[at] + 32) : d[at];
        text[size++] = d[at++];
        while (at < end && (d[at] == ' ' || d[at] == '\t')) ++at;
        size_t start = size;
        while (at < end && d[at] != '\r') text[size++] = d[at++];
        while (size > start && (text[size-1] == ' ' || text[size-1] == '\t')) --size;
    }
    text[size] = 0;
    return text;
}
N_OP(const char *) n_op_http_body(n_ops *r, long long id) {
    n_socket *s = n_socket_at(r, id, N_READY);
    return s ? n_piece(r, s->in.data + s->head, s->body) : "";
}
)NAVE";
}
