/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#include <ctype.h>
#include <errno.h>
#include <oasm.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static const char *_symbol_name(const ast_t *node)
{
    return node->type == AST_NODE_FUNC ? node->data.function.name : node->data.binding.name;
}

static const ast_t *_symbol(const ast_program_t *program, const char *name)
{
    for (const ast_t *node = program->first; node != NULL; node = node->next_sibling) {
        if (strcmp(_symbol_name(node), name) == 0)
            return node;
    }
    return NULL;
}

static vm_emit_block_t *_block(const ast_program_t *program, vm_emitter_t *app, const ast_t *target)
{
    size_t index = target->type == AST_NODE_CONST ? 2 : 0;
    vm_emit_block_type_t type = target->type == AST_NODE_CONST ? VM_EMIT_CONSTANT
                                                               : VM_EMIT_FUNCTION;
    for (const ast_t *node = program->first; node != target; node = node->next_sibling) {
        if (node->type == target->type)
            index++;
    }
    for (vm_emit_block_t *block = app->header->next; block != NULL; block = block->next) {
        if (block->type == type && index-- == 0)
            return block;
    }
    return NULL;
}

static const ast_t *_constant(const ast_program_t *program, const ast_t *operand)
{
    const ast_t *symbol;
    if (operand->type != AST_NODE_IDENTIFIER)
        return NULL;
    symbol = _symbol(program, operand->data.text);
    return symbol != NULL && symbol->type == AST_NODE_CONST ? symbol : NULL;
}

static const ast_t *_resolve_value(const ast_program_t *program, const ast_t *value, size_t remaining)
{
    const ast_t *symbol;
    if (value == NULL || value->type != AST_NODE_IDENTIFIER)
        return value;
    if (remaining == 0)
        return NULL;
    symbol = _symbol(program, value->data.text);
    if (symbol == NULL || symbol->type != AST_NODE_EQU)
        return NULL;
    return _resolve_value(program, symbol->data.binding.value, remaining - 1);
}

static bool _number(
    const ast_program_t *program, const ast_t *operand, unsigned int bits, uint64_t *out)
{
    const ast_t *value = _resolve_value(program, operand, 64);
    if (value == NULL)
        return false;
    if (value->type == AST_NODE_FLOAT) {
        char *end;
        errno = 0;
        double real = strtod(value->data.text, &end);
        if (errno == ERANGE || *end != '\0')
            return false;
        if (bits == 32) {
            float narrow = (float) real;
            uint32_t word;
            memcpy(&word, &narrow, sizeof(word));
            *out = word;
        } else {
            memcpy(out, &real, sizeof(real));
        }
        return true;
    }
    if (value->type != AST_NODE_INTEGER)
        return false;
    const char *text = value->data.text;
    bool negative = *text == '-';
    int base = 10;
    char *end;
    uint64_t magnitude;
    if (negative)
        text++;
    if (text[0] == '0' && (text[1] == 'x' || text[1] == 'X'))
        base = 16;
    else if (text[0] == '0' && (text[1] == 'b' || text[1] == 'B')) {
        base = 2;
        text += 2;
    }
    if (*text == '\0')
        return false;
    errno = 0;
    magnitude = (uint64_t) strtoull(text, &end, base);
    if (errno != 0 || *end != '\0' || end == text)
        return false;
    if (negative) {
        if (magnitude > (bits == 32 ? (uint64_t) INT32_MAX + 1u : (uint64_t) INT64_MAX + 1u))
            return false;
        *out = (uint64_t) (0 - magnitude);
    } else {
        if (bits == 32 && magnitude > UINT32_MAX)
            return false;
        *out = magnitude;
    }
    if (bits == 32)
        *out = (uint32_t) *out;
    return true;
}

