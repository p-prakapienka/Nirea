// Plain C works unchanged: pointers, macros, malloc, unions, function pointers.
#include <stdio.h>
#include <stdlib.h>

#define SQUARE(x) ((x) * (x))
#define SUM(a, b) \
    ((a) + (b))

typedef union Value {
    int i;
    unsigned char bytes[sizeof(int)];
} Value;

static int apply(int (*f)(int), int x) {
    return f(x);
}

static int twice(int x) {
    return x * 2;
}

int main(void) {
    int *p = malloc(3 * sizeof *p);
    if (!p) return 1;
    for (int i = 0; i < 3; i++) p[i] = SQUARE(i + 1);
    printf("%d\n", SUM(p[1], p[2])); // expect: 13
    free(p);
    Value v = {.i = 0};
    printf("%d\n", v.bytes[0]); // expect: 0
    printf("%d\n", apply(twice, 21)); // expect: 42
    return 3; // exit: 3
}
