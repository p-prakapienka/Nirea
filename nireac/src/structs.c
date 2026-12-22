/* Structs with methods, struct names as types, and `T[]` types.
 *
 *     struct Person {                 typedef struct Person Person; struct Person {
 *         char[] name;                    char* name;
 *                               =>    };
 *         char[] getName() {            static inline char* Person_getName(struct Person *this) {
 *             return name;                  return this->name;
 *         }                             }
 *     }
 *
 *     person.getName()          =>    Person_getName(&(person))
 */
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

static bool is_tag_keyword(const char *word) {
    static const char *const list[] = {"struct", "union", "enum", NULL};
    return in_list(word, list);
}

static bool is_attribute(const char *word) {
    static const char *const list[] = {"__attribute__", "__declspec", "_Alignas", "asm", "__asm__", "__asm", NULL};
    return in_list(word, list);
}

static bool is_typeof(const char *word) {
    static const char *const list[] = {"typeof", "__typeof__", "__typeof", NULL};
    return in_list(word, list);
}

static bool is_control(const char *word) {
    static const char *const list[] = {"if", "for", "while", "switch", NULL};
    return in_list(word, list);
}

static bool is_other_keyword(const char *word) {
    static const char *const list[] = {"return", "break",    "continue", "case",     "default",        "do",
                                       "else",   "goto",     "sizeof",   "_Alignof", "_Static_assert", "_Generic",
                                       NULL};
    return in_list(word, list);
}

/* Tokens */

#define TOK(i) (unit->tokens.data[i])

bool is_tok(const Unit *unit, int i, const char *word) {
    return i >= 0 && i < unit->tokens.len && (TOK(i).kind == TOK_WORD || TOK(i).kind == TOK_PUNCT) &&
           strcmp(TOK(i).word, word) == 0;
}

static bool is_word(const Unit *unit, int i) {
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
static int skip(const Unit *unit, int i) {
    return TOK(i).match > i ? TOK(i).match + 1 : i + 1;
}

static bool is_directive(const Unit *unit, int i) {
    return i >= 0 && i < unit->tokens.len && TOK(i).kind == TOK_DIRECTIVE;
}

static bool has(const StrVec *list, const char *name) {
    for (int i = 0; i < list->len; i++) {
        if (strcmp(list->data[i], name) == 0) return true;
    }
    return false;
}

static Method *find_method(StructDef *def, const char *name) {
    for (int i = 0; i < def->methods.len; i++) {
        if (strcmp(def->methods.data[i].name, name) == 0) return &def->methods.data[i];
    }
    return NULL;
}

/* Declarations */

/* After the [] pairs of a type like `char[][] x`, the index of x. Otherwise -1. */
static int after_array_type(const Unit *unit, int i) {
    if (!is_tok(unit, i, "[") || !is_tok(unit, i + 1, "]")) return -1;
    while (is_tok(unit, i, "[") && is_tok(unit, i + 1, "]")) i += 2;
    return is_name(unit, i) ? i : -1;
}

/* The declared name in one declaration, or one part of it between commas:
 * `const char *name`, `name[10]`, `int (*name)(int)`. -1 if there is none. */
static int declared_name(const Unit *unit, int from, int to) {
    int name = -1;
    for (int i = from; i < to; i = skip(unit, i)) {
        if (is_name(unit, i)) {
            name = i;
        } else if (is_word(unit, i) && (is_attribute(TOK(i).word) || is_typeof(TOK(i).word))) {
            if (is_tok(unit, i + 1, "(")) i++;
        } else if (is_tok(unit, i, "(") && is_tok(unit, i + 1, "*") && TOK(i).match > 0) {
            return declared_name(unit, i + 1, TOK(i).match);
        } else if (is_tok(unit, i, "[") && after_array_type(unit, i) < 0) {
            if (!(is_tok(unit, i + 1, "]") && is_tok(unit, i + 2, "["))) break;
        } else if (is_tok(unit, i, ":") || is_tok(unit, i, "=")) {
            break;
        }
    }
    return name;
}

/* Adds the names declared between from and to, separated by commas. */
typedef VEC(int) IntVec;

static void declared_names(const Unit *unit, int from, int to, IntVec *out) {
    int part = from;
    for (int i = from; i <= to; i = i < to ? skip(unit, i) : i + 1) {
        if (i < to && !is_tok(unit, i, ",")) continue;
        int name = declared_name(unit, part, i);
        if (name >= 0) vec_push(*out, name);
        part = i + 1;
    }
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
            if (after_array_type(unit, next) >= 0) next = after_array_type(unit, next);
            while (is_tok(unit, next, "*") || (is_word(unit, next) && is_qualifier(TOK(next).word))) next++;
            if (!is_name(unit, next)) return -1;
            have_type = true;
            i++;
        }
    }
    return have_type ? i : -1;
}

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
static void find_members(Unit *unit, int open, StructDef *def, StrVec *fields) {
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
            IntVec names = {0};
            declared_names(unit, start, end, &names);
            int body = start;
            while (body < end && !is_tok(unit, body, "{")) body++;
            if (body < end && is_tok(unit, TOK(body).match + 1, ";")) {
                if (!is_name(unit, body - 1) && !is_tok(unit, start, "enum")) find_members(unit, body, NULL, fields);
            } else {
                for (int i = 0; i < names.len; i++) vec_push(*fields, TOK(names.data[i]).word);
            }
            start = end + 1;
            continue;
        }
        if (TOK(end).match < 0) return; /* the C compiler reports the missing } */
        if (def) {
            Method m = {TOK(params - 1).word, start, params - 1, params, end};
            vec_push(def->methods, m);
        } else {
            error_at(token_loc(unit, params - 1), "only a struct outside functions and other types can have methods");
        }
        start = TOK(end).match + 1;
        if (is_tok(unit, start, ";")) start++; /* harmless */
    }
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
    }
    if (alone && starts && name) TOK(at).before = type_name;
    if (def->methods.len == 0) return;

    check_methods(unit, def, open);
    for (int i = 0; i < def->methods.len; i++) change_header(unit, def, &def->methods.data[i]);
    while (end != close && end < unit->tokens.len && !is_tok(unit, end, ";")) end = skip(unit, end);
    if (end < unit->tokens.len) TOK(end).methods = def;
    vec_push(unit->structs, def);
}

