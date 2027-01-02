// Runtime operations that the standard library reaches with from "nave" call.
// The C source below follows heap.hpp, which explains how it serves both backends.
struct Operation {
    string name;
    vector<string> inputs;
    string output, capability;
};
const vector<Operation> operations = {
    {"last_error",{},"Text","nothing"},
    {"write_console",{"Int","Text"},"Bool","console"},
    {"read_line",{},"Text","console"},
    {"read_input",{},"Text","console"},
    {"read_file",{"Text"},"Text","files"},
    {"read_file_hex",{"Text"},"Text","files"},
    {"write_file",{"Text","Text","Bool"},"Int","files"},
    {"write_file_hex",{"Text","Text"},"Int","files"},
    {"replace_file",{"Text","Text"},"Bool","files"},
    {"file_kind",{"Text"},"Int","files"},
    {"file_size",{"Text"},"Int","files"},
    {"list_directory",{"Text"},"Text","files"},
    {"make_directory",{"Text"},"Bool","files"},
    {"remove_path",{"Text"},"Bool","files"},
    {"rename_path",{"Text","Text"},"Bool","files"},
    {"copy_file",{"Text","Text"},"Bool","files"},
    {"open_stream",{"Text","Int"},"Int","files"},
    {"stream_line",{"Int"},"Text","files"},
    {"stream_write",{"Int","Text"},"Bool","files"},
    {"stream_close",{"Int"},"Bool","files"},
    {"unix_milliseconds",{},"Int","clock"},
    {"steady_nanoseconds",{},"Int","clock"},
    {"sleep_milliseconds",{"Int"},"Bool","clock"},
    {"net_listen",{"Text","Int"},"Int","network"},
    {"net_port",{"Int"},"Int","network"},
    {"net_accept",{"Int","Int"},"Int","network"},
    {"net_connect",{"Text","Int","Int"},"Int","network"},
    {"net_peer",{"Int"},"Text","network"},
    {"net_receive",{"Int","Int","Int"},"Text","network"},
    {"net_receive_hex",{"Int","Int","Int"},"Text","network"},
    {"net_take",{"Int","Int","Int"},"Text","network"},
    {"net_take_zero",{"Int","Int"},"Text","network"},
    {"net_take_int",{"Int","Int","Int"},"Int","network"},
    {"net_receive_line",{"Int","Int","Int"},"Text","network"},
    {"net_send",{"Int","Text","Int"},"Bool","network"},
    {"net_send_hex",{"Int","Text","Int"},"Bool","network"},
    {"net_close",{"Int"},"Bool","network"},
    {"net_secure",{"Int","Text","Int"},"Bool","network"},
    {"http_secure",{"Int","Text","Text"},"Bool","network"},
    {"http_workers",{"Int","Int"},"Bool","network"},
    {"http_next",{"Int","Int"},"Int","network"},
    {"http_respond",{"Int","Text","Text"},"Bool","network"},
    {"http_receive",{"Int","Bool","Int","Int"},"Bool","network"},
    {"http_head",{"Int"},"Text","network"},
    {"http_body",{"Int"},"Text","network"},
    {"crypto_random",{"Int"},"Text","clock"},
    {"crypto_hash",{"Text","Text"},"Text","nothing"},
    {"crypto_hmac",{"Text","Text","Text"},"Text","nothing"},
    {"crypto_stretch",{"Text","Text","Int"},"Text","nothing"},
    {"crypto_scrypt",{"Text","Text","Int","Int"},"Text","nothing"},
    {"crypto_same",{"Text","Text"},"Bool","nothing"},
    {"db_open",{"Text","Int"},"Int","files"},
    {"db_close",{"Int"},"Bool","files"},
    {"db_script",{"Int","Text"},"Bool","files"},
    {"db_start",{"Int","Text"},"Int","files"},
    {"db_bind_text",{"Int","Int","Text"},"Bool","files"},
    {"db_bind_hex",{"Int","Int","Text"},"Bool","files"},
    {"db_bind_int",{"Int","Int","Int"},"Bool","files"},
    {"db_bind_decimal",{"Int","Int","Decimal"},"Bool","files"},
    {"db_bind_null",{"Int","Int"},"Bool","files"},
    {"db_step",{"Int"},"Int","files"},
    {"db_columns",{"Int"},"Int","files"},
    {"db_name",{"Int","Int"},"Text","files"},
    {"db_kind",{"Int","Int"},"Int","files"},
    {"db_text",{"Int","Int"},"Text","files"},
    {"db_hex",{"Int","Int"},"Text","files"},
    {"db_int",{"Int","Int"},"Int","files"},
    {"db_decimal",{"Int","Int"},"Decimal","files"},
    {"db_end",{"Int"},"Int","files"},
    {"db_last_id",{"Int"},"Int","files"},
    {"range_int",{"Int","Int"},"List[Int]","nothing"},
    {"sort_int",{"List[Int]"},"List[Int]","nothing"},
    {"sort_text",{"List[Text]"},"List[Text]","nothing"},
    {"join_int",{"List[Int]","Text"},"Text","nothing"},
    {"index_of",{"Text","Text"},"Int","nothing"},
    {"contains",{"Text","Text"},"Bool","nothing"},
    {"starts_with",{"Text","Text"},"Bool","nothing"},
    {"ends_with",{"Text","Text"},"Bool","nothing"},
    {"slice_text",{"Text","Int","Int"},"Text","nothing"},
    {"trim_text",{"Text","Int"},"Text","nothing"},
    {"is_short_int",{"Text"},"Bool","nothing"},
    {"read_int",{"Text"},"Int","nothing"},
    {"json_decimal",{"Decimal"},"Text","nothing"},
    {"json_nodes",{"Text"},"List[Node]","nothing"},
    {"json_places",{"List[Node]"},"List[Int]","nothing"},
    {"byte_size",{"Text"},"Int","nothing"},
    {"text_hex",{"Text"},"Text","nothing"},
    {"int_hex",{"Int","Int"},"Text","nothing"},
    {"code_point",{"Text"},"Int","nothing"},
    {"from_code_point",{"Int"},"Text","nothing"},
    {"is_decimal",{"Text"},"Bool","nothing"},
    {"is_json_plain",{"Text"},"Bool","nothing"},
    {"quote_json",{"Text"},"Text","nothing"},
    {"stop",{"Text"},"Bool","nothing"},
    {"parse_decimal",{"Text"},"Decimal","nothing"},
    {"exact_add",{"Int","Int"},"Int","nothing"},
    {"exact_multiply",{"Int","Int"},"Int","nothing"},
    {"exact_divide",{"Int","Int","Int"},"Int","nothing"},
};
// C library symbols in the order of the first members of n_ops.
const vector<string> operation_symbols = {
    "mmap","munmap","madvise","getenv","malloc","free","memcpy","strlen","strstr","strerror","__errno_location","exit",
    "snprintf","stdin","stdout","stderr","fopen","fclose","fread","fwrite","fflush","ferror","getline","stat",
    "opendir","readdir","closedir","mkdir","remove","rename","clock_gettime","nanosleep","strtod","qsort","memmove","strcmp","fsync",
    "fileno","socket","bind","listen","accept4","connect","getaddrinfo","freeaddrinfo","gai_strerror","getnameinfo",
    "getsockname","getpeername","setsockopt","getsockopt","poll","recv","send","shutdown","close","dlopen","dlsym",
    "fork","waitpid","waitid","getpid","getppid","kill","prctl","sysconf","getrandom"};
