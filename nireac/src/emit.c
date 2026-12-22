/* Writes the generated C: the source text with the changes made to its tokens. */
#include <string.h>

#include "unit.h"

typedef struct Emitter {
    Unit *unit;
    StrBuf *out;
    bool bare; /* one space between tokens, instead of the original spaces, comments and lines */
} Emitter;

static void emit_line(Emitter *e, int line) {
    sb_printf(e->out, "#line %d \"", line);
    for (const char *p = e->unit->file->path; *p; p++) {
        if (*p == '"' || *p == '\\') sb_putc(e->out, '\\');
        sb_putc(e->out, *p);
    }
    sb_append(e->out, "\"\n");
}

/* The spaces and comments before token i; i may be the number of tokens. */
static void emit_gap(Emitter *e, int i) {
    SourceFile *f = e->unit->file;
    if (e->bare) {
        sb_putc(e->out, ' ');
        return;
    }
    size_t from = i > 0 ? e->unit->tokens.data[i - 1].end : 0;
    size_t to = i < e->unit->tokens.len ? e->unit->tokens.data[i].pos : f->len;
    if (i == 0 && strncmp(f->text, "\xEF\xBB\xBF", 3) == 0) from = 3;
    sb_append_n(e->out, f->text + from, to - from);
}

static void emit_range(Emitter *e, int from, int to);

/* object.name(args) becomes Struct_name(&(object), args). If several structs
 * have a method with this name, _Generic picks one by the type of the object,
 * without evaluating it a second time. */
static void emit_call(Emitter *e, Chain *call, int start) {
    Token *tokens = e->unit->tokens.data;
    const char *name = tokens[call->at + 1].word;
    int open = call->at + 2;
    const char *amp = call->on_pointer ? "" : "&";
    if (call->owners.len == 1) {
        sb_printf(e->out, "%s_%s", call->owners.data[0]->name, name);
    } else {
        Emitter copy = {e->unit, e->out, true};
        sb_printf(e->out, "_Generic(%s(", amp);
        emit_range(&copy, start, call->at);
        sb_putc(e->out, ')');
        for (int i = 0; i < call->owners.len; i++) {
            const char *owner = call->owners.data[i]->name;
            sb_printf(e->out, ", struct %s *: %s_%s", owner, owner, name);
        }
        sb_putc(e->out, ')');
    }
    sb_printf(e->out, "(%s(", amp);
    emit_range(e, start, call->at);
    emit_gap(e, call->at);
    sb_putc(e->out, ')');
    emit_gap(e, call->at + 1);
    emit_gap(e, open);
    if (tokens[open].match > open + 1) {
        sb_append(e->out, ", ");
        emit_gap(e, open + 1);
        emit_range(e, open + 1, tokens[open].match);
    }
    emit_gap(e, tokens[open].match);
    sb_putc(e->out, ')');
}

/* Writes a changed expression and returns the index after it. */
static int emit_chain(Emitter *e, Chain *chain, int start) {
    Token *tokens = e->unit->tokens.data;
    int at = chain->at;
    if (chain->kind == CHAIN_CALL) {
        emit_call(e, chain, start);
        return tokens[at + 2].match + 1;
    }
    sb_append(e->out, chain->kind == CHAIN_INDEX ? "NC_AT((" : chain->kind == CHAIN_LENGTH ? "NC_LENGTH((" : "NC_DATA((");
    emit_range(e, start, at);
    emit_gap(e, at);
    if (chain->kind != CHAIN_INDEX) {
        emit_gap(e, at + 1);
        sb_append(e->out, "))");
        return at + 2;
    }
    int close = tokens[at].match;
    sb_append(e->out, "), (");
    emit_gap(e, at + 1);
    emit_range(e, at + 1, close);
    emit_gap(e, close);
    sb_append(e->out, "))");
    return close + 1;
}

static void emit_methods(Emitter *e, StructDef *def, int line) {
    Token *tokens = e->unit->tokens.data;
    Emitter bare = {e->unit, e->out, true};
    sb_putc(e->out, '\n');
    /* Declared first, so that methods can call each other in any order. */
    for (int i = 0; i < def->methods.len; i++) {
        Method *m = &def->methods.data[i];
        sb_append(e->out, "static inline ");
        emit_range(&bare, m->start, m->body);
        sb_append(e->out, ";\n");
    }
    for (int i = 0; i < def->methods.len; i++) {
        Method *m = &def->methods.data[i];
        emit_line(e, tokens[m->start].line);
        sb_append(e->out, "static inline ");
        emit_range(e, m->start, tokens[m->body].match + 1);
        sb_putc(e->out, '\n');
    }
    emit_line(e, line);
}

/* Writes tokens from..to-1, without the space before the first one. */
static void emit_range(Emitter *e, int from, int to) {
    Token *tokens = e->unit->tokens.data;
    const char *text = e->unit->file->text;
    for (int i = from; i < to;) {
        Token *tok = &tokens[i];
        if (i > from) emit_gap(e, i);

        if (tok->definitions && !e->bare) {
            sb_putc(e->out, '\n');
            sb_append(e->out, tok->definitions);
            emit_line(e, tok->line);
        }
        /* the longest changed expression that starts here, as in a.b()[i].c() */
        Chain *call = NULL;
        for (Chain *c = tok->chains; c; c = c->next) {
            if (c->at < to && (!call || c->at > call->at)) call = c;
        }
        if (call) {
            i = emit_chain(e, call, i);
            continue;
        }
        if (tok->before) sb_append(e->out, tok->before);
        if (tok->text) sb_append(e->out, tok->text);
        else sb_append_n(e->out, text + tok->pos, tok->end - tok->pos);
        if (tok->after) sb_append(e->out, tok->after);
        i++;
        if (tok->methods) {
            int line = tok->line;
            emit_methods(e, tok->methods, line);
        }
    }
}

/* Writes the whole file. Methods inside structs are left out here, but their
 * lines stay as empty lines; emit_methods writes them after the struct. */
void emit_unit(Unit *unit) {
    StrBuf out = {0};
    Emitter e = {unit, &out, false};
    /* Rule: a .nh file is included at most once, without include guards. */
    if (unit->is_header) sb_append(&out, "#pragma once\n");
    if (unit->array_uses.len > 0) sb_append(&out, "#include \"nireac_rt.h\"\n");
    /* C compiler messages and debuggers then name the original file. */
    emit_line(&e, 1);
    int from = 0;
    for (int i = 0; i < unit->tokens.len; i++) {
        int end = unit->tokens.data[i].removed_to;
        if (end == 0) continue;
        emit_gap(&e, from);
        emit_range(&e, from, i);
        emit_gap(&e, i);
        const char *text = unit->file->text;
        for (size_t p = unit->tokens.data[i].pos; p < unit->tokens.data[end - 1].end; p++) {
            if (text[p] == '\n') sb_putc(&out, '\n');
        }
        from = end;
        i = end - 1;
    }
    emit_gap(&e, from);
    if (from < unit->tokens.len) {
        emit_range(&e, from, unit->tokens.len);
        emit_gap(&e, unit->tokens.len);
    }
    unit->c_text = sb_cstr(&out);
}
