#include <iostream>
#include <string>
#include <unordered_map>
int main() {
    std::unordered_map<std::string, long long> counts;
    long long x = 1;
    for (int i = 0; i < 1000000; ++i) {
        x = (x * 1103515245 + 12345) % 2147483648;
        ++counts["w" + std::to_string(x % 50000)];
    }
    std::cout << counts.size() + counts["w7"] << "\n";
}
