/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#include <errno.h>
#include <oasm.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

static oasm_status_t _advance(oasm_context_t *context)
{
    context->current = lexer_next(&context->lexer);
    if (context->current.type == TOKEN_INVALID)
        return oasm_error(context->current, "invalid token");
    return oasm_ok();
}

static oasm_status_t _expect(oasm_context_t *context, token_type_t type, const char *message)
{
    token_t *current = &context->current;
    if (current->type != type)
        return oasm_error(*current, message);
    return _advance(context);
}

static char *_copy(oasm_context_t *context, const char *text)
{
    size_t size = strlen(text) + 1;
    char *copy = mem_arena_alloc(&context->arena, size);
    if (copy != NULL)
        memcpy(copy, text, size);
    return copy;
}

static ast_t *_node(oasm_context_t *context, ast_node_type_t type, token_t token)
{
    ast_t *node = mem_arena_alloc(&context->arena, sizeof(*node));
    if (node == NULL)
        return NULL;
    memset(node, 0, sizeof(*node));
    node->type = type;
    node->token = token;
    return node;
}

static void _append_node(ast_t **first, ast_t **last, ast_t *node)
{
    if (*last != NULL)
        (*last)->next_sibling = node;
    else
        *first = node;
    *last = node;
}

static oasm_status_t _finish_line(oasm_context_t *context)
{
    token_t *current = &context->current;
    if (current->type == TOKEN_NEWLINE)
        return _advance(context);
    if (current->type == TOKEN_EOF)
        return oasm_ok();
    return oasm_error(*current, "expected end of line");
}

static oasm_status_t _uint32(oasm_context_t *context, uint32_t *out)
{
    token_t *current = &context->current;
    const char *text = current->value;
    int base = 10;
    char *end;
    unsigned long value;
    if (current->type != TOKEN_INTEGER)
        return oasm_error(*current, "expected a 32-bit integer");
    if (text[0] == '0' && (text[1] == 'x' || text[1] == 'X'))
        base = 16;
    else if (text[0] == '0' && (text[1] == 'b' || text[1] == 'B')) {
        base = 2;
        text += 2;
    }
    if (*text == '\0')
        return oasm_error(*current, "integer is out of range for a 32-bit field");
    errno = 0;
    value = strtoul(text, &end, base);
    if (errno != 0 || *end != '\0' || end == text || value > UINT32_MAX)
        return oasm_error(*current, "integer is out of range for a 32-bit field");
    *out = (uint32_t) value;
    return _advance(context);
}

static bool _register_name(const char *text)
{
    if ((text[0] != 'r' && text[0] != 'g') || text[1] == '\0')
        return false;
    for (size_t i = 1; text[i] != '\0'; i++) {
        if (text[i] < '0' || text[i] > '9')
            return false;
    }
    return true;
}

