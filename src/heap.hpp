// Allocation, text and list routines shared by both backends. Generated C
// programs include this C source. For the direct backend, the Makefile compiles
// it together with the runtime operations to position-independent machine code.
// That code has no writable globals, so it reaches the C library and its own
// state through n_ops, which N_C hides.
//
// Values are freed by marking. The collector looks for anything that could be a
// pointer on the stack and in reachable values, so compiled code does not record
// where its values are. A number that looks like a pointer only keeps something
// longer. Values never change after creation. Records can hold lists of their own
// type to any depth, so marking keeps a list of ranges instead of recursing.
//
// The heap is divided into blocks that hold values of one size, or are part of
// one large value. Mark bits double as the record of occupied places, so freeing
// costs time for reachable values and blocks, not for garbage.
string heap_source() {
    return R"NAVE(
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if !defined(_WIN32) && !defined(N_PLAIN)
#include <sys/mman.h>
#else
#undef N_PLAIN
#define N_PLAIN 1
#endif
enum {
    N_BLOCK = 32768,        // Bytes in a block.
    N_SMALL = 16384,        // Larger values take whole blocks.
    N_CLASSES = 40,
    N_MARK_WORDS = N_BLOCK / 16 / 64
};
#define N_MINIMUM 4194304   // Bytes allocated before the first collection.
typedef struct {
    char *free, *limit;     // The places that can be used next.
    uint32_t size, block, next;  // block is an index plus one.
} n_run;
typedef struct {
    uint32_t size, count;   // Of its places. For large values, the blocks in count.
    uint32_t link;          // Next block with free places, or the first block of a large value.
    uint32_t inverse;       // 2^32 / size, rounded up.
    uint8_t kind, plain;    // plain values contain no pointers.
} n_block;
enum { N_FREE, N_PLACES, N_LARGE, N_REST };
typedef struct { uintptr_t *at, *end; } n_range;
typedef struct {
    n_run runs[2][N_CLASSES];
    uint32_t partial[2][N_CLASSES];
    char *base;
    n_block *blocks;
    uint64_t (*marks)[N_MARK_WORDS];
    uint32_t capacity, used;    // Blocks reserved and blocks used so far.
    uint32_t low, unfit;        // No free block before low. No room for unfit blocks in a row.
    size_t recent, threshold;   // Bytes taken since the last collection, and the limit.
    uintptr_t *stack;           // The outer end of the stack.
    n_range *ranges;            // Values still to be searched.
    size_t depth, room;
    long long stress, countdown;
    int held;                   // Collection is off while values are outside the stack.
} n_heap;
// Connections by place, the number of places in use, the place that was served
// last and the number of connections so far.
#define N_NETWORK struct n_socket **sockets; int socket_top, turn; long long socket_count;
// The SQLite library and its open databases, or NULL.
#define N_DATABASE struct n_sqlite *sqlite;
#ifdef N_TABLE
struct n_ops;
typedef struct n_ops n_ops;
#define N_C(name) (r->name)
#define N_STREAM(name) (*r->name)
#define N_ERRNO (*r->error_number())
#include <dirent.h>
#include <netdb.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
struct n_ops {
    void *(*mmap)(void *, size_t, int, int, int, off_t);
    int (*munmap)(void *, size_t);
    int (*madvise)(void *, size_t, int);
    char *(*getenv)(const char *);
    void *(*malloc)(size_t);
    void (*free)(void *);
    void *(*memcpy)(void *, const void *, size_t);
    size_t (*strlen)(const char *);
    char *(*strstr)(const char *, const char *);
    char *(*strerror)(int);
    int *(*error_number)(void);
    void (*exit)(int);
    int (*snprintf)(char *, size_t, const char *, ...);
    FILE **(stdin), **(stdout), **(stderr);
    FILE *(*fopen)(const char *, const char *);
    int (*fclose)(FILE *);
    size_t (*fread)(void *, size_t, size_t, FILE *);
    size_t (*fwrite)(const void *, size_t, size_t, FILE *);
    int (*fflush)(FILE *);
    int (*ferror)(FILE *);
    ssize_t (*getline)(char **, size_t *, FILE *);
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
    void *(*memmove)(void *, const void *, size_t);
    int (*fsync)(int);
    int (*fileno)(FILE *);
    int (*socket)(int, int, int);
    int (*bind)(int, const struct sockaddr *, socklen_t);
    int (*listen)(int, int);
    int (*accept4)(int, struct sockaddr *, socklen_t *, int);
    int (*connect)(int, const struct sockaddr *, socklen_t);
    int (*getaddrinfo)(const char *, const char *, const struct addrinfo *, struct addrinfo **);
    void (*freeaddrinfo)(struct addrinfo *);
    const char *(*gai_strerror)(int);
    int (*getnameinfo)(const struct sockaddr *, socklen_t, char *, socklen_t, char *, socklen_t, int);
    int (*getsockname)(int, struct sockaddr *, socklen_t *);
    int (*getpeername)(int, struct sockaddr *, socklen_t *);
    int (*setsockopt)(int, int, int, const void *, socklen_t);
    int (*getsockopt)(int, int, int, void *, socklen_t *);
    int (*poll)(struct pollfd *, nfds_t, int);
    ssize_t (*recv)(int, void *, size_t, int);
    ssize_t (*send)(int, const void *, size_t, int);
    int (*shutdown)(int, int);
    int (*close)(int);
    void *(*dlopen)(const char *, int);
    void *(*dlsym)(void *, const char *);
    n_heap *heap;
    const char *error;     // Message of the last failed operation, or NULL.
    FILE *streams[64];     // Open files. Stream numbers are indexes plus one.
    char *line;            // Buffer for reading lines.
    size_t line_size;
    N_NETWORK
    N_DATABASE
};
#else
typedef struct {
    n_heap *heap;
    const char *error;     // Message of the last failed operation, or NULL.
    FILE *streams[64];     // Open files. Stream numbers are indexes plus one.
    char *line;            // Buffer for reading lines.
    size_t line_size;
    N_NETWORK
    N_DATABASE
} n_ops;
static n_ops n_runtime;
#define N_C(name) name
#define N_STREAM(name) name
#define N_ERRNO errno
#endif
#define N_OP(type) __attribute__((used)) static type
#define N_SLOW __attribute__((noinline))
// In loops, C compilers may keep only an address calculated from that of a list,
// such as one that lies before it, and the collector would not recognize it. Use
// this before each access to elements, so that the address itself stays in use.
#define N_SEEN(pointer) __asm__ volatile("" : "+r"(pointer))

static void n_stop(n_ops *r, const char *message) {
    (void)r;
    N_C(fflush)(NULL);
    N_C(fwrite)("nave: ", 1, 6, N_STREAM(stderr));
    N_C(fwrite)(message, 1, N_C(strlen)(message), N_STREAM(stderr));
    N_C(fwrite)("\n", 1, 1, N_STREAM(stderr));
    N_C(exit)(1);
}
#ifdef N_PLAIN
// Without mmap, values stay until the program ends.
static void n_start(n_ops *r, void *stack) { (void)r; (void)stack; }
static void *n_take(n_ops *r, size_t size, int plain) {
    void *value = malloc(size ? size : 1);
    (void)plain;
    if (!value) n_stop(r, "allocation failed");
    return value;
}
static void n_hold(n_ops *r, int change) { (void)r; (void)change; }
#else
// The memory is used only once it is written to.
static void *n_reserve(n_ops *r, size_t size) {
    void *data = N_C(mmap)(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON | MAP_NORESERVE, -1, 0);
    (void)r;
    if (data == MAP_FAILED) return NULL;
#ifdef MADV_DONTDUMP
    // A dump after a crash would otherwise write out the whole reservation.
    N_C(madvise)(data, size, MADV_DONTDUMP);
#endif
    return data;
}
static uint32_t n_class(size_t size) {
    if (size <= 256) return size ? (uint32_t)((size - 1) / 16) : 0;
    size_t last = size - 1;
    int top = 63 - __builtin_clzll(last);
    return 16 + (uint32_t)(top - 8) * 4 + (uint32_t)((last >> (top - 2)) & 3);
}
N_SLOW N_OP(void) n_op_start(n_ops *r, void *stack) {
    n_heap *h = (n_heap *)n_reserve(r, sizeof(n_heap));
    for (size_t size = (size_t)1 << 38; h && size >= (size_t)1 << 26; size /= 2) {
        size_t blocks = size / N_BLOCK;
        // Limits on address space count reservations, so try smaller ones.
        h->base = (char *)n_reserve(r, size);
        h->blocks = (n_block *)n_reserve(r, blocks * sizeof(n_block));
        h->marks = (uint64_t (*)[N_MARK_WORDS])n_reserve(r, blocks * sizeof(*h->marks));
        if (h->base && h->blocks && h->marks) { h->capacity = (uint32_t)blocks; break; }
        if (h->base) N_C(munmap)(h->base, size);
        if (h->blocks) N_C(munmap)(h->blocks, blocks * sizeof(n_block));
        if (h->marks) N_C(munmap)(h->marks, blocks * sizeof(*h->marks));
    }
    if (!h || !h->capacity) { n_stop(r, "allocation failed"); return; }
    for (int plain = 0; plain < 2; ++plain)
        for (uint32_t i = 0; i < N_CLASSES; ++i)
            h->runs[plain][i].size = i < 16 ? (i + 1) * 16 : (5 + i % 4) << ((i - 16) / 4 + 6);
    h->threshold = N_MINIMUM;
    h->unfit = UINT_MAX;
    h->stack = (uintptr_t *)((uintptr_t)stack & ~(uintptr_t)7);
    // For tests: collect at every Nth chance and overwrite what was freed.
    const char *stress = N_C(getenv)("NAVE_GC_STRESS");
    if (stress) for (; *stress >= '0' && *stress <= '9'; ++stress) h->stress = h->stress * 10 + (*stress - '0');
    h->countdown = h->stress;
    r->heap = h;
}
static inline void n_start(n_ops *r, void *stack) { n_op_start(r, stack); }
static inline void n_hold(n_ops *r, int change) { r->heap->held += change; }

N_SLOW static void n_more_ranges(n_ops *r, n_heap *h) {
    size_t room = h->room ? h->room * 2 : 4096;
    n_range *ranges = (n_range *)n_reserve(r, room * sizeof(n_range));
    if (!ranges) { n_stop(r, "allocation failed"); return; }
    for (size_t i = 0; i < h->depth; ++i) ranges[i] = h->ranges[i];
    if (h->ranges) N_C(munmap)(h->ranges, h->room * sizeof(n_range));
    h->ranges = ranges;
    h->room = room;
}
// Mark every value that the words in a range may point to, and what they contain.
#define N_UNCHECKED __attribute__((no_sanitize("address")))
N_UNCHECKED static void n_mark(n_ops *r, n_heap *h, uintptr_t *at, uintptr_t *end) {
    const uintptr_t base = (uintptr_t)h->base, size = (uintptr_t)h->used * N_BLOCK;
    for (;;) {
        while (at < end) {
            uintptr_t offset = *at++ - base;
            if (offset >= size) continue;
            uint32_t index = (uint32_t)(offset / N_BLOCK), place = 0;
            n_block *block = &h->blocks[index];
            size_t bytes;
            if (block->kind == N_PLACES) {
                place = (uint32_t)(((uint64_t)(offset % N_BLOCK) * block->inverse) >> 32);
                if (place >= block->count) continue;
                bytes = block->size;
            } else {
                if (block->kind == N_FREE) continue;
                if (block->kind == N_REST) { index = block->link; block = &h->blocks[index]; }
                bytes = (size_t)block->count * N_BLOCK;
            }
            uint64_t *word = &h->marks[index][place / 64], bit = (uint64_t)1 << place % 64;
            if (*word & bit) continue;
            *word |= bit;
            if (block->plain) continue;
            if (at < end) {
                if (h->depth == h->room) n_more_ranges(r, h);
                h->ranges[h->depth].at = at;
                h->ranges[h->depth++].end = end;
            }
            at = (uintptr_t *)(void *)(h->base + (size_t)index * N_BLOCK + (size_t)place * block->size);
            end = at + bytes / sizeof(*at);
        }
        if (!h->depth) return;
        at = h->ranges[--h->depth].at;
        end = h->ranges[h->depth].end;
    }
}
N_SLOW static void n_mark_stack(n_ops *r, n_heap *h) {
    uintptr_t *top = (uintptr_t *)((uintptr_t)__builtin_frame_address(0) & ~(uintptr_t)7);
    size_t size = top < h->stack ? (size_t)(h->stack - top) * sizeof(*top) : 0;
    h->threshold = size;  // A deep stack takes time to search, so do it less often.
    n_mark(r, h, top, h->stack);
}
static uint32_t n_count(uint64_t x) {
    x -= (x >> 1) & 0x5555555555555555ull;
    x = (x & 0x3333333333333333ull) + ((x >> 2) & 0x3333333333333333ull);
    return (uint32_t)((((x + (x >> 4)) & 0x0f0f0f0f0f0f0f0full) * 0x0101010101010101ull) >> 56);
}
static void n_overwrite(char *data, size_t size) { for (size_t i = 0; i < size; ++i) data[i] = (char)0xdd; }
N_SLOW static void n_collect(n_ops *r, n_heap *h) {
    __builtin_unwind_init();  // Put the registers on the stack.
    for (uint32_t i = 0; i < h->used; ++i) {
        n_block *block = &h->blocks[i];
        uint32_t words = block->kind == N_PLACES ? (block->count + 63) / 64 : 1;
        for (uint32_t j = 0; j < words; ++j) h->marks[i][j] = 0;
    }
    n_mark_stack(r, h);
    for (int plain = 0; plain < 2; ++plain) for (int i = 0; i < N_CLASSES; ++i) {
        h->partial[plain][i] = 0;
        h->runs[plain][i].free = h->runs[plain][i].limit = NULL;
        h->runs[plain][i].block = 0;
    }
    size_t live = 0;
    for (uint32_t i = h->used; i-- > 0;) {
        n_block *block = &h->blocks[i];
        char *data = h->base + (size_t)i * N_BLOCK;
        if (block->kind == N_PLACES) {
            uint32_t kept = 0;
            for (uint32_t j = 0; j < (block->count + 63) / 64; ++j) kept += n_count(h->marks[i][j]);
            live += (size_t)kept * block->size;
            if (h->stress) for (uint32_t j = 0; j < block->count; ++j)
                if (!(h->marks[i][j / 64] >> j % 64 & 1)) n_overwrite(data + (size_t)j * block->size, block->size);
            if (!kept) block->kind = N_FREE;
            else if (kept < block->count) {
                uint32_t *head = &h->partial[block->plain][n_class(block->size)];
                block->link = *head;
                *head = i + 1;
            }
        } else if (block->kind == N_LARGE) {
            uint32_t count = block->count;
            if (h->marks[i][0]) { live += (size_t)count * N_BLOCK; continue; }
            if (h->stress) n_overwrite(data, (size_t)count * N_BLOCK);
            for (uint32_t j = 0; j < count; ++j) h->blocks[i + j].kind = N_FREE;
        }
    }
    while (h->used && h->blocks[h->used - 1].kind == N_FREE) --h->used;
    h->threshold += live > N_MINIMUM ? live : N_MINIMUM;
    h->recent = 0;
    h->low = 0;
    h->unfit = UINT_MAX;
}
// Collect when enough was allocated since the last time.
static inline void n_consider(n_ops *r, n_heap *h) {
    if (h->held) return;
    if (h->stress ? --h->countdown <= 0 : h->recent >= h->threshold) {
        h->countdown = h->stress;
        n_collect(r, h);
    }
}
// The first of some free blocks in a row.
static uint32_t n_blocks(n_ops *r, n_heap *h, uint32_t count) {
    h->recent += (size_t)count * N_BLOCK;
    if (count < h->unfit) {
        uint32_t found = 0;
        while (h->low < h->used && h->blocks[h->low].kind != N_FREE) ++h->low;
        for (uint32_t i = h->low; i < h->used; ++i) {
            found = h->blocks[i].kind == N_FREE ? found + 1 : 0;
            if (found == count) return i + 1 - count;
        }
        h->unfit = count;
    }
    if (count > h->capacity - h->used) n_stop(r, "allocation failed");
    h->used += count;
    return h->used - count;
}
N_SLOW static void *n_take_large(n_ops *r, n_heap *h, size_t size, int plain) {
    if (size > (size_t)h->capacity * N_BLOCK) n_stop(r, "allocation failed");
    n_consider(r, h);
    uint32_t count = (uint32_t)((size + N_BLOCK - 1) / N_BLOCK), first = n_blocks(r, h, count);
    for (uint32_t i = 0; i < count; ++i) {
        h->blocks[first + i].kind = i ? N_REST : N_LARGE;
        h->blocks[first + i].link = first;
    }
    h->blocks[first].count = count;
    h->blocks[first].size = 0;
    h->blocks[first].plain = (uint8_t)plain;
    return h->base + (size_t)first * N_BLOCK;
}
N_SLOW static void *n_refill(n_ops *r, n_heap *h, uint32_t class, int plain) {
    n_run *run = &h->runs[plain][class];
    n_consider(r, h);
    for (;;) {
        if (run->block) {
            uint64_t *marks = h->marks[run->block - 1];
            uint32_t count = h->blocks[run->block - 1].count, from = run->next;
            while (from < count) {
                uint64_t open = ~marks[from / 64] >> from % 64;
                if (open) { from += (uint32_t)__builtin_ctzll(open); break; }
                from = (from / 64 + 1) * 64;
            }
            if (from < count) {
                uint32_t to = from + 1;
                while (to < count) {
                    uint64_t taken = marks[to / 64] >> to % 64;
                    if (taken) { to += (uint32_t)__builtin_ctzll(taken); break; }
                    to = (to / 64 + 1) * 64;
                }
                if (to > count) to = count;
                if (h->stress) to = from + 1;
                char *data = h->base + (size_t)(run->block - 1) * N_BLOCK;
                run->next = to;
                run->free = data + (size_t)(from + 1) * run->size;
                run->limit = data + (size_t)to * run->size;
                h->recent += (size_t)(to - from) * run->size;
                return data + (size_t)from * run->size;
            }
        }
        uint32_t *head = &h->partial[plain][class];
        run->next = 0;
        if (*head) { run->block = *head; *head = h->blocks[*head - 1].link; continue; }
        uint32_t index = n_blocks(r, h, 1);
        h->recent -= N_BLOCK;  // Counted when its places are used.
        n_block *block = &h->blocks[index];
        block->kind = N_PLACES;
        block->plain = (uint8_t)plain;
        block->size = run->size;
        block->count = N_BLOCK / run->size;
        block->inverse = UINT_MAX / run->size + 1;
        for (uint32_t i = 0; i < N_MARK_WORDS; ++i) h->marks[index][i] = 0;
        run->block = index + 1;
    }
}
static inline void *n_take(n_ops *r, size_t size, int plain) {
    n_heap *h = r->heap;
    if (size > N_SMALL) return n_take_large(r, h, size, plain);
    uint32_t class = n_class(size);
    n_run *run = &h->runs[plain][class];
    char *value = run->free;
    if (value < run->limit) { run->free = value + run->size; return value; }
    return n_refill(r, h, class, plain);
}
#endif
static char *n_keep(n_ops *r, size_t size) { return (char *)n_take(r, size, 1); }
static const char *n_keep_text(n_ops *r, const char *data, size_t size) {
    char *text = n_keep(r, size + 1);
    N_C(memcpy)(text, data, size);
    text[size] = 0;
    return text;
}
// Texts of one ASCII character need no allocation.
#define N_4(n) {n}, {n + 1}, {n + 2}, {n + 3}
#define N_16(n) N_4(n), N_4(n + 4), N_4(n + 8), N_4(n + 12)
static const char n_characters[128][2] = {N_16(0), N_16(16), N_16(32), N_16(48), N_16(64), N_16(80), N_16(96), N_16(112)};
static const char *n_piece(n_ops *r, const char *data, size_t size) {
    if (size == 1 && (unsigned char)*data < 128) return n_characters[(unsigned char)*data];
    return size ? n_keep_text(r, data, size) : "";
}
static inline const char *n_concat(n_ops *r, const char *a, const char *b) {
    size_t x = N_C(strlen)(a), y = N_C(strlen)(b);
    char *text = n_keep(r, x + y + 1);
    N_C(memcpy)(text, a, x);
    N_C(memcpy)(text + x, b, y + 1);
    return text;
}
static const char *n_int_text(n_ops *r, long long value) {
    char digits[24];
    size_t at = sizeof(digits);
    unsigned long long rest = value < 0 ? 0ull - (unsigned long long)value : (unsigned long long)value;
    do digits[--at] = (char)('0' + rest % 10); while (rest /= 10);
    if (value < 0) digits[--at] = '-';
    return n_piece(r, digits + at, sizeof(digits) - at);
}
// Write the shortest digits that read back as the same Decimal into 32 bytes at text.
static size_t n_decimal_digits(n_ops *r, double value, char *text) {
    (void)r;
    if (value != value) { N_C(memcpy)(text, "nan", 4); return 3; }
    double size = value < 0 ? -value : value, scale = 1;
    // Most values are whole or have few places. A whole number below 2^53 divided by
    // such a power of ten is rounded once, as when its digits are read.
    for (int places = 0; places <= 6 && size >= 1e-4 && size < 1e15; ++places, scale *= 10) {
        double whole = size * scale + 0.5;
        if (whole >= 1e15) break;
        unsigned long long rest = (unsigned long long)whole;
        if ((double)rest / scale != size) continue;
        char digits[24];
        size_t at = sizeof(digits);
        for (int i = 0; i < places || rest; ++i, rest /= 10) {
            if (i == places && places) digits[--at] = '.';
            digits[--at] = (char)('0' + rest % 10);
        }
        if (size < 1) { digits[--at] = '.'; digits[--at] = '0'; }
        if (value < 0) digits[--at] = '-';
        size_t length = sizeof(digits) - at;
        N_C(memcpy)(text, digits + at, length);
        text[length] = 0;
        return length;
    }
    // Whole numbers below 1e17 have at most 17 digits and need no exponent.
    if (size < 1e17 && (double)(long long)value == value) return (size_t)N_C(snprintf)(text, 32, "%.0f", value);
    // Fifteen digits are always kept, except by the numbers closest to zero.
    for (int digits = size < 2.3e-308 ? 1 : 15;; ++digits) {
        size_t length = (size_t)N_C(snprintf)(text, 32, "%.*g", digits, value);
        if (digits >= 17 || N_C(strtod)(text, NULL) == value) return length;
    }
}
static const char *n_decimal_text(n_ops *r, double value) {
    char text[32];
    size_t length = n_decimal_digits(r, value, text);
    return n_piece(r, text, length);
}
static const char *n_places_text(n_ops *r, double value, int places) {
    char text[512];
    if (value != value) return "nan";
    return n_piece(r, text, (size_t)N_C(snprintf)(text, sizeof(text), "%.*f", places, value));
}
// List elements follow this header. Appending to a list whose length equals
// used extends the shared buffer. Older lists keep their own shorter length.
typedef struct { long long used, capacity; } n_buffer;
static void *n_list_alloc(n_ops *r, long long used, long long capacity, size_t element, int plain) {
    // The spare byte keeps a pointer just past the last element inside the buffer.
    size_t size = sizeof(n_buffer) + (size_t)capacity * element;
    n_buffer *b = (n_buffer *)n_take(r, size + 1, plain);
    b->used = used; b->capacity = capacity;
    // Old contents of unused elements would keep other values alive.
    if (!plain) for (char *p = (char *)(b + 1) + (size_t)used * element; p < (char *)b + size; p += 8) *(uint64_t *)(void *)p = 0;
    return b + 1;
}
static const char **n_split(n_ops *r, const char *text, const char *separator, long long *count) {
    size_t skip = N_C(strlen)(separator);
    long long length = skip ? 1 : 0, at = 0;
    if (skip) for (const char *hit = text; (hit = N_C(strstr)(hit, separator)); hit += skip) ++length;
    else for (const char *p = text; *p; ++p) length += (*p & 0xc0) != 0x80;
    *count = length;
    if (!length) return NULL;
    const char **pieces = (const char **)n_list_alloc(r, 0, length, sizeof(*pieces), 0);
    ((n_buffer *)(void *)pieces)[-1].used = length;
    if (skip) {
        for (const char *hit; (hit = N_C(strstr)(text, separator)); text = hit + skip) {
            const char *piece = n_piece(r, text, (size_t)(hit - text));
            N_SEEN(pieces);
            pieces[at++] = piece;
        }
        pieces[at] = n_piece(r, text, N_C(strlen)(text));
    } else while (*text) {
        size_t size = 1;
        while ((text[size] & 0xc0) == 0x80) ++size;
        const char *piece = n_piece(r, text, size);
        N_SEEN(pieces);
        pieces[at++] = piece;
        text += size;
    }
    return pieces;
}
static const char *n_join(n_ops *r, const char *const *pieces, long long count, const char *separator) {
    size_t size = 0, gap = N_C(strlen)(separator);
    for (long long i = 0; i < count; ++i) size += N_C(strlen)(pieces[i]) + (i ? gap : 0);
    char *text = n_keep(r, size + 1), *out = text;
    N_SEEN(pieces);
    for (long long i = 0; i < count; ++i) {
        if (i && gap) { N_C(memcpy)(out, separator, gap); out += gap; }
        for (const char *p = pieces[i]; *p;) *out++ = *p++;
    }
    *out = 0;
    return text;
}
#ifdef N_TABLE
// Entry points for the direct backend, where every element takes eight bytes
// and a list is a pointer to its length and its first element.
typedef struct { long long length, *data; } n_list;
N_OP(void *) n_op_alloc(n_ops *r, size_t size) { return n_take(r, size, 0); }
N_OP(const char *) n_op_concat(n_ops *r, const char *a, const char *b) { return n_concat(r, a, b); }
N_OP(const char *) n_op_int_text(n_ops *r, long long value) { return n_int_text(r, value); }
N_OP(const char *) n_op_decimal_text(n_ops *r, double *value) { return n_decimal_text(r, *value); }
N_OP(const char *) n_op_places_text(n_ops *r, double *value, long long places) { return n_places_text(r, *value, (int)places); }
N_OP(const char *) n_op_join_text(n_ops *r, n_list *list, const char *separator) {
    return n_join(r, (const char *const *)list->data, list->length, separator);
}
static n_list *n_new_list(n_ops *r, long long length, long long *data) {
    n_list *list = (n_list *)n_take(r, sizeof(n_list), 0);
    list->length = length;
    list->data = data;
    return list;
}
N_OP(n_list *) n_op_split_text(n_ops *r, const char *text, const char *separator) {
    long long length;
    const char **pieces = n_split(r, text, separator, &length);
    return n_new_list(r, length, (long long *)pieces);
}
static inline n_list *n_append(n_ops *r, n_list *list, long long value, int plain) {
    long long length = list->length, *data = list->data;
    n_buffer *b = length ? (n_buffer *)(void *)data - 1 : NULL;
    if (!b || b->used != length || b->used >= b->capacity) {
        data = (long long *)n_list_alloc(r, length, length < 2 ? 4 : length * 2, 8, plain);
        if (length) N_C(memcpy)(data, list->data, (size_t)length * 8);
        b = (n_buffer *)(void *)data - 1;
    }
    data[length] = value;
    b->used = length + 1;
    return n_new_list(r, length + 1, data);
}
N_OP(n_list *) n_op_append(n_ops *r, n_list *list, long long value) { return n_append(r, list, value, 0); }
// For elements that are not pointers, which need not be searched.
N_OP(n_list *) n_op_append_number(n_ops *r, n_list *list, long long value) { return n_append(r, list, value, 1); }
#endif
)NAVE";
}
