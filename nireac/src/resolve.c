/* Changes function bodies: fields and methods used by name, method calls, and
 * arrays.
 *
 *     name                 =>  this->name                       in a method
 *     person.getName()     =>  Person_getName(&(person))
 *     names[i]             =>  NC_AT((names), (i))              if names is a T[]
 *     names.length         =>  NC_LENGTH((names))
 *     int[] a = {1, 2};    =>  nc_array_int a = NC_ARRAY_OF(nc_array_int, int, {1, 2});
 *     int[] a = int[n];    =>  nc_array_int a = (nc_array_int)nc_new(sizeof(int), 1, ...);
 *
 * The NC_ macros are in runtime/nireac_rt.h. If the type of an expression
 * isn't clear, the text stays as it is and the C compiler reports an error,
 * since a T[] is a type of its own in C. */
#include <string.h>

#include "unit.h"

/* A local variable or parameter, and the tokens where it is in scope. */
typedef struct Local {
    Decl decl;
    int from, to;
} Local;

typedef struct Scope {
    Unit *unit;
    VEC(StructDef *) structs; /* in this file and the .nh files it includes */
    DeclVec globals;
    /* in a function */
    VEC(Local) locals;
    StructDef *def; /* in a method */
    Type *result;
} Scope;

/* Collects the declarations of a unit and of all files it includes. */
static void collect_visible(Unit *unit, Scope *sc) {
    if (unit->visited) return;
    unit->visited = true;
    for (int i = 0; i < unit->includes.len; i++) collect_visible(unit->includes.data[i], sc);
    for (int i = 0; i < unit->structs.len; i++) vec_push(sc->structs, unit->structs.data[i]);
    for (int i = 0; i < unit->decls.len; i++) vec_push(sc->globals, unit->decls.data[i]);
}

static void clear_visited(Unit *unit) {
    if (!unit->visited) return;
    unit->visited = false;
    for (int i = 0; i < unit->includes.len; i++) clear_visited(unit->includes.data[i]);
}

/* Is (...) a cast such as (int) or (Person *)? */
static bool is_cast(const Scope *sc, int open) {
    const Unit *unit = sc->unit;
    int first = open + 1, last = TOK(open).match - 1;
    if (is_tok(unit, last, "*")) return true;
    if (!is_word(unit, first)) return false;
    if (!is_name(unit, first)) return !is_tok(unit, first, "sizeof");
    for (int i = 0; first == last && i < sc->structs.len; i++) {
        if (is_tok(unit, first, sc->structs.data[i]->name)) return true;
    }
    return false;
}

/* The first token of the expression before a `.`, `->`, `[` or `=`, as in
 * people[i].name or find(x)->friend.name. -1 if it isn't clear. */
static int object_start(const Scope *sc, int dot) {
    const Unit *unit = sc->unit;
    int i = dot - 1;
    while (i >= 0) {
        int start;
        if (is_tok(unit, i, "]")) {
            i = TOK(i).match - 1;
            continue;
        }
        if (is_tok(unit, i, ")")) {
            start = TOK(i).match;
            if (start < 0) return -1;
            int prev = start - 1;
            bool is_call = is_name(unit, prev) || is_tok(unit, prev, "]");
            if (is_tok(unit, prev, ")") && TOK(prev).match >= 0) {
                int open = TOK(prev).match;
                is_call = !(is_word(unit, open - 1) && is_control(TOK(open - 1).word)) && !is_cast(sc, open);
            }
            if (is_call) {
                i = prev;
                continue;
            }
        } else if (is_tok(unit, i, "}")) { /* (Point){1, 2} */
            int open = TOK(i).match;
            if (open < 0 || !is_tok(unit, open - 1, ")")) return -1;
            start = TOK(open - 1).match;
            if (start < 0) return -1;
        } else if (is_name(unit, i) || TOK(i).kind == TOK_LITERAL || TOK(i).kind == TOK_NUMBER) {
            start = i;
        } else {
            return -1;
        }
        if (!is_tok(unit, start - 1, ".") && !is_tok(unit, start - 1, "->")) return start;
        i = start - 2;
    }
    return -1;
}

/* Types */

