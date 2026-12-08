/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#ifndef GFX_H
#define GFX_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <GFX/display.h>

#define GFX_PRIMARY_COLOR 1
#define GFX_SECONDARY_COLOR 0
#define GFX_TEXT_HEIGHT 15

typedef struct
{
    int x, y, width, height;
} gfx_rect_t;

typedef uint32_t gfx_color_t;

typedef struct
{
    uint8_t *framebuffer;
    display_settings_t display;
    gfx_color_t primary_color;
    gfx_color_t secondary_color;
    int ui_width;
    int ui_height;
    gfx_rect_t clip;
} gfx_framebuffer_t;

bool gfx_framebuffer_init(
    gfx_framebuffer_t *fb, const display_settings_t *settings, uint8_t *framebuffer);

void gfx_framebuffer_set_scale(gfx_framebuffer_t *fb, uint32_t scale);

void gfx_fill_area(gfx_framebuffer_t *fb, int x, int y, int w, int h, gfx_color_t c);
void gfx_draw_rect(gfx_framebuffer_t *fb, int x, int y, int w, int h, gfx_color_t c, int thick);
void gfx_draw_pixel(gfx_framebuffer_t *fb, int x, int y, gfx_color_t color);
void gfx_draw_line(gfx_framebuffer_t *fb, int x0, int y0, int x1, int y1, gfx_color_t color);
void gfx_draw_text(gfx_framebuffer_t *fb, int x, int y, const char *text, gfx_color_t color);
void gfx_set_clip(gfx_framebuffer_t *fb, int x, int y, int w, int h);
void gfx_clear_clip(gfx_framebuffer_t *fb);
int gfx_text_width(const char *text);
int gfx_text_width_n(const uint8_t *text, size_t size);
int gfx_glyph_advance(unsigned char character);
int gfx_draw_glyph(gfx_framebuffer_t *fb, int x, int y, unsigned char character, gfx_color_t color);

void gfx_fill_area_native(gfx_framebuffer_t *fb, int x, int y, int w, int h, gfx_color_t color);
void gfx_draw_rect_native(
    gfx_framebuffer_t *fb, int x, int y, int w, int h, gfx_color_t color, int thick);
void gfx_draw_line_native(gfx_framebuffer_t *fb, int x0, int y0, int x1, int y1, gfx_color_t color);
void gfx_draw_text_native(
    gfx_framebuffer_t *fb, int x, int y, const uint8_t *text, size_t size, gfx_color_t color);
void gfx_draw_bitmap_native(
    gfx_framebuffer_t *fb,
    int dst_x,
    int dst_y,
    int src_x,
    int src_y,
    int w,
    int h,
    int src_w,
    const uint8_t *bitmap,
    gfx_color_t color);
void gfx_blit_native(
    gfx_framebuffer_t *fb,
    int dst_x,
    int dst_y,
    int src_x,
    int src_y,
    int w,
    int h,
    int src_w,
    const uint8_t *pixels);
void gfx_copy_rect(gfx_framebuffer_t *fb, int src_x, int src_y, int dst_x, int dst_y, int w, int h);

#endif
