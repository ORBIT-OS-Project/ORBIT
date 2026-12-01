/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#ifndef CORE_FS_H
#define CORE_FS_H

#include <stdint.h>

typedef enum {
    CORE_FS_RIGHT_READ = 1 << 0,
    CORE_FS_RIGHT_WRITE = 1 << 1,
    CORE_FS_RIGHT_LIST = 1 << 2,
    CORE_FS_RIGHT_CREATE = 1 << 3,
    CORE_FS_RIGHT_REMOVE = 1 << 4,
    CORE_FS_RIGHT_DESCRIBE = 1 << 5
} core_fs_right_t;

typedef enum {
    CORE_FS_OP_READ = 1,
    CORE_FS_OP_WRITE = 2,
    CORE_FS_OP_CREATE = 3,
    CORE_FS_OP_REMOVE = 4
} core_fs_op_t;

typedef struct
{
    uint32_t kind;
    uint64_t size;
    uint64_t child_count;
} core_fs_info_t;

#endif
