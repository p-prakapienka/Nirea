#include "toolchain.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "platform.h"

void push_env_cflags(StrVec *args) {
    const char *extra = getenv("NIREA_CFLAGS");
    if (!extra) return;
    for (char *tok = strtok(xstrdup(extra), " \t"); tok; tok = strtok(NULL, " \t")) vec_push(*args, tok);
}

int run_c_compiler(const char *cc, const StrVec *args, const char **used) {
    const char *chosen = cc ? cc : getenv("CC");
    const char *const given[] = {chosen, NULL};
    const char *const *compilers = chosen && *chosen ? given : default_c_compilers();
    StrVec argv = {0};
    vec_push(argv, compilers[0]);
    for (int i = 0; i < args->len; i++) vec_push(argv, args->data[i]);
    vec_push(argv, NULL);
    for (int i = 0; compilers[i]; i++) {
        argv.data[0] = compilers[i];
        int status;
        bool started = run_process(argv.data, &status);
        if (!started && errno == ENOENT && compilers[i + 1]) continue; /* not installed: try the next */
        if (!started && errno == ENOENT && compilers != given) {
            StrBuf tried = {0};
            for (int k = 0; compilers[k]; k++) sb_printf(&tried, "%s%s", k ? ", " : "", compilers[k]);
            fprintf(stderr,
                    "%s: error: no C compiler found (tried %s); install GCC or Clang, or name one with --cc or "
                    "the CC environment variable\n",
                    tool_name, sb_cstr(&tried));
            return -1;
        }
        if (!started) {
            fprintf(stderr, "%s: error: can't run the C compiler '%s': %s\n", tool_name, compilers[i], strerror(errno));
            return -1;
        }
        *used = compilers[i];
        return status;
    }
    return -1; /* not reached: the list is never empty */
}
