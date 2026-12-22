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
| `T[] x` is allowed                  | added   | It means the same as `T *x`. See [Array types](#array-types).                 |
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
    printf("%s\n", person.getName());      // Bob

    Person *p = &person;
    printf("%s\n", p->getName());          // Bob
    return 0;
}
```

- In a method, use fields and other methods by name, or through `this`. `this` is a pointer to the struct. Both `this.name` and `this->name` work.
- A parameter or local variable hides a field with the same name.
- Call a method with `.` on a struct and with `->` on a pointer, as for fields.
- Methods of one struct can be in any order. Different structs can have methods with the same name.
- The `;` after the closing `}` is optional.
- Memory works as in C: `person` is a normal C struct, and nothing is freed for you.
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

### Array types

`char[] name` is the same as `char *name`. It doesn't know its length, and it doesn't create an array. To create one, use the C form:

```c
int data[] = {1, 2, 3};
int[] numbers = data;       // points to data
```

Declare one variable at a time: `int[] a, b;` is an error.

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

`nireac` splits the text into words and symbols, finds structs, methods and method calls, and changes only those places. It doesn't work out types: the C compiler does that. If two structs have a method `getName`, the generated C uses `_Generic` to choose the right one. The generated C has `#line` marks, so errors from the C compiler show the line in your `.nc` file.

## Known limits

- The rules are also checked in code that is switched off with `#if 0`.
- A `.h` or `.c` file must not include a `.nh` file. `nireac` doesn't check this yet.

## Adding a rule

1. Add a row to the table above.
2. Change the code in `src/`:
   - `lex.c`: tokens, includes, and `banned_words` for C keywords that are removed.
   - `structs.c`: structs, methods and `T[]`.
   - `emit.c`: writing the C code.
3. Add a test in `tests/run` (it works) or `tests/errors` (it must fail).
