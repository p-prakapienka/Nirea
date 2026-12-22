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
    const char *after;          /* C text to add after the token, or NULL */
    const char *definitions;    /* C lines to add before the token, or NULL */
    struct StructDef *methods;  /* write the methods of this struct after the token */
    struct Chain *chains;       /* changed expressions that start here */
    bool ends_struct;           /* the } of a struct without a ; */
    bool done;                  /* a = that belongs to a declaration */
} Token;

typedef enum TypeKind {
    TYPE_BASE,     /* int, struct Person, or a typedef name */
    TYPE_POINTER,
    TYPE_ARRAY,    /* T[] */
    TYPE_C_ARRAY,  /* T x[n] */
    TYPE_FUNCTION, /* to is the result */
} TypeKind;

struct Decl;
typedef VEC(struct Decl) DeclVec;

typedef struct Type {
    TypeKind kind;
    struct Type *to; /* the element, target or result type; may be NULL */
    const char *text; /* BASE: in C, e.g. "const struct Person" */
    const char *name; /* BASE: "Person", or NULL for int and so on */
    bool is_tag;      /* BASE: written with struct, union or enum */
    struct StructDef *def; /* BASE: if already known */
    DeclVec params;   /* FUNCTION */
} Type;

/* A declared variable, parameter, field, function or typedef. */
typedef struct Decl {
    const char *name; /* NULL for a parameter without one */
    int name_at;
    Type *type; /* NULL if not understood */
    int init;   /* the first token after =, or -1 */
    int end;    /* the token after it */
    bool is_static;
    bool is_typedef;
} Decl;

typedef struct Method {
    const char *name;
    int start; /* first token of the return type */
    int name_at;
    int open;  /* ( */
    int body;  /* { */
    Type *type;
} Method;

typedef struct StructDef {
    const char *name;
    VEC(Method) methods;
    DeclVec fields;
} StructDef;

/* An expression that is written in another way: object.name(...), array[i],
 * array.length or array.data. */
typedef struct Chain {
    enum { CHAIN_CALL, CHAIN_INDEX, CHAIN_LENGTH, CHAIN_DATA } kind;
    int at;          /* the token after the object: . or -> or [ */
    bool on_pointer; /* CALL: the object is already a pointer */
    VEC(StructDef *) owners; /* CALL: the structs that have this method */
    struct Chain *next;
} Chain;

/* A top-level declaration or function. */
typedef struct Item {
    int start, end;
    int params, body; /* ( and { of a function, or -1 */
} Item;

/* The tokens of a type `T[]`. */
typedef struct ArrayUse {
    int first, end;
    Type *type;
} ArrayUse;

/* One .nc or .nh file and the C file generated from it. */
struct Unit {
    SourceFile *file;
    bool is_header;       /* .nh */
    const char *out_name; /* file name of the generated C, e.g. "main_1.c" */
    const char *c_text;
    VEC(Token) tokens;
    VEC(Unit *) includes; /* .nh files */
    VEC(StructDef *) structs; /* defined here, with a name */
    DeclVec decls;            /* global variables, functions and typedefs */
    VEC(Item) items;
    VEC(ArrayUse) array_uses;
    bool visited;
};

/* lex.c: fills unit->tokens, and handles includes and banned words. */
void lex_unit(Translation *t, Unit *unit);

/* translate.c: the unit for a file, read the first time. NULL if it can't be
 * read. */
Unit *load_unit(Translation *t, const char *path);

/* structs.c: finds structs, methods and other global declarations. */
void find_structs(Unit *unit);
StructDef *unnamed_struct(Unit *unit, int open);

/* resolve.c: changes function bodies, method calls and arrays. */
void resolve_unit(Unit *unit);

/* emit.c: writes unit->c_text. */
void emit_unit(Unit *unit);

/* types.c */

#define TOK(i) (unit->tokens.data[i])

/* Tokens; false outside the file. */
bool is_tok(const Unit *unit, int i, const char *word); /* a word or punctuation */
bool is_word(const Unit *unit, int i);
bool is_name(const Unit *unit, int i); /* a word that isn't a C keyword */
bool is_directive(const Unit *unit, int i);
int skip(const Unit *unit, int i);
Loc token_loc(const Unit *unit, int i);

bool is_type_keyword(const char *word);  /* int, char, ... */
bool is_qualifier(const char *word);     /* const, static, ... */
bool is_tag_keyword(const char *word);   /* struct, union, enum */
bool is_attribute(const char *word);     /* __attribute__, ... */
bool is_typeof(const char *word);
bool is_control(const char *word);       /* if, for, while, switch */
bool is_other_keyword(const char *word); /* return, sizeof, ... */

Method *find_method(StructDef *def, const char *name);

/* Declarations. parse_declaration returns false if from..to-1 isn't one. */
int after_array_type(const Unit *unit, int i);
bool parse_declaration(Unit *unit, int from, int to, DeclVec *out);
void parse_params(Unit *unit, int open, DeclVec *out);
Type *method_type(Unit *unit, const Method *m);
Type *cast_type(Unit *unit, int open); /* the type in `(Person *)` */
Type *pointer_to(Type *to);
Type *struct_type(StructDef *def);

#endif
