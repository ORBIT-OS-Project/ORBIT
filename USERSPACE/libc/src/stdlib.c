/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: LGPL-3.0
 */

#include <stdlib.h>
#include <string.h>

static void *_vm_alloc(uint32_t size)
{
    asm("allocr r0, r0\nret");
    return NULL;
}

static void *_vm_realloc(void *ptr, uint32_t size)
{
    asm("reallocr r0, r1\nret");
    return NULL;
}

static void _vm_free(void *ptr)
{
    asm("free r0\nret");
}

void *malloc(size_t size)
{
    if (size == 0)
        size = 1;
    if (size > UINT32_MAX)
        return NULL;
    return _vm_alloc((uint32_t) size);
}

void *calloc(size_t count, size_t size)
{
    if (count != 0 && size > UINT32_MAX / count)
        return NULL;
    size_t total = count * size;
    void *ptr = malloc(total);
    if (ptr != NULL && total != 0)
        memset(ptr, 0, total);
    return ptr;
}

void *realloc(void *ptr, size_t size)
{
    if (ptr == NULL)
        return malloc(size);
    if (size == 0) {
        free(ptr);
        return NULL;
    }
    if (size > UINT32_MAX)
        return NULL;
    return _vm_realloc(ptr, (uint32_t) size);
}

void free(void *ptr)
{
    if (ptr == NULL)
        return;
    _vm_free(ptr);
}

void exit(int status)
{
    (void) status;
    asm("exit");
    for (;;) {
    }
}

int abs(int value)
{
    return value < 0 ? -value : value;
}

long labs(long value)
{
    return value < 0 ? -value : value;
}