static bool _string_bytes(
    mem_arena_t *scratch, const char *text, unsigned char **out, size_t *out_size)
{
    size_t length = strlen(text);
    size_t size = 0;
    if (length < 2 || text[0] != '"' || text[length - 1] != '"')
        return false;
    unsigned char *bytes = mem_arena_alloc(scratch, length);
    if (bytes == NULL)
        return false;
    for (size_t i = 1; i + 1 < length; i++) {
        int c = (unsigned char) text[i];
        if (c == '\\') {
            c = (unsigned char) text[++i];
            switch (c) {
            case 'n':
                c = '\n';
                break;
            case 't':
                c = '\t';
                break;
            case 'r':
                c = '\r';
                break;
            case '0':
                c = 0;
                break;
            case '"':
            case '\\':
                break;
            default:
                return false;
            }
        }
        bytes[size++] = (unsigned char) c;
    }
    bytes[size] = '\0';
    *out = bytes;
    *out_size = size;
    return true;
}

static bool _integer_bytes(
    mem_arena_t *scratch, const char *text, unsigned char **out, size_t *out_size)
{
    size_t digits, size, capacity;
    unsigned int base = 10;
    if (*text == '-') {
        const char *digits_text = text + 1;
        int magnitude_base = 10;
        char *end;
        uint64_t value;
        if (digits_text[0] == '0' && (digits_text[1] == 'x' || digits_text[1] == 'X'))
            magnitude_base = 16;
        else if (digits_text[0] == '0' && (digits_text[1] == 'b' || digits_text[1] == 'B')) {
            magnitude_base = 2;
            digits_text += 2;
        }
        if (*digits_text == '\0')
            return false;
        errno = 0;
        value = (uint64_t) strtoull(digits_text, &end, magnitude_base);
        if (errno != 0 || *end != '\0' || end == digits_text || value > (uint64_t) INT64_MAX + 1u)
            return false;
        unsigned char *bytes = mem_arena_alloc(scratch, 8);
        if (bytes == NULL)
            return false;
        value = 0 - value;
        for (size_t i = 0; i < 8; i++)
            bytes[7 - i] = (unsigned char) (value >> (i * 8));
        *out = bytes;
        *out_size = 8;
        return true;
    }
    if (text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
        base = 16;
        text += 2;
    } else if (text[0] == '0' && (text[1] == 'b' || text[1] == 'B')) {
        base = 2;
        text += 2;
    }
    digits = strlen(text);
    if (digits == 0)
        return false;
    capacity = base == 16 ? (digits + 1) / 2 : base == 2 ? (digits + 7) / 8 : digits + 1;
    unsigned char *bytes = mem_arena_alloc(scratch, capacity);
    if (bytes == NULL)
        return false;
    size = base == 10 ? 1 : capacity;
    for (size_t i = 0; i < digits; i++) {
        int digit;
        if (isdigit((unsigned char) text[i]))
            digit = text[i] - '0';
        else if (base == 16 && isxdigit((unsigned char) text[i]))
            digit = tolower((unsigned char) text[i]) - 'a' + 10;
        else
            return false;
        if ((unsigned int) digit >= base)
            return false;
        unsigned int carry = (unsigned int) digit;
        for (size_t j = 0; j < size; j++) {
            unsigned int part = (unsigned int) bytes[j] * base + carry;
            bytes[j] = (unsigned char) part;
            carry = part >> 8;
        }
        while (carry != 0) {
            if (size >= capacity)
                return false;
            bytes[size++] = (unsigned char) carry;
            carry >>= 8;
        }
    }
    for (size_t i = 0; i < size / 2; i++) {
        unsigned char tmp = bytes[i];
        bytes[i] = bytes[size - 1 - i];
        bytes[size - 1 - i] = tmp;
    }
    *out = bytes;
    *out_size = size;
    return true;
}

