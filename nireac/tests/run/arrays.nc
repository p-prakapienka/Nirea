#include <stdio.h>
#include <stdlib.h>

int[] primes = {2, 3, 5};
char[] title = "Primes";

static int sum(int[] values) {
    int total = 0;
    for (int i = 0; i < values.length; i++) total += values[i];
    return total;
}

static int[] range(int count) {
    int[] result = int[count];
    for (int i = 0; i < count; i++) result[i] = i;
    return result;
}

int main(void) {
    int[] scores = int[5];
    printf("%d %d\n", scores.length, sum(scores)); // expect: 5 0
    scores[0] = 10;
    scores[4] += 7;
    scores[4]++;
    printf("%d\n", sum(scores)); // expect: 18

    printf("%s %d %d\n", title.data, title.length, sum(primes)); // expect: Primes 6 10
    printf("%d %d\n", range(4).length, range(4)[3]); // expect: 4 3

    int[] same = scores, other = {1, 2}; // both are arrays
    same[1] = 100;
    printf("%d %d\n", scores[1], other.length); // expect: 100 2

    int size = other.length * 2;
    double[] samples = double[size + 1];
    samples[size] = 0.5;
    printf("%d %.1f\n", samples.length, samples[size]); // expect: 5 0.5

    int[] none = NULL;
    printf("%d\n", none.length); // expect: 0

    int i = 0;
    scores[i++] = 1;
    printf("%d\n", i); // expect: 1
    free(scores);
    free(other);
    free(samples);
    return 0;
}
