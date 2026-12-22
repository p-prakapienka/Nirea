/* Running the C compiler. */
#ifndef NIREA_TOOLCHAIN_H
#define NIREA_TOOLCHAIN_H

#include "common.h"

/* Appends the flags in the NIREA_CFLAGS environment variable. */
void push_env_cflags(StrVec *args);

/* Runs the C compiler with args: cc if not NULL, then $CC, then the usual
 * ones for the platform. Returns its exit status and stores its name in *used.
 * If it can't be run, prints a message and returns -1. */
int run_c_compiler(const char *cc, const StrVec *args, const char **used);

#endif