static oasm_status_t _constant_data(
    const ast_program_t *program,
    mem_arena_t *scratch,
    const ast_t *operand,
    unsigned char **bytes,
    size_t *size)
{
    const ast_t *value = _resolve_value(program, operand, 64);
    if (value == NULL)
        return oasm_error(operand->token, "undefined or cyclic constant value");
    if (value->type == AST_NODE_STRING) {
        if (!_string_bytes(scratch, value->data.text, bytes, size))
            return oasm_error(value->token, "invalid string or out of memory");
    } else if (value->type == AST_NODE_INTEGER) {
        if (!_integer_bytes(scratch, value->data.text, bytes, size))
            return oasm_error(value->token, "invalid integer or out of memory");
    } else if (value->type == AST_NODE_FLOAT) {
        uint64_t bits;
        if (!_number(program, value, 64, &bits))
            return oasm_error(value->token, "invalid float");
        *bytes = mem_arena_alloc(scratch, 8);
        if (*bytes == NULL)
            return oasm_error(value->token, "out of memory");
        for (size_t i = 0; i < 8; i++)
            (*bytes)[7 - i] = (unsigned char) (bits >> (i * 8));
        *size = 8;
    } else {
        return oasm_error(value->token, "constant must be a number or string");
    }
    return oasm_ok();
}

static bool _constant_size(const ast_program_t *program, const ast_t *operand, uint32_t *out)
{
    const ast_t *symbol = _symbol(program, operand->data.text);
    mem_arena_t scratch;
    mem_arena_init(&scratch, oasm_host_allocator());
    unsigned char *bytes;
    size_t size = 0;
    bool valid
        = symbol != NULL && symbol->type == AST_NODE_CONST
          && _constant_data(program, &scratch, symbol->data.binding.value, &bytes, &size).status
                 == OASM_OK
          && size <= UINT32_MAX;
    mem_arena_deinit(&scratch);
    *out = (uint32_t) size;
    return valid;
}

static const struct
{
    const char *name;
    const char *operands;
} _opcodes[VM_OPCODE_COUNT] = {
#define VM_OPCODE(name, value, words, operands) [VM_OPCODE_##name] = {#name, operands},
    VM_FOR_EACH_OPCODE(VM_OPCODE)
#undef VM_OPCODE
};

static int _lookup_opcode(const char *name)
{
    for (int i = 0; i < VM_OPCODE_COUNT; i++) {
        if (strcasecmp(_opcodes[i].name, name) == 0)
            return i;
    }
    return -1;
}

enum { TYPE_I32, TYPE_U32, TYPE_I64, TYPE_U64, TYPE_F32, TYPE_F64 };

static int _type_index(const char *suffix)
{
    static const char *const names[] = {"i32", "u32", "i64", "u64", "f32", "f64"};
    if (suffix == NULL)
        return TYPE_I32;
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        if (strcmp(suffix, names[i]) == 0)
            return (int) i;
    }
    return -1;
}

static int _jump_opcode(const ast_t *instruction, int type, int *swap)
{
    static const char *const widths[] = {"", "U", "L", "UL", "F", "D"};
    const char *mnemonic = instruction->data.instruction.mnemonic;
    const ast_t *rhs = instruction->data.instruction.operands;
    const char *comparison;
    const char *width;
    bool register_rhs;
    char name[32];

    if (mnemonic[0] != 'j')
        return -1;
    comparison = mnemonic + 1;
    if (strcmp(comparison, "e") != 0 && strcmp(comparison, "ne") != 0
        && strcmp(comparison, "gt") != 0 && strcmp(comparison, "lt") != 0
        && strcmp(comparison, "ge") != 0 && strcmp(comparison, "le") != 0)
        return -1;
    width = widths[type];
    if (strcmp(comparison, "e") == 0 || strcmp(comparison, "ne") == 0)
        width = strcmp(width, "U") == 0 ? "" : strcmp(width, "UL") == 0 ? "L" : width;
    rhs = rhs != NULL ? rhs->next_sibling : NULL;
    register_rhs = rhs != NULL && rhs->type == AST_NODE_LOCAL_REGISTER;
    *swap = 0;
    if (register_rhs && (strcmp(comparison, "gt") == 0 || strcmp(comparison, "ge") == 0)) {
        comparison = strcmp(comparison, "gt") == 0 ? "lt" : "le";
        *swap = 1;
    }
    strcpy(name, "j");
    strcat(name, comparison);
    strcat(name, width);
    strcat(name, register_rhs ? "rr" : "ri");
    return _lookup_opcode(name);
}

