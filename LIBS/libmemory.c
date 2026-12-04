/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#include "libmemory.h"

#include <stdint.h>
#include <string.h>

#define _HEADER MEM_ALIGNMENT
#define _FREELIST_MIN (2u * MEM_ALIGNMENT)
#define _BUDDY_FREE 0x80u
#define _ARENA_HEADER MEM_ALIGN_TO(sizeof(mem_arena_block_t), MEM_ALIGNMENT)

struct _mem_arena_block
{
    mem_arena_block_t *prev;
    size_t used;
    size_t capacity;
};

struct _mem_pool_node
{
    mem_pool_node_t *next;
};

struct _mem_freelist_node
{
    mem_freelist_node_t *next;
    size_t size;
};

struct _mem_buddy_region
{
    mem_buddy_region_t *next;
    unsigned char *base;
    size_t pages;
    unsigned char *meta;
};

struct _mem_buddy_node
{
    mem_buddy_node_t *next;
    mem_buddy_node_t *prev;
};

static size_t _power_of_two(size_t size)
{
    size_t result = MEM_PAGE_SIZE;
    while (result < size && result <= ((size_t) -1) / 2u)
        result *= 2u;
    return result < size ? 0 : result;
}

void *mem_alloc(mem_allocator_t allocator, size_t size)
{
    void *pointer;
    if (size == 0)
        return NULL;
    pointer = allocator.proc(allocator.data, MEM_ALLOC, NULL, 0, size);
    if (pointer != NULL)
        memset(pointer, 0, size);
    return pointer;
}

void *mem_resize(mem_allocator_t allocator, void *old, size_t old_size, size_t size)
{
    unsigned char *pointer;
    if (old == NULL)
        return mem_alloc(allocator, size);
    pointer = allocator.proc(allocator.data, MEM_RESIZE, old, old_size, size);
    if (pointer != NULL && size > old_size)
        memset(pointer + old_size, 0, size - old_size);
    return pointer;
}

void mem_free(mem_allocator_t allocator, void *pointer, size_t size)
{
    if (pointer != NULL)
        allocator.proc(allocator.data, MEM_FREE, pointer, size, 0);
}

static unsigned char *_arena_data(mem_arena_block_t *block)
{
    return (unsigned char *) block + _ARENA_HEADER;
}

static void _arena_drop(mem_arena_t *arena)
{
    mem_arena_block_t *block = arena->tail;
    arena->tail = block->prev;
    mem_free(arena->parent, block, _ARENA_HEADER + block->capacity);
}

void mem_arena_init(mem_arena_t *arena, mem_allocator_t parent)
{
    arena->parent = parent;
    arena->tail = NULL;
}

void *mem_arena_alloc(mem_arena_t *arena, size_t size)
{
    mem_arena_block_t *block = arena->tail;
    size_t start = block != NULL ? MEM_ALIGN_TO(block->used, MEM_ALIGNMENT) : 0, total;
    if (block == NULL || start > block->capacity || size > block->capacity - start) {
        if (size > ((size_t) -1) / 2u || (total = _power_of_two(_ARENA_HEADER + size)) == 0
            || (block = arena->parent.proc(arena->parent.data, MEM_ALLOC, NULL, 0, total)) == NULL)
            return NULL;
        block->prev = arena->tail;
        block->capacity = total - _ARENA_HEADER;
        arena->tail = block;
        start = 0;
    }
    block->used = start + size;
    memset(_arena_data(block) + start, 0, size);
    return _arena_data(block) + start;
}

void mem_arena_reset(mem_arena_t *arena)
{
    if (arena->tail == NULL)
        return;
    while (arena->tail->prev != NULL)
        _arena_drop(arena);
    arena->tail->used = 0;
}

void mem_arena_deinit(mem_arena_t *arena)
{
    while (arena->tail != NULL)
        _arena_drop(arena);
}

mem_arena_temp_t mem_arena_temp_begin(mem_arena_t *arena)
{
    mem_arena_temp_t temp;
    temp.arena = arena;
    temp.tail = arena->tail;
    temp.used = arena->tail != NULL ? arena->tail->used : 0;
    return temp;
}

void mem_arena_temp_end(mem_arena_temp_t temp)
{
    mem_arena_t *arena = temp.arena;
    while (arena->tail != temp.tail && (temp.tail != NULL || arena->tail->prev != NULL))
        _arena_drop(arena);
    if (arena->tail != NULL)
        arena->tail->used = temp.tail != NULL ? temp.used : 0;
}

