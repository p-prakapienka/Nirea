/* Words, declarations and types: as much of C's rules as Nireac's own rules
 * need. A type that isn't understood is NULL, and is left to the C compiler. */
#include <string.h>

#include "unit.h"

/* Words */

static bool in_list(const char *word, const char *const *list) {
    for (; *list; list++) {
        if (strcmp(word, *list) == 0) return true;
    }
    return false;
}

bool is_type_keyword(const char *word) {
    static const char *const list[] = {"void",   "char",     "short", "int",   "long",     "float", "double",
                                       "signed", "unsigned", "_Bool", "bool",  "_Complex", NULL};
    return in_list(word, list);
}

bool is_qualifier(const char *word) {
    static const char *const list[] = {"const",  "volatile", "restrict", "static",        "extern",    "register", "auto",
                                       "inline", "typedef",  "_Atomic",  "_Thread_local", "_Noreturn", "__extension__", NULL};
    return in_list(word, list);
}

bool is_tag_keyword(const char *word) {
    static const char *const list[] = {"struct", "union", "enum", NULL};
    return in_list(word, list);
}

bool is_attribute(const char *word) {
    static const char *const list[] = {"__attribute__", "__declspec", "_Alignas", "asm", "__asm__", "__asm", NULL};
    return in_list(word, list);
}

bool is_typeof(const char *word) {
    static const char *const list[] = {"typeof", "__typeof__", "__typeof", NULL};
    return in_list(word, list);
}

bool is_control(const char *word) {
    static const char *const list[] = {"if", "for", "while", "switch", NULL};
    return in_list(word, list);
}

bool is_other_keyword(const char *word) {
    static const char *const list[] = {"return", "break",    "continue", "case",     "default",        "do",
                                       "else",   "goto",     "sizeof",   "_Alignof", "_Static_assert", "_Generic",
                                       NULL};
    return in_list(word, list);
}

/* Tokens */

bool is_tok(const Unit *unit, int i, const char *word) {
    return i >= 0 && i < unit->tokens.len && (TOK(i).kind == TOK_WORD || TOK(i).kind == TOK_PUNCT) &&
           strcmp(TOK(i).word, word) == 0;
}

bool is_word(const Unit *unit, int i) {
    return i >= 0 && i < unit->tokens.len && TOK(i).kind == TOK_WORD;
}

bool is_name(const Unit *unit, int i) {
    if (!is_word(unit, i)) return false;
    const char *w = TOK(i).word;
    return !is_type_keyword(w) && !is_qualifier(w) && !is_tag_keyword(w) && !is_attribute(w) && !is_typeof(w) &&
           !is_control(w) && !is_other_keyword(w);
}

Loc token_loc(const Unit *unit, int i) {
    return (Loc){unit->file, TOK(i).line, TOK(i).col};
}

/* The token after i, or after its closing bracket if i opens a pair. */
int skip(const Unit *unit, int i) {
    return TOK(i).match > i ? TOK(i).match + 1 : i + 1;
}

bool is_directive(const Unit *unit, int i) {
    return i >= 0 && i < unit->tokens.len && TOK(i).kind == TOK_DIRECTIVE;
}

Method *find_method(StructDef *def, const char *name) {
    for (int i = 0; i < def->methods.len; i++) {
        if (strcmp(def->methods.data[i].name, name) == 0) return &def->methods.data[i];
    }
    return NULL;
}

/* Declarations */

/* After the [] pairs of a type like `char[][] x`, the index of x. Otherwise -1.
 * There can be stars between them: `int[] *x` is a pointer to an array. */
int after_array_type(const Unit *unit, int i) {
    if (!is_tok(unit, i, "[") || !is_tok(unit, i + 1, "]")) return -1;
    while (is_tok(unit, i, "[") && is_tok(unit, i + 1, "]")) i += 2;
    while (is_tok(unit, i, "*")) i++;
    return is_name(unit, i) ? i : -1;
}

