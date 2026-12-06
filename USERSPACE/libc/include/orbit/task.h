/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: LGPL-3.0
 */

#ifndef ORBIT_TASK_H
#define ORBIT_TASK_H

#include <orbit/rsrc.h>

orbit_status_t task_spawn(const void *request, uint32_t size, rsrc_handle_t *out_handle);

#endif
