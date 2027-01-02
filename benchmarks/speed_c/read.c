// A small JSON reader that keeps every value, as the other languages do.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct Value { char kind; char *key, *text; double number; struct Value *first, *next; } Value;
static void blank(const char **s) { while (**s == ' ' || **s == '\n' || **s == '\t' || **s == '\r') ++*s; }
static char *string(const char **s) {
    const char *end = ++*s;
    while (*end != '"') end += *end == '\\' ? 2 : 1;
    char *out = malloc(end - *s + 1), *to = out;
    for (const char *at = *s; at < end; ++at) {
        if (*at == '\\') { ++at; *to++ = *at == 'n' ? '\n' : *at == 't' ? '\t' : *at; }
        else *to++ = *at;
    }
    *to = 0;
    *s = end + 1;
    return out;
}
static Value *value(const char **s) {
    Value *v = calloc(1, sizeof(*v)), **last = &v->first;
    blank(s);
    v->kind = **s;
    if (**s == '"') v->text = string(s);
    else if (**s == '{' || **s == '[') {
        char close = **s == '{' ? '}' : ']';
        for (++*s, blank(s); **s != close; blank(s)) {
            if (**s == ',') { ++*s; blank(s); }
            char *key = close == '}' ? string(s) : NULL;
            if (key) { blank(s); ++*s; }
            *last = value(s);
            (*last)->key = key;
            last = &(*last)->next;
        }
        ++*s;
    } else { char *end; v->number = strtod(*s, &end); *s = end; }
    return v;
}
int main(void) {
    char **parts = malloc(50000 * sizeof(*parts)), part[128];
    size_t size = 3;
    for (int i = 0; i < 50000; ++i) {
        size += snprintf(part, sizeof(part), "{\"id\":%d,\"name\":\"item %d\",\"price\":%.17g}", i, i, i * 0.5) + 1;
        parts[i] = strdup(part);
    }
    char *text = malloc(size), *to = text;
    *to++ = '[';
    for (int i = 0; i < 50000; ++i) { if (i) *to++ = ','; to = stpcpy(to, parts[i]); }
    strcpy(to, "]");
    const char *at = text;
    long long total = 0;
    for (Value *item = value(&at)->first; item; item = item->next)
        for (Value *field = item->first; field; field = field->next) if (!strcmp(field->key, "id")) total += (long long)field->number;
    printf("%lld\n", total);
}
