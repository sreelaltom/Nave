#include <iomanip>
#include <iostream>
#include <vector>
struct Sale {
    long long id;
    double price;
    long long count;
};
int main() {
    std::vector<Sale> sales;
    for (long long i = 0; i < 1000000; ++i) sales.push_back({i, i * 0.5, i % 7});
    double total = 0;
    for (const auto &sale : sales)
        if (sale.count > 2) total += sale.price * sale.count;
    std::cout << std::fixed << std::setprecision(1) << total << "\n";
}
