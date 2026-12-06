/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: LGPL-3.0
 */

#ifndef ORBIT_LIBC_STRING_H
#define ORBIT_LIBC_STRING_H

#include <stddef.h>

void *memcpy(void *dst, const void *src, size_t size);
void *memmove(void *dst, const void *src, size_t size);
void *memset(void *dst, int value, size_t size);
int memcmp(const void *lhs, const void *rhs, size_t size);

size_t strlen(const char *str);
size_t strnlen(const char *str, size_t max_len);
int strcmp(const char *lhs, const char *rhs);
int strncmp(const char *lhs, const char *rhs, size_t max_len);
char *strcpy(char *dst, const char *src);
char *strncpy(char *dst, const char *src, size_t max_len);
char *strchr(const char *str, int ch);

#endif
