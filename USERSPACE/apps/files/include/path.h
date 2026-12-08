/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#ifndef FILES_PATH_H
#define FILES_PATH_H

#include <stdbool.h>
#include <stdint.h>

typedef struct
{
    char *data;
    uint32_t cap;
    uint32_t len;
} strbuf_t;

void strbuf_init(strbuf_t *buf, char *data, uint32_t cap);
void strbuf_puts(strbuf_t *buf, const char *str);
void strbuf_put_u64(strbuf_t *buf, uint64_t value);

void format_size(uint64_t size, char *out, uint32_t cap);
int str_casecmp(const char *a, const char *b);

bool path_is_root(const char *path);
bool path_is_app(const char *name);
bool path_join(const char *dir, const char *name, char *out, uint32_t cap);
bool path_parent(const char *path, char *out, uint32_t cap);
bool path_normalize(const char *raw, char *out, uint32_t cap);

#endif