void mem_pool_init(mem_pool_t *pool, mem_allocator_t parent, size_t chunk_size)
{
    pool->parent = parent;
    pool->blocks = NULL;
    pool->free = NULL;
    pool->chunk_size = MEM_ALIGN_TO(chunk_size, MEM_ALIGNMENT);
    pool->block_size = _power_of_two(_HEADER + pool->chunk_size);
}

void *mem_pool_alloc(mem_pool_t *pool)
{
    mem_pool_node_t *chunk;
    if (pool->free == NULL) {
        mem_pool_node_t *block = mem_alloc(pool->parent, pool->block_size);
        size_t count;
        if (block == NULL)
            return NULL;
        block->next = pool->blocks;
        pool->blocks = block;
        count = (pool->block_size - _HEADER) / pool->chunk_size;
        while (count-- != 0)
            mem_pool_free(pool, (unsigned char *) block + _HEADER + count * pool->chunk_size);
    }
    chunk = pool->free;
    pool->free = chunk->next;
    memset(chunk, 0, pool->chunk_size);
    return chunk;
}

void mem_pool_free(mem_pool_t *pool, void *pointer)
{
    mem_pool_node_t *chunk = pointer;
    if (chunk == NULL)
        return;
    chunk->next = pool->free;
    pool->free = chunk;
}

void mem_pool_deinit(mem_pool_t *pool)
{
    while (pool->blocks != NULL) {
        mem_pool_node_t *next = pool->blocks->next;
        mem_free(pool->parent, pool->blocks, pool->block_size);
        pool->blocks = next;
    }
    pool->free = NULL;
}

static size_t _freelist_need(size_t size)
{
    size_t need = MEM_ALIGN_TO(size + _HEADER, MEM_ALIGNMENT);
    return need < _FREELIST_MIN ? _FREELIST_MIN : need;
}

static void _freelist_insert(mem_freelist_t *list, unsigned char *address, size_t size)
{
    mem_freelist_node_t *previous = NULL, *next = list->free, *node;
    while (next != NULL && (unsigned char *) next < address) {
        previous = next;
        next = next->next;
    }
    node = (mem_freelist_node_t *) address;
    node->size = size;
    node->next = next;
    if (next != NULL && address + size == (unsigned char *) next) {
        node->size += next->size;
        node->next = next->next;
    }
    if (previous != NULL && (unsigned char *) previous + previous->size == address) {
        previous->size += node->size;
        previous->next = node->next;
    } else if (previous != NULL)
        previous->next = node;
    else
        list->free = node;
}

static void *_freelist_take(mem_freelist_t *list, size_t need)
{
    mem_freelist_node_t **link = &list->free, *node;
    while (*link != NULL && (*link)->size < need)
        link = &(*link)->next;
    node = *link;
    if (node == NULL)
        return NULL;
    if (node->size - need >= _FREELIST_MIN) {
        mem_freelist_node_t *rest = (mem_freelist_node_t *) ((unsigned char *) node + need);
        rest->size = node->size - need;
        rest->next = node->next;
        *link = rest;
        node->size = need;
    } else
        *link = node->next;
    return (unsigned char *) node + _HEADER;
}

void mem_freelist_init(mem_freelist_t *list, mem_allocator_t parent)
{
    list->parent = parent;
    list->regions = NULL;
    list->free = NULL;
}

void *mem_freelist_alloc(mem_freelist_t *list, size_t size)
{
    mem_freelist_node_t *region;
    size_t need, total;
    void *pointer;
    if (size == 0 || size > ((size_t) -1) / 2u)
        return NULL;
    need = _freelist_need(size);
    pointer = _freelist_take(list, need);
    if (pointer != NULL)
        return pointer;
    total = _power_of_two(_HEADER + need);
    if (total == 0 || (region = mem_alloc(list->parent, total)) == NULL)
        return NULL;
    region->size = total;
    region->next = list->regions;
    list->regions = region;
    _freelist_insert(list, (unsigned char *) region + _HEADER, total - _HEADER);
    return _freelist_take(list, need);
}

void mem_freelist_free(mem_freelist_t *list, void *pointer)
{
    mem_freelist_node_t *node;
    if (pointer == NULL)
        return;
    node = (mem_freelist_node_t *) ((unsigned char *) pointer - _HEADER);
    _freelist_insert(list, (unsigned char *) node, node->size);
}

