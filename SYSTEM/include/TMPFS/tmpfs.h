/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#ifndef TMPFS_H
#define TMPFS_H

#include <CORE/rsmgr.h>

typedef struct _core_tmpfs core_tmpfs_t;

core_tmpfs_t *core_tmpfs_mount(core_t *core, const char *path);

core_status_t core_tmpfs_from_initrd(core_tmpfs_t *mount, const void *archive, size_t size);

#endif
