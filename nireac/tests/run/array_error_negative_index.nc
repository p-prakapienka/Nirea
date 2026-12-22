#include <stddef.h>

int main(void) {
    int[] a = {1};
    a[a[0] - 2] = 1;
    return 0;
}
// runtime-error: index -1, length 1
