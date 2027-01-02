#include <iostream>
#include <unordered_map>
int main() {
    std::unordered_map<long long, long long> squares;
    for (long long i = 0; i < 1000000; ++i) squares[i * 7] = i;
    long long total = 0;
    for (long long i = 0; i < 1000000; ++i) total += squares[i * 7];
    std::cout << total << "\n";
}
