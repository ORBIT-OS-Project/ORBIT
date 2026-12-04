/*
 * Copyright (c) 2026, Rui Ueyama <rui314@gmail.com>
 * SPDX-License-Identifier: MIT
 */

#include "occ.h"

typedef struct
{
    obj_t *var;
    type_t *type_def;
    type_t *enum_ty;
    int enum_val;
} var_scope_t;

typedef struct _scope scope_t;
struct _scope
{
    scope_t *next;

    hash_map_t vars;
    hash_map_t tags;
};

typedef struct
{
    bool is_typedef;
    bool is_static;
    bool is_extern;
    bool is_inline;
    bool is_tls;
    bool is_constructor;
    int align;
} var_attr_t;

typedef struct _initializer initializer_t;
struct _initializer
{
    initializer_t *next;
    type_t *ty;
    token_t *tok;
    bool is_flexible;

    node_t *expr;

    initializer_t **children;

    member_t *mem;
};

typedef struct _init_desg init_desg_t;
struct _init_desg
{
    init_desg_t *next;
    int idx;
    member_t *member;
    obj_t *var;
};

static obj_t *_locals;

static obj_t *_globals;

static scope_t *_scope = &(scope_t){};

static obj_t *_current_fn;

static node_t *_gotos;
static node_t *_labels;

static char *_brk_label;
static char *_cont_label;

static node_t *_current_switch;

static obj_t *_builtin_alloca;

static bool _is_typename(token_t *tok);
static type_t *_declspec(token_t **rest, token_t *tok, var_attr_t *attr);
static token_t *_decl_attribute_list(token_t *tok, var_attr_t *attr);
static type_t *_typename(token_t **rest, token_t *tok);
static type_t *_enum_specifier(token_t **rest, token_t *tok);
static type_t *_typeof_specifier(token_t **rest, token_t *tok);
static type_t *_type_suffix(token_t **rest, token_t *tok, type_t *ty);
static type_t *_declarator(token_t **rest, token_t *tok, type_t *ty);
static node_t *_declaration(token_t **rest, token_t *tok, type_t *basety, var_attr_t *attr);
static void _array_initializer2(token_t **rest, token_t *tok, initializer_t *init, int i);
static void _struct_initializer2(token_t **rest, token_t *tok, initializer_t *init, member_t *mem);
static void _initializer2(token_t **rest, token_t *tok, initializer_t *init);
static initializer_t *_initializer(token_t **rest, token_t *tok, type_t *ty, type_t **new_ty);
static node_t *_lvar_initializer(token_t **rest, token_t *tok, obj_t *var);
static void _gvar_initializer(token_t **rest, token_t *tok, obj_t *var);
static node_t *_compound_stmt(token_t **rest, token_t *tok);
static node_t *_stmt(token_t **rest, token_t *tok);
static node_t *_expr_stmt(token_t **rest, token_t *tok);
static node_t *_expr(token_t **rest, token_t *tok);
static int64_t _eval(node_t *node);
static int64_t _eval2(node_t *node, char ***label);
static int64_t _eval_rval(node_t *node, char ***label);
static bool _is_const_expr(node_t *node);
static node_t *_assign(token_t **rest, token_t *tok);
static node_t *_logor(token_t **rest, token_t *tok);
static double _eval_double(node_t *node);
static node_t *_conditional(token_t **rest, token_t *tok);
static node_t *_logand(token_t **rest, token_t *tok);
static node_t *_bitor(token_t **rest, token_t *tok);
static node_t *_bitxor(token_t **rest, token_t *tok);
static node_t *_bitand(token_t **rest, token_t *tok);
static node_t *_equality(token_t **rest, token_t *tok);
static node_t *_relational(token_t **rest, token_t *tok);
static node_t *_shift(token_t **rest, token_t *tok);
static node_t *_add(token_t **rest, token_t *tok);
static node_t *_new_add(node_t *lhs, node_t *rhs, token_t *tok);
static node_t *_new_sub(node_t *lhs, node_t *rhs, token_t *tok);
static node_t *_mul(token_t **rest, token_t *tok);
static node_t *_cast(token_t **rest, token_t *tok);
static member_t *_get_struct_member(type_t *ty, token_t *tok);
static type_t *_struct_decl(token_t **rest, token_t *tok);
static type_t *_union_decl(token_t **rest, token_t *tok);
static node_t *_postfix(token_t **rest, token_t *tok);
static node_t *_funcall(token_t **rest, token_t *tok, node_t *node);
static node_t *_unary(token_t **rest, token_t *tok);
static node_t *_primary(token_t **rest, token_t *tok);
static token_t *_parse_typedef(token_t *tok, type_t *basety);
static bool _is_function(token_t *tok);
static token_t *_function(token_t *tok, type_t *basety, var_attr_t *attr);
static token_t *_global_variable(token_t *tok, type_t *basety, var_attr_t *attr);

static int _align_down(int n, int align)
{
    return align_to(n - align + 1, align);
}

static void _enter_scope(void)
{
    scope_t *sc = calloc(1, sizeof(scope_t));
    sc->next = _scope;
    _scope = sc;
}

static void _leave_scope(void)
{
    _scope = _scope->next;
}

static var_scope_t *_find_var(token_t *tok)
{
    for (scope_t *sc = _scope; sc; sc = sc->next) {
        var_scope_t *sc2 = hashmap_get2(&sc->vars, tok->loc, tok->len);
        if (sc2)
            return sc2;
    }
    return NULL;
}

static type_t *_find_tag(token_t *tok)
{
    for (scope_t *sc = _scope; sc; sc = sc->next) {
        type_t *ty = hashmap_get2(&sc->tags, tok->loc, tok->len);
        if (ty)
            return ty;
    }
    return NULL;
}

static node_t *_new_node(node_kind_t kind, token_t *tok)
{
    node_t *node = calloc(1, sizeof(node_t));
    node->kind = kind;
    node->tok = tok;
    return node;
}

static node_t *_new_binary(node_kind_t kind, node_t *lhs, node_t *rhs, token_t *tok)
{
    node_t *node = _new_node(kind, tok);
    node->lhs = lhs;
    node->rhs = rhs;
    return node;
}

static node_t *_new_unary(node_kind_t kind, node_t *expr, token_t *tok)
{
    node_t *node = _new_node(kind, tok);
    node->lhs = expr;
    return node;
}

static node_t *_new_num(int64_t val, token_t *tok)
{
    node_t *node = _new_node(NODE_NUM, tok);
    node->val = val;
    return node;
}

static node_t *_new_long(int64_t val, token_t *tok)
{
    node_t *node = _new_node(NODE_NUM, tok);
    node->val = val;
    node->ty = ty_long;
    return node;
}

static node_t *_new_ulong(long val, token_t *tok)
{
    node_t *node = _new_node(NODE_NUM, tok);
    node->val = val;
    node->ty = ty_ulong;
    return node;
}

static node_t *_new_var_node(obj_t *var, token_t *tok)
{
    node_t *node = _new_node(NODE_VAR, tok);
    node->var = var;
    return node;
}

static node_t *_new_vla_ptr(obj_t *var, token_t *tok)
{
    node_t *node = _new_node(NODE_VLA_PTR, tok);
    node->var = var;
    return node;
}

node_t *new_cast(node_t *expr, type_t *ty)
{
    add_type(expr);

    node_t *node = calloc(1, sizeof(node_t));
    node->kind = NODE_CAST;
    node->tok = expr->tok;
    node->lhs = expr;
    node->ty = copy_type(ty);
    return node;
}

static var_scope_t *_push_scope(char *name)
{
    var_scope_t *sc = calloc(1, sizeof(var_scope_t));
    hashmap_put(&_scope->vars, name, sc);
    return sc;
}

static initializer_t *_new_initializer(type_t *ty, bool is_flexible)
{
    initializer_t *init = calloc(1, sizeof(initializer_t));
    init->ty = ty;

    if (ty->kind == TYPE_ARRAY) {
        if (is_flexible && ty->size < 0) {
            init->is_flexible = true;
            return init;
        }

        init->children = calloc(ty->array_len, sizeof(initializer_t *));
        for (int i = 0; i < ty->array_len; i++)
            init->children[i] = _new_initializer(ty->base, false);
        return init;
    }

    if (ty->kind == TYPE_STRUCT || ty->kind == TYPE_UNION) {
        int len = 0;
        for (member_t *mem = ty->members; mem; mem = mem->next)
            len++;

        init->children = calloc(len, sizeof(initializer_t *));

        for (member_t *mem = ty->members; mem; mem = mem->next) {
            if (is_flexible && ty->is_flexible && !mem->next) {
                initializer_t *child = calloc(1, sizeof(initializer_t));
                child->ty = mem->ty;
                child->is_flexible = true;
                init->children[mem->idx] = child;
            } else {
                init->children[mem->idx] = _new_initializer(mem->ty, false);
            }
        }
        return init;
    }

    return init;
}

static obj_t *_new_var(char *name, type_t *ty)
{
    obj_t *var = calloc(1, sizeof(obj_t));
    var->name = name;
    var->ty = ty;
    var->align = ty->align;
    _push_scope(name)->var = var;
    return var;
}

static obj_t *_new_lvar(char *name, type_t *ty)
{
    obj_t *var = _new_var(name, ty);
    var->is_local = true;
    var->next = _locals;
    _locals = var;
    return var;
}

static obj_t *_new_gvar(char *name, type_t *ty)
{
    obj_t *var = _new_var(name, ty);
    var->next = _globals;
    var->is_static = true;
    var->is_definition = true;
    _globals = var;
    return var;
}

static char *_new_unique_name(void)
{
    static int id = 0;
    return format(".L..%d", id++);
}

static obj_t *_new_anon_gvar(type_t *ty)
{
    return _new_gvar(_new_unique_name(), ty);
}

static obj_t *_new_string_literal(char *p, type_t *ty)
{
    obj_t *var = _new_anon_gvar(ty);
    var->init_data = p;
    var->is_string_literal = true;
    return var;
}

static char *_get_ident(token_t *tok)
{
    if (tok->kind != TOKEN_IDENT)
        error_tok(tok, "expected an identifier");
    return strndup(tok->loc, tok->len);
}

static type_t *_find_typedef(token_t *tok)
{
    if (tok->kind == TOKEN_IDENT) {
        var_scope_t *sc = _find_var(tok);
        if (sc)
            return sc->type_def;
    }
    return NULL;
}

static void _push_tag_scope(token_t *tok, type_t *ty)
{
    hashmap_put2(&_scope->tags, tok->loc, tok->len, ty);
}

