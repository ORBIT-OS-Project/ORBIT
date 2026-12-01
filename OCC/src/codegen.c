/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: MIT
 */

#include "occ.h"
#include <inttypes.h>

enum { WORD_BYTES = 4, FRAME_ALIGN_WORDS = 2 };

typedef struct
{
    FILE *out;
    int first_temp;
    int regs;
    unsigned next_label;
    int return_words;
} codegen_t;

static char *_function_name(const char *name);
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

static void _constant(codegen_t *gen, uint64_t value, int dst, int words)
{
    if (words == 2)
        fprintf(gen->out, "    movirl 0x%" PRIx64 ", r%d\n", value, dst);
    else
        _imm(gen, (uint32_t) value, dst);
}

static void _move(codegen_t *gen, int src, int dst, int words)
{
    if (src != dst)
        fprintf(gen->out, "    %s r%d, r%d\n", words == 2 ? "movrrl" : "movrr", src, dst);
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

static int _words(type_t *ty)
{
    return ty->kind != TYPE_ARRAY && ty->size == 8 ? 2 : 1;
}

static bool _is_scalar(type_t *ty)
{
    return is_integer(ty) || ty->kind == TYPE_PTR;
}

static int _object_words(type_t *ty)
{
    return MAX(1, (ty->size / WORD_BYTES) + (ty->size % WORD_BYTES != 0));
}

static void _truth(codegen_t *gen, node_t *node, int reg)
{
    _expr(gen, node, reg);
    if (_words(node->ty) == 2)
        _binary(gen, "or", reg, reg + 1, reg);
}

static void _cast_integer(codegen_t *gen, type_t *from, type_t *to, int dst)
{
    int tmp = dst + 1;
    if (to->kind == TYPE_BOOL) {
        if (_words(from) == 2)
            _binary(gen, "or", dst, dst + 1, dst);
        _reserve(gen, tmp);
        _imm(gen, 0, tmp);
        _binary(gen, "ne", dst, tmp, dst);
        return;
    }

    if (_words(to) == 2 && _words(from) == 1) {
        _imm(gen, 0, tmp);
        if (is_integer(from) && !from->is_unsigned && from->kind != TYPE_BOOL) {
            _reserve(gen, tmp + 1);
            _binary(gen, "lti", dst, tmp, tmp + 1);
            _binary(gen, "sub", tmp, tmp + 1, tmp);
        }
        return;
    }

    if (to->size >= 4)
        return;

    _reserve(gen, tmp);
    uint32_t sign = UINT32_C(1) << (to->size * 8 - 1);
    _imm(gen, 2 * sign - 1, tmp);
    _binary(gen, "and", dst, tmp, dst);
    if (!to->is_unsigned) {
        _imm(gen, sign, tmp);
        _binary(gen, "xor", dst, tmp, dst);
        _binary(gen, "sub", dst, tmp, dst);
    }
}

static void _require_local(node_t *node)
{
    if (!node->var->is_local)
        error_tok(node->tok, "global objects are unsupported in ORBIT code generation");
}

static void _address(codegen_t *gen, node_t *node, int dst)
{
    _reserve(gen, dst);
    switch (node->kind) {
    case NODE_VAR:
        _require_local(node);
        fprintf(gen->out, "    addr r%d, r%d\n", node->var->offset, dst);
        return;
    case NODE_DEREF:
        _expr(gen, node->lhs, dst);
        return;
    case NODE_COMMA:
        _expr(gen, node->lhs, dst);
        _address(gen, node->rhs, dst);
        return;
    default:
        error_tok(node->tok, "unsupported lvalue for ORBIT code generation");
    }
}

static void _load(codegen_t *gen, type_t *ty, int dst)
{
    int offset = dst + _words(ty);
    _reserve(gen, offset);
    _imm(gen, 0, offset);
    switch (ty->size) {
    case 1:
        _binary(gen, "oratb", dst, offset, dst);
        break;
    case 2: {
        int high = offset + 1;
        _reserve(gen, high);
        _imm(gen, 1, offset);
        _binary(gen, "oratb", dst, offset, high);
        _imm(gen, 0, offset);
        _binary(gen, "oratb", dst, offset, dst);
        _imm(gen, 8, offset);
        _binary(gen, "shl", high, offset, high);
        _binary(gen, "or", dst, high, dst);
        break;
    }
    case 4:
        _binary(gen, "orat", dst, offset, dst);
        break;
    case 8:
        _binary(gen, "oratl", dst, offset, dst);
        break;
    default:
        UNREACHABLE();
    }
    if (ty->size < WORD_BYTES)
        _cast_integer(gen, ty, ty, dst);
}

static void _store(codegen_t *gen, type_t *ty, int addr, int src)
{
    int offset = addr + 1;
    _reserve(gen, offset);
    _imm(gen, 0, offset);
    switch (ty->size) {
    case 1:
        _binary(gen, "owatb", addr, offset, src);
        return;
    case 2: {
        int high = offset + 1;
        _reserve(gen, high);
        _binary(gen, "owatb", addr, offset, src);
        _imm(gen, 8, offset);
        _binary(gen, "shr", src, offset, high);
        _imm(gen, 1, offset);
        _binary(gen, "owatb", addr, offset, high);
        return;
    }
    case 4:
        _binary(gen, "owat", addr, offset, src);
        return;
    case 8:
        _binary(gen, "owatl", addr, offset, src);
        return;
    default:
        UNREACHABLE();
    }
}

static void _zero_local(codegen_t *gen, obj_t *local, int dst)
{
    int words = _object_words(local->ty);
    if (words <= 2) {
        _constant(gen, 0, local->offset, words);
        return;
    }

    int offset = dst + 1;
    int zero = dst + 2;
    int step = dst + 3;
    _reserve(gen, step);
    fprintf(gen->out, "    addr r%d, r%d\n", local->offset, dst);
    _imm(gen, (uint32_t) words * WORD_BYTES, offset);
    _imm(gen, 0, zero);
    _imm(gen, WORD_BYTES, step);
    char *loop = _label(gen);
    _place(gen, loop);
    _binary(gen, "sub", offset, step, offset);
    _binary(gen, "owat", dst, offset, zero);
    _branch(gen, offset, true, loop);
}

static const char *_binary_opcode(node_t *node, int words)
{
    bool wide = words == 2;
    bool is_unsigned = node->lhs->ty->is_unsigned;
    switch (node->kind) {
    case NODE_ADD:
        return wide ? "addl" : "add";
    case NODE_SUB:
        return wide ? "subl" : "sub";
    case NODE_MUL:
        return wide ? "mull" : "mul";
    case NODE_DIV:
        if (wide)
            return is_unsigned ? "divul" : "divl";
        return is_unsigned ? "divu" : "divi";
    case NODE_MOD:
        if (wide)
            return is_unsigned ? "modul" : "modl";
        return is_unsigned ? "modu" : "modi";
    case NODE_BITAND:
        return wide ? "andl" : "and";
    case NODE_BITOR:
        return wide ? "orl" : "or";
    case NODE_BITXOR:
        return wide ? "xorl" : "xor";
    case NODE_SHL:
        return wide ? "shll" : "shl";
    case NODE_SHR:
        return wide ? "shrl" : "shr";
    case NODE_EQ:
        return "eq";
    case NODE_NE:
        return "ne";
    case NODE_LT:
        if (wide)
            return is_unsigned ? "ltul" : "ltl";
        return is_unsigned ? "ltu" : "lti";
    case NODE_LE:
        if (wide)
            return is_unsigned ? "lteul" : "ltel";
        return is_unsigned ? "lteu" : "ltei";
    default:
        UNREACHABLE();
    }
}

static void _binary_expr(codegen_t *gen, node_t *node, int dst)
{
    int words = _words(node->lhs->ty);
    int rhs = dst + words;
    _expr(gen, node->lhs, dst);
    _expr(gen, node->rhs, rhs);

    const char *op = _binary_opcode(node, words);
    if (node->kind == NODE_SHR && !node->lhs->ty->is_unsigned) {
        int sign = rhs + 1;
        int zero = sign + 1;
        const char *xor = words == 2 ? "xorl" : "xor";
        _reserve(gen, zero);
        _imm(gen, 0, zero);
        _binary(gen, "lti", dst + words - 1, zero, sign);
        _binary(gen, "sub", zero, sign, sign);
        if (words == 2)
            _move(gen, sign, zero, 1);
        _binary(gen, xor, dst, sign, dst);
        _binary(gen, op, dst, rhs, dst);
        _binary(gen, xor, dst, sign, dst);
        return;
    }
    if (words == 2 && (node->kind == NODE_EQ || node->kind == NODE_NE)) {
        _binary(gen, "xorl", dst, rhs, dst);
        _binary(gen, "or", dst, dst + 1, dst);
        _imm(gen, 0, rhs);
    }
    _binary(gen, op, dst, rhs, dst);
}

static void _call(codegen_t *gen, node_t *node, int dst)
{
    node_t *callee = node->lhs;
    if (callee->kind != NODE_VAR || !callee->var->is_function || node->func_ty->is_variadic)
        error_tok(node->tok, "ORBIT code generation requires a direct, non-variadic call");

    int base = align_to(dst, FRAME_ALIGN_WORDS);
    _reserve(gen, base + _words(node->ty) - 1);
    int reg = base;
    for (node_t *arg = node->args; arg; arg = arg->next) {
        _expr(gen, arg, reg);
        reg += _words(arg->ty);
    }
    char *symbol = _function_name(callee->var->name);
    fprintf(gen->out, "    call %s, r%d\n", symbol, base);
    free(symbol);
    if (node->ty->kind != TYPE_VOID)
        _move(gen, base, dst, _words(node->ty));
}

static void _expr(codegen_t *gen, node_t *node, int dst)
{
    if (node->ty && !_is_scalar(node->ty) && node->ty->kind != TYPE_VOID
        && node->ty->kind != TYPE_ARRAY)
        error_tok(node->tok, "unsupported expression type for ORBIT code generation");

    int words = node->ty ? _words(node->ty) : 1;
    _reserve(gen, dst + words - 1);
    switch (node->kind) {
    case NODE_NULL_EXPR:
        return;
    case NODE_NUM:
        _constant(gen, node->val, dst, words);
        return;
    case NODE_VAR:
        _require_local(node);
        if (node->ty->kind == TYPE_ARRAY) {
            _address(gen, node, dst);
        } else {
            _move(gen, node->var->offset, dst, words);
            if (node->ty->size < WORD_BYTES)
                _cast_integer(gen, node->ty, node->ty, dst);
        }
        return;
    case NODE_ADDR:
        _address(gen, node->lhs, dst);
        return;
    case NODE_DEREF:
        _address(gen, node, dst);
        if (node->ty->kind != TYPE_ARRAY)
            _load(gen, node->ty, dst);
        return;
    case NODE_MEMZERO:
        _zero_local(gen, node->var, dst);
        return;
    case NODE_ASSIGN:
        _expr(gen, node->rhs, dst);
        if (node->lhs->kind == NODE_VAR) {
            _require_local(node->lhs);
            _move(gen, dst, node->lhs->var->offset, words);
        } else {
            int addr = dst + words;
            _address(gen, node->lhs, addr);
            _store(gen, node->ty, addr, dst);
        }
        return;
    case NODE_CAST:
        _expr(gen, node->lhs, dst);
        if (node->ty->kind != TYPE_VOID)
            _cast_integer(gen, node->lhs->ty, node->ty, dst);
        return;
    case NODE_COMMA:
        _expr(gen, node->lhs, dst);
        _expr(gen, node->rhs, dst);
        return;
    case NODE_NEG:
        _expr(gen, node->lhs, dst);
        _reserve(gen, dst + 2 * words - 1);
        _constant(gen, 0, dst + words, words);
        _binary(gen, words == 2 ? "subl" : "sub", dst + words, dst, dst);
        return;
    case NODE_NOT:
        _truth(gen, node->lhs, dst);
        _reserve(gen, dst + 1);
        _imm(gen, 0, dst + 1);
        _binary(gen, "eq", dst, dst + 1, dst);
        return;
    case NODE_BITNOT:
        _expr(gen, node->lhs, dst);
        fprintf(gen->out, "    %s r%d, r%d\n", words == 2 ? "notl" : "not", dst, dst);
        return;
    case NODE_FUNCALL:
        _call(gen, node, dst);
        return;
    case NODE_LOGAND:
    case NODE_LOGOR: {
        bool is_or = node->kind == NODE_LOGOR;
        char *short_circuit = _label(gen);
        char *end = _label(gen);
        _truth(gen, node->lhs, dst);
        _branch(gen, dst, is_or, short_circuit);
        _truth(gen, node->rhs, dst);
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
        _truth(gen, node->cond, dst);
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
            if (gen->return_words)
                _move(gen, tmp, 0, gen->return_words);
        }
        fprintf(gen->out, "    ret\n");
        return;
    case NODE_IF: {
        char *otherwise = _label(gen);
        char *end = node->els ? _label(gen) : otherwise;
        _truth(gen, node->cond, tmp);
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
            _truth(gen, node->cond, tmp);
            _branch(gen, tmp, false, end);
        }
        _stmt(gen, node->then);
        _place(gen, cont);
        if (node->inc)
            _expr(gen, node->inc, tmp);
        if (node->kind == NODE_DO) {
            _truth(gen, node->cond, tmp);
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
    if (!_is_scalar(result) && result->kind != TYPE_VOID)
        error_tok(fn->ty->name, "unsupported return type for ORBIT code generation");
    if (fn->va_area || fn->is_constructor)
        error_tok(fn->ty->name, "unsupported function declaration for ORBIT code generation");

    int args = 0;
    for (obj_t *param = fn->params; param; param = param->next) {
        if (!_is_scalar(param->ty))
            error_tok(fn->ty->name, "unsupported parameter type for ORBIT code generation");
        args += _words(param->ty);
    }

    bool is_main = !strcmp(fn->name, "main");
    if (is_main && args)
        error_tok(fn->ty->name, "ORBIT entry function must take no arguments");

    int return_words = result->kind == TYPE_VOID ? 0 : _words(result);
    int next_reg = MAX(args, return_words);
    for (obj_t *local = fn->locals; local; local = local->next) {
        if (local == fn->alloca_bottom)
            continue;
        if (local->align > WORD_BYTES * FRAME_ALIGN_WORDS)
            error_tok(fn->ty->name, "over-aligned locals are unsupported in ORBIT code generation");
        next_reg = align_to(next_reg, MAX(1, local->align / WORD_BYTES));
        local->offset = next_reg;
        next_reg += _object_words(local->ty);
    }

    char *body;
    size_t size;
    FILE *stream = open_memstream(&body, &size);
    if (!stream)
        error("cannot create function output: %s", strerror(errno));
    codegen_t gen
        = {.out = stream, .first_temp = next_reg, .regs = next_reg, .return_words = return_words};

    int incoming = 0;
    for (obj_t *param = fn->params; param; param = param->next) {
        int words = _words(param->ty);
        _move(&gen, incoming, param->offset, words);
        incoming += words;
    }

    _stmt(&gen, fn->body);
    if (is_main && return_words)
        _constant(&gen, 0, 0, return_words);
    fprintf(stream, "    ret\n");
    if (fclose(stream))
        error("cannot finish function output: %s", strerror(errno));

    char *symbol = _function_name(fn->name);
    fprintf(out, "\n.func %s, args=%d, regs=%d, returns=%d\n", symbol, args, gen.regs, return_words);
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
