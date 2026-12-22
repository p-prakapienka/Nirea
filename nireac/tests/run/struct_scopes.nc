// A local variable or parameter hides a field with the same name.
#include <stdio.h>

struct Box {
    int width, height;
    int *cells;
    unsigned int flags : 4;
    int (*filter)(int);
    struct {
        int depth;
    };

    int area(void) {
        int sizes[] = {width * height, 1};
        return sizes[0] * sizes[1];
    }

    int locals(int height) {
        int total = width;
        {
            int width = 100;
            total += width;
        }
        total += width;
        for (int depth = 0; depth < 3; depth++) total += depth;
        total += depth;
        return total + height;
    }

    int members(struct Box *other) {
        struct Box copy = {.width = width + 1};
        return other->width + copy.width + this->width;
    }

    int filtered() {
        return width > 0 ? filter(width) : height;
    }

    // Methods can be used before they are written.
    int twice() {
        return add(area(), area());
    }

    int add(int a, int b) {
        return a + b;
    }
};

static int negate(int x) {
    return -x;
}

int main(void) {
    Box box = {.width = 2, .height = 5, .filter = negate, .depth = 7};
    printf("%d\n", box.area());           // expect: 10
    printf("%d\n", box.locals(1000));     // expect: 1114
    printf("%d\n", box.members(&box));    // expect: 7
    printf("%d\n", box.filtered());       // expect: -2
    printf("%d\n", box.filter(3));        // expect: -3
    printf("%d\n", box.twice());          // expect: 20
    return 0;
}