static type_t *_declspec(token_t **rest, token_t *tok, var_attr_t *attr)
{
    enum {
        VOID = 1 << 0,
        BOOL = 1 << 2,
        CHAR = 1 << 4,
        SHORT = 1 << 6,
        INT = 1 << 8,
        LONG = 1 << 10,
        FLOAT = 1 << 12,
        DOUBLE = 1 << 14,
        OTHER = 1 << 16,
        SIGNED = 1 << 17,
        UNSIGNED = 1 << 18,
    };

    type_t *ty = ty_int;
    int counter = 0;
    bool is_atomic = false;

    while (_is_typename(tok) || equal(tok, "__attribute__")) {
        if (equal(tok, "__attribute__")) {
            tok = _decl_attribute_list(tok, attr);
            continue;
        }

        if (equal(tok, "typedef") || equal(tok, "static") || equal(tok, "extern")
            || equal(tok, "inline") || equal(tok, "_Thread_local") || equal(tok, "__thread")) {
            if (!attr)
                error_tok(tok, "storage class specifier is not allowed in this context");

            if (equal(tok, "typedef"))
                attr->is_typedef = true;
            else if (equal(tok, "static"))
                attr->is_static = true;
            else if (equal(tok, "extern"))
                attr->is_extern = true;
            else if (equal(tok, "inline"))
                attr->is_inline = true;
            else
                attr->is_tls = true;

            if (attr->is_typedef
                && attr->is_static + attr->is_extern + attr->is_inline + attr->is_tls > 1)
                error_tok(
                    tok,
                    "typedef may not be used together with static,"
                    " extern, inline, __thread or _Thread_local");
            tok = tok->next;
            continue;
        }

        if (consume(&tok, tok, "const") || consume(&tok, tok, "volatile")
            || consume(&tok, tok, "auto") || consume(&tok, tok, "register")
            || consume(&tok, tok, "restrict") || consume(&tok, tok, "__restrict")
            || consume(&tok, tok, "__restrict__") || consume(&tok, tok, "_Noreturn"))
            continue;

        if (equal(tok, "_Atomic")) {
            tok = tok->next;
            if (equal(tok, "(")) {
                ty = _typename(&tok, tok->next);
                tok = skip(tok, ")");
            }
            is_atomic = true;
            continue;
        }

        if (equal(tok, "_Alignas")) {
            if (!attr)
                error_tok(tok, "_Alignas is not allowed in this context");
            tok = skip(tok->next, "(");

            if (_is_typename(tok))
                attr->align = _typename(&tok, tok)->align;
            else
                attr->align = const_expr(&tok, tok);
            tok = skip(tok, ")");
            continue;
        }

        type_t *ty2 = _find_typedef(tok);
        if (equal(tok, "struct") || equal(tok, "union") || equal(tok, "enum")
            || equal(tok, "typeof") || ty2) {
            if (counter)
                break;

            if (equal(tok, "struct")) {
                ty = _struct_decl(&tok, tok->next);
            } else if (equal(tok, "union")) {
                ty = _union_decl(&tok, tok->next);
            } else if (equal(tok, "enum")) {
                ty = _enum_specifier(&tok, tok->next);
            } else if (equal(tok, "typeof")) {
                ty = _typeof_specifier(&tok, tok->next);
            } else {
                ty = ty2;
                tok = tok->next;
            }

            counter += OTHER;
            continue;
        }

        if (equal(tok, "void"))
            counter += VOID;
        else if (equal(tok, "_Bool"))
            counter += BOOL;
        else if (equal(tok, "char"))
            counter += CHAR;
        else if (equal(tok, "short"))
            counter += SHORT;
        else if (equal(tok, "int"))
            counter += INT;
        else if (equal(tok, "long"))
            counter += LONG;
        else if (equal(tok, "float"))
            counter += FLOAT;
        else if (equal(tok, "double"))
            counter += DOUBLE;
        else if (equal(tok, "signed"))
            counter |= SIGNED;
        else if (equal(tok, "unsigned"))
            counter |= UNSIGNED;
        else
            UNREACHABLE();

        switch (counter) {
        case VOID:
            ty = ty_void;
            break;
        case BOOL:
            ty = ty_bool;
            break;
        case CHAR:
        case SIGNED + CHAR:
            ty = ty_char;
            break;
        case UNSIGNED + CHAR:
            ty = ty_uchar;
            break;
        case SHORT:
        case SHORT + INT:
        case SIGNED + SHORT:
        case SIGNED + SHORT + INT:
            ty = ty_short;
            break;
        case UNSIGNED + SHORT:
        case UNSIGNED + SHORT + INT:
            ty = ty_ushort;
            break;
        case INT:
        case SIGNED:
        case SIGNED + INT:
            ty = ty_int;
            break;
        case UNSIGNED:
        case UNSIGNED + INT:
            ty = ty_uint;
            break;
        case LONG:
        case LONG + INT:
        case LONG + LONG:
        case LONG + LONG + INT:
        case SIGNED + LONG:
        case SIGNED + LONG + INT:
        case SIGNED + LONG + LONG:
        case SIGNED + LONG + LONG + INT:
            ty = ty_long;
            break;
        case UNSIGNED + LONG:
        case UNSIGNED + LONG + INT:
        case UNSIGNED + LONG + LONG:
        case UNSIGNED + LONG + LONG + INT:
            ty = ty_ulong;
            break;
        case FLOAT:
            ty = ty_float;
            break;
        case DOUBLE:
            ty = ty_double;
            break;
        case LONG + DOUBLE:
            ty = ty_ldouble;
            break;
        default:
            error_tok(tok, "invalid type");
        }

        tok = tok->next;
    }

    if (is_atomic) {
        ty = copy_type(ty);
        ty->is_atomic = true;
    }

    *rest = tok;
    return ty;
}

static type_t *_func_params(token_t **rest, token_t *tok, type_t *ty)
{
    if (equal(tok, "void") && equal(tok->next, ")")) {
        *rest = tok->next->next;
        return func_type(ty);
    }

    type_t head = {};
    type_t *cur = &head;
    bool is_variadic = false;

    while (!equal(tok, ")")) {
        if (cur != &head)
            tok = skip(tok, ",");

        if (equal(tok, "...")) {
            is_variadic = true;
            tok = tok->next;
            skip(tok, ")");
            break;
        }

        type_t *ty2 = _declspec(&tok, tok, NULL);
        ty2 = _declarator(&tok, tok, ty2);

        token_t *name = ty2->name;

        if (ty2->kind == TYPE_ARRAY) {
            ty2 = pointer_to(ty2->base);
            ty2->name = name;
        } else if (ty2->kind == TYPE_FUNC) {
            ty2 = pointer_to(ty2);
            ty2->name = name;
        }

        cur = cur->next = copy_type(ty2);
    }

    if (cur == &head)
        is_variadic = true;

    ty = func_type(ty);
    ty->params = head.next;
    ty->is_variadic = is_variadic;
    *rest = tok->next;
    return ty;
}

static type_t *_array_dimensions(token_t **rest, token_t *tok, type_t *ty)
{
    while (equal(tok, "static") || equal(tok, "restrict"))
        tok = tok->next;

    if (equal(tok, "]")) {
        ty = _type_suffix(rest, tok->next, ty);
        return array_of(ty, -1);
    }

    node_t *expr = _conditional(&tok, tok);
    tok = skip(tok, "]");
    ty = _type_suffix(rest, tok, ty);

    if (ty->kind == TYPE_VLA || !_is_const_expr(expr))
        return vla_of(ty, expr);
    return array_of(ty, _eval(expr));
}

static type_t *_type_suffix(token_t **rest, token_t *tok, type_t *ty)
{
    if (equal(tok, "("))
        return _func_params(rest, tok->next, ty);

    if (equal(tok, "["))
        return _array_dimensions(rest, tok->next, ty);

    *rest = tok;
    return ty;
}

static type_t *_pointers(token_t **rest, token_t *tok, type_t *ty)
{
    while (consume(&tok, tok, "*")) {
        ty = pointer_to(ty);
        while (equal(tok, "const") || equal(tok, "volatile") || equal(tok, "restrict")
               || equal(tok, "__restrict") || equal(tok, "__restrict__"))
            tok = tok->next;
    }
    *rest = tok;
    return ty;
}

static type_t *_declarator(token_t **rest, token_t *tok, type_t *ty)
{
    ty = _pointers(&tok, tok, ty);

    if (equal(tok, "(")) {
        token_t *start = tok;
        type_t dummy = {};
        _declarator(&tok, start->next, &dummy);
        tok = skip(tok, ")");
        ty = _type_suffix(rest, tok, ty);
        return _declarator(&tok, start->next, ty);
    }

    token_t *name = NULL;
    token_t *name_pos = tok;

    if (tok->kind == TOKEN_IDENT) {
        name = tok;
        tok = tok->next;
    }

    ty = _type_suffix(rest, tok, ty);
    ty->name = name;
    ty->name_pos = name_pos;
    return ty;
}

static type_t *_abstract_declarator(token_t **rest, token_t *tok, type_t *ty)
{
    ty = _pointers(&tok, tok, ty);

    if (equal(tok, "(")) {
        token_t *start = tok;
        type_t dummy = {};
        _abstract_declarator(&tok, start->next, &dummy);
        tok = skip(tok, ")");
        ty = _type_suffix(rest, tok, ty);
        return _abstract_declarator(&tok, start->next, ty);
    }

    return _type_suffix(rest, tok, ty);
}

static type_t *_typename(token_t **rest, token_t *tok)
{
    type_t *ty = _declspec(&tok, tok, NULL);
    return _abstract_declarator(rest, tok, ty);
}

static bool _is_end(token_t *tok)
{
    return equal(tok, "}") || (equal(tok, ",") && equal(tok->next, "}"));
}

static bool _consume_end(token_t **rest, token_t *tok)
{
    if (equal(tok, "}")) {
        *rest = tok->next;
        return true;
    }

    if (equal(tok, ",") && equal(tok->next, "}")) {
        *rest = tok->next->next;
        return true;
    }

    return false;
}

static type_t *_enum_specifier(token_t **rest, token_t *tok)
{
    type_t *ty = enum_type();

    token_t *tag = NULL;
    if (tok->kind == TOKEN_IDENT) {
        tag = tok;
        tok = tok->next;
    }

    if (tag && !equal(tok, "{")) {
        type_t *ty = _find_tag(tag);
        if (!ty)
            error_tok(tag, "unknown enum type");
        if (ty->kind != TYPE_ENUM)
            error_tok(tag, "not an enum tag");
        *rest = tok;
        return ty;
    }

    tok = skip(tok, "{");

    int i = 0;
    int val = 0;
    while (!_consume_end(rest, tok)) {
        if (i++ > 0)
            tok = skip(tok, ",");

        char *name = _get_ident(tok);
        tok = tok->next;

        if (equal(tok, "="))
            val = const_expr(&tok, tok->next);

        var_scope_t *sc = _push_scope(name);
        sc->enum_ty = ty;
        sc->enum_val = val++;
    }

    if (tag)
        _push_tag_scope(tag, ty);
    return ty;
}

static type_t *_typeof_specifier(token_t **rest, token_t *tok)
{
    tok = skip(tok, "(");

    type_t *ty;
    if (_is_typename(tok)) {
        ty = _typename(&tok, tok);
    } else {
        node_t *node = _expr(&tok, tok);
        add_type(node);
        ty = node->ty;
    }
    *rest = skip(tok, ")");
    return ty;
}

static node_t *_compute_vla_size(type_t *ty, token_t *tok)
{
    node_t *node = _new_node(NODE_NULL_EXPR, tok);
    if (ty->base)
        node = _new_binary(NODE_COMMA, node, _compute_vla_size(ty->base, tok), tok);

    if (ty->kind != TYPE_VLA)
        return node;

    node_t *base_sz;
    if (ty->base->kind == TYPE_VLA)
        base_sz = _new_var_node(ty->base->vla_size, tok);
    else
        base_sz = _new_num(ty->base->size, tok);

    ty->vla_size = _new_lvar("", ty_ulong);
    node_t *expr = _new_binary(
        NODE_ASSIGN,
        _new_var_node(ty->vla_size, tok),
        _new_binary(NODE_MUL, ty->vla_len, base_sz, tok),
        tok);
    return _new_binary(NODE_COMMA, node, expr, tok);
}

static node_t *_new_alloca(node_t *sz)
{
    node_t *node = _new_unary(NODE_FUNCALL, _new_var_node(_builtin_alloca, sz->tok), sz->tok);
    node->func_ty = _builtin_alloca->ty;
    node->ty = _builtin_alloca->ty->return_ty;
    node->args = sz;
    add_type(sz);
    return node;
}

