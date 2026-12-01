/*
 * Copyright (c) 2026, Rui Ueyama <rui314@gmail.com>
 * SPDX-License-Identifier: MIT
 */

#include "occ.h"

typedef struct _macro_param macro_param_t;
struct _macro_param
{
    macro_param_t *next;
    char *name;
};

typedef struct _macro_arg macro_arg_t;
struct _macro_arg
{
    macro_arg_t *next;
    char *name;
    bool is_va_args;
    token_t *tok;
};

typedef token_t *macro_handler_fn_t(token_t *);

typedef struct _macro macro_t;
struct _macro
{
    char *name;
    bool is_objlike;
    macro_param_t *params;
    char *va_args_name;
    token_t *body;
    macro_handler_fn_t *handler;
};

typedef struct _cond_incl cond_incl_t;
struct _cond_incl
{
    cond_incl_t *next;
    enum { IN_THEN, IN_ELIF, IN_ELSE } ctx;
    token_t *tok;
    bool included;
};

typedef struct _hideset hideset_t;
struct _hideset
{
    hideset_t *next;
    char *name;
};

static hash_map_t _macros;
static cond_incl_t *_cond_incl;
static hash_map_t _pragma_once;
static int _include_next_idx;

static token_t *_preprocess2(token_t *tok);
static macro_t *_find_macro(token_t *tok);

static bool _is_hash(token_t *tok)
{
    return tok->at_bol && equal(tok, "#");
}

static token_t *_skip_line(token_t *tok)
{
    if (tok->at_bol)
        return tok;
    warn_tok(tok, "extra token");
    while (tok->at_bol)
        tok = tok->next;
    return tok;
}

static token_t *_copy_token(token_t *tok)
{
    token_t *t = calloc(1, sizeof(token_t));
    *t = *tok;
    t->next = NULL;
    return t;
}

static token_t *_new_eof(token_t *tok)
{
    token_t *t = _copy_token(tok);
    t->kind = TOKEN_EOF;
    t->len = 0;
    return t;
}

static hideset_t *_new_hideset(char *name)
{
    hideset_t *hs = calloc(1, sizeof(hideset_t));
    hs->name = name;
    return hs;
}

static hideset_t *_hideset_union(hideset_t *hs1, hideset_t *hs2)
{
    hideset_t head = {};
    hideset_t *cur = &head;

    for (; hs1; hs1 = hs1->next)
        cur = cur->next = _new_hideset(hs1->name);
    cur->next = hs2;
    return head.next;
}

static bool _hideset_contains(hideset_t *hs, char *s, int len)
{
    for (; hs; hs = hs->next)
        if (strlen(hs->name) == len && !strncmp(hs->name, s, len))
            return true;
    return false;
}

static hideset_t *_hideset_intersection(hideset_t *hs1, hideset_t *hs2)
{
    hideset_t head = {};
    hideset_t *cur = &head;

    for (; hs1; hs1 = hs1->next)
        if (_hideset_contains(hs2, hs1->name, strlen(hs1->name)))
            cur = cur->next = _new_hideset(hs1->name);
    return head.next;
}

static token_t *_add_hideset(token_t *tok, hideset_t *hs)
{
    token_t head = {};
    token_t *cur = &head;

    for (; tok; tok = tok->next) {
        token_t *t = _copy_token(tok);
        t->hideset = _hideset_union(t->hideset, hs);
        cur = cur->next = t;
    }
    return head.next;
}

static token_t *_append(token_t *tok1, token_t *tok2)
{
    if (tok1->kind == TOKEN_EOF)
        return tok2;

    token_t head = {};
    token_t *cur = &head;

    for (; tok1->kind != TOKEN_EOF; tok1 = tok1->next)
        cur = cur->next = _copy_token(tok1);
    cur->next = tok2;
    return head.next;
}

static token_t *_skip_cond_incl2(token_t *tok)
{
    while (tok->kind != TOKEN_EOF) {
        if (_is_hash(tok)
            && (equal(tok->next, "if") || equal(tok->next, "ifdef") || equal(tok->next, "ifndef"))) {
            tok = _skip_cond_incl2(tok->next->next);
            continue;
        }
        if (_is_hash(tok) && equal(tok->next, "endif"))
            return tok->next->next;
        tok = tok->next;
    }
    return tok;
}

