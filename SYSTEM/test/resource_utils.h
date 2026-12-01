/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#ifndef TEST_RESOURCE_UTILS_H
#define TEST_RESOURCE_UTILS_H

#include "utils.h"
#include <CORE/fs.h>
#include <TMPFS/tmpfs.h>

#define UTF8_WORD(a, b, c, d) \
    ((uint32_t) (a) | ((uint32_t) (b) << 8) | ((uint32_t) (c) << 16) | ((uint32_t) (d) << 24))

static inline void _init_task_with_tmpfs(const uint32_t *program, uint32_t size, vm_task_t *task)
{
    _init_task(program, size, task);
    assert(core_tmpfs_mount(task->core, "/file/system") != NULL);
}

static inline void _put_word(uint8_t *buffer, uint32_t *offset, uint32_t value)
{
    memcpy(buffer + *offset, &value, sizeof(value));
    *offset += sizeof(value);
}

static inline core_status_t _open_path(
    vm_task_t *task, const char *path, uint32_t rights, core_rsrc_handle_t *out_handle)
{
    core_rsrc_request_t request = {.op = CORE_RSRC_OPEN, .path = path, .rights = rights};
    core_rsrc_result_t result;
    core_status_t status = core_rsrc_call(task, &request, &result);
    *out_handle = result.handle;
    core_free(result.bytes);
    return status;
}

static inline core_status_t _control_handle(
    vm_task_t *task,
    core_rsrc_handle_t handle,
    uint32_t op,
    const void *input,
    uint32_t input_size,
    uint32_t max_bytes,
    void **out_bytes,
    uint32_t *out_size)
{
    core_rsrc_request_t request
        = {.op = CORE_RSRC_CONTROL,
           .handle = handle,
           .command = op,
           .bytes = input,
           .byte_count = input_size,
           .max_bytes = max_bytes};
    core_rsrc_result_t result;
    core_status_t status = core_rsrc_call(task, &request, &result);
    *out_bytes = result.bytes;
    *out_size = result.byte_count;
    return status;
}

static inline core_status_t _close_handle(vm_task_t *task, core_rsrc_handle_t handle)
{
    core_rsrc_request_t request = {.op = CORE_RSRC_CLOSE, .handle = handle};
    core_rsrc_result_t result;
    core_status_t status = core_rsrc_call(task, &request, &result);
    core_free(result.bytes);
    return status;
}

static inline core_status_t _create_child(
    vm_task_t *task, const char *path, uint32_t kind, const char *name)
{
    size_t name_size = strlen(name);
    uint8_t *input = core_malloc(sizeof(kind) + name_size);
    core_rsrc_handle_t handle;
    void *result = NULL;
    uint32_t result_size = 0;
    core_status_t status;
    assert(input != NULL);
    memcpy(input, &kind, sizeof(kind));
    memcpy(input + sizeof(kind), name, name_size);
    status = _open_path(task, path, CORE_FS_RIGHT_CREATE, &handle);
    if (status == CORE_OK) {
        status = _control_handle(
            task,
            handle,
            CORE_FS_OP_CREATE,
            input,
            sizeof(kind) + name_size,
            0,
            &result,
            &result_size);
        _close_handle(task, handle);
    }
    core_free(result);
    core_free(input);
    return status;
}

static inline core_status_t _write_path(
    vm_task_t *task, const char *path, const void *buffer, uint32_t size)
{
    uint8_t *input = core_malloc(sizeof(uint64_t) + size);
    uint64_t offset = 0;
    core_rsrc_handle_t handle;
    void *result = NULL;
    uint32_t result_size = 0;
    core_status_t status;
    assert(input != NULL);
    memcpy(input, &offset, sizeof(offset));
    memcpy(input + sizeof(offset), buffer, size);
    status = _open_path(task, path, CORE_FS_RIGHT_WRITE, &handle);
    if (status == CORE_OK) {
        status = _control_handle(
            task,
            handle,
            CORE_FS_OP_WRITE,
            input,
            sizeof(offset) + size,
            sizeof(uint32_t),
            &result,
            &result_size);
        _close_handle(task, handle);
    }
    core_free(result);
    core_free(input);
    return status;
}

#endif
