/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: MIT
 */

#include "occ.h"
#include <inttypes.h>

typedef struct
{
    FILE *out;
    int first_temp;
    int regs;
    unsigned next_label;
    bool returns_value;
} codegen_t;

static void _expr(codegen_t *gen, node_t *node, int dst);
static void _stmt(codegen_t *gen, node_t *node);

static void _reserve(codegen_t *gen, int reg)
{
    gen->regs = MAX(gen->regs, reg + 1);
}

static void _imm(codegen_t *gen, uint32_t value, int dst)
{
    fprintf(gen->out, "    movir 0x%" PRIx32 ", r%d\n", value, dst);
}

static void _move(codegen_t *gen, int src, int dst)
{
    if (src != dst)
        fprintf(gen->out, "    movrr r%d, r%d\n", src, dst);
}

static void _binary(codegen_t *gen, const char *op, int lhs, int rhs, int dst)
{
    fprintf(gen->out, "    %s r%d, r%d, r%d\n", op, lhs, rhs, dst);
}

static char *_label(codegen_t *gen)
{
    return format(".gen%u", gen->next_label++);
}

static char *_source_label(char *label)
{
    return format(".ast%s", strrchr(label, '.') + 1);
}

static void _place(codegen_t *gen, const char *label)
{
    fprintf(gen->out, "%s:\n", label);
}

static void _jump(codegen_t *gen, const char *label)
{
    fprintf(gen->out, "    jump %s\n", label);
}

static void _branch(codegen_t *gen, int reg, bool when_true, const char *label)
{
    fprintf(gen->out, "    %s r%d, 0, %s\n", when_true ? "jneri" : "jeri", reg, label);
}

static bool _is_word(type_t *ty)
{
    return is_integer(ty) && ty->size <= 4;
}

static void _cast_word(codegen_t *gen, type_t *ty, int dst)
{
    int tmp = dst + 1;
    if (ty->size == 4)
        return;

    _reserve(gen, tmp);
    if (ty->kind == TYPE_BOOL) {
        _imm(gen, 0, tmp);
        _binary(gen, "ne", dst, tmp, dst);
        return;
    }

    uint32_t sign = UINT32_C(1) << (ty->size * 8 - 1);
    _imm(gen, 2 * sign - 1, tmp);
    _binary(gen, "and", dst, tmp, dst);
    if (!ty->is_unsigned) {
        _imm(gen, sign, tmp);
        _binary(gen, "xor", dst, tmp, dst);
        _binary(gen, "sub", dst, tmp, dst);
    }
}

static void _require_local(node_t *node)
{
    if (node->kind != NODE_VAR || !node->var->is_local)
        error_tok(node->tok, "ORBIT code generation requires a scalar local variable here");
}

static const char *_binary_opcode(node_t *node)
{
    switch (node->kind) {
    case NODE_ADD:
        return "add";
    case NODE_SUB:
        return "sub";
    case NODE_MUL:
        return "mul";
    case NODE_DIV:
        return node->ty->is_unsigned ? "divu" : "divi";
    case NODE_MOD:
        return node->ty->is_unsigned ? "modu" : "modi";
    case NODE_BITAND:
        return "and";
    case NODE_BITOR:
        return "or";
    case NODE_BITXOR:
        return "xor";
    case NODE_SHL:
        return "shl";
    case NODE_SHR:
        return "shr";
    case NODE_EQ:
        return "eq";
    case NODE_NE:
        return "ne";
    case NODE_LT:
        return node->lhs->ty->is_unsigned ? "ltu" : "lti";
    case NODE_LE:
        return node->lhs->ty->is_unsigned ? "lteu" : "ltei";
    default:
        UNREACHABLE();
    }
}

