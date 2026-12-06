/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: LGPL-3.0
 */

#include <orbit/task.h>

static int _vm_spawn(const void *request, uint32_t size, uint32_t *handle)
{
    asm("spawn r0, r3, r4\n"
        "mov 0, r5\n"
        "owat r2, r5, r3\n"
        "mov r4, r0\n"
        "ret");
    return ORBIT_ERR_INVALID_ARGUMENT;
}

orbit_status_t task_spawn(const void *request, uint32_t size, rsrc_handle_t *out_handle)
{
    if (request == NULL || size == 0 || out_handle == NULL)
        return ORBIT_ERR_INVALID_ARGUMENT;
    return (orbit_status_t) _vm_spawn(request, size, out_handle);
}
