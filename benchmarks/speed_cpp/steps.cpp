#include <iostream>
long long longest(long long limit) {
    long long best = 0;
    for (long long start = 1; start < limit; ++start) {
        long long n = start, steps = 0;
        while (n != 1) {
            n = n % 2 == 0 ? n / 2 : n * 3 + 1;
            ++steps;
        }
        if (steps > best) best = steps;
    }
    return best;
}
int main() { std::cout << longest(300000) << "\n"; }
