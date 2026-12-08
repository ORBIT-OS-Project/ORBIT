/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#include "canvas.h"
#include "icons.h"
#include "path.h"
#include <string.h>

enum {
    TILE_W = 80,
    TILE_H = 60,
    LABEL_LINE_H = 16,
    GRID_PAD = 10,
    GRID_GAP_X = 8,
    GRID_GAP_Y = 8,
    DEFAULT_VIEW_W = 360,
};

static int32_t _text_width_n(const canvas_t *canvas, const char *str, uint32_t len)
{
    uint32_t width = 0;
    if (ui_text_width_n(canvas->surface, str, len, &width) != ORBIT_OK)
        return 0;
    return (int32_t) width;
}

static int32_t _text_width(const canvas_t *canvas, const char *str)
{
    uint32_t width = 0;
    if (ui_text_width(canvas->surface, str, &width) != ORBIT_OK)
        return 0;
    return (int32_t) width;
}

static uint32_t _entry_icon_id(const canvas_t *canvas, const files_entry_t *entry)
{
    if (entry->kind == FS_KIND_DIR)
        return canvas->img_folder;
    return path_is_app(entry->name) ? canvas->img_app : canvas->img_file;
}

static void _draw_icon(canvas_t *canvas, uint32_t icon_id, int32_t x, int32_t y, uint32_t ink)
{
    if (icon_id != 0)
        ui_draw_image(&canvas->draw, icon_id, x, y, ink);
    else
        ui_draw_rect(&canvas->draw, x, y, ICON_W, ICON_H, ink);
}

static void _truncate_label(
    const canvas_t *canvas, const char *name, char *out, uint32_t cap, int32_t max_w)
{
    if (_text_width(canvas, name) <= max_w) {
        strcpy(out, name);
        return;
    }

    int32_t dots_w = _text_width(canvas, "..");
    uint32_t len = 0;
    while (name[len] != '\0' && len + 3u < cap) {
        if (_text_width_n(canvas, name, len + 1u) + dots_w > max_w)
            break;
        out[len] = name[len];
        len++;
    }
    out[len] = '.';
    out[len + 1u] = '.';
    out[len + 2u] = '\0';
}

static void _draw_selected_tile(
    canvas_t *canvas, const files_entry_t *entry, uint32_t ink, uint32_t background)
{
    int32_t view_w = (int32_t) canvas->expose.width;
    int32_t view_h = (int32_t) canvas->expose.height;

    int32_t width = _text_width(canvas, entry->name) + 8;
    if (width < TILE_W)
        width = TILE_W;
    if (width > view_w)
        width = view_w;

    int32_t x = entry->x + (TILE_W - width) / 2;
    if (x + width > view_w)
        x = view_w - width;
    if (x < 0)
        x = 0;

    uint32_t breaks[NAME_CAP + 1] = {0};
    uint32_t lines = 0;
    uint32_t offset = 0;
    while (entry->name[offset] != '\0') {
        uint32_t start = offset;
        uint32_t len = 1u;
        while (entry->name[start + len] != '\0'
               && _text_width_n(canvas, entry->name + start, len + 1u) <= width - 3)
            len++;
        offset = start + len;
        breaks[++lines] = offset;
    }

    int32_t height = TILE_H + (lines > 1u ? (int32_t) (lines - 1u) * LABEL_LINE_H : 0);
    int32_t y = entry->y;
    if (y + height > view_h)
        y = view_h - height;
    if (y < 0)
        y = 0;

    canvas->selection_bounds.x = x;
    canvas->selection_bounds.y = y;
    canvas->selection_bounds.width = width;
    canvas->selection_bounds.height = height;

    ui_draw_fill(&canvas->draw, x, y, (uint32_t) width, (uint32_t) height, background);
    _draw_icon(canvas, _entry_icon_id(canvas, entry), x + (width - (int32_t) ICON_W) / 2, y + 6, ink);

    for (uint32_t i = 0; i < lines; ++i) {
        uint32_t len = breaks[i + 1u] - breaks[i];
        const char *line = entry->name + breaks[i];
        int32_t tx = x + (width - _text_width_n(canvas, line, len) + 1) / 2;
        ui_draw_text_n(
            &canvas->draw, tx, y + 7 + (int32_t) ICON_H + (int32_t) i * LABEL_LINE_H, ink, line, len);
    }
}

