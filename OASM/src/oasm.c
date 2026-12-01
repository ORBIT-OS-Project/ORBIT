/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#include <oasm.h>

oasm_context_t oasm_context_init_from_string(const char *source)
{
    return (oasm_context_t){
        .lexer = lexer_init_from_string(source),
        .arena = arena_init(),
    };
}

oasm_context_t oasm_context_init_from_file(FILE *file)
{
    return (oasm_context_t){
        .lexer = lexer_init_from_file(file),
        .arena = arena_init(),
    };
}

void oasm_context_deinit(oasm_context_t *context)
{
    arena_deinit(&context->arena);
    *context = (oasm_context_t){0};
}

oasm_status_t oasm_ok(void)
{
    return (oasm_status_t){0};
}

oasm_status_t oasm_error(token_t token, const char *message)
{
    return (oasm_status_t){
        .status = OASM_ERROR,
        .line = token.line,
        .column = token.column,
        .message = message,
    };
}
