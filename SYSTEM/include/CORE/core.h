/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#ifndef CORE_H
#define CORE_H

#include <libmemory.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    CORE_OK = 0,
    CORE_ERROR_INVALID_ARGUMENT = -1,
    CORE_ERROR_NOT_FOUND = -2,
    CORE_ERROR_NOT_SUPPORTED = -3,
    CORE_ERROR_NO_MEMORY = -4,
    CORE_ERROR_ALREADY_EXISTS = -5,
    CORE_ERROR_BAD_HANDLE = -6,
    CORE_ERROR_OUT_OF_RANGE = -7,
    CORE_ERROR_NOT_DIRECTORY = -8,
    CORE_ERROR_IS_DIRECTORY = -9,
    CORE_ERROR_BUSY = -10,
    CORE_ERROR_PERMISSION_DENIED = -11,
} core_status_t;

typedef struct _core core_t;
typedef struct _core_rsrc_worker core_rsrc_worker_t;
typedef uint32_t core_task_id_t;

struct _core
{
    bool running;
    mem_allocator_t allocator;
    uint64_t timer_ticks;
    uint32_t timer_frequency_hz;
    core_rsrc_worker_t *rsrc_workers;
    struct _core_rsrc_mount *rsrc_mounts;
    mem_pool_t rsrc_handles;
    mem_pool_t rsrc_jobs;
    mem_pool_t rsrc_workers_pool;
    core_task_id_t next_task_id;
    struct _core_task_record *task_registry;
    mem_pool_t task_records;
    mem_pool_t tasks;
};

bool core_init(core_t *core, mem_allocator_t allocator);
void core_deinit(core_t *core);

bool core_is_running(const core_t *core);
void core_stop(core_t *core);
mem_allocator_t core_allocator(const core_t *core);

#endif
