#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { char *key; long long value; } Entry;
typedef struct { Entry *entries; size_t used, room; } Map;
static uint64_t hash(const char *s) {
    uint64_t h = 14695981039346656037u;
    while (*s) h = (h ^ (unsigned char)*s++) * 1099511628211u;
    return h ^ h >> 32;
}
static Entry *place(Map *m, const char *key) {
    size_t at = hash(key) & (m->room - 1);
    while (m->entries[at].key && strcmp(m->entries[at].key, key)) at = (at + 1) & (m->room - 1);
    return &m->entries[at];
}
static long long *value(Map *m, const char *key) {
    if (m->used * 2 >= m->room) {
        Map grown = {NULL, m->used, m->room ? m->room * 2 : 16};
        grown.entries = calloc(grown.room, sizeof(Entry));
        for (size_t i = 0; i < m->room; ++i) if (m->entries[i].key) *place(&grown, m->entries[i].key) = m->entries[i];
        free(m->entries);
        *m = grown;
    }
    Entry *e = place(m, key);
    if (!e->key) { e->key = strdup(key); ++m->used; }
    return &e->value;
}
int main(void) {
    Map counts = {0};
    long long x = 1;
    char word[32];
    for (int i = 0; i < 1000000; ++i) {
        x = (x * 1103515245 + 12345) % 2147483648;
        snprintf(word, sizeof(word), "w%lld", x % 50000);
        ++*value(&counts, word);
    }
    printf("%lld\n", (long long)counts.used + *value(&counts, "w7"));
}
