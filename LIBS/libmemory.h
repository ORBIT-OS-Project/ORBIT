/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#ifndef LIBMEMORY_H
#define LIBMEMORY_H

#include <stddef.h>

#define MEM_ALIGN_TO(x, y) ((((x) + (y) - 1u) / (y)) * (y))
#define MEM_ALIGNMENT 16u
#define MEM_PAGE_SIZE 4096u
#define MEM_BUDDY_ORDERS 32u

typedef enum { MEM_ALLOC, MEM_RESIZE, MEM_FREE } mem_mode_t;

typedef void *(*mem_proc_t)(void *data, mem_mode_t mode, void *old, size_t old_size, size_t size);

typedef struct
{
    mem_proc_t proc;
    void *data;
} mem_allocator_t;

void *mem_alloc(mem_allocator_t allocator, size_t size);
void *mem_resize(mem_allocator_t allocator, void *old, size_t old_size, size_t size);
void mem_free(mem_allocator_t allocator, void *pointer, size_t size);

typedef struct _mem_arena_block mem_arena_block_t;

typedef struct
{
    mem_allocator_t parent;
    mem_arena_block_t *tail;
} mem_arena_t;

typedef struct
{
    mem_arena_t *arena;
    mem_arena_block_t *tail;
    size_t used;
} mem_arena_temp_t;

void mem_arena_init(mem_arena_t *arena, mem_allocator_t parent);
void *mem_arena_alloc(mem_arena_t *arena, size_t size);
void mem_arena_reset(mem_arena_t *arena);
void mem_arena_deinit(mem_arena_t *arena);
mem_arena_temp_t mem_arena_temp_begin(mem_arena_t *arena);
void mem_arena_temp_end(mem_arena_temp_t temp);

typedef struct _mem_pool_node mem_pool_node_t;

typedef struct
{
    mem_allocator_t parent;
    mem_pool_node_t *blocks;
    mem_pool_node_t *free;
    size_t chunk_size;
    size_t block_size;
} mem_pool_t;

void mem_pool_init(mem_pool_t *pool, mem_allocator_t parent, size_t chunk_size);
void *mem_pool_alloc(mem_pool_t *pool);
void mem_pool_free(mem_pool_t *pool, void *pointer);
void mem_pool_deinit(mem_pool_t *pool);

typedef struct _mem_freelist_node mem_freelist_node_t;

typedef struct
{
    mem_allocator_t parent;
    mem_freelist_node_t *regions;
    mem_freelist_node_t *free;
} mem_freelist_t;

void mem_freelist_init(mem_freelist_t *list, mem_allocator_t parent);
void *mem_freelist_alloc(mem_freelist_t *list, size_t size);
void *mem_freelist_resize(mem_freelist_t *list, void *old, size_t size);
void mem_freelist_free(mem_freelist_t *list, void *pointer);
void mem_freelist_deinit(mem_freelist_t *list);

typedef struct _mem_buddy_region mem_buddy_region_t;
typedef struct _mem_buddy_node mem_buddy_node_t;

typedef struct
{
    mem_buddy_region_t *regions;
    mem_buddy_node_t *free[MEM_BUDDY_ORDERS];
} mem_buddy_t;

void mem_buddy_init(mem_buddy_t *buddy);
int mem_buddy_add_region(mem_buddy_t *buddy, void *memory, size_t size);
mem_allocator_t mem_buddy_allocator(mem_buddy_t *buddy);

#endif
