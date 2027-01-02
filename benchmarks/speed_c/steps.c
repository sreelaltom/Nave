#include <stdio.h>

int main(void) {
    long long best = 0;
    for (long long start = 1; start < 300000; ++start) {
        long long n = start, steps = 0;
        while (n != 1) {
            if (n % 2 == 0) n = n / 2;
            else n = n * 3 + 1;
            ++steps;
        }
        if (steps > best) best = steps;
    }
    printf("%lld\n", best);
}
