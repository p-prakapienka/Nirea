#include "nireac_rt.h"

#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* All array types have this layout. */
typedef struct Array {
    int length;
    void *data;
} Array;

_Alignas(max_align_t) const char nc_empty[16];

/* The elements start here, aligned for any type. */
#define HEADER_SIZE ((sizeof(Array) + _Alignof(max_align_t) - 1) / _Alignof(max_align_t) * _Alignof(max_align_t))

static _Noreturn void fail(const char *message) {
    fflush(stdout);
    fprintf(stderr, "nireac: runtime error: %s\n", message);
    exit(101);
}

void nc_index_error(long long index, int length, const char *file, int line) {
    fflush(stdout);
    fprintf(stderr, "nireac: runtime error: array index out of range: index %lld, length %d at %s:%d\n", index, length,
            file, line);
    exit(101);
}

static Array *new_array(long long length, unsigned long long element_size) {
    if (length < 0) fail("negative array length");
    if (length > INT_MAX) fail("array too long");
    if (element_size > 0 && (unsigned long long)length + 1 > (SIZE_MAX - HEADER_SIZE) / element_size) {
        fail("out of memory");
    }
    Array *array = calloc(1, HEADER_SIZE + ((size_t)length + 1) * (size_t)element_size);
    if (!array) fail("out of memory");
    array->length = (int)length;
    array->data = (char *)array + HEADER_SIZE;
    return array;
}

void *nc_new(unsigned long long element_size, int dimensions, const long long *sizes) {
    if (dimensions == 1) return new_array(sizes[0], element_size);
    Array *array = new_array(sizes[0], sizeof(void *));
    for (int i = 0; i < array->length; i++) {
        void *row = nc_new(element_size, dimensions - 1, sizes + 1);
        memcpy((char *)array->data + (size_t)i * sizeof row, &row, sizeof row);
    }
    return array;
}

void *nc_copy(const void *data, unsigned long long count, unsigned long long element_size) {
    if (count > INT_MAX) fail("array too long");
    Array *array = new_array((long long)count, element_size);
    if (count > 0) memcpy(array->data, data, (size_t)(count * element_size));
    return array;
}