static oasm_status_t _operand(oasm_context_t *context, ast_t **out)
{
    token_t *current = &context->current;
    ast_node_type_t type;
    token_t tok = *current;
    uint32_t index = 0;
    bool negative = false;
    oasm_status_t status;

    if (current->type == TOKEN_MINUS) {
        negative = true;
        status = _advance(context);
        if (status.status != OASM_OK)
            return status;
        if (current->type != TOKEN_INTEGER && current->type != TOKEN_FLOAT)
            return oasm_error(*current, "expected a number after '-'");
    }
    if (current->type == TOKEN_DOT) {
        status = _advance(context);
        if (status.status != OASM_OK)
            return status;
        if (current->type != TOKEN_IDENTIFIER)
            return oasm_error(*current, "expected a local label name");
        type = AST_NODE_LOCAL_LABEL;
    } else {
        switch (current->type) {
        case TOKEN_IDENTIFIER:
            if (_register_name(current->value)) {
                char *end;
                errno = 0;
                unsigned long reg = strtoul(current->value + 1, &end, 10);
                if (errno != 0 || *end != '\0' || reg > UINT32_MAX)
                    return oasm_error(*current, "register index is out of range");
                index = (uint32_t) reg;
                type = current->value[0] == 'r' ? AST_NODE_LOCAL_REGISTER
                                                : AST_NODE_GLOBAL_REGISTER;
            } else if (strcmp(current->value, "sizeof") == 0) {
                status = _advance(context);
                if (status.status != OASM_OK)
                    return status;
                if (current->type != TOKEN_IDENTIFIER)
                    return oasm_error(*current, "expected a constant name after sizeof");
                type = AST_NODE_SIZEOF;
            } else
                type = AST_NODE_IDENTIFIER;
            break;
        case TOKEN_INTEGER:
            type = AST_NODE_INTEGER;
            break;
        case TOKEN_FLOAT:
            type = AST_NODE_FLOAT;
            break;
        case TOKEN_STRING:
            type = AST_NODE_STRING;
            break;
        default:
            return oasm_error(*current, "expected an operand");
        }
    }
    ast_t *node = _node(context, type, tok);
    if (node == NULL)
        return oasm_error(*current, "out of memory");
    if (type == AST_NODE_LOCAL_REGISTER || type == AST_NODE_GLOBAL_REGISTER)
        node->data.value = index;
    else if (negative) {
        size_t size = strlen(current->value) + 2;
        node->data.text = mem_arena_alloc(&context->arena, size);
        if (node->data.text == NULL)
            return oasm_error(*current, "out of memory");
        node->data.text[0] = '-';
        memcpy(node->data.text + 1, current->value, size - 1);
    } else {
        node->data.text = _copy(context, current->value);
        if (node->data.text == NULL)
            return oasm_error(*current, "out of memory");
    }
    *out = node;
    return _advance(context);
}

static oasm_status_t _instruction(oasm_context_t *context, ast_t **out)
{
    token_t *current = &context->current;
    ast_t *last_operand = NULL;
    oasm_status_t status;
    token_t tok = *current;

    ast_t *instruction = _node(context, AST_NODE_INSTR, tok);
    if (instruction == NULL)
        return oasm_error(*current, "out of memory");
    instruction->data.instruction.mnemonic = _copy(context, current->value);
    if (instruction->data.instruction.mnemonic == NULL)
        return oasm_error(*current, "out of memory");
    status = _advance(context);
    if (status.status != OASM_OK)
        return status;
    if (current->type == TOKEN_DOT && current->column == tok.column + strlen(tok.value)) {
        status = _advance(context);
        if (status.status != OASM_OK)
            return status;
        if (current->type != TOKEN_IDENTIFIER)
            return oasm_error(*current, "expected an instruction suffix");
        instruction->data.instruction.suffix = _copy(context, current->value);
        if (instruction->data.instruction.suffix == NULL)
            return oasm_error(*current, "out of memory");
        status = _advance(context);
        if (status.status != OASM_OK)
            return status;
    }
    if (current->type != TOKEN_NEWLINE && current->type != TOKEN_EOF) {
        for (;;) {
            ast_t *operand;
            status = _operand(context, &operand);
            if (status.status != OASM_OK)
                return status;
            _append_node(&instruction->data.instruction.operands, &last_operand, operand);
            if (current->type != TOKEN_COMMA)
                break;
            status = _advance(context);
            if (status.status != OASM_OK)
                return status;
        }
    }
    status = _finish_line(context);
    if (status.status == OASM_OK)
        *out = instruction;
    return status;
}

static oasm_status_t _function_field(oasm_context_t *context, ast_t *function, unsigned int *seen)
{
    token_t *current = &context->current;
    unsigned int bit;
    uint32_t *value;
    oasm_status_t status;

    if (current->type != TOKEN_IDENTIFIER)
        return oasm_error(*current, "expected a function field");
    if (strcmp(current->value, "args") == 0) {
        bit = 1;
        value = &function->data.function.args;
    } else if (strcmp(current->value, "regs") == 0) {
        bit = 2;
        value = &function->data.function.regs;
    } else if (strcmp(current->value, "returns") == 0) {
        bit = 4;
        value = &function->data.function.returns;
    } else {
        return oasm_error(*current, "unknown function field");
    }
    if (*seen & bit)
        return oasm_error(*current, "duplicate function field");
    *seen |= bit;
    status = _advance(context);
    if (status.status != OASM_OK)
        return status;
    status = _expect(context, TOKEN_EQUAL, "expected '=' after function field");
    if (status.status != OASM_OK)
        return status;
    return _uint32(context, value);
}

