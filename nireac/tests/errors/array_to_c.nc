// C functions don't know Nireac arrays. printf would accept one and print garbage.
#include <stdio.h>
#include <string.h>

int main(void) {
    char[] name = "Ann";
    printf("%s\n", name); // error: 'printf' is a C function and doesn't know Nireac arrays; pass '.data'
    memset(name, 0, 3); // error: 'memset'
    return 0;
}