static token_t *_skip_cond_incl(token_t *tok)
{
    while (tok->kind != TOKEN_EOF) {
        if (_is_hash(tok)
            && (equal(tok->next, "if") || equal(tok->next, "ifdef") || equal(tok->next, "ifndef"))) {
            tok = _skip_cond_incl2(tok->next->next);
            continue;
        }

        if (_is_hash(tok)
            && (equal(tok->next, "elif") || equal(tok->next, "else") || equal(tok->next, "endif")))
            break;
        tok = tok->next;
    }
    return tok;
}

static char *_quote_string(char *str)
{
    int bufsize = 3;
    for (int i = 0; str[i]; i++) {
        if (str[i] == '\\' || str[i] == '"')
            bufsize++;
        bufsize++;
    }

    char *buf = calloc(1, bufsize);
    char *p = buf;
    *p++ = '"';
    for (int i = 0; str[i]; i++) {
        if (str[i] == '\\' || str[i] == '"')
            *p++ = '\\';
        *p++ = str[i];
    }
    *p++ = '"';
    *p++ = '\0';
    return buf;
}

static token_t *_new_str_token(char *str, token_t *tmpl)
{
    char *buf = _quote_string(str);
    return tokenize(new_file(tmpl->file->name, tmpl->file->file_no, buf));
}

static token_t *_copy_line(token_t **rest, token_t *tok)
{
    token_t head = {};
    token_t *cur = &head;

    for (; !tok->at_bol; tok = tok->next)
        cur = cur->next = _copy_token(tok);

    cur->next = _new_eof(tok);
    *rest = tok;
    return head.next;
}

static token_t *_new_num_token(int val, token_t *tmpl)
{
    char *buf = format("%d\n", val);
    return tokenize(new_file(tmpl->file->name, tmpl->file->file_no, buf));
}

static token_t *_read_const_expr(token_t **rest, token_t *tok)
{
    tok = _copy_line(rest, tok);

    token_t head = {};
    token_t *cur = &head;

    while (tok->kind != TOKEN_EOF) {
        if (equal(tok, "defined")) {
            token_t *start = tok;
            bool has_paren = consume(&tok, tok->next, "(");

            if (tok->kind != TOKEN_IDENT)
                error_tok(start, "macro name must be an identifier");
            macro_t *m = _find_macro(tok);
            tok = tok->next;

            if (has_paren)
                tok = skip(tok, ")");

            cur = cur->next = _new_num_token(m ? 1 : 0, start);
            continue;
        }

        cur = cur->next = tok;
        tok = tok->next;
    }

    cur->next = tok;
    return head.next;
}

static long _eval_const_expr(token_t **rest, token_t *tok)
{
    token_t *start = tok;
    token_t *expr = _read_const_expr(rest, tok->next);
    expr = _preprocess2(expr);

    if (expr->kind == TOKEN_EOF)
        error_tok(start, "no expression");

    for (token_t *t = expr; t->kind != TOKEN_EOF; t = t->next) {
        if (t->kind == TOKEN_IDENT) {
            token_t *next = t->next;
            *t = *_new_num_token(0, t);
            t->next = next;
        }
    }

    convert_pp_tokens(expr);

    token_t *rest2;
    long val = const_expr(&rest2, expr);
    if (rest2->kind != TOKEN_EOF)
        error_tok(rest2, "extra token");
    return val;
}

static cond_incl_t *_push_cond_incl(token_t *tok, bool included)
{
    cond_incl_t *ci = calloc(1, sizeof(cond_incl_t));
    ci->next = _cond_incl;
    ci->ctx = IN_THEN;
    ci->tok = tok;
    ci->included = included;
    _cond_incl = ci;
    return ci;
}

static macro_t *_find_macro(token_t *tok)
{
    if (tok->kind != TOKEN_IDENT)
        return NULL;
    return hashmap_get2(&_macros, tok->loc, tok->len);
}

static macro_t *_add_macro(char *name, bool is_objlike, token_t *body)
{
    macro_t *m = calloc(1, sizeof(macro_t));
    m->name = name;
    m->is_objlike = is_objlike;
    m->body = body;
    hashmap_put(&_macros, name, m);
    return m;
}

