#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(void) {
    const int count = 1000000;
    char **words = malloc(count * sizeof(*words)), word[32];
    size_t size = 0;
    for (int i = 0; i < count; ++i) {
        size += snprintf(word, sizeof(word), "w%d", i % 1000) + 1;
        words[i] = strdup(word);
    }
    char *joined = malloc(size + 1), *to = joined;
    for (int i = 0; i < count; ++i) { to = stpcpy(to, words[i]); *to++ = ' '; }
    to[-1] = 0;
    char **pieces = malloc(count * sizeof(*pieces));
    int found = 0;
    for (char *from = joined; from;) {
        char *end = strchr(from, ' ');
        pieces[found++] = end ? strndup(from, end - from) : strdup(from);
        from = end ? end + 1 : NULL;
    }
    long long total = 0;
    for (int i = 0; i < found; ++i) {
        size_t length = strlen(pieces[i]);
        if (!strcmp(pieces[i], "w7") || (length >= 2 && !strcmp(pieces[i] + length - 2, "99"))) total += length;
    }
    printf("%lld\n", total);
}