static int _opcode(const ast_program_t *program, const ast_t *instruction, int *swap)
{
    const char *mnemonic = instruction->data.instruction.mnemonic;
    const char *suffix = instruction->data.instruction.suffix;
    const ast_t *source = instruction->data.instruction.operands;
    const ast_t *destination = source != NULL ? source->next_sibling : NULL;
    int type = _type_index(suffix);
    bool long_word = type == TYPE_I64 || type == TYPE_U64 || type == TYPE_F64;
    char name[32];
    bool needs_sign_suffix;
    *swap = 0;
    if (type < 0)
        return -1;
    if (strcmp(mnemonic, "mov") == 0) {
        if (source == NULL || destination == NULL)
            return -1;
        const ast_t *resolved = _resolve_value(program, source, 64);
        if (source->type == AST_NODE_LOCAL_REGISTER) {
            if (destination->type == AST_NODE_LOCAL_REGISTER)
                return long_word ? VM_OPCODE_MOVRRL : VM_OPCODE_MOVRR;
            if (destination->type == AST_NODE_GLOBAL_REGISTER)
                return long_word ? VM_OPCODE_MOVRGL : VM_OPCODE_MOVRG;
        } else if (source->type == AST_NODE_GLOBAL_REGISTER) {
            if (destination->type == AST_NODE_LOCAL_REGISTER)
                return long_word ? VM_OPCODE_MOVGRL : VM_OPCODE_MOVGR;
            if (destination->type == AST_NODE_GLOBAL_REGISTER)
                return long_word ? -1 : VM_OPCODE_MOVGG;
        } else if (
            _constant(program, source) != NULL
            || (resolved != NULL
                && (resolved->type == AST_NODE_INTEGER || resolved->type == AST_NODE_FLOAT
                    || resolved->type == AST_NODE_SIZEOF))) {
            if (destination->type == AST_NODE_LOCAL_REGISTER)
                return long_word ? VM_OPCODE_MOVIRL : VM_OPCODE_MOVIR;
            if (destination->type == AST_NODE_GLOBAL_REGISTER)
                return long_word ? VM_OPCODE_MOVIGL : VM_OPCODE_MOVIG;
        }
        return -1;
    }
    if (suffix != NULL
        && (strcmp(mnemonic, "call") == 0 || strcmp(mnemonic, "jump") == 0
            || strcmp(mnemonic, "jit") == 0))
        return -1;
    if (strcmp(mnemonic, "call") == 0 && source != NULL && source->type == AST_NODE_LOCAL_REGISTER)
        return VM_OPCODE_CALLR;
    if (strcmp(mnemonic, "jump") == 0 && source != NULL && source->type == AST_NODE_LOCAL_REGISTER)
        return VM_OPCODE_JUMPR;
    if (strcmp(mnemonic, "jit") == 0 && destination != NULL
        && destination->type == AST_NODE_LOCAL_REGISTER)
        return VM_OPCODE_JITR;
    int opcode = _jump_opcode(instruction, type, swap);
    if (opcode >= 0)
        return opcode;
    if (suffix == NULL)
        return _lookup_opcode(mnemonic);
    needs_sign_suffix = strcmp(mnemonic, "div") == 0 || strcmp(mnemonic, "mod") == 0
                        || strcmp(mnemonic, "gt") == 0 || strcmp(mnemonic, "lt") == 0
                        || strcmp(mnemonic, "gte") == 0 || strcmp(mnemonic, "lte") == 0;
    if (type == TYPE_I32 || type == TYPE_U32)
        suffix = needs_sign_suffix ? (type == TYPE_I32 ? "i" : "u") : "";
    else if (type == TYPE_U64 && needs_sign_suffix)
        suffix = "ul";
    else
        suffix = type == TYPE_F32 ? "f" : type == TYPE_F64 ? "d" : "l";
    if (strlen(mnemonic) + strlen(suffix) >= sizeof(name))
        return -1;
    strcpy(name, mnemonic);
    strcat(name, suffix);
    return _lookup_opcode(name);
}

static oasm_status_t _check_symbols(const ast_program_t *program)
{
    for (const ast_t *node = program->first; node != NULL; node = node->next_sibling) {
        for (const ast_t *previous = program->first; previous != node;
             previous = previous->next_sibling) {
            if (strcmp(_symbol_name(previous), _symbol_name(node)) == 0)
                return oasm_error(node->token, "duplicate symbol");
        }
    }
    return oasm_ok();
}