static macro_param_t *_read_macro_params(token_t **rest, token_t *tok, char **va_args_name)
{
    macro_param_t head = {};
    macro_param_t *cur = &head;

    while (!equal(tok, ")")) {
        if (cur != &head)
            tok = skip(tok, ",");

        if (equal(tok, "...")) {
            *va_args_name = "__VA_ARGS__";
            *rest = skip(tok->next, ")");
            return head.next;
        }

        if (tok->kind != TOKEN_IDENT)
            error_tok(tok, "expected an identifier");

        if (equal(tok->next, "...")) {
            *va_args_name = strndup(tok->loc, tok->len);
            *rest = skip(tok->next->next, ")");
            return head.next;
        }

        macro_param_t *m = calloc(1, sizeof(macro_param_t));
        m->name = strndup(tok->loc, tok->len);
        cur = cur->next = m;
        tok = tok->next;
    }

    *rest = tok->next;
    return head.next;
}

static void _read_macro_definition(token_t **rest, token_t *tok)
{
    if (tok->kind != TOKEN_IDENT)
        error_tok(tok, "macro name must be an identifier");
    char *name = strndup(tok->loc, tok->len);
    tok = tok->next;

    if (!tok->has_space && equal(tok, "(")) {
        char *va_args_name = NULL;
        macro_param_t *params = _read_macro_params(&tok, tok->next, &va_args_name);

        macro_t *m = _add_macro(name, false, _copy_line(rest, tok));
        m->params = params;
        m->va_args_name = va_args_name;
    } else {
        _add_macro(name, true, _copy_line(rest, tok));
    }
}

static macro_arg_t *_read_macro_arg_one(token_t **rest, token_t *tok, bool read_rest)
{
    token_t head = {};
    token_t *cur = &head;
    int level = 0;

    for (;;) {
        if (level == 0 && equal(tok, ")"))
            break;
        if (level == 0 && !read_rest && equal(tok, ","))
            break;

        if (tok->kind == TOKEN_EOF)
            error_tok(tok, "premature end of input");

        if (equal(tok, "("))
            level++;
        else if (equal(tok, ")"))
            level--;

        cur = cur->next = _copy_token(tok);
        tok = tok->next;
    }

    cur->next = _new_eof(tok);

    macro_arg_t *arg = calloc(1, sizeof(macro_arg_t));
    arg->tok = head.next;
    *rest = tok;
    return arg;
}

static macro_arg_t *_read_macro_args(
    token_t **rest, token_t *tok, macro_param_t *params, char *va_args_name)
{
    token_t *start = tok;
    tok = tok->next->next;

    macro_arg_t head = {};
    macro_arg_t *cur = &head;

    macro_param_t *pp = params;
    for (; pp; pp = pp->next) {
        if (cur != &head)
            tok = skip(tok, ",");
        cur = cur->next = _read_macro_arg_one(&tok, tok, false);
        cur->name = pp->name;
    }

    if (va_args_name) {
        macro_arg_t *arg;
        if (equal(tok, ")")) {
            arg = calloc(1, sizeof(macro_arg_t));
            arg->tok = _new_eof(tok);
        } else {
            if (pp != params)
                tok = skip(tok, ",");
            arg = _read_macro_arg_one(&tok, tok, true);
        }
        arg->name = va_args_name;
        ;
        arg->is_va_args = true;
        cur = cur->next = arg;
    } else if (pp) {
        error_tok(start, "too many arguments");
    }

    skip(tok, ")");
    *rest = tok;
    return head.next;
}

static macro_arg_t *_find_arg(macro_arg_t *args, token_t *tok)
{
    for (macro_arg_t *ap = args; ap; ap = ap->next)
        if (tok->len == strlen(ap->name) && !strncmp(tok->loc, ap->name, tok->len))
            return ap;
    return NULL;
}

static char *_join_tokens(token_t *tok, token_t *end)
{
    int len = 1;
    for (token_t *t = tok; t != end && t->kind != TOKEN_EOF; t = t->next) {
        if (t != tok && t->has_space)
            len++;
        len += t->len;
    }

    char *buf = calloc(1, len);

    int pos = 0;
    for (token_t *t = tok; t != end && t->kind != TOKEN_EOF; t = t->next) {
        if (t != tok && t->has_space)
            buf[pos++] = ' ';
        strncpy(buf + pos, t->loc, t->len);
        pos += t->len;
    }
    buf[pos] = '\0';
    return buf;
}

