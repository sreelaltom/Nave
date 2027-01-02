#include <iostream>
int main() {
    long long x = 1, total = 0;
    for (long long i = 0; i < 10000000; ++i) {
        x = (x * 1103515245 + 12345) % 2147483648;
        if (x % 3 == 0) total += i;
    }
    std::cout << total << "\n";
}
