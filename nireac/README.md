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
| A `.nc` file can't be included      | removed | Put shared declarations in a `.nh` file.                                      |
| `goto` is not allowed               | removed | Use a loop, `break`, `return` or a separate function.                         |

The rules apply to `.nc` and `.nh` files. Normal C files (`.c`, `.h`) are not checked, so existing C libraries work as they are.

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

There is no parser. `nireac` copies the text and only looks at words, comments, strings and `#include` lines. The generated C has `#line` marks, so errors from the C compiler show the line in your `.nc` file.

## Known limits

- The rules are also checked in code that is switched off with `#if 0`.
- A `.h` or `.c` file must not include a `.nh` file. `nireac` doesn't check this yet.

## Adding a rule

1. Add a row to the table above.
2. Change `src/translate.c`. To remove a C keyword, add a line to `banned_words`.
3. Add a test in `tests/run` (it works) or `tests/errors` (it must fail).
