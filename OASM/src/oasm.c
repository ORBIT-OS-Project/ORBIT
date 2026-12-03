/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#include <oasm.h>
#include <stdlib.h>

static void *_host_proc(void *data, mem_mode_t mode, void *old, size_t old_size, size_t size)
{
    (void) data;
    (void) old_size;
    if (mode == MEM_FREE) {
        free(old);
        return NULL;
    }
    return realloc(old, size);
}

mem_allocator_t oasm_host_allocator(void)
{
    return (mem_allocator_t){.proc = _host_proc};
}

static oasm_context_t _context(lexer_t lexer)
{
    oasm_context_t context = {.lexer = lexer};
    mem_arena_init(&context.arena, oasm_host_allocator());
    return context;
}

oasm_context_t oasm_context_init_from_string(const char *source)
{
    return _context(lexer_init_from_string(source));
}

oasm_context_t oasm_context_init_from_file(FILE *file)
{
    return _context(lexer_init_from_file(file));
}

void oasm_context_deinit(oasm_context_t *context)
{
    mem_arena_deinit(&context->arena);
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
