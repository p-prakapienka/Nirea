/* Internal to the translator: tokens and units. */
#ifndef NIREAC_UNIT_H
#define NIREAC_UNIT_H

#include "translate.h"

typedef enum TokenKind {
    TOK_WORD,      /* names and keywords */
    TOK_NUMBER,
    TOK_LITERAL,   /* strings and characters */
    TOK_PUNCT,     /* one character, or "->" */
    TOK_DIRECTIVE, /* a whole preprocessor line; word is its name */
} TokenKind;

/* The generated C is the source text with small changes. A rule changes it by
 * setting the fields from `text` on; spaces and comments between tokens are
 * copied. */
typedef struct Token {
    TokenKind kind;
    const char *word; /* the token without line joins; "" for literals and numbers */
    size_t pos, end;  /* the source text */
    int line, col;
    int match;  /* the other bracket of a pair, or -1 */
    int parent; /* the innermost open bracket around this token, or -1 */

    const char *before;         /* C text to add before the token, or NULL */
    const char *text;           /* C text to use instead of the token, or NULL */
    int removed_to;             /* > 0: leave out the tokens up to here (exclusive) */
    struct StructDef *methods;  /* write the methods of this struct after the token */
    struct MethodCall *calls;   /* method calls whose object starts here */
} Token;

typedef struct Method {
    const char *name;
    int start; /* first token of the return type */
    int name_at;
    int open;  /* ( */
    int body;  /* { */
} Method;

typedef struct StructDef {
    const char *name;
    VEC(Method) methods;
    StrVec fields;
} StructDef;

typedef struct MethodCall {
    int dot;
    bool on_pointer; /* the object is already a pointer */
    VEC(StructDef *) owners; /* the structs that have this method */
    struct MethodCall *next;
} MethodCall;

/* One .nc or .nh file and the C file generated from it. */
struct Unit {
    SourceFile *file;
    bool is_header;       /* .nh */
    const char *out_name; /* file name of the generated C, e.g. "main_1.c" */
    const char *c_text;
    VEC(Token) tokens;
    VEC(Unit *) includes; /* .nh files */
    VEC(StructDef *) structs; /* defined here, with methods */
    bool visited;
};

/* lex.c: fills unit->tokens, and handles includes and banned words. */
void lex_unit(Translation *t, Unit *unit);

/* translate.c: the unit for a file, read the first time. NULL if it can't be
 * read. */
Unit *load_unit(Translation *t, const char *path);

/* structs.c: finds struct definitions, then methods calls and `T[]` types. */
void find_structs(Unit *unit);
void resolve_unit(Unit *unit);

/* emit.c: writes unit->c_text. */
void emit_unit(Unit *unit);

/* Helpers for tokens; false or NULL outside the file. */
bool is_tok(const Unit *unit, int i, const char *word); /* a word or punctuation */
bool is_name(const Unit *unit, int i);                  /* a word that isn't a C keyword */
bool is_type_keyword(const char *word);                 /* int, char, ... */
bool is_qualifier(const char *word);                    /* const, static, ... */
Loc token_loc(const Unit *unit, int i);

#endif
