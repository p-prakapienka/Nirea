/* Translates Nireac (.nc and .nh) to C.
 *
 * Nireac is C with a short list of changes. The translator therefore copies
 * the source text as it is, and only changes the places a rule applies to. It
 * doesn't work out the types of expressions: the C compiler does that.
 * The rules are listed in nireac/README.md. */
#ifndef NIREAC_TRANSLATE_H
#define NIREAC_TRANSLATE_H

#include "common.h"

typedef struct Unit Unit; /* unit.h */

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