static StructDef *struct_named(const Scope *sc, const char *name) {
    for (int i = 0; name && i < sc->structs.len; i++) {
        if (strcmp(sc->structs.data[i]->name, name) == 0) return sc->structs.data[i];
    }
    return NULL;
}

/* Replaces a typedef name by its type, as far as it is known. */
static Type *resolve(const Scope *sc, Type *t) {
    for (int steps = 0; t && t->kind == TYPE_BASE && !t->is_tag && !t->def && t->name && steps < 100; steps++) {
        Type *next = NULL;
        for (int i = 0; !next && i < sc->globals.len; i++) {
            const Decl *d = &sc->globals.data[i];
            if (d->is_typedef && strcmp(d->name, t->name) == 0) next = d->type;
        }
        if (!next) break;
        t = next;
    }
    return t;
}

static StructDef *struct_of(const Scope *sc, Type *t) {
    t = resolve(sc, t);
    if (!t || t->kind != TYPE_BASE) return NULL;
    return t->def ? t->def : struct_named(sc, t->name);
}

static bool is_kind(const Scope *sc, Type *t, TypeKind kind) {
    t = resolve(sc, t);
    return t && t->kind == kind;
}

/* The type in C, and as a part of a name: `struct Cat *` and `Cat_ptr`. */
static void write_type(const Scope *sc, Type *t, StrBuf *text, StrBuf *name) {
    if (!t) return;
    if (t->kind == TYPE_ARRAY) {
        StrBuf element = {0}, ignored = {0};
        write_type(sc, t->to, &ignored, &element);
        sb_printf(text, "nc_array_%s", sb_cstr(&element));
        sb_printf(name, "nc_array_%s", sb_cstr(&element));
    } else if (t->kind != TYPE_BASE) {
        write_type(sc, t->to, text, name);
        sb_append(text, " *");
        sb_append(name, "_ptr");
    } else {
        /* Person and struct Person are the same type */
        StructDef *def = t->name ? struct_named(sc, t->name) : NULL;
        bool plain = def && (strcmp(t->text, t->name) == 0 || strcmp(t->text, fmt_str("struct %s", t->name)) == 0);
        sb_append(text, plain ? fmt_str("struct %s", t->name) : t->text);
        for (const char *p = plain ? t->name : t->text; *p; p++) sb_putc(name, *p == ' ' ? '_' : *p);
    }
}

static const char *type_text(const Scope *sc, Type *t) {
    StrBuf text = {0}, name = {0};
    write_type(sc, t, &text, &name);
    return sb_cstr(&text);
}

static const Decl *find_field(const StructDef *def, const char *name) {
    for (int i = 0; def && i < def->fields.len; i++) {
        if (strcmp(def->fields.data[i].name, name) == 0) return &def->fields.data[i];
    }
    return NULL;
}

static const Local *find_local(const Scope *sc, const char *name, int at) {
    for (int i = sc->locals.len - 1; i >= 0; i--) { /* inner scopes come later */
        const Local *l = &sc->locals.data[i];
        if (at >= l->from && at < l->to && strcmp(l->decl.name, name) == 0) return l;
    }
    return NULL;
}

/* The type of the name at i. */
static Type *type_of_name(const Scope *sc, int i) {
    const Unit *unit = sc->unit;
    const char *name = TOK(i).word;
    if (sc->def && strcmp(name, "this") == 0) return pointer_to(struct_type(sc->def));
    const Local *local = find_local(sc, name, i);
    if (local) return local->decl.type;
    if (sc->def) {
        Method *m = is_tok(unit, i + 1, "(") ? find_method(sc->def, name) : NULL;
        if (m) return m->type;
        const Decl *field = find_field(sc->def, name);
        if (field) return field->type;
    }
    for (int k = sc->globals.len - 1; k >= 0; k--) {
        const Decl *d = &sc->globals.data[k];
        if (!d->is_typedef && strcmp(d->name, name) == 0) return d->type;
    }
    return NULL;
}

/* The type of the expression in from..to-1, or NULL if it isn't a chain such
 * as `*p`, `(x)`, `people[i].getName()` with known types. */
