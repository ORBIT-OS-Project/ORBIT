/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#ifndef GFX_DISPLAY_H
#define GFX_DISPLAY_H

#include <stdint.h>

typedef enum {
    DISPLAY_MODE_TRUECOLOR,
    DISPLAY_MODE_INDEXED,
    DISPLAY_MODE_MONOCHROME
} display_mode_t;

typedef struct
{
    uint8_t red_shift, red_size;
    uint8_t green_shift, green_size;
    uint8_t blue_shift, blue_size;
    uint8_t alpha_shift, alpha_size;
} display_truecolor_t;

typedef struct
{
    uint32_t max_colors; /* Number of colors in the palette */
} display_indexed_t;

typedef struct
{
    uint8_t tile_w; /* Pixels per byte horizontally */
    uint8_t tile_h; /* Pixels per byte vertically */
    uint8_t shades; /* Number of greyscale shades */
} display_monochrome_t;

typedef struct
{
    display_mode_t mode;
    uint32_t width;
    uint32_t height;
    uint32_t pitch;
    uint32_t bpp;
    uint32_t scale;
    union {
        display_truecolor_t truecolor;
        display_indexed_t indexed;
        display_monochrome_t monochrome;
    } format;
} display_settings_t;

typedef enum {
    DISPLAY_OP_READ = 1,
    DISPLAY_OP_WRITE = 2,
    DISPLAY_OP_MODE_INFO = 3,
    DISPLAY_OP_AVAILABLE_MODES = 4,
    DISPLAY_OP_SET_SCALE = 5,
    DISPLAY_OP_SET_MODE = 6
} display_op_t;

#endif