static token_t *_stringize(token_t *hash, token_t *arg)
{
    char *s = _join_tokens(arg, NULL);
    return _new_str_token(s, hash);
}

static token_t *_paste(token_t *lhs, token_t *rhs)
{
    char *buf = format("%.*s%.*s", lhs->len, lhs->loc, rhs->len, rhs->loc);

    token_t *tok = tokenize(new_file(lhs->file->name, lhs->file->file_no, buf));
    if (tok->next->kind != TOKEN_EOF)
        error_tok(lhs, "pasting forms '%s', an invalid token", buf);
    return tok;
}

static bool _has_varargs(macro_arg_t *args)
{
    for (macro_arg_t *ap = args; ap; ap = ap->next)
        if (!strcmp(ap->name, "__VA_ARGS__"))
            return ap->tok->kind != TOKEN_EOF;
    return false;
}

static token_t *_subst(token_t *tok, macro_arg_t *args)
{
    token_t head = {};
    token_t *cur = &head;

    while (tok->kind != TOKEN_EOF) {
        if (equal(tok, "#")) {
            macro_arg_t *arg = _find_arg(args, tok->next);
            if (!arg)
                error_tok(tok->next, "'#' is not followed by a macro parameter");
            cur = cur->next = _stringize(tok, arg->tok);
            tok = tok->next->next;
            continue;
        }

        if (equal(tok, ",") && equal(tok->next, "##")) {
            macro_arg_t *arg = _find_arg(args, tok->next->next);
            if (arg && arg->is_va_args) {
                if (arg->tok->kind == TOKEN_EOF) {
                    tok = tok->next->next->next;
                } else {
                    cur = cur->next = _copy_token(tok);
                    tok = tok->next->next;
                }
                continue;
            }
        }

        if (equal(tok, "##")) {
            if (cur == &head)
                error_tok(tok, "'##' cannot appear at start of macro expansion");

            if (tok->next->kind == TOKEN_EOF)
                error_tok(tok, "'##' cannot appear at end of macro expansion");

            macro_arg_t *arg = _find_arg(args, tok->next);
            if (arg) {
                if (arg->tok->kind != TOKEN_EOF) {
                    *cur = *_paste(cur, arg->tok);
                    for (token_t *t = arg->tok->next; t->kind != TOKEN_EOF; t = t->next)
                        cur = cur->next = _copy_token(t);
                }
                tok = tok->next->next;
                continue;
            }

            *cur = *_paste(cur, tok->next);
            tok = tok->next->next;
            continue;
        }

        macro_arg_t *arg = _find_arg(args, tok);

        if (arg && equal(tok->next, "##")) {
            token_t *rhs = tok->next->next;

            if (arg->tok->kind == TOKEN_EOF) {
                macro_arg_t *arg2 = _find_arg(args, rhs);
                if (arg2) {
                    for (token_t *t = arg2->tok; t->kind != TOKEN_EOF; t = t->next)
                        cur = cur->next = _copy_token(t);
                } else {
                    cur = cur->next = _copy_token(rhs);
                }
                tok = rhs->next;
                continue;
            }

            for (token_t *t = arg->tok; t->kind != TOKEN_EOF; t = t->next)
                cur = cur->next = _copy_token(t);
            tok = tok->next;
            continue;
        }

        if (equal(tok, "__VA_OPT__") && equal(tok->next, "(")) {
            macro_arg_t *arg = _read_macro_arg_one(&tok, tok->next->next, true);
            if (_has_varargs(args))
                for (token_t *t = arg->tok; t->kind != TOKEN_EOF; t = t->next)
                    cur = cur->next = t;
            tok = skip(tok, ")");
            continue;
        }

        if (arg) {
            token_t *t = _preprocess2(arg->tok);
            t->at_bol = tok->at_bol;
            t->has_space = tok->has_space;
            for (; t->kind != TOKEN_EOF; t = t->next)
                cur = cur->next = _copy_token(t);
            tok = tok->next;
            continue;
        }

        cur = cur->next = _copy_token(tok);
        tok = tok->next;
        continue;
    }

    cur->next = tok;
    return head.next;
}

