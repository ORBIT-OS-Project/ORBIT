/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#ifndef CORE_RSMGR_H
#define CORE_RSMGR_H

#include <CORE/core.h>
#include <VM/vm.h>

#define CORE_RSRC_INVALID UINT32_MAX

typedef uint32_t core_rsrc_sub_t;
typedef uint32_t core_rsrc_handle_t;
typedef struct _core_rsrc_job core_rsrc_job_t;

typedef enum { CORE_RSRC_KIND_RESOURCE = 1, CORE_RSRC_KIND_DIRECTORY = 2 } core_rsrc_kind_t;

typedef struct
{
    core_status_t status;
    core_rsrc_handle_t handle;
    void *bytes;
    uint32_t byte_count;
} core_rsrc_result_t;

typedef enum {
    CORE_RSRC_REQUEST,
    CORE_RSRC_OPEN,
    CORE_RSRC_DESCRIBE,
    CORE_RSRC_LIST,
    CORE_RSRC_CONTROL,
    CORE_RSRC_CLOSE
} core_rsrc_op_t;

typedef struct
{
    core_rsrc_op_t op;
    core_rsrc_handle_t handle;
    uint32_t rights;
    uint32_t command;
    uint32_t max_bytes;
    uint32_t byte_count;
    bool recursive;
    uint64_t cursor;
    const char *path;
    const void *bytes;
} core_rsrc_request_t;

typedef enum { CORE_WAIT_ALL = 1u, CORE_WAIT_BLOCK = 2u } core_wait_flags_t;

core_status_t core_rsrc_task_init(vm_task_t *task);
void core_rsrc_task_destroy(vm_task_t *task);
void core_rsrc_task_notify(vm_task_t *task);
void core_rsrc_task_wait(vm_task_t *task, uint64_t deadline_ms);
mem_arena_t *core_rsrc_task_scratch(vm_task_t *task);

bool core_rsrc_job_yield(core_rsrc_job_t *job);
bool core_rsrc_job_wait(core_rsrc_job_t *job);
void core_rsrc_job_wake(core_rsrc_job_t *job);
uint32_t core_rsrc_job_rights(const core_rsrc_job_t *job);
void *core_rsrc_job_alloc(core_rsrc_job_t *job, size_t size);
bool core_rsrc_task_is_active(const vm_task_t *task);
core_status_t core_rsrc_call(
    vm_task_t *task,
    const core_rsrc_request_t *request,
    core_rsrc_result_t *out_result,
    mem_arena_t *scratch);

core_status_t core_rsrc_submit(
    vm_task_t *task, const core_rsrc_request_t *request, core_rsrc_sub_t *out_sub);
core_status_t core_rsrc_wait(
    vm_task_t *task,
    const core_rsrc_sub_t *subs,
    uint32_t sub_count,
    uint32_t flags,
    core_status_t *statuses);
core_status_t core_rsrc_take(
    vm_task_t *task,
    core_rsrc_sub_t sub,
    uint32_t capacity,
    core_rsrc_result_t *out_result,
    mem_arena_t *scratch);

typedef struct
{
    core_status_t (*resolve)(
        void *context,
        vm_task_t *caller,
        const char *relative_path,
        void **out_resource,
        core_rsrc_kind_t *out_kind);
    core_status_t (*describe)(
        core_rsrc_job_t *job, void *context, void *resource, void **out_bytes, uint32_t *out_size);
    core_status_t (*list)(
        core_rsrc_job_t *job,
        void *context,
        void *resource,
        uint64_t cursor,
        uint32_t max_bytes,
        void **out_bytes,
        uint32_t *out_size);
    core_status_t (*control)(
        core_rsrc_job_t *job,
        void *context,
        vm_task_t *caller,
        void *resource,
        uint32_t op,
        const void *input,
        uint32_t input_size,
        uint32_t max_bytes,
        void **out_bytes,
        uint32_t *out_size);
    void (*destroy)(void *context);
    void (*release)(void *resource);
    core_status_t (*access)(vm_task_t *caller, void *resource, uint32_t rights, bool shared);
    core_status_t (*share)(void *resource, vm_task_t *holder);
    void (*task_exit)(void *context, vm_task_t *task);
} core_rsrc_ops_t;

core_status_t core_rsrc_mount(core_t *core, const char *path, const core_rsrc_ops_t *ops, void *ctx);
core_status_t core_rsrc_unmount(core_t *core, const char *path);
void *core_rsrc_mount_context(core_t *core, const char *path, const core_rsrc_ops_t *ops);

core_status_t core_rsrc_copy_out(
    core_rsrc_job_t *job, const void *bytes, uint32_t size, void **out_bytes, uint32_t *out_size);
int core_rsrc_list_add(
    uint8_t *buffer,
    uint32_t capacity,
    uint32_t *inout_written,
    uint64_t *inout_position,
    uint64_t cursor,
    uint32_t kind,
    const char *name);

#endif
