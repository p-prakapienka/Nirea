/* The nireac command-line tool: translates .nc files to C, then runs the C
 * compiler. */
#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "platform.h"
#include "toolchain.h"
#include "translate.h"
#include "unit.h"

#define NIREAC_VERSION "0.3.0"

extern const unsigned char nireac_rt_h_data[];
extern const size_t nireac_rt_h_size;
extern const unsigned char nireac_rt_c_data[];
extern const size_t nireac_rt_c_size;

typedef struct Options {
    bool check;
    bool run;
    StrVec inputs;
    const char *output;
    const char *emit_c_dir;
    const char *cc;
    StrVec cc_args;   /* -I, -D, -U, -O, -g, -W, -f */
    StrVec link_args; /* -l, -L */
} Options;

static void usage(FILE *f) {
    fprintf(f,
            "Usage:\n"
            "  nireac build FILES... [options]                 build an executable\n"
            "  nireac run   FILES... [options] [-- ARGS...]    build, then run the program\n"
            "  nireac check FILES... [options]                 check the files without building\n"
            "\n"
            "FILES are .nc files, .c files (passed to the C compiler unchanged) and\n"
            "directories (all .nc files in them).\n"
            "\n"
            "Options:\n"
            "  -o FILE          write the executable to FILE (default: the name of the .nc\n"
            "                   file, or \"app\" if there are more files)\n"
            "  --emit-c DIR     write the generated C to DIR\n"
            "  --cc COMPILER    C compiler to use (default: $CC, then cc; on Windows gcc,\n"
            "                   then clang)\n"
            "  -I -D -U -O -g -W -f -l -L\n"
            "                   passed to the C compiler\n"
            "  --version        print the version\n");
}

static int fail(const char *message, const char *arg) {
    fprintf(stderr, "nireac: error: %s '%s'\n", message, arg);
    return 1;
}

/* Builds or checks the program. temp_dir is an empty directory for files the
 * user doesn't want to keep. Returns the exit status. */
static int build(Options *opts, const char *temp_dir, char **exe_out) {
    Translation t = {0};
    StrVec c_files = {0};
    for (int i = 0; i < opts->cc_args.len; i++) {
        const char *arg = opts->cc_args.data[i];
        if (strncmp(arg, "-I", 2) == 0) vec_push(t.include_dirs, arg + 2);
    }
    for (int i = 0; i < opts->inputs.len; i++) {
        const char *input = opts->inputs.data[i];
        if (dir_exists(input)) {
            StrVec files = {0};
            find_files(input, ".nc", &files);
            if (files.len == 0) return fail("no .nc files found in", input);
            for (int k = 0; k < files.len; k++) {
                if (!add_source(&t, files.data[k])) return fail("can't read", files.data[k]);
            }
        } else if (!file_exists(input)) {
            return fail("can't find", input);
        } else if (ends_with(input, ".c")) {
            vec_push(c_files, input);
        } else if (!ends_with(input, ".nc")) {
            return fail("expected a .nc or .c file, not", input);
        } else if (!add_source(&t, input)) {
            return fail("can't read", input);
        }
    }
    /* The default name comes from the inputs, before .nh files are added. */
    const char *exe = opts->output;
    if (!exe) {
        exe = "app";
        if (t.units.len == 1 && c_files.len == 0) {
            const char *path = t.units.data[0]->file->path;
            const char *name = strrchr(path, '/') ? strrchr(path, '/') + 1 : path;
            exe = xstrndup(name, strlen(name) - 3);
        }
        if (opts->run) exe = path_join(temp_dir, exe);
    }
    exe = executable_path(exe);

    translate_all(&t);
    if (error_count > 0) {
        fprintf(stderr, "nireac: %d error%s\n", error_count, error_count == 1 ? "" : "s");
        return 1;
    }

    const char *c_dir = opts->emit_c_dir ? opts->emit_c_dir : path_join(temp_dir, "c");
    if (!make_dirs(c_dir)) return fail("can't create directory", c_dir);

    StrVec args = {0};
    vec_push(args, "-std=gnu11");
    vec_push(args, "-O2");
    /* Calling a method on the wrong struct is then an error in every compiler. */
    vec_push(args, "-Werror=incompatible-pointer-types");
    for (int i = 0; i < opts->cc_args.len; i++) vec_push(args, opts->cc_args.data[i]);
    if (opts->check) {
        vec_push(args, "-fsyntax-only");
    } else {
        if (!make_dirs(path_dirname(exe))) return fail("can't create directory", path_dirname(exe));
        vec_push(args, "-o");
        vec_push(args, exe);
    }
    for (int i = 0; i < t.units.len; i++) {
        Unit *unit = t.units.data[i];
        char *path = path_join(c_dir, unit->out_name);
        if (!write_file(path, unit->c_text, strlen(unit->c_text))) return fail("can't write", path);
        if (!unit->is_header) vec_push(args, path);
    }
    bool uses_arrays = false;
    for (int i = 0; i < t.units.len; i++) uses_arrays = uses_arrays || t.units.data[i]->array_uses.len > 0;
    if (uses_arrays) {
        char *path = path_join(c_dir, "nireac_rt.c");
        if (!write_file(path, (const char *)nireac_rt_c_data, nireac_rt_c_size) ||
            !write_file(path_join(c_dir, "nireac_rt.h"), (const char *)nireac_rt_h_data, nireac_rt_h_size)) {
            return fail("can't write", path);
        }
        vec_push(args, path);
    }
    for (int i = 0; i < c_files.len; i++) vec_push(args, c_files.data[i]);
    push_env_cflags(&args);
    if (!opts->check) {
        for (int i = 0; i < opts->link_args.len; i++) vec_push(args, opts->link_args.data[i]);
        if (math_library_flag()) vec_push(args, math_library_flag());
    }
    /* The C compiler has already explained what is wrong in the user's code. */
    const char *cc;
    int status = run_c_compiler(opts->cc, &args, &cc);
    if (status > 0) fprintf(stderr, "nireac: the C compiler (%s) failed with status %d\n", cc, status);
    if (status != 0) return 1;
    *exe_out = (char *)exe;
    return 0;
}