static oasm_status_t _make_constants(
    const ast_program_t *program, vm_emitter_t *app, mem_arena_t *scratch)
{
    for (const ast_t *node = program->first; node != NULL; node = node->next_sibling) {
        unsigned char *bytes;
        size_t size;
        oasm_status_t status;
        if (node->type != AST_NODE_CONST)
            continue;
        status = _constant_data(program, scratch, node->data.binding.value, &bytes, &size);
        if (status.status != OASM_OK)
            return status;
        if (size > UINT32_MAX)
            return oasm_error(node->token, "constant is too large");

        vm_emit_block_t *constant;
        const ast_t *big_endian = node->data.binding.big_endian_value;
        if (big_endian == NULL)
            constant = new_vm_constant(app, bytes, size);
        else {
            unsigned char *variant;
            size_t variant_size;
            status = _constant_data(program, scratch, big_endian, &variant, &variant_size);
            if (status.status != OASM_OK)
                return status;
            if (variant_size != size)
                return oasm_error(big_endian->token, "constant variants must have equal sizes");
            constant = new_vm_endian_constant(app, bytes, variant, size);
        }
        if (constant == NULL)
            return oasm_error(node->token, "cannot emit constant");
    }
    return oasm_ok();
}

static oasm_status_t _make_functions(const ast_program_t *program, vm_emitter_t *app)
{
    for (const ast_t *node = program->first; node != NULL; node = node->next_sibling) {
        if (node->type != AST_NODE_FUNC)
            continue;
        if (node->data.function.args > node->data.function.regs)
            return oasm_error(node->token, "function args exceed registers");
        if (new_vm_function(
                app,
                node->data.function.name,
                node->data.function.args,
                node->data.function.regs,
                node->data.function.returns)
            == NULL)
            return oasm_error(node->token, "out of memory");
    }
    return oasm_ok();
}

static oasm_status_t _word(
    vm_emitter_t *app, vm_emit_block_t *code, const ast_t *node, uint32_t value)
{
    if (code->data.function.size > UINT32_MAX - sizeof(uint32_t))
        return oasm_error(node->token, "function code is too large");
    if (push_vm_word(app, code, value) == NULL)
        return oasm_error(node->token, "out of memory");
    return oasm_ok();
}

static oasm_status_t _address(
    vm_emitter_t *app, vm_emit_block_t *code, const ast_t *node, vm_emit_block_t *target)
{
    if (code->data.function.size > UINT32_MAX - sizeof(uint32_t))
        return oasm_error(node->token, "function code is too large");
    if (push_vm_address(app, code, target) == NULL)
        return oasm_error(node->token, "out of memory");
    return oasm_ok();
}