static void _draw_tile(canvas_t *canvas, const files_entry_t *entry, uint32_t fg)
{
    int32_t ix = entry->x + (TILE_W - (int32_t) ICON_W) / 2;
    int32_t iy = entry->y + 6;
    _draw_icon(canvas, _entry_icon_id(canvas, entry), ix, iy, fg);

    char short_name[NAME_CAP];
    _truncate_label(canvas, entry->name, short_name, sizeof(short_name), TILE_W - 4);
    int32_t tx = entry->x + (TILE_W - _text_width(canvas, short_name) + 1) / 2;
    if (tx < entry->x + 2)
        tx = entry->x + 2;
    ui_draw_text(&canvas->draw, tx, iy + (int32_t) ICON_H + 1, fg, short_name);
}

void canvas_init(canvas_t *canvas, rsrc_handle_t surface)
{
    memset(canvas, 0, sizeof(*canvas));
    canvas->surface = surface;
    ui_draw_init(&canvas->draw);
    ui_image_create_mask(surface, ICON_W, ICON_H, _icon_folder_bits, &canvas->img_folder);
    ui_image_create_mask(surface, ICON_W, ICON_H, _icon_app_bits, &canvas->img_app);
    ui_image_create_mask(surface, ICON_W, ICON_H, _icon_file_bits, &canvas->img_file);
}

void canvas_free(canvas_t *canvas)
{
    ui_draw_free(&canvas->draw);
}

bool canvas_set_expose(canvas_t *canvas, const ogd_expose_event_t *expose)
{
    bool resized = !canvas->has_expose || canvas->expose.width != expose->width
                   || canvas->expose.height != expose->height;
    canvas->expose = *expose;
    canvas->has_expose = true;
    return resized;
}

void canvas_layout(const canvas_t *canvas, files_entry_t *entries, uint32_t count)
{
    int32_t width = canvas->has_expose ? (int32_t) canvas->expose.width : DEFAULT_VIEW_W;
    int32_t cols = (width - 2 * GRID_PAD + GRID_GAP_X) / (TILE_W + GRID_GAP_X);
    if (cols < 1)
        cols = 1;
    for (uint32_t i = 0; i < count; ++i) {
        int32_t col = (int32_t) (i % (uint32_t) cols);
        int32_t row = (int32_t) (i / (uint32_t) cols);
        entries[i].x = GRID_PAD + col * (TILE_W + GRID_GAP_X);
        entries[i].y = GRID_PAD + row * (TILE_H + GRID_GAP_Y);
    }
}

void canvas_render(canvas_t *canvas, const files_entry_t *entries, uint32_t count, int32_t selected)
{
    if (!canvas->has_expose || canvas->expose.width == 0 || canvas->expose.height == 0)
        return;

    uint32_t bg = ui_color_rgb(&canvas->expose, 255, 255, 255);
    uint32_t fg = ui_color_rgb(&canvas->expose, 0, 0, 0);

    canvas->selection_bounds.width = 0;
    UI_DRAW(canvas->surface, &canvas->draw, ID_CANVAS)
    {
        ui_draw_fill(&canvas->draw, 0, 0, canvas->expose.width, canvas->expose.height, bg);
        if (count == 0) {
            ui_draw_text(&canvas->draw, 12, 12, fg, "Empty directory.");
        } else {
            for (uint32_t i = 0; i < count; ++i)
                if ((int32_t) i != selected && entries[i].y < (int32_t) canvas->expose.height)
                    _draw_tile(canvas, &entries[i], fg);
            if (selected >= 0 && (uint32_t) selected < count)
                _draw_selected_tile(canvas, &entries[selected], bg, fg);
        }
    }
}

int32_t canvas_hit_test(
    const canvas_t *canvas,
    const files_entry_t *entries,
    uint32_t count,
    int32_t selected,
    int32_t x,
    int32_t y)
{
    const canvas_rect_t *sel = &canvas->selection_bounds;
    if (selected >= 0 && x >= sel->x && x < sel->x + sel->width && y >= sel->y
        && y < sel->y + sel->height)
        return selected;

    for (uint32_t i = 0; i < count; ++i) {
        const files_entry_t *entry = &entries[i];
        if (x >= entry->x && x < entry->x + TILE_W && y >= entry->y && y < entry->y + TILE_H)
            return (int32_t) i;
    }
    return -1;
}
