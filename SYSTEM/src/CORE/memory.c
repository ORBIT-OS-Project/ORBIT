/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#include <CORE/memory.h>
#include <stdlib.h>

static arena_block_t *_new_arena_block(size_t block_size)
{
    arena_block_t *block = malloc(sizeof(arena_block_t));
    if (!block)
        return NULL;

    block->data = malloc(block_size);
    if (!block->data) {
        free(block);
        return NULL;
    }
    block->size = 0;
    block->capacity = block_size;
    block->prev = NULL;

    return block;
}

arena_t arena_init(void)
{
    return (arena_t){NULL};
}

void *arena_alloc(arena_t *arena, size_t size)
{
    size_t block_size = ALIGN_TO(size, ARENA_BLOCK_SIZE);
    arena_block_t *block;
    void *alloc;

    if (arena == NULL)
        return NULL;
    if (arena->tail == NULL || arena->tail->size + size > arena->tail->capacity) {
        block = _new_arena_block(block_size);
        if (block == NULL)
            return NULL;
        block->prev = arena->tail;
        arena->tail = block;
    }

    alloc = arena->tail->data + arena->tail->size;
    arena->tail->size += ALIGN_TO(size, sizeof(void *));
    return alloc;
}

void arena_deinit(arena_t *arena)
{
    if (arena == NULL)
        return;
    while (arena->tail) {
        arena_block_t *prev = arena->tail->prev;
        free(arena->tail->data);
        free(arena->tail);
        arena->tail = prev;
    }
}
