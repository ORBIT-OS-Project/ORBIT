/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#include <CORE/hal.h>
#include <string.h>

#include "internal.h"

bool core_init(core_t *core)
{
    if (core == NULL)
        return false;
    memset(core, 0, sizeof(*core));
    core->running = 1;
    core->next_task_id = 1;
    return core_task_mount(core) == CORE_OK;
}

void core_deinit(core_t *core)
{
    core_stop(core);
    core_rsrc_deinit(core);
    core_task_cleanup(core);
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
