// Arrays in C style keep their C meaning, also with the same names.
#include <stdio.h>
#include <stdlib.h>

#define ATTR
#define FIRST(a) ((a)->data[0])
static int table[] ATTR = {1, 2, 3};
static const char *words[] ATTR = {"x", "y"};
static int matrix[2][2] = {{1, 2}, {3, 4}};

struct Modern { int[] items; }
struct Classic { int items[2]; int length; char *data; };

static int last(int values[], int count) {
    return values[count - 1];
}

int main(int argc, char *argv[]) {
    Modern a = {{10, 20}};
    Classic b = {{30, 40}, 9, "text"};
    Classic *p = &b;
    printf("%d %d %d\n", a.items[1], b.items[1], p->items[0]); // expect: 20 40 30
    printf("%d %d %s\n", a.items.length, b.length, p->data); // expect: 2 9 text
    printf("%d %s %d %d\n", last(table, 3), words[1], matrix[1][0], argv[argc] == NULL); // expect: 3 y 3 1
    int[] values = {8};
    {
        int values[2] = {6, 7};
        printf("%d\n", values[1]); // expect: 7
    }
    printf("%d %d\n", values[0], FIRST(values)); // expect: 8 8
    printf("%zu\n", sizeof(int[4]) / sizeof(int)); // expect: 4
    return 0;
}
