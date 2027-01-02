#include <stdio.h>
static int is_prime(long long n) {
    for (long long divisor = 2; divisor * divisor <= n; ++divisor) if (n % divisor == 0) return 0;
    return 1;
}
int main(void) {
    long long count = 0;
    for (long long n = 2; n < 300000; ++n) count += is_prime(n);
    printf("%lld\n", count);
}
