/*
 * Copyright (c) 2026, Rui Ueyama <rui314@gmail.com>
 * SPDX-License-Identifier: MIT
 */

#include "occ.h"

int align_to(int n, int align)
{
    return (n + align - 1) / align * align;
}

type_t *ty_void = &(type_t){TYPE_VOID, 1, 1};
type_t *ty_bool = &(type_t){TYPE_BOOL, 1, 1};

type_t *ty_char = &(type_t){TYPE_CHAR, 1, 1};
type_t *ty_short = &(type_t){TYPE_SHORT, 2, 2};
type_t *ty_int = &(type_t){TYPE_INT, 4, 4};
type_t *ty_long = &(type_t){TYPE_LONG, 8, 8};

type_t *ty_uchar = &(type_t){TYPE_CHAR, 1, 1, true};
type_t *ty_ushort = &(type_t){TYPE_SHORT, 2, 2, true};
type_t *ty_uint = &(type_t){TYPE_INT, 4, 4, true};
type_t *ty_ulong = &(type_t){TYPE_LONG, 8, 8, true};

type_t *ty_float = &(type_t){TYPE_FLOAT, 4, 4};
type_t *ty_double = &(type_t){TYPE_DOUBLE, 8, 8};
type_t *ty_ldouble = &(type_t){TYPE_LDOUBLE, 16, 16};

static type_t *_new_type(type_kind_t kind, int size, int align)
{
    type_t *ty = calloc(1, sizeof(type_t));
    ty->kind = kind;
    ty->size = size;
    ty->align = align;
    return ty;
}

bool is_integer(type_t *ty)
{
    type_kind_t k = ty->kind;
    return k == TYPE_BOOL || k == TYPE_CHAR || k == TYPE_SHORT || k == TYPE_INT || k == TYPE_LONG
           || k == TYPE_ENUM;
}

bool is_flonum(type_t *ty)
{
    return ty->kind == TYPE_FLOAT || ty->kind == TYPE_DOUBLE || ty->kind == TYPE_LDOUBLE;
}

bool is_numeric(type_t *ty)
{
    return is_integer(ty) || is_flonum(ty);
}

bool is_compatible(type_t *t1, type_t *t2)
{
    if (t1 == t2)
        return true;

    if (t1->origin)
        return is_compatible(t1->origin, t2);

    if (t2->origin)
        return is_compatible(t1, t2->origin);

    if (t1->kind != t2->kind)
        return false;

    switch (t1->kind) {
    case TYPE_CHAR:
    case TYPE_SHORT:
    case TYPE_INT:
    case TYPE_LONG:
        return t1->is_unsigned == t2->is_unsigned;
    case TYPE_FLOAT:
    case TYPE_DOUBLE:
    case TYPE_LDOUBLE:
        return true;
    case TYPE_PTR:
        return is_compatible(t1->base, t2->base);
    case TYPE_FUNC: {
        if (!is_compatible(t1->return_ty, t2->return_ty))
            return false;
        if (t1->is_variadic != t2->is_variadic)
            return false;

        type_t *p1 = t1->params;
        type_t *p2 = t2->params;
        for (; p1 && p2; p1 = p1->next, p2 = p2->next)
            if (!is_compatible(p1, p2))
                return false;
        return p1 == NULL && p2 == NULL;
    }
    case TYPE_ARRAY:
        if (!is_compatible(t1->base, t2->base))
            return false;
        return t1->array_len < 0 && t2->array_len < 0 && t1->array_len == t2->array_len;
    }
    return false;
}

type_t *copy_type(type_t *ty)
{
    type_t *ret = calloc(1, sizeof(type_t));
    *ret = *ty;
    ret->origin = ty;
    return ret;
}

type_t *pointer_to(type_t *base)
{
    type_t *ty = _new_type(TYPE_PTR, 8, 8);
    ty->base = base;
    ty->is_unsigned = true;
    return ty;
}

type_t *func_type(type_t *return_ty)
{
    type_t *ty = _new_type(TYPE_FUNC, 1, 1);
    ty->return_ty = return_ty;
    return ty;
}

type_t *array_of(type_t *base, int len)
{
    type_t *ty = _new_type(TYPE_ARRAY, base->size * len, base->align);
    ty->base = base;
    ty->array_len = len;
    return ty;
}

type_t *vla_of(type_t *base, node_t *len)
{
    type_t *ty = _new_type(TYPE_VLA, 8, 8);
    ty->base = base;
    ty->vla_len = len;
    return ty;
}

type_t *enum_type(void)
{
    return _new_type(TYPE_ENUM, 4, 4);
}

type_t *struct_type(void)
{
    return _new_type(TYPE_STRUCT, 0, 1);
}

static type_t *_get_common_type(type_t *ty1, type_t *ty2)
{
    if (ty1->base)
        return pointer_to(ty1->base);

    if (ty1->kind == TYPE_FUNC)
        return pointer_to(ty1);
    if (ty2->kind == TYPE_FUNC)
        return pointer_to(ty2);

    if (ty1->kind == TYPE_LDOUBLE || ty2->kind == TYPE_LDOUBLE)
        return ty_ldouble;
    if (ty1->kind == TYPE_DOUBLE || ty2->kind == TYPE_DOUBLE)
        return ty_double;
    if (ty1->kind == TYPE_FLOAT || ty2->kind == TYPE_FLOAT)
        return ty_float;

    if (ty1->size < 4)
        ty1 = ty_int;
    if (ty2->size < 4)
        ty2 = ty_int;

    if (ty1->size != ty2->size)
        return (ty1->size < ty2->size) ? ty2 : ty1;

    if (ty2->is_unsigned)
        return ty2;
    return ty1;
}

