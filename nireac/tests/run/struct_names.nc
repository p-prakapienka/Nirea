// A struct's name is a type. Structs in normal C style still work.
#include <stdio.h>

struct Node;

struct List {
    Node *first;
}

struct Node {
    int value;
    Node *next;
};

struct point {
    int x;
} point = {1};

typedef struct pair {
    int a, b;
} *pair;

typedef struct Counter {
    int count;
    int next() { return ++count; }
} Counter;

struct Empty {}
const int limit = 5;

int main(void) {
    Node node = {3, NULL};
    List list = {&node};
    struct pair two = {1, 2};
    pair p = &two;
    Counter counter = {0};
    counter.next();
    printf("%d %d %d %d %d\n", list.first->value, point.x, p->b, counter.next(), limit); // expect: 3 1 2 2 5
    return 0;
}