static bool _expand_macro(token_t **rest, token_t *tok)
{
    if (_hideset_contains(tok->hideset, tok->loc, tok->len))
        return false;

    macro_t *m = _find_macro(tok);
    if (!m)
        return false;

    if (m->handler) {
        *rest = m->handler(tok);
        (*rest)->next = tok->next;
        return true;
    }

    if (m->is_objlike) {
        hideset_t *hs = _hideset_union(tok->hideset, _new_hideset(m->name));
        token_t *body = _add_hideset(m->body, hs);
        for (token_t *t = body; t->kind != TOKEN_EOF; t = t->next)
            t->origin = tok;
        *rest = _append(body, tok->next);
        (*rest)->at_bol = tok->at_bol;
        (*rest)->has_space = tok->has_space;
        return true;
    }

    if (!equal(tok->next, "("))
        return false;

    token_t *macro_token = tok;
    macro_arg_t *args = _read_macro_args(&tok, tok, m->params, m->va_args_name);
    token_t *rparen = tok;

    hideset_t *hs = _hideset_intersection(macro_token->hideset, rparen->hideset);
    hs = _hideset_union(hs, _new_hideset(m->name));

    token_t *body = _subst(m->body, args);
    body = _add_hideset(body, hs);
    for (token_t *t = body; t->kind != TOKEN_EOF; t = t->next)
        t->origin = macro_token;
    *rest = _append(body, tok->next);
    (*rest)->at_bol = macro_token->at_bol;
    (*rest)->has_space = macro_token->has_space;
    return true;
}

char *search_include_paths(char *filename)
{
    if (filename[0] == '/')
        return filename;

    static hash_map_t cache;
    char *cached = hashmap_get(&cache, filename);
    if (cached)
        return cached;

    for (int i = 0; i < include_paths.len; i++) {
        char *path = format("%s/%s", include_paths.data[i], filename);
        if (!file_exists(path))
            continue;
        hashmap_put(&cache, filename, path);
        _include_next_idx = i + 1;
        return path;
    }
    return NULL;
}

static char *_search_include_next(char *filename)
{
    for (; _include_next_idx < include_paths.len; _include_next_idx++) {
        char *path = format("%s/%s", include_paths.data[_include_next_idx], filename);
        if (file_exists(path))
            return path;
    }
    return NULL;
}

static char *_read_include_filename(token_t **rest, token_t *tok, bool *is_dquote)
{
    if (tok->kind == TOKEN_STR) {
        *is_dquote = true;
        *rest = _skip_line(tok->next);
        return strndup(tok->loc + 1, tok->len - 2);
    }

    if (equal(tok, "<")) {
        token_t *start = tok;

        for (; !equal(tok, ">"); tok = tok->next)
            if (tok->at_bol || tok->kind == TOKEN_EOF)
                error_tok(tok, "expected '>'");

        *is_dquote = false;
        *rest = _skip_line(tok->next);
        return _join_tokens(start->next, tok);
    }

    if (tok->kind == TOKEN_IDENT) {
        token_t *tok2 = _preprocess2(_copy_line(rest, tok));
        return _read_include_filename(&tok2, tok2, is_dquote);
    }

    error_tok(tok, "expected a filename");
}

static char *_detect_include_guard(token_t *tok)
{
    if (!_is_hash(tok) || !equal(tok->next, "ifndef"))
        return NULL;
    tok = tok->next->next;

    if (tok->kind != TOKEN_IDENT)
        return NULL;

    char *macro = strndup(tok->loc, tok->len);
    tok = tok->next;

    if (!_is_hash(tok) || !equal(tok->next, "define") || !equal(tok->next->next, macro))
        return NULL;

    while (tok->kind != TOKEN_EOF) {
        if (!_is_hash(tok)) {
            tok = tok->next;
            continue;
        }

        if (equal(tok->next, "endif") && tok->next->next->kind == TOKEN_EOF)
            return macro;

        if (equal(tok, "if") || equal(tok, "ifdef") || equal(tok, "ifndef"))
            tok = _skip_cond_incl(tok->next);
        else
            tok = tok->next;
    }
    return NULL;
}