static node_t *_declaration(token_t **rest, token_t *tok, type_t *basety, var_attr_t *attr)
{
    node_t head = {};
    node_t *cur = &head;
    int i = 0;

    while (!equal(tok, ";")) {
        if (i++ > 0)
            tok = skip(tok, ",");

        type_t *ty = _declarator(&tok, tok, basety);
        if (ty->kind == TYPE_VOID)
            error_tok(tok, "variable declared void");
        if (!ty->name)
            error_tok(ty->name_pos, "variable name omitted");

        if (attr && attr->is_static) {
            obj_t *var = _new_anon_gvar(ty);
            _push_scope(_get_ident(ty->name))->var = var;
            if (equal(tok, "="))
                _gvar_initializer(&tok, tok->next, var);
            continue;
        }

        cur = cur->next = _new_unary(NODE_EXPR_STMT, _compute_vla_size(ty, tok), tok);

        if (ty->kind == TYPE_VLA) {
            if (equal(tok, "="))
                error_tok(tok, "variable-sized object may not be initialized");

            obj_t *var = _new_lvar(_get_ident(ty->name), ty);
            token_t *tok = ty->name;
            node_t *expr = _new_binary(
                NODE_ASSIGN,
                _new_vla_ptr(var, tok),
                _new_alloca(_new_var_node(ty->vla_size, tok)),
                tok);

            cur = cur->next = _new_unary(NODE_EXPR_STMT, expr, tok);
            continue;
        }

        obj_t *var = _new_lvar(_get_ident(ty->name), ty);
        if (attr && attr->align)
            var->align = attr->align;

        if (equal(tok, "=")) {
            node_t *expr = _lvar_initializer(&tok, tok->next, var);
            cur = cur->next = _new_unary(NODE_EXPR_STMT, expr, tok);
        }

        if (var->ty->size < 0)
            error_tok(ty->name, "variable has incomplete type");
        if (var->ty->kind == TYPE_VOID)
            error_tok(ty->name, "variable declared void");
    }

    node_t *node = _new_node(NODE_BLOCK, tok);
    node->body = head.next;
    *rest = tok->next;
    return node;
}

static token_t *_skip_excess_element(token_t *tok)
{
    if (equal(tok, "{")) {
        tok = _skip_excess_element(tok->next);
        return skip(tok, "}");
    }

    _assign(&tok, tok);
    return tok;
}

static void _string_initializer(token_t **rest, token_t *tok, initializer_t *init)
{
    if (init->is_flexible)
        *init = *_new_initializer(array_of(init->ty->base, tok->ty->array_len), false);

    int len = MIN(init->ty->array_len, tok->ty->array_len);

    switch (init->ty->base->size) {
    case 1: {
        char *str = tok->str;
        for (int i = 0; i < len; i++)
            init->children[i]->expr = _new_num(str[i], tok);
        break;
    }
    case 2: {
        uint16_t *str = (uint16_t *) tok->str;
        for (int i = 0; i < len; i++)
            init->children[i]->expr = _new_num(str[i], tok);
        break;
    }
    case 4: {
        uint32_t *str = (uint32_t *) tok->str;
        for (int i = 0; i < len; i++)
            init->children[i]->expr = _new_num(str[i], tok);
        break;
    }
    default:
        UNREACHABLE();
    }

    *rest = tok->next;
}

static void _array_designator(token_t **rest, token_t *tok, type_t *ty, int *begin, int *end)
{
    *begin = const_expr(&tok, tok->next);
    if (*begin >= ty->array_len)
        error_tok(tok, "array designator index exceeds array bounds");

    if (equal(tok, "...")) {
        *end = const_expr(&tok, tok->next);
        if (*end >= ty->array_len)
            error_tok(tok, "array designator index exceeds array bounds");
        if (*end < *begin)
            error_tok(tok, "array designator range [%d, %d] is empty", *begin, *end);
    } else {
        *end = *begin;
    }

    *rest = skip(tok, "]");
}

static member_t *_struct_designator(token_t **rest, token_t *tok, type_t *ty)
{
    token_t *start = tok;
    tok = skip(tok, ".");
    if (tok->kind != TOKEN_IDENT)
        error_tok(tok, "expected a field designator");

    for (member_t *mem = ty->members; mem; mem = mem->next) {
        if (mem->ty->kind == TYPE_STRUCT && !mem->name) {
            if (_get_struct_member(mem->ty, tok)) {
                *rest = start;
                return mem;
            }
            continue;
        }

        if (mem->name->len == tok->len && !strncmp(mem->name->loc, tok->loc, tok->len)) {
            *rest = tok->next;
            return mem;
        }
    }

    error_tok(tok, "struct has no such member");
}

static void _designation(token_t **rest, token_t *tok, initializer_t *init)
{
    if (equal(tok, "[")) {
        if (init->ty->kind != TYPE_ARRAY)
            error_tok(tok, "array index in non-array initializer");

        int begin, end;
        _array_designator(&tok, tok, init->ty, &begin, &end);

        token_t *tok2;
        for (int i = begin; i <= end; i++)
            _designation(&tok2, tok, init->children[i]);
        _array_initializer2(rest, tok2, init, begin + 1);
        return;
    }

    if (equal(tok, ".") && init->ty->kind == TYPE_STRUCT) {
        member_t *mem = _struct_designator(&tok, tok, init->ty);
        _designation(&tok, tok, init->children[mem->idx]);
        init->expr = NULL;
        _struct_initializer2(rest, tok, init, mem->next);
        return;
    }

    if (equal(tok, ".") && init->ty->kind == TYPE_UNION) {
        member_t *mem = _struct_designator(&tok, tok, init->ty);
        init->mem = mem;
        _designation(rest, tok, init->children[mem->idx]);
        return;
    }

    if (equal(tok, "."))
        error_tok(tok, "field name not in struct or union initializer");

    if (equal(tok, "="))
        tok = tok->next;
    _initializer2(rest, tok, init);
}

static int _count_array_init_elements(token_t *tok, type_t *ty)
{
    bool first = true;
    initializer_t *dummy = _new_initializer(ty->base, true);

    int i = 0, max = 0;

    while (!_consume_end(&tok, tok)) {
        if (!first)
            tok = skip(tok, ",");
        first = false;

        if (equal(tok, "[")) {
            i = const_expr(&tok, tok->next);
            if (equal(tok, "..."))
                i = const_expr(&tok, tok->next);
            tok = skip(tok, "]");
            _designation(&tok, tok, dummy);
        } else {
            _initializer2(&tok, tok, dummy);
        }

        i++;
        max = MAX(max, i);
    }
    return max;
}

static void _array_initializer1(token_t **rest, token_t *tok, initializer_t *init)
{
    tok = skip(tok, "{");

    if (init->is_flexible) {
        int len = _count_array_init_elements(tok, init->ty);
        *init = *_new_initializer(array_of(init->ty->base, len), false);
    }

    bool first = true;

    if (init->is_flexible) {
        int len = _count_array_init_elements(tok, init->ty);
        *init = *_new_initializer(array_of(init->ty->base, len), false);
    }

    for (int i = 0; !_consume_end(rest, tok); i++) {
        if (!first)
            tok = skip(tok, ",");
        first = false;

        if (equal(tok, "[")) {
            int begin, end;
            _array_designator(&tok, tok, init->ty, &begin, &end);

            token_t *tok2;
            for (int j = begin; j <= end; j++)
                _designation(&tok2, tok, init->children[j]);
            tok = tok2;
            i = end;
            continue;
        }

        if (i < init->ty->array_len)
            _initializer2(&tok, tok, init->children[i]);
        else
            tok = _skip_excess_element(tok);
    }
}

static void _array_initializer2(token_t **rest, token_t *tok, initializer_t *init, int i)
{
    if (init->is_flexible) {
        int len = _count_array_init_elements(tok, init->ty);
        *init = *_new_initializer(array_of(init->ty->base, len), false);
    }

    for (; i < init->ty->array_len && !_is_end(tok); i++) {
        token_t *start = tok;
        if (i > 0)
            tok = skip(tok, ",");

        if (equal(tok, "[") || equal(tok, ".")) {
            *rest = start;
            return;
        }

        _initializer2(&tok, tok, init->children[i]);
    }
    *rest = tok;
}

static void _struct_initializer1(token_t **rest, token_t *tok, initializer_t *init)
{
    tok = skip(tok, "{");

    member_t *mem = init->ty->members;
    bool first = true;

    while (!_consume_end(rest, tok)) {
        if (!first)
            tok = skip(tok, ",");
        first = false;

        if (equal(tok, ".")) {
            mem = _struct_designator(&tok, tok, init->ty);
            _designation(&tok, tok, init->children[mem->idx]);
            mem = mem->next;
            continue;
        }

        if (mem) {
            _initializer2(&tok, tok, init->children[mem->idx]);
            mem = mem->next;
        } else {
            tok = _skip_excess_element(tok);
        }
    }
}

static void _struct_initializer2(token_t **rest, token_t *tok, initializer_t *init, member_t *mem)
{
    bool first = true;

    for (; mem && !_is_end(tok); mem = mem->next) {
        token_t *start = tok;

        if (!first)
            tok = skip(tok, ",");
        first = false;

        if (equal(tok, "[") || equal(tok, ".")) {
            *rest = start;
            return;
        }

        _initializer2(&tok, tok, init->children[mem->idx]);
    }
    *rest = tok;
}

static void _union_initializer(token_t **rest, token_t *tok, initializer_t *init)
{
    if (equal(tok, "{") && equal(tok->next, ".")) {
        member_t *mem = _struct_designator(&tok, tok->next, init->ty);
        init->mem = mem;
        _designation(&tok, tok, init->children[mem->idx]);
        *rest = skip(tok, "}");
        return;
    }

    init->mem = init->ty->members;

    if (equal(tok, "{")) {
        _initializer2(&tok, tok->next, init->children[0]);
        consume(&tok, tok, ",");
        *rest = skip(tok, "}");
    } else {
        _initializer2(rest, tok, init->children[0]);
    }
}

static void _initializer2(token_t **rest, token_t *tok, initializer_t *init)
{
    if (init->ty->kind == TYPE_ARRAY && tok->kind == TOKEN_STR) {
        _string_initializer(rest, tok, init);
        return;
    }

    if (init->ty->kind == TYPE_ARRAY) {
        if (equal(tok, "{"))
            _array_initializer1(rest, tok, init);
        else
            _array_initializer2(rest, tok, init, 0);
        return;
    }

    if (init->ty->kind == TYPE_STRUCT) {
        if (equal(tok, "{")) {
            _struct_initializer1(rest, tok, init);
            return;
        }

        node_t *expr = _assign(rest, tok);
        add_type(expr);
        if (expr->ty->kind == TYPE_STRUCT) {
            init->expr = expr;
            return;
        }

        _struct_initializer2(rest, tok, init, init->ty->members);
        return;
    }

    if (init->ty->kind == TYPE_UNION) {
        _union_initializer(rest, tok, init);
        return;
    }

    if (equal(tok, "{")) {
        _initializer2(&tok, tok->next, init);
        *rest = skip(tok, "}");
        return;
    }

    init->expr = _assign(rest, tok);
}

static type_t *_copy_struct_type(type_t *ty)
{
    ty = copy_type(ty);

    member_t head = {};
    member_t *cur = &head;
    for (member_t *mem = ty->members; mem; mem = mem->next) {
        member_t *m = calloc(1, sizeof(member_t));
        *m = *mem;
        cur = cur->next = m;
    }

    ty->members = head.next;
    return ty;
}

static initializer_t *_initializer(token_t **rest, token_t *tok, type_t *ty, type_t **new_ty)
{
    initializer_t *init = _new_initializer(ty, true);
    _initializer2(rest, tok, init);

    if ((ty->kind == TYPE_STRUCT || ty->kind == TYPE_UNION) && ty->is_flexible) {
        ty = _copy_struct_type(ty);

        member_t *mem = ty->members;
        while (mem->next)
            mem = mem->next;
        mem->ty = init->children[mem->idx]->ty;
        ty->size += mem->ty->size;

        *new_ty = ty;
        return init;
    }

    *new_ty = init->ty;
    return init;
}

static node_t *_init_desg_expr(init_desg_t *desg, token_t *tok)
{
    if (desg->var)
        return _new_var_node(desg->var, tok);

    if (desg->member) {
        node_t *node = _new_unary(NODE_MEMBER, _init_desg_expr(desg->next, tok), tok);
        node->member = desg->member;
        return node;
    }

    node_t *lhs = _init_desg_expr(desg->next, tok);
    node_t *rhs = _new_num(desg->idx, tok);
    return _new_unary(NODE_DEREF, _new_add(lhs, rhs, tok), tok);
}

