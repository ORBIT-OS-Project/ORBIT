/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#include "fs.h"
#include "path.h"
#include <CORE/fs.h>
#include <orbit/rsrc.h>
#include <orbit/task.h>
#include <orbit/ui.h>
#include <string.h>

enum {
    LIST_BUF_CAP = 4096u,
};

static uint8_t _list_buf[LIST_BUF_CAP];

static void _sort_entries(files_entry_t *entries, uint32_t count)
{
    for (uint32_t i = 1u; i < count; ++i) {
        files_entry_t key = entries[i];
        uint32_t j = i;
        while (j > 0) {
            const files_entry_t *prev = &entries[j - 1u];
            bool prev_dir = prev->kind == FS_KIND_DIR;
            bool key_dir = key.kind == FS_KIND_DIR;
            if (prev_dir != key_dir ? prev_dir : str_casecmp(prev->name, key.name) <= 0)
                break;
            entries[j] = entries[j - 1u];
            j--;
        }
        entries[j] = key;
    }
}

const char *fs_status_message(orbit_status_t status)
{
    if (status == ORBIT_OK)
        return "OK";
    if (status == ORBIT_ERR_NOT_FOUND)
        return "Not found";
    if (status == ORBIT_ERR_PERMISSION_DENIED)
        return "Permission denied";
    if (status == ORBIT_ERR_ALREADY_EXISTS)
        return "Already exists";
    if (status == ORBIT_ERR_NOT_DIRECTORY)
        return "Not a directory";
    if (status == ORBIT_ERR_IS_DIRECTORY)
        return "Is a directory";
    if (status == ORBIT_ERR_NOT_SUPPORTED)
        return "Not supported";
    if (status == ORBIT_ERR_NO_MEMORY)
        return "Out of memory";
    if (status == ORBIT_ERR_INVALID_ARGUMENT)
        return "Invalid argument";
    return "Operation failed";
}

orbit_status_t fs_load_directory(
    const char *path,
    files_entry_t *entries,
    uint32_t max_entries,
    uint32_t *out_count,
    bool *out_truncated,
    const char **out_error_prefix)
{
    rsrc_handle_t dir = RSRC_INVALID;
    orbit_status_t status = rsrc_open(path, CORE_FS_RIGHT_LIST, &dir);
    if (status != ORBIT_OK) {
        *out_error_prefix = "Cannot open";
        return status;
    }

    uint32_t count = 0;
    bool truncated = false;
    uint64_t cursor = 0;
    for (;;) {
        uint32_t written = 0;
        status = rsrc_list(dir, cursor, _list_buf, sizeof(_list_buf), &written);
        if (status != ORBIT_OK) {
            rsrc_close(dir);
            *out_error_prefix = "Cannot list";
            return status;
        }
        if (written == 0)
            break;

        uint32_t offset = 0;
        while (offset + 8u <= written) {
            uint32_t entry_size = 0;
            uint32_t kind = 0;
            memcpy(&entry_size, _list_buf + offset, 4u);
            memcpy(&kind, _list_buf + offset + 4u, 4u);
            if (entry_size < 8u || entry_size > written - offset)
                break;

            uint32_t name_len = entry_size - 8u;
            if (count < max_entries && name_len > 0 && name_len < NAME_CAP) {
                files_entry_t *entry = &entries[count++];
                memcpy(entry->name, _list_buf + offset + 8u, name_len);
                entry->name[name_len] = '\0';
                entry->kind = kind;
                entry->size = 0;
                entry->child_count = 0;
            } else if (count >= max_entries) {
                truncated = true;
            }
            offset += entry_size;
        }
        cursor += written;
        if (truncated)
            break;
    }
    rsrc_close(dir);

    for (uint32_t i = 0; i < count; ++i) {
        char child_path[PATH_CAP];
        if (!path_join(path, entries[i].name, child_path, sizeof(child_path)))
            continue;
        core_fs_info_t info;
        uint32_t desc_written = 0;
        if (rsrc_describe(child_path, &info, sizeof(info), &desc_written) == ORBIT_OK
            && desc_written >= sizeof(info)) {
            entries[i].kind = info.kind;
            entries[i].size = info.size;
            entries[i].child_count = info.child_count;
        }
    }

    _sort_entries(entries, count);
    *out_count = count;
    *out_truncated = truncated;
    return ORBIT_OK;
}

orbit_status_t fs_launch_app(const char *dir, const char *name, const char **out_error_prefix)
{
    char full_path[PATH_CAP];
    if (!path_join(dir, name, full_path, sizeof(full_path))) {
        *out_error_prefix = NULL;
        return ORBIT_ERR_OUT_OF_RANGE;
    }

    rsrc_handle_t pkg = RSRC_INVALID;
    orbit_status_t status = rsrc_open(full_path, CORE_FS_RIGHT_READ, &pkg);
    if (status != ORBIT_OK) {
        *out_error_prefix = "Cannot open";
        return status;
    }

    rsrc_handle_t surf_root = RSRC_INVALID;
    status = rsrc_open(SURFACE_ROOT_PATH, GUI_SURFACE_RIGHT_CREATE, &surf_root);
    if (status != ORBIT_OK) {
        rsrc_close(pkg);
        *out_error_prefix = "Cannot create tab for";
        return status;
    }

    gui_surface_info_t info
        = {.width = 0, .height = 0, .flags = GUI_SURFACE_RESIZABLE | GUI_SURFACE_TAB};
    char surf_path[32];
    uint32_t surf_path_len = 0;
    status = rsrc_control(
        surf_root,
        GUI_SURFACE_OP_CREATE,
        &info,
        sizeof(info),
        surf_path,
        sizeof(surf_path) - 1u,
        &surf_path_len);
    rsrc_close(surf_root);
    if (status != ORBIT_OK) {
        rsrc_close(pkg);
        *out_error_prefix = "Cannot create surface for";
        return status;
    }
    surf_path[surf_path_len] = '\0';

    const uint32_t rights = GUI_SURFACE_RIGHT_EDIT | GUI_SURFACE_RIGHT_EVENTS;
    rsrc_handle_t child_surf = RSRC_INVALID;
    status = rsrc_open(surf_path, rights, &child_surf);
    if (status != ORBIT_OK) {
        rsrc_close(pkg);
        *out_error_prefix = "Cannot open surface for";
        return status;
    }

    const char binding[] = "surface";
    uint32_t words[6] = {pkg, 0u, 1u, (uint32_t) (sizeof(binding) - 1u), rights, child_surf};
    uint8_t spawn_req[sizeof(words) + sizeof(binding) - 1u];
    memcpy(spawn_req, words, sizeof(words));
    memcpy(spawn_req + sizeof(words), binding, sizeof(binding) - 1u);

    rsrc_handle_t child_task = RSRC_INVALID;
    status = task_spawn(spawn_req, sizeof(spawn_req), &child_task);
    if (status != ORBIT_OK)
        ui_request_close(child_surf);
    rsrc_close(child_surf);
    rsrc_close(pkg);
    if (status == ORBIT_OK) {
        rsrc_close(child_task);
        return ORBIT_OK;
    }

    *out_error_prefix = "Failed to launch";
    return status;
}