static Type *type_of(const Scope *sc, int from, int to) {
    Unit *unit = sc->unit;
    if (from >= to) return NULL;
    if (is_tok(unit, from, "*")) {
        Type *t = resolve(sc, type_of(sc, from + 1, to));
        return t && t->kind != TYPE_BASE && t->kind != TYPE_ARRAY ? t->to : NULL;
    }
    if (is_tok(unit, from, "&")) {
        Type *t = type_of(sc, from + 1, to);
        return t ? pointer_to(t) : NULL;
    }
    int i = from;
    Type *t;
    if (is_tok(unit, i, "(") && TOK(i).match > 0) {
        int close = TOK(i).match;
        if (is_cast(sc, i)) {
            t = cast_type(unit, i);
            i = close + 1;
            if (!is_tok(unit, i, "{")) return t; /* the rest is what is cast */
            i = skip(unit, i);
        } else {
            t = type_of(sc, i + 1, close);
            i = close + 1;
        }
    } else if (is_name(unit, i)) {
        t = type_of_name(sc, i++);
    } else {
        return NULL;
    }
    while (t && i < to) {
        t = resolve(sc, t);
        if (is_tok(unit, i, "[")) {
            if (t->kind == TYPE_BASE || t->kind == TYPE_FUNCTION) return NULL;
            t = t->to;
            i = skip(unit, i);
        } else if (is_tok(unit, i, "(")) {
            if (t->kind != TYPE_FUNCTION) return NULL;
            t = t->to;
            i = skip(unit, i);
        } else if ((is_tok(unit, i, ".") || is_tok(unit, i, "->")) && is_name(unit, i + 1)) {
            const char *name = TOK(i + 1).word;
            if (t->kind == TYPE_ARRAY) {
                if (strcmp(name, "data") != 0) return NULL;
                t = pointer_to(t->to);
            } else {
                StructDef *def = struct_of(sc, t->kind == TYPE_BASE ? t : t->to);
                Method *m = def && is_tok(unit, i + 2, "(") ? find_method(def, name) : NULL;
                const Decl *field = find_field(def, name);
                t = m ? m->type : field ? field->type : NULL;
            }
            i += 2;
        } else {
            return NULL;
        }
    }
    return i == to ? t : NULL;
}

/* Local variables */

/* Is this { a block of statements, not the values of an initialiser? */
static bool is_block(const Unit *unit, int open) {
    if (open < 0 || !is_tok(unit, open, "{")) return false;
    int prev = open - 1;
    if (is_tok(unit, prev, ")")) {
        int before = TOK(prev).match - 1; /* if (...) { or f(...) {, not (Point) { */
        return is_word(unit, before) && !is_other_keyword(TOK(before).word);
    }
    if (is_tok(unit, prev, "{") || is_tok(unit, prev, "}") || is_directive(unit, prev)) {
        return is_block(unit, TOK(open).parent);
    }
    return is_tok(unit, prev, ";") || is_tok(unit, prev, ":") || is_tok(unit, prev, "(") ||
           is_tok(unit, prev, "else") || is_tok(unit, prev, "do");
}

/* The index after the statement that starts at i. */
static int statement_end(const Unit *unit, int i, int limit) {
    while (i < limit && is_word(unit, i) && (is_control(TOK(i).word) || is_tok(unit, i, "else"))) {
        bool is_if = is_tok(unit, i, "if");
        i++;
        if (is_tok(unit, i, "(")) i = skip(unit, i);
        if (is_if) {
            i = statement_end(unit, i, limit);
            if (!is_tok(unit, i, "else")) return i;
        }
    }
    if (is_tok(unit, i, "{")) return skip(unit, i);
    while (i < limit && !is_tok(unit, i, ";")) i = skip(unit, i);
    return i + 1;
}