void *mem_freelist_resize(mem_freelist_t *list, void *old, size_t size)
{
    mem_freelist_node_t *node, **link;
    size_t need;
    void *pointer;
    if (old == NULL)
        return mem_freelist_alloc(list, size);
    if (size == 0 || size > ((size_t) -1) / 2u)
        return NULL;
    need = _freelist_need(size);
    node = (mem_freelist_node_t *) ((unsigned char *) old - _HEADER);
    link = &list->free;
    while (*link != NULL && *link < node)
        link = &(*link)->next;
    if (need > node->size && *link != NULL
        && (unsigned char *) *link == (unsigned char *) node + node->size
        && node->size + (*link)->size >= need) {
        node->size += (*link)->size;
        *link = (*link)->next;
    }
    if (need <= node->size) {
        if (node->size - need >= _FREELIST_MIN) {
            _freelist_insert(list, (unsigned char *) node + need, node->size - need);
            node->size = need;
        }
        return old;
    }
    pointer = mem_freelist_alloc(list, size);
    if (pointer != NULL) {
        memcpy(pointer, old, node->size - _HEADER);
        mem_freelist_free(list, old);
    }
    return pointer;
}

void mem_freelist_deinit(mem_freelist_t *list)
{
    while (list->regions != NULL) {
        mem_freelist_node_t *next = list->regions->next;
        mem_free(list->parent, list->regions, list->regions->size);
        list->regions = next;
    }
    list->free = NULL;
}

static mem_buddy_region_t *_buddy_region(const mem_buddy_t *buddy, const void *pointer)
{
    mem_buddy_region_t *region;
    for (region = buddy->regions; region != NULL; region = region->next)
        if ((const unsigned char *) pointer >= region->base
            && (const unsigned char *) pointer < region->base + region->pages * MEM_PAGE_SIZE)
            return region;
    return NULL;
}

static void _buddy_push(mem_buddy_t *buddy, mem_buddy_region_t *region, size_t page, unsigned order)
{
    mem_buddy_node_t *node = (mem_buddy_node_t *) (region->base + page * MEM_PAGE_SIZE);
    region->meta[page] = (unsigned char) ((order + 1u) | _BUDDY_FREE);
    node->prev = NULL;
    node->next = buddy->free[order];
    if (node->next != NULL)
        node->next->prev = node;
    buddy->free[order] = node;
}

static void _buddy_remove(mem_buddy_t *buddy, mem_buddy_region_t *region, size_t page, unsigned order)
{
    mem_buddy_node_t *node = (mem_buddy_node_t *) (region->base + page * MEM_PAGE_SIZE);
    if (node->prev != NULL)
        node->prev->next = node->next;
    else
        buddy->free[order] = node->next;
    if (node->next != NULL)
        node->next->prev = node->prev;
    region->meta[page] = 0;
}

static int _buddy_is_free(const mem_buddy_region_t *region, size_t page, unsigned order)
{
    return page < region->pages && region->pages - page >= ((size_t) 1 << order)
           && region->meta[page] == (unsigned char) ((order + 1u) | _BUDDY_FREE);
}

static int _buddy_order(size_t size, unsigned *out_order)
{
    size_t pages = (size + MEM_PAGE_SIZE - 1u) / MEM_PAGE_SIZE;
    unsigned order = 0;
    if (size > ((size_t) -1) - MEM_PAGE_SIZE)
        return 0;
    while (order < MEM_BUDDY_ORDERS && ((size_t) 1 << order) < pages)
        order++;
    *out_order = order;
    return order < MEM_BUDDY_ORDERS;
}

static void *_buddy_alloc(mem_buddy_t *buddy, size_t size, int growing)
{
    mem_buddy_region_t *region;
    mem_buddy_node_t *node;
    unsigned order, current;
    size_t page;
    if (!_buddy_order(size, &order))
        return NULL;
    current = order;
    while (current < MEM_BUDDY_ORDERS && buddy->free[current] == NULL)
        current++;
    if (current == MEM_BUDDY_ORDERS)
        return NULL;
    if (growing && current == order && order + 1u < MEM_BUDDY_ORDERS
        && buddy->free[order + 1u] != NULL)
        current++;
    node = buddy->free[current];
    region = _buddy_region(buddy, node);
    page = (size_t) ((unsigned char *) node - region->base) / MEM_PAGE_SIZE;
    _buddy_remove(buddy, region, page, current);
    while (current > order) {
        current--;
        _buddy_push(buddy, region, page + ((size_t) 1 << current), current);
    }
    region->meta[page] = (unsigned char) (order + 1u);
    return node;
}

