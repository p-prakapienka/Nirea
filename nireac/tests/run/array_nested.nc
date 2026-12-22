#include <stdio.h>
#include <stdint.h>

typedef unsigned char byte;
typedef int[] Row;

struct Node {
    int value;
    Node[] children;

    int total() {
        int sum = value;
        for (int i = 0; i < children.length; i++) sum += children[i].total();
        return sum;
    }
}

struct Grid {
    int[][] cells;
    int at(int row, int column) { return cells[row][column]; }
    int[] row(int i) { return this.cells[i]; }
}

static int count(int[] *list) {
    return (*list).length;
}

int main(void) {
    int[][] grid = int[2][3];
    grid[1][2] = 7;
    grid[0] = int[1];
    printf("%d %d %d\n", grid.length, grid[0].length, grid[1].length); // expect: 2 1 3
    Grid g = {grid};
    printf("%d %d\n", g.at(1, 2), g.row(1)[grid[0].length + 1]); // expect: 7 7

    int[][] table = {{1}, {2, 3}, int[4]};
    printf("%d %d\n", table[1][table[0][0]], table[2].length); // expect: 3 4

    Node leaf = {5};
    Node root = {1, {{2}, {3, {leaf}}}};
    printf("%d\n", root.total()); // expect: 11

    byte[] bytes = byte[2];
    uint8_t[] small = uint8_t[3];
    Node *[] nodes = {&leaf, &root};
    Row row = {4, 5};
    int[] fixed[2] = {{1}, {2, 3}};
    printf("%d %d\n", bytes.length + small.length, nodes[1]->children[0].value); // expect: 5 2
    printf("%d %d %d\n", row[1], count(&row), fixed[1][1]); // expect: 5 2 3
    int const *plain = &row[0];
    printf("%d\n", plain[1]); // expect: 5
    return 0;
}
