/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#ifndef FILES_CANVAS_H
#define FILES_CANVAS_H

#include "files.h"
#include <orbit/draw.h>
#include <orbit/ui.h>
#include <stdbool.h>
#include <stdint.h>

typedef struct
{
    int32_t x;
    int32_t y;
    int32_t width;
    int32_t height;
} canvas_rect_t;

typedef struct
{
    rsrc_handle_t surface;
    ui_draw_t draw;
    ogd_expose_event_t expose;
    bool has_expose;
    uint32_t img_folder;
    uint32_t img_app;
    uint32_t img_file;
    canvas_rect_t selection_bounds;
} canvas_t;

void canvas_init(canvas_t *canvas, rsrc_handle_t surface);
void canvas_free(canvas_t *canvas);
bool canvas_set_expose(canvas_t *canvas, const ogd_expose_event_t *expose);
void canvas_layout(const canvas_t *canvas, files_entry_t *entries, uint32_t count);
void canvas_render(canvas_t *canvas, const files_entry_t *entries, uint32_t count, int32_t selected);
int32_t canvas_hit_test(
    const canvas_t *canvas,
    const files_entry_t *entries,
    uint32_t count,
    int32_t selected,
    int32_t x,
    int32_t y);

#endif
