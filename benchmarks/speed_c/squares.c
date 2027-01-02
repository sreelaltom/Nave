#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
typedef struct { long long key, value; int used; } Entry;
typedef struct { Entry *entries; size_t used, room; } Map;
static Entry *place(Map *m, long long key) {
    uint64_t h = (uint64_t)key * 0x9e3779b97f4a7c15u;
    size_t at = (h ^ h >> 32) & (m->room - 1);
    while (m->entries[at].used && m->entries[at].key != key) at = (at + 1) & (m->room - 1);
    return &m->entries[at];
}
static long long *value(Map *m, long long key) {
    if (m->used * 2 >= m->room) {
        Map grown = {NULL, m->used, m->room ? m->room * 2 : 16};
        grown.entries = calloc(grown.room, sizeof(Entry));
        for (size_t i = 0; i < m->room; ++i) if (m->entries[i].used) *place(&grown, m->entries[i].key) = m->entries[i];
        free(m->entries);
        *m = grown;
    }
    Entry *e = place(m, key);
    if (!e->used) { e->used = 1; e->key = key; ++m->used; }
    return &e->value;
}
int main(void) {
    Map squares = {0};
    long long total = 0;
    for (long long i = 0; i < 1000000; ++i) *value(&squares, i * 7) = i;
    for (long long i = 0; i < 1000000; ++i) total += *value(&squares, i * 7);
    printf("%lld\n", total);
}
