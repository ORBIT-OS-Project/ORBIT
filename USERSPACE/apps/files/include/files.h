/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#ifndef FILES_H
#define FILES_H

#include <stdint.h>

#define ROOT_PATH "file://"
#define SURFACE_ROOT_PATH "surface://"
#define APP_TITLE "Files"

enum {
    FS_KIND_FILE = 1u,
    FS_KIND_DIR = 2u,
    PATH_CAP = 512u,
    NAME_CAP = 128u,
    STATUS_CAP = 256u,
    MAX_ENTRIES = 128u,
};

enum {
    ID_UP = 1,
    ID_REFRESH,
    ID_PATH_INPUT,
    ID_GO,
    ID_CANVAS,
    ID_STATUS,
};

typedef struct
{
    char name[NAME_CAP];
    uint32_t kind;
    uint64_t size;
    uint64_t child_count;
    int32_t x;
    int32_t y;
} files_entry_t;

#endif
