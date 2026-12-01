/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#include "internal.h"
#include <string.h>

static int _rect_intersects(const gfx_rect_t *a, const gfx_rect_t *b)
{
    return a->x < b->x + b->width && b->x < a->x + a->width && a->y < b->y + b->height
           && b->y < a->y + a->height;
}

static void _rect_union(gfx_rect_t *rect, const gfx_rect_t *other)
{
    int right = rect->x + rect->width > other->x + other->width ? rect->x + rect->width
                                                                : other->x + other->width;
    int bottom = rect->y + rect->height > other->y + other->height ? rect->y + rect->height
                                                                   : other->y + other->height;

    if (other->x < rect->x)
        rect->x = other->x;
    if (other->y < rect->y)
        rect->y = other->y;
    rect->width = right - rect->x;
    rect->height = bottom - rect->y;
}

void gui_render_damage_ui(_desktop_t *desktop, int x, int y, int width, int height)
{
    _gui_damage_t *damage = &desktop->damage;
    int scale = (int) desktop->screen.display.scale;
    gfx_rect_t rect;
    uint32_t i;

    if (damage->full || width <= 0 || height <= 0)
        return;

    x *= scale;
    y *= scale;
    width *= scale;
    height *= scale;
    if (x < 0) {
        width += x;
        x = 0;
    }
    if (y < 0) {
        height += y;
        y = 0;
    }
    if (width <= 0 || height <= 0)
        return;
    if (x >= (int) desktop->screen.display.width || y >= (int) desktop->screen.display.height)
        return;
    if (width > (int) desktop->screen.display.width - x)
        width = (int) desktop->screen.display.width - x;
    if (height > (int) desktop->screen.display.height - y)
        height = (int) desktop->screen.display.height - y;

    rect = gui_window_rect(x, y, width, height);

    for (i = 0; i < damage->count;) {
        if (_rect_intersects(&rect, damage->rects + i)) {
            _rect_union(&rect, damage->rects + i);
            damage->rects[i] = damage->rects[--damage->count];
            i = 0;
            continue;
        }
        ++i;
    }

    if (damage->count >= sizeof(damage->rects) / sizeof(damage->rects[0])) {
        desktop->damage.full = true;
        return;
    }
    damage->rects[damage->count++] = rect;
}

void gui_render_damage_window(_desktop_t *desktop, const _gui_window_t *window)
{
    if (window->minimized)
        return;
    gui_render_damage_ui(desktop, window->x, window->y, window->width, window->height);
}

static void _draw_cursor(_desktop_t *desktop)
{
    static const char cursor[CURSOR_SIZE][CURSOR_SIZE + 1] = {
        "................",
        ".##############.",
        ".#############.",
        ".###########..",
        ".##########.",
        ".##########.",
        ".###########.",
        ".############.",
        ".#############.",
        ".##############.",
        ".#############.",
        ".###..#######.",
        ".##.  .#####.",
        ".##.   .###.",
        ".#.     .#.",
        "..       .",
    };
    int x, y;
    for (y = 0; y < CURSOR_SIZE; ++y)
        for (x = 0; cursor[y][x]; ++x) {
            char pixel = cursor[y][x];
            if (pixel != ' ')
                gfx_draw_pixel(
                    &desktop->screen,
                    desktop->pointer_x + x,
                    desktop->pointer_y + y,
                    pixel == '#' ? GFX_SECONDARY_COLOR : GFX_PRIMARY_COLOR);
        }
}

static bool _render_region(_desktop_t *desktop, const gfx_rect_t *rect)
{
    gfx_framebuffer_t *fb = &desktop->screen;
    uint32_t tile_h = fb->display.mode == DISPLAY_MODE_MONOCHROME
                          ? fb->display.format.monochrome.tile_h
                          : 1;
    uint32_t row = (uint32_t) rect->y / tile_h;
    uint32_t end = ((uint32_t) (rect->y + rect->height) + tile_h - 1u) / tile_h;

    gfx_set_clip(fb, rect->x, rect->y, rect->width, rect->height);
    gfx_fill_area(fb, 0, 0, fb->ui_width, fb->ui_height, GFX_PRIMARY_COLOR);
    if (!gui_window_draw(desktop)) {
        gfx_clear_clip(fb);
        return false;
    }
    gui_menu_draw_bar(desktop);
    _draw_cursor(desktop);
    gfx_clear_clip(fb);
    for (; row < end; ++row) {
        uint64_t offset = (uint64_t) row * fb->display.pitch;
        memcpy(desktop->transfer, &offset, sizeof(offset));
        memcpy(desktop->transfer + sizeof(offset), fb->framebuffer + offset, fb->display.pitch);
        if (!gui_display_control(
                desktop, DISPLAY_OP_WRITE, desktop->transfer, sizeof(offset) + fb->display.pitch))
            return false;
    }
    return true;
}

bool gui_render_desktop(_desktop_t *desktop)
{
    _gui_damage_t *damage = &desktop->damage;
    uint32_t i;

    if (damage->full) {
        damage->rects[0] = (gfx_rect_t){
            0, 0, (int) desktop->screen.display.width, (int) desktop->screen.display.height};
        damage->count = 1;
    }
    for (i = 0; i < damage->count; ++i)
        if (!_render_region(desktop, damage->rects + i))
            return false;
    damage->count = 0;
    damage->full = false;
    return true;
}
