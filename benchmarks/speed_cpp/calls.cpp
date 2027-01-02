#include <iostream>
long long fib(long long n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }
int main() { std::cout << fib(32) << "\n"; }
