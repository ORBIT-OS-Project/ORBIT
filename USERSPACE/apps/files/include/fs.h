/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#ifndef FILES_FS_H
#define FILES_FS_H

#include "files.h"
#include <orbit/status.h>
#include <stdbool.h>
#include <stdint.h>

const char *fs_status_message(orbit_status_t status);
orbit_status_t fs_load_directory(
    const char *path,
    files_entry_t *entries,
    uint32_t max_entries,
    uint32_t *out_count,
    bool *out_truncated,
    const char **out_error_prefix);
orbit_status_t fs_launch_app(const char *dir, const char *name, const char **out_error_prefix);

#endif
