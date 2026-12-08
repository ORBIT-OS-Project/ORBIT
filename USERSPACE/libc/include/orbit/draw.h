/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: LGPL-3.0
 */

#ifndef ORBIT_DRAW_H
#define ORBIT_DRAW_H

#include <GUI/ogd.h>
#include <GUI/surface.h>
#include <orbit/rsrc.h>
#include <stdint.h>

typedef struct
{
    uint32_t *words;
    uint32_t count;
    uint32_t capacity;
    orbit_status_t status;
} ui_draw_t;

void ui_draw_init(ui_draw_t *draw);
void ui_draw_free(ui_draw_t *draw);
void ui_draw_begin(ui_draw_t *draw, uint32_t viewport_id);
orbit_status_t ui_draw_flush(rsrc_handle_t surface, ui_draw_t *draw);

void ui_draw_fill(ui_draw_t *draw, int32_t x, int32_t y, uint32_t w, uint32_t h, uint32_t color);
void ui_draw_rect(ui_draw_t *draw, int32_t x, int32_t y, uint32_t w, uint32_t h, uint32_t color);
void ui_draw_line(ui_draw_t *draw, int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t color);
void ui_draw_text(ui_draw_t *draw, int32_t x, int32_t y, uint32_t color, const char *text);
void ui_draw_text_n(
    ui_draw_t *draw, int32_t x, int32_t y, uint32_t color, const char *text, uint32_t len);
void ui_draw_image(ui_draw_t *draw, uint32_t image_id, int32_t x, int32_t y, uint32_t color);
void ui_draw_image_sub(
    ui_draw_t *draw,
    uint32_t image_id,
    int32_t x,
    int32_t y,
    uint32_t src_x,
    uint32_t src_y,
    uint32_t src_w,
    uint32_t src_h,
    uint32_t color);
void ui_draw_clip(ui_draw_t *draw, int32_t x, int32_t y, uint32_t w, uint32_t h);
void ui_draw_clear_clip(ui_draw_t *draw);

uint32_t ui_color_rgb(const ogd_expose_event_t *expose, uint8_t r, uint8_t g, uint8_t b);

orbit_status_t ui_image_create_mask(
    rsrc_handle_t surface, uint32_t width, uint32_t height, const uint8_t *bits, uint32_t *out_id);
orbit_status_t ui_image_destroy(rsrc_handle_t surface, uint32_t image_id);
orbit_status_t ui_text_width(rsrc_handle_t surface, const char *text, uint32_t *out_width);
orbit_status_t ui_text_width_n(
    rsrc_handle_t surface, const char *text, uint32_t len, uint32_t *out_width);

#define UI_DRAW(surface, draw, viewport_id) \
    for (int _ui_once = (ui_draw_begin((draw), (viewport_id)), 1); _ui_once; \
         _ui_once = 0, ui_draw_flush((surface), (draw)))

#endif
