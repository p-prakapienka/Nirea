/* The scanner behind translate.h. It knows just enough C to tell code from
 * comments, strings and preprocessor directives. */
#include "translate.h"

#include <ctype.h>
#include <string.h>

#include "platform.h"

/* C keywords that Nireac doesn't allow. */
static const struct {
    const char *word;
    const char *message;
} banned_words[] = {
    {"goto", "'goto' is not allowed in Nireac; use a loop, 'break', 'return' or a separate function"},
};

typedef struct Cursor {
    size_t pos;
    int line;
    int col;
} Cursor;

typedef struct Scanner {
    Translation *t;
    Unit *unit;
    const char *text; /* ends with '\0' */
    size_t len;
    Cursor at;
    StrBuf out;
    size_t copied; /* text before this offset is already in out */
} Scanner;

/* Loading files */

static const char *file_name(const char *path) {
    const char *name = path;
    for (const char *p = path; *p; p++) {
        if (is_path_separator(*p)) name = p + 1;
    }
    return name;
}

/* Returns the unit for a file, reading the file the first time. NULL if it
 * can't be read. */
static Unit *load_unit(Translation *t, const char *path) {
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

/* Reading characters. A backslash at the end of a line joins it with the next
 * one, anywhere in C, even inside a word. peek() steps over such joins. */

static int peek(Scanner *s) {
    for (;;) {
        const char *p = s->text + s->at.pos;
        size_t n = p[0] != '\\' ? 0 : p[1] == '\n' ? 2 : p[1] == '\r' && p[2] == '\n' ? 3 : 0;
        if (n == 0) break;
        s->at.pos += n;
        s->at.line++;
        s->at.col = 1;
    }
    return s->at.pos < s->len ? (unsigned char)s->text[s->at.pos] : -1;
}

static void advance(Scanner *s) {
    int c = peek(s);
    if (c < 0) return;
    s->at.pos++;
    s->at.col++;
    if (c == '\n') {
        s->at.line++;
        s->at.col = 1;
    }
}

static int peek_next(Scanner *s) {
    Cursor saved = s->at;
    advance(s);
    int c = peek(s);
    s->at = saved;
    return c;
}

static Loc location(Scanner *s) {
    return (Loc){s->unit->file, s->at.line, s->at.col};
}

static bool is_word_char(int c) {
    return c == '_' || c == '$' || c >= 0x80 || (c >= 0 && isalnum(c));
}

/* Skipping and reading tokens */

static bool skip_comment(Scanner *s) {
    if (peek(s) != '/') return false;
    int next = peek_next(s);
    if (next == '/') {
        while (peek(s) >= 0 && peek(s) != '\n') advance(s);
        return true;
    }
    if (next == '*') {
        advance(s);
        advance(s);
        while (peek(s) >= 0 && !(peek(s) == '*' && peek_next(s) == '/')) advance(s);
        advance(s);
        advance(s);
        return true;
    }
    return false;
}

/* Skips spaces and comments, but stays in the current directive. */
static void skip_space(Scanner *s) {
    for (;;) {
        int c = peek(s);
        if (c >= 0 && c != '\n' && isspace(c)) advance(s);
        else if (!skip_comment(s)) return;
    }
}

/* Skips a string or character literal. An unfinished one ends with the line;
 * the C compiler reports it. */
static void skip_literal(Scanner *s) {
    int quote = peek(s);
    advance(s);
    for (;;) {
        int c = peek(s);
        if (c < 0 || c == '\n') return;
        advance(s);
        if (c == quote) return;
        if (c == '\\') advance(s);
    }
}

static const char *read_word(Scanner *s) {
    StrBuf sb = {0};
    while (is_word_char(peek(s))) {
        sb_putc(&sb, (char)peek(s));
        advance(s);
    }
    return sb_cstr(&sb);
}

/* Directives */

/* Finds a .nh file next to the including file, then in the -I directories. */
static char *find_header(Scanner *s, const char *name) {
    char *path = path_join(s->unit->file->dir, name);
    if (file_exists(path)) return path;
    for (int i = 0; i < s->t->include_dirs.len; i++) {
        path = path_join(s->t->include_dirs.data[i], name);
        if (file_exists(path)) return path;
    }
    return NULL;
}

/* The generated C is in another directory, so quoted includes are changed to
 * name the generated header (.nh) or the full path (.h). A file that isn't
 * found is left alone: the C compiler reports it if the line is used. */
static void scan_include(Scanner *s) {
    skip_space(s);
    int open = peek(s);
    if (open != '"' && open != '<') return; /* a macro */
    size_t start = s->at.pos + 1;
    size_t end = start;
    while (end < s->len && s->text[end] != '\n' && s->text[end] != (open == '<' ? '>' : '"')) end++;
    if (end == s->len || s->text[end] == '\n') return;
    char *name = xstrndup(s->text + start, end - start);
    Loc loc = location(s);

    const char *new_name = NULL;
    if (ends_with(name, ".nc")) {
        error_at(loc, "can't include '%s'; put shared declarations in a .nh file", name);
    } else if (ends_with(name, ".nh")) {
        char *path = find_header(s, name);
        if (open == '<') {
            error_at(loc, "write \"%s\" with double quotes; <...> is for C headers", name);
        } else if (path) {
            Unit *header = load_unit(s->t, path);
            if (header) new_name = header->out_name;
            else error_at(loc, "can't read '%s'", name);
        }
    } else if (open == '"') {
        char *path = path_join(s->unit->file->dir, name);
        if (file_exists(path)) new_name = path_realpath(path);
    }
    if (new_name) {
        sb_append_n(&s->out, s->text + s->copied, start - s->copied);
        sb_append(&s->out, new_name);
        s->copied = end;
    }
    s->at.col += (int)(end + 1 - s->at.pos);
    s->at.pos = end + 1;
}

static void scan_directive(Scanner *s) {
    advance(s); /* # */
    skip_space(s);
    const char *word = read_word(s);
    if (strcmp(word, "include") == 0) {
        scan_include(s);
    } else if (strcmp(word, "error") == 0 || strcmp(word, "warning") == 0 || strcmp(word, "pragma") == 0) {
        /* free text, not code */
        while (peek(s) >= 0 && peek(s) != '\n') {
            if (peek(s) == '"') skip_literal(s);
            else if (!skip_comment(s)) advance(s);
        }
    }
}

/* Code */

static void scan_word(Scanner *s) {
    Loc loc = location(s);
    const char *word = read_word(s);
    for (size_t i = 0; i < sizeof banned_words / sizeof banned_words[0]; i++) {
        if (strcmp(word, banned_words[i].word) == 0) error_at(loc, "%s", banned_words[i].message);
    }
}

static void scan_file(Scanner *s) {
    bool line_start = true; /* only spaces and comments so far on this line */
    for (int c; (c = peek(s)) >= 0;) {
        if (skip_comment(s)) continue;
        if (isspace(c)) {
            if (c == '\n') line_start = true;
            advance(s);
            continue;
        }
        bool first = line_start;
        line_start = false;
        if (c == '#' && first) scan_directive(s);
        else if (c == '"' || c == '\'') skip_literal(s);
        else if (is_word_char(c)) scan_word(s); /* also numbers */
        else advance(s);
    }
}

static void translate_unit(Translation *t, Unit *unit) {
    Scanner s = {.t = t, .unit = unit, .text = unit->file->text, .len = unit->file->len, .at = {0, 1, 1}};
    if (strncmp(s.text, "\xEF\xBB\xBF", 3) == 0) s.at.pos = s.copied = 3; /* byte order mark */

    /* Rule: a .nh file is included at most once, without include guards. */
    if (unit->is_header) sb_append(&s.out, "#pragma once\n");
    /* C compiler messages and debuggers then name the original file. */
    sb_append(&s.out, "#line 1 \"");
    for (const char *p = unit->file->path; *p; p++) {
        if (*p == '"' || *p == '\\') sb_putc(&s.out, '\\');
        sb_putc(&s.out, *p);
    }
    sb_append(&s.out, "\"\n");

    scan_file(&s);
    sb_append_n(&s.out, s.text + s.copied, s.len - s.copied);
    unit->c_text = sb_cstr(&s.out);
}

void translate_all(Translation *t) {
    /* Translating a file may add the .nh files it includes to the list. */
    for (int i = 0; i < t->units.len; i++) translate_unit(t, t->units.data[i]);
}