void find_structs(Unit *unit) {
    for (int i = 0; i < unit->tokens.len; i++) {
        if (is_tok(unit, i, "struct")) find_struct(unit, i);
    }
}

/* Method bodies: fields and methods used by name */

/* A local variable or parameter, and the tokens where it is in scope. */
typedef struct Local {
    const char *name;
    int from, to;
} Local;

typedef VEC(Local) LocalVec;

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

static void find_locals(const Unit *unit, const Method *m, LocalVec *out) {
    int end = TOK(m->body).match;
    IntVec names = {0};
    declared_names(unit, m->open + 1, TOK(m->open).match, &names);
    for (int i = 0; i < names.len; i++) vec_push(*out, ((Local){TOK(names.data[i]).word, m->body, end}));

    for (int i = m->body + 1; i < end; i++) {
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
        int from = after_type(unit, i);
        if (from < 0) continue;
        int to = from;
        while (to < end && !is_tok(unit, to, ";")) to = skip(unit, to);
        names.len = 0;
        declared_names(unit, from, to, &names);
        for (int k = 0; k < names.len; k++) {
            vec_push(*out, ((Local){TOK(names.data[k]).word, names.data[k], scope_end}));
        }
    }
}

static bool is_local(const LocalVec *locals, const char *name, int at) {
    for (int i = 0; i < locals->len; i++) {
        const Local *l = &locals->data[i];
        if (at >= l->from && at < l->to && strcmp(l->name, name) == 0) return true;
    }
    return false;
}

static void resolve_body(Unit *unit, StructDef *def, Method *m) {
    LocalVec locals = {0};
    find_locals(unit, m, &locals);
    for (int i = m->body + 1; i < TOK(m->body).match; i++) {
        if (!is_word(unit, i)) continue;
        if (is_tok(unit, i - 1, ".") || is_tok(unit, i - 1, "->")) continue; /* a member of something else */
        if (is_word(unit, i - 1) && is_tag_keyword(TOK(i - 1).word)) continue;
        const char *name = TOK(i).word;
        if (strcmp(name, "this") == 0) {
            if (is_tok(unit, i + 1, ".")) TOK(i + 1).word = TOK(i + 1).text = "->";
        } else if (is_local(&locals, name, i)) {
            continue;
        } else if (find_method(def, name) && is_tok(unit, i + 1, "(") && TOK(i + 1).match > 0) {
            TOK(i).text = fmt_str("%s_%s", def->name, name);
            TOK(i + 1).text = TOK(i + 1).match > i + 2 ? "(this, " : "(this";
        } else if (has(&def->fields, name)) {
            TOK(i).text = fmt_str("this->%s", name);
        }
    }
}

/* Method calls */

typedef VEC(StructDef *) StructVec;

/* Adds the structs of a unit and of all files it includes. */
static void visible_structs(Unit *unit, StructVec *out) {
    if (unit->visited) return;
    unit->visited = true;
    for (int i = 0; i < unit->includes.len; i++) visible_structs(unit->includes.data[i], out);
    for (int i = 0; i < unit->structs.len; i++) vec_push(*out, unit->structs.data[i]);
}

