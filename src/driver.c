/* Loads source files, resolves imports (spec 12), runs the compiler passes
 * and invokes the C compiler (spec 13). */
#include "driver.h"

#include <stdio.h>
#include <string.h>

#include "ast.h"
#include "codegen.h"
#include "lexer.h"
#include "parser.h"
#include "sema.h"
#include "toolchain.h"

extern const unsigned char nirea_rt_h_data[];
extern const size_t nirea_rt_h_size;
extern const unsigned char nirea_rt_c_data[];
extern const size_t nirea_rt_c_size;

typedef struct Loader {
    Program *prog;
    const char *root;         /* source root as given */
    const char *root_real;    /* canonical source root */
    Map by_real_path;         /* interned real path -> SourceFile */
} Loader;

static SourceFile *load_file(Loader *ld, const char *display_path) {
    char *real = path_realpath(display_path);
    if (!real) return NULL;
    const char *key = intern_cstr(real);
    SourceFile *existing = map_get(&ld->by_real_path, key);
    if (existing) return existing;

    SourceFile *f = NEW(SourceFile);
    f->path = path_clean(display_path);
    f->real_path = key;
    f->dir = path_dirname(display_path);
    f->text = read_file(display_path, &f->len);
    if (!f->text) return NULL;
    map_put(&ld->by_real_path, key, f);
    vec_push(ld->prog->files, f);

    TokenVec tokens = lex_file(f);
    parse_file(f, tokens);
    return f;
}

static void resolve_imports(Loader *ld, SourceFile *f) {
    f->imported = xcalloc((size_t)(f->import_count ? f->import_count : 1), sizeof(SourceFile *));
    for (int i = 0; i < f->import_count; i++) {
        ImportDecl *imp = &f->imports[i];
        const char *p = imp->path;
        if (strchr(p, '\\')) {
            error_at(imp->loc, "import paths use forward slashes: '%s'", p);
            continue;
        }
        if (path_is_absolute(p)) {
            error_at(imp->loc, "import paths must be relative to the source root or the importing file: '%s'", p);
            continue;
        }
        if (!ends_with(p, ".ni")) {
            error_at(imp->loc, "import paths must name a .ni file, including the extension: '%s'", p);
            continue;
        }
        char *local = path_join(f->dir, p);
        bool relative_only = strncmp(p, "./", 2) == 0 || strncmp(p, "../", 3) == 0;
        char *from_root = relative_only ? NULL : path_join(ld->root, p);
        bool local_ok = file_exists(local);
        bool root_ok = from_root && file_exists(from_root);
        const char *chosen = NULL;
        if (local_ok && root_ok) {
            char *a = path_realpath(local), *b = path_realpath(from_root);
            if (a && b && strcmp(a, b) != 0) {
                error_at(imp->loc,
                         "import '%s' is ambiguous: it matches both %s (next to this file) and %s (from the source root)",
                         p, path_clean(local), path_clean(from_root));
                continue;
            }
            chosen = local;
        } else if (local_ok) {
            chosen = local;
        } else if (root_ok) {
            chosen = from_root;
        } else {
            error_at(imp->loc, "can't find imported file '%s'", p);
            continue;
        }
        SourceFile *target = load_file(ld, chosen);
        if (!target) {
            error_at(imp->loc, "can't read imported file '%s'", p);
            continue;
        }
        f->imported[i] = target;
    }
}

static bool write_runtime(const char *dir) {
    return write_file(path_join(dir, "nirea_rt.h"), (const char *)nirea_rt_h_data, nirea_rt_h_size) &&
           write_file(path_join(dir, "nirea_rt.c"), (const char *)nirea_rt_c_data, nirea_rt_c_size);
}

static char *file_stem(const char *path) {
    const char *name = path;
    for (const char *p = path; *p; p++) {
        if (is_path_separator(*p)) name = p + 1;
    }
    size_t len = strlen(name);
    if (ends_with(name, ".ni")) len -= 3;
    return xstrndup(name, len);
}

