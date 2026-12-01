/*
 * Copyright (c) 2026, Rui Ueyama <rui314@gmail.com>
 * SPDX-License-Identifier: MIT
 */

#include "occ.h"

void strarray_push(string_array_t *arr, char *s)
{
    if (!arr->data) {
        arr->data = calloc(8, sizeof(char *));
        arr->capacity = 8;
    }

    if (arr->capacity == arr->len) {
        arr->data = realloc(arr->data, sizeof(char *) * arr->capacity * 2);
        arr->capacity *= 2;
        for (int i = arr->len; i < arr->capacity; i++)
            arr->data[i] = NULL;
    }

    arr->data[arr->len++] = s;
}

char *format(char *fmt, ...)
{
    char *buf;
    size_t buflen;
    FILE *out = open_memstream(&buf, &buflen);

    va_list ap;
    va_start(ap, fmt);
    vfprintf(out, fmt, ap);
    va_end(ap);
    fclose(out);
    return buf;
}