static oasm_status_t _argument(
    const ast_program_t *program,
    vm_emitter_t *app,
    const ast_t *function,
    vm_emit_block_t *code,
    const ast_t *operand,
    char kind)
{
    uint64_t value;
    uint32_t size;
    const ast_t *symbol;
    if (kind == 'r' || kind == 'R' || kind == 'g' || kind == 'G') {
        bool global = kind == 'g' || kind == 'G';
        uint32_t count = global ? program->globals : function->data.function.regs;
        ast_node_type_t expected = global ? AST_NODE_GLOBAL_REGISTER : AST_NODE_LOCAL_REGISTER;
        if (operand->type != expected)
            return oasm_error(operand->token, "expected a register");
        if (operand->data.value >= count
            || ((kind == 'R' || kind == 'G') && count - operand->data.value < 2))
            return oasm_error(operand->token, "register index is out of range");
        return _word(app, code, operand, operand->data.value);
    }
    if (kind == 'i' && (symbol = _constant(program, operand)) != NULL)
        return _address(app, code, operand, _block(program, app, symbol));
    if (kind == 'i' && operand->type == AST_NODE_SIZEOF) {
        if (!_constant_size(program, operand, &size))
            return oasm_error(operand->token, "undefined constant");
        return _word(app, code, operand, size);
    }
    if (kind == 'i' || kind == 'q') {
        if (!_number(program, operand, kind == 'i' ? 32 : 64, &value))
            return oasm_error(operand->token, "invalid or out-of-range immediate value");
        if (kind == 'i')
            return _word(app, code, operand, (uint32_t) value);
        if (code->data.function.size > UINT32_MAX - sizeof(uint64_t))
            return oasm_error(operand->token, "function code is too large");
        if (push_vm_dword(app, code, value) == NULL)
            return oasm_error(operand->token, "out of memory");
        return oasm_ok();
    }
    if (kind == 'a') {
        if (operand->type == AST_NODE_LOCAL_LABEL)
            return _address(app, code, operand, NULL);
        if (!_number(program, operand, 32, &value))
            return oasm_error(operand->token, "expected a local label or address");
        return _word(app, code, operand, (uint32_t) value);
    }
    if (kind == 'f') {
        if (operand->type != AST_NODE_IDENTIFIER)
            return oasm_error(operand->token, "expected a function name");
        symbol = _symbol(program, operand->data.text);
        if (symbol == NULL || symbol->type != AST_NODE_FUNC)
            return oasm_error(operand->token, "undefined function");
        return _address(app, code, operand, _block(program, app, symbol));
    }
    return oasm_error(operand->token, "unsupported operand");
}

static oasm_status_t _instruction(
    const ast_program_t *program,
    vm_emitter_t *app,
    const ast_t *function,
    vm_emit_block_t *code,
    const ast_t *instruction)
{
    const ast_t *operands[6], *operand = instruction->data.instruction.operands;
    const char *format;
    oasm_status_t status;
    size_t count = 0;
    int opcode, swap;
    while (operand != NULL) {
        if (count >= sizeof(operands) / sizeof(operands[0]))
            return oasm_error(operand->token, "too many operands");
        operands[count++] = operand;
        operand = operand->next_sibling;
    }
    opcode = _opcode(program, instruction, &swap);
    if (opcode < 0)
        return oasm_error(instruction->token, "unknown instruction or invalid operand form");
    format = _opcodes[opcode].operands;
    if (strlen(format) != count)
        return oasm_error(instruction->token, "wrong number of operands");
    if (swap) {
        const ast_t *tmp = operands[0];
        operands[0] = operands[1];
        operands[1] = tmp;
    }
    status = _word(app, code, instruction, (uint32_t) opcode);
    if (status.status != OASM_OK)
        return status;
    for (size_t i = 0; i < count; i++) {
        status = _argument(program, app, function, code, operands[i], format[i]);
        if (status.status != OASM_OK)
            return status;
    }
    return oasm_ok();
}

static vm_emit_block_t *_label_target(const ast_t *function, vm_emit_block_t *code, const char *name)
{
    vm_emit_block_t *block = code->data.function.head;
    for (const ast_t *statement = function->data.function.body; statement != NULL;
         statement = statement->next_sibling) {
        if (statement->type == AST_NODE_LABEL) {
            if (strcmp(statement->data.text, name) == 0)
                return block;
        } else {
            block = block->next;
            for (const ast_t *operand = statement->data.instruction.operands; operand != NULL;
                 operand = operand->next_sibling)
                block = block->next;
        }
    }
    return NULL;
}

