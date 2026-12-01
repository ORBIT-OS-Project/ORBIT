/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#ifndef GUI_SURFACE_H
#define GUI_SURFACE_H

#include <stdint.h>

enum {
    GUI_SURFACE_RIGHT_EDIT = 0x01,
    GUI_SURFACE_RIGHT_EVENTS = 0x02,
    GUI_SURFACE_RIGHT_CREATE = 0x04
};

enum {
    GUI_SURFACE_VISIBLE = 0x01,
    GUI_SURFACE_FOCUSED = 0x02,
    GUI_SURFACE_RESIZABLE = 0x04,
    GUI_SURFACE_CLOSE_REQUESTED = 0x08,
};

enum {
    GUI_SURFACE_OP_ATTACH = 1,
    GUI_SURFACE_OP_DETACH = 2,
    GUI_SURFACE_OP_REPLACE = 3,
    GUI_SURFACE_OP_UPDATE = 4,
    GUI_SURFACE_OP_SET_FOCUS = 5,
    GUI_SURFACE_OP_REQUEST_CLOSE = 6,
    GUI_SURFACE_OP_GET_VALUE = 7,
    GUI_SURFACE_OP_READ_EVENTS = 8,
    GUI_SURFACE_OP_CREATE = 9
};

typedef struct
{
    uint32_t width;
    uint32_t height;
    uint32_t flags;
} gui_surface_info_t;

#endif
