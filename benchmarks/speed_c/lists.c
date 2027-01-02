#include <stdio.h>
#include <stdlib.h>
static long long **make(int size, int seed) {
    long long **rows = malloc(size * sizeof(*rows));
    for (int i = 0; i < size; ++i) {
        rows[i] = malloc(size * sizeof(**rows));
        for (int j = 0; j < size; ++j) rows[i][j] = (i * seed + j) % 10;
    }
    return rows;
}
int main(void) {
    long long **a = make(160, 3), **b = make(160, 7), total = 0;
    for (int i = 0; i < 160; ++i) for (int j = 0; j < 160; ++j) {
        long long sum = 0;
        for (int k = 0; k < 160; ++k) sum += a[i][k] * b[k][j];
        total += sum % 7;
    }
    printf("%lld\n", total);
}