static node_t *_create_lvar_init(initializer_t *init, type_t *ty, init_desg_t *desg, token_t *tok)
{
    if (ty->kind == TYPE_ARRAY) {
        node_t *node = _new_node(NODE_NULL_EXPR, tok);
        for (int i = 0; i < ty->array_len; i++) {
            init_desg_t desg2 = {desg, i};
            node_t *rhs = _create_lvar_init(init->children[i], ty->base, &desg2, tok);
            node = _new_binary(NODE_COMMA, node, rhs, tok);
        }
        return node;
    }

    if (ty->kind == TYPE_STRUCT && !init->expr) {
        node_t *node = _new_node(NODE_NULL_EXPR, tok);

        for (member_t *mem = ty->members; mem; mem = mem->next) {
            init_desg_t desg2 = {desg, 0, mem};
            node_t *rhs = _create_lvar_init(init->children[mem->idx], mem->ty, &desg2, tok);
            node = _new_binary(NODE_COMMA, node, rhs, tok);
        }
        return node;
    }

    if (ty->kind == TYPE_UNION) {
        member_t *mem = init->mem ? init->mem : ty->members;
        init_desg_t desg2 = {desg, 0, mem};
        return _create_lvar_init(init->children[mem->idx], mem->ty, &desg2, tok);
    }

    if (!init->expr)
        return _new_node(NODE_NULL_EXPR, tok);

    node_t *lhs = _init_desg_expr(desg, tok);
    return _new_binary(NODE_ASSIGN, lhs, init->expr, tok);
}

static node_t *_lvar_initializer(token_t **rest, token_t *tok, obj_t *var)
{
    initializer_t *init = _initializer(rest, tok, var->ty, &var->ty);
    init_desg_t desg = {NULL, 0, NULL, var};

    node_t *lhs = _new_node(NODE_MEMZERO, tok);
    lhs->var = var;

    node_t *rhs = _create_lvar_init(init, var->ty, &desg, tok);
    return _new_binary(NODE_COMMA, lhs, rhs, tok);
}

static uint64_t _read_buf(char *buf, int size)
{
    uint64_t value = 0;
    for (int i = 0; i < size; i++)
        value |= (uint64_t) (unsigned char) buf[i] << (8 * i);
    return value;
}

static void _write_buf(char *buf, uint64_t value, int size)
{
    if (size != 1 && size != 2 && size != 4 && size != 8)
        UNREACHABLE();
    for (int i = 0; i < size; i++)
        buf[i] = (unsigned char) (value >> (8 * i));
}

static relocation_t *_write_initializer_value(
    relocation_t *cur, char *buf, int offset, int width, uint64_t value, char **label)
{
    if (label == NULL) {
        _write_buf(buf + offset, value, width);
        if (value == 0u || (width != 4 && width != 8))
            return cur;
    }

    relocation_t *rel = calloc(1, sizeof(*rel));
    if (!rel)
        error("out of memory writing ORBIT initializer");
    rel->offset = offset;
    rel->width = width;
    rel->label = label;
    rel->addend = value;
    cur->next = rel;
    return rel;
}

static relocation_t *_write_gvar_data(
    relocation_t *cur, initializer_t *init, type_t *ty, char *buf, int offset)
{
    if (ty->kind == TYPE_ARRAY) {
        int sz = ty->base->size;
        for (int i = 0; i < ty->array_len; i++)
            cur = _write_gvar_data(cur, init->children[i], ty->base, buf, offset + sz * i);
        return cur;
    }

    if (ty->kind == TYPE_STRUCT) {
        for (member_t *mem = ty->members; mem; mem = mem->next) {
            if (mem->is_bitfield) {
                node_t *expr = init->children[mem->idx]->expr;
                if (!expr)
                    break;

                char *loc = buf + offset + mem->offset;
                uint64_t oldval = _read_buf(loc, mem->ty->size);
                uint64_t newval = _eval(expr);
                uint64_t mask = (1L << mem->bit_width) - 1;
                uint64_t combined = oldval | ((newval & mask) << mem->bit_offset);
                _write_buf(loc, combined, mem->ty->size);
            } else {
                cur = _write_gvar_data(
                    cur, init->children[mem->idx], mem->ty, buf, offset + mem->offset);
            }
        }
        return cur;
    }

    if (ty->kind == TYPE_UNION) {
        if (!init->mem)
            return cur;
        return _write_gvar_data(cur, init->children[init->mem->idx], init->mem->ty, buf, offset);
    }

    if (!init->expr)
        return cur;

    if (ty->kind == TYPE_FLOAT) {
        float number = _eval_double(init->expr);
        uint32_t bits;
        memcpy(&bits, &number, sizeof(bits));
        return _write_initializer_value(cur, buf, offset, ty->size, bits, NULL);
    }

    if (ty->kind == TYPE_DOUBLE) {
        double number = _eval_double(init->expr);
        uint64_t bits;
        memcpy(&bits, &number, sizeof(bits));
        return _write_initializer_value(cur, buf, offset, ty->size, bits, NULL);
    }

    char **label = NULL;
    uint64_t val = _eval2(init->expr, &label);

    return _write_initializer_value(cur, buf, offset, ty->size, val, label);
}

static void _gvar_initializer(token_t **rest, token_t *tok, obj_t *var)
{
    initializer_t *init = _initializer(rest, tok, var->ty, &var->ty);

    relocation_t head = {};
    char *buf = calloc(1, var->ty->size);
    _write_gvar_data(&head, init, var->ty, buf, 0);
    var->init_data = buf;
    var->rel = head.next;
}

static bool _is_typename(token_t *tok)
{
    static hash_map_t map;

    if (map.capacity == 0) {
        static char *kw[] = {
            "void",     "_Bool",    "char",       "short",         "int",       "long",
            "struct",   "union",    "typedef",    "enum",          "static",    "extern",
            "_Alignas", "signed",   "unsigned",   "const",         "volatile",  "auto",
            "register", "restrict", "__restrict", "__restrict__",  "_Noreturn", "float",
            "double",   "typeof",   "inline",     "_Thread_local", "__thread",  "_Atomic",
        };

        for (int i = 0; i < sizeof(kw) / sizeof(*kw); i++)
            hashmap_put(&map, kw[i], (void *) 1);
    }

    return hashmap_get2(&map, tok->loc, tok->len) || _find_typedef(tok);
}

static node_t *_asm_stmt(token_t **rest, token_t *tok)
{
    node_t *node = _new_node(NODE_ASM, tok);
    tok = tok->next;

    while (equal(tok, "volatile") || equal(tok, "inline"))
        tok = tok->next;

    tok = skip(tok, "(");
    if (tok->kind != TOKEN_STR || tok->ty->base->kind != TYPE_CHAR)
        error_tok(tok, "expected string literal");
    if (strlen(tok->str) + 1 != (size_t) tok->ty->array_len)
        error_tok(tok, "inline assembly contains a zero byte");
    node->asm_str = tok->str;
    tok = tok->next;
    if (equal(tok, ":"))
        error_tok(tok, "extended inline assembly operands are unsupported");
    *rest = skip(skip(tok, ")"), ";");
    return node;
}

static node_t *_stmt(token_t **rest, token_t *tok)
{
    if (equal(tok, "return")) {
        node_t *node = _new_node(NODE_RETURN, tok);
        if (consume(rest, tok->next, ";"))
            return node;

        node_t *exp = _expr(&tok, tok->next);
        *rest = skip(tok, ";");

        add_type(exp);
        type_t *ty = _current_fn->ty->return_ty;
        if (ty->kind != TYPE_STRUCT && ty->kind != TYPE_UNION)
            exp = new_cast(exp, _current_fn->ty->return_ty);

        node->lhs = exp;
        return node;
    }

    if (equal(tok, "if")) {
        node_t *node = _new_node(NODE_IF, tok);
        tok = skip(tok->next, "(");
        node->cond = _expr(&tok, tok);
        tok = skip(tok, ")");
        node->then = _stmt(&tok, tok);
        if (equal(tok, "else"))
            node->els = _stmt(&tok, tok->next);
        *rest = tok;
        return node;
    }

    if (equal(tok, "switch")) {
        node_t *node = _new_node(NODE_SWITCH, tok);
        tok = skip(tok->next, "(");
        node->cond = _expr(&tok, tok);
        tok = skip(tok, ")");

        node_t *sw = _current_switch;
        _current_switch = node;

        char *brk = _brk_label;
        _brk_label = node->brk_label = _new_unique_name();

        node->then = _stmt(rest, tok);

        _current_switch = sw;
        _brk_label = brk;
        return node;
    }

    if (equal(tok, "case")) {
        if (!_current_switch)
            error_tok(tok, "stray case");

        node_t *node = _new_node(NODE_CASE, tok);
        int begin = const_expr(&tok, tok->next);
        int end;

        if (equal(tok, "...")) {
            end = const_expr(&tok, tok->next);
            if (end < begin)
                error_tok(tok, "empty case range specified");
        } else {
            end = begin;
        }

        tok = skip(tok, ":");
        node->label = _new_unique_name();
        node->lhs = _stmt(rest, tok);
        node->begin = begin;
        node->end = end;
        node->case_next = _current_switch->case_next;
        _current_switch->case_next = node;
        return node;
    }

    if (equal(tok, "default")) {
        if (!_current_switch)
            error_tok(tok, "stray default");

        node_t *node = _new_node(NODE_CASE, tok);
        tok = skip(tok->next, ":");
        node->label = _new_unique_name();
        node->lhs = _stmt(rest, tok);
        _current_switch->default_case = node;
        return node;
    }

    if (equal(tok, "for")) {
        node_t *node = _new_node(NODE_FOR, tok);
        tok = skip(tok->next, "(");

        _enter_scope();

        char *brk = _brk_label;
        char *cont = _cont_label;
        _brk_label = node->brk_label = _new_unique_name();
        _cont_label = node->cont_label = _new_unique_name();

        if (_is_typename(tok)) {
            type_t *basety = _declspec(&tok, tok, NULL);
            node->init = _declaration(&tok, tok, basety, NULL);
        } else {
            node->init = _expr_stmt(&tok, tok);
        }

        if (!equal(tok, ";"))
            node->cond = _expr(&tok, tok);
        tok = skip(tok, ";");

        if (!equal(tok, ")"))
            node->inc = _expr(&tok, tok);
        tok = skip(tok, ")");

        node->then = _stmt(rest, tok);

        _leave_scope();
        _brk_label = brk;
        _cont_label = cont;
        return node;
    }

    if (equal(tok, "while")) {
        node_t *node = _new_node(NODE_FOR, tok);
        tok = skip(tok->next, "(");
        node->cond = _expr(&tok, tok);
        tok = skip(tok, ")");

        char *brk = _brk_label;
        char *cont = _cont_label;
        _brk_label = node->brk_label = _new_unique_name();
        _cont_label = node->cont_label = _new_unique_name();

        node->then = _stmt(rest, tok);

        _brk_label = brk;
        _cont_label = cont;
        return node;
    }

    if (equal(tok, "do")) {
        node_t *node = _new_node(NODE_DO, tok);

        char *brk = _brk_label;
        char *cont = _cont_label;
        _brk_label = node->brk_label = _new_unique_name();
        _cont_label = node->cont_label = _new_unique_name();

        node->then = _stmt(&tok, tok->next);

        _brk_label = brk;
        _cont_label = cont;

        tok = skip(tok, "while");
        tok = skip(tok, "(");
        node->cond = _expr(&tok, tok);
        tok = skip(tok, ")");
        *rest = skip(tok, ";");
        return node;
    }

    if (equal(tok, "asm") || equal(tok, "__asm") || equal(tok, "__asm__"))
        return _asm_stmt(rest, tok);

    if (equal(tok, "goto")) {
        if (equal(tok->next, "*")) {
            node_t *node = _new_node(NODE_GOTO_EXPR, tok);
            node->lhs = _expr(&tok, tok->next->next);
            *rest = skip(tok, ";");
            return node;
        }

        node_t *node = _new_node(NODE_GOTO, tok);
        node->label = _get_ident(tok->next);
        node->goto_next = _gotos;
        _gotos = node;
        *rest = skip(tok->next->next, ";");
        return node;
    }

    if (equal(tok, "break")) {
        if (!_brk_label)
            error_tok(tok, "stray break");
        node_t *node = _new_node(NODE_GOTO, tok);
        node->unique_label = _brk_label;
        *rest = skip(tok->next, ";");
        return node;
    }

    if (equal(tok, "continue")) {
        if (!_cont_label)
            error_tok(tok, "stray continue");
        node_t *node = _new_node(NODE_GOTO, tok);
        node->unique_label = _cont_label;
        *rest = skip(tok->next, ";");
        return node;
    }

    if (tok->kind == TOKEN_IDENT && equal(tok->next, ":")) {
        node_t *node = _new_node(NODE_LABEL, tok);
        node->label = strndup(tok->loc, tok->len);
        node->unique_label = _new_unique_name();
        node->lhs = _stmt(rest, tok->next->next);
        node->goto_next = _labels;
        _labels = node;
        return node;
    }

    if (equal(tok, "{"))
        return _compound_stmt(rest, tok->next);

    return _expr_stmt(rest, tok);
}

