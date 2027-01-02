#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { long long id; char *name; long long *tags; int count; } Item;
typedef struct { char *data; size_t used, room; } Text;
static void add(Text *t, const char *s, size_t size) {
    while (t->used + size > t->room) t->data = realloc(t->data, t->room = t->room * 2 + 64);
    memcpy(t->data + t->used, s, size);
    t->used += size;
}
static void add_number(Text *t, long long n) { char s[32]; add(t, s, snprintf(s, sizeof(s), "%lld", n)); }
static void add_string(Text *t, const char *s) {
    add(t, "\"", 1);
    for (; *s; ++s) {
        char code[8];
        if (*s == '"' || *s == '\\') { add(t, "\\", 1); add(t, s, 1); }
        else if ((unsigned char)*s < 32) add(t, code, snprintf(code, sizeof(code), "\\u%04x", *s));
        else add(t, s, 1);
    }
    add(t, "\"", 1);
}
int main(void) {
    Item *items = malloc(200000 * sizeof(*items));
    for (int i = 0; i < 200000; ++i) {
        char name[32];
        snprintf(name, sizeof(name), "item %d", i);
        long long *tags = malloc(2 * sizeof(*tags));
        tags[0] = i; tags[1] = 1;
        items[i] = (Item){i, strdup(name), tags, 2};
    }
    Text t = {0};
    add(&t, "[", 1);
    for (int i = 0; i < 200000; ++i) {
        if (i) add(&t, ",", 1);
        add(&t, "{\"id\":", 6); add_number(&t, items[i].id);
        add(&t, ",\"name\":", 8); add_string(&t, items[i].name);
        add(&t, ",\"tags\":[", 9);
        for (int j = 0; j < items[i].count; ++j) { if (j) add(&t, ",", 1); add_number(&t, items[i].tags[j]); }
        add(&t, "]}", 2);
    }
    add(&t, "]", 1);
    printf("%zu\n", t.used);
}