static oasm_status_t _body(oasm_context_t *context, ast_t *function, bool fragment)
{
    token_t *current = &context->current;
    ast_t *last_statement = NULL;
    oasm_status_t status;
    while (current->type != TOKEN_EOF) {
        if (current->type == TOKEN_NEWLINE) {
            status = _advance(context);
            if (status.status != OASM_OK)
                return status;
            continue;
        }
        if (current->type == TOKEN_DOT) {
            token_t dot = *current;
            status = _advance(context);
            if (status.status != OASM_OK)
                return status;
            if (current->type != TOKEN_IDENTIFIER)
                return oasm_error(
                    *current, fragment ? "expected a local label" : "expected a label or .end");
            if (!fragment && strcmp(current->value, "end") == 0) {
                status = _advance(context);
                if (status.status != OASM_OK)
                    return status;
                return _finish_line(context);
            }
            ast_t *statement = _node(context, AST_NODE_LABEL, dot);
            if (statement == NULL)
                return oasm_error(*current, "out of memory");
            statement->data.text = _copy(context, current->value);
            if (statement->data.text == NULL)
                return oasm_error(*current, "out of memory");
            status = _advance(context);
            if (status.status != OASM_OK)
                return status;
            status = _expect(context, TOKEN_COLON, "expected ':' after label");
            if (status.status != OASM_OK)
                return status;
            _append_node(&function->data.function.body, &last_statement, statement);
            if (fragment && current->type == TOKEN_EOF)
                break;
            if (current->type == TOKEN_NEWLINE) {
                status = _advance(context);
                if (status.status != OASM_OK)
                    return status;
                continue;
            }
            if (current->type != TOKEN_IDENTIFIER)
                return oasm_error(*current, "expected an instruction after label");
        }
        if (current->type != TOKEN_IDENTIFIER)
            return oasm_error(*current, "expected an instruction or label");
        ast_t *statement;
        status = _instruction(context, &statement);
        if (status.status != OASM_OK)
            return status;
        _append_node(&function->data.function.body, &last_statement, statement);
    }
    return fragment ? oasm_ok() : oasm_error(*current, "expected .end before end of file");
}

static oasm_status_t _function(oasm_context_t *context, token_t directive, ast_t **out)
{
    token_t *current = &context->current;
    ast_t *function = _node(context, AST_NODE_FUNC, directive);
    unsigned int seen = 0;
    oasm_status_t status;

    if (function == NULL)
        return oasm_error(*current, "out of memory");
    if (current->type != TOKEN_IDENTIFIER)
        return oasm_error(*current, "expected a function name");
    function->data.function.name = _copy(context, current->value);
    if (function->data.function.name == NULL)
        return oasm_error(*current, "out of memory");
    status = _advance(context);
    if (status.status != OASM_OK)
        return status;
    while (current->type == TOKEN_COMMA) {
        status = _advance(context);
        if (status.status != OASM_OK)
            return status;
        status = _function_field(context, function, &seen);
        if (status.status != OASM_OK)
            return status;
    }
    if (seen != 7)
        return oasm_error(*current, "function requires args, regs, and returns");
    status = _finish_line(context);
    if (status.status != OASM_OK)
        return status;

    status = _body(context, function, false);
    if (status.status == OASM_OK)
        *out = function;
    return status;
}

oasm_status_t oasm_parse_fragment(oasm_context_t *context, ast_t *function)
{
    oasm_status_t status = _advance(context);
    if (status.status != OASM_OK)
        return status;
    return _body(context, function, true);
}

