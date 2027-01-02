#include <iostream>
bool is_prime(long long n) {
    for (long long divisor = 2; divisor * divisor <= n; ++divisor)
        if (n % divisor == 0) return false;
    return true;
}
int main() {
    int count = 0;
    for (long long n = 2; n < 300000; ++n) count += is_prime(n);
    std::cout << count << "\n";
}