static node_t *_compound_stmt(token_t **rest, token_t *tok)
{
    node_t *node = _new_node(NODE_BLOCK, tok);
    node_t head = {};
    node_t *cur = &head;

    _enter_scope();

    while (!equal(tok, "}")) {
        if (_is_typename(tok) && !equal(tok->next, ":")) {
            var_attr_t attr = {};
            type_t *basety = _declspec(&tok, tok, &attr);

            if (attr.is_typedef) {
                tok = _parse_typedef(tok, basety);
                continue;
            }

            if (_is_function(tok)) {
                tok = _function(tok, basety, &attr);
                continue;
            }

            if (attr.is_extern) {
                tok = _global_variable(tok, basety, &attr);
                continue;
            }

            cur = cur->next = _declaration(&tok, tok, basety, &attr);
        } else {
            cur = cur->next = _stmt(&tok, tok);
        }
        add_type(cur);
    }

    _leave_scope();

    node->body = head.next;
    *rest = tok->next;
    return node;
}

static node_t *_expr_stmt(token_t **rest, token_t *tok)
{
    if (equal(tok, ";")) {
        *rest = tok->next;
        return _new_node(NODE_BLOCK, tok);
    }

    node_t *node = _new_node(NODE_EXPR_STMT, tok);
    node->lhs = _expr(&tok, tok);
    *rest = skip(tok, ";");
    return node;
}

static node_t *_expr(token_t **rest, token_t *tok)
{
    node_t *node = _assign(&tok, tok);

    if (equal(tok, ","))
        return _new_binary(NODE_COMMA, node, _expr(rest, tok->next), tok);

    *rest = tok;
    return node;
}

static int64_t _eval(node_t *node)
{
    return _eval2(node, NULL);
}

static int64_t _eval2(node_t *node, char ***label)
{
    add_type(node);

    if (is_flonum(node->ty))
        return _eval_double(node);

    switch (node->kind) {
    case NODE_ADD:
        return _eval2(node->lhs, label) + _eval(node->rhs);
    case NODE_SUB:
        return _eval2(node->lhs, label) - _eval(node->rhs);
    case NODE_MUL:
        return _eval(node->lhs) * _eval(node->rhs);
    case NODE_DIV:
        if (node->ty->is_unsigned)
            return (uint64_t) _eval(node->lhs) / _eval(node->rhs);
        return _eval(node->lhs) / _eval(node->rhs);
    case NODE_NEG:
        return -_eval(node->lhs);
    case NODE_MOD:
        if (node->ty->is_unsigned)
            return (uint64_t) _eval(node->lhs) % _eval(node->rhs);
        return _eval(node->lhs) % _eval(node->rhs);
    case NODE_BITAND:
        return _eval(node->lhs) & _eval(node->rhs);
    case NODE_BITOR:
        return _eval(node->lhs) | _eval(node->rhs);
    case NODE_BITXOR:
        return _eval(node->lhs) ^ _eval(node->rhs);
    case NODE_SHL:
        return _eval(node->lhs) << _eval(node->rhs);
    case NODE_SHR:
        if (node->ty->is_unsigned && node->ty->size == 8)
            return (uint64_t) _eval(node->lhs) >> _eval(node->rhs);
        return _eval(node->lhs) >> _eval(node->rhs);
    case NODE_EQ:
        return _eval(node->lhs) == _eval(node->rhs);
    case NODE_NE:
        return _eval(node->lhs) != _eval(node->rhs);
    case NODE_LT:
        if (node->lhs->ty->is_unsigned)
            return (uint64_t) _eval(node->lhs) < _eval(node->rhs);
        return _eval(node->lhs) < _eval(node->rhs);
    case NODE_LE:
        if (node->lhs->ty->is_unsigned)
            return (uint64_t) _eval(node->lhs) <= _eval(node->rhs);
        return _eval(node->lhs) <= _eval(node->rhs);
    case NODE_COND:
        return _eval(node->cond) ? _eval2(node->then, label) : _eval2(node->els, label);
    case NODE_COMMA:
        return _eval2(node->rhs, label);
    case NODE_NOT:
        return !_eval(node->lhs);
    case NODE_BITNOT:
        return ~_eval(node->lhs);
    case NODE_LOGAND:
        return _eval(node->lhs) && _eval(node->rhs);
    case NODE_LOGOR:
        return _eval(node->lhs) || _eval(node->rhs);
    case NODE_CAST: {
        int64_t val = _eval2(node->lhs, label);
        if (is_integer(node->ty)) {
            switch (node->ty->size) {
            case 1:
                return node->ty->is_unsigned ? (uint8_t) val : (int8_t) val;
            case 2:
                return node->ty->is_unsigned ? (uint16_t) val : (int16_t) val;
            case 4:
                return node->ty->is_unsigned ? (uint32_t) val : (int32_t) val;
            }
        }
        return val;
    }
    case NODE_ADDR:
        return _eval_rval(node->lhs, label);
    case NODE_LABEL_VAL:
        *label = &node->unique_label;
        return 0;
    case NODE_MEMBER:
        if (!label)
            error_tok(node->tok, "not a compile-time constant");
        if (node->ty->kind != TYPE_ARRAY)
            error_tok(node->tok, "invalid initializer");
        return _eval_rval(node->lhs, label) + node->member->offset;
    case NODE_VAR:
        if (!label)
            error_tok(node->tok, "not a compile-time constant");
        if (node->var->ty->kind != TYPE_ARRAY && node->var->ty->kind != TYPE_FUNC)
            error_tok(node->tok, "invalid initializer");
        *label = &node->var->name;
        return 0;
    case NODE_NUM:
        return node->val;
    }

    error_tok(node->tok, "not a compile-time constant");
}

static int64_t _eval_rval(node_t *node, char ***label)
{
    switch (node->kind) {
    case NODE_VAR:
        if (node->var->is_local)
            error_tok(node->tok, "not a compile-time constant");
        *label = &node->var->name;
        return 0;
    case NODE_DEREF:
        return _eval2(node->lhs, label);
    case NODE_MEMBER:
        return _eval_rval(node->lhs, label) + node->member->offset;
    }

    error_tok(node->tok, "invalid initializer");
}

static bool _is_const_expr(node_t *node)
{
    add_type(node);

    switch (node->kind) {
    case NODE_ADD:
    case NODE_SUB:
    case NODE_MUL:
    case NODE_DIV:
    case NODE_MOD:
    case NODE_BITAND:
    case NODE_BITOR:
    case NODE_BITXOR:
    case NODE_SHL:
    case NODE_SHR:
    case NODE_EQ:
    case NODE_NE:
    case NODE_LT:
    case NODE_LE:
    case NODE_LOGAND:
    case NODE_LOGOR:
        return _is_const_expr(node->lhs) && _is_const_expr(node->rhs);
    case NODE_COND:
        if (!_is_const_expr(node->cond))
            return false;
        return _is_const_expr(_eval(node->cond) ? node->then : node->els);
    case NODE_COMMA:
        return _is_const_expr(node->rhs);
    case NODE_NEG:
    case NODE_NOT:
    case NODE_BITNOT:
    case NODE_CAST:
        return _is_const_expr(node->lhs);
    case NODE_NUM:
        return true;
    }

    return false;
}

int64_t const_expr(token_t **rest, token_t *tok)
{
    node_t *node = _conditional(rest, tok);
    return _eval(node);
}

static double _eval_double(node_t *node)
{
    add_type(node);

    if (is_integer(node->ty)) {
        if (node->ty->is_unsigned)
            return (unsigned long) _eval(node);
        return _eval(node);
    }

    switch (node->kind) {
    case NODE_ADD:
        return _eval_double(node->lhs) + _eval_double(node->rhs);
    case NODE_SUB:
        return _eval_double(node->lhs) - _eval_double(node->rhs);
    case NODE_MUL:
        return _eval_double(node->lhs) * _eval_double(node->rhs);
    case NODE_DIV:
        return _eval_double(node->lhs) / _eval_double(node->rhs);
    case NODE_NEG:
        return -_eval_double(node->lhs);
    case NODE_COND:
        return _eval_double(node->cond) ? _eval_double(node->then) : _eval_double(node->els);
    case NODE_COMMA:
        return _eval_double(node->rhs);
    case NODE_CAST:
        if (is_flonum(node->lhs->ty))
            return _eval_double(node->lhs);
        return _eval(node->lhs);
    case NODE_NUM:
        return node->fval;
    }

    error_tok(node->tok, "not a compile-time constant");
}

static node_t *_to_assign(node_t *binary)
{
    add_type(binary->lhs);
    add_type(binary->rhs);
    token_t *tok = binary->tok;

    if (binary->lhs->kind == NODE_MEMBER) {
        obj_t *var = _new_lvar("", pointer_to(binary->lhs->lhs->ty));

        node_t *expr1 = _new_binary(
            NODE_ASSIGN, _new_var_node(var, tok), _new_unary(NODE_ADDR, binary->lhs->lhs, tok), tok);

        node_t *expr2
            = _new_unary(NODE_MEMBER, _new_unary(NODE_DEREF, _new_var_node(var, tok), tok), tok);
        expr2->member = binary->lhs->member;

        node_t *expr3
            = _new_unary(NODE_MEMBER, _new_unary(NODE_DEREF, _new_var_node(var, tok), tok), tok);
        expr3->member = binary->lhs->member;

        node_t *expr4 = _new_binary(
            NODE_ASSIGN, expr2, _new_binary(binary->kind, expr3, binary->rhs, tok), tok);

        return _new_binary(NODE_COMMA, expr1, expr4, tok);
    }

    if (binary->lhs->ty->is_atomic) {
        node_t head = {};
        node_t *cur = &head;

        obj_t *addr = _new_lvar("", pointer_to(binary->lhs->ty));
        obj_t *val = _new_lvar("", binary->rhs->ty);
        obj_t *old = _new_lvar("", binary->lhs->ty);
        obj_t *new = _new_lvar("", binary->lhs->ty);

        cur = cur->next = _new_unary(
            NODE_EXPR_STMT,
            _new_binary(
                NODE_ASSIGN, _new_var_node(addr, tok), _new_unary(NODE_ADDR, binary->lhs, tok), tok),
            tok);

        cur = cur->next = _new_unary(
            NODE_EXPR_STMT,
            _new_binary(NODE_ASSIGN, _new_var_node(val, tok), binary->rhs, tok),
            tok);

        cur = cur->next = _new_unary(
            NODE_EXPR_STMT,
            _new_binary(
                NODE_ASSIGN,
                _new_var_node(old, tok),
                _new_unary(NODE_DEREF, _new_var_node(addr, tok), tok),
                tok),
            tok);

        node_t *loop = _new_node(NODE_DO, tok);
        loop->brk_label = _new_unique_name();
        loop->cont_label = _new_unique_name();

        node_t *body = _new_binary(
            NODE_ASSIGN,
            _new_var_node(new, tok),
            _new_binary(binary->kind, _new_var_node(old, tok), _new_var_node(val, tok), tok),
            tok);

        loop->then = _new_node(NODE_BLOCK, tok);
        loop->then->body = _new_unary(NODE_EXPR_STMT, body, tok);

        node_t *cas = _new_node(NODE_CAS, tok);
        cas->cas_addr = _new_var_node(addr, tok);
        cas->cas_old = _new_unary(NODE_ADDR, _new_var_node(old, tok), tok);
        cas->cas_new = _new_var_node(new, tok);
        loop->cond = _new_unary(NODE_NOT, cas, tok);

        cur = cur->next = loop;
        cur = cur->next = _new_unary(NODE_EXPR_STMT, _new_var_node(new, tok), tok);

        node_t *node = _new_node(NODE_STMT_EXPR, tok);
        node->body = head.next;
        return node;
    }

    if (binary->lhs->kind == NODE_VAR && binary->lhs->var->is_local)
        return _new_binary(NODE_ASSIGN, binary->lhs, binary, tok);

    obj_t *var = _new_lvar("", pointer_to(binary->lhs->ty));

    node_t *expr1 = _new_binary(
        NODE_ASSIGN, _new_var_node(var, tok), _new_unary(NODE_ADDR, binary->lhs, tok), tok);

    node_t *expr2 = _new_binary(
        NODE_ASSIGN,
        _new_unary(NODE_DEREF, _new_var_node(var, tok), tok),
        _new_binary(
            binary->kind, _new_unary(NODE_DEREF, _new_var_node(var, tok), tok), binary->rhs, tok),
        tok);

    return _new_binary(NODE_COMMA, expr1, expr2, tok);
}

