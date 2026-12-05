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
    GUI_SURFACE_OP_CREATE = 9,
    GUI_SURFACE_OP_DRAW = 10,
    GUI_SURFACE_OP_CREATE_IMAGE = 11,
    GUI_SURFACE_OP_DESTROY_IMAGE = 12
};

enum {
    GUI_DRAW_CMD_FILL = 1,
    GUI_DRAW_CMD_RECT = 2,
    GUI_DRAW_CMD_LINE = 3,
    GUI_DRAW_CMD_TEXT = 4,
    GUI_DRAW_CMD_PIXELS = 5,
    GUI_DRAW_CMD_IMAGE = 6,
    GUI_DRAW_CMD_CLIP = 7,
    GUI_DRAW_CMD_CLEAR_CLIP = 8
};

enum { GUI_IMAGE_FORMAT_NATIVE = 0, GUI_IMAGE_FORMAT_MASK = 1 };

typedef struct
{
    uint32_t width;
    uint32_t height;
    uint32_t flags;
} gui_surface_info_t;

#endif
