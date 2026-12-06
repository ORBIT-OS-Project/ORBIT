/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: MIT
 */

#include "object.h"
#include <oasm_fragment.h>

enum { WORD_BYTES = 4, FRAME_ALIGN_WORDS = 2 };

typedef struct
{
    uint32_t target;
} label_t;

typedef struct _branch_fixup
{
    struct _branch_fixup *next;
    uint32_t operand;
    label_t *label;
} branch_fixup_t;

typedef struct
{
    mem_arena_t arena;
    function_t *function;
    hash_map_t labels;
    branch_fixup_t *fixups;
    int first_temp;
    int regs;
    int return_words;
} codegen_t;

static void _expr(codegen_t *gen, node_t *node, int dst);
static void _stmt(codegen_t *gen, node_t *node);

static void _reserve(codegen_t *gen, int reg)
{
    gen->regs = MAX(gen->regs, reg + 1);
}

static void _word(codegen_t *gen, uint32_t word)
{
    function_t *fn = gen->function;
    if (fn->code_count == UINT32_MAX / WORD_BYTES)
        error("ORBIT function is too large: %s", fn->name);
    if (fn->code_count == fn->code_capacity)
        fn->code = object_grow(fn->code, &fn->code_capacity, sizeof(*fn->code));
    fn->code[fn->code_count++] = word;
}

static void _unary(codegen_t *gen, uint32_t op, uint32_t src, uint32_t dst)
{
    _word(gen, op);
    _word(gen, src);
    _word(gen, dst);
}

static void _imm(codegen_t *gen, uint32_t value, int dst)
{
    _unary(gen, VM_OPCODE_MOVIR, value, dst);
}

static void _constant(codegen_t *gen, uint64_t value, int dst, int words)
{
    if (words == 2) {
        _word(gen, VM_OPCODE_MOVIRL);
        _word(gen, (uint32_t) value);
        _word(gen, (uint32_t) (value >> 32));
        _word(gen, dst);
    } else {
        _imm(gen, (uint32_t) value, dst);
    }
}

static void _move(codegen_t *gen, int src, int dst, int words)
{
    if (src != dst)
        _unary(gen, words == 2 ? VM_OPCODE_MOVRRL : VM_OPCODE_MOVRR, src, dst);
}

static void _binary(codegen_t *gen, uint32_t op, int lhs, int rhs, int dst)
{
    _unary(gen, op, lhs, rhs);
    _word(gen, dst);
}

static label_t *_label(codegen_t *gen)
{
    label_t *label = mem_arena_alloc(&gen->arena, sizeof(*label));
    if (!label)
        error("out of memory emitting ORBIT bytecode");
    label->target = UINT32_MAX;
    return label;
}

static label_t *_source_label(codegen_t *gen, char *name)
{
    label_t *label = hashmap_get(&gen->labels, name);
    if (!label) {
        label = _label(gen);
        hashmap_put(&gen->labels, name, label);
    }
    return label;
}

static void _place(codegen_t *gen, label_t *label)
{
    label->target = gen->function->code_count;
}

static void _branch_target(codegen_t *gen, label_t *label)
{
    branch_fixup_t *fixup = mem_arena_alloc(&gen->arena, sizeof(*fixup));
    if (!fixup)
        error("out of memory emitting ORBIT bytecode");
    *fixup
        = (branch_fixup_t){.next = gen->fixups, .operand = gen->function->code_count, .label = label};
    gen->fixups = fixup;
    _word(gen, 0);
}

static void _jump(codegen_t *gen, label_t *label)
{
    _word(gen, VM_OPCODE_JUMP);
    _branch_target(gen, label);
}

