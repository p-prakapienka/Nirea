/* Finds structs, their methods and the other global declarations.
 *
 *     struct Person {                 typedef struct Person Person; struct Person {
 *         int age;                        int age;
 *                               =>    };
 *         int getAge() {                static inline int Person_getAge(struct Person *this) {
 *             return age;                   return this->age;
 *         }                             }
 *     }
 *
 * resolve.c changes the bodies of methods and the calls.
 */
#include <string.h>

#include "unit.h"

/* After the } of a struct: does something new start here, or does C continue
 * the declaration, as in `struct Point {...} origin;`? */
static bool starts_new_declaration(const Unit *unit, int i) {
    if (i >= unit->tokens.len || is_directive(unit, i)) return true;
    while (is_word(unit, i) && is_qualifier(TOK(i).word)) i++;
    if (!is_word(unit, i) || is_attribute(TOK(i).word)) return false;
    if (!is_name(unit, i)) return true;
    int next = i + 1;
    if (is_word(unit, next)) return !is_attribute(TOK(next).word);
    return is_tok(unit, next, "*") || after_array_type(unit, next) >= 0;
}

/* Finding structs */

/* Outside functions and other structs; an extern "C" block doesn't count. */
static bool at_file_level(const Unit *unit, int i) {
    int parent = TOK(i).parent;
    return parent < 0 || (parent > 0 && TOK(parent - 1).kind == TOK_LITERAL && at_file_level(unit, parent));
}

/* Adds the fields of a struct body, and those of unnamed structs and unions
 * inside it. Finds methods and stores them in def, if it isn't NULL. */
static void find_members(Unit *unit, int open, StructDef *def, DeclVec *fields) {
    int close = TOK(open).match;
    for (int start = open + 1; start < close;) {
        if (is_directive(unit, start)) {
            start++;
            continue;
        }
        int end = start; /* the ; or the { of a method */
        int params = -1;
        while (end < close && !is_tok(unit, end, ";")) {
            if (is_tok(unit, end, "(") && is_name(unit, end - 1) && TOK(end).match > 0 &&
                is_tok(unit, TOK(end).match + 1, "{")) {
                params = end;
                end = TOK(end).match + 1;
                break;
            }
            end = skip(unit, end);
        }
        if (params < 0) {
            DeclVec decls = {0};
            parse_declaration(unit, start, end, &decls);
            int body = start;
            while (body < end && !is_tok(unit, body, "{")) body++;
            if (body < end && is_tok(unit, TOK(body).match + 1, ";")) {
                if (!is_name(unit, body - 1) && !is_tok(unit, start, "enum")) find_members(unit, body, NULL, fields);
            } else {
                for (int i = 0; i < decls.len; i++) vec_push(*fields, decls.data[i]);
            }
            start = end + 1;
            continue;
        }
        if (TOK(end).match < 0) return; /* the C compiler reports the missing } */
        if (def) {
            Method m = {TOK(params - 1).word, start, params - 1, params, end, NULL};
            m.type = method_type(unit, &m);
            vec_push(def->methods, m);
        } else {
            error_at(token_loc(unit, params - 1), "only a struct outside functions and other types can have methods");
        }
        start = TOK(end).match + 1;
        if (is_tok(unit, start, ";")) start++; /* harmless */
    }
}

StructDef *unnamed_struct(Unit *unit, int open) {
    StructDef *def = NEW(StructDef);
    error_suppress++; /* find_struct reports the errors */
    find_members(unit, open, NULL, &def->fields);
    error_suppress--;
    return def;
}

static void check_methods(Unit *unit, StructDef *def, int open) {
    for (int i = 0; i < def->methods.len; i++) {
        Method *m = &def->methods.data[i];
        if (m->start == m->name_at) {
            if (strcmp(m->name, def->name) == 0) {
                error_at(token_loc(unit, m->name_at), "constructors are not supported yet; use { ... } or a function");
            } else {
                error_at(token_loc(unit, m->name_at), "method '%s' needs a return type", m->name);
            }
        }
        for (int k = m->start; k < m->name_at; k++) {
            if (is_tok(unit, k, "static")) error_at(token_loc(unit, k), "a method can't be static; use a function");
        }
        if (find_method(def, m->name) != m) {
            error_at(token_loc(unit, m->name_at), "struct '%s' already has a method '%s'", def->name, m->name);
        }
    }
    /* Methods move out of the struct, so an #if around one would be lost. */
    for (int i = open + 1; i < TOK(open).match; i++) {
        if (is_directive(unit, i) && TOK(i).parent == open) {
            error_at(token_loc(unit, i), "a struct with methods can't contain '#%s' between its members", TOK(i).word);
        }
    }
}

