/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#ifndef CORE_MEMORY_H
#define CORE_MEMORY_H

#include <stddef.h>

#define ALIGN_TO(x, y) (((x) + (y) - 1) / (y)) * (y)

#define ARENA_BLOCK_SIZE 4096

typedef struct _arena_block arena_block_t;
struct _arena_block
{
    arena_block_t *prev;
    void *data;
    size_t size;
    size_t capacity;
};

typedef struct
{
    arena_block_t *tail;
} arena_t;

arena_t arena_init(void);

void *arena_alloc(arena_t *arena, size_t size);

void arena_deinit(arena_t *arena);

#endif