static void _binary_expr(codegen_t *gen, node_t *node, int dst)
{
    int rhs = dst + 1;
    _expr(gen, node->lhs, dst);
    _expr(gen, node->rhs, rhs);

    if (node->kind == NODE_SHR && !node->lhs->ty->is_unsigned) {
        int sign = rhs + 1;
        int zero = sign + 1;
        _reserve(gen, zero);
        _imm(gen, 0, zero);
        _binary(gen, "lti", dst, zero, sign);
        _binary(gen, "sub", zero, sign, sign);
        _binary(gen, "xor", dst, sign, dst);
        _binary(gen, "shr", dst, rhs, dst);
        _binary(gen, "xor", dst, sign, dst);
        return;
    }
    _binary(gen, _binary_opcode(node), dst, rhs, dst);
}

static void _expr(codegen_t *gen, node_t *node, int dst)
{
    if (node->ty && !_is_word(node->ty) && node->ty->kind != TYPE_VOID)
        error_tok(node->tok, "unsupported expression type for ORBIT code generation");

    _reserve(gen, dst);
    switch (node->kind) {
    case NODE_NULL_EXPR:
        return;
    case NODE_NUM:
        _imm(gen, (uint32_t) node->val, dst);
        return;
    case NODE_VAR:
        _require_local(node);
        _move(gen, node->var->offset, dst);
        return;
    case NODE_MEMZERO:
        if (!_is_word(node->var->ty))
            error_tok(node->tok, "unsupported local initializer for ORBIT code generation");
        _imm(gen, 0, node->var->offset);
        return;
    case NODE_ASSIGN:
        _require_local(node->lhs);
        _expr(gen, node->rhs, dst);
        _move(gen, dst, node->lhs->var->offset);
        return;
    case NODE_CAST:
        _expr(gen, node->lhs, dst);
        if (node->ty->kind != TYPE_VOID)
            _cast_word(gen, node->ty, dst);
        return;
    case NODE_COMMA:
        _expr(gen, node->lhs, dst);
        _expr(gen, node->rhs, dst);
        return;
    case NODE_NEG:
    case NODE_NOT:
        _expr(gen, node->lhs, dst);
        _reserve(gen, dst + 1);
        _imm(gen, 0, dst + 1);
        if (node->kind == NODE_NEG)
            _binary(gen, "sub", dst + 1, dst, dst);
        else
            _binary(gen, "eq", dst, dst + 1, dst);
        return;
    case NODE_BITNOT:
        _expr(gen, node->lhs, dst);
        fprintf(gen->out, "    not r%d, r%d\n", dst, dst);
        return;
    case NODE_LOGAND:
    case NODE_LOGOR: {
        bool is_or = node->kind == NODE_LOGOR;
        char *short_circuit = _label(gen);
        char *end = _label(gen);
        _expr(gen, node->lhs, dst);
        _branch(gen, dst, is_or, short_circuit);
        _expr(gen, node->rhs, dst);
        _branch(gen, dst, is_or, short_circuit);
        _imm(gen, !is_or, dst);
        _jump(gen, end);
        _place(gen, short_circuit);
        _imm(gen, is_or, dst);
        _place(gen, end);
        return;
    }
    case NODE_COND: {
        char *otherwise = _label(gen);
        char *end = _label(gen);
        _expr(gen, node->cond, dst);
        _branch(gen, dst, false, otherwise);
        _expr(gen, node->then, dst);
        _jump(gen, end);
        _place(gen, otherwise);
        _expr(gen, node->els, dst);
        _place(gen, end);
        return;
    }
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
        _binary_expr(gen, node, dst);
        return;
    default:
        error_tok(node->tok, "unsupported expression for ORBIT code generation");
    }
}

