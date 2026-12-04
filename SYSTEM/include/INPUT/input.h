/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#ifndef INPUT_INPUT_H
#define INPUT_INPUT_H

#include <CORE/rsmgr.h>

#define INPUT_KEYBOARD_PATH "device://keyboard"
#define INPUT_MOUSE_PATH "device://mouse"

/* Nonblocking read of whole events from a shared FIFO. */
#define INPUT_OP_READ 1u
#define INPUT_OP_WRITE 2u

/* Printable keys use unmodified Unicode (lowercase letters). */
enum {
    INPUT_KEY_ESCAPE = 0x110000,
    INPUT_KEY_ENTER,
    INPUT_KEY_TAB,
    INPUT_KEY_BACKSPACE,
    INPUT_KEY_LEFT_SHIFT,
    INPUT_KEY_RIGHT_SHIFT,
    INPUT_KEY_LEFT_CTRL,
    INPUT_KEY_RIGHT_CTRL,
    INPUT_KEY_LEFT_ALT,
    INPUT_KEY_RIGHT_ALT,
    INPUT_KEY_LEFT_META,
    INPUT_KEY_RIGHT_META,
    INPUT_KEY_CAPS_LOCK,
    INPUT_KEY_NUM_LOCK,
    INPUT_KEY_SCROLL_LOCK,
    INPUT_KEY_UP,
    INPUT_KEY_DOWN,
    INPUT_KEY_LEFT,
    INPUT_KEY_RIGHT,
    INPUT_KEY_HOME,
    INPUT_KEY_END,
    INPUT_KEY_PAGE_UP,
    INPUT_KEY_PAGE_DOWN,
    INPUT_KEY_INSERT,
    INPUT_KEY_DELETE,
    INPUT_KEY_MENU,
    INPUT_KEY_PRINT_SCREEN,
    INPUT_KEY_PAUSE,
    INPUT_KEY_F1,
    INPUT_KEY_F2,
    INPUT_KEY_F3,
    INPUT_KEY_F4,
    INPUT_KEY_F5,
    INPUT_KEY_F6,
    INPUT_KEY_F7,
    INPUT_KEY_F8,
    INPUT_KEY_F9,
    INPUT_KEY_F10,
    INPUT_KEY_F11,
    INPUT_KEY_F12,
    INPUT_KEY_PAD_0,
    INPUT_KEY_PAD_1,
    INPUT_KEY_PAD_2,
    INPUT_KEY_PAD_3,
    INPUT_KEY_PAD_4,
    INPUT_KEY_PAD_5,
    INPUT_KEY_PAD_6,
    INPUT_KEY_PAD_7,
    INPUT_KEY_PAD_8,
    INPUT_KEY_PAD_9,
    INPUT_KEY_PAD_DECIMAL,
    INPUT_KEY_PAD_DIVIDE,
    INPUT_KEY_PAD_MULTIPLY,
    INPUT_KEY_PAD_MINUS,
    INPUT_KEY_PAD_PLUS,
    INPUT_KEY_PAD_ENTER
};

typedef struct
{
    uint32_t key, pressed;
} input_key_event_t;

/* Relative screen pixels, positive right/down. pressed is the sole button's state. */
typedef struct
{
    int32_t dx, dy;
    uint32_t pressed;
} input_mouse_event_t;

core_status_t input_init(core_t *core);
bool input_send_key(vm_task_t *client, core_rsrc_handle_t keyboard, uint32_t key, bool pressed);
bool input_send_mouse(
    vm_task_t *client, core_rsrc_handle_t mouse, int32_t dx, int32_t dy, bool pressed);

#endif
