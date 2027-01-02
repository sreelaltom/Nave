#include <iostream>
#include <vector>

int main() {
    std::vector<long long> numbers;
    for (long long i = 0; i < 5000000; i++) numbers.push_back(i * 3 % 1000003);
    long long total = 0;
    for (long long number : numbers) total += number;
    std::cout << total + numbers[4000000] << "\n";
}