/* If a declaration starts at i, returns the index after its type, else -1. */
static int after_type(const Unit *unit, int i) {
    bool have_type = false;
    while (is_word(unit, i)) {
        const char *w = TOK(i).word;
        if (is_qualifier(w)) {
            i++;
        } else if (is_type_keyword(w)) {
            have_type = true;
            i++;
        } else if (is_tag_keyword(w)) {
            have_type = true;
            i++;
            if (is_name(unit, i)) i++;
            if (is_tok(unit, i, "{")) i = skip(unit, i);
        } else if (is_attribute(w) || is_typeof(w)) {
            if (is_typeof(w)) have_type = true;
            i++;
            if (is_tok(unit, i, "(")) i = skip(unit, i);
        } else if (!is_name(unit, i) || have_type) {
            break;
        } else {
            /* `Person x`, `Person *x` or `Person[] x`, but not `x = 1` or `f(x)` */
            int next = i + 1;
            while (is_tok(unit, next, "*")) next++;
            if (after_array_type(unit, next) >= 0) next = after_array_type(unit, next);
            while (is_tok(unit, next, "*") || (is_word(unit, next) && is_qualifier(TOK(next).word))) next++;
            if (!is_name(unit, next)) return -1;
            have_type = true;
            i++;
        }
    }
    return have_type ? i : -1;
}

static Type *new_type(TypeKind kind, Type *to) {
    Type *t = NEW(Type);
    t->kind = kind;
    t->to = to;
    return t;
}

Type *pointer_to(Type *to) {
    return new_type(TYPE_POINTER, to);
}

Type *struct_type(StructDef *def) {
    Type *t = new_type(TYPE_BASE, NULL);
    t->def = def;
    t->name = t->text = def->name;
    return t;
}

static void add_text(StrBuf *sb, const char *word) {
    if (sb->len > 0) sb_putc(sb, ' ');
    sb_append(sb, word);
}

/* Reads the type at the start of a declaration, before the names. In
 * `char *[] a, b` that is `char *[]`, and in `char *a, b` it is `char`. Stores
 * the index after it in *after. */
static Type *parse_type(Unit *unit, int from, int to, int *after, bool *is_static, bool *is_typedef) {
    Type *t = new_type(TYPE_BASE, NULL);
    StrBuf text = {0};
    int i = from, first = -1;
    bool have_type = false;
    while (i < to && is_word(unit, i)) {
        const char *w = TOK(i).word;
        int start = i;
        bool part = true;
        if (is_tag_keyword(w)) {
            t->is_tag = have_type = true;
            add_text(&text, w);
            i++;
            if (is_name(unit, i) && i < to) {
                t->name = TOK(i).word;
                add_text(&text, t->name);
                i++;
            }
            if (is_tok(unit, i, "{") && TOK(i).match > 0) {
                if (!t->name && strcmp(w, "struct") == 0) t->def = unnamed_struct(unit, i);
                i = skip(unit, i);
            }
        } else if (is_type_keyword(w)) {
            have_type = true;
            add_text(&text, w);
            i++;
        } else if (is_qualifier(w)) {
            part = strcmp(w, "const") == 0 || strcmp(w, "volatile") == 0;
            if (part) add_text(&text, w);
            if (strcmp(w, "static") == 0 || strcmp(w, "extern") == 0) *is_static = true;
            if (strcmp(w, "typedef") == 0) *is_typedef = true;
            i++;
        } else if (is_attribute(w) || is_typeof(w)) {
            if (is_typeof(w)) return NULL;
            part = false;
            i++;
            if (is_tok(unit, i, "(")) i = skip(unit, i);
        } else if (is_name(unit, i) && !have_type) {
            t->name = w;
            have_type = true;
            add_text(&text, w);
            i++;
        } else {
            break;
        }
        if (part && first < 0) first = start;
    }
    *after = i;
    if (!have_type) return NULL;
    t->text = sb_cstr(&text);

    int last_pair = -1; /* the last [] belongs to the type, and all before it */
    for (int k = i; k < to; k++) {
        if (is_tok(unit, k, "[") && is_tok(unit, k + 1, "]")) last_pair = k++;
        else if (!is_tok(unit, k, "*") && !is_tok(unit, k, "const")) break;
    }
    if (last_pair < 0) return t;
    int name = last_pair + 2;
    while (is_tok(unit, name, "*") || is_tok(unit, name, "const")) name++;
    if (!is_name(unit, name)) return t;
    for (; i < last_pair + 2; i++) {
        if (is_tok(unit, i, "*")) t = pointer_to(t);
        if (is_tok(unit, i, "[")) t = new_type(TYPE_ARRAY, t);
    }
    *after = i;
    ArrayUse use = {first, i, t};
    for (int k = 0; k < unit->array_uses.len; k++) {
        if (unit->array_uses.data[k].first == first) return t;
    }
    vec_push(unit->array_uses, use);
    return t;
}