static void clear_visited(Unit *unit) {
    if (!unit->visited) return;
    unit->visited = false;
    for (int i = 0; i < unit->includes.len; i++) clear_visited(unit->includes.data[i]);
}

/* Is (...) a cast such as (int) or (Person *)? */
static bool is_cast(const Unit *unit, int open, const StructVec *structs) {
    int first = open + 1, last = TOK(open).match - 1;
    if (is_tok(unit, last, "*")) return true;
    if (!is_word(unit, first)) return false;
    if (!is_name(unit, first)) return !is_tok(unit, first, "sizeof");
    for (int i = 0; first == last && i < structs->len; i++) {
        if (is_tok(unit, first, structs->data[i]->name)) return true;
    }
    return false;
}

/* The first token of the expression before the dot, as in people[i].dot or
 * find(x)->friend.dot. -1 if it isn't clear. */
static int object_start(const Unit *unit, int dot, const StructVec *structs) {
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
                is_call = !(is_word(unit, open - 1) && is_control(TOK(open - 1).word)) && !is_cast(unit, open, structs);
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

static void find_calls(Unit *unit, const StructVec *structs) {
    for (int i = 1; i + 2 < unit->tokens.len; i++) {
        if (!is_tok(unit, i, ".") && !is_tok(unit, i, "->")) continue;
        if (!is_name(unit, i + 1) || !is_tok(unit, i + 2, "(") || TOK(i + 2).match < 0) continue;
        MethodCall *call = NEW(MethodCall);
        call->dot = i;
        call->on_pointer = is_tok(unit, i, "->");
        for (int k = 0; k < structs->len; k++) {
            StructDef *def = structs->data[k];
            bool known = !find_method(def, TOK(i + 1).word);
            for (int n = 0; !known && n < call->owners.len; n++) {
                known = strcmp(call->owners.data[n]->name, def->name) == 0; /* the other branch of an #if */
            }
            if (!known) vec_push(call->owners, def);
        }
        if (call->owners.len == 0) continue; /* a function pointer field, or an error for the C compiler */
        int start = object_start(unit, i, structs);
        if (start < 0) continue;
        call->next = TOK(start).calls;
        TOK(start).calls = call;
    }
}

/* T[] types */

/* `T[] x` is a pointer, like `T x[]` is for a parameter in C. `x` must follow
 * a type: `static int table[] MACRO = ...` is C. */
static void change_array_types(Unit *unit) {
    for (int i = 1; i < unit->tokens.len; i++) {
        int name = after_array_type(unit, i);
        if (name < 0) continue;
        int type = i - 1;
        if (is_name(unit, type)) {
            int prev = type - 1;
            bool starts = prev < 0 || is_directive(unit, prev) || is_tok(unit, prev, ";") || is_tok(unit, prev, "{") ||
                          is_tok(unit, prev, "}") || is_tok(unit, prev, "(") ||
                          (is_tok(unit, prev, ",") && is_tok(unit, TOK(prev).parent, "(")) ||
                          (is_word(unit, prev) && (is_qualifier(TOK(prev).word) || is_tag_keyword(TOK(prev).word)));
            if (!starts) continue;
        } else if (!is_tok(unit, type, "*") && !(is_word(unit, type) && is_type_keyword(TOK(type).word))) {
            continue;
        }
        for (int k = i; k < name; k += 2) {
            TOK(k).text = "*";
            TOK(k + 1).text = k + 2 == name && TOK(name - 1).end == TOK(name).pos ? " " : "";
        }
        if (is_tok(unit, name + 1, "=") && is_tok(unit, name + 2, "{")) {
            error_at(token_loc(unit, name), "to create an array with values, write the C form '%s[] = {...}'",
                     TOK(name).word);
        }
        int parent = TOK(name).parent;
        if (is_tok(unit, parent, "(") && !is_tok(unit, parent - 1, "for")) continue; /* a parameter */
        for (int k = name + 1; k < unit->tokens.len && !is_tok(unit, k, ";") && !is_tok(unit, k, "{"); k = skip(unit, k)) {
            if (is_directive(unit, k) || is_tok(unit, k, ")") || is_tok(unit, k, "}")) break;
            if (!is_tok(unit, k, ",")) continue;
            error_at(token_loc(unit, k), "declare one variable at a time with a '[]' type");
            break;
        }
    }
}

void resolve_unit(Unit *unit) {
    StructVec structs = {0};
    visible_structs(unit, &structs);
    clear_visited(unit);
    for (int i = 0; i < unit->structs.len; i++) {
        StructDef *def = unit->structs.data[i];
        for (int k = 0; k < def->methods.len; k++) resolve_body(unit, def, &def->methods.data[k]);
    }
    find_calls(unit, &structs);
    change_array_types(unit);
}
