#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
    long long total = 0;
    for (long long i = 0; i < 3000000; i++) {
        char *label = malloc(64);
        snprintf(label, 64, "item %lld: %lld", i, i * 7);
        total += strlen(label);
        free(label);
    }
    printf("%lld\n", total);
}
