/* Translates Nireac (.nc and .nh) to C.
 *
 * Nireac is C with a short list of changes. The translator therefore copies
 * the source text as it is, and only looks for the places a rule applies to.
 * The rules are listed in nireac/README.md. */
#ifndef NIREAC_TRANSLATE_H
#define NIREAC_TRANSLATE_H

#include "common.h"

/* One .nc or .nh file and the C file generated from it. */
typedef struct Unit {
    SourceFile *file;
    bool is_header;       /* .nh */
    const char *out_name; /* file name of the generated C, e.g. "main_1.c" */
    const char *c_text;
} Unit;

typedef struct Translation {
    VEC(Unit *) units;
    StrVec include_dirs; /* -I directories, searched for .nh files */
    Map by_real_path;    /* interned real path -> Unit */
} Translation;

/* Adds a .nc file. Returns false if it can't be read. */
bool add_source(Translation *t, const char *path);

/* Translates all added files and the .nh files they include. Problems are
 * reported with error_at. */
void translate_all(Translation *t);

#endif