static Type *function_type(Unit *unit, Type *result, int open) {
    Type *f = new_type(TYPE_FUNCTION, result);
    if (TOK(open).match > 0) parse_params(unit, open, &f->params);
    return f;
}

/* One name with its *, [] and (): `*name[10]`. */
static void parse_declarator(Unit *unit, int from, int to, Type *type, Decl *decl) {
    decl->name_at = decl->init = -1;
    decl->end = to;
    int i = from;
    while (i < to && (is_tok(unit, i, "*") || (is_word(unit, i) && is_qualifier(TOK(i).word)))) {
        if (is_tok(unit, i, "*") && type) type = pointer_to(type);
        i++;
    }
    while (is_word(unit, i) && is_attribute(TOK(i).word)) i = skip(unit, i + 1);
    if (i < to && is_tok(unit, i, "(")) { /* int (*name)(int) */
        type = NULL;
        for (int k = i + 1; k < TOK(i).match && decl->name_at < 0; k++) {
            if (is_name(unit, k)) decl->name_at = k;
        }
        i = skip(unit, i);
    } else if (i < to && is_name(unit, i)) {
        decl->name_at = i++;
        if (is_tok(unit, i, "(")) {
            type = function_type(unit, type, i);
            i = skip(unit, i);
        } else {
            int dims = 0;
            for (; i < to && is_tok(unit, i, "[") && TOK(i).match > 0; i = skip(unit, i)) dims++;
            for (; type && dims > 0; dims--) type = new_type(TYPE_C_ARRAY, type);
        }
    }
    if (decl->name_at >= 0) decl->name = TOK(decl->name_at).word;
    decl->type = type;
    for (; i < to; i = skip(unit, i)) {
        if (!is_tok(unit, i, "=")) continue;
        decl->init = i + 1;
        break;
    }
}

bool parse_declaration(Unit *unit, int from, int to, DeclVec *out) {
    if (after_type(unit, from) < 0) return false;
    Decl decl = {0};
    int i;
    Type *type = parse_type(unit, from, to, &i, &decl.is_static, &decl.is_typedef);
    if (!type) i = after_type(unit, from);
    for (int part = i; part <= to;) {
        int end = part;
        while (end < to && !is_tok(unit, end, ",")) end = skip(unit, end);
        if (end > to) end = to;
        parse_declarator(unit, part, end, type, &decl);
        if (decl.name) vec_push(*out, decl);
        decl.name = NULL;
        part = end + 1;
    }
    return true;
}

/* Parameters keep their position: one that isn't understood has no type. */
void parse_params(Unit *unit, int open, DeclVec *out) {
    int close = TOK(open).match;
    if (close == open + 1 || (close == open + 2 && is_tok(unit, open + 1, "void"))) return;
    for (int part = open + 1; part < close;) {
        int end = part;
        while (end < close && !is_tok(unit, end, ",")) end = skip(unit, end);
        Decl decl = {.name_at = -1, .init = -1, .end = end};
        if (after_type(unit, part) >= 0) {
            int i;
            Type *type = parse_type(unit, part, end, &i, &decl.is_static, &decl.is_typedef);
            if (type) parse_declarator(unit, i, end, type, &decl);
        }
        vec_push(*out, decl);
        part = end + 1;
    }
}

/* Function types of methods */

Type *method_type(Unit *unit, const Method *m) {
    DeclVec decls = {0};
    parse_declaration(unit, m->start, m->body, &decls);
    return decls.len > 0 ? decls.data[0].type : NULL;
}

Type *cast_type(Unit *unit, int open) {
    int i, close = TOK(open).match;
    bool ignored = false;
    Type *type = parse_type(unit, open + 1, close, &i, &ignored, &ignored);
    for (; type && i < close; i++) {
        if (is_tok(unit, i, "*")) type = pointer_to(type);
        else if (is_tok(unit, i, "[")) type = new_type(TYPE_C_ARRAY, type), i = TOK(i).match;
        else if (!is_word(unit, i)) return NULL;
    }
    return type;
}
