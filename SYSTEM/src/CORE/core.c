/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#include <CORE/hal.h>
#include <string.h>

#include "internal.h"

bool core_init(core_t *core, mem_allocator_t allocator)
{
    if (core == NULL || allocator.proc == NULL)
        return false;
    memset(core, 0, sizeof(*core));
    core->running = 1;
    core->allocator = allocator;
    core->next_task_id = 1;
    core_rsrc_init(core);
    core_task_init(core);
    if (core_task_mount(core) == CORE_OK && core_timer_mount(core) == CORE_OK)
        return true;
    core_deinit(core);
    return false;
}

void core_deinit(core_t *core)
{
    core_stop(core);
    core_rsrc_deinit(core);
    core_task_cleanup(core);
}

mem_allocator_t core_allocator(const core_t *core)
{
    return core->allocator;
}

bool core_is_running(const core_t *core)
{
    return __atomic_load_n(&core->running, __ATOMIC_ACQUIRE);
}

void core_stop(core_t *core)
{
    __atomic_store_n(&core->running, false, __ATOMIC_RELEASE);
    core_rsrc_notify_all(core);
}