static void _stmt(codegen_t *gen, node_t *node)
{
    int tmp = gen->first_temp;
    switch (node->kind) {
    case NODE_BLOCK:
        for (node_t *item = node->body; item; item = item->next)
            _stmt(gen, item);
        return;
    case NODE_EXPR_STMT:
        _expr(gen, node->lhs, tmp);
        return;
    case NODE_RETURN:
        if (node->lhs) {
            _expr(gen, node->lhs, tmp);
            if (gen->returns_value)
                _move(gen, tmp, 0);
        }
        fprintf(gen->out, "    ret\n");
        return;
    case NODE_IF: {
        char *otherwise = _label(gen);
        char *end = node->els ? _label(gen) : otherwise;
        _expr(gen, node->cond, tmp);
        _branch(gen, tmp, false, otherwise);
        _stmt(gen, node->then);
        if (node->els) {
            _jump(gen, end);
            _place(gen, otherwise);
            _stmt(gen, node->els);
        }
        _place(gen, end);
        return;
    }
    case NODE_FOR:
    case NODE_DO: {
        char *start = _label(gen);
        char *cont = _source_label(node->cont_label);
        char *end = _source_label(node->brk_label);
        if (node->init)
            _stmt(gen, node->init);
        _place(gen, start);
        if (node->kind == NODE_FOR && node->cond) {
            _expr(gen, node->cond, tmp);
            _branch(gen, tmp, false, end);
        }
        _stmt(gen, node->then);
        _place(gen, cont);
        if (node->inc)
            _expr(gen, node->inc, tmp);
        if (node->kind == NODE_DO) {
            _expr(gen, node->cond, tmp);
            _branch(gen, tmp, true, start);
        } else {
            _jump(gen, start);
        }
        _place(gen, end);
        return;
    }
    case NODE_GOTO:
        _jump(gen, _source_label(node->unique_label));
        return;
    case NODE_LABEL:
        _place(gen, _source_label(node->unique_label));
        _stmt(gen, node->lhs);
        return;
    default:
        error_tok(node->tok, "unsupported statement for ORBIT code generation");
    }
}

static char *_function_name(const char *name)
{
    char *symbol = calloc(strlen(name) * 3 + sizeof("occ_"), 1);
    char *p = stpcpy(symbol, "occ_");
    for (const unsigned char *c = (const unsigned char *) name; *c; c++) {
        if (isalnum(*c))
            *p++ = *c;
        else
            p += sprintf(p, "_%02x", *c);
    }
    return symbol;
}

static void _function(obj_t *fn, FILE *out)
{
    type_t *result = fn->ty->return_ty;
    bool returns_value = result->kind != TYPE_VOID;
    if (returns_value && !_is_word(result))
        error_tok(fn->ty->name, "unsupported return type for ORBIT code generation");
    if (fn->params || fn->va_area || fn->is_constructor)
        error_tok(fn->ty->name, "unsupported function declaration for ORBIT code generation");

    int next_reg = returns_value;
    for (obj_t *local = fn->locals; local; local = local->next) {
        if (local != fn->alloca_bottom)
            local->offset = next_reg++;
    }

    char *body;
    size_t size;
    FILE *stream = open_memstream(&body, &size);
    if (!stream)
        error("cannot create function output: %s", strerror(errno));
    codegen_t gen
        = {.out = stream, .first_temp = next_reg, .regs = next_reg, .returns_value = returns_value};

    _stmt(&gen, fn->body);
    if (returns_value && !strcmp(fn->name, "main"))
        _imm(&gen, 0, 0);
    fprintf(stream, "    ret\n");
    if (fclose(stream))
        error("cannot finish function output: %s", strerror(errno));

    char *symbol = _function_name(fn->name);
    fprintf(out, "\n.func %s, args=0, regs=%d, returns=%d\n", symbol, gen.regs, returns_value);
    fwrite(body, 1, size, out);
    fputs(".end\n", out);
    free(symbol);
    free(body);
}

void codegen(obj_t *prog, FILE *out)
{
    for (obj_t *fn = prog; fn; fn = fn->next)
        if (fn->is_function && fn->is_definition && !strcmp(fn->name, "main"))
            fputs(".entry occ_main\n", out);

    for (obj_t *fn = prog; fn; fn = fn->next)
        if (fn->is_function && fn->is_definition && fn->is_live)
            _function(fn, out);
}