static token_t *_include_file(token_t *tok, char *path, token_t *filename_tok)
{
    if (hashmap_get(&_pragma_once, path))
        return tok;

    static hash_map_t include_guards;
    char *guard_name = hashmap_get(&include_guards, path);
    if (guard_name && hashmap_get(&_macros, guard_name))
        return tok;

    token_t *tok2 = tokenize_file(path);
    if (!tok2)
        error_tok(filename_tok, "%s: cannot open file: %s", path, strerror(errno));

    guard_name = _detect_include_guard(tok2);
    if (guard_name)
        hashmap_put(&include_guards, path, guard_name);

    return _append(tok2, tok);
}

static void _read_line_marker(token_t **rest, token_t *tok)
{
    token_t *start = tok;
    tok = preprocess(_copy_line(rest, tok));

    if (tok->kind != TOKEN_NUM || tok->ty->kind != TYPE_INT)
        error_tok(tok, "invalid line marker");
    start->file->line_delta = tok->val - start->line_no;

    tok = tok->next;
    if (tok->kind == TOKEN_EOF)
        return;

    if (tok->kind != TOKEN_STR)
        error_tok(tok, "filename expected");
    start->file->display_name = tok->str;
}

static token_t *_preprocess2(token_t *tok)
{
    token_t head = {};
    token_t *cur = &head;

    while (tok->kind != TOKEN_EOF) {
        if (_expand_macro(&tok, tok))
            continue;

        if (!_is_hash(tok)) {
            tok->line_delta = tok->file->line_delta;
            tok->filename = tok->file->display_name;
            cur = cur->next = tok;
            tok = tok->next;
            continue;
        }

        token_t *start = tok;
        tok = tok->next;

        if (equal(tok, "include")) {
            bool is_dquote;
            char *filename = _read_include_filename(&tok, tok->next, &is_dquote);

            if (filename[0] != '/' && is_dquote) {
                char *path = format("%s/%s", dirname(strdup(start->file->name)), filename);
                if (file_exists(path)) {
                    tok = _include_file(tok, path, start->next->next);
                    continue;
                }
            }

            char *path = search_include_paths(filename);
            tok = _include_file(tok, path ? path : filename, start->next->next);
            continue;
        }

        if (equal(tok, "include_next")) {
            bool ignore;
            char *filename = _read_include_filename(&tok, tok->next, &ignore);
            char *path = _search_include_next(filename);
            tok = _include_file(tok, path ? path : filename, start->next->next);
            continue;
        }

        if (equal(tok, "define")) {
            _read_macro_definition(&tok, tok->next);
            continue;
        }

        if (equal(tok, "undef")) {
            tok = tok->next;
            if (tok->kind != TOKEN_IDENT)
                error_tok(tok, "macro name must be an identifier");
            undef_macro(strndup(tok->loc, tok->len));
            tok = _skip_line(tok->next);
            continue;
        }

        if (equal(tok, "if")) {
            long val = _eval_const_expr(&tok, tok);
            _push_cond_incl(start, val);
            if (!val)
                tok = _skip_cond_incl(tok);
            continue;
        }

        if (equal(tok, "ifdef")) {
            bool defined = _find_macro(tok->next);
            _push_cond_incl(tok, defined);
            tok = _skip_line(tok->next->next);
            if (!defined)
                tok = _skip_cond_incl(tok);
            continue;
        }

        if (equal(tok, "ifndef")) {
            bool defined = _find_macro(tok->next);
            _push_cond_incl(tok, !defined);
            tok = _skip_line(tok->next->next);
            if (defined)
                tok = _skip_cond_incl(tok);
            continue;
        }

        if (equal(tok, "elif")) {
            if (!_cond_incl || _cond_incl->ctx == IN_ELSE)
                error_tok(start, "stray #elif");
            _cond_incl->ctx = IN_ELIF;

            if (!_cond_incl->included && _eval_const_expr(&tok, tok))
                _cond_incl->included = true;
            else
                tok = _skip_cond_incl(tok);
            continue;
        }

        if (equal(tok, "else")) {
            if (!_cond_incl || _cond_incl->ctx == IN_ELSE)
                error_tok(start, "stray #else");
            _cond_incl->ctx = IN_ELSE;
            tok = _skip_line(tok->next);

            if (_cond_incl->included)
                tok = _skip_cond_incl(tok);
            continue;
        }

        if (equal(tok, "endif")) {
            if (!_cond_incl)
                error_tok(start, "stray #endif");
            _cond_incl = _cond_incl->next;
            tok = _skip_line(tok->next);
            continue;
        }

        if (equal(tok, "line")) {
            _read_line_marker(&tok, tok->next);
            continue;
        }

        if (tok->kind == TOKEN_PP_NUM) {
            _read_line_marker(&tok, tok);
            continue;
        }

        if (equal(tok, "pragma") && equal(tok->next, "once")) {
            hashmap_put(&_pragma_once, tok->file->name, (void *) 1);
            tok = _skip_line(tok->next->next);
            continue;
        }

        if (equal(tok, "pragma")) {
            do {
                tok = tok->next;
            } while (!tok->at_bol);
            continue;
        }

        if (equal(tok, "error"))
            error_tok(tok, "error");

        if (tok->at_bol)
            continue;

        error_tok(tok, "invalid preprocessor directive");
    }

    cur->next = tok;
    return head.next;
}

