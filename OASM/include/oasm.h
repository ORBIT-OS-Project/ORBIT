/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#ifndef OASM_H
#define OASM_H

#include <VM/emitter.h>
#include <libmemory.h>
#include <oasm_fragment.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define TOKEN_VALUE_SIZE 256
#define LEXER_BUFFER_SIZE 256

typedef enum { OASM_SOURCE_FILE, OASM_SOURCE_STRING } oasm_source_type_t;

typedef struct
{
    oasm_source_type_t type;
    union {
        FILE *file;
        const char *string;
    } data;
} oasm_source_t;

typedef struct
{
    oasm_source_t source;
    size_t position;
    size_t line;
    size_t column;
    char buffer[LEXER_BUFFER_SIZE];
    size_t buffer_len;
} lexer_t;

typedef enum {
    TOKEN_INVALID = -1,
    TOKEN_EOF,
    TOKEN_NEWLINE,
    TOKEN_IDENTIFIER,
    TOKEN_INTEGER,
    TOKEN_FLOAT,
    TOKEN_STRING,
    TOKEN_DOT,
    TOKEN_COLON,
    TOKEN_COMMA,
    TOKEN_EQUAL,
    TOKEN_MINUS
} token_type_t;

typedef struct
{
    token_type_t type;
    char value[TOKEN_VALUE_SIZE];
    size_t line;
    size_t column;
} token_t;

typedef enum {
    AST_NODE_EQU,
    AST_NODE_CONST,
    AST_NODE_FUNC,
    AST_NODE_LABEL,
    AST_NODE_INSTR,
    AST_NODE_IDENTIFIER,
    AST_NODE_LOCAL_LABEL,
    AST_NODE_LOCAL_REGISTER,
    AST_NODE_GLOBAL_REGISTER,
    AST_NODE_INTEGER,
    AST_NODE_FLOAT,
    AST_NODE_STRING,
    AST_NODE_SIZEOF,
} ast_node_type_t;

typedef struct _ast ast_t;
struct _ast
{
    ast_node_type_t type;
    token_t token;
    ast_t *next_sibling;
    union {
        char *text;
        uint32_t value;
        struct
        {
            char *name;
            ast_t *value;
            ast_t *big_endian_value;
        } binding;
        struct
        {
            char *name;
            uint32_t args, regs, returns;
            ast_t *body;
        } function;
        struct
        {
            char *mnemonic;
            char *suffix;
            ast_t *operands;
        } instruction;
    } data;
};

typedef struct
{
    char *package, *author, *entry;
    struct
    {
        uint32_t major, minor;
    } version;
    uint32_t globals;
    uint32_t stack_size;
    ast_t *first, *last;
} ast_program_t;

typedef struct oasm_context
{
    lexer_t lexer;
    mem_arena_t arena;
    ast_program_t program;
    token_t current;
} oasm_context_t;

oasm_context_t oasm_context_init_from_string(const char *source);
oasm_context_t oasm_context_init_from_file(FILE *file);
void oasm_context_deinit(oasm_context_t *context);
oasm_status_t oasm_ok(void);
oasm_status_t oasm_error(token_t token, const char *message);
lexer_t lexer_init_from_string(const char *source);
lexer_t lexer_init_from_file(FILE *file);
token_t lexer_next(lexer_t *lexer);
oasm_status_t oasm_parse(oasm_context_t *context);
oasm_status_t oasm_parse_fragment(oasm_context_t *context, ast_t *function);
oasm_status_t assembler_build(const oasm_context_t *context, vm_emitter_t *app);

#endif
