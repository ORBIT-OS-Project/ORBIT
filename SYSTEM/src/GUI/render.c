/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#include "internal.h"
#include <string.h>

void gui_render_damage_ui(_desktop_t *desktop, int x, int y, int width, int height)
{
    int scale = (int) desktop->screen.display.scale;
    if (width <= 0 || height <= 0)
        return;
    gui_damage_add(
        &desktop->damage,
        gui_window_rect(x * scale, y * scale, width * scale, height * scale),
        desktop->screen.display.width,
        desktop->screen.display.height);
}

void gui_render_damage_window(_desktop_t *desktop, const _gui_window_t *window)
{
    if (!window->minimized)
        gui_render_damage_ui(desktop, window->x, window->y, window->width, window->height);
}

static gfx_rect_t _cursor_screen_rect(const _desktop_t *desktop)
{
    int scale = (int) desktop->screen.display.scale;
    return gui_rect_intersect(
        (gfx_rect_t){
            desktop->pointer_x * scale,
            desktop->pointer_y * scale,
            CURSOR_SIZE * scale,
            CURSOR_SIZE * scale},
        (gfx_rect_t){0, 0, (int) desktop->screen.display.width, (int) desktop->screen.display.height});
}

static void _cursor_rows(const gfx_framebuffer_t *fb, gfx_rect_t rect, uint32_t *start, uint32_t *end)
{
    uint32_t tile_h = fb->display.mode == DISPLAY_MODE_MONOCHROME
                          ? fb->display.format.monochrome.tile_h
                          : 1u;
    *start = (uint32_t) rect.y / tile_h;
    *end = ((uint32_t) (rect.y + rect.height) + tile_h - 1u) / tile_h;
}

static void _cursor_restore(_desktop_t *desktop)
{
    gfx_framebuffer_t *fb = &desktop->screen;
    if (!desktop->cursor_drawn || desktop->cursor_under == NULL
        || desktop->cursor_saved_rect.height <= 0)
        return;
    uint32_t start, end;
    _cursor_rows(fb, desktop->cursor_saved_rect, &start, &end);
    size_t bytes = (size_t) (end - start) * fb->display.pitch;
    if (bytes <= desktop->cursor_under_size)
        memcpy(fb->framebuffer + (size_t) start * fb->display.pitch, desktop->cursor_under, bytes);
    desktop->cursor_drawn = false;
}

static void _cursor_save(_desktop_t *desktop, gfx_rect_t rect)
{
    gfx_framebuffer_t *fb = &desktop->screen;
    if (rect.width <= 0 || rect.height <= 0)
        return;
    uint32_t start, end;
    _cursor_rows(fb, rect, &start, &end);
    size_t needed = (size_t) (end - start) * fb->display.pitch;
    if (needed > desktop->cursor_under_size) {
        mem_free(
            core_allocator(desktop->client.core), desktop->cursor_under, desktop->cursor_under_size);
        desktop->cursor_under = mem_alloc(core_allocator(desktop->client.core), needed);
        desktop->cursor_under_size = desktop->cursor_under != NULL ? needed : 0;
    }
    if (desktop->cursor_under != NULL) {
        memcpy(desktop->cursor_under, fb->framebuffer + (size_t) start * fb->display.pitch, needed);
        desktop->cursor_saved_rect = rect;
        desktop->cursor_drawn = true;
    }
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
    for (int y = 0; y < CURSOR_SIZE; ++y)
        for (int x = 0; cursor[y][x]; ++x)
            if (cursor[y][x] != ' ')
                gfx_draw_pixel(
                    &desktop->screen,
                    desktop->pointer_x + x,
                    desktop->pointer_y + y,
                    cursor[y][x] == '#' ? GFX_SECONDARY_COLOR : GFX_PRIMARY_COLOR);
}