static void _branch(codegen_t *gen, int reg, bool when_true, label_t *label)
{
    _unary(gen, when_true ? VM_OPCODE_JNERI : VM_OPCODE_JERI, reg, 0);
    _branch_target(gen, label);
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

static node_t *_register_source(node_t *node)
{
    while (node->kind == NODE_CAST && _is_scalar(node->ty) && node->ty->size >= WORD_BYTES
           && _is_scalar(node->lhs->ty) && node->lhs->ty->size >= WORD_BYTES
           && _words(node->ty) == _words(node->lhs->ty))
        node = node->lhs;
    return node;
}

static int _local_register(node_t *node)
{
    node = _register_source(node);
    if (node->kind == NODE_VAR && node->var->is_local && _is_scalar(node->ty)
        && node->ty->size >= WORD_BYTES)
        return node->var->offset;
    return -1;
}

static node_t *_low_word_source(node_t *node)
{
    while (node->kind == NODE_CAST && _is_scalar(node->ty) && node->ty->size >= WORD_BYTES
           && _is_scalar(node->lhs->ty) && node->lhs->ty->size >= WORD_BYTES)
        node = node->lhs;
    return node;
}

static int _word_register(codegen_t *gen, node_t *node, int dst)
{
    int src = _local_register(node);
    if (src < 0) {
        _expr(gen, node, dst);
        src = dst;
    }
    if (_words(node->ty) == 1)
        return src;
    _reserve(gen, dst);
    _unary(gen, VM_OPCODE_ULTOU, src, dst);
    return dst;
}

static int _pointer_offset(codegen_t *gen, node_t *node, int dst)
{
    node = _low_word_source(node);
    if (node->kind == NODE_MUL) {
        node_t *scale = _low_word_source(node->rhs);
        if (scale->kind == NODE_NUM) {
            node_t *index = _low_word_source(node->lhs);
            int reg = _word_register(gen, index, dst);
            if ((uint32_t) scale->val == 1u)
                return reg;
            _reserve(gen, dst + 1);
            _imm(gen, (uint32_t) scale->val, dst + 1);
            _binary(gen, VM_OPCODE_MUL, reg, dst + 1, dst);
            return dst;
        }
    }
    return _word_register(gen, node, dst);
}

static void _truth(codegen_t *gen, node_t *node, int reg)
{
    _expr(gen, node, reg);
    if (_words(node->ty) == 2)
        _binary(gen, VM_OPCODE_OR, reg, reg + 1, reg);
}

static void _condition(codegen_t *gen, node_t *node, int tmp, bool when_true, label_t *target)
{
    if (node->kind == NODE_NOT) {
        _condition(gen, node->lhs, tmp, !when_true, target);
        return;
    }
    if (node->kind == NODE_LOGAND || node->kind == NODE_LOGOR) {
        bool short_value = node->kind == NODE_LOGOR;
        label_t *skip = short_value == when_true ? target : _label(gen);
        _condition(gen, node->lhs, tmp, short_value, skip);
        _condition(gen, node->rhs, tmp, when_true, target);
        if (skip != target)
            _place(gen, skip);
        return;
    }
    bool equal = node->kind == NODE_EQ || node->kind == NODE_NE;
    if ((!equal && node->kind != NODE_LT && node->kind != NODE_LE) || !_is_scalar(node->lhs->ty)
        || !_is_scalar(node->rhs->ty) || _words(node->lhs->ty) != 1 || _words(node->rhs->ty) != 1) {
        _truth(gen, node, tmp);
        _branch(gen, tmp, when_true, target);
        return;
    }

    node_t *right_source = _register_source(node->rhs);
    bool immediate = right_source->kind == NODE_NUM;
    bool unsigned_cmp = node->lhs->ty->is_unsigned;
    int left = _local_register(node->lhs);
    int right_reg = _local_register(node->rhs);
    if (left < 0 || (!immediate && right_reg < 0)) {
        _expr(gen, node->lhs, tmp);
        left = tmp;
    }
    uint32_t right;
    if (immediate)
        right = (uint32_t) right_source->val;
    else {
        if (right_reg < 0) {
            right_reg = tmp + 1;
            _expr(gen, node->rhs, right_reg);
        }
        right = (uint32_t) right_reg;
    }

    uint32_t opcode;
    if (equal) {
        bool match = (node->kind == NODE_EQ) == when_true;
        opcode = immediate ? (match ? VM_OPCODE_JERI : VM_OPCODE_JNERI)
                           : (match ? VM_OPCODE_JERR : VM_OPCODE_JNERR);
    } else {
        bool strict = node->kind == NODE_LT;
        if (!immediate && !when_true) {
            uint32_t swap = right;
            right = (uint32_t) left;
            left = (int) swap;
            strict = !strict;
        }
        if (!immediate)
            opcode = strict ? (unsigned_cmp ? VM_OPCODE_JLTURR : VM_OPCODE_JLTRR)
                            : (unsigned_cmp ? VM_OPCODE_JLEURR : VM_OPCODE_JLERR);
        else if (when_true)
            opcode = strict ? (unsigned_cmp ? VM_OPCODE_JLTURI : VM_OPCODE_JLTRI)
                            : (unsigned_cmp ? VM_OPCODE_JLEURI : VM_OPCODE_JLERI);
        else
            opcode = strict ? (unsigned_cmp ? VM_OPCODE_JGEURI : VM_OPCODE_JGERI)
                            : (unsigned_cmp ? VM_OPCODE_JGTURI : VM_OPCODE_JGTRI);
    }
    _unary(gen, opcode, (uint32_t) left, right);
    _branch_target(gen, target);
}

static void _cast_integer(codegen_t *gen, type_t *from, type_t *to, int dst)
{
    int tmp = dst + 1;
    if (to->kind == TYPE_BOOL) {
        if (_words(from) == 2)
            _binary(gen, VM_OPCODE_OR, dst, dst + 1, dst);
        _reserve(gen, tmp);
        _imm(gen, 0, tmp);
        _binary(gen, VM_OPCODE_NE, dst, tmp, dst);
        return;
    }

    if (_words(to) == 2 && _words(from) == 1) {
        bool sign = is_integer(from) && !from->is_unsigned && from->kind != TYPE_BOOL;
        _reserve(gen, dst + 1);
        _unary(gen, sign ? VM_OPCODE_ITOL : VM_OPCODE_UTOUL, dst, dst);
        return;
    }
    if (_words(to) == 1 && _words(from) == 2)
        _unary(gen, VM_OPCODE_ULTOU, dst, dst);

    if (to->size >= 4)
        return;

    _reserve(gen, tmp);
    uint32_t sign = UINT32_C(1) << (to->size * 8 - 1);
    _imm(gen, 2 * sign - 1, tmp);
    _binary(gen, VM_OPCODE_AND, dst, tmp, dst);
    if (!to->is_unsigned) {
        _imm(gen, sign, tmp);
        _binary(gen, VM_OPCODE_XOR, dst, tmp, dst);
        _binary(gen, VM_OPCODE_SUB, dst, tmp, dst);
    }
}

static void _global_address(codegen_t *gen, node_t *node, int dst)
{
    obj_t *var = node->var;
    if (var->is_tls || var->is_function)
        error_tok(node->tok, "unsupported ORBIT address: %s", var->name);

    function_t *fn = gen->function;
    if (fn->ref_count == fn->ref_capacity)
        fn->refs = object_grow(fn->refs, &fn->ref_capacity, sizeof(*fn->refs));
    fn->refs[fn->ref_count++] = (data_ref_t){
        .name = var->name,
        .offset = fn->code_count + 1,
        .is_local = var->is_static,
        .is_literal = var->is_string_literal,
    };
    _imm(gen, 0, dst);
    if (!var->is_string_literal) {
        int base = dst + 1;
        _reserve(gen, base);
        _unary(gen, VM_OPCODE_MOVGR, DATA_BASE_REGISTER, base);
        _binary(gen, VM_OPCODE_ADD, base, dst, dst);
    }
}

static void _address(codegen_t *gen, node_t *node, int dst)
{
    _reserve(gen, dst);
    switch (node->kind) {
    case NODE_VAR:
        if (node->var->is_local)
            _unary(gen, VM_OPCODE_ADDR, node->var->offset, dst);
        else
            _global_address(gen, node, dst);
        return;
    case NODE_DEREF:
        _expr(gen, node->lhs, dst);
        return;
    case NODE_COMMA:
        _expr(gen, node->lhs, dst);
        _address(gen, node->rhs, dst);
        return;
    case NODE_MEMBER:
        _address(gen, node->lhs, dst);
        if (node->member->offset != 0) {
            int offset = dst + 1;
            _reserve(gen, offset);
            _imm(gen, (uint32_t) node->member->offset, offset);
            _binary(gen, VM_OPCODE_ADD, dst, offset, dst);
        }
        return;
    default:
        error_tok(node->tok, "unsupported lvalue for ORBIT code generation");
    }
}

static int _memory_offset(codegen_t *gen, node_t *node, int base, int offset)
{
    if (node->ty->size != 2 && node->kind == NODE_DEREF && node->lhs->kind == NODE_ADD
        && node->lhs->ty->kind == TYPE_PTR) {
        _expr(gen, node->lhs->lhs, base);
        return _pointer_offset(gen, node->lhs->rhs, offset);
    }
    _address(gen, node, base);
    _reserve(gen, offset);
    _imm(gen, 0, offset);
    return offset;
}

static void _load(codegen_t *gen, node_t *node, int dst)
{
    type_t *ty = node->ty;
    int offset = _memory_offset(gen, node, dst, dst + _words(ty));
    switch (ty->size) {
    case 1:
        _binary(gen, VM_OPCODE_ORATB, dst, offset, dst);
        break;
    case 2: {
        int high = offset + 1;
        _reserve(gen, high);
        _imm(gen, 1, offset);
        _binary(gen, VM_OPCODE_ORATB, dst, offset, high);
        _imm(gen, 0, offset);
        _binary(gen, VM_OPCODE_ORATB, dst, offset, dst);
        _imm(gen, 8, offset);
        _binary(gen, VM_OPCODE_SHL, high, offset, high);
        _binary(gen, VM_OPCODE_OR, dst, high, dst);
        break;
    }
    case 4:
        _binary(gen, VM_OPCODE_ORAT, dst, offset, dst);
        break;
    case 8:
        _binary(gen, VM_OPCODE_ORATL, dst, offset, dst);
        break;
    default:
        UNREACHABLE();
    }
    if (ty->kind == TYPE_BOOL || (ty->size < WORD_BYTES && !ty->is_unsigned))
        _cast_integer(gen, ty, ty, dst);
}

static void _store(codegen_t *gen, node_t *node, int addr, int src)
{
    int offset = _memory_offset(gen, node, addr, addr + 1);
    switch (node->ty->size) {
    case 1:
        _binary(gen, VM_OPCODE_OWATB, addr, offset, src);
        return;
    case 2: {
        int high = offset + 1;
        _reserve(gen, high);
        _binary(gen, VM_OPCODE_OWATB, addr, offset, src);
        _imm(gen, 8, offset);
        _binary(gen, VM_OPCODE_SHR, src, offset, high);
        _imm(gen, 1, offset);
        _binary(gen, VM_OPCODE_OWATB, addr, offset, high);
        return;
    }
    case 4:
        _binary(gen, VM_OPCODE_OWAT, addr, offset, src);
        return;
    case 8:
        _binary(gen, VM_OPCODE_OWATL, addr, offset, src);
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
    _unary(gen, VM_OPCODE_ADDR, local->offset, dst);
    _imm(gen, (uint32_t) words * WORD_BYTES, offset);
    _imm(gen, 0, zero);
    _imm(gen, WORD_BYTES, step);
    label_t *loop = _label(gen);
    _place(gen, loop);
    _binary(gen, VM_OPCODE_SUB, offset, step, offset);
    _binary(gen, VM_OPCODE_OWAT, dst, offset, zero);
    _branch(gen, offset, true, loop);
}

static uint32_t _binary_opcode(node_t *node, int words)
{
    bool wide = words == 2;
    bool is_unsigned = node->lhs->ty->is_unsigned;
    switch (node->kind) {
    case NODE_ADD:
        return wide ? VM_OPCODE_ADDL : VM_OPCODE_ADD;
    case NODE_SUB:
        return wide ? VM_OPCODE_SUBL : VM_OPCODE_SUB;
    case NODE_MUL:
        return wide ? VM_OPCODE_MULL : VM_OPCODE_MUL;
    case NODE_DIV:
        if (wide)
            return is_unsigned ? VM_OPCODE_DIVUL : VM_OPCODE_DIVL;
        return is_unsigned ? VM_OPCODE_DIVU : VM_OPCODE_DIVI;
    case NODE_MOD:
        if (wide)
            return is_unsigned ? VM_OPCODE_MODUL : VM_OPCODE_MODL;
        return is_unsigned ? VM_OPCODE_MODU : VM_OPCODE_MODI;
    case NODE_BITAND:
        return wide ? VM_OPCODE_ANDL : VM_OPCODE_AND;
    case NODE_BITOR:
        return wide ? VM_OPCODE_ORL : VM_OPCODE_OR;
    case NODE_BITXOR:
        return wide ? VM_OPCODE_XORL : VM_OPCODE_XOR;
    case NODE_SHL:
        return wide ? VM_OPCODE_SHLL : VM_OPCODE_SHL;
    case NODE_SHR:
        return wide ? VM_OPCODE_SHRL : VM_OPCODE_SHR;
    case NODE_EQ:
        return VM_OPCODE_EQ;
    case NODE_NE:
        return VM_OPCODE_NE;
    case NODE_LT:
        if (wide)
            return is_unsigned ? VM_OPCODE_LTUL : VM_OPCODE_LTL;
        return is_unsigned ? VM_OPCODE_LTU : VM_OPCODE_LTI;
    case NODE_LE:
        if (wide)
            return is_unsigned ? VM_OPCODE_LTEUL : VM_OPCODE_LTEL;
        return is_unsigned ? VM_OPCODE_LTEU : VM_OPCODE_LTEI;
    default:
        UNREACHABLE();
    }
}

static void _binary_expr(codegen_t *gen, node_t *node, int tmp, int dst)
{
    int words = _words(node->lhs->ty);
    int rhs = tmp + words;
    uint32_t op = _binary_opcode(node, words);
    if (node->ty->kind == TYPE_PTR && (node->kind == NODE_ADD || node->kind == NODE_SUB)) {
        _expr(gen, node->lhs, tmp);
        rhs = _pointer_offset(gen, node->rhs, rhs);
        _binary(gen, op, tmp, rhs, dst);
        return;
    }

    bool shift = node->kind == NODE_SHL || node->kind == NODE_SHR;
    bool signed_shift = node->kind == NODE_SHR && !node->lhs->ty->is_unsigned;
    bool wide_compare = words == 2 && (node->kind == NODE_EQ || node->kind == NODE_NE);
    if (!signed_shift && !wide_compare) {
        int left = _local_register(node->lhs);
        int right = _local_register(node->rhs);
        if (left < 0 || (right < 0 && _register_source(node->rhs)->kind != NODE_NUM)) {
            _expr(gen, node->lhs, tmp);
            left = tmp;
        }
        if (shift && _words(node->rhs->ty) == 2)
            right = _word_register(gen, node->rhs, rhs);
        else if (right < 0) {
            _expr(gen, node->rhs, rhs);
            right = rhs;
        }
        _binary(gen, op, left, right, dst);
        return;
    }

    _expr(gen, node->lhs, tmp);
    if (signed_shift) {
        int right = _word_register(gen, node->rhs, rhs);
        int sign = rhs + 1;
        int zero = sign + words;
        uint32_t xor = words == 2 ? VM_OPCODE_XORL : VM_OPCODE_XOR;
        _reserve(gen, zero + words - 1);
        _constant(gen, 0, zero, words);
        _binary(gen, words == 2 ? VM_OPCODE_LTL : VM_OPCODE_LTI, tmp, zero, sign);
        if (words == 2)
            _unary(gen, VM_OPCODE_UTOUL, sign, sign);
        _binary(gen, words == 2 ? VM_OPCODE_SUBL : VM_OPCODE_SUB, zero, sign, sign);
        _binary(gen, xor, tmp, sign, tmp);
        _binary(gen, op, tmp, right, tmp);
        _binary(gen, xor, tmp, sign, dst);
        return;
    }

    _expr(gen, node->rhs, rhs);
    if (wide_compare) {
        _binary(gen, VM_OPCODE_XORL, tmp, rhs, tmp);
        _binary(gen, VM_OPCODE_OR, tmp, tmp + 1, tmp);
        _imm(gen, 0, rhs);
    }
    _binary(gen, op, tmp, rhs, dst);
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
    function_t *fn = gen->function;
    if (fn->call_count == fn->call_capacity)
        fn->calls = object_grow(fn->calls, &fn->call_capacity, sizeof(*fn->calls));
    fn->calls[fn->call_count] = (call_ref_t){
        .name = callee->var->name,
        .args = reg - base,
        .returns = node->ty->kind == TYPE_VOID ? 0 : _words(node->ty),
        .is_local = callee->var->is_static,
    };
    _word(gen, VM_OPCODE_CALL);
    _word(gen, fn->call_count++);
    _word(gen, base);
    if (node->ty->kind != TYPE_VOID)
        _move(gen, base, dst, _words(node->ty));
}

static void _expr(codegen_t *gen, node_t *node, int dst)
{
    if (node->kind == NODE_COMMA) {
        _expr(gen, node->lhs, dst);
        _expr(gen, node->rhs, dst);
        return;
    }
    if (node->kind == NODE_ASSIGN && node->ty
        && (node->ty->kind == TYPE_STRUCT || node->ty->kind == TYPE_UNION)) {
        _address(gen, node->lhs, dst);
        if (node->ty->size > 0) {
            int src = dst + 1;
            int size = dst + 2;
            _reserve(gen, size);
            _address(gen, node->rhs, src);
            _imm(gen, (uint32_t) node->ty->size, size);
            _binary(gen, VM_OPCODE_COPY, dst, src, size);
        }
        return;
    }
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
        if (node->ty->kind == TYPE_ARRAY || !node->var->is_local) {
            if (node->ty->kind == TYPE_ARRAY)
                _address(gen, node, dst);
            else
                _load(gen, node, dst);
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
    case NODE_MEMBER:
        if (node->ty->kind == TYPE_ARRAY)
            _address(gen, node, dst);
        else
            _load(gen, node, dst);
        return;
    case NODE_MEMZERO:
        _zero_local(gen, node->var, dst);
        return;
    case NODE_ASSIGN:
        _expr(gen, node->rhs, dst);
        if (node->lhs->kind == NODE_VAR && node->lhs->var->is_local) {
            _move(gen, dst, node->lhs->var->offset, words);
        } else {
            int addr = dst + words;
            _store(gen, node->lhs, addr, dst);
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
        _binary(gen, words == 2 ? VM_OPCODE_SUBL : VM_OPCODE_SUB, dst + words, dst, dst);
        return;
    case NODE_NOT:
        _truth(gen, node->lhs, dst);
        _reserve(gen, dst + 1);
        _imm(gen, 0, dst + 1);
        _binary(gen, VM_OPCODE_EQ, dst, dst + 1, dst);
        return;
    case NODE_BITNOT:
        _expr(gen, node->lhs, dst);
        _unary(gen, words == 2 ? VM_OPCODE_NOTL : VM_OPCODE_NOT, dst, dst);
        return;
    case NODE_FUNCALL:
        _call(gen, node, dst);
        return;
    case NODE_LOGAND:
    case NODE_LOGOR: {
        bool is_or = node->kind == NODE_LOGOR;
        label_t *short_circuit = _label(gen);
        label_t *end = _label(gen);
        _condition(gen, node->lhs, dst, is_or, short_circuit);
        _condition(gen, node->rhs, dst, is_or, short_circuit);
        _imm(gen, !is_or, dst);
        _jump(gen, end);
        _place(gen, short_circuit);
        _imm(gen, is_or, dst);
        _place(gen, end);
        return;
    }
    case NODE_COND: {
        label_t *otherwise = _label(gen);
        label_t *end = _label(gen);
        _condition(gen, node->cond, dst, false, otherwise);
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
        _binary_expr(gen, node, dst, dst);
        return;
    default:
        error_tok(node->tok, "unsupported expression for ORBIT code generation");
    }
}

static int _assemble(node_t *node, mem_arena_t *arena)
{
    enum { MAX_REGS = (VM_HEAP_BASE - VM_STACK_BASE) / WORD_BYTES };
    vm_emitter_t scratch = {0};
    oasm_fragment_t fragment;
    mem_arena_init(&scratch.arena, oasm_host_allocator());
    oasm_status_t status = oasm_assemble_fragment(node->asm_str, MAX_REGS, &scratch, &fragment);
    if (status.status != OASM_OK)
        error_tok(
            node->tok, "inline assembly at %zu:%zu: %s", status.line, status.column, status.message);

    vm_emit_block_t *end = fragment.end;
    uint32_t offset = 0;
    for (vm_emit_block_t *block = fragment.first; block; block = block->next) {
        block->location = offset;
        offset += block->type == VM_EMIT_DWORD ? 2 : 1;
    }
    node->asm_words = end->location;
    if (!node->asm_words) {
        free_vm_emitter(&scratch);
        return 0;
    }
    node->asm_code = mem_arena_alloc(arena, (size_t) node->asm_words * sizeof(uint32_t));
    if (!node->asm_code)
        error("out of memory emitting inline assembly");

    int regs = 0;
    vm_emit_block_t *block = fragment.first;
    uint32_t *out = node->asm_code;
    while (block != end) {
        uint32_t opcode = block->data.word;
        if (opcode == VM_OPCODE_CALLR || opcode == VM_OPCODE_JUMPR || opcode == VM_OPCODE_JITR)
            error_tok(node->tok, "inline assembly cannot use indirect calls or jumps");
        *out++ = opcode;
        block = block->next;
        for (const char *operand = object_operands(opcode); *operand; operand++) {
            if (*operand == 'a') {
                if (block->type != VM_EMIT_ADDRESS)
                    error_tok(node->tok, "inline assembly jumps require a local label");
                *out++ = block->data.address.address->location;
            } else if (*operand == 'q') {
                *out++ = (uint32_t) block->data.dword;
                *out++ = (uint32_t) (block->data.dword >> 32);
            } else {
                uint32_t word = block->data.word;
                if (*operand == 'r' || *operand == 'R')
                    regs = MAX(regs, (int) word + (*operand == 'R' ? 2 : 1));
                *out++ = word;
            }
            block = block->next;
        }
    }
    free_vm_emitter(&scratch);
    return regs;
}

static int _prepare_asm(node_t *node, mem_arena_t *arena)
{
    if (!node)
        return 0;
    switch (node->kind) {
    case NODE_ASM:
        return _assemble(node, arena);
    case NODE_BLOCK: {
        int regs = 0;
        for (node_t *item = node->body; item; item = item->next) {
            int item_regs = _prepare_asm(item, arena);
            regs = MAX(regs, item_regs);
        }
        return regs;
    }
    case NODE_IF: {
        int then_regs = _prepare_asm(node->then, arena);
        int else_regs = _prepare_asm(node->els, arena);
        return MAX(then_regs, else_regs);
    }
    case NODE_FOR:
    case NODE_DO:
        return _prepare_asm(node->then, arena);
    case NODE_LABEL:
        return _prepare_asm(node->lhs, arena);
    default:
        return 0;
    }
}

static void _emit_asm(codegen_t *gen, node_t *node)
{
    uint32_t base = gen->function->code_count;
    for (uint32_t i = 0; i < node->asm_words;) {
        uint32_t opcode = node->asm_code[i++];
        _word(gen, opcode);
        for (const char *operand = object_operands(opcode); *operand; operand++) {
            uint32_t word = node->asm_code[i++];
            _word(gen, *operand == 'a' ? base + word : word);
            if (*operand == 'q')
                _word(gen, node->asm_code[i++]);
        }
    }
}

static void _discard_expression(codegen_t *gen, node_t *node, int tmp)
{
    if (node->kind == NODE_CAST && (node->ty->kind == TYPE_VOID || _is_scalar(node->ty))
        && _is_scalar(node->lhs->ty)) {
        _discard_expression(gen, node->lhs, tmp);
        return;
    }
    if ((node->kind == NODE_ADD || node->kind == NODE_SUB) && _is_scalar(node->ty)
        && _is_scalar(node->rhs->ty) && _register_source(node->rhs)->kind == NODE_NUM) {
        _discard_expression(gen, node->lhs, tmp);
        return;
    }
    if (node->kind == NODE_ASSIGN && _is_scalar(node->ty)) {
        int dst = node->lhs->kind == NODE_VAR ? _local_register(node->lhs) : -1;
        node_t *rhs = _register_source(node->rhs);
        if (dst >= 0) {
            int src = _local_register(rhs);
            if (src >= 0) {
                _move(gen, src, dst, _words(node->ty));
                return;
            }
            if (rhs->kind == NODE_NUM) {
                _constant(gen, rhs->val, dst, _words(node->ty));
                return;
            }
            if (rhs->kind == NODE_ADD || rhs->kind == NODE_SUB) {
                node_t *step = _register_source(rhs->rhs);
                if (is_integer(node->ty) && _local_register(rhs->lhs) == dst
                    && step->kind == NODE_NUM && (step->val == 1 || step->val == -1)) {
                    bool increment = (rhs->kind == NODE_ADD) == (step->val == 1);
                    if (_words(node->ty) == 2)
                        _word(gen, increment ? VM_OPCODE_INCL : VM_OPCODE_DECL);
                    else
                        _word(gen, increment ? VM_OPCODE_INC : VM_OPCODE_DEC);
                    _word(gen, dst);
                } else {
                    _binary_expr(gen, rhs, tmp, dst);
                }
                return;
            }
        }
        if ((node->lhs->kind != NODE_VAR || !node->lhs->var->is_local) && is_integer(node->ty)
            && node->ty->kind != TYPE_BOOL && node->ty->size < WORD_BYTES && rhs->kind == NODE_CAST
            && _is_scalar(rhs->lhs->ty) && _words(rhs->lhs->ty) == 1) {
            _expr(gen, rhs->lhs, tmp);
            _store(gen, node->lhs, tmp + 1, tmp);
            return;
        }
    }
    _expr(gen, node, tmp);
}

static void _stmt(codegen_t *gen, node_t *node)
{
    int tmp = gen->first_temp;
    switch (node->kind) {
    case NODE_BLOCK:
        for (node_t *item = node->body; item; item = item->next)
            _stmt(gen, item);
        return;
    case NODE_ASM:
        _emit_asm(gen, node);
        return;
    case NODE_EXPR_STMT:
        _discard_expression(gen, node->lhs, tmp);
        return;
    case NODE_RETURN:
        if (node->lhs) {
            _expr(gen, node->lhs, tmp);
            if (gen->return_words)
                _move(gen, tmp, 0, gen->return_words);
        }
        _word(gen, VM_OPCODE_RET);
        return;
    case NODE_IF: {
        label_t *otherwise = _label(gen);
        label_t *end = node->els ? _label(gen) : otherwise;
        _condition(gen, node->cond, tmp, false, otherwise);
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
        label_t *start = _label(gen);
        label_t *cont = _source_label(gen, node->cont_label);
        label_t *end = _source_label(gen, node->brk_label);
        if (node->init)
            _stmt(gen, node->init);
        label_t *condition = node->kind == NODE_FOR && node->cond ? _label(gen) : NULL;
        if (condition != NULL)
            _jump(gen, condition);
        _place(gen, start);
        _stmt(gen, node->then);
        _place(gen, cont);
        if (node->inc)
            _discard_expression(gen, node->inc, tmp);
        if (condition != NULL)
            _place(gen, condition);
        if (node->cond)
            _condition(gen, node->cond, tmp, true, start);
        else
            _jump(gen, start);
        _place(gen, end);
        return;
    }
    case NODE_GOTO:
        _jump(gen, _source_label(gen, node->unique_label));
        return;
    case NODE_LABEL:
        _place(gen, _source_label(gen, node->unique_label));
        _stmt(gen, node->lhs);
        return;
    default:
        error_tok(node->tok, "unsupported statement for ORBIT code generation");
    }
}

static bool _main_parameters(obj_t *params)
{
    if (!params->next || params->next->next || params->ty->kind != TYPE_INT
        || params->ty->is_unsigned)
        return false;
    type_t *argv = params->next->ty;
    return argv->kind == TYPE_PTR && argv->base->kind == TYPE_PTR
           && argv->base->base->kind == TYPE_CHAR && !argv->base->base->is_unsigned;
}

static void _function(obj_t *fn, function_t *function)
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

    bool is_main = !fn->is_static && !strcmp(fn->name, "main");
    if (is_main && fn->params) {
        if (!_main_parameters(fn->params))
            error_tok(fn->ty->name, "ORBIT main must take no arguments or (int argc, char **argv)");
        function->takes_main_args = true;
    }

    int return_words = result->kind == TYPE_VOID ? 0 : _words(result);
    codegen_t gen = {.function = function, .return_words = return_words};
    mem_arena_init(&gen.arena, oasm_host_allocator());
    int asm_regs = _prepare_asm(fn->body, &gen.arena);
    int next_reg = MAX(MAX(args, return_words), asm_regs);
    for (obj_t *local = fn->locals; local; local = local->next) {
        if (local == fn->alloca_bottom)
            continue;
        if (local->align > WORD_BYTES * FRAME_ALIGN_WORDS)
            error_tok(fn->ty->name, "over-aligned locals are unsupported in ORBIT code generation");
        next_reg = align_to(next_reg, MAX(1, local->align / WORD_BYTES));
        local->offset = next_reg;
        next_reg += _object_words(local->ty);
    }

    gen.first_temp = next_reg;
    gen.regs = next_reg;

    int incoming = 0;
    for (obj_t *param = fn->params; param; param = param->next) {
        int words = _words(param->ty);
        _move(&gen, incoming, param->offset, words);
        incoming += words;
    }

    _stmt(&gen, fn->body);
    if (is_main && return_words)
        _constant(&gen, 0, 0, return_words);
    _word(&gen, VM_OPCODE_RET);

    for (branch_fixup_t *fixup = gen.fixups; fixup; fixup = fixup->next) {
        if (fixup->label->target >= function->code_count)
            UNREACHABLE();
        function->code[fixup->operand] = fixup->label->target;
    }
    free(gen.labels.buckets);
    mem_arena_deinit(&gen.arena);
    function->args = args;
    function->regs = gen.regs;
    function->returns = return_words;
}

static void _wide_literal(data_symbol_t *data, uint32_t width)
{
    char *bytes = malloc(data->size);
    if (!bytes)
        error("out of memory generating ORBIT literal");

    size_t capacity = 0;
    for (uint32_t at = 0; at < data->size; at += width) {
        uint32_t value;
        if (width == 2u) {
            uint16_t unit;
            memcpy(&unit, data->init + at, sizeof(unit));
            value = unit;
        } else {
            memcpy(&value, data->init + at, sizeof(value));
        }
        for (uint32_t i = 0; i < width; i++)
            bytes[at + i] = (char) (value >> (8u * i));
        if (width == 4u && value != 0u) {
            if (data->field_count == capacity)
                data->fields = object_grow(data->fields, &capacity, sizeof(*data->fields));
            data->fields[data->field_count++] = (vm_const_field_t){at, width};
        }
    }
    data->init = bytes;
}

static void _data_symbols(obj_t *prog, object_t *object)
{
    hash_map_t symbols = {};
    for (obj_t *var = prog; var; var = var->next)
        hashmap_put(&symbols, var->name, var);

    data_symbol_t **next = &object->data;
    for (obj_t *var = prog; var; var = var->next) {
        if (var->is_function || !var->is_definition || var->is_tls)
            continue;
        if (var->ty->size < 0)
            error("incomplete ORBIT data definition: %s", var->name);

        data_symbol_t *data = calloc(1, sizeof(*data));
        if (!data)
            error("out of memory generating ORBIT data");
        data->object = object;
        data->name = var->name;
        data->size = var->ty->size;
        data->align = var->align;
        data->is_local = var->is_static;
        data->is_literal = var->is_string_literal;
        data->init = var->init_data;
        if (data->is_literal && var->ty->base->size > 1)
            _wide_literal(data, var->ty->base->size);
        size_t ref_capacity = 0, field_capacity = data->field_count;
        for (relocation_t *rel = var->rel; rel; rel = rel->next) {
            if (rel->label == NULL) {
                if (data->field_count == field_capacity)
                    data->fields = object_grow(data->fields, &field_capacity, sizeof(*data->fields));
                data->fields[data->field_count++] = (vm_const_field_t){rel->offset, rel->width};
                continue;
            }
            char *name = *rel->label;
            if (!name)
                error("unsupported initializer relocation in %s", var->name);
            obj_t *target = hashmap_get(&symbols, name);
            if (data->ref_count == ref_capacity)
                data->refs = object_grow(data->refs, &ref_capacity, sizeof(*data->refs));
            data->refs[data->ref_count++] = (data_ref_t){
                .name = name,
                .offset = rel->offset,
                .addend = (uint32_t) rel->addend,
                .width = rel->width,
                .is_local = target && target->is_static,
            };
        }
        *next = data;
        next = &data->next;
    }
    free(symbols.buckets);
}

void codegen(obj_t *prog, object_t *object)
{
    _data_symbols(prog, object);
    function_t **next = &object->functions;
    for (obj_t *fn = prog; fn; fn = fn->next) {
        if (!fn->is_function || !fn->is_definition || !fn->is_live)
            continue;
        function_t *function = calloc(1, sizeof(*function));
        if (!function)
            error("out of memory generating ORBIT code");
        function->name = fn->name;
        function->is_local = fn->is_static;
        function->object = object;
        _function(fn, function);
        *next = function;
        next = &function->next;
    }
}