void define_macro(char *name, char *buf)
{
    token_t *tok = tokenize(new_file("<built-in>", 1, buf));
    _add_macro(name, true, tok);
}

void undef_macro(char *name)
{
    hashmap_delete(&_macros, name);
}

static macro_t *_add_builtin(char *name, macro_handler_fn_t *fn)
{
    macro_t *m = _add_macro(name, true, NULL);
    m->handler = fn;
    return m;
}

static token_t *_file_macro(token_t *tmpl)
{
    while (tmpl->origin)
        tmpl = tmpl->origin;
    return _new_str_token(tmpl->file->display_name, tmpl);
}

static token_t *_line_macro(token_t *tmpl)
{
    while (tmpl->origin)
        tmpl = tmpl->origin;
    int i = tmpl->line_no + tmpl->file->line_delta;
    return _new_num_token(i, tmpl);
}

static token_t *_counter_macro(token_t *tmpl)
{
    static int i = 0;
    return _new_num_token(i++, tmpl);
}

static token_t *_timestamp_macro(token_t *tmpl)
{
    struct stat st;
    if (stat(tmpl->file->name, &st) != 0)
        return _new_str_token("??? ??? ?? ??:??:?? ????", tmpl);

    char buf[30];
    ctime_r(&st.st_mtime, buf);
    buf[24] = '\0';
    return _new_str_token(buf, tmpl);
}

static token_t *_base_file_macro(token_t *tmpl)
{
    return _new_str_token(base_file, tmpl);
}

static char *_format_date(struct tm *tm)
{
    static char mon[][4] = {
        "Jan",
        "Feb",
        "Mar",
        "Apr",
        "May",
        "Jun",
        "Jul",
        "Aug",
        "Sep",
        "Oct",
        "Nov",
        "Dec",
    };

    return format("\"%s %2d %d\"", mon[tm->tm_mon], tm->tm_mday, tm->tm_year + 1900);
}

static char *_format_time(struct tm *tm)
{
    return format("\"%02d:%02d:%02d\"", tm->tm_hour, tm->tm_min, tm->tm_sec);
}

