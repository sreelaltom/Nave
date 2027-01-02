#include <stdio.h>
#include <stdlib.h>

int main(void) {
    long long *numbers = NULL;
    size_t size = 0, room = 0;
    for (long long i = 0; i < 5000000; i++) {
        if (size == room) {
            room = room ? room * 2 : 16;
            numbers = realloc(numbers, room * sizeof(long long));
        }
        numbers[size++] = i * 3 % 1000003;
    }
    long long total = 0;
    for (size_t i = 0; i < size; i++) total += numbers[i];
    printf("%lld\n", total + numbers[4000000]);
    free(numbers);
}
