#include <algorithm>
#include <iostream>
#include <vector>
int main() {
    long long x = 1;
    std::vector<long long> values;
    for (int i = 0; i < 300000; ++i) {
        x = (x * 1103515245 + 12345) % 2147483648;
        values.push_back(x);
    }
    std::sort(values.begin(), values.end());
    std::cout << values[0] + values[150000] << "\n";
}
