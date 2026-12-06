/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: LGPL-3.0
 */

#include <stdint.h>
#include <string.h>

static void _vm_copy(void *dst, const void *src, uint32_t size)
{
    asm("copy r0, r1, r2\nret");
}

void *memcpy(void *dst, const void *src, size_t size)
{
    if (size != 0 && dst != src)
        _vm_copy(dst, src, (uint32_t) size);
    return dst;
}

void *memmove(void *dst, const void *src, size_t size)
{
    if (size != 0 && dst != src)
        _vm_copy(dst, src, (uint32_t) size);
    return dst;
}

void *memset(void *dst, int value, size_t size)
{
    uint8_t *bytes = dst;
    uint8_t byte = (uint8_t) value;
    for (size_t i = 0; i < size; ++i)
        bytes[i] = byte;
    return dst;
}

int memcmp(const void *lhs, const void *rhs, size_t size)
{
    const uint8_t *a = lhs;
    const uint8_t *b = rhs;
    for (size_t i = 0; i < size; ++i) {
        if (a[i] != b[i])
            return (int) a[i] - (int) b[i];
    }
    return 0;
}

size_t strlen(const char *str)
{
    size_t len = 0;
    while (str[len] != '\0')
        ++len;
    return len;
}

size_t strnlen(const char *str, size_t max_len)
{
    size_t len = 0;
    while (len < max_len && str[len] != '\0')
        ++len;
    return len;
}

int strcmp(const char *lhs, const char *rhs)
{
    while (*lhs != '\0' && *lhs == *rhs) {
        ++lhs;
        ++rhs;
    }
    return (int) (uint8_t) *lhs - (int) (uint8_t) *rhs;
}

int strncmp(const char *lhs, const char *rhs, size_t max_len)
{
    for (size_t i = 0; i < max_len; ++i) {
        if (lhs[i] != rhs[i] || lhs[i] == '\0')
            return (int) (uint8_t) lhs[i] - (int) (uint8_t) rhs[i];
    }
    return 0;
}

char *strcpy(char *dst, const char *src)
{
    char *out = dst;
    while ((*out++ = *src++) != '\0') {
    }
    return dst;
}

char *strncpy(char *dst, const char *src, size_t max_len)
{
    size_t i = 0;
    for (; i < max_len && src[i] != '\0'; ++i)
        dst[i] = src[i];
    for (; i < max_len; ++i)
        dst[i] = '\0';
    return dst;
}

char *strchr(const char *str, int ch)
{
    char target = (char) ch;
    for (;; ++str) {
        if (*str == target)
            return (char *) str;
        if (*str == '\0')
            return NULL;
    }
}