void init_macros(void)
{
    define_macro("_LP64", "1");
    define_macro("__C99_MACRO_WITH_VA_ARGS", "1");
    define_macro("__ELF__", "1");
    define_macro("__LP64__", "1");
    define_macro("__SIZEOF_DOUBLE__", "8");
    define_macro("__SIZEOF_FLOAT__", "4");
    define_macro("__SIZEOF_INT__", "4");
    define_macro("__SIZEOF_LONG_DOUBLE__", "8");
    define_macro("__SIZEOF_LONG_LONG__", "8");
    define_macro("__SIZEOF_LONG__", "8");
    define_macro("__SIZEOF_POINTER__", "8");
    define_macro("__SIZEOF_PTRDIFF_T__", "8");
    define_macro("__SIZEOF_SHORT__", "2");
    define_macro("__SIZEOF_SIZE_T__", "8");
    define_macro("__SIZE_TYPE__", "unsigned long");
    define_macro("__STDC_HOSTED__", "1");
    define_macro("__STDC_NO_COMPLEX__", "1");
    define_macro("__STDC_UTF_16__", "1");
    define_macro("__STDC_UTF_32__", "1");
    define_macro("__STDC_VERSION__", "201112L");
    define_macro("__STDC__", "1");
    define_macro("__USER_LABEL_PREFIX__", "");
    define_macro("__alignof__", "_Alignof");
    define_macro("__amd64", "1");
    define_macro("__amd64__", "1");
    define_macro("__occ__", "1");
    define_macro("__const__", "const");
    define_macro("__gnu_linux__", "1");
    define_macro("__inline__", "inline");
    define_macro("__linux", "1");
    define_macro("__linux__", "1");
    define_macro("__signed__", "signed");
    define_macro("__typeof__", "typeof");
    define_macro("__unix", "1");
    define_macro("__unix__", "1");
    define_macro("__volatile__", "volatile");
    define_macro("__x86_64", "1");
    define_macro("__x86_64__", "1");
    define_macro("linux", "1");
    define_macro("unix", "1");

    _add_builtin("__FILE__", _file_macro);
    _add_builtin("__LINE__", _line_macro);
    _add_builtin("__COUNTER__", _counter_macro);
    _add_builtin("__TIMESTAMP__", _timestamp_macro);
    _add_builtin("__BASE_FILE__", _base_file_macro);

    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    define_macro("__DATE__", _format_date(tm));
    define_macro("__TIME__", _format_time(tm));
}

typedef enum {
    STR_NONE,
    STR_UTF8,
    STR_UTF16,
    STR_UTF32,
    STR_WIDE,
} string_kind_t;

static string_kind_t _get_string_kind(token_t *tok)
{
    if (!strcmp(tok->loc, "u8"))
        return STR_UTF8;

    switch (tok->loc[0]) {
    case '"':
        return STR_NONE;
    case 'u':
        return STR_UTF16;
    case 'U':
        return STR_UTF32;
    case 'L':
        return STR_WIDE;
    }
    UNREACHABLE();
}

static void _join_adjacent_string_literals(token_t *tok)
{
    for (token_t *tok1 = tok; tok1->kind != TOKEN_EOF;) {
        if (tok1->kind != TOKEN_STR || tok1->next->kind != TOKEN_STR) {
            tok1 = tok1->next;
            continue;
        }

        string_kind_t kind = _get_string_kind(tok1);
        type_t *basety = tok1->ty->base;

        for (token_t *t = tok1->next; t->kind == TOKEN_STR; t = t->next) {
            string_kind_t k = _get_string_kind(t);
            if (kind == STR_NONE) {
                kind = k;
                basety = t->ty->base;
            } else if (k != STR_NONE && kind != k) {
                error_tok(t, "unsupported non-standard concatenation of string literals");
            }
        }

        if (basety->size > 1)
            for (token_t *t = tok1; t->kind == TOKEN_STR; t = t->next)
                if (t->ty->base->size == 1)
                    *t = *tokenize_string_literal(t, basety);

        while (tok1->kind == TOKEN_STR)
            tok1 = tok1->next;
    }

    for (token_t *tok1 = tok; tok1->kind != TOKEN_EOF;) {
        if (tok1->kind != TOKEN_STR || tok1->next->kind != TOKEN_STR) {
            tok1 = tok1->next;
            continue;
        }

        token_t *tok2 = tok1->next;
        while (tok2->kind == TOKEN_STR)
            tok2 = tok2->next;

        int len = tok1->ty->array_len;
        for (token_t *t = tok1->next; t != tok2; t = t->next)
            len = len + t->ty->array_len - 1;

        char *buf = calloc(tok1->ty->base->size, len);

        int i = 0;
        for (token_t *t = tok1; t != tok2; t = t->next) {
            memcpy(buf + i, t->str, t->ty->size);
            i = i + t->ty->size - t->ty->base->size;
        }

        *tok1 = *_copy_token(tok1);
        tok1->ty = array_of(tok1->ty->base, len);
        tok1->str = buf;
        tok1->next = tok2;
        tok1 = tok2;
    }
}

token_t *preprocess(token_t *tok)
{
    tok = _preprocess2(tok);
    if (_cond_incl)
        error_tok(_cond_incl->tok, "unterminated conditional directive");
    convert_pp_tokens(tok);
    _join_adjacent_string_literals(tok);

    for (token_t *t = tok; t; t = t->next)
        t->line_no += t->line_delta;
    return tok;
}
