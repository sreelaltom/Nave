#include <iostream>
#include <string>

int main() {
    long long total = 0;
    for (long long i = 0; i < 3000000; i++) {
        std::string label = "item " + std::to_string(i) + ": " + std::to_string(i * 7);
        total += label.size();
    }
    std::cout << total << "\n";
}
