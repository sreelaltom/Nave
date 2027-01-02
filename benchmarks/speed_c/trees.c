#include <stdio.h>
#include <stdlib.h>

typedef struct Node {
    int count;
    struct Node **children;
} Node;

static Node *build(int depth) {
    Node *node = malloc(sizeof(Node));
    node->count = depth ? 2 : 0;
    node->children = NULL;
    if (depth) {
        node->children = malloc(2 * sizeof(Node *));
        node->children[0] = build(depth - 1);
        node->children[1] = build(depth - 1);
    }
    return node;
}

static long long count(const Node *node) {
    long long total = 1;
    for (int i = 0; i < node->count; i++) total += count(node->children[i]);
    return total;
}

static void drop(Node *node) {
    for (int i = 0; i < node->count; i++) drop(node->children[i]);
    free(node->children);
    free(node);
}

int main(void) {
    long long total = 0;
    for (int i = 0; i < 40; i++) {
        Node *tree = build(16);
        total += count(tree);
        drop(tree);
    }
    printf("%lld\n", total);
}
