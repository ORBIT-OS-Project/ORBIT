/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#include "path.h"
#include "files.h"
#include <string.h>

static char _ascii_lower(char ch)
{
    return (ch >= 'A' && ch <= 'Z') ? (char) (ch + ('a' - 'A')) : ch;
}

void strbuf_init(strbuf_t *buf, char *data, uint32_t cap)
{
    buf->data = data;
    buf->cap = cap;
    buf->len = 0;
    if (cap != 0)
        data[0] = '\0';
}

void strbuf_puts(strbuf_t *buf, const char *str)
{
    if (buf->cap == 0 || str == NULL)
        return;
    while (*str != '\0' && buf->len + 1u < buf->cap)
        buf->data[buf->len++] = *str++;
    buf->data[buf->len] = '\0';
}

void strbuf_put_u64(strbuf_t *buf, uint64_t value)
{
    char digits[24];
    uint32_t count = 0;
    do {
        digits[count++] = (char) ('0' + (value % 10u));
        value /= 10u;
    } while (value != 0);
    while (count != 0 && buf->len + 1u < buf->cap)
        buf->data[buf->len++] = digits[--count];
    if (buf->cap != 0)
        buf->data[buf->len] = '\0';
}

void format_size(uint64_t size, char *out, uint32_t cap)
{
    strbuf_t buf;
    strbuf_init(&buf, out, cap);
    if (size < 1024u) {
        strbuf_put_u64(&buf, size);
        strbuf_puts(&buf, " B");
    } else if (size < 1024u * 1024u) {
        strbuf_put_u64(&buf, size / 1024u);
        strbuf_puts(&buf, " KB");
    } else {
        strbuf_put_u64(&buf, size / (1024u * 1024u));
        strbuf_puts(&buf, " MB");
    }
}

int str_casecmp(const char *a, const char *b)
{
    while (*a != '\0' && *b != '\0') {
        char la = _ascii_lower(*a);
        char lb = _ascii_lower(*b);
        if (la != lb)
            return la < lb ? -1 : 1;
        a++;
        b++;
    }
    return *a == *b ? 0 : (*a == '\0' ? -1 : 1);
}

bool path_is_root(const char *path)
{
    return strcmp(path, ROOT_PATH) == 0;
}

bool path_is_app(const char *name)
{
    size_t len = strlen(name);
    return len >= 4u && str_casecmp(name + len - 4u, ".orb") == 0;
}

bool path_join(const char *dir, const char *name, char *out, uint32_t cap)
{
    size_t dir_len = strlen(dir);
    size_t name_len = strlen(name);
    bool need_slash = dir_len > 0 && dir[dir_len - 1u] != '/';
    if (dir_len + (need_slash ? 1u : 0u) + name_len + 1u > cap)
        return false;

    strbuf_t buf;
    strbuf_init(&buf, out, cap);
    strbuf_puts(&buf, dir);
    if (need_slash)
        strbuf_puts(&buf, "/");
    strbuf_puts(&buf, name);
    return true;
}

bool path_parent(const char *path, char *out, uint32_t cap)
{
    size_t root_len = strlen(ROOT_PATH);
    size_t len = strlen(path);
    if (len <= root_len || strncmp(path, ROOT_PATH, root_len) != 0)
        return false;

    size_t cut = len;
    while (cut > root_len && path[cut - 1u] != '/')
        cut--;
    if (cut > root_len && path[cut - 1u] == '/')
        cut--;
    if (cut < root_len)
        cut = root_len;
    if (cut + 1u > cap)
        return false;

    memcpy(out, path, cut);
    out[cut] = '\0';
    return true;
}

bool path_normalize(const char *raw, char *out, uint32_t cap)
{
    size_t root_len = strlen(ROOT_PATH);
    while (*raw == ' ' || *raw == '\t')
        raw++;
    size_t len = strlen(raw);
    while (len > 0 && (raw[len - 1u] == ' ' || raw[len - 1u] == '\t'))
        len--;
    if (len == 0) {
        if (root_len + 1u > cap)
            return false;
        strcpy(out, ROOT_PATH);
        return true;
    }
    if (len < root_len || strncmp(raw, ROOT_PATH, root_len) != 0)
        return false;
    while (len > root_len && raw[len - 1u] == '/')
        len--;
    if (len + 1u > cap)
        return false;

    memcpy(out, raw, len);
    out[len] = '\0';
    return true;
}