static oasm_status_t _declaration(oasm_context_t *context, ast_t **out)
{
    token_t *current = &context->current;
    ast_program_t *program = &context->program;
    ast_t *node;
    ast_node_type_t type;
    oasm_status_t status;
    char **text = NULL;
    int number = 0;
    token_t directive = *current;

    *out = NULL;
    status = _advance(context);
    if (status.status != OASM_OK)
        return status;
    if (current->type != TOKEN_IDENTIFIER)
        return oasm_error(*current, "expected a directive name");
    if (strcmp(current->value, "func") == 0) {
        status = _advance(context);
        if (status.status != OASM_OK)
            return status;
        return _function(context, directive, out);
    }
    if (strcmp(current->value, "package") == 0)
        text = &program->package;
    else if (strcmp(current->value, "author") == 0)
        text = &program->author;
    else if (strcmp(current->value, "entry") == 0)
        text = &program->entry;
    else if (strcmp(current->value, "version") == 0)
        number = 1;
    else if (strcmp(current->value, "globals") == 0)
        number = 2;
    else if (strcmp(current->value, "stack") == 0)
        number = 3;
    else if (strcmp(current->value, "equ") == 0)
        type = AST_NODE_EQU;
    else if (strcmp(current->value, "const") == 0)
        type = AST_NODE_CONST;
    else
        return oasm_error(*current, "unknown directive");
    if (text != NULL && *text != NULL)
        return oasm_error(*current, "duplicate directive");
    status = _advance(context);
    if (status.status != OASM_OK)
        return status;
    if (text != NULL) {
        int is_entry = text == &program->entry;
        if (current->type != (is_entry ? TOKEN_IDENTIFIER : TOKEN_STRING))
            return oasm_error(
                *current, is_entry ? "expected an entry function name" : "expected a string");
        *text = _copy(context, current->value);
        if (*text == NULL)
            return oasm_error(*current, "out of memory");
        status = _advance(context);
        if (status.status != OASM_OK)
            return status;
    } else if (number == 1) {
        status = _uint32(context, &program->version.major);
        if (status.status != OASM_OK)
            return status;
        status = _expect(context, TOKEN_COMMA, "expected ',' in version");
        if (status.status != OASM_OK)
            return status;
        status = _uint32(context, &program->version.minor);
        if (status.status != OASM_OK)
            return status;
    } else if (number == 2 || number == 3) {
        status = _uint32(context, number == 2 ? &program->globals : &program->stack_size);
        if (status.status != OASM_OK)
            return status;
    } else {
        node = _node(context, type, directive);
        if (node == NULL)
            return oasm_error(*current, "out of memory");
        if (current->type != TOKEN_IDENTIFIER)
            return oasm_error(*current, "expected a name");
        node->data.binding.name = _copy(context, current->value);
        if (node->data.binding.name == NULL)
            return oasm_error(*current, "out of memory");
        status = _advance(context);
        if (status.status != OASM_OK)
            return status;
        if (node->type == AST_NODE_EQU) {
            status = _expect(context, TOKEN_COMMA, "expected ',' after name");
            if (status.status != OASM_OK)
                return status;
        }
        status = _operand(context, &node->data.binding.value);
        if (status.status != OASM_OK)
            return status;
        if (node->type == AST_NODE_CONST && current->type == TOKEN_COMMA) {
            status = _advance(context);
            if (status.status != OASM_OK)
                return status;
            status = _operand(context, &node->data.binding.big_endian_value);
            if (status.status != OASM_OK)
                return status;
        }
        *out = node;
    }
    return _finish_line(context);
}

oasm_status_t oasm_parse(oasm_context_t *context)
{
    token_t *current = &context->current;
    oasm_status_t status = _advance(context);
    if (status.status != OASM_OK)
        return status;
    while (current->type != TOKEN_EOF) {
        ast_t *node;
        if (current->type == TOKEN_NEWLINE) {
            status = _advance(context);
            if (status.status != OASM_OK)
                return status;
            continue;
        }
        if (current->type != TOKEN_DOT)
            return oasm_error(*current, "expected a directive");
        status = _declaration(context, &node);
        if (status.status != OASM_OK)
            return status;
        if (node != NULL)
            _append_node(&context->program.first, &context->program.last, node);
    }
    return oasm_ok();
}
