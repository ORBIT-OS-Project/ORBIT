/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#ifndef CORE_TASKS_H
#define CORE_TASKS_H

#include <CORE/rsmgr.h>

typedef struct
{
    const void *bytes;
    uint32_t size;
} core_task_arg_t;

typedef enum {
    CORE_TASK_RUNNING = 0,
    CORE_TASK_FINISHED = 1,
    CORE_TASK_KILLED = 2
} core_task_state_t;

typedef enum { CORE_TASK_OP_KILL = 1, CORE_TASK_OP_WAIT = 2 } core_task_op_t;

typedef struct
{
    uint32_t id;
    uint32_t state;
} core_task_info_t;

core_status_t core_task_set_args(vm_task_t *task, const core_task_arg_t *args, uint32_t count);
core_status_t core_task_spawn_request(
    vm_task_t *task, const void *request, uint32_t size, core_rsrc_handle_t *out_task);

#endif
