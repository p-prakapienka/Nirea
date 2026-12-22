#include <stdio.h>

#define ATTR
static int table[] ATTR = {1, 2, 3}; // C, not a 'table[]' type
static const char *words[] ATTR = {"x", "y"};

static int sum(const int[] values, int count) {
    int total = 0;
    for (int i = 0; i < count; i++) total += values[i];
    return total;
}

static char[] pick(char[][] names, int i) {
    return names[i];
}

int main(void) {
    char *names[] = {"a", "b"};
    int[] same = table;
    printf("%d %s %s\n", sum(same, 3), pick(names, 1), words[0]); // expect: 6 b x
    return 0;
}