static node_t *_assign(token_t **rest, token_t *tok)
{
    node_t *node = _conditional(&tok, tok);

    if (equal(tok, "="))
        return _new_binary(NODE_ASSIGN, node, _assign(rest, tok->next), tok);

    if (equal(tok, "+="))
        return _to_assign(_new_add(node, _assign(rest, tok->next), tok));

    if (equal(tok, "-="))
        return _to_assign(_new_sub(node, _assign(rest, tok->next), tok));

    if (equal(tok, "*="))
        return _to_assign(_new_binary(NODE_MUL, node, _assign(rest, tok->next), tok));

    if (equal(tok, "/="))
        return _to_assign(_new_binary(NODE_DIV, node, _assign(rest, tok->next), tok));

    if (equal(tok, "%="))
        return _to_assign(_new_binary(NODE_MOD, node, _assign(rest, tok->next), tok));

    if (equal(tok, "&="))
        return _to_assign(_new_binary(NODE_BITAND, node, _assign(rest, tok->next), tok));

    if (equal(tok, "|="))
        return _to_assign(_new_binary(NODE_BITOR, node, _assign(rest, tok->next), tok));

    if (equal(tok, "^="))
        return _to_assign(_new_binary(NODE_BITXOR, node, _assign(rest, tok->next), tok));

    if (equal(tok, "<<="))
        return _to_assign(_new_binary(NODE_SHL, node, _assign(rest, tok->next), tok));

    if (equal(tok, ">>="))
        return _to_assign(_new_binary(NODE_SHR, node, _assign(rest, tok->next), tok));

    *rest = tok;
    return node;
}

static node_t *_conditional(token_t **rest, token_t *tok)
{
    node_t *cond = _logor(&tok, tok);

    if (!equal(tok, "?")) {
        *rest = tok;
        return cond;
    }

    if (equal(tok->next, ":")) {
        add_type(cond);
        obj_t *var = _new_lvar("", cond->ty);
        node_t *lhs = _new_binary(NODE_ASSIGN, _new_var_node(var, tok), cond, tok);
        node_t *rhs = _new_node(NODE_COND, tok);
        rhs->cond = _new_var_node(var, tok);
        rhs->then = _new_var_node(var, tok);
        rhs->els = _conditional(rest, tok->next->next);
        return _new_binary(NODE_COMMA, lhs, rhs, tok);
    }

    node_t *node = _new_node(NODE_COND, tok);
    node->cond = cond;
    node->then = _expr(&tok, tok->next);
    tok = skip(tok, ":");
    node->els = _conditional(rest, tok);
    return node;
}

static node_t *_logor(token_t **rest, token_t *tok)
{
    node_t *node = _logand(&tok, tok);
    while (equal(tok, "||")) {
        token_t *start = tok;
        node = _new_binary(NODE_LOGOR, node, _logand(&tok, tok->next), start);
    }
    *rest = tok;
    return node;
}

static node_t *_logand(token_t **rest, token_t *tok)
{
    node_t *node = _bitor(&tok, tok);
    while (equal(tok, "&&")) {
        token_t *start = tok;
        node = _new_binary(NODE_LOGAND, node, _bitor(&tok, tok->next), start);
    }
    *rest = tok;
    return node;
}

static node_t *_bitor(token_t **rest, token_t *tok)
{
    node_t *node = _bitxor(&tok, tok);
    while (equal(tok, "|")) {
        token_t *start = tok;
        node = _new_binary(NODE_BITOR, node, _bitxor(&tok, tok->next), start);
    }
    *rest = tok;
    return node;
}

static node_t *_bitxor(token_t **rest, token_t *tok)
{
    node_t *node = _bitand(&tok, tok);
    while (equal(tok, "^")) {
        token_t *start = tok;
        node = _new_binary(NODE_BITXOR, node, _bitand(&tok, tok->next), start);
    }
    *rest = tok;
    return node;
}

static node_t *_bitand(token_t **rest, token_t *tok)
{
    node_t *node = _equality(&tok, tok);
    while (equal(tok, "&")) {
        token_t *start = tok;
        node = _new_binary(NODE_BITAND, node, _equality(&tok, tok->next), start);
    }
    *rest = tok;
    return node;
}

static node_t *_equality(token_t **rest, token_t *tok)
{
    node_t *node = _relational(&tok, tok);

    for (;;) {
        token_t *start = tok;

        if (equal(tok, "==")) {
            node = _new_binary(NODE_EQ, node, _relational(&tok, tok->next), start);
            continue;
        }

        if (equal(tok, "!=")) {
            node = _new_binary(NODE_NE, node, _relational(&tok, tok->next), start);
            continue;
        }

        *rest = tok;
        return node;
    }
}

static node_t *_relational(token_t **rest, token_t *tok)
{
    node_t *node = _shift(&tok, tok);

    for (;;) {
        token_t *start = tok;

        if (equal(tok, "<")) {
            node = _new_binary(NODE_LT, node, _shift(&tok, tok->next), start);
            continue;
        }

        if (equal(tok, "<=")) {
            node = _new_binary(NODE_LE, node, _shift(&tok, tok->next), start);
            continue;
        }

        if (equal(tok, ">")) {
            node = _new_binary(NODE_LT, _shift(&tok, tok->next), node, start);
            continue;
        }

        if (equal(tok, ">=")) {
            node = _new_binary(NODE_LE, _shift(&tok, tok->next), node, start);
            continue;
        }

        *rest = tok;
        return node;
    }
}

static node_t *_shift(token_t **rest, token_t *tok)
{
    node_t *node = _add(&tok, tok);

    for (;;) {
        token_t *start = tok;

        if (equal(tok, "<<")) {
            node = _new_binary(NODE_SHL, node, _add(&tok, tok->next), start);
            continue;
        }

        if (equal(tok, ">>")) {
            node = _new_binary(NODE_SHR, node, _add(&tok, tok->next), start);
            continue;
        }

        *rest = tok;
        return node;
    }
}

static node_t *_new_add(node_t *lhs, node_t *rhs, token_t *tok)
{
    add_type(lhs);
    add_type(rhs);

    if (is_numeric(lhs->ty) && is_numeric(rhs->ty))
        return _new_binary(NODE_ADD, lhs, rhs, tok);

    if (lhs->ty->base && rhs->ty->base)
        error_tok(tok, "invalid operands");

    if (!lhs->ty->base && rhs->ty->base) {
        node_t *tmp = lhs;
        lhs = rhs;
        rhs = tmp;
    }

    if (lhs->ty->base->kind == TYPE_VLA) {
        rhs = _new_binary(NODE_MUL, rhs, _new_var_node(lhs->ty->base->vla_size, tok), tok);
        return _new_binary(NODE_ADD, lhs, rhs, tok);
    }

    rhs = _new_binary(NODE_MUL, rhs, _new_long(lhs->ty->base->size, tok), tok);
    return _new_binary(NODE_ADD, lhs, rhs, tok);
}

static node_t *_new_sub(node_t *lhs, node_t *rhs, token_t *tok)
{
    add_type(lhs);
    add_type(rhs);

    if (is_numeric(lhs->ty) && is_numeric(rhs->ty))
        return _new_binary(NODE_SUB, lhs, rhs, tok);

    if (lhs->ty->base->kind == TYPE_VLA) {
        rhs = _new_binary(NODE_MUL, rhs, _new_var_node(lhs->ty->base->vla_size, tok), tok);
        add_type(rhs);
        node_t *node = _new_binary(NODE_SUB, lhs, rhs, tok);
        node->ty = lhs->ty;
        return node;
    }

    if (lhs->ty->base && is_integer(rhs->ty)) {
        rhs = _new_binary(NODE_MUL, rhs, _new_long(lhs->ty->base->size, tok), tok);
        add_type(rhs);
        node_t *node = _new_binary(NODE_SUB, lhs, rhs, tok);
        node->ty = lhs->ty;
        return node;
    }

    if (lhs->ty->base && rhs->ty->base) {
        node_t *node = _new_binary(NODE_SUB, new_cast(lhs, ty_long), new_cast(rhs, ty_long), tok);
        return _new_binary(NODE_DIV, node, _new_num(lhs->ty->base->size, tok), tok);
    }

    error_tok(tok, "invalid operands");
}

static node_t *_add(token_t **rest, token_t *tok)
{
    node_t *node = _mul(&tok, tok);

    for (;;) {
        token_t *start = tok;

        if (equal(tok, "+")) {
            node = _new_add(node, _mul(&tok, tok->next), start);
            continue;
        }

        if (equal(tok, "-")) {
            node = _new_sub(node, _mul(&tok, tok->next), start);
            continue;
        }

        *rest = tok;
        return node;
    }
}

static node_t *_mul(token_t **rest, token_t *tok)
{
    node_t *node = _cast(&tok, tok);

    for (;;) {
        token_t *start = tok;

        if (equal(tok, "*")) {
            node = _new_binary(NODE_MUL, node, _cast(&tok, tok->next), start);
            continue;
        }

        if (equal(tok, "/")) {
            node = _new_binary(NODE_DIV, node, _cast(&tok, tok->next), start);
            continue;
        }

        if (equal(tok, "%")) {
            node = _new_binary(NODE_MOD, node, _cast(&tok, tok->next), start);
            continue;
        }

        *rest = tok;
        return node;
    }
}

static node_t *_cast(token_t **rest, token_t *tok)
{
    if (equal(tok, "(") && _is_typename(tok->next)) {
        token_t *start = tok;
        type_t *ty = _typename(&tok, tok->next);
        tok = skip(tok, ")");

        if (equal(tok, "{"))
            return _unary(rest, start);

        node_t *node = new_cast(_cast(rest, tok), ty);
        node->tok = start;
        return node;
    }

    return _unary(rest, tok);
}

