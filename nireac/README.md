# Nireac

Nireac is C with small changes. It is a second stream of the Nirea project, built from the bottom up:

- **Nirea** starts from a new language and needs a full compiler.
- **Nireac** starts from C. Each step adds one feature or removes one C feature.

Source files end in `.nc`, header files in `.nh`. The base is C11 with GNU extensions (`-std=gnu11`).

```c
#include <stdio.h>

int main(void) {
    printf("Hello, Nireac!\n");
    return 0;
}
```

```sh
cmake -S . -B build
cmake --build build
build/nireac run hello.nc
```

## Rules

Everything that is allowed in C is allowed in Nireac and means the same, except for the rules in this table.

| Rule                                | Kind    | Details                                                                       |
| ----------------------------------- | ------- | ----------------------------------------------------------------------------- |
| A `.nh` file is included only once  | added   | No include guards needed. Include it with double quotes: `#include "vec.nh"`. |
| Structs can have methods            | added   | See [Structs](#structs).                                                      |
| A struct's name is a type           | added   | `struct Person { ... }` can be used as `Person`. See [Structs](#structs).     |
| `T[]` is an array                   | added   | It knows its length and checks every index. See [Arrays](#arrays).            |
| Wrong pointer types are errors      | removed | Passing a `Dog *` as a `Cat *` is only a warning in some C compilers.         |
| A `.nc` file can't be included      | removed | Put shared declarations in a `.nh` file.                                      |
| `goto` is not allowed               | removed | Use a loop, `break`, `return` or a separate function.                         |

The rules apply to `.nc` and `.nh` files. Normal C files (`.c`, `.h`) are not checked, so existing C libraries work as they are.

### Structs

```c
#include <stdio.h>

struct Person {
    char[] name;

    char[] getName() {
        return name;            // the same as this->name
    }

    void setName(char[] name) {
        this.name = name;       // the parameter hides the field
    }
}

int main(void) {
    Person person = {"Ann"};
    person.setName("Bob");
    printf("%s\n", person.getName().data);  // Bob

    Person *p = &person;
    printf("%s\n", p->getName().data);      // Bob
    return 0;
}
```

- In a method, use fields and other methods by name, or through `this`. `this` is a pointer to the struct. Both `this.name` and `this->name` work.
- A parameter or local variable hides a field with the same name.
- Call a method with `.` on a struct and with `->` on a pointer, as for fields.
- Methods of one struct can be in any order. Different structs can have methods with the same name.
- The `;` after the closing `}` is optional.
- Memory works as in C: `person` is a normal C struct, and nothing is freed for you. A string given to a `char[]` creates an array, see [Arrays](#arrays).
- A method becomes a normal C function: `getName` in `Person` becomes `Person_getName(struct Person *this)`.
- `struct Person;` announces a struct that is defined later, and makes `Person *` usable.
- A struct can go in a `.nh` file together with its methods.

Not supported yet: constructors, `private`, static methods and interfaces.

What to look out for:

- The type name is only created for a struct that is defined on its own, outside functions. `struct point {...} origin;` and structs inside functions work as in C.
- Since `Person` is a type, a global variable or function can't be called `Person` too.
- A method can't be called directly on a returned struct: `makePerson().getName()`. Store it in a variable first. A returned pointer works: `findPerson()->getName()`.
- If a file can see a method `read`, a function pointer field `read` in another struct must be called as `(file->read)(x)`.
- Fields and methods can't be used by name inside a `#define`.

### Arrays

`T[]` is an array as in Java and in Nirea: it knows its length, and every index is checked.

```c
#include <stdio.h>
#include <stdlib.h>

static int sum(int[] values) {
    int total = 0;
    for (int i = 0; i < values.length; i++) total += values[i];
    return total;
}

int main(void) {
    int[] scores = int[5];                   // 5 elements, all 0
    scores[0] = 10;
    int[] primes = {2, 3, 5};
    printf("%d %d\n", sum(scores), sum(primes));    // 10 10

    char[] name = "Ann";
    printf("%s %d\n", name.data, name.length);      // Ann 3

    int[][] grid = int[2][3];                // 2 rows of 3
    grid[1][2] = 7;

    free(scores);
    return 0;
}
```

- **Create** an array with `T[n]`, `{...}`, or a string for `char[]`. This works where the wanted type is known: a new variable, an assignment, an argument, `return`, or a value inside another `{...}`.
- **`a.length`** is the number of elements. It can't be changed.
- **`a[i]`** outside the array stops the program: `runtime error: array index out of range: index 5, length 5 at main.nc:12`.
- **Copying the variable doesn't copy the elements**, as in Java: after `int[] b = a;` both are the same array.
- **`NULL`** is an empty array with length 0. Array fields that you don't set are `NULL`.
- **Memory:** creating an array allocates memory, and nothing is freed for you. Call `free(a)` once. For `T[][]`, free the rows first. Never free a global array that was created with `{...}` or a string.
- **C functions** such as `printf` and `strlen` don't know these arrays. Give them `a.data`, which is a `T *`. The data of a `char[]` ends with `'\0'`, so it is a C string. Forgetting `.data` is an error.

Arrays in C style, such as `int data[10]` or `char *argv[]`, still work as in C: no `.length` and no checks. The two kinds are different types. A C array can't be given to a `T[]`.

What to look out for:

- `char[]` without a name after it keeps its C meaning, for example in `void f(char[]);`. Write the name: `void f(char[] text);`.
- `T[]` values can't be indexed inside a `#define`.
- A `static` array inside a function can't have a start value. Make it global.
- `cond ? "a" : "b"` doesn't create a `char[]`. Use `if`.

## Commands

```sh
nireac build main.nc vec.nc -o app    # build an executable
nireac build src -o app               # all .nc files in a directory
nireac build main.nc old.c -o app     # mix with C files
nireac run main.nc -- arg1 arg2       # build and run
nireac check main.nc                  # only look for errors
nireac build main.nc --emit-c out     # keep the generated C
```

As in C, every file you need must be on the command line: including `vec.nh` does not add `vec.nc`. Run `nireac --help` for all options.

## How it works

```text
main.nc, vec.nh
      |
      v
nireac: check the rules, change the text where a rule needs it
      |
      v
main_1.c, vec_2.h
      |
      v
GCC / Clang
      |
      v
executable
```

`nireac` splits the text into words and symbols, finds structs, methods, method calls and arrays, and changes only those places. It knows the types of simple expressions, such as `people[i].name`, to find arrays. All other type checks are left to the C compiler. If two structs have a method `getName`, the generated C uses `_Generic` to choose the right one. The generated C has `#line` marks, so errors from the C compiler show the line in your `.nc` file.

## Known limits

- The rules are also checked in code that is switched off with `#if 0`.
- A `.h` or `.c` file must not include a `.nh` file. `nireac` doesn't check this yet.

## Adding a rule

1. Add a row to the table above.
2. Change the code in `src/`:
   - `lex.c`: tokens, includes, and `banned_words` for C keywords that are removed.
   - `types.c`: declarations and types.
   - `structs.c`: structs and methods.
   - `resolve.c`: method bodies, method calls and arrays.
   - `emit.c`: writing the C code.
   - `runtime/`: the C code for arrays, which is added to programs that use them.
3. Add a test in `tests/run` (it works) or `tests/errors` (it must fail).
