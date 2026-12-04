/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#ifndef CORE_INTERNAL_H
#define CORE_INTERNAL_H

#include <CORE/rsmgr.h>
#include <CORE/tasks.h>
#include <VM/vm.h>

void core_task_init(core_t *core);
core_status_t core_task_mount(core_t *core);
core_status_t core_timer_mount(core_t *core);
core_status_t core_task_rewrite(
    vm_task_t *task,
    const char *path,
    mem_arena_t *arena,
    char **out_path,
    uint32_t *out_rights,
    bool *out_shared);
core_status_t core_rsrc_share_info(
    vm_task_t *task,
    core_rsrc_handle_t id,
    mem_arena_t *arena,
    char **out_path,
    uint32_t *rights,
    uint32_t *kind);
core_status_t core_rsrc_share(vm_task_t *task, core_rsrc_handle_t id, vm_task_t *holder);
void core_rsrc_task_exit(vm_task_t *task);
void core_task_complete(vm_task_t *task);
void core_task_cleanup(core_t *core);
bool vm_read_header(const void *program, uint32_t size, vm_header_t *header);
bool vm_prepare(vm_task_t *task);
bool vm_init_memory(vm_task_t *task);
void vm_release_memory(vm_task_t *task);

void core_rsrc_init(core_t *core);
void core_rsrc_deinit(core_t *core);
void core_rsrc_notify_all(core_t *core);
bool core_rsrc_job_wait_until(core_rsrc_job_t *job, uint64_t deadline_ms);

#endif