// Space for the members after the symbols, checked by the C source.
const size_t operation_state_size = 1024;

string operations_source() {
    return R"NAVE(
#include <dirent.h>
#include <unistd.h>
#include <errno.h>
#include <sys/stat.h>
#include <time.h>
typedef struct { char *data; size_t size, capacity; } n_bytes;

static int n_failed(n_ops *r) { r->error = N_C(strerror)(N_ERRNO); return 0; }
static void n_room(n_ops *r, n_bytes *b, size_t size) {
    if (size > b->capacity - b->size) {
        size_t capacity = (b->size + size) * 2 + 64;
        char *grown = (char *)N_C(malloc)(capacity);
        if (!grown) n_stop(r, "allocation failed");
        if (b->size) N_C(memcpy)(grown, b->data, b->size);
        N_C(free)(b->data);
        b->data = grown;
        b->capacity = capacity;
    }
}
static void n_add(n_ops *r, n_bytes *b, const char *data, size_t size) {
    n_room(r, b, size);
    if (size) N_C(memcpy)(b->data + b->size, data, size);
    b->size += size;
}
// Bytes of the UTF-8 sequence at s, or 0 if it is invalid. Text has no null byte.
static int n_sequence(const unsigned char *s, size_t left) {
    unsigned a = s[0];
    if (!a) return 0;
    if (a < 0x80) return 1;
    if (a < 0xc2 || a > 0xf4) return 0;
    int length = a < 0xe0 ? 2 : a < 0xf0 ? 3 : 4;
    if (left < (size_t)length) return 0;
    for (int i = 1; i < length; ++i) if ((s[i] & 0xc0) != 0x80) return 0;
    if ((a == 0xe0 && s[1] < 0xa0) || (a == 0xed && s[1] > 0x9f) ||
        (a == 0xf0 && s[1] < 0x90) || (a == 0xf4 && s[1] > 0x8f)) return 0;
    return length;
}
static int n_valid(n_ops *r, const char *data, size_t size) {
    for (size_t i = 0; i < size;) {
        int length = n_sequence((const unsigned char *)data + i, size - i);
        if (!length) { r->error = data[i] ? "not valid UTF-8 text" : "contains a null byte"; return 0; }
        i += (size_t)length;
    }
    return 1;
}
// Turn collected bytes into Text and release them.
static const char *n_finish(n_ops *r, n_bytes *b) {
    const char *text = n_valid(r, b->data, b->size) ? n_keep_text(r, b->data, b->size) : "";
    N_C(free)(b->data);
    return text;
}
static const char *n_hex(n_ops *r, n_bytes *b) {
    char *text = n_keep(r, b->size * 2 + 1);
    for (size_t i = 0; i < b->size; ++i) {
        unsigned char c = (unsigned char)b->data[i];
        text[2*i] = "0123456789abcdef"[c >> 4];
        text[2*i+1] = "0123456789abcdef"[c & 15];
    }
    text[b->size * 2] = 0;
    N_C(free)(b->data);
    return text;
}
static int n_read_all(n_ops *r, FILE *file, n_bytes *b) {
    char part[4096];
    size_t size;
    while ((size = N_C(fread)(part, 1, sizeof(part), file)) > 0) n_add(r, b, part, size);
    return N_C(ferror)(file) ? n_failed(r) : 1;
}
static int n_load(n_ops *r, const char *path, n_bytes *b) {
    r->error = NULL;
    FILE *file = N_C(fopen)(path, "rb");
    if (!file) return n_failed(r);
    int ok = n_read_all(r, file, b);
    N_C(fclose)(file);
    if (!ok) N_C(free)(b->data);
    return ok;
}
static const char *n_line(n_ops *r, FILE *file) {
    ssize_t size = N_C(getline)(&r->line, &r->line_size, file);
    if (size < 0) {
        if (N_C(ferror)(file)) n_failed(r);
        else r->error = "end of input";
        return "";
    }
    if (size && r->line[size-1] == '\n') --size;
    if (size && r->line[size-1] == '\r') --size;
    return n_valid(r, r->line, (size_t)size) ? n_piece(r, r->line, (size_t)size) : "";
}
static long long n_store(n_ops *r, const char *path, const char *mode, const char *data, size_t size) {
    r->error = NULL;
    FILE *file = N_C(fopen)(path, mode);
    if (!file) return n_failed(r) - 1;
    int ok = N_C(fwrite)(data, 1, size, file) == size || n_failed(r);
    if (N_C(fclose)(file) && ok) ok = n_failed(r);
    return ok ? (long long)size : -1;
}
static FILE *n_stream(n_ops *r, long long id) {
    r->error = NULL;
    FILE *file = id >= 1 && id <= 64 ? r->streams[id-1] : NULL;
    if (!file) r->error = "stream is not open";
    return file;
}

N_OP(const char *) n_op_last_error(n_ops *r) { return r->error ? n_keep_text(r, r->error, N_C(strlen)(r->error)) : ""; }
// Text returned by other libraries.
N_OP(const char *) n_op_adopt_text(n_ops *r, const char *text) {
    if (!text) { n_stop(r, "external unit returned no text"); return ""; }
    size_t size = N_C(strlen)(text);
    if (!n_valid(r, text, size)) n_stop(r, "external unit returned text that is not valid UTF-8");
    return n_keep_text(r, text, size);
}
N_OP(int) n_op_write_console(n_ops *r, long long stream, const char *text) {
    FILE *file = stream == 2 ? N_STREAM(stderr) : N_STREAM(stdout);
    size_t size = N_C(strlen)(text);
    r->error = NULL;
    // Flush at once, so output survives a later runtime error.
    return (N_C(fwrite)(text, 1, size, file) == size && !N_C(fflush)(file)) || n_failed(r);
}
N_OP(const char *) n_op_read_line(n_ops *r) { r->error = NULL; return n_line(r, N_STREAM(stdin)); }
N_OP(const char *) n_op_read_input(n_ops *r) {
    n_bytes b = {NULL, 0, 0};
    r->error = NULL;
    if (!n_read_all(r, N_STREAM(stdin), &b)) { N_C(free)(b.data); return ""; }
    return n_finish(r, &b);
}
N_OP(const char *) n_op_read_file(n_ops *r, const char *path) {
    n_bytes b = {NULL, 0, 0};
    return n_load(r, path, &b) ? n_finish(r, &b) : "";
}
N_OP(const char *) n_op_read_file_hex(n_ops *r, const char *path) {
    n_bytes b = {NULL, 0, 0};
    return n_load(r, path, &b) ? n_hex(r, &b) : "";
}
N_OP(long long) n_op_write_file(n_ops *r, const char *path, const char *text, int append) {
    return n_store(r, path, append ? "ab" : "wb", text, N_C(strlen)(text));
}
static const char *n_unhex(n_ops *r, const char *hex, size_t *count) {
    size_t size = N_C(strlen)(hex) / 2;
    char *data = n_keep(r, size + 1);
    for (size_t i = 0; i < size; ++i) {
        int value = 0;
        for (int j = 0; j < 2; ++j) { char c = hex[2*i+(size_t)j]; value = value * 16 + (c <= '9' ? c - '0' : c - 'a' + 10); }
        data[i] = (char)value;
    }
    *count = size;
    return data;
}
N_OP(const char *) n_op_text_hex(n_ops *r, const char *text) {
    n_bytes b = {NULL, 0, 0};
    n_add(r, &b, text, N_C(strlen)(text));
    return n_hex(r, &b);
}
// The low bytes of a number, the highest first, or the lowest first when count is negative.
N_OP(const char *) n_op_int_hex(n_ops *r, long long value, long long count) {
    n_bytes b = {NULL, 0, 0};
    long long size = count < 0 ? -count : count;
    for (long long i = 0; i < size && size <= 8; ++i) { char byte = (char)((unsigned long long)value >> (8 * (count < 0 ? i : size - 1 - i))); n_add(r, &b, &byte, 1); }
    return n_hex(r, &b);
}
N_OP(long long) n_op_write_file_hex(n_ops *r, const char *path, const char *hex) {
    size_t size;
    const char *data = n_unhex(r, hex, &size);
    return n_store(r, path, "wb", data, size);
}
// Write a file beside the old one and then put it in its place, so that a reader
// or a crash finds either the old content or the new.
N_OP(int) n_op_replace_file(n_ops *r, const char *path, const char *text) {
    const char *part = n_concat(r, path, ".part");
    size_t size = N_C(strlen)(text);
    r->error = NULL;
    FILE *file = N_C(fopen)(part, "wb");
    if (!file) return n_failed(r);
    int ok = (N_C(fwrite)(text, 1, size, file) == size && !N_C(fflush)(file) && !N_C(fsync)(N_C(fileno)(file))) || n_failed(r);
    if (N_C(fclose)(file) && ok) ok = n_failed(r);
    if (ok && N_C(rename)(part, path)) ok = n_failed(r);
    if (!ok) N_C(remove)(part);
    return ok;
}
// 0 missing, 1 file, 2 directory, 3 something else, -1 unknown.
N_OP(long long) n_op_file_kind(n_ops *r, const char *path) {
    struct stat info;
    r->error = NULL;
    if (N_C(stat)(path, &info)) {
        int code = N_ERRNO;
        if (code == ENOENT || code == ENOTDIR) return 0;
        return n_failed(r) - 1;
    }
    return S_ISREG(info.st_mode) ? 1 : S_ISDIR(info.st_mode) ? 2 : 3;
}
N_OP(long long) n_op_file_size(n_ops *r, const char *path) {
    struct stat info;
    r->error = NULL;
    if (N_C(stat)(path, &info)) return n_failed(r) - 1;
    return (long long)info.st_size;
}
static int n_compare(const void *a, const void *b) {
    const unsigned char *x = *(const unsigned char *const *)a, *y = *(const unsigned char *const *)b;
    while (*x && *x == *y) { ++x; ++y; }
    return (*x > *y) - (*x < *y);
}
// Sorted names separated by slashes, which cannot occur in a name.
N_OP(const char *) n_op_list_directory(n_ops *r, const char *path) {
    n_bytes b = {NULL, 0, 0}, names = {NULL, 0, 0};
    r->error = NULL;
    DIR *directory = N_C(opendir)(path);
    if (!directory) { n_failed(r); return ""; }
    struct dirent *entry;
    n_hold(r, 1);  // The names are only in memory that is not searched.
    N_ERRNO = 0;
    while ((entry = N_C(readdir)(directory))) {
        const char *name = entry->d_name;
        if (name[0] == '.' && (!name[1] || (name[1] == '.' && !name[2]))) continue;
        const char *copy = n_keep_text(r, name, N_C(strlen)(name));
        n_add(r, &names, (const char *)&copy, sizeof(copy));
        N_ERRNO = 0;
    }
    int code = N_ERRNO;
    N_C(closedir)(directory);
    if (code) { n_hold(r, -1); r->error = N_C(strerror)(code); N_C(free)(names.data); return ""; }
    const char **list = (const char **)(void *)names.data;
    size_t count = names.size / sizeof(*list);
    if (count) N_C(qsort)(list, count, sizeof(*list), n_compare);
    for (size_t i = 0; i < count; ++i) {
        if (i) n_add(r, &b, "/", 1);
        n_add(r, &b, list[i], N_C(strlen)(list[i]));
    }
    N_C(free)(names.data);
    n_hold(r, -1);
    return n_finish(r, &b);
}
N_OP(int) n_op_make_directory(n_ops *r, const char *path) { r->error = NULL; return !N_C(mkdir)(path, 0777) || n_failed(r); }
N_OP(int) n_op_remove_path(n_ops *r, const char *path) { r->error = NULL; return !N_C(remove)(path) || n_failed(r); }
N_OP(int) n_op_rename_path(n_ops *r, const char *from, const char *to) {
    struct stat info;
    r->error = NULL;
    if (N_C(stat)(from, &info)) return n_failed(r);
    if (!N_C(stat)(to, &info)) { r->error = "destination already exists"; return 0; }
    return !N_C(rename)(from, to) || n_failed(r);
}
N_OP(int) n_op_copy_file(n_ops *r, const char *from, const char *to) {
    char part[4096];
    size_t size;
    struct stat info;
    r->error = NULL;
    FILE *source = N_C(fopen)(from, "rb");
    if (!source) return n_failed(r);
    if (!N_C(stat)(from, &info) && S_ISDIR(info.st_mode)) { N_C(fclose)(source); r->error = "is a directory"; return 0; }
    FILE *target = N_C(fopen)(to, "wbx");
    if (!target) {
        n_failed(r);
        if (N_ERRNO == EEXIST) r->error = "destination already exists";
        N_C(fclose)(source);
        return 0;
    }
    int ok = 1;
    while (ok && (size = N_C(fread)(part, 1, sizeof(part), source)) > 0)
        ok = N_C(fwrite)(part, 1, size, target) == size || n_failed(r);
    if (ok && N_C(ferror)(source)) ok = n_failed(r);
    N_C(fclose)(source);
    if (N_C(fclose)(target) && ok) ok = n_failed(r);
    return ok;
}
// Modes are 0 read, 1 write, 2 append. Returns 0 on failure.
N_OP(long long) n_op_open_stream(n_ops *r, const char *path, long long mode) {
    r->error = NULL;
    for (int i = 0; i < 64; ++i) {
        if (r->streams[i]) continue;
        FILE *file = N_C(fopen)(path, mode == 0 ? "rb" : mode == 1 ? "wb" : "ab");
        if (!file) return n_failed(r);
        r->streams[i] = file;
        return i + 1;
    }
    r->error = "too many open streams";
    return 0;
}
N_OP(const char *) n_op_stream_line(n_ops *r, long long id) {
    FILE *file = n_stream(r, id);
    return file ? n_line(r, file) : "";
}
N_OP(int) n_op_stream_write(n_ops *r, long long id, const char *text) {
    FILE *file = n_stream(r, id);
    size_t size = N_C(strlen)(text);
    return file && (N_C(fwrite)(text, 1, size, file) == size || n_failed(r));
}
N_OP(int) n_op_stream_close(n_ops *r, long long id) {
    FILE *file = n_stream(r, id);
    if (!file) return 0;
    r->streams[id-1] = NULL;
    return !N_C(fclose)(file) || n_failed(r);
}
N_OP(long long) n_op_unix_milliseconds(n_ops *r) {
    struct timespec now;
    N_C(clock_gettime)(CLOCK_REALTIME, &now);
    return (long long)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}
N_OP(long long) n_op_steady_nanoseconds(n_ops *r) {
    struct timespec now;
    N_C(clock_gettime)(CLOCK_MONOTONIC, &now);
    return (long long)now.tv_sec * 1000000000 + now.tv_nsec;
}
N_OP(int) n_op_sleep_milliseconds(n_ops *r, long long duration) {
    if (duration <= 0) return 1;
    struct timespec wait = {(time_t)(duration / 1000), (long)(duration % 1000) * 1000000};
    while (N_C(nanosleep)(&wait, &wait)) if (N_ERRNO != EINTR) return 0;
    return 1;
}
N_OP(long long) n_op_byte_size(n_ops *r, const char *text) { (void)r; return (long long)N_C(strlen)(text); }
// The first code point of a text, or -1 for empty text.
N_OP(long long) n_op_code_point(n_ops *r, const char *text) {
    const unsigned char *s = (const unsigned char *)text;
    (void)r;
    if (!*s) return -1;
    if (*s < 0x80) return *s;
    int length = *s < 0xe0 ? 2 : *s < 0xf0 ? 3 : 4;
    long long code = *s & (0xff >> (length + 1));
    for (int i = 1; i < length && s[i]; ++i) code = code * 64 + (s[i] & 0x3f);
    return code;
}
// Empty for numbers that are not characters allowed in Text.
N_OP(const char *) n_op_from_code_point(n_ops *r, long long code) {
    char s[4];
    if (code <= 0 || code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff)) return "";
    if (code < 0x80) { s[0] = (char)code; return n_piece(r, s, 1); }
    int length = code < 0x800 ? 2 : code < 0x10000 ? 3 : 4;
    for (int i = length - 1; i > 0; --i) { s[i] = (char)(0x80 | (code & 0x3f)); code >>= 6; }
    s[0] = (char)((0xf00 >> length) | code);
    return n_keep_text(r, s, (size_t)length);
}
// Optional minus, digits, optional fraction and exponent.
N_OP(int) n_op_is_decimal(n_ops *r, const char *s) {
    (void)r;
    if (*s == '-') ++s;
    if (*s < '0' || *s > '9') return 0;
    while (*s >= '0' && *s <= '9') ++s;
    if (*s == '.') {
        ++s;
        if (*s < '0' || *s > '9') return 0;
        while (*s >= '0' && *s <= '9') ++s;
    }
    if (*s == 'e' || *s == 'E') {
        ++s;
        if (*s == '+' || *s == '-') ++s;
        if (*s < '0' || *s > '9') return 0;
        while (*s >= '0' && *s <= '9') ++s;
    }
    return !*s;
}
// Whether a text has no control characters, quotes or backslashes.
N_OP(int) n_op_is_json_plain(n_ops *r, const char *s) {
    (void)r;
    for (unsigned char c; (c = (unsigned char)*s); ++s) if (c < 32 || c == '"' || c == '\\') return 0;
    return 1;
}
// The record Node of std/json.nave. Both backends keep its fields in this way.
typedef struct { const char *kind, *key, *value; long long parent; } n_node;
typedef struct {
    const char *at, *end;
    n_shared shared;
    n_node *nodes;          // Outside the heap while the number of nodes is not known.
    long long count, room;
    const char *keys[32];   // Names seen last, because objects often repeat them.
} n_reader;
static inline void n_blank(n_reader *s) { while (*s->at == ' ' || *s->at == '\n' || *s->at == '\t' || *s->at == '\r') ++s->at; }
static int n_hex_code(const char *s) {
    int value = 0;
    for (int i = 0; i < 4; ++i) {
        int c = (unsigned char)s[i], digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (digit < 0) return -1;
        value = value * 16 + digit;
    }
    return value;
}
// A string from its opening quote on, or NULL if it is not valid.
static const char *n_read_string(n_ops *r, n_reader *s, int key) {
    const char *from = ++s->at, *to = from;
    unsigned char c;
    while ((c = (unsigned char)*to) != '"' && c != '\\') { if (c < 32) return NULL; ++to; }
    if (c == '"') {
        size_t size = (size_t)(to - from);
        s->at = to + 1;
        if (!size) return "";
        if (!key || size > 64) return n_share(r, &s->shared, from, to, s->end);
        const char **seen = &s->keys[(size * 7 + (unsigned char)from[size - 1] + (unsigned char)*from * 3) % 32];
        if (*seen) {
            size_t i = 0;
            while (i < size && (*seen)[i] == from[i]) ++i;
            if (i == size && !(*seen)[i]) return *seen;
        }
        return *seen = n_keep_text(r, from, size);
    }
    // Escapes never make a text longer.
    const char *close = to;
    while (*close != '"') {
        if ((unsigned char)*close < 32) return NULL;
        close += *close == '\\' && close[1] ? 2 : 1;
    }
    char *text = n_keep(r, (size_t)(close - from) + 1), *out = text;
    while (from < close) {
        if (*from != '\\') { *out++ = *from++; continue; }
        char mark = from[1];
        from += 2;
        if (mark == 'u') {
            int code = n_hex_code(from);
            if (code <= 0 || (code >= 0xdc00 && code <= 0xdfff)) return NULL;
            from += 4;
            if (code >= 0xd800 && code <= 0xdbff) {
                int low = *from == '\\' && from[1] == 'u' ? n_hex_code(from + 2) : -1;
                if (low < 0xdc00 || low > 0xdfff) return NULL;
                from += 6;
                code = 0x10000 + ((code - 0xd800) << 10) + (low - 0xdc00);
                *out++ = (char)(0xf0 | code >> 18); *out++ = (char)(0x80 | (code >> 12 & 63));
                *out++ = (char)(0x80 | (code >> 6 & 63)); *out++ = (char)(0x80 | (code & 63));
            } else if (code >= 0x800) {
                *out++ = (char)(0xe0 | code >> 12); *out++ = (char)(0x80 | (code >> 6 & 63)); *out++ = (char)(0x80 | (code & 63));
            } else if (code >= 0x80) { *out++ = (char)(0xc0 | code >> 6); *out++ = (char)(0x80 | (code & 63)); }
            else *out++ = (char)code;
        } else {
            char plain = mark == 'n' ? '\n' : mark == 't' ? '\t' : mark == 'r' ? '\r' : mark == 'b' ? 8 : mark == 'f' ? 12 :
                mark == '"' || mark == '\\' || mark == '/' ? mark : 0;
            if (!plain) return NULL;
            *out++ = plain;
        }
    }
    if (from != close) return NULL;
    *out = 0;
    s->at = close + 1;
    return text;
}
// A number, true, false or null, with its kind, or NULL.
static const char *n_read_word(n_ops *r, n_reader *s, const char **kind) {
    static const char words[3][6] = {"true", "false", "null"};
    const char *from = s->at, *to = from, *value = NULL;
    for (int i = 0; i < 3; ++i) if (n_starts_with(from, words[i])) { to += n_length(words[i]); value = words[i]; *kind = i < 2 ? "bool" : "null"; }
    if (!value) {
        if (*to == '-') ++to;
        if (*to < '0' || *to > '9' || (*to == '0' && to[1] >= '0' && to[1] <= '9')) return NULL;
        while (*to >= '0' && *to <= '9') ++to;
        if (*to == '.') {
            if (*++to < '0' || *to > '9') return NULL;
            while (*to >= '0' && *to <= '9') ++to;
        }
        if (*to == 'e' || *to == 'E') {
            ++to;
            if (*to == '+' || *to == '-') ++to;
            if (*to < '0' || *to > '9') return NULL;
            while (*to >= '0' && *to <= '9') ++to;
        }
        *kind = "number";
    }
    if (*to && *to != ',' && *to != ']' && *to != '}' && *to != ' ' && *to != '\n' && *to != '\t' && *to != '\r') return NULL;
    if (!value) {
        // Ending the number replaces the character after it in the copy, which is not read again.
        value = n_share(r, &s->shared, from, to, s->end);
    }
    s->at = to;
    return value;
}
static int n_add_node(n_ops *r, n_reader *s, const char *kind, const char *key, const char *value, long long parent) {
    if (!value) return 0;
    if (s->count == s->room) {
        s->room = s->room * 2 + 64;
        n_node *grown = (n_node *)N_C(malloc)((size_t)s->room * sizeof(n_node));
        if (!grown) n_stop(r, "allocation failed");
        if (s->count) N_C(memcpy)(grown, s->nodes, (size_t)s->count * sizeof(n_node));
        N_C(free)(s->nodes);
        s->nodes = grown;
    }
    n_node node = {kind, key, value, parent};
    s->nodes[s->count++] = node;
    return 1;
}
static int n_read_json(n_ops *r, n_reader *s) {
    long long current = -1;
    const char *key = "";
    for (;;) {
        // A value, after its name in an object.
        n_blank(s);
        char c = *s->at;
        if (c == '{' || c == '[') {
            if (!n_add_node(r, s, c == '{' ? "object" : "array", key, "", current)) return 0;
            current = s->count - 1;
            ++s->at;
            n_blank(s);
            if (*s->at != (c == '{' ? '}' : ']')) {
                if (c == '[') { key = ""; continue; }
                goto name;
            }
        } else {
            const char *kind = "text", *value = c == '"' ? n_read_string(r, s, 0) : n_read_word(r, s, &kind);
            if (!n_add_node(r, s, kind, key, value, current)) return 0;
        }
        for (;;) {
            n_blank(s);
            if (current < 0) return !*s->at;
            int object = *s->nodes[current].kind == 'o';
            c = *s->at++;
            if (c == ',') {
                if (object) goto name;
                key = "";
                break;
            }
            if (c != (object ? '}' : ']')) return 0;
            current = s->nodes[current].parent;
        }
        continue;
    name:
        n_blank(s);
        if (*s->at != '"' || !(key = n_read_string(r, s, 1))) return 0;
        n_blank(s);
        if (*s->at++ != ':') return 0;
    }
}
// The nodes of a JSON text in order, or nothing if it is not valid. Then the units of
// std/json.nave read it again to explain the mistake.
static n_span n_json_nodes(n_ops *r, const char *text) {
    n_reader s = {text, text + n_length(text), {NULL, text, text}, NULL, 0, 0, {NULL}};
    n_span out = {0, NULL};
    n_hold(r, 1);  // The collector does not search the nodes yet.
    if (n_read_json(r, &s)) {
        out.length = s.count;
        out.data = (long long *)n_list_alloc(r, 0, s.count, sizeof(n_node), 0);
        ((n_buffer *)(void *)out.data)[-1].used = s.count;
        N_C(memcpy)(out.data, s.nodes, (size_t)s.count * sizeof(n_node));
    }
    n_hold(r, -1);
    N_C(free)(s.nodes);
    return out;
}
// The index of each node in its parent.
static long long *n_json_places(n_ops *r, const n_node *nodes, n_node *const *each, long long count) {
    if (!count) return NULL;
    long long *places = (long long *)n_list_alloc(r, count, count, 8, 1), *next = (long long *)n_list_alloc(r, count, count, 8, 1);
    for (long long i = 0; i < count; ++i) {
        long long parent = each ? each[i]->parent : nodes[i].parent;
        next[i] = 0;
        places[i] = parent < 0 ? 0 : next[parent]++;
    }
    N_SEEN(nodes);
    N_SEEN(each);
    return places;
}
#ifdef N_TABLE
N_OP(n_list *) n_op_json_nodes(n_ops *r, const char *text) {
    n_span nodes = n_json_nodes(r, text);
    long long **each = nodes.length ? (long long **)n_list_alloc(r, 0, nodes.length, 8, 0) : NULL;
    if (each) ((n_buffer *)(void *)each)[-1].used = nodes.length;
    for (long long i = 0; i < nodes.length; ++i) each[i] = nodes.data + 4 * i;
    N_SEEN(nodes.data);
    return n_new_list(r, nodes.length, (long long *)(void *)each);
}
N_OP(n_list *) n_op_json_places(n_ops *r, n_list *nodes) {
    return n_new_list(r, nodes->length, n_json_places(r, NULL, (n_node *const *)(void *)nodes->data, nodes->length));
}
#else
N_OP(n_span) n_op_json_nodes(n_ops *r, const char *text) { return n_json_nodes(r, text); }
N_OP(n_span) n_op_json_places(n_ops *r, n_span nodes) {
    n_span out = {nodes.length, n_json_places(r, (const n_node *)(void *)nodes.data, NULL, nodes.length)};
    return out;
}
#endif
// A JSON string, with the escapes that JSON requires.
N_OP(const char *) n_op_quote_json(n_ops *r, const char *s) {
    n_part part = {N_PART_QUOTED, (long long)(uintptr_t)s};
    return n_concat_parts(r, &part, 1);
}
N_OP(const char *) n_op_json_decimal(n_ops *r, double value) {
    n_part part = {N_PART_JSON_DECIMAL, 0};
    __builtin_memcpy(&part.value, &value, 8);
    return n_concat_parts(r, &part, 1);
}
#ifdef N_TABLE
N_OP(const char *) n_op_join_int(n_ops *r, n_list *list, const char *separator) { return n_join_numbers(r, *list, separator); }
#else
N_OP(const char *) n_op_join_int(n_ops *r, n_span list, const char *separator) { return n_join_numbers(r, list, separator); }
#endif
N_OP(long long) n_op_index_of(n_ops *r, const char *text, const char *part) { return n_index_of(r, text, part); }
N_OP(int) n_op_contains(n_ops *r, const char *text, const char *part) { return n_find(r, text, part) != NULL; }
N_OP(int) n_op_starts_with(n_ops *r, const char *text, const char *start) { (void)r; return n_starts_with(text, start); }
N_OP(int) n_op_ends_with(n_ops *r, const char *text, const char *end) { (void)r; return n_ends_with(text, end); }
N_OP(const char *) n_op_slice_text(n_ops *r, const char *text, long long start, long long length) { return n_slice(r, text, start, length); }
// ends is 1 for the start, 2 for the end and 3 for both.
N_OP(const char *) n_op_trim_text(n_ops *r, const char *text, long long ends) { return n_trim(r, text, ends); }
// Whether a text is an optional minus and 1 to 18 digits, which always fit in an Int.
N_OP(int) n_op_is_short_int(n_ops *r, const char *s) {
    (void)r;
    if (*s == '-') ++s;
    int count = 0;
    while (count < 19 && *s >= '0' && *s <= '9') { ++s; ++count; }
    return !*s && count > 0 && count < 19;
}
N_OP(long long) n_op_read_int(n_ops *r, const char *s) {
    (void)r;
    long long value = 0;
    const int negative = *s == '-';
    for (s += negative; *s >= '0' && *s <= '9'; ++s) value = value * 10 + (*s - '0');
    return negative ? -value : value;
}
// End the program with a message, for mistakes that are not results.
N_OP(int) n_op_stop(n_ops *r, const char *message) { n_stop(r, message); return 0; }
N_OP(double) n_op_parse_decimal(n_ops *r, const char *s) { return N_C(strtod)(s, NULL); }
N_OP(long long) n_op_exact_add(n_ops *r, long long a, long long b) {
    long long result;
    if (__builtin_add_overflow(a, b, &result)) n_stop(r, "exact number outside range");
    return result;
}
N_OP(long long) n_op_exact_multiply(n_ops *r, long long a, long long b) {
    long long result;
    if (__builtin_mul_overflow(a, b, &result)) n_stop(r, "exact number outside range");
    return result;
}
// a * 10^places / b, rounded to the nearest Int. Halves go to the even one.
N_OP(long long) n_op_exact_divide(n_ops *r, long long a, long long b, long long places) {
    if (!b) { n_stop(r, "division by zero"); return 0; }
    int negative = (a < 0) != (b < 0);
    unsigned long long x = a < 0 ? 0ull - (unsigned long long)a : (unsigned long long)a;
    unsigned long long y = b < 0 ? 0ull - (unsigned long long)b : (unsigned long long)b;
    unsigned long long quotient = x / y, rest = x % y;
    for (long long i = 0; i < places; ++i) {
        // Multiply the remainder by ten in steps, as rest * 10 may not fit.
        unsigned digit = 0;
        unsigned long long sum = 0;
        for (int j = 0; j < 10; ++j) {
            if (rest && sum >= y - rest) { sum -= y - rest; ++digit; }
            else sum += rest;
        }
        rest = sum;
        if (__builtin_mul_overflow(quotient, 10ull, &quotient) ||
            __builtin_add_overflow(quotient, (unsigned long long)digit, &quotient)) n_stop(r, "exact number outside range");
    }
    unsigned long long other = y - rest;
    if (rest > other || (rest == other && (quotient & 1)))
        if (!++quotient) n_stop(r, "exact number outside range");
    if (quotient > 0x7fffffffffffffffull + (unsigned long long)negative) n_stop(r, "exact number outside range");
    return (long long)(negative ? 0ull - quotient : quotient);
}
)NAVE";
}