static void _buddy_free(mem_buddy_t *buddy, void *pointer)
{
    mem_buddy_region_t *region = _buddy_region(buddy, pointer);
    size_t page = (size_t) ((unsigned char *) pointer - region->base) / MEM_PAGE_SIZE;
    unsigned order = (unsigned) region->meta[page] - 1u;
    region->meta[page] = 0;
    while (order + 1u < MEM_BUDDY_ORDERS) {
        size_t other = page ^ ((size_t) 1 << order);
        if (!_buddy_is_free(region, other, order))
            break;
        _buddy_remove(buddy, region, other, order);
        if (other < page)
            page = other;
        order++;
    }
    _buddy_push(buddy, region, page, order);
}

static void *_buddy_resize(mem_buddy_t *buddy, void *old, size_t size)
{
    mem_buddy_region_t *region = _buddy_region(buddy, old);
    size_t page = (size_t) ((unsigned char *) old - region->base) / MEM_PAGE_SIZE;
    unsigned order = (unsigned) region->meta[page] - 1u, target, level;
    void *pointer;
    if (!_buddy_order(size, &target))
        return NULL;
    if (target <= order) {
        for (level = order; level > target; level--)
            _buddy_push(buddy, region, page + ((size_t) 1 << (level - 1u)), level - 1u);
        region->meta[page] = (unsigned char) (target + 1u);
        return old;
    }
    for (level = order; level < target; level++)
        if ((page & ((size_t) 1 << level)) != 0
            || !_buddy_is_free(region, page + ((size_t) 1 << level), level))
            break;
    if (level == target) {
        for (level = order; level < target; level++)
            _buddy_remove(buddy, region, page + ((size_t) 1 << level), level);
        region->meta[page] = (unsigned char) (target + 1u);
        return old;
    }
    pointer = _buddy_alloc(buddy, size, 1);
    if (pointer != NULL) {
        memcpy(pointer, old, (size_t) MEM_PAGE_SIZE << order);
        _buddy_free(buddy, old);
    }
    return pointer;
}

static void *_buddy_proc(void *data, mem_mode_t mode, void *old, size_t old_size, size_t size)
{
    (void) old_size;
    switch (mode) {
    case MEM_ALLOC:
        return _buddy_alloc(data, size, 0);
    case MEM_RESIZE:
        return _buddy_resize(data, old, size);
    case MEM_FREE:
        _buddy_free(data, old);
        break;
    }
    return NULL;
}

void mem_buddy_init(mem_buddy_t *buddy)
{
    memset(buddy, 0, sizeof(*buddy));
}

int mem_buddy_add_region(mem_buddy_t *buddy, void *memory, size_t size)
{
    uintptr_t start = MEM_ALIGN_TO((uintptr_t) memory, MEM_ALIGNMENT);
    uintptr_t end = (uintptr_t) memory + size;
    mem_buddy_region_t *region = (mem_buddy_region_t *) start;
    size_t page = 0;
    uintptr_t base;
    if (memory == NULL || end < start || end - start < sizeof(*region) + MEM_PAGE_SIZE)
        return 0;
    base = MEM_ALIGN_TO(start + sizeof(*region) + (end - start) / MEM_PAGE_SIZE, MEM_PAGE_SIZE);
    if (base >= end || end - base < MEM_PAGE_SIZE)
        return 0;
    region->base = (unsigned char *) base;
    region->pages = (size_t) (end - base) / MEM_PAGE_SIZE;
    region->meta = (unsigned char *) (region + 1);
    memset(region->meta, 0, region->pages);
    region->next = buddy->regions;
    buddy->regions = region;
    while (page < region->pages) {
        unsigned order = 0;
        while (order + 1u < MEM_BUDDY_ORDERS && page % ((size_t) 2 << order) == 0
               && region->pages - page >= ((size_t) 2 << order))
            order++;
        _buddy_push(buddy, region, page, order);
        page += (size_t) 1 << order;
    }
    return 1;
}

mem_allocator_t mem_buddy_allocator(mem_buddy_t *buddy)
{
    mem_allocator_t allocator;
    allocator.proc = _buddy_proc;
    allocator.data = buddy;
    return allocator;
}