static void find_locals(Scope *sc, int params, int body) {
    Unit *unit = sc->unit;
    int end = TOK(body).match;
    DeclVec decls = {0};
    parse_params(unit, params, &decls);
    sc->locals.len = 0;
    for (int i = 0; i < decls.len; i++) {
        if (decls.data[i].name) vec_push(sc->locals, ((Local){decls.data[i], body, end}));
    }
    for (int i = body + 1; i < end; i++) {
        int scope_end;
        if (is_tok(unit, i - 1, "(") && is_tok(unit, i - 2, "for")) {
            scope_end = statement_end(unit, i - 2, end);
        } else if ((is_tok(unit, i - 1, "{") || is_tok(unit, i - 1, "}") || is_tok(unit, i - 1, ";") ||
                    is_directive(unit, i - 1)) &&
                   is_block(unit, TOK(i).parent)) {
            scope_end = TOK(TOK(i).parent).match;
            if (scope_end < 0) scope_end = end;
        } else {
            continue;
        }
        int to = i;
        while (to < end && !is_tok(unit, to, ";") && !is_tok(unit, to, ")")) to = skip(unit, to);
        decls.len = 0;
        if (to > end || !parse_declaration(unit, i, to, &decls)) continue;
        for (int k = 0; k < decls.len; k++) {
            vec_push(sc->locals, ((Local){decls.data[k], decls.data[k].name_at, scope_end}));
        }
    }
}

/* Fields and methods used by name */

static void change_names(Scope *sc, int body) {
    Unit *unit = sc->unit;
    for (int i = body + 1; i < TOK(body).match; i++) {
        if (!is_word(unit, i)) continue;
        if (is_tok(unit, i - 1, ".") || is_tok(unit, i - 1, "->")) continue; /* a member of something else */
        if (is_word(unit, i - 1) && is_tag_keyword(TOK(i - 1).word)) continue;
        const char *name = TOK(i).word;
        if (strcmp(name, "this") == 0) {
            if (is_tok(unit, i + 1, ".")) TOK(i + 1).word = TOK(i + 1).text = "->";
        } else if (find_local(sc, name, i)) {
            continue;
        } else if (find_method(sc->def, name) && is_tok(unit, i + 1, "(") && TOK(i + 1).match > 0) {
            TOK(i).text = fmt_str("%s_%s", sc->def->name, name);
            TOK(i + 1).text = TOK(i + 1).match > i + 2 ? "(this, " : "(this";
        } else if (find_field(sc->def, name)) {
            TOK(i).text = fmt_str("this->%s", name);
        }
    }
}

/* Creating arrays */

static bool is_literal(const Unit *unit, int i) {
    return TOK(i).kind == TOK_LITERAL && unit->file->text[TOK(i).pos] == '"';
}

/* If from..to-1 is `T[a][b]`, where T[][] is the wanted type, changes it to a
 * call. `element` is the type of the elements of the wanted type. */
static bool change_new_array(Scope *sc, int from, int to, Type *type) {
    Unit *unit = sc->unit;
    int open = from;
    while (open < to && !is_tok(unit, open, "[")) {
        if (!is_word(unit, open) && !is_tok(unit, open, "*")) return false;
        open++;
    }
    if (open == from || open == to) return false;
    /* The words must be the element type. */
    int dims = 0;
    Type *element = type;
    for (int i = open; i < to; i = TOK(i).match + 1) {
        if (!is_tok(unit, i, "[") || TOK(i).match <= i + 1 || !is_kind(sc, element, TYPE_ARRAY)) return false;
        element = resolve(sc, element)->to;
        dims++;
    }
    Type *base = element;
    int stars = 0;
    while (base && base->kind == TYPE_POINTER) base = base->to, stars++;
    if (!base || base->kind != TYPE_BASE) return false;
    StrBuf words = {0};
    for (int i = from; i < open; i++) {
        if (is_tok(unit, i, "*")) stars--;
        else sb_printf(&words, "%s%s", words.len ? " " : "", TOK(i).word);
    }
    const char *w = sb_cstr(&words);
    if (stars != 0 || (strcmp(w, base->text) != 0 && !(base->name && strcmp(w, base->name) == 0) &&
                       strcmp(w, fmt_str("struct %s", base->text)) != 0)) {
        return false;
    }

    for (int i = from; i < open; i++) TOK(i).text = "";
    TOK(from).text = fmt_str("((%s)nc_new(sizeof(%s), %d, (const long long[]){", type_text(sc, resolve(sc, type)),
                             type_text(sc, element), dims);
    for (int i = open; i < to; i = TOK(i).match + 1) {
        TOK(i).text = i == open ? "" : ", ";
        TOK(TOK(i).match).text = TOK(i).match + 1 == to ? "}))" : "";
    }
    return true;
}

