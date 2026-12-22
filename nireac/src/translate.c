/* Loads files and runs the steps of the translation. */
#include "translate.h"

#include <string.h>

#include "platform.h"
#include "unit.h"

static const char *file_name(const char *path) {
    const char *name = path;
    for (const char *p = path; *p; p++) {
        if (is_path_separator(*p)) name = p + 1;
    }
    return name;
}

Unit *load_unit(Translation *t, const char *path) {
    char *real = path_realpath(path);
    if (!real) return NULL;
    const char *key = intern_cstr(real);
    Unit *unit = map_get(&t->by_real_path, key);
    if (unit) return unit;

    SourceFile *f = NEW(SourceFile);
    f->path = path_clean(path);
    f->real_path = key;
    f->dir = path_dirname(path);
    f->text = read_file(path, &f->len);
    if (!f->text) return NULL;

    unit = NEW(Unit);
    unit->file = f;
    unit->is_header = ends_with(path, ".nh");
    /* The number keeps files with the same name in different directories apart. */
    const char *name = file_name(path);
    unit->out_name = fmt_str("%.*s_%d%s", (int)(strlen(name) - 3), name, t->units.len + 1, unit->is_header ? ".h" : ".c");
    map_put(&t->by_real_path, key, unit);
    vec_push(t->units, unit);
    return unit;
}

bool add_source(Translation *t, const char *path) {
    return load_unit(t, path) != NULL;
}

void translate_all(Translation *t) {
    /* Reading a file may add the .nh files it includes to the list. */
    for (int i = 0; i < t->units.len; i++) lex_unit(t, t->units.data[i]);
    for (int i = 0; i < t->units.len; i++) find_structs(t->units.data[i]);
    for (int i = 0; i < t->units.len; i++) resolve_unit(t->units.data[i]);
    for (int i = 0; i < t->units.len; i++) emit_unit(t->units.data[i]);
}