static node_t *_unary(token_t **rest, token_t *tok)
{
    if (equal(tok, "+")) {
        node_t *node = _cast(rest, tok->next);
        add_type(node);
        if (is_integer(node->ty) && node->ty->size < ty_int->size)
            return new_cast(node, ty_int);
        return node;
    }

    if (equal(tok, "-"))
        return _new_unary(NODE_NEG, _cast(rest, tok->next), tok);

    if (equal(tok, "&")) {
        node_t *lhs = _cast(rest, tok->next);
        add_type(lhs);
        if (lhs->kind == NODE_MEMBER && lhs->member->is_bitfield)
            error_tok(tok, "cannot take address of bitfield");
        return _new_unary(NODE_ADDR, lhs, tok);
    }

    if (equal(tok, "*")) {
        node_t *node = _cast(rest, tok->next);
        add_type(node);
        if (node->ty->kind == TYPE_FUNC)
            return node;
        return _new_unary(NODE_DEREF, node, tok);
    }

    if (equal(tok, "!"))
        return _new_unary(NODE_NOT, _cast(rest, tok->next), tok);

    if (equal(tok, "~"))
        return _new_unary(NODE_BITNOT, _cast(rest, tok->next), tok);

    if (equal(tok, "++"))
        return _to_assign(_new_add(_unary(rest, tok->next), _new_num(1, tok), tok));

    if (equal(tok, "--"))
        return _to_assign(_new_sub(_unary(rest, tok->next), _new_num(1, tok), tok));

    if (equal(tok, "&&")) {
        node_t *node = _new_node(NODE_LABEL_VAL, tok);
        node->label = _get_ident(tok->next);
        node->goto_next = _gotos;
        _gotos = node;
        *rest = tok->next->next;
        return node;
    }

    return _postfix(rest, tok);
}

static void _struct_members(token_t **rest, token_t *tok, type_t *ty)
{
    member_t head = {};
    member_t *cur = &head;
    int idx = 0;

    while (!equal(tok, "}")) {
        var_attr_t attr = {};
        type_t *basety = _declspec(&tok, tok, &attr);
        bool first = true;

        if ((basety->kind == TYPE_STRUCT || basety->kind == TYPE_UNION) && consume(&tok, tok, ";")) {
            member_t *mem = calloc(1, sizeof(member_t));
            mem->ty = basety;
            mem->idx = idx++;
            mem->align = attr.align ? attr.align : mem->ty->align;
            cur = cur->next = mem;
            continue;
        }

        while (!consume(&tok, tok, ";")) {
            if (!first)
                tok = skip(tok, ",");
            first = false;

            member_t *mem = calloc(1, sizeof(member_t));
            mem->ty = _declarator(&tok, tok, basety);
            mem->name = mem->ty->name;
            mem->idx = idx++;
            mem->align = attr.align ? attr.align : mem->ty->align;

            if (consume(&tok, tok, ":")) {
                mem->is_bitfield = true;
                mem->bit_width = const_expr(&tok, tok);
            }

            cur = cur->next = mem;
        }
    }

    if (cur != &head && cur->ty->kind == TYPE_ARRAY && cur->ty->array_len < 0) {
        cur->ty = array_of(cur->ty->base, 0);
        ty->is_flexible = true;
    }

    *rest = tok->next;
    ty->members = head.next;
}

static token_t *_decl_attribute_list(token_t *tok, var_attr_t *attr)
{
    while (consume(&tok, tok, "__attribute__")) {
        tok = skip(tok, "(");
        tok = skip(tok, "(");

        bool first = true;

        while (!consume(&tok, tok, ")")) {
            if (!first)
                tok = skip(tok, ",");
            first = false;

            if (consume(&tok, tok, "constructor")) {
                if (attr)
                    attr->is_constructor = true;
                continue;
            }

            if (tok->kind != TOKEN_IDENT && tok->kind != TOKEN_KEYWORD)
                error_tok(tok, "expected attribute");

            tok = tok->next;

            if (equal(tok, "(")) {
                int depth = 0;
                do {
                    if (equal(tok, "("))
                        depth++;
                    else if (equal(tok, ")"))
                        depth--;
                    tok = tok->next;
                } while (depth > 0);
            }
        }

        tok = skip(tok, ")");
    }

    return tok;
}

static token_t *_attribute_list(token_t *tok, type_t *ty)
{
    while (consume(&tok, tok, "__attribute__")) {
        tok = skip(tok, "(");
        tok = skip(tok, "(");

        bool first = true;

        while (!consume(&tok, tok, ")")) {
            if (!first)
                tok = skip(tok, ",");
            first = false;

            if (consume(&tok, tok, "packed")) {
                ty->is_packed = true;
                continue;
            }

            if (consume(&tok, tok, "aligned")) {
                tok = skip(tok, "(");
                ty->align = const_expr(&tok, tok);
                tok = skip(tok, ")");
                continue;
            }

            error_tok(tok, "unknown attribute");
        }

        tok = skip(tok, ")");
    }

    return tok;
}

static type_t *_struct_union_decl(token_t **rest, token_t *tok)
{
    type_t *ty = struct_type();
    tok = _attribute_list(tok, ty);

    token_t *tag = NULL;
    if (tok->kind == TOKEN_IDENT) {
        tag = tok;
        tok = tok->next;
    }

    if (tag && !equal(tok, "{")) {
        *rest = tok;

        type_t *ty2 = _find_tag(tag);
        if (ty2)
            return ty2;

        ty->size = -1;
        _push_tag_scope(tag, ty);
        return ty;
    }

    tok = skip(tok, "{");

    _struct_members(&tok, tok, ty);
    *rest = _attribute_list(tok, ty);

    if (tag) {
        type_t *ty2 = hashmap_get2(&_scope->tags, tag->loc, tag->len);
        if (ty2) {
            *ty2 = *ty;
            return ty2;
        }

        _push_tag_scope(tag, ty);
    }

    return ty;
}

static type_t *_struct_decl(token_t **rest, token_t *tok)
{
    type_t *ty = _struct_union_decl(rest, tok);
    ty->kind = TYPE_STRUCT;

    if (ty->size < 0)
        return ty;

    int bits = 0;

    for (member_t *mem = ty->members; mem; mem = mem->next) {
        if (mem->is_bitfield && mem->bit_width == 0) {
            bits = align_to(bits, mem->ty->size * 8);
        } else if (mem->is_bitfield) {
            int sz = mem->ty->size;
            if (bits / (sz * 8) != (bits + mem->bit_width - 1) / (sz * 8))
                bits = align_to(bits, sz * 8);

            mem->offset = _align_down(bits / 8, sz);
            mem->bit_offset = bits % (sz * 8);
            bits += mem->bit_width;
        } else {
            if (!ty->is_packed)
                bits = align_to(bits, mem->align * 8);
            mem->offset = bits / 8;
            bits += mem->ty->size * 8;
        }

        if (!ty->is_packed && ty->align < mem->align)
            ty->align = mem->align;
    }

    ty->size = align_to(bits, ty->align * 8) / 8;
    return ty;
}

static type_t *_union_decl(token_t **rest, token_t *tok)
{
    type_t *ty = _struct_union_decl(rest, tok);
    ty->kind = TYPE_UNION;

    if (ty->size < 0)
        return ty;

    for (member_t *mem = ty->members; mem; mem = mem->next) {
        if (ty->align < mem->align)
            ty->align = mem->align;
        if (ty->size < mem->ty->size)
            ty->size = mem->ty->size;
    }
    ty->size = align_to(ty->size, ty->align);
    return ty;
}

static member_t *_get_struct_member(type_t *ty, token_t *tok)
{
    for (member_t *mem = ty->members; mem; mem = mem->next) {
        if ((mem->ty->kind == TYPE_STRUCT || mem->ty->kind == TYPE_UNION) && !mem->name) {
            if (_get_struct_member(mem->ty, tok))
                return mem;
            continue;
        }

        if (mem->name->len == tok->len && !strncmp(mem->name->loc, tok->loc, tok->len))
            return mem;
    }
    return NULL;
}

static node_t *_struct_ref(node_t *node, token_t *tok)
{
    add_type(node);
    if (node->ty->kind != TYPE_STRUCT && node->ty->kind != TYPE_UNION)
        error_tok(node->tok, "not a struct nor a union");

    type_t *ty = node->ty;

    for (;;) {
        member_t *mem = _get_struct_member(ty, tok);
        if (!mem)
            error_tok(tok, "no such member");
        node = _new_unary(NODE_MEMBER, node, tok);
        node->member = mem;
        if (mem->name)
            break;
        ty = mem->ty;
    }
    return node;
}

static node_t *_new_inc_dec(node_t *node, token_t *tok, int addend)
{
    add_type(node);
    return new_cast(
        _new_add(_to_assign(_new_add(node, _new_num(addend, tok), tok)), _new_num(-addend, tok), tok),
        node->ty);
}

static node_t *_postfix(token_t **rest, token_t *tok)
{
    if (equal(tok, "(") && _is_typename(tok->next)) {
        token_t *start = tok;
        type_t *ty = _typename(&tok, tok->next);
        tok = skip(tok, ")");

        if (_scope->next == NULL) {
            obj_t *var = _new_anon_gvar(ty);
            _gvar_initializer(rest, tok, var);
            return _new_var_node(var, start);
        }

        obj_t *var = _new_lvar("", ty);
        node_t *lhs = _lvar_initializer(rest, tok, var);
        node_t *rhs = _new_var_node(var, tok);
        return _new_binary(NODE_COMMA, lhs, rhs, start);
    }

    node_t *node = _primary(&tok, tok);

    for (;;) {
        if (equal(tok, "(")) {
            node = _funcall(&tok, tok->next, node);
            continue;
        }

        if (equal(tok, "[")) {
            token_t *start = tok;
            node_t *idx = _expr(&tok, tok->next);
            tok = skip(tok, "]");
            node = _new_unary(NODE_DEREF, _new_add(node, idx, start), start);
            continue;
        }

        if (equal(tok, ".")) {
            node = _struct_ref(node, tok->next);
            tok = tok->next->next;
            continue;
        }

        if (equal(tok, "->")) {
            node = _new_unary(NODE_DEREF, node, tok);
            node = _struct_ref(node, tok->next);
            tok = tok->next->next;
            continue;
        }

        if (equal(tok, "++")) {
            node = _new_inc_dec(node, tok, 1);
            tok = tok->next;
            continue;
        }

        if (equal(tok, "--")) {
            node = _new_inc_dec(node, tok, -1);
            tok = tok->next;
            continue;
        }

        *rest = tok;
        return node;
    }
}

static node_t *_funcall(token_t **rest, token_t *tok, node_t *fn)
{
    add_type(fn);

    if (fn->ty->kind != TYPE_FUNC && (fn->ty->kind != TYPE_PTR || fn->ty->base->kind != TYPE_FUNC))
        error_tok(fn->tok, "not a function");

    type_t *ty = (fn->ty->kind == TYPE_FUNC) ? fn->ty : fn->ty->base;
    type_t *param_ty = ty->params;

    node_t head = {};
    node_t *cur = &head;

    while (!equal(tok, ")")) {
        if (cur != &head)
            tok = skip(tok, ",");

        node_t *arg = _assign(&tok, tok);
        add_type(arg);

        if (!param_ty && !ty->is_variadic)
            error_tok(tok, "too many arguments");

        if (param_ty) {
            if (param_ty->kind != TYPE_STRUCT && param_ty->kind != TYPE_UNION)
                arg = new_cast(arg, param_ty);
            param_ty = param_ty->next;
        } else if (arg->ty->kind == TYPE_FLOAT) {
            arg = new_cast(arg, ty_double);
        }

        cur = cur->next = arg;
    }

    if (param_ty)
        error_tok(tok, "too few arguments");

    *rest = skip(tok, ")");

    node_t *node = _new_unary(NODE_FUNCALL, fn, tok);
    node->func_ty = ty;
    node->ty = ty->return_ty;
    node->args = head.next;

    if (node->ty->kind == TYPE_STRUCT || node->ty->kind == TYPE_UNION)
        node->ret_buffer = _new_lvar("", node->ty);
    return node;
}

