/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: LGPL-3.0
 */

#ifndef ORBIT_STATUS_H
#define ORBIT_STATUS_H

#include <stdint.h>

typedef enum {
    ORBIT_OK = 0,
    ORBIT_ERR_INVALID_ARGUMENT = -1,
    ORBIT_ERR_NOT_FOUND = -2,
    ORBIT_ERR_NOT_SUPPORTED = -3,
    ORBIT_ERR_NO_MEMORY = -4,
    ORBIT_ERR_ALREADY_EXISTS = -5,
    ORBIT_ERR_BAD_HANDLE = -6,
    ORBIT_ERR_OUT_OF_RANGE = -7,
    ORBIT_ERR_NOT_DIRECTORY = -8,
    ORBIT_ERR_IS_DIRECTORY = -9,
    ORBIT_ERR_BUSY = -10,
    ORBIT_ERR_PERMISSION_DENIED = -11,
} orbit_status_t;

#endif
