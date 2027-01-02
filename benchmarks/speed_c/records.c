#include <stdio.h>
#include <stdlib.h>
typedef struct { long long id; double price; long long count; } Sale;
int main(void) {
    Sale *sales = NULL;
    size_t used = 0, room = 0;
    for (long long i = 0; i < 1000000; ++i) {
        if (used == room) sales = realloc(sales, (room = room * 2 + 8) * sizeof(*sales));
        sales[used++] = (Sale){i, i * 0.5, i % 7};
    }
    double total = 0;
    for (size_t i = 0; i < used; ++i) if (sales[i].count > 2) total += sales[i].price * sales[i].count;
    printf("%.1f\n", total);
}