int nirea_build(BuildOptions *opts, char **exe_out, char **temp_dir_out) {
    *exe_out = NULL;
    *temp_dir_out = NULL;
    Program *prog = NEW(Program);
    Loader ld = {0};
    ld.prog = prog;

    const char *input = opts->input ? opts->input : ".";
    bool single_file = ends_with(input, ".ni");
    const char *project_dir = NULL;

    if (single_file) {
        if (!file_exists(input)) {
            fprintf(stderr, "nirea: error: can't find source file '%s'\n", input);
            return 1;
        }
        ld.root = path_dirname(input);
        if (!load_file(&ld, input)) {
            fprintf(stderr, "nirea: error: can't read '%s'\n", input);
            return 1;
        }
    } else {
        project_dir = input;
        char *root = path_join(input, "src/main/nirea");
        if (!dir_exists(root)) {
            fprintf(stderr, "nirea: error: '%s' is not a Nirea project: missing %s\n", input, root);
            return 1;
        }
        ld.root = root;
        StrVec files = {0};
        find_files(root, ".ni", &files);
        if (files.len == 0) {
            fprintf(stderr, "nirea: error: no .ni files found in %s\n", root);
            return 1;
        }
        for (int i = 0; i < files.len; i++) load_file(&ld, files.data[i]);
    }
    ld.root_real = path_realpath(ld.root);

    /* Resolve imports; this may load more files, which are appended. */
    for (int i = 0; i < prog->files.len; i++) resolve_imports(&ld, prog->files.data[i]);

    if (error_count == 0) sema_check_program(prog);
    if (error_count == 0) ownership_check_program(prog);
    if (error_count > 0) {
        fprintf(stderr, "nirea: %d error%s\n", error_count, error_count == 1 ? "" : "s");
        return 1;
    }
    if (opts->check_only) return 0;

    char *c_source = codegen_program(prog);

    /* Choose output locations. */
    char *c_dir;
    char *exe;
    if (project_dir) {
        char *target = path_join(project_dir, "target");
        c_dir = opts->emit_c_dir ? xstrdup(opts->emit_c_dir) : path_join(target, "generated-c");
        exe = executable_path(opts->output ? opts->output : path_join(target, "nirea-app"));
    } else {
        /* Single file: generated C goes to a temporary directory unless
         * --emit-c is given; the executable goes to -o, else the current
         * directory for build and the temporary directory for run. */
        bool exe_in_temp = !opts->output && opts->for_run;
        char *tmp = NULL;
        if (!opts->emit_c_dir || exe_in_temp) {
            tmp = make_temp_dir();
            *temp_dir_out = tmp;
        }
        c_dir = opts->emit_c_dir ? xstrdup(opts->emit_c_dir) : path_join(tmp, "c");
        if (opts->output) exe = executable_path(opts->output);
        else if (exe_in_temp) exe = executable_path(path_join(tmp, file_stem(input)));
        else exe = executable_path(file_stem(input));
    }
    if (!make_dirs(c_dir)) {
        fprintf(stderr, "nirea: error: can't create directory %s\n", c_dir);
        return 1;
    }
    char *exe_dir = path_dirname(exe);
    if (!make_dirs(exe_dir)) {
        fprintf(stderr, "nirea: error: can't create directory %s\n", exe_dir);
        return 1;
    }
    char *program_c = path_join(c_dir, "program.c");
    if (!write_file(program_c, c_source, strlen(c_source)) || !write_runtime(c_dir)) {
        fprintf(stderr, "nirea: error: can't write generated C to %s\n", c_dir);
        return 1;
    }

    StrVec args = {0};
    vec_push(args, "-std=c11");
    vec_push(args, "-O2");
    vec_push(args, "-o");
    vec_push(args, exe);
    vec_push(args, program_c);
    vec_push(args, path_join(c_dir, "nirea_rt.c"));
    for (int i = 0; i < opts->cc_args.len; i++) vec_push(args, opts->cc_args.data[i]);
    push_env_cflags(&args);
    if (math_library_flag()) vec_push(args, math_library_flag());
    const char *cc;
    int status = run_c_compiler(opts->cc, &args, &cc);
    if (status > 0) fprintf(stderr, "nirea: error: the C compiler (%s) failed with status %d\n", cc, status);
    if (status != 0) return 1;
    *exe_out = exe;
    return 0;
}