/* Changes the value from..to-1, which is given to something of this type:
 * `{...}`, a string or `T[n]` for an array, also inside `{...}` for a struct. */
static void change_value(Scope *sc, int from, int to, Type *type, bool is_static) {
    Unit *unit = sc->unit;
    type = resolve(sc, type);
    if (!type || from >= to) return;
    const char *prefix = is_static ? "NC_STATIC_" : "NC_";
    bool braces = is_tok(unit, from, "{") && TOK(from).match == to - 1;

    if (type->kind == TYPE_ARRAY && !braces) {
        bool all_literals = true;
        for (int i = from; i < to; i++) all_literals = all_literals && is_literal(unit, i);
        const char *element = type->to && type->to->kind == TYPE_BASE ? type->to->text : "";
        if (all_literals && (strcmp(element, "char") == 0 || strcmp(element, "const char") == 0)) {
            TOK(from).before = fmt_str("%sSTRING(%s, %s, ", prefix, type_text(sc, type), element);
            TOK(to - 1).after = ")";
        } else {
            change_new_array(sc, from, to, type);
        }
        return;
    }
    if (!braces) return;

    StructDef *def = struct_of(sc, type);
    if (type->kind == TYPE_ARRAY) {
        TOK(from).before = fmt_str("%sARRAY_OF(%s, %s, ", prefix, type_text(sc, type), type_text(sc, type->to));
        TOK(to - 1).after = ")";
    } else if (type->kind != TYPE_C_ARRAY && !def) {
        return;
    }
    int field = 0;
    for (int start = from + 1; start < to - 1;) {
        int end = start;
        while (end < to - 1 && !is_tok(unit, end, ",")) end = skip(unit, end);
        int value = start;
        Type *wanted = type->to;
        if (def) { /* .name = value */
            if (is_tok(unit, start, ".") && is_tok(unit, start + 2, "=")) {
                for (field = 0; field < def->fields.len; field++) {
                    if (is_tok(unit, start + 1, def->fields.data[field].name)) break;
                }
                value = start + 3;
            }
            if (field >= def->fields.len) return;
            wanted = def->fields.data[field++].type;
        } else if (is_tok(unit, start, "[") && is_tok(unit, TOK(start).match + 1, "=")) { /* [i] = value */
            value = TOK(start).match + 2;
        }
        /* C can leave out inner braces. Then the positions aren't clear. */
        bool nested = is_kind(sc, wanted, TYPE_C_ARRAY) || struct_of(sc, wanted);
        if (nested && !is_tok(unit, value, "{") && !is_literal(unit, value) && !type_of(sc, value, end)) return;
        change_value(sc, value, end, wanted, is_static);
        start = end + 1;
    }
}

static void change_variable(Scope *sc, const Decl *decl, bool is_global) {
    Unit *unit = sc->unit;
    if (decl->init < 0) return;
    TOK(decl->init - 1).done = true;
    if (!is_global && decl->is_static && is_kind(sc, decl->type, TYPE_ARRAY) && !is_tok(unit, decl->init, "NULL")) {
        error_at(token_loc(unit, decl->name_at), "a static array in a function can't have a value; make it global");
        return;
    }
    change_value(sc, decl->init, decl->end, decl->type, is_global || decl->is_static);
}

/* Expressions */

static void add_chain(Unit *unit, int start, Chain *chain) {
    chain->next = TOK(start).chains;
    TOK(start).chains = chain;
}

static void change_method_call(Scope *sc, int dot) {
    Unit *unit = sc->unit;
    Chain *chain = NEW(Chain);
    chain->kind = CHAIN_CALL;
    chain->at = dot;
    chain->on_pointer = is_tok(unit, dot, "->");
    for (int k = 0; k < sc->structs.len; k++) {
        StructDef *def = sc->structs.data[k];
        bool known = !find_method(def, TOK(dot + 1).word);
        for (int n = 0; !known && n < chain->owners.len; n++) {
            known = strcmp(chain->owners.data[n]->name, def->name) == 0; /* the other branch of an #if */
        }
        if (!known) vec_push(chain->owners, def);
    }
    if (chain->owners.len == 0) return; /* a function pointer field, or an error for the C compiler */
    int start = object_start(sc, dot);
    if (start >= 0) add_chain(unit, start, chain);
}

