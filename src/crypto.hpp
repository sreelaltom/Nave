// Hashes, passwords and random values for the runtime operations. This C source
// follows network.hpp, and heap.hpp explains how it serves both backends.
//
// The calculations come from OpenSSL, which is loaded when a program first needs
// them. Bytes are hexadecimal digits, as texts cannot hold them. A program cannot
// go on without the library, because a wrong hash would be worse than none.
string crypto_source() {
    return R"NAVE(
#include <sys/random.h>
struct n_crypto {
    const void *(*EVP_get_digestbyname)(const char *);
    int (*EVP_Digest)(const void *, size_t, unsigned char *, unsigned *, const void *, void *);
    unsigned char *(*HMAC)(const void *, const void *, int, const unsigned char *, size_t, unsigned char *, unsigned *);
    int (*PKCS5_PBKDF2_HMAC)(const char *, int, const unsigned char *, int, int, const void *, int, unsigned char *);
    int (*EVP_PBE_scrypt)(const char *, size_t, const unsigned char *, size_t, uint64_t, uint64_t, uint64_t, uint64_t, unsigned char *, size_t);
};
static struct n_crypto *n_crypto_load(n_ops *r) {
    if (r->crypto) return r->crypto;
    void *library = N_C(dlopen)("libcrypto.so.3", RTLD_NOW | RTLD_LOCAL);
    if (!library) library = N_C(dlopen)("libcrypto.so.1.1", RTLD_NOW | RTLD_LOCAL);
    if (!library) n_stop(r, "the OpenSSL library libcrypto.so.3 is not installed");
    struct n_crypto *c = (struct n_crypto *)N_C(malloc)(sizeof(*c));
    if (!c) n_stop(r, "allocation failed");
#define N_FIND_CRYPTO(name) { void *found = N_C(dlsym)(library, #name); \
        if (!found) n_stop(r, "the OpenSSL library has no " #name); \
        N_C(memcpy)(&c->name, &found, sizeof(found)); }
    N_FIND_CRYPTO(EVP_get_digestbyname) N_FIND_CRYPTO(EVP_Digest) N_FIND_CRYPTO(HMAC) N_FIND_CRYPTO(PKCS5_PBKDF2_HMAC) N_FIND_CRYPTO(EVP_PBE_scrypt)
    return r->crypto = c;
}
// The bytes of hexadecimal digits, or NULL and an error.
static const unsigned char *n_take_hex(n_ops *r, const char *hex, size_t *size) {
    size_t i = 0;
    r->error = NULL;
    while ((hex[i] >= '0' && hex[i] <= '9') || (hex[i] >= 'a' && hex[i] <= 'f')) ++i;
    if (hex[i] || i % 2) { r->error = "invalid hexadecimal digits"; return NULL; }
    return (const unsigned char *)n_unhex(r, hex, size);
}
static const char *n_give_hex(n_ops *r, const unsigned char *data, size_t size) {
    n_bytes b = {NULL, 0, 0};
    n_add(r, &b, (const char *)data, size);
    return n_hex(r, &b);
}
static const void *n_digest(n_ops *r, const char *name) {
    const void *digest = n_crypto_load(r)->EVP_get_digestbyname(name);
    if (!digest) r->error = "unknown hash";
    return digest;
}
N_OP(const char *) n_op_crypto_random(n_ops *r, long long count) {
    unsigned char data[256];
    if (count < 1 || count > 256) { r->error = "the number of random bytes is not from 1 to 256"; return ""; }
    for (size_t have = 0; have < (size_t)count;) {
        ssize_t part = N_C(getrandom)(data + have, (size_t)count - have, 0);
        if (part > 0) have += (size_t)part;
        else if (N_ERRNO != EINTR) n_stop(r, "the system gives no random bytes");
    }
    return n_give_hex(r, data, (size_t)count);
}
N_OP(const char *) n_op_crypto_hash(n_ops *r, const char *name, const char *hex) {
    unsigned char out[64];
    unsigned length = 0;
    size_t size;
    const unsigned char *data = n_take_hex(r, hex, &size);
    const void *digest = data ? n_digest(r, name) : NULL;
    if (!digest) return "";
    if (r->crypto->EVP_Digest(data, size, out, &length, digest, NULL) != 1) n_stop(r, "the OpenSSL library cannot calculate this hash");
    return n_give_hex(r, out, length);
}
N_OP(const char *) n_op_crypto_hmac(n_ops *r, const char *name, const char *key, const char *hex) {
    unsigned char out[64];
    unsigned length = 0;
    size_t size, key_size;
    const unsigned char *secret = n_take_hex(r, key, &key_size), *data = secret ? n_take_hex(r, hex, &size) : NULL;
    const void *digest = data ? n_digest(r, name) : NULL;
    if (!digest) return "";
    if (!r->crypto->HMAC(digest, secret, (int)key_size, data, size, out, &length)) n_stop(r, "the OpenSSL library cannot calculate this code");
    return n_give_hex(r, out, length);
}
// PBKDF2 with SHA-256, which gives 32 bytes.
N_OP(const char *) n_op_crypto_stretch(n_ops *r, const char *password, const char *salt, long long rounds) {
    unsigned char out[32];
    size_t size;
    const unsigned char *data = n_take_hex(r, salt, &size);
    if (data && (rounds < 1 || rounds > 100000000)) { r->error = "the number of rounds is not from 1 to 100000000"; data = NULL; }
    const void *digest = data ? n_digest(r, "SHA256") : NULL;
    if (!digest) return "";
    if (r->crypto->PKCS5_PBKDF2_HMAC(password, (int)N_C(strlen)(password), data, (int)size, (int)rounds, digest, 32, out) != 1)
        n_stop(r, "the OpenSSL library cannot calculate this key");
    return n_give_hex(r, out, 32);
}
// scrypt with 2 to the power of cost steps, blocks of 1 KB and turns repetitions, which gives 32 bytes.
N_OP(const char *) n_op_crypto_scrypt(n_ops *r, const char *password, const char *salt, long long cost, long long turns) {
    unsigned char out[32];
    size_t size;
    const unsigned char *data = n_take_hex(r, salt, &size);
    if (data && (cost < 1 || cost > 20 || turns < 1 || turns > 16)) { r->error = "invalid cost of a password hash"; data = NULL; }
    if (!data) return "";
    if (n_crypto_load(r)->EVP_PBE_scrypt(password, N_C(strlen)(password), data, size, 1ull << cost, 8, (uint64_t)turns, 1ull << 31, out, 32) != 1)
        n_stop(r, "the password hash needs more memory than there is");
    return n_give_hex(r, out, 32);
}
// Whether two texts are the same, in a time that only depends on the length of the first.
N_OP(int) n_op_crypto_same(n_ops *r, const char *first, const char *second) {
    size_t size = N_C(strlen)(first), other = N_C(strlen)(second);
    volatile unsigned char wrong = size != other;
    for (size_t i = 0; i < size; ++i) wrong |= (unsigned char)(first[i] ^ second[other ? i % other : 0]);
    return !wrong;
}
)NAVE";
}
