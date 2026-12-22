/* Splits a file into tokens. This is also where the rules about includes and
 * banned words are applied. */
#include <ctype.h>
#include <string.h>

#include "platform.h"
#include "unit.h"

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
} Scanner;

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
static void scan_include(Scanner *s, Token *directive) {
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
            if (header) {
                new_name = header->out_name;
                vec_push(s->unit->includes, header);
            } else {
                error_at(loc, "can't read '%s'", name);
            }
        }
    } else if (open == '"') {
        char *path = path_join(s->unit->file->dir, name);
        if (file_exists(path)) new_name = path_realpath(path);
    }
    if (new_name) {
        directive->text = fmt_str("%.*s%s\"", (int)(start - directive->pos), s->text + directive->pos, new_name);
    }
    s->at.col += (int)(end + 1 - s->at.pos);
    s->at.pos = end + 1;
}

static const char *scan_word(Scanner *s) {
    Loc loc = location(s);
    const char *word = read_word(s);
    for (size_t i = 0; i < sizeof banned_words / sizeof banned_words[0]; i++) {
        if (strcmp(word, banned_words[i].word) == 0) error_at(loc, "%s", banned_words[i].message);
    }
    return word;
}

/* Reads a directive up to the end of its line. */
static void scan_directive(Scanner *s, Token *tok) {
    advance(s); /* # */
    skip_space(s);
    tok->word = read_word(s);
    bool is_text = strcmp(tok->word, "error") == 0 || strcmp(tok->word, "warning") == 0 ||
                   strcmp(tok->word, "pragma") == 0;
    if (strcmp(tok->word, "include") == 0) scan_include(s, tok);
    size_t rest = s->at.pos;
    for (int c; (c = peek(s)) >= 0 && c != '\n';) {
        if (skip_comment(s)) continue;
        if (c == '"' || (c == '\'' && !is_text)) skip_literal(s);
        else if (is_word_char(c) && !is_text) scan_word(s);
        else advance(s);
    }
    if (tok->text) tok->text = fmt_str("%s%.*s", tok->text, (int)(s->at.pos - rest), s->text + rest);
}

static void scan_tokens(Scanner *s) {
    bool line_start = true; /* only spaces and comments so far on this line */
    for (int c; (c = peek(s)) >= 0;) {
        if (skip_comment(s)) continue;
        if (isspace(c)) {
            if (c == '\n') line_start = true;
            advance(s);
            continue;
        }
        Token tok = {.word = "", .pos = s->at.pos, .line = s->at.line, .col = s->at.col, .match = -1, .parent = -1};
        if (c == '#' && line_start) {
            tok.kind = TOK_DIRECTIVE;
            scan_directive(s, &tok);
        } else if (c == '"' || c == '\'') {
            tok.kind = TOK_LITERAL;
            skip_literal(s);
        } else if (isdigit(c) || (c == '.' && isdigit(peek_next(s)))) {
            tok.kind = TOK_NUMBER;
            advance(s);
            while (is_word_char(peek(s)) || peek(s) == '.') advance(s);
        } else if (is_word_char(c)) {
            tok.kind = TOK_WORD;
            tok.word = scan_word(s);
        } else if (c == '-' && peek_next(s) == '>') {
            tok.kind = TOK_PUNCT;
            tok.word = "->";
            advance(s);
            advance(s);
        } else {
            tok.kind = TOK_PUNCT;
            tok.word = fmt_str("%c", c);
            advance(s);
        }
        line_start = false;
        tok.end = s->at.pos;
        vec_push(s->unit->tokens, tok);
    }
}

/* Finds bracket pairs. The branches of an #if can each open the same block,
 * so every branch starts with the brackets that were open at the #if. */
static void match_brackets(Unit *unit) {
    VEC(int) conditions = {0};
    int open = -1; /* the innermost open bracket */
    for (int i = 0; i < unit->tokens.len; i++) {
        Token *tok = &unit->tokens.data[i];
        tok->parent = open;
        const char *w = tok->word;
        if (tok->kind == TOK_DIRECTIVE) {
            if (strncmp(w, "if", 2) == 0) {
                vec_push(conditions, open);
            } else if (strncmp(w, "el", 2) == 0) {
                if (conditions.len > 0) open = conditions.data[conditions.len - 1];
            } else if (strcmp(w, "endif") == 0) {
                if (conditions.len > 0) conditions.len--;
            }
        } else if (tok->kind == TOK_PUNCT && strchr("([{", w[0])) {
            open = i;
        } else if (tok->kind == TOK_PUNCT && strchr(")]}", w[0]) && open >= 0) {
            Token *opener = &unit->tokens.data[open];
            if (w[0] != (opener->word[0] == '(' ? ')' : opener->word[0] == '[' ? ']' : '}')) continue;
            opener->match = i;
            tok->match = open;
            open = tok->parent = opener->parent;
        }
    }
}

void lex_unit(Translation *t, Unit *unit) {
    Scanner s = {.t = t, .unit = unit, .text = unit->file->text, .len = unit->file->len, .at = {0, 1, 1}};
    if (strncmp(s.text, "\xEF\xBB\xBF", 3) == 0) s.at.pos = 3; /* byte order mark */
    scan_tokens(&s);
    match_brackets(unit);
}