/* a[i], a.length and a.data */
static void change_array_use(Scope *sc, int at) {
    Unit *unit = sc->unit;
    int start = object_start(sc, at);
    if (start < 0 || !is_kind(sc, type_of(sc, start, at), TYPE_ARRAY)) return;
    Chain *chain = NEW(Chain);
    chain->kind = is_tok(unit, at, "[")            ? CHAIN_INDEX
                  : is_tok(unit, at + 1, "length") ? CHAIN_LENGTH
                                                   : CHAIN_DATA;
    chain->at = at;
    add_chain(unit, start, chain);
}

/* Is there a `#define name` in this file or in one it includes? */
static bool is_macro(Unit *unit, const char *name) {
    for (int i = 0; i < unit->tokens.len; i++) {
        if (!is_directive(unit, i) || strcmp(TOK(i).word, "define") != 0) continue;
        const char *p = strstr(unit->file->text + TOK(i).pos, "define") + strlen("define");
        while (*p == ' ' || *p == '\t') p++;
        size_t len = strlen(name);
        if (strncmp(p, name, len) == 0 && strchr("( \t\r\n", p[len])) return true;
    }
    for (int i = 0; i < unit->includes.len; i++) {
        if (unit->includes.data[i] != unit && unit->includes.data[i]->tokens.len > 0) {
            Unit *header = unit->includes.data[i];
            if (header->visited) continue;
            header->visited = true;
            bool found = is_macro(header, name);
            header->visited = false;
            if (found) return true;
        }
    }
    return false;
}

static void change_arguments(Scope *sc, int open) {
    Unit *unit = sc->unit;
    int name = open - 1;
    bool is_member = is_tok(unit, name - 1, ".") || is_tok(unit, name - 1, "->");
    int start = is_member ? object_start(sc, open) : name;
    Type *type = start < 0 ? NULL : resolve(sc, type_of(sc, start, open));
    const char *word = TOK(name).word;
    bool is_c = !type && !is_member && strcmp(word, "free") != 0 && strcmp(word, "assert") != 0 &&
                !find_local(sc, word, name);
    bool checked_macro = false;
    int index = 0;
    for (int from = open + 1; from < TOK(open).match; index++) {
        int end = from;
        while (end < TOK(open).match && !is_tok(unit, end, ",")) end = skip(unit, end);
        if (type && type->kind == TYPE_FUNCTION && index < type->params.len) {
            change_value(sc, from, end, type->params.data[index].type, false);
        } else if (is_c && is_kind(sc, type_of(sc, from, end), TYPE_ARRAY)) {
            /* Without this, printf("%s", name) would compile and print garbage. */
            if (!checked_macro && is_macro(unit, word)) return;
            checked_macro = true;
            error_at(token_loc(unit, from), "'%s' is a C function and doesn't know Nireac arrays; pass '.data'", word);
        }
        from = end + 1;
    }
}

static void change_expressions(Scope *sc, int from, int to) {
    Unit *unit = sc->unit;
    for (int i = from; i < to; i++) {
        if (is_tok(unit, i, ".") || is_tok(unit, i, "->")) {
            if (is_name(unit, i + 1) && is_tok(unit, i + 2, "(") && TOK(i + 2).match > 0) change_method_call(sc, i);
            else if (is_tok(unit, i, ".") && (is_tok(unit, i + 1, "length") || is_tok(unit, i + 1, "data"))) {
                change_array_use(sc, i);
            }
        } else if (is_tok(unit, i, "[") && TOK(i).match > i + 1) {
            change_array_use(sc, i);
        } else if (is_tok(unit, i, "(") && TOK(i).match > 0) {
            if (is_name(unit, i - 1)) {
                change_arguments(sc, i);
            } else if (is_tok(unit, TOK(i).match + 1, "{") && is_cast(sc, i)) { /* (Person){"Ann"} */
                int open = TOK(i).match + 1;
                change_value(sc, open, skip(unit, open), cast_type(unit, i), false);
            }
        } else if (is_tok(unit, i, "return") || (is_tok(unit, i, "=") && !TOK(i).done)) {
            Type *type = sc->result;
            if (is_tok(unit, i, "=")) {
                /* not ==, <=, += and so on */
                if (is_tok(unit, i + 1, "=") || (TOK(i - 1).kind == TOK_PUNCT && strchr("=!<>+-*/%&|^", TOK(i - 1).word[0]))) {
                    continue;
                }
                int start = object_start(sc, i);
                type = start < 0 ? NULL : type_of(sc, start, i);
            }
            int end = i + 1;
            while (end < to && !is_tok(unit, end, ";") && !is_tok(unit, end, ",") && !is_tok(unit, end, ")")) {
                end = skip(unit, end);
            }
            if (end <= to) change_value(sc, i + 1, end, type, false);
        }
    }
}

