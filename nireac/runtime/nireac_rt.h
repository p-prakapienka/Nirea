/* Nireac runtime: arrays. Included by generated C that uses them.
 *
 * T[] is a pointer to a struct with the length and the elements:
 *
 *     typedef struct nc_array_int { const int length; int *data; } *nc_array_int;
 *
 * An array is one block of memory, so free() works on it. A null pointer is an
 * empty array. There is always a zero byte (or element) after the last
 * element, so that the data of a char[] is also a C string. */
#ifndef NIREAC_RT_H
#define NIREAC_RT_H

/* A new array with zeroed elements. With more sizes, an array of arrays. */
void *nc_new(unsigned long long element_size, int dimensions, const long long *sizes);
/* A new array with a copy of count elements. */
void *nc_copy(const void *data, unsigned long long count, unsigned long long element_size);
extern const char nc_empty[16]; /* the data of a null array: zeros */
_Noreturn void nc_index_error(long long index, int length, const char *file, int line);

static inline long long nc_index(long long index, int length, const char *file, int line) {
    if (index < 0 || index >= length) nc_index_error(index, length, file, line);
    return index;
}

/* a[i], a.length and a.data. Each argument is evaluated once. */
#define NC_AT(a, i)                                                                          \
    (*__extension__({                                                                        \
        __auto_type nc_a = (a);                                                              \
        long long nc_i = nc_index((i), nc_a ? nc_a->length : 0, __FILE__, __LINE__);         \
        &nc_a->data[nc_i];                                                                   \
    }))
#define NC_LENGTH(a)                      \
    __extension__({                       \
        __auto_type nc_a = (a);           \
        nc_a ? nc_a->length : 0;          \
    })
#define NC_DATA(a)                                                \
    __extension__({                                               \
        __auto_type nc_a = (a);                                   \
        nc_a ? nc_a->data : (__typeof__(nc_a->data))nc_empty;     \
    })

/* Arrays from { ... } and from a string. E is the element type. */
#define NC_ARRAY_OF(T, E, ...) \
    ((T)nc_copy((E[])__VA_ARGS__, sizeof((E[])__VA_ARGS__) / sizeof(E), sizeof(E)))
#define NC_STRING(T, E, ...) ((T)nc_copy((__VA_ARGS__), sizeof(__VA_ARGS__) - 1, 1))

/* The same for global variables, which C sets up before the program starts. */
#define NC_STATIC_ARRAY_OF(T, E, ...) (&(struct T){sizeof((E[])__VA_ARGS__) / sizeof(E), (E[])__VA_ARGS__})
#define NC_STATIC_STRING(T, E, ...) (&(struct T){sizeof(__VA_ARGS__) - 1, (E[]){__VA_ARGS__}})

#endif