/* Changes the tokens of a method so that it can be written as a function. */
static void change_header(Unit *unit, StructDef *def, Method *m) {
    int close = TOK(m->open).match;
    bool only_void = close == m->open + 2 && is_tok(unit, m->open + 1, "void");
    if (only_void) TOK(m->open + 1).text = "";
    bool has_params = close > m->open + 1 && !only_void;
    TOK(m->name_at).text = fmt_str("%s_%s", def->name, m->name);
    TOK(m->open).text = fmt_str("(struct %s *this%s", def->name, has_params ? ", " : "");
    TOK(m->start).removed_to = TOK(m->body).match + 1;
}

static void find_struct(Unit *unit, int at) {
    int name_at = at + 1;
    if (is_word(unit, name_at) && is_attribute(TOK(name_at).word)) name_at = skip(unit, name_at + 1);
    const char *name = is_name(unit, name_at) ? TOK(name_at).word : NULL;
    int open = name ? name_at + 1 : name_at;
    bool file_level = at_file_level(unit, at);
    bool starts = file_level && (at == 0 || is_tok(unit, at - 1, ";") || is_tok(unit, at - 1, "}") ||
                                 is_directive(unit, at - 1) || is_tok(unit, at - 1, "{"));
    const char *type_name = name ? fmt_str("typedef struct %s %s; ", name, name) : NULL;
    if (name && starts && is_tok(unit, open, ";")) {
        TOK(at).before = type_name;
        return;
    }
    if (!is_tok(unit, open, "{") || TOK(open).match < 0) return;

    StructDef *def = NEW(StructDef);
    def->name = name;
    /* Structs inside other types are searched on their own, for errors. */
    find_members(unit, open, file_level ? def : NULL, &def->fields);
    if (def->methods.len > 0 && !name) {
        error_at(token_loc(unit, at), "a struct with methods needs a name: struct Name { ... }");
        return;
    }

    int close = TOK(open).match;
    int end = close + 1; /* the ; */
    bool alone = is_tok(unit, end, ";");
    if (file_level && !alone && starts && starts_new_declaration(unit, end)) {
        alone = true;
        end = close;
        TOK(close).text = "};";
        TOK(close).ends_struct = true;
    }
    if (alone && starts && name) TOK(at).before = type_name;
    if (file_level && name) vec_push(unit->structs, def);
    if (def->methods.len == 0) return;

    check_methods(unit, def, open);
    for (int i = 0; i < def->methods.len; i++) change_header(unit, def, &def->methods.data[i]);
    while (end != close && end < unit->tokens.len && !is_tok(unit, end, ";")) end = skip(unit, end);
    if (end < unit->tokens.len) TOK(end).methods = def;
}

/* Global declarations */

/* Splits the file into top-level items: a declaration, a function, or a
 * directive. Finds the names they declare. */
static void find_items(Unit *unit) {
    int len = unit->tokens.len;
    for (int start = 0; start < len;) {
        if (is_directive(unit, start) || is_tok(unit, start, ";") || is_tok(unit, start, "}")) {
            start++;
            continue;
        }
        if (is_tok(unit, start, "extern") && start + 2 < len && TOK(start + 1).kind == TOK_LITERAL) {
            start += is_tok(unit, start + 2, "{") ? 3 : 2; /* extern "C" */
            continue;
        }
        Item item = {.start = start, .params = -1, .body = -1};
        int i = start;
        for (; i < len && !is_tok(unit, i, ";"); i = skip(unit, i)) {
            if (!is_tok(unit, i, "{") || TOK(i).match < 0) continue;
            int prev = i - 1;
            while (is_tok(unit, prev, ")") && TOK(prev).match > 0 && is_word(unit, TOK(prev).match - 1) &&
                   is_attribute(TOK(TOK(prev).match - 1).word)) {
                prev = TOK(prev).match - 2;
            }
            if (is_tok(unit, prev, ")") && TOK(prev).match > 0 && is_name(unit, TOK(prev).match - 1)) {
                item.params = TOK(prev).match;
                item.body = i;
                break;
            }
            if (TOK(TOK(i).match).ends_struct) break; /* no ; after it */
        }
        item.end = i >= len ? len : is_tok(unit, i, "{") ? TOK(i).match + 1 : i + 1;
        vec_push(unit->items, item);
        /* A name without a type, as in `main() {`, is a macro or old C. */
        DeclVec decls = {0};
        parse_declaration(unit, start, item.body >= 0 ? item.body : i < len ? i : len, &decls);
        for (int k = 0; k < decls.len; k++) vec_push(unit->decls, decls.data[k]);
        start = item.end;
    }
}

void find_structs(Unit *unit) {
    for (int i = 0; i < unit->tokens.len; i++) {
        if (is_tok(unit, i, "struct")) find_struct(unit, i);
    }
    find_items(unit);
}
