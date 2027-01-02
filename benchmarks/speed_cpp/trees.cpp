#include <iostream>
#include <vector>

struct Node {
    std::vector<Node> children;
};

Node build(int depth) {
    Node node;
    if (depth > 0) {
        node.children.reserve(2);
        node.children.push_back(build(depth - 1));
        node.children.push_back(build(depth - 1));
    }
    return node;
}

long long count(const Node &node) {
    long long total = 1;
    for (const Node &child : node.children) total += count(child);
    return total;
}

int main() {
    long long total = 0;
    for (int i = 0; i < 40; i++) total += count(build(16));
    std::cout << total << "\n";
}
