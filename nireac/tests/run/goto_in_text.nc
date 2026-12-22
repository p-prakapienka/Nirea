// The word goto is only an error in code, not in this comment.
#include <stdio.h>

#pragma GCC diagnostic ignored "-Wunused-variable" // it's free text: goto
#if 0
#error don't goto here
#endif

/* goto "in a block comment */
int main(void) {
    int goto_count = 1;
    char quote = '"'; /* must not start a string */
    printf("goto \" goto\n"); // expect: goto " goto
    printf("%d%c\n", goto_count, quote); // expect: 1"
    return 0;
}
