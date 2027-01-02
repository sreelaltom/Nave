#include <iostream>
#include <vector>
using Matrix = std::vector<std::vector<long long>>;
Matrix make(int size, int seed) {
    Matrix rows;
    for (int i = 0; i < size; ++i) {
        std::vector<long long> row;
        for (int j = 0; j < size; ++j) row.push_back((i * seed + j) % 10);
        rows.push_back(row);
    }
    return rows;
}
int main() {
    Matrix a = make(160, 3), b = make(160, 7);
    long long total = 0;
    for (int i = 0; i < 160; ++i)
        for (int j = 0; j < 160; ++j) {
            long long sum = 0;
            for (int k = 0; k < 160; ++k) sum += a[i][k] * b[k][j];
            total += sum % 7;
        }
    std::cout << total << "\n";
}
