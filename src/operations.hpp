// Runtime operations that the standard library reaches with from "nave" call.
// The C source below serves both backends. Generated C programs include it, and
// the Makefile compiles it to position-independent machine code that the direct
// backend copies into executables. It therefore has no writable globals and
// reaches the C library and its own state only through n_ops.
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
    {"code_point",{"Text"},"Int","nothing"},
    {"from_code_point",{"Int"},"Text","nothing"},
    {"is_decimal",{"Text"},"Bool","nothing"},
    {"parse_decimal",{"Text"},"Decimal","nothing"},
    {"exact_add",{"Int","Int"},"Int","nothing"},
    {"exact_multiply",{"Int","Int"},"Int","nothing"},
    {"exact_divide",{"Int","Int","Int"},"Int","nothing"},
};
// C library symbols in the order of the first members of n_ops.
const vector<string> operation_symbols = {
    "malloc","free","memcpy","strlen","strcmp","strerror","__errno_location","exit","stdin","stdout","stderr",
    "fopen","fclose","fread","fwrite","fflush","ferror","getc","ungetc","stat","opendir","readdir","closedir",
    "mkdir","remove","rename","clock_gettime","nanosleep","strtod","qsort"};
// Space for the members after the symbols, checked by the C source.
const size_t operation_state_size = 1024;

