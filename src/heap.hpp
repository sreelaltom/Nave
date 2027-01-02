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
    uint32_t large;             // Blocks for which large pages were requested.
    uint32_t low, unfit;        // No free block before low. No room for unfit blocks in a row.
    size_t recent, threshold;   // Bytes taken since the last collection, and the limit.
    uintptr_t *stack;           // The outer end of the stack.
    n_range *ranges;            // Values still to be searched.
    size_t depth, room;
    long long stress, countdown;
    int held;                   // Collection is off while values are outside the stack.
} n_heap;
// The slot of the last key that was searched in a map.
typedef struct { struct n_table *table; long long key; uint64_t hash, *slot; } n_found;
// Connections by place, the number of places in use, the place that was served
// last and the number of connections so far. A worker sets ready when it first waits for a request.
// The OpenSSL functions of crypto.hpp, or NULL.
#define N_NETWORK struct n_socket **sockets; int socket_top, turn; long long socket_count; struct n_tls *tls; volatile char *ready; struct n_crypto *crypto;
// The SQLite library or NULL, and the number of open databases.
#define N_DATABASE struct n_sqlite *sqlite; int databases;
#ifdef N_TABLE
struct n_ops;
typedef struct n_ops n_ops;
#define N_C(name) (r->name)
#define N_STREAM(name) (*r->name)
#define N_ERRNO (*r->error_number())
#include <dirent.h>
#include <netdb.h>
#include <poll.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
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
    int (*strcmp)(const char *, const char *);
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
    pid_t (*fork)(void);
    pid_t (*waitpid)(pid_t, int *, int);
    int (*waitid)(idtype_t, id_t, siginfo_t *, int);
    pid_t (*getpid)(void);
    pid_t (*getppid)(void);
    int (*kill)(pid_t, int);
    int (*prctl)(int, ...);
    long (*sysconf)(int);
    ssize_t (*getrandom)(void *, size_t, unsigned);
    n_heap *heap;
    const char *error;     // Message of the last failed operation, or NULL.
    FILE *streams[64];     // Open files. Stream numbers are indexes plus one.
    char *line;            // Buffer for reading lines.
    size_t line_size;
    n_found found;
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
    n_found found;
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
// What a program printed must have arrived, or its exit status says otherwise.
N_OP(void) n_op_finish(n_ops *r) {
    if (N_C(fflush)(N_STREAM(stdout)) || N_C(ferror)(N_STREAM(stdout))) n_stop(r, "cannot write the output");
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
    r->found.table = NULL;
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
#ifdef MADV_HUGEPAGE
    // Programs with much data ask for large pages, which are faster to get and to search.
    if (h->used > h->large && h->used >= 64) {
        uint32_t end = h->used > h->capacity / 4 ? h->capacity : h->used * 4, start = h->large ? h->large : h->used - count;
        N_C(madvise)(h->base + (size_t)start * N_BLOCK, (size_t)(end - start) * N_BLOCK, MADV_HUGEPAGE);
        h->large = end;
    }
#endif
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
// Words of a text, read from addresses that are multiples of eight, so that bytes
// after its end are on the same page.
#define N_ONES 0x0101010101010101ull
#define N_TOPS 0x8080808080808080ull
typedef uint64_t __attribute__((may_alias)) n_word;
static inline size_t n_length(const char *text) {
    const n_word *at = (const n_word *)(const void *)((uintptr_t)text & ~(uintptr_t)7);
    uint64_t skipped = (1ull << 8 * ((uintptr_t)text & 7)) - 1, word = *at | skipped;
    for (uint64_t zero;; word = *++at)
        if ((zero = (word - N_ONES) & ~word & N_TOPS)) return (size_t)((const char *)at + __builtin_ctzll(zero) / 8 - text);
}
// The number of characters, which is the number of bytes that do not continue one.
static long long n_text_size(const char *text) {
    size_t size = n_length(text), at = 0, continued = 0;
    for (uint64_t word; size - at >= 8; at += 8) {
        __builtin_memcpy(&word, text + at, 8);
        continued += ((word >> 7 & ~word >> 6 & N_ONES) * N_ONES) >> 56;
    }
    for (; at < size; ++at) continued += (text[at] & 0xc0) == 0x80;
    return (long long)(size - continued);
}
static inline char *n_copy(n_ops *r, char *to, const char *from, size_t size) {
    (void)r;
    if (size > 32) { N_C(memcpy)(to, from, size); return to + size; }
    // Two copies that may overlap cover every size.
    if (size >= 16) { __builtin_memcpy(to, from, 16); __builtin_memcpy(to + size - 16, from + size - 16, 16); }
    else if (size >= 8) { __builtin_memcpy(to, from, 8); __builtin_memcpy(to + size - 8, from + size - 8, 8); }
    else if (size >= 4) { __builtin_memcpy(to, from, 4); __builtin_memcpy(to + size - 4, from + size - 4, 4); }
    else for (size_t i = 0; i < size; ++i) to[i] = from[i];
    return to + size;
}
static inline int n_digits(unsigned long long value) {
    int count = 1;
    for (; value >= 10000; value /= 10000) count += 4;
    return count + (value >= 10) + (value >= 100) + (value >= 1000);
}
static inline void n_write_digits(char *end, unsigned long long value) {
    static const char pairs[] = "0001020304050607080910111213141516171819202122232425262728293031323334353637383940414243444546474849"
                                "5051525354555657585960616263646566676869707172737475767778798081828384858687888990919293949596979899";
    for (; value >= 100; value /= 100) { end -= 2; __builtin_memcpy(end, pairs + value % 100 * 2, 2); }
    if (value >= 10) __builtin_memcpy(end - 2, pairs + value * 2, 2); else end[-1] = (char)('0' + value);
}
static size_t n_decimal_digits(n_ops *r, double value, char *text);
// Bytes of a text as a JSON string, and the function that writes them. Most
// characters need no escape.
static inline size_t n_quoted_size(const char *text) {
    size_t size = 2;
    for (const unsigned char *at = (const unsigned char *)text; *at; ++at) {
        unsigned char c = *at;
        if (c >= 32 && c != '"' && c != '\\') ++size;
        else size += c == '"' || c == '\\' || c == '\n' || c == '\t' || c == '\r' ? 2 : 6;
    }
    return size;
}
static char *n_write_quoted(char *to, const char *s) {
    *to++ = '"';
    for (; *s; ++s) {
        unsigned char c = (unsigned char)*s;
        if (c >= 32 && c != '"' && c != '\\') { *to++ = (char)c; continue; }
        *to++ = '\\';
        if (c >= 32) *to++ = (char)c;
        else if (c == '\n') *to++ = 'n';
        else if (c == '\t') *to++ = 't';
        else if (c == '\r') *to++ = 'r';
        else {
            *to++ = 'u'; *to++ = '0'; *to++ = '0';
            *to++ = (char)('0' + (c >> 4));
            *to++ = "0123456789abcdef"[c & 15];
        }
    }
    *to++ = '"';
    return to;
}
// Join values in one step. Their kinds are replaced by sizes.
enum { N_PART_TEXT, N_PART_NUMBER, N_PART_QUOTED, N_PART_DECIMAL, N_PART_JSON_DECIMAL };
typedef struct { long long kind, value; } n_part;
static const char *n_concat_parts(n_ops *r, n_part *parts, long long count) {
    size_t size = 0;
    char decimals[96], *more = decimals;
    for (long long i = 0; i < count; ++i) {
        long long value = parts[i].value;
        size_t length;
        if (parts[i].kind == N_PART_TEXT) length = n_length((const char *)(uintptr_t)value);
        else if (parts[i].kind == N_PART_NUMBER) length = (size_t)n_digits(value < 0 ? 0ull - (unsigned long long)value : (unsigned long long)value) + (value < 0);
        else if (parts[i].kind == N_PART_QUOTED) length = n_quoted_size((const char *)(uintptr_t)value);
        else {
            // Keep the digits for the second step, in a new text when there is no more room.
            double number;
            __builtin_memcpy(&number, &value, 8);
            if (parts[i].kind == N_PART_JSON_DECIMAL && number - number != 0) { parts[i].value = (long long)(uintptr_t)"null"; length = 4; }
            else {
                char *digits = more + 32 <= decimals + sizeof(decimals) ? more : n_keep(r, 32);
                if (digits == more) more += 32;
                length = n_decimal_digits(r, number, digits);
                parts[i].value = (long long)(uintptr_t)digits;
            }
            parts[i].kind = N_PART_TEXT;
        }
        size += length;
        parts[i].kind |= (long long)(length << 3);
    }
    if (!size) return "";
    char *text = n_keep(r, size + 1), *out = text;
    for (long long i = 0; i < count; ++i) {
        long long value = parts[i].value, kind = parts[i].kind & 7;
        size_t length = (size_t)parts[i].kind >> 3;
        if (kind == N_PART_TEXT) out = n_copy(r, out, (const char *)(uintptr_t)value, length);
        else if (kind == N_PART_NUMBER) {
            if (value < 0) *out = '-';
            out += length;
            n_write_digits(out, value < 0 ? 0ull - (unsigned long long)value : (unsigned long long)value);
        } else out = n_write_quoted(out, (const char *)(uintptr_t)value);
    }
    *out = 0;
    return text;
}
static inline const char *n_concat(n_ops *r, const char *a, const char *b) {
    size_t x = N_C(strlen)(a), y = N_C(strlen)(b);
    char *text = n_keep(r, x + y + 1);
    N_C(memcpy)(text, a, x);
    N_C(memcpy)(text + x, b, y + 1);
    return text;
}
static const char *n_int_text(n_ops *r, long long value) {
    if (value >= 0 && value < 10) return n_characters['0' + value];
    n_part part = {1, value};
    return n_concat_parts(r, &part, 1);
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
// A list of numbers or texts as operations see it in both backends.
typedef struct { long long length, *data; } n_span;
static n_span n_count_list(n_ops *r, long long start, long long stop) {
    n_span out = {0, NULL};
    if (start >= stop) return out;
    if ((unsigned long long)stop - (unsigned long long)start > 1ull << 40) n_stop(r, "allocation failed");
    out.length = stop - start;
    out.data = (long long *)n_list_alloc(r, out.length, out.length, 8, 1);
    for (long long i = 0; i < out.length; ++i) out.data[i] = start + i;
    return out;
}
// Sort numbers by eleven bits at a time, from the lowest, or merge a few of them.
static n_span n_sort_numbers(n_ops *r, n_span in) {
    const long long count = in.length;
    long long sorted = 1;
    while (sorted < count && in.data[sorted - 1] <= in.data[sorted]) ++sorted;
    if (sorted >= count) return in;
    long long *from = (long long *)n_list_alloc(r, count, count, 8, 1), *to = (long long *)n_list_alloc(r, count, count, 8, 1);
    long long low = in.data[0], high = low;
    N_SEEN(in.data);
    for (long long i = 0; i < count; ++i) {
        long long value = from[i] = in.data[i];
        if (value < low) low = value;
        if (value > high) high = value;
    }
    unsigned long long range = (unsigned long long)high - (unsigned long long)low;
    if (count < 600) {
        for (long long i = 0; i < count; i += 12) for (long long j = i + 1; j < i + 12 && j < count; ++j) {
            long long value = from[j], at = j;
            for (; at > i && from[at - 1] > value; --at) from[at] = from[at - 1];
            from[at] = value;
        }
        for (long long run = 12; run < count; run *= 2) {
            for (long long i = 0; i < count; i += 2 * run) {
                long long middle = i + run < count ? i + run : count, end = i + 2 * run < count ? i + 2 * run : count;
                long long a = i, b = middle, at = i;
                while (a < middle && b < end) { long long x = from[a], y = from[b]; int later = y < x; to[at++] = later ? y : x; a += !later; b += later; }
                while (a < middle) to[at++] = from[a++];
                while (b < end) to[at++] = from[b++];
            }
            long long *swap = from; from = to; to = swap;
        }
    } else {
        if (count >= UINT_MAX) n_stop(r, "allocation failed");
        int passes = 1;
        while (passes < 6 && range >> 11 * passes) ++passes;
        uint32_t *all = (uint32_t *)n_take(r, (size_t)passes * 2048 * sizeof(uint32_t), 1);
        for (int i = 0; i < passes * 2048; ++i) all[i] = 0;
        for (long long i = 0; i < count; ++i) {
            unsigned long long value = from[i] = (long long)((unsigned long long)from[i] - (unsigned long long)low);
            for (int pass = 0; pass < passes; ++pass, value >>= 11) ++all[pass * 2048 + (value & 2047)];
        }
        for (int pass = 0; pass < passes; ++pass) {
            uint32_t *places = all + pass * 2048, at = 0;
            const int shift = 11 * pass;
            for (int i = 0; i < 2048; ++i) { uint32_t next = at + places[i]; places[i] = at; at = next; }
            if (pass == passes - 1) for (long long i = 0; i < count; ++i) to[places[(unsigned long long)from[i] >> shift & 2047]++] = (long long)((unsigned long long)from[i] + (unsigned long long)low);
            else for (long long i = 0; i < count; ++i) to[places[(unsigned long long)from[i] >> shift & 2047]++] = from[i];
            long long *swap = from; from = to; to = swap;
        }
    }
    n_span out = {count, from};
    return out;
}
// Sort texts by code points, which is the order of their bytes. The first eight
// bytes of each text are compared as one number.
typedef struct { uint64_t start; long long text; } n_key;
static inline int n_later(n_ops *r, const n_key *a, const n_key *b) {
    (void)r;
    if (a->start != b->start) return a->start > b->start;
    return a->start & 255 && N_C(strcmp)((const char *)(uintptr_t)a->text + 8, (const char *)(uintptr_t)b->text + 8) > 0;
}
static n_span n_sort_texts(n_ops *r, n_span in) {
    const long long count = in.length;
    if (count < 2) return in;
    n_key *from = (n_key *)n_list_alloc(r, count, count, sizeof(n_key), 1), *to = (n_key *)n_list_alloc(r, count, count, sizeof(n_key), 1);
    for (long long i = 0; i < count; ++i) {
        N_SEEN(in.data);
        const char *text = (const char *)(uintptr_t)in.data[i];
        uint64_t start = 0;
        for (int at = 0; at < 8 && text[at]; ++at) start |= (uint64_t)(unsigned char)text[at] << (56 - 8 * at);
        from[i].start = start; from[i].text = in.data[i];
    }
    for (long long i = 0; i < count; i += 8) for (long long j = i + 1; j < i + 8 && j < count; ++j) {
        n_key value = from[j];
        long long at = j;
        for (; at > i && n_later(r, &from[at - 1], &value); --at) from[at] = from[at - 1];
        from[at] = value;
    }
    for (long long run = 8; run < count; run *= 2) {
        for (long long i = 0; i < count; i += 2 * run) {
            long long middle = i + run < count ? i + run : count, end = i + 2 * run < count ? i + 2 * run : count;
            long long a = i, b = middle, at = i;
            while (a < middle && b < end) to[at++] = n_later(r, &from[a], &from[b]) ? from[b++] : from[a++];
            while (a < middle) to[at++] = from[a++];
            while (b < end) to[at++] = from[b++];
        }
        n_key *swap = from; from = to; to = swap;
    }
    n_span out = {count, (long long *)n_list_alloc(r, 0, count, 8, 0)};
    ((n_buffer *)(void *)out.data)[-1].used = count;
    N_SEEN(from);
    for (long long i = 0; i < count; ++i) out.data[i] = from[i].text;
    N_SEEN(in.data);
    return out;
}
// The pieces of a text. Short ones share the memory of a part of its copy, in
// which ends replace separators, so that each needs no memory of its own.
enum { N_SHARED = 1000 };
typedef struct { char *copy; const char *start, *end; } n_shared;
static inline const char *n_share(n_ops *r, n_shared *s, const char *piece, const char *stop, const char *end) {
    if (stop >= s->end) {
        size_t size = (size_t)(stop - piece) + 1, left = (size_t)(end - piece) + 1;
        if (size < N_SHARED) size = left < N_SHARED ? left : N_SHARED;
        s->copy = n_keep(r, size);
        N_C(memcpy)(s->copy, piece, size);
        s->start = piece;
        s->end = piece + size;
    }
    s->copy[stop - s->start] = 0;
    return s->copy + (piece - s->start);
}
// A mark in the top bit of each byte of a word that is c.
static inline uint64_t n_bytes_like(uint64_t word, uint64_t c) {
    word ^= c * N_ONES;
    return ~(((word & ~N_TOPS) + ~N_TOPS) | word | ~N_TOPS);
}
static const char **n_split(n_ops *r, const char *text, const char *separator, long long *count) {
    const size_t skip = N_C(strlen)(separator), size = N_C(strlen)(text);
    const char *const end = text + size;
    const unsigned char mark = (unsigned char)*separator;
    long long length = skip ? 1 : 0, at = 0;
    size_t i = 0;
    uint64_t word;
    if (skip == 1) {
        for (; size - i >= 8; i += 8) { __builtin_memcpy(&word, text + i, 8); length += n_count(n_bytes_like(word, mark)); }
        for (; i < size; ++i) length += (unsigned char)text[i] == mark;
    } else if (skip) for (const char *hit = text; (hit = N_C(strstr)(hit, separator)); hit += skip) ++length;
    else length = n_text_size(text);
    *count = length;
    if (!length) return NULL;
    const char **pieces = (const char **)n_list_alloc(r, 0, length, sizeof(*pieces), 0);
    ((n_buffer *)(void *)pieces)[-1].used = length;
    n_shared shared = {NULL, text, text};
    const char *piece = text, *hit;
    N_SEEN(text);
    if (skip == 1) {
        for (i = 0; i < size; i += 8) {
            if (size - i >= 8) __builtin_memcpy(&word, text + i, 8);
            else { word = 0; for (size_t j = i; j < size; ++j) word |= (uint64_t)(unsigned char)text[j] << 8 * (j - i); }
            for (uint64_t marks = n_bytes_like(word, mark); marks; marks &= marks - 1) {
                hit = text + i + __builtin_ctzll(marks) / 8;
                const char *made = n_share(r, &shared, piece, hit, end);
                N_SEEN(pieces);
                pieces[at++] = made;
                piece = hit + 1;
            }
        }
    } else if (skip) for (; (hit = N_C(strstr)(piece, separator)); piece = hit + skip) {
        const char *made = n_share(r, &shared, piece, hit, end);
        N_SEEN(pieces);
        pieces[at++] = made;
    } else {
        for (; *piece; piece += i) {
            for (i = 1; (piece[i] & 0xc0) == 0x80;) ++i;
            const char *made = n_piece(r, piece, i);
            N_SEEN(pieces);
            pieces[at++] = made;
        }
        return pieces;
    }
    const char *made = n_share(r, &shared, piece, end, end);
    N_SEEN(pieces);
    pieces[at] = made;
    return pieces;
}
static const char *n_join(n_ops *r, const char *const *pieces, long long count, const char *separator) {
    const size_t gap = n_length(separator);
    size_t size = count ? gap * (size_t)(count - 1) : 0;
    for (long long i = 0; i < count; ++i) size += n_length(pieces[i]);
    char *text = n_keep(r, size + 1), *out = text;
    N_SEEN(pieces);
    for (long long i = 0; i < count; ++i) {
        if (i && gap == 1) *out++ = *separator;
        else if (i) out = n_copy(r, out, separator, gap);
        out = n_copy(r, out, pieces[i], n_length(pieces[i]));
    }
    *out = 0;
    return text;
}
// A list of numbers as text with a separator.
static const char *n_join_numbers(n_ops *r, n_span list, const char *separator) {
    const size_t gap = n_length(separator);
    size_t size = 0;
    for (long long i = 0; i < list.length; ++i) {
        long long value = list.data[i];
        size += (size_t)n_digits(value < 0 ? 0ull - (unsigned long long)value : (unsigned long long)value) + (value < 0) + (i ? gap : 0);
    }
    char *text = n_keep(r, size + 1), *out = text;
    N_SEEN(list.data);
    for (long long i = 0; i < list.length; ++i) {
        long long value = list.data[i];
        unsigned long long positive = value < 0 ? 0ull - (unsigned long long)value : (unsigned long long)value;
        if (i) out = n_copy(r, out, separator, gap);
        if (value < 0) *out++ = '-';
        out += n_digits(positive);
        n_write_digits(out, positive);
    }
    *out = 0;
    return text;
}
// The start of a part in a text, or NULL, and the parts of a text by position.
static const char *n_find(n_ops *r, const char *text, const char *part) { (void)r; return N_C(strstr)(text, part); }
static long long n_index_of(n_ops *r, const char *text, const char *part) {
    const char *hit = n_find(r, text, part);
    long long before = 0;
    if (!hit) return -1;
    for (; text < hit; ++text) before += (*text & 0xc0) != 0x80;
    return before;
}
static int n_starts_with(const char *text, const char *start) {
    while (*start && *text == *start) { ++text; ++start; }
    return !*start;
}
static int n_ends_with(const char *text, const char *end) {
    size_t size = n_length(text), part = n_length(end);
    return part <= size && n_starts_with(text + (size - part), end);
}
// Characters of a text from a position on. Positions outside it are ignored.
static const char *n_slice(n_ops *r, const char *text, long long start, long long length) {
    const char *from;
    if (start < 0) {
        // Written so that no step overflows.
        if (length <= 0 || length <= 0 - (start + 1)) return "";
        length = length + start;
        start = 0;
    }
    if (length <= 0) return "";
    for (; start && *text; --start) do ++text; while ((*text & 0xc0) == 0x80);
    from = text;
    for (; length && *text; --length) do ++text; while ((*text & 0xc0) == 0x80);
    return n_piece(r, from, (size_t)(text - from));
}
static const char *n_trim(n_ops *r, const char *text, long long ends) {
#define N_IS_SPACE(c) ((c) == ' ' || (c) == '\t' || (c) == '\n' || (c) == '\r')
    if (ends & 1) while (N_IS_SPACE(*text)) ++text;
    size_t size = n_length(text);
    if (ends & 2) while (size && N_IS_SPACE(text[size - 1])) --size;
    return n_piece(r, text, size);
}
// A map is a version of a table that only grows, as a list is a length of its buffer.
// Each change adds an entry that hides the one before it with the same key. Entries
// from version on belong to newer maps. A full table, or a change to an older map,
// copies what is visible. Keys keep the order in which they were first added.
// A map that nothing else refers to gets new values in the entries themselves.
enum { N_TEXT_KEYS = 1, N_PLAIN_ENTRIES = 2 };  // A kind of map. Plain ones hold no pointers.
#define N_REMOVED 0x80000000u
typedef struct {
    long long key;
    uint32_t older, first;      // Previous entry of the key plus one. Entry that set its place.
} n_entry;                      // The value follows.
typedef struct n_table {
    long long used, capacity;
    size_t stride;              // Bytes of an entry. Entries follow the table.
    uint64_t *hashes, *slots;   // A slot has the newest entry of a key plus one, below half of its hash.
    uint64_t mask;
} n_table;
typedef struct { long long length, version; n_table *table; } n_map;
static inline n_entry *n_map_entry_at(const n_table *t, long long entry) {
    return (n_entry *)(void *)((char *)(uintptr_t)(t + 1) + (size_t)entry * t->stride);
}
static inline void *n_map_value(const n_table *t, long long entry) { return n_map_entry_at(t, entry) + 1; }
static inline uint64_t n_mix(uint64_t a, uint64_t b) {
    unsigned __int128 product = (unsigned __int128)a * b;
    return (uint64_t)product ^ (uint64_t)(product >> 64);
}
// The start differs in each run, so that input cannot be chosen to make keys collide.
static uint64_t n_hash(n_ops *r, long long key, int text) {
#ifdef N_PLAIN
    uint64_t hash = (uint64_t)(uintptr_t)r * 0x9e3779b97f4a7c15ull;
#else
    uint64_t hash = (uint64_t)(uintptr_t)r->heap->base * 0x9e3779b97f4a7c15ull;
#endif
    if (!text) return n_mix((uint64_t)key ^ 0xa0761d6478bd642full, hash ^ 0xe7037ed1a0b428dbull);
    // Take eight bytes at a time, up to the word with the end.
    const char *s = (const char *)(uintptr_t)key;
    size_t size = n_length(s), at = 0;
    for (uint64_t part; size - at >= 8; at += 8) {
        __builtin_memcpy(&part, s + at, 8);
        hash = n_mix(part ^ 0xa0761d6478bd642full, hash ^ 0xe7037ed1a0b428dbull);
    }
    uint64_t rest = size;
    for (; at < size; ++at) rest = rest << 8 | (unsigned char)s[at];
    return n_mix(rest ^ 0x8ebc6af09c88c6e3ull, hash ^ 0x589965cc75374cc3ull);
}
static int n_equal(const char *a, const char *b) {
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}
// The slot of a key, or the empty slot where it belongs. Numbers first try the place
// for their value, so that numbers near each other are near in memory. Others that
// want the same place go by their hash, so that chosen numbers cannot collide for long.
static inline uint64_t *n_map_slot(const n_table *t, long long key, uint64_t hash, int text) {
    uint64_t at = text ? hash & t->mask : (uint64_t)key & t->mask;
    for (int direct = !text;; direct = 0) {
        uint64_t slot = t->slots[at];
        if (!slot) return &t->slots[at];
        if (!((slot ^ hash) >> 32)) {
            long long other = n_map_entry_at(t, (long long)(uint32_t)slot - 1)->key;
            if (other == key || (text && n_equal((const char *)(uintptr_t)other, (const char *)(uintptr_t)key))) return &t->slots[at];
        }
        at = (direct ? hash : at + 1) & t->mask;
    }
}
// A change often follows a search for the same key. Values never move, and a collection
// clears this, so equal addresses are equal texts.
static inline uint64_t *n_map_search(n_ops *r, n_table *t, long long key, int text) {
    if (r->found.table == t && r->found.key == key) return r->found.slot;
    uint64_t hash = n_hash(r, key, text);
    r->found.slot = n_map_slot(t, key, hash, text);
    r->found.table = t;
    r->found.key = key;
    r->found.hash = hash;
    return r->found.slot;
}
// The entry that a map shows for a slot, or -1.
static inline long long n_map_visible(const n_map *m, uint64_t slot) {
    long long entry = (long long)(uint32_t)slot - 1;
    while (entry >= m->version) entry = (long long)(n_map_entry_at(m->table, entry)->older & ~N_REMOVED) - 1;
    return entry < 0 || n_map_entry_at(m->table, entry)->older & N_REMOVED ? -1 : entry;
}
static const void *n_map_find(n_ops *r, n_map m, long long key, int kind) {
    if (!m.length) return NULL;
    long long entry = n_map_visible(&m, *n_map_search(r, m.table, key, kind & N_TEXT_KEYS));
    N_SEEN(m.table);
    return entry < 0 ? NULL : n_map_value(m.table, entry);
}
// The entry with the value of the key whose place is at, or -1 if at is not such a place.
static long long n_map_place(const n_map *m, long long at, int text) {
    const n_table *t = m->table;
    if (n_map_entry_at(t, at)->first != (uint32_t)at) return -1;
    if (m->length == m->version) return at;  // No entry hides another.
    long long entry = n_map_visible(m, *n_map_slot(t, n_map_entry_at(t, at)->key, t->hashes[at], text));
    return entry >= 0 && n_map_entry_at(t, entry)->first == (uint32_t)at ? entry : -1;
}
static void n_map_write(n_ops *r, n_table *t, uint64_t *slot, long long key, uint64_t hash, const void *value, size_t size) {
    (void)r;
    uint32_t older = (uint32_t)*slot, entry = (uint32_t)t->used++;
    n_entry *e = n_map_entry_at(t, entry);
    e->key = key;
    if (value && size == 8) __builtin_memcpy(e + 1, value, 8);
    else if (value) N_C(memcpy)(e + 1, value, size);
    t->hashes[entry] = hash;
    e->first = older && !(n_map_entry_at(t, older - 1)->older & N_REMOVED) ? n_map_entry_at(t, older - 1)->first : entry;
    e->older = older | (value ? 0 : N_REMOVED);
    *slot = hash >> 32 << 32 | (entry + 1);
}
static void n_zero(void *data, size_t size) { for (uint64_t *p = (uint64_t *)data, *end = p + size / 8; p < end; ++p) *p = 0; }
N_SLOW static n_table *n_map_copy(n_ops *r, const n_map *m, size_t value, int kind) {
    const long long capacity = m->length * 2 + 8;
    uint64_t slots = 16;
    if (capacity >= 0x40000000) n_stop(r, "allocation failed");
    while ((long long)slots < capacity + capacity / 2) slots *= 2;
    const size_t stride = sizeof(n_entry) + ((value + 7) & ~(size_t)7), size = sizeof(n_table) + (size_t)capacity * stride;
    const size_t side = ((size_t)capacity + slots) * 8;
    const int plain = (kind & N_PLAIN_ENTRIES) != 0;
    // Hashes would look like pointers, so they are apart from entries that are searched.
    n_table *t = (n_table *)n_take(r, size + (plain ? side : 0), plain);
    if (!plain) n_zero(t, size);  // Old contents would keep other values alive.
    uint64_t *hashes = plain ? (uint64_t *)(void *)((char *)t + size) : NULL;
    if (!plain) hashes = (uint64_t *)n_take(r, side, 1);
    t->used = 0;
    t->capacity = capacity;
    t->stride = stride;
    t->hashes = hashes;
    t->slots = hashes + capacity;
    t->mask = slots - 1;
    n_zero(t->slots, slots * 8);
    const n_table *from = m->table;
    if (from) for (long long i = 0; i < m->version; ++i) {
        long long entry = n_map_place(m, i, kind & N_TEXT_KEYS), key = n_map_entry_at(from, i)->key;
        if (entry < 0) continue;
        uint64_t hash = from->hashes[i], at = (kind & N_TEXT_KEYS ? hash : (uint64_t)key) & t->mask;
        if (t->slots[at]) for (at = hash & t->mask; t->slots[at];) at = (at + 1) & t->mask;
        n_map_write(r, t, &t->slots[at], key, hash, n_map_value(from, entry), value);
    }
    N_SEEN(from);
    return t;
}
// The map with a key set to a value, or removed when value is NULL. Nothing else
// refers to a map that is alone.
static inline n_map n_map_change(n_ops *r, n_map m, long long key, const void *value, size_t size, int kind, int alone) {
    const int text = kind & N_TEXT_KEYS;
    uint64_t *slot = m.table ? n_map_search(r, m.table, key, text) : NULL;
    long long entry = slot ? n_map_visible(&m, *slot) : -1;
    if (!value && entry < 0) return m;
    if (alone && value && entry >= 0 && m.table->used == m.version) {
        if (size == 8) __builtin_memcpy(n_map_value(m.table, entry), value, 8);
        else N_C(memcpy)(n_map_value(m.table, entry), value, size);
        N_SEEN(m.table);
        return m;
    }
    uint64_t hash = slot ? r->found.hash : n_hash(r, key, text);
    if (!m.table || m.table->used != m.version || m.version == m.table->capacity) {
        m.table = n_map_copy(r, &m, size, kind);
        slot = n_map_slot(m.table, key, hash, text);
    }
    n_map_write(r, m.table, slot, key, hash, value, size);
    r->found.table = NULL;  // An empty slot that was found for another key may be taken now.
    m.version = m.table->used;
    m.length += (value != NULL) - (entry >= 0);
    N_SEEN(key);
    return m;
}
// The keys of a map, or its values when they take eight bytes, in an element buffer.
static long long *n_map_list(n_ops *r, n_map m, int kind, int values) {
    if (!m.length) return NULL;
    long long *data = (long long *)n_list_alloc(r, m.length, m.length, 8, !values && !(kind & N_TEXT_KEYS)), count = 0;
    n_zero(data, (size_t)m.length * 8);
    for (long long i = 0; i < m.version; ++i) {
        long long entry = n_map_place(&m, i, kind & N_TEXT_KEYS);
        if (entry >= 0) data[count++] = values ? *(long long *)n_map_value(m.table, entry) : n_map_entry_at(m.table, i)->key;
    }
    N_SEEN(m.table);
    return data;
}
static void n_map_missing(n_ops *r, long long key, int kind, const char *location) {
    char message[512];
    if (kind & N_TEXT_KEYS) N_C(snprintf)(message, sizeof(message), "nave:%s: the map has no key \"%.200s\"\n", location, (const char *)(uintptr_t)key);
    else N_C(snprintf)(message, sizeof(message), "nave:%s: the map has no key %lld\n", location, key);
    N_C(fflush)(NULL);
    N_C(fwrite)(message, 1, N_C(strlen)(message), N_STREAM(stderr));
    N_C(exit)(1);
}
#ifdef N_TABLE
// Entry points for the direct backend, where every element takes eight bytes
// and a list is a pointer to its length and its first element.
typedef n_span n_list;
// Compiled units take places of up to 256 bytes themselves, from the first 16 sizes.
_Static_assert(offsetof(n_heap, runs) == 0 && sizeof(n_run) == 32 && N_CLASSES == 40, "native_units.hpp expects this layout");
N_OP(void *) n_op_alloc(n_ops *r, size_t size, int plain) { return n_take(r, size, plain); }
N_OP(const char *) n_op_concat_many(n_ops *r, n_part *parts, long long count) { return n_concat_parts(r, parts, count); }
// Up to four parts. Each has three bits for its kind in info, and the count follows.
N_OP(const char *) n_op_concat_few(n_ops *r, long long a, long long b, long long c, long long d, long long info) {
    n_part parts[4] = {{info & 7, a}, {info >> 3 & 7, b}, {info >> 6 & 7, c}, {info >> 9 & 7, d}};
    return n_concat_parts(r, parts, info >> 12);
}
N_OP(long long) n_op_text_size(n_ops *r, const char *text) { (void)r; return n_text_size(text); }
N_OP(int) n_op_text_differs(n_ops *r, const char *a, const char *b) { (void)r; return !n_equal(a, b); }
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
static n_list *n_of_span(n_ops *r, n_span list) { return n_new_list(r, list.length, list.data); }
N_OP(n_list *) n_op_range_int(n_ops *r, long long start, long long stop) { return n_of_span(r, n_count_list(r, start, stop)); }
N_OP(n_list *) n_op_sort_int(n_ops *r, n_list *list) { return n_of_span(r, n_sort_numbers(r, *list)); }
N_OP(n_list *) n_op_sort_text(n_ops *r, n_list *list) { return n_of_span(r, n_sort_texts(r, *list)); }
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
// The same for a list that nothing else refers to.
N_OP(n_list *) n_op_append_own(n_ops *r, n_list *list, long long value) { *list = *n_append(r, list, value, 0); return list; }
N_OP(n_list *) n_op_append_number_own(n_ops *r, n_list *list, long long value) { *list = *n_append(r, list, value, 1); return list; }
N_OP(n_map *) n_op_map_new(n_ops *r) {
    n_map *m = (n_map *)n_take(r, sizeof(*m), 0);
    n_zero(m, sizeof(*m));
    return m;
}
static n_map *n_new_map(n_ops *r, n_map value) {
    n_map *m = (n_map *)n_take(r, sizeof(*m), 0);
    *m = value;
    return m;
}
N_OP(n_map *) n_op_map_put(n_ops *r, n_map *m, long long key, long long value, int kind) {
    return n_new_map(r, n_map_change(r, *m, key, &value, 8, kind, 0));
}
// The same for a map that nothing else refers to.
N_OP(n_map *) n_op_map_put_own(n_ops *r, n_map *m, long long key, long long value, int kind) {
    *m = n_map_change(r, *m, key, &value, 8, kind, 1);
    return m;
}
N_OP(n_map *) n_op_map_remove_own(n_ops *r, n_map *m, long long key, int kind) {
    *m = n_map_change(r, *m, key, NULL, 8, kind, 1);
    return m;
}
N_OP(n_map *) n_op_map_remove(n_ops *r, n_map *m, long long key, int kind) {
    return n_new_map(r, n_map_change(r, *m, key, NULL, 8, kind, 0));
}
N_OP(const void *) n_op_map_find(n_ops *r, n_map *m, long long key, int kind) { return n_map_find(r, *m, key, kind); }
N_OP(long long) n_op_map_at(n_ops *r, n_map *m, long long key, int kind, const char *location) {
    const void *value = n_map_find(r, *m, key, kind);
    if (!value) { n_map_missing(r, key, kind, location); return 0; }
    return *(const long long *)value;
}
N_OP(n_list *) n_op_map_keys(n_ops *r, n_map *m, int kind) { return n_new_list(r, m->length, n_map_list(r, *m, kind, 0)); }
N_OP(n_list *) n_op_map_values(n_ops *r, n_map *m, int kind) { return n_new_list(r, m->length, n_map_list(r, *m, kind, 1)); }
#else
N_OP(n_span) n_op_range_int(n_ops *r, long long start, long long stop) { return n_count_list(r, start, stop); }
N_OP(n_span) n_op_sort_int(n_ops *r, n_span list) { return n_sort_numbers(r, list); }
N_OP(n_span) n_op_sort_text(n_ops *r, n_span list) { return n_sort_texts(r, list); }
#endif
)NAVE";
}