static node_t *_generic_selection(token_t **rest, token_t *tok)
{
    token_t *start = tok;
    tok = skip(tok, "(");

    node_t *ctrl = _assign(&tok, tok);
    add_type(ctrl);

    type_t *t1 = ctrl->ty;
    if (t1->kind == TYPE_FUNC)
        t1 = pointer_to(t1);
    else if (t1->kind == TYPE_ARRAY)
        t1 = pointer_to(t1->base);

    node_t *ret = NULL;

    while (!consume(rest, tok, ")")) {
        tok = skip(tok, ",");

        if (equal(tok, "default")) {
            tok = skip(tok->next, ":");
            node_t *node = _assign(&tok, tok);
            if (!ret)
                ret = node;
            continue;
        }

        type_t *t2 = _typename(&tok, tok);
        tok = skip(tok, ":");
        node_t *node = _assign(&tok, tok);
        if (is_compatible(t1, t2))
            ret = node;
    }

    if (!ret)
        error_tok(
            start,
            "controlling expression type not compatible with"
            " any generic association type");
    return ret;
}

static node_t *_primary(token_t **rest, token_t *tok)
{
    token_t *start = tok;

    if (equal(tok, "(") && equal(tok->next, "{")) {
        node_t *node = _new_node(NODE_STMT_EXPR, tok);
        node->body = _compound_stmt(&tok, tok->next->next)->body;
        *rest = skip(tok, ")");
        return node;
    }

    if (equal(tok, "(")) {
        node_t *node = _expr(&tok, tok->next);
        *rest = skip(tok, ")");
        return node;
    }

    if (equal(tok, "sizeof") && equal(tok->next, "(") && _is_typename(tok->next->next)) {
        type_t *ty = _typename(&tok, tok->next->next);
        *rest = skip(tok, ")");

        if (ty->kind == TYPE_VLA) {
            if (ty->vla_size)
                return _new_var_node(ty->vla_size, tok);

            node_t *lhs = _compute_vla_size(ty, tok);
            node_t *rhs = _new_var_node(ty->vla_size, tok);
            return _new_binary(NODE_COMMA, lhs, rhs, tok);
        }

        return _new_ulong(ty->size, start);
    }

    if (equal(tok, "sizeof")) {
        node_t *node = _unary(rest, tok->next);
        add_type(node);
        if (node->ty->kind == TYPE_VLA)
            return _new_var_node(node->ty->vla_size, tok);
        return _new_ulong(node->ty->size, tok);
    }

    if (equal(tok, "_Alignof") && equal(tok->next, "(") && _is_typename(tok->next->next)) {
        type_t *ty = _typename(&tok, tok->next->next);
        *rest = skip(tok, ")");
        return _new_ulong(ty->align, tok);
    }

    if (equal(tok, "_Alignof")) {
        node_t *node = _unary(rest, tok->next);
        add_type(node);
        return _new_ulong(node->ty->align, tok);
    }

    if (equal(tok, "_Generic"))
        return _generic_selection(rest, tok->next);

    if (equal(tok, "__builtin_types_compatible_p")) {
        tok = skip(tok->next, "(");
        type_t *t1 = _typename(&tok, tok);
        tok = skip(tok, ",");
        type_t *t2 = _typename(&tok, tok);
        *rest = skip(tok, ")");
        return _new_num(is_compatible(t1, t2), start);
    }

    if (equal(tok, "__builtin_reg_class")) {
        tok = skip(tok->next, "(");
        type_t *ty = _typename(&tok, tok);
        *rest = skip(tok, ")");

        if (is_integer(ty) || ty->kind == TYPE_PTR)
            return _new_num(0, start);
        if (is_flonum(ty))
            return _new_num(1, start);
        return _new_num(2, start);
    }

    if (equal(tok, "__builtin_compare_and_swap")) {
        node_t *node = _new_node(NODE_CAS, tok);
        tok = skip(tok->next, "(");
        node->cas_addr = _assign(&tok, tok);
        tok = skip(tok, ",");
        node->cas_old = _assign(&tok, tok);
        tok = skip(tok, ",");
        node->cas_new = _assign(&tok, tok);
        *rest = skip(tok, ")");
        return node;
    }

    if (equal(tok, "__builtin_atomic_exchange")) {
        node_t *node = _new_node(NODE_EXCH, tok);
        tok = skip(tok->next, "(");
        node->lhs = _assign(&tok, tok);
        tok = skip(tok, ",");
        node->rhs = _assign(&tok, tok);
        *rest = skip(tok, ")");
        return node;
    }

    if (tok->kind == TOKEN_IDENT) {
        var_scope_t *sc = _find_var(tok);
        *rest = tok->next;

        if (sc && sc->var && sc->var->is_function) {
            if (_current_fn)
                strarray_push(&_current_fn->refs, sc->var->name);
            else
                sc->var->is_root = true;
        }

        if (sc) {
            if (sc->var)
                return _new_var_node(sc->var, tok);
            if (sc->enum_ty)
                return _new_num(sc->enum_val, tok);
        }

        if (equal(tok->next, "("))
            error_tok(tok, "implicit declaration of a function");
        error_tok(tok, "undefined variable");
    }

    if (tok->kind == TOKEN_STR) {
        obj_t *var = _new_string_literal(tok->str, tok->ty);
        *rest = tok->next;
        return _new_var_node(var, tok);
    }

    if (tok->kind == TOKEN_NUM) {
        node_t *node;
        if (is_flonum(tok->ty)) {
            node = _new_node(NODE_NUM, tok);
            node->fval = tok->fval;
        } else {
            node = _new_num(tok->val, tok);
        }

        node->ty = tok->ty;
        *rest = tok->next;
        return node;
    }

    error_tok(tok, "expected an expression");
}

static token_t *_parse_typedef(token_t *tok, type_t *basety)
{
    bool first = true;

    while (!consume(&tok, tok, ";")) {
        if (!first)
            tok = skip(tok, ",");
        first = false;

        type_t *ty = _declarator(&tok, tok, basety);
        if (!ty->name)
            error_tok(ty->name_pos, "typedef name omitted");
        _push_scope(_get_ident(ty->name))->type_def = ty;
    }
    return tok;
}

static void _create_param_lvars(type_t *param)
{
    if (param) {
        _create_param_lvars(param->next);
        if (!param->name)
            error_tok(param->name_pos, "parameter name omitted");
        _new_lvar(_get_ident(param->name), param);
    }
}

static void _resolve_goto_labels(void)
{
    for (node_t *x = _gotos; x; x = x->goto_next) {
        for (node_t *y = _labels; y; y = y->goto_next) {
            if (!strcmp(x->label, y->label)) {
                x->unique_label = y->unique_label;
                break;
            }
        }

        if (x->unique_label == NULL)
            error_tok(x->tok->next, "use of undeclared label");
    }

    _gotos = _labels = NULL;
}

static obj_t *_find_func(char *name)
{
    scope_t *sc = _scope;
    while (sc->next)
        sc = sc->next;

    var_scope_t *sc2 = hashmap_get(&sc->vars, name);
    if (sc2 && sc2->var && sc2->var->is_function)
        return sc2->var;
    return NULL;
}

static void _mark_live(obj_t *var)
{
    if (!var->is_function || var->is_live)
        return;
    var->is_live = true;

    for (int i = 0; i < var->refs.len; i++) {
        obj_t *fn = _find_func(var->refs.data[i]);
        if (fn)
            _mark_live(fn);
    }
}

static token_t *_function(token_t *tok, type_t *basety, var_attr_t *attr)
{
    type_t *ty = _declarator(&tok, tok, basety);
    if (!ty->name)
        error_tok(ty->name_pos, "function name omitted");
    char *name_str = _get_ident(ty->name);

    obj_t *fn = _find_func(name_str);
    if (fn) {
        if (!fn->is_function)
            error_tok(tok, "redeclared as a different kind of symbol");
        if (fn->is_definition && equal(tok, "{"))
            error_tok(tok, "redefinition of %s", name_str);
        if (!fn->is_static && attr->is_static)
            error_tok(tok, "static declaration follows a non-static declaration");
        fn->is_definition = fn->is_definition || equal(tok, "{");
    } else {
        fn = _new_gvar(name_str, ty);
        fn->is_function = true;
        fn->is_definition = equal(tok, "{");
        fn->is_static = attr->is_static || (attr->is_inline && !attr->is_extern);
        fn->is_inline = attr->is_inline;
    }

    fn->is_root = !(fn->is_static && fn->is_inline);
    fn->is_constructor = fn->is_constructor || attr->is_constructor;
    if (fn->is_constructor)
        fn->is_root = true;

    if (consume(&tok, tok, ";"))
        return tok;

    _current_fn = fn;
    _locals = NULL;
    _enter_scope();
    _create_param_lvars(ty->params);

    type_t *rty = ty->return_ty;
    if ((rty->kind == TYPE_STRUCT || rty->kind == TYPE_UNION) && rty->size > 16)
        _new_lvar("", pointer_to(rty));

    fn->params = _locals;

    if (ty->is_variadic)
        fn->va_area = _new_lvar("__va_area__", array_of(ty_char, 136));
    fn->alloca_bottom = _new_lvar("__alloca_size__", pointer_to(ty_char));

    tok = skip(tok, "{");

    _push_scope("__func__")->var
        = _new_string_literal(fn->name, array_of(ty_char, strlen(fn->name) + 1));

    _push_scope("__FUNCTION__")->var
        = _new_string_literal(fn->name, array_of(ty_char, strlen(fn->name) + 1));

    fn->body = _compound_stmt(&tok, tok);
    fn->locals = _locals;
    _leave_scope();
    _resolve_goto_labels();
    return tok;
}

static token_t *_global_variable(token_t *tok, type_t *basety, var_attr_t *attr)
{
    bool first = true;

    while (!consume(&tok, tok, ";")) {
        if (!first)
            tok = skip(tok, ",");
        first = false;

        type_t *ty = _declarator(&tok, tok, basety);
        if (!ty->name)
            error_tok(ty->name_pos, "variable name omitted");

        obj_t *var = _new_gvar(_get_ident(ty->name), ty);
        var->is_definition = !attr->is_extern;
        var->is_static = attr->is_static;
        var->is_tls = attr->is_tls;
        if (attr->align)
            var->align = attr->align;

        if (equal(tok, "="))
            _gvar_initializer(&tok, tok->next, var);
        else if (!attr->is_extern && !attr->is_tls)
            var->is_tentative = true;
    }
    return tok;
}

static bool _is_function(token_t *tok)
{
    if (equal(tok, ";"))
        return false;

    type_t dummy = {};
    type_t *ty = _declarator(&tok, tok, &dummy);
    return ty->kind == TYPE_FUNC;
}

static void _scan_globals(void)
{
    hash_map_t definitions = {};
    for (obj_t *var = _globals; var; var = var->next) {
        if (var->is_function || !var->is_definition)
            continue;
        obj_t *existing = hashmap_get(&definitions, var->name);
        if (!existing || !var->is_tentative
            || (existing->is_tentative && existing->ty->size < 0 && var->ty->size >= 0))
            hashmap_put(&definitions, var->name, var);
    }

    obj_t head;
    obj_t *cur = &head;
    for (obj_t *var = _globals; var; var = var->next) {
        if (var->is_tentative && hashmap_get(&definitions, var->name) != var)
            continue;
        if (var->is_tentative && var->ty->kind == TYPE_ARRAY && var->ty->size < 0)
            var->ty = array_of(var->ty->base, 1);
        cur = cur->next = var;
    }
    cur->next = NULL;
    _globals = head.next;
    free(definitions.buckets);
}

static void _declare_builtin_functions(void)
{
    type_t *ty = func_type(pointer_to(ty_void));
    ty->params = copy_type(ty_int);
    _builtin_alloca = _new_gvar("alloca", ty);
    _builtin_alloca->is_definition = false;
}

obj_t *parse(token_t *tok)
{
    _declare_builtin_functions();
    _globals = NULL;

    while (tok->kind != TOKEN_EOF) {
        var_attr_t attr = {};
        type_t *basety = _declspec(&tok, tok, &attr);

        if (attr.is_typedef) {
            tok = _parse_typedef(tok, basety);
            continue;
        }

        if (_is_function(tok)) {
            tok = _function(tok, basety, &attr);
            continue;
        }

        tok = _global_variable(tok, basety, &attr);
    }

    for (obj_t *var = _globals; var; var = var->next)
        if (var->is_root)
            _mark_live(var);

    _scan_globals();
    return _globals;
}