static void _usual_arith_conv(node_t **lhs, node_t **rhs)
{
    type_t *ty = _get_common_type((*lhs)->ty, (*rhs)->ty);
    *lhs = new_cast(*lhs, ty);
    *rhs = new_cast(*rhs, ty);
}

void add_type(node_t *node)
{
    if (!node || node->ty)
        return;

    add_type(node->lhs);
    add_type(node->rhs);
    add_type(node->cond);
    add_type(node->then);
    add_type(node->els);
    add_type(node->init);
    add_type(node->inc);

    for (node_t *n = node->body; n; n = n->next)
        add_type(n);
    for (node_t *n = node->args; n; n = n->next)
        add_type(n);

    switch (node->kind) {
    case NODE_NUM:
        node->ty = ty_int;
        return;
    case NODE_ADD:
    case NODE_SUB:
    case NODE_MUL:
    case NODE_DIV:
    case NODE_MOD:
    case NODE_BITAND:
    case NODE_BITOR:
    case NODE_BITXOR:
        _usual_arith_conv(&node->lhs, &node->rhs);
        node->ty = node->lhs->ty;
        return;
    case NODE_NEG: {
        type_t *ty = _get_common_type(ty_int, node->lhs->ty);
        node->lhs = new_cast(node->lhs, ty);
        node->ty = ty;
        return;
    }
    case NODE_ASSIGN:
        if (node->lhs->ty->kind == TYPE_ARRAY)
            error_tok(node->lhs->tok, "not an lvalue");
        if (node->lhs->ty->kind != TYPE_STRUCT)
            node->rhs = new_cast(node->rhs, node->lhs->ty);
        node->ty = node->lhs->ty;
        return;
    case NODE_EQ:
    case NODE_NE:
    case NODE_LT:
    case NODE_LE:
        _usual_arith_conv(&node->lhs, &node->rhs);
        node->ty = ty_int;
        return;
    case NODE_FUNCALL:
        node->ty = node->func_ty->return_ty;
        return;
    case NODE_NOT:
    case NODE_LOGOR:
    case NODE_LOGAND:
        node->ty = ty_int;
        return;
    case NODE_BITNOT:
    case NODE_SHL:
    case NODE_SHR:
        if (is_integer(node->lhs->ty) && node->lhs->ty->size < ty_int->size)
            node->lhs = new_cast(node->lhs, ty_int);
        if (node->rhs && is_integer(node->rhs->ty) && node->rhs->ty->size < ty_int->size)
            node->rhs = new_cast(node->rhs, ty_int);
        node->ty = node->lhs->ty;
        return;
    case NODE_VAR:
    case NODE_VLA_PTR:
        node->ty = node->var->ty;
        return;
    case NODE_COND:
        if (node->then->ty->kind == TYPE_VOID || node->els->ty->kind == TYPE_VOID) {
            node->ty = ty_void;
        } else {
            _usual_arith_conv(&node->then, &node->els);
            node->ty = node->then->ty;
        }
        return;
    case NODE_COMMA:
        node->ty = node->rhs->ty;
        return;
    case NODE_MEMBER:
        node->ty = node->member->ty;
        return;
    case NODE_ADDR: {
        type_t *ty = node->lhs->ty;
        if (ty->kind == TYPE_ARRAY)
            node->ty = pointer_to(ty->base);
        else
            node->ty = pointer_to(ty);
        return;
    }
    case NODE_DEREF:
        if (!node->lhs->ty->base)
            error_tok(node->tok, "invalid pointer dereference");
        if (node->lhs->ty->base->kind == TYPE_VOID)
            error_tok(node->tok, "dereferencing a void pointer");

        node->ty = node->lhs->ty->base;
        return;
    case NODE_STMT_EXPR:
        if (node->body) {
            node_t *stmt = node->body;
            while (stmt->next)
                stmt = stmt->next;
            if (stmt->kind == NODE_EXPR_STMT) {
                node->ty = stmt->lhs->ty;
                return;
            }
        }
        error_tok(node->tok, "statement expression returning void is not supported");
        return;
    case NODE_LABEL_VAL:
        node->ty = pointer_to(ty_void);
        return;
    case NODE_CAS:
        add_type(node->cas_addr);
        add_type(node->cas_old);
        add_type(node->cas_new);
        node->ty = ty_bool;

        if (node->cas_addr->ty->kind != TYPE_PTR)
            error_tok(node->cas_addr->tok, "pointer expected");
        if (node->cas_old->ty->kind != TYPE_PTR)
            error_tok(node->cas_old->tok, "pointer expected");
        return;
    case NODE_EXCH:
        if (node->lhs->ty->kind != TYPE_PTR)
            error_tok(node->cas_addr->tok, "pointer expected");
        node->ty = node->lhs->ty->base;
        return;
    }
}