static oasm_status_t _function_body(
    const ast_program_t *program,
    vm_emitter_t *app,
    const ast_t *function,
    vm_emit_block_t *code,
    bool fragment)
{
    vm_emit_block_t *slot, *target;
    oasm_status_t status;

    for (const ast_t *statement = function->data.function.body; statement != NULL;
         statement = statement->next_sibling) {
        if (statement->type == AST_NODE_LABEL) {
            for (const ast_t *previous = function->data.function.body; previous != statement;
                 previous = previous->next_sibling) {
                if (previous->type == AST_NODE_LABEL
                    && strcmp(previous->data.text, statement->data.text) == 0)
                    return oasm_error(statement->token, "duplicate local label");
            }
            const ast_t *next = statement->next_sibling;
            while (next != NULL && next->type == AST_NODE_LABEL)
                next = next->next_sibling;
            if (!fragment && next == NULL)
                return oasm_error(statement->token, "label has no following instruction");
        } else {
            status = _instruction(program, app, function, code, statement);
            if (status.status != OASM_OK)
                return status;
        }
    }

    if (fragment) {
        status = _word(app, code, function, VM_OPCODE_RET);
        if (status.status != OASM_OK)
            return status;
    }

    slot = code->data.function.head;
    for (const ast_t *statement = function->data.function.body; statement != NULL;
         statement = statement->next_sibling) {
        if (statement->type == AST_NODE_LABEL)
            continue;
        slot = slot->next;
        for (const ast_t *operand = statement->data.instruction.operands; operand != NULL;
             operand = operand->next_sibling) {
            if (operand->type == AST_NODE_LOCAL_LABEL) {
                target = _label_target(function, code, operand->data.text);
                if (target == NULL)
                    return oasm_error(operand->token, "undefined local label");
                slot->data.address.address = target;
            }
            slot = slot->next;
        }
    }
    return oasm_ok();
}

oasm_status_t oasm_assemble_fragment(
    const char *source, uint32_t regs, vm_emitter_t *app, oasm_fragment_t *fragment)
{
    oasm_context_t context = oasm_context_init_from_string(source);
    ast_t function = {.type = AST_NODE_FUNC, .data.function.regs = regs};
    vm_emit_block_t code = {.type = VM_EMIT_FUNCTION};
    oasm_status_t status = oasm_parse_fragment(&context, &function);
    if (status.status == OASM_OK)
        status = _function_body(&context.program, app, &function, &code, true);
    oasm_context_deinit(&context);
    *fragment = (oasm_fragment_t){.first = code.data.function.head, .end = code.data.function.tail};
    return status;
}

oasm_status_t assembler_build(const oasm_context_t *context, vm_emitter_t *app)
{
    const ast_program_t *program = &context->program;
    mem_arena_t scratch;
    mem_arena_init(&scratch, oasm_host_allocator());
    oasm_status_t status;
    const ast_t *entry;
    unsigned char *name, *author;
    size_t name_size, author_size;
    const char *package = program->package != NULL ? program->package : "\"app\"";
    const char *creator = program->author != NULL ? program->author : "\"\"";

    *app = (vm_emitter_t){0};
    if (!_string_bytes(&scratch, package, &name, &name_size)
        || !_string_bytes(&scratch, creator, &author, &author_size)
        || strlen((const char *) name) != name_size
        || strlen((const char *) author) != author_size) {
        status = oasm_error((token_t){0}, "invalid package or author string");
        goto done;
    }
    if (!init_vm_emitter(
            app,
            oasm_host_allocator(),
            (const char *) name,
            (const char *) author,
            program->version.major,
            program->version.minor)) {
        status = oasm_error((token_t){0}, "out of memory");
        goto done;
    }
    app->header->data.header.global_registers = program->globals;
    set_stack_size(app, program->stack_size);
    status = _check_symbols(program);
    if (status.status != OASM_OK)
        goto done;
    status = _make_constants(program, app, &scratch);
    if (status.status != OASM_OK)
        goto done;
    status = _make_functions(program, app);
    if (status.status != OASM_OK)
        goto done;
    if (program->entry == NULL) {
        status = oasm_error((token_t){0}, "missing .entry directive");
        goto done;
    }
    entry = _symbol(program, program->entry);
    if (entry == NULL || entry->type != AST_NODE_FUNC) {
        status = oasm_error((token_t){0}, "entry function is undefined");
        goto done;
    }
    set_entry_point(app, _block(program, app, entry));
    for (const ast_t *node = program->first; node != NULL; node = node->next_sibling) {
        if (node->type != AST_NODE_FUNC)
            continue;
        status = _function_body(program, app, node, _block(program, app, node), false);
        if (status.status != OASM_OK)
            goto done;
    }
    status = oasm_ok();
done:
    mem_arena_deinit(&scratch);
    if (status.status != OASM_OK)
        free_vm_emitter(app);
    return status;
}