int main(int argc, char **argv) {
    tool_name = "nireac";
    if (argc < 2) {
        usage(stderr);
        return 2;
    }
    const char *cmd = argv[1];
    if (strcmp(cmd, "--help") == 0 || strcmp(cmd, "-h") == 0 || strcmp(cmd, "help") == 0) {
        usage(stdout);
        return 0;
    }
    if (strcmp(cmd, "--version") == 0 || strcmp(cmd, "version") == 0) {
        printf("nireac %s\n", NIREAC_VERSION);
        return 0;
    }
    Options opts = {0};
    opts.check = strcmp(cmd, "check") == 0;
    opts.run = strcmp(cmd, "run") == 0;
    if (!opts.check && !opts.run && strcmp(cmd, "build") != 0) {
        fprintf(stderr, "nireac: error: unknown command '%s'\n\n", cmd);
        usage(stderr);
        return 2;
    }

    int prog_args_start = argc;
    for (int i = 2; i < argc; i++) {
        const char *a = argv[i];
        if (strcmp(a, "--") == 0) {
            prog_args_start = i + 1;
            break;
        }
        if (a[0] != '-') {
            vec_push(opts.inputs, a);
            continue;
        }
        bool short_with_value = a[1] && strchr("IDUlL", a[1]);
        bool own_option = strcmp(a, "-o") == 0 || strcmp(a, "--emit-c") == 0 || strcmp(a, "--cc") == 0;
        const char *value = NULL;
        if (own_option || (short_with_value && !a[2])) {
            if (i + 1 >= argc) {
                fprintf(stderr, "nireac: error: option %s needs a value\n", a);
                return 2;
            }
            value = argv[++i];
        }
        if (strcmp(a, "-o") == 0) {
            opts.output = value;
        } else if (strcmp(a, "--emit-c") == 0) {
            opts.emit_c_dir = value;
        } else if (strcmp(a, "--cc") == 0) {
            opts.cc = value;
        } else if (short_with_value) {
            const char *joined = value ? fmt_str("%s%s", a, value) : a;
            if (a[1] == 'l' || a[1] == 'L') vec_push(opts.link_args, joined);
            else vec_push(opts.cc_args, joined);
        } else if (a[1] && strchr("OgWf", a[1])) {
            vec_push(opts.cc_args, a);
        } else {
            fprintf(stderr, "nireac: error: unknown option '%s'\n", a);
            return 2;
        }
    }
    if (opts.inputs.len == 0) {
        fprintf(stderr, "nireac: error: no input files\n");
        return 2;
    }

    char *temp_dir = make_temp_dir();
    char *exe = NULL;
    int status = build(&opts, temp_dir, &exe);
    if (status == 0 && opts.run) {
        StrVec pargv = {0};
        vec_push(pargv, command_path(exe));
        for (int i = prog_args_start; i < argc; i++) vec_push(pargv, argv[i]);
        vec_push(pargv, NULL);
        if (!run_process(pargv.data, &status)) {
            fprintf(stderr, "nireac: error: can't run %s: %s\n", exe, strerror(errno));
            status = 127;
        }
    }
    remove_dir_tree(temp_dir);
    return status;
}
