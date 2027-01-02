#include <stdio.h>
#include <stdlib.h>
static int order(const void *a, const void *b) {
    long long x = *(const long long *)a, y = *(const long long *)b;
    return (x > y) - (x < y);
}
int main(void) {
    long long x = 1, *values = malloc(300000 * sizeof(*values));
    for (int i = 0; i < 300000; ++i) values[i] = x = (x * 1103515245 + 12345) % 2147483648;
    qsort(values, 300000, sizeof(*values), order);
    printf("%lld\n", values[0] + values[150000]);
}