static void resolve_function(Scope *sc, int params, int body, StructDef *def, Type *type) {
    Unit *unit = sc->unit;
    if (TOK(body).match < 0) return;
    sc->def = def;
    sc->result = type && type->kind == TYPE_FUNCTION ? type->to : NULL;
    find_locals(sc, params, body);
    if (def) change_names(sc, body);
    for (int i = 0; i < sc->locals.len; i++) change_variable(sc, &sc->locals.data[i].decl, false);
    change_expressions(sc, body + 1, TOK(body).match);
    sc->locals.len = 0;
    sc->def = NULL;
}

/* T[] types */

/* Defines the C type of an array, and of the arrays in it. */
static void define_array(const Scope *sc, Type *t, StrBuf *out, StrVec *defined) {
    if (!t) return;
    define_array(sc, t->to, out, defined);
    if (t->kind != TYPE_ARRAY) return;
    const char *name = type_text(sc, t);
    for (int i = 0; i < defined->len; i++) {
        if (strcmp(defined->data[i], name) == 0) return;
    }
    vec_push(*defined, name);
    sb_printf(out,
              "#ifndef %s_defined\n"
              "#define %s_defined\n"
              "typedef struct %s { const int length; %s *data; } *%s;\n"
              "#endif\n",
              name, name, name, type_text(sc, t->to), name);
}

/* Every item defines the array types it uses, because another definition could
 * be in an #if. */
static void change_array_types(Scope *sc) {
    Unit *unit = sc->unit;
    for (int k = 0; k < unit->items.len; k++) {
        Item *item = &unit->items.data[k];
        StrBuf text = {0};
        StrVec defined = {0};
        for (int i = 0; i < unit->array_uses.len; i++) {
            ArrayUse *use = &unit->array_uses.data[i];
            if (use->first < item->start || use->first >= item->end) continue;
            define_array(sc, use->type, &text, &defined);
            for (int n = use->first; n < use->end; n++) {
                /* keep words such as static in `const static int[] x` */
                bool part = !is_word(unit, n) || !is_qualifier(TOK(n).word) || is_tok(unit, n, "const") ||
                            is_tok(unit, n, "volatile");
                if (part) TOK(n).text = "";
            }
            TOK(use->first).text = fmt_str("%s%s", type_text(sc, use->type),
                                           TOK(use->end - 1).end == TOK(use->end).pos ? " " : "");
        }
        if (text.len > 0) TOK(item->start).definitions = sb_cstr(&text);
    }
}

void resolve_unit(Unit *unit) {
    Scope sc = {.unit = unit};
    collect_visible(unit, &sc);
    clear_visited(unit);
    for (int i = 0; i < unit->decls.len; i++) change_variable(&sc, &unit->decls.data[i], true);
    for (int i = 0; i < unit->items.len; i++) {
        Item *item = &unit->items.data[i];
        if (item->body < 0) continue;
        DeclVec decls = {0};
        parse_declaration(unit, item->start, item->body, &decls);
        resolve_function(&sc, item->params, item->body, NULL, decls.len > 0 ? decls.data[0].type : NULL);
    }
    for (int i = 0; i < unit->structs.len; i++) {
        StructDef *def = unit->structs.data[i];
        for (int k = 0; k < def->methods.len; k++) {
            Method *m = &def->methods.data[k];
            resolve_function(&sc, m->open, m->body, def, m->type);
        }
    }
    change_array_types(&sc);
}