static bool _flush_region(_desktop_t *desktop, const gfx_rect_t *rect)
{
    gfx_framebuffer_t *fb = &desktop->screen;
    if (rect->width <= 0 || rect->height <= 0)
        return true;
    uint32_t row, end;
    _cursor_rows(fb, *rect, &row, &end);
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

static bool _paint_clip(_desktop_t *desktop, const gfx_rect_t *rect)
{
    gfx_framebuffer_t *fb = &desktop->screen;
    gfx_set_clip(fb, rect->x, rect->y, rect->width, rect->height);
    gfx_fill_area(fb, 0, 0, fb->ui_width, fb->ui_height, GFX_PRIMARY_COLOR);
    if (!gui_window_draw(desktop)) {
        gfx_clear_clip(fb);
        return false;
    }
    gui_menu_draw_bar(desktop);
    gfx_clear_clip(fb);
    for (int i = 0; i < desktop->window_count; ++i)
        if (!desktop->windows[i].minimized)
            gui_surface_expose_damage(
                desktop->client.core,
                desktop->windows[i].tabs[desktop->windows[i].active_tab].number,
                *rect);
    return true;
}

static bool _render_region(_desktop_t *desktop, const gfx_rect_t *rect)
{
    gfx_rect_t clean[64];
    size_t clean_count
        = gui_surface_clean_viewports(desktop->client.core, clean, sizeof(clean) / sizeof(clean[0]));
    if (clean_count == 0)
        return _paint_clip(desktop, rect);

    gfx_rect_t parts[64], next[64];
    uint32_t count = 1;
    parts[0] = *rect;
    for (size_t i = 0; i < clean_count && count > 0; ++i) {
        uint32_t next_count = 0;
        for (uint32_t j = 0; j < count && next_count < 64u; ++j)
            next_count += gui_rect_subtract(parts[j], clean[i], next + next_count, 64u - next_count);
        memcpy(parts, next, next_count * sizeof(*parts));
        count = next_count;
    }
    for (uint32_t i = 0; i < count; ++i)
        if (!_paint_clip(desktop, parts + i))
            return false;
    return true;
}

bool gui_render_desktop(_desktop_t *desktop)
{
    _gui_damage_t *damage = &desktop->damage;
    _gui_damage_t flush = {0};
    bool has_flush = gui_surface_take_flush(desktop->client.core, &flush);
    bool has_repaint = damage->full || damage->count > 0;
    gfx_rect_t new_cursor = _cursor_screen_rect(desktop);
    gfx_rect_t old_cursor = desktop->cursor_saved_rect;
    bool cursor_moved = !desktop->cursor_drawn
                        || memcmp(&old_cursor, &new_cursor, sizeof(old_cursor)) != 0;

    if (!has_repaint && !has_flush && !cursor_moved)
        return true;

    gui_surface_lock_screen();
    bool ok = true;
    gfx_rect_t full
        = {0, 0, (int) desktop->screen.display.width, (int) desktop->screen.display.height};
    if (damage->full) {
        damage->rects[0] = full;
        damage->count = 1;
    }
    for (uint32_t i = 0; i < damage->count && ok; ++i)
        ok = _render_region(desktop, damage->rects + i);

    if (ok) {
        _cursor_save(desktop, new_cursor);
        _draw_cursor(desktop);
        for (uint32_t i = 0; i < damage->count && ok; ++i)
            ok = _flush_region(desktop, damage->rects + i);
        if (ok && has_flush) {
            if (flush.full)
                ok = _flush_region(desktop, &full);
            else
                for (uint32_t i = 0; i < flush.count && ok; ++i)
                    ok = _flush_region(desktop, flush.rects + i);
        }
        if (ok && cursor_moved)
            ok = _flush_region(desktop, &old_cursor) && _flush_region(desktop, &new_cursor);
        _cursor_restore(desktop);
        desktop->cursor_saved_rect = new_cursor;
        desktop->cursor_drawn = true;
    }

    damage->count = 0;
    damage->full = false;
    gui_surface_unlock_screen();
    return ok;
}
