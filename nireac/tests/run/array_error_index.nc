#include <stddef.h>

int main(void) {
    int[] a = {1, 2};
    int i = 2;
    a[i] = 1;
    return 0;
}
// runtime-error: array index out of range: index 2, length 2