string operations_source() {
    return R"NAVE(
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include <sys/stat.h>
#include <time.h>
typedef struct {
    void *(*malloc)(size_t);
    void (*free)(void *);
    void *(*memcpy)(void *, const void *, size_t);
    size_t (*strlen)(const char *);
    int (*strcmp)(const char *, const char *);
    char *(*strerror)(int);
    int *(*error_number)(void);
    void (*exit)(int);
    FILE **input, **output, **errors;
    FILE *(*fopen)(const char *, const char *);
    int (*fclose)(FILE *);
    size_t (*fread)(void *, size_t, size_t, FILE *);
    size_t (*fwrite)(const void *, size_t, size_t, FILE *);
    int (*fflush)(FILE *);
    int (*ferror)(FILE *);
    int (*getc)(FILE *);
    int (*ungetc)(int, FILE *);
    int (*stat)(const char *, struct stat *);
    DIR *(*opendir)(const char *);
    struct dirent *(*readdir)(DIR *);
    int (*closedir)(DIR *);
    int (*mkdir)(const char *, mode_t);
    int (*remove)(const char *);
    int (*rename)(const char *, const char *);
    int (*clock_gettime)(clockid_t, struct timespec *);
    int (*nanosleep)(const struct timespec *, struct timespec *);
    double (*strtod)(const char *, char **);
    void (*qsort)(void *, size_t, size_t, int (*)(const void *, const void *));
    void **arena;          // Head of the allocation list freed at exit.
    const char *error;     // Message of the last failed operation, or NULL.
    FILE *streams[64];     // Open files. Stream numbers are indexes plus one.
} n_ops;
#define N_OP(type) __attribute__((used)) static type
typedef struct { char *data; size_t size, capacity; } n_bytes;

static void n_stop(n_ops *r, const char *message) {
    r->fflush(NULL);
    r->fwrite("nave: ", 1, 6, *r->errors);
    r->fwrite(message, 1, r->strlen(message), *r->errors);
    r->fwrite("\n", 1, 1, *r->errors);
    r->exit(1);
}
static char *n_keep(n_ops *r, size_t size) {
    void **block = (void **)r->malloc(size + sizeof(void *));
    if (!block) { n_stop(r, "allocation failed"); return NULL; }
    block[0] = *r->arena;
    *r->arena = block;
    return (char *)(block + 1);
}
static const char *n_keep_text(n_ops *r, const char *data, size_t size) {
    char *text = n_keep(r, size + 1);
    r->memcpy(text, data, size);
    text[size] = 0;
    return text;
}
static int n_failed(n_ops *r) { r->error = r->strerror(*r->error_number()); return 0; }
static void n_add(n_ops *r, n_bytes *b, const char *data, size_t size) {
    if (size > b->capacity - b->size) {
        size_t capacity = (b->size + size) * 2 + 64;
        char *grown = (char *)r->malloc(capacity);
        if (!grown) n_stop(r, "allocation failed");
        if (b->size) r->memcpy(grown, b->data, b->size);
        r->free(b->data);
        b->data = grown;
        b->capacity = capacity;
    }
    if (size) r->memcpy(b->data + b->size, data, size);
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
    r->free(b->data);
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
    r->free(b->data);
    return text;
}
static int n_read_all(n_ops *r, FILE *file, n_bytes *b) {
    char part[4096];
    size_t size;
    while ((size = r->fread(part, 1, sizeof(part), file)) > 0) n_add(r, b, part, size);
    return r->ferror(file) ? n_failed(r) : 1;
}
static int n_load(n_ops *r, const char *path, n_bytes *b) {
    r->error = NULL;
    FILE *file = r->fopen(path, "rb");
    if (!file) return n_failed(r);
    int ok = n_read_all(r, file, b);
    r->fclose(file);
    if (!ok) r->free(b->data);
    return ok;
}
static const char *n_line(n_ops *r, FILE *file) {
    n_bytes b = {NULL, 0, 0};
    int c;
    while ((c = r->getc(file)) != EOF && c != '\n') { char byte = (char)c; n_add(r, &b, &byte, 1); }
    if (c == EOF && r->ferror(file)) { n_failed(r); r->free(b.data); return ""; }
    if (c == EOF && !b.size) { r->error = "end of input"; r->free(b.data); return ""; }
    if (b.size && b.data[b.size-1] == '\r') --b.size;
    return n_finish(r, &b);
}
static long long n_store(n_ops *r, const char *path, const char *mode, const char *data, size_t size) {
    r->error = NULL;
    FILE *file = r->fopen(path, mode);
    if (!file) return n_failed(r) - 1;
    int ok = r->fwrite(data, 1, size, file) == size || n_failed(r);
    if (r->fclose(file) && ok) ok = n_failed(r);
    return ok ? (long long)size : -1;
}
static FILE *n_stream(n_ops *r, long long id) {
    r->error = NULL;
    FILE *file = id >= 1 && id <= 64 ? r->streams[id-1] : NULL;
    if (!file) r->error = "stream is not open";
    return file;
}

N_OP(const char *) n_op_last_error(n_ops *r) { return r->error ? n_keep_text(r, r->error, r->strlen(r->error)) : ""; }
// Text returned by other libraries.
N_OP(const char *) n_op_adopt_text(n_ops *r, const char *text) {
    if (!text) { n_stop(r, "external unit returned no text"); return ""; }
    size_t size = r->strlen(text);
    if (!n_valid(r, text, size)) n_stop(r, "external unit returned text that is not valid UTF-8");
    return n_keep_text(r, text, size);
}
N_OP(int) n_op_write_console(n_ops *r, long long stream, const char *text) {
    FILE *file = stream == 2 ? *r->errors : *r->output;
    size_t size = r->strlen(text);
    r->error = NULL;
    // Flush at once, so output survives a later runtime error.
    return (r->fwrite(text, 1, size, file) == size && !r->fflush(file)) || n_failed(r);
}
N_OP(const char *) n_op_read_line(n_ops *r) { r->error = NULL; return n_line(r, *r->input); }
N_OP(const char *) n_op_read_input(n_ops *r) {
    n_bytes b = {NULL, 0, 0};
    r->error = NULL;
    if (!n_read_all(r, *r->input, &b)) { r->free(b.data); return ""; }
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
    return n_store(r, path, append ? "ab" : "wb", text, r->strlen(text));
}
N_OP(long long) n_op_write_file_hex(n_ops *r, const char *path, const char *hex) {
    size_t size = r->strlen(hex) / 2;
    char *data = n_keep(r, size + 1);
    for (size_t i = 0; i < size; ++i) {
        int value = 0;
        for (int j = 0; j < 2; ++j) { char c = hex[2*i+(size_t)j]; value = value * 16 + (c <= '9' ? c - '0' : c - 'a' + 10); }
        data[i] = (char)value;
    }
    return n_store(r, path, "wb", data, size);
}
// 0 missing, 1 file, 2 directory, 3 something else, -1 unknown.
N_OP(long long) n_op_file_kind(n_ops *r, const char *path) {
    struct stat info;
    r->error = NULL;
    if (r->stat(path, &info)) {
        int code = *r->error_number();
        if (code == ENOENT || code == ENOTDIR) return 0;
        return n_failed(r) - 1;
    }
    return S_ISREG(info.st_mode) ? 1 : S_ISDIR(info.st_mode) ? 2 : 3;
}
N_OP(long long) n_op_file_size(n_ops *r, const char *path) {
    struct stat info;
    r->error = NULL;
    if (r->stat(path, &info)) return n_failed(r) - 1;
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
    DIR *directory = r->opendir(path);
    if (!directory) { n_failed(r); return ""; }
    struct dirent *entry;
    *r->error_number() = 0;
    while ((entry = r->readdir(directory))) {
        const char *name = entry->d_name;
        if (name[0] == '.' && (!name[1] || (name[1] == '.' && !name[2]))) continue;
        const char *copy = n_keep_text(r, name, r->strlen(name));
        n_add(r, &names, (const char *)&copy, sizeof(copy));
        *r->error_number() = 0;
    }
    int code = *r->error_number();
    r->closedir(directory);
    if (code) { r->error = r->strerror(code); r->free(names.data); return ""; }
    const char **list = (const char **)(void *)names.data;
    size_t count = names.size / sizeof(*list);
    if (count) r->qsort(list, count, sizeof(*list), n_compare);
    for (size_t i = 0; i < count; ++i) {
        if (i) n_add(r, &b, "/", 1);
        n_add(r, &b, list[i], r->strlen(list[i]));
    }
    r->free(names.data);
    return n_finish(r, &b);
}
N_OP(int) n_op_make_directory(n_ops *r, const char *path) { r->error = NULL; return !r->mkdir(path, 0777) || n_failed(r); }
N_OP(int) n_op_remove_path(n_ops *r, const char *path) { r->error = NULL; return !r->remove(path) || n_failed(r); }
N_OP(int) n_op_rename_path(n_ops *r, const char *from, const char *to) {
    struct stat info;
    r->error = NULL;
    if (r->stat(from, &info)) return n_failed(r);
    if (!r->stat(to, &info)) { r->error = "destination already exists"; return 0; }
    return !r->rename(from, to) || n_failed(r);
}
N_OP(int) n_op_copy_file(n_ops *r, const char *from, const char *to) {
    char part[4096];
    size_t size;
    struct stat info;
    r->error = NULL;
    FILE *source = r->fopen(from, "rb");
    if (!source) return n_failed(r);
    if (!r->stat(from, &info) && S_ISDIR(info.st_mode)) { r->fclose(source); r->error = "is a directory"; return 0; }
    FILE *target = r->fopen(to, "wbx");
    if (!target) {
        n_failed(r);
        if (*r->error_number() == EEXIST) r->error = "destination already exists";
        r->fclose(source);
        return 0;
    }
    int ok = 1;
    while (ok && (size = r->fread(part, 1, sizeof(part), source)) > 0)
        ok = r->fwrite(part, 1, size, target) == size || n_failed(r);
    if (ok && r->ferror(source)) ok = n_failed(r);
    r->fclose(source);
    if (r->fclose(target) && ok) ok = n_failed(r);
    return ok;
}
// Modes are 0 read, 1 write, 2 append. Returns 0 on failure.
N_OP(long long) n_op_open_stream(n_ops *r, const char *path, long long mode) {
    r->error = NULL;
    for (int i = 0; i < 64; ++i) {
        if (r->streams[i]) continue;
        FILE *file = r->fopen(path, mode == 0 ? "rb" : mode == 1 ? "wb" : "ab");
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
    size_t size = r->strlen(text);
    return file && (r->fwrite(text, 1, size, file) == size || n_failed(r));
}
N_OP(int) n_op_stream_close(n_ops *r, long long id) {
    FILE *file = n_stream(r, id);
    if (!file) return 0;
    r->streams[id-1] = NULL;
    return !r->fclose(file) || n_failed(r);
}
N_OP(long long) n_op_unix_milliseconds(n_ops *r) {
    struct timespec now;
    r->clock_gettime(CLOCK_REALTIME, &now);
    return (long long)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}
N_OP(long long) n_op_steady_nanoseconds(n_ops *r) {
    struct timespec now;
    r->clock_gettime(CLOCK_MONOTONIC, &now);
    return (long long)now.tv_sec * 1000000000 + now.tv_nsec;
}
N_OP(int) n_op_sleep_milliseconds(n_ops *r, long long duration) {
    if (duration <= 0) return 1;
    struct timespec wait = {(time_t)(duration / 1000), (long)(duration % 1000) * 1000000};
    while (r->nanosleep(&wait, &wait)) if (*r->error_number() != EINTR) return 0;
    return 1;
}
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
    if (code < 0x80) { s[0] = (char)code; return n_keep_text(r, s, 1); }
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
N_OP(double) n_op_parse_decimal(n_ops *r, const char *s) { return r->strtod(s, NULL); }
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
