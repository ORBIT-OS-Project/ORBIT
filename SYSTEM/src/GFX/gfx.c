/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#include <GFX/gfx.h>
#include <string.h>

#include "font.h"

static uint32_t _scale_component(uint8_t value, uint8_t size)
{
    uint32_t maximum = (1u << size) - 1u;

    return ((uint32_t) value * maximum + 127u) / 255u;
}

static uint32_t _encode_truecolor(const display_truecolor_t *format, uint32_t argb)
{
    uint32_t value;

    value = _scale_component((uint8_t) ((argb >> 16) & 0xffu), format->red_size)
            << format->red_shift;
    value |= _scale_component((uint8_t) ((argb >> 8) & 0xffu), format->green_size)
             << format->green_shift;
    value |= _scale_component((uint8_t) (argb & 0xffu), format->blue_size) << format->blue_shift;
    if (format->alpha_size > 0)
        value |= _scale_component((uint8_t) ((argb >> 24) & 0xffu), format->alpha_size)
                 << format->alpha_shift;
    return value;
}

static void _write_native(gfx_framebuffer_t *fb, int x, int y, gfx_color_t color)
{
    const display_settings_t *display;
    uint8_t *buffer;
    size_t offset, pixel_bytes, byte;
    uint32_t value, shift, mask, per_byte;

    if (fb->framebuffer == NULL)
        return;
    display = &fb->display;
    buffer = fb->framebuffer;
    if (x < 0 || y < 0 || x >= (int) display->width || y >= (int) display->height)
        return;
    if (fb->clip.width > 0
        && (x < fb->clip.x || y < fb->clip.y || x >= fb->clip.x + fb->clip.width
            || y >= fb->clip.y + fb->clip.height))
        return;

    switch (display->mode) {
    case DISPLAY_MODE_TRUECOLOR:
        pixel_bytes = ((size_t) display->bpp + 7u) / 8u;
        value = _encode_truecolor(&display->format.truecolor, color);
        offset = (size_t) y * display->pitch + (size_t) x * pixel_bytes;
        for (byte = 0; byte < pixel_bytes; ++byte)
            buffer[offset + byte] = (uint8_t) (value >> (byte * 8u));
        return;
    case DISPLAY_MODE_INDEXED:
        per_byte = 8u / display->bpp;
        offset = (size_t) y * display->pitch + (size_t) x / per_byte;
        shift = (per_byte - 1u - (uint32_t) x % per_byte) * display->bpp;
        value = color < display->format.indexed.max_colors
                    ? color
                    : display->format.indexed.max_colors - 1u;
        break;
    case DISPLAY_MODE_MONOCHROME: {
        const display_monochrome_t *monochrome = &display->format.monochrome;
        uint32_t index = (uint32_t) (y % (int) monochrome->tile_h) * monochrome->tile_w
                         + (uint32_t) (x % (int) monochrome->tile_w);

        offset = (size_t) (y / (int) monochrome->tile_h) * display->pitch
                 + (size_t) (x / (int) monochrome->tile_w);
        shift = index * display->bpp;
        value = color < monochrome->shades ? color : monochrome->shades - 1u;
        break;
    }
    default:
        return;
    }

    mask = ((1u << display->bpp) - 1u) << shift;
    buffer[offset] = (uint8_t) ((buffer[offset] & ~mask) | ((value << shift) & mask));
}

bool gfx_framebuffer_init(
    gfx_framebuffer_t *fb, const display_settings_t *settings, uint8_t *framebuffer)
{
    if (fb == NULL || settings == NULL || framebuffer == NULL)
        return false;

    fb->framebuffer = framebuffer;
    fb->display = *settings;
    gfx_framebuffer_set_scale(fb, settings->scale);
    memset(&fb->clip, 0, sizeof(fb->clip));

    switch (fb->display.mode) {
    case DISPLAY_MODE_TRUECOLOR:
        fb->primary_color = 0xffffffffu;
        fb->secondary_color = 0xff000000u;
        break;
    case DISPLAY_MODE_INDEXED:
        fb->primary_color = 1;
        fb->secondary_color = 0;
        break;
    case DISPLAY_MODE_MONOCHROME:
        fb->primary_color = fb->display.format.monochrome.shades - 1u;
        fb->secondary_color = 0;
        break;
    default:
        return false;
    }
    return true;
}

void gfx_framebuffer_set_scale(gfx_framebuffer_t *fb, uint32_t scale)
{
    if (fb == NULL || scale == 0)
        return;
    fb->display.scale = scale;
    fb->ui_width = 1 + (int) ((fb->display.width - 1u) / scale);
    fb->ui_height = 1 + (int) ((fb->display.height - 1u) / scale);
}

static gfx_color_t _resolve_color(const gfx_framebuffer_t *fb, gfx_color_t color)
{
    if (color == GFX_PRIMARY_COLOR)
        return fb->primary_color;
    if (color == GFX_SECONDARY_COLOR)
        return fb->secondary_color;
    return color;
}

void gfx_draw_pixel(gfx_framebuffer_t *fb, int x, int y, gfx_color_t color)
{
    int px, py, scale;
    gfx_color_t resolved;

    if (fb == NULL)
        return;
    scale = (int) fb->display.scale;
    resolved = _resolve_color(fb, color);
    for (py = 0; py < scale; ++py)
        for (px = 0; px < scale; ++px)
            _write_native(fb, x * scale + px, y * scale + py, resolved);
}

void gfx_set_clip(gfx_framebuffer_t *fb, int x, int y, int w, int h)
{
    if (fb == NULL)
        return;
    fb->clip.x = x;
    fb->clip.y = y;
    fb->clip.width = w;
    fb->clip.height = h;
}

void gfx_clear_clip(gfx_framebuffer_t *fb)
{
    if (fb == NULL)
        return;
    fb->clip.width = 0;
    fb->clip.height = 0;
}

void gfx_draw_line(gfx_framebuffer_t *fb, int x0, int y0, int x1, int y1, gfx_color_t color)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int sx = x0 < x1 ? 1 : -1;
    int dy = -(y1 > y0 ? y1 - y0 : y0 - y1);
    int sy = y0 < y1 ? 1 : -1;
    int error = dx + dy;
    int error2;

    for (;;) {
        gfx_draw_pixel(fb, x0, y0, color);
        if (x0 == x1 && y0 == y1)
            break;
        error2 = 2 * error;
        if (error2 >= dy) {
            error += dy;
            x0 += sx;
        }
        if (error2 <= dx) {
            error += dx;
            y0 += sy;
        }
    }
}

static unsigned char _font_character(unsigned char character)
{
    return character < GFX_FONT_FIRST || character > GFX_FONT_LAST ? '?' : character;
}

int gfx_glyph_advance(unsigned char character)
{
    return gfx_font_advance[_font_character(character) - GFX_FONT_FIRST];
}

int gfx_draw_glyph(gfx_framebuffer_t *fb, int x, int y, unsigned char character, gfx_color_t color)
{
    int column, row;
    unsigned char index = _font_character(character) - GFX_FONT_FIRST;
    for (row = 0; row < GFX_TEXT_HEIGHT; ++row)
        for (column = 0; column < GFX_FONT_WIDTH; ++column)
            if ((gfx_font[index][GFX_TEXT_HEIGHT - row - 1] & (0x80u >> column)) != 0)
                gfx_draw_pixel(fb, x + column, y + row, color);
    return gfx_font_advance[index];
}

void gfx_draw_text(gfx_framebuffer_t *fb, int x, int y, const char *text, gfx_color_t color)
{
    if (text != NULL)
        while (*text != '\0')
            x += gfx_draw_glyph(fb, x, y, (unsigned char) *text++, color);
}

int gfx_text_width(const char *text)
{
    int width = 0, trailing = 0;
    unsigned char character;
    while (*text != '\0') {
        character = _font_character((unsigned char) *text++);
        width += gfx_font_advance[character - GFX_FONT_FIRST];
        trailing = gfx_font_advance[character - GFX_FONT_FIRST]
                   - gfx_font_right[character - GFX_FONT_FIRST];
    }
    return width - trailing;
}

static int _clip_coordinate(int64_t coordinate, int limit)
{
    return coordinate < 0 ? 0 : coordinate > limit ? limit : (int) coordinate;
}

static void _fill_area(gfx_framebuffer_t *fb, int64_t x, int64_t y, int w, int h, gfx_color_t color)
{
    int start_x, start_y, end_x, end_y, px, py, scale;
    uint32_t pixel_color;
    gfx_color_t resolved;
    uint8_t *first_row, *pixel;
    size_t byte, pixel_bytes, row_size;

    if (fb == NULL || fb->framebuffer == NULL || w <= 0 || h <= 0)
        return;

    scale = (int) fb->display.scale;
    start_x = _clip_coordinate(x * scale, (int) fb->display.width);
    start_y = _clip_coordinate(y * scale, (int) fb->display.height);
    end_x = _clip_coordinate((x + w) * scale, (int) fb->display.width);
    end_y = _clip_coordinate((y + h) * scale, (int) fb->display.height);

    if (fb->clip.width > 0) {
        if (start_x < fb->clip.x)
            start_x = fb->clip.x;
        if (start_y < fb->clip.y)
            start_y = fb->clip.y;
        if (end_x > fb->clip.x + fb->clip.width)
            end_x = fb->clip.x + fb->clip.width;
        if (end_y > fb->clip.y + fb->clip.height)
            end_y = fb->clip.y + fb->clip.height;
    }

    if (start_x >= end_x || start_y >= end_y)
        return;

    resolved = _resolve_color(fb, color);

    if (fb->display.mode != DISPLAY_MODE_TRUECOLOR) {
        for (py = start_y; py < end_y; ++py)
            for (px = start_x; px < end_x; ++px)
                _write_native(fb, px, py, resolved);
        return;
    }

    pixel_bytes = ((size_t) fb->display.bpp + 7u) / 8u;
    pixel_color = _encode_truecolor(&fb->display.format.truecolor, resolved);
    row_size = (size_t) (end_x - start_x) * pixel_bytes;
    first_row = fb->framebuffer + (size_t) start_y * fb->display.pitch
                + (size_t) start_x * pixel_bytes;

    pixel = first_row;
    for (px = start_x; px < end_x; ++px) {
        for (byte = 0; byte < pixel_bytes; ++byte)
            pixel[byte] = (uint8_t) (pixel_color >> (byte * 8u));
        pixel += pixel_bytes;
    }
    for (py = start_y + 1; py < end_y; ++py)
        memcpy(
            fb->framebuffer + (size_t) py * fb->display.pitch + (size_t) start_x * pixel_bytes,
            first_row,
            row_size);
}

void gfx_fill_area(gfx_framebuffer_t *fb, int x, int y, int w, int h, gfx_color_t color)
{
    _fill_area(fb, x, y, w, h, color);
}

void gfx_draw_rect(
    gfx_framebuffer_t *fb, int x, int y, int w, int h, gfx_color_t color, int thickness)
{
    if (fb == NULL || fb->framebuffer == NULL || w <= 0 || h <= 0 || thickness <= 0)
        return;

    if (thickness > w)
        thickness = w;
    if (thickness > h)
        thickness = h;
    _fill_area(fb, x, y, w, thickness, color);
    _fill_area(fb, x, (int64_t) y + h - thickness, w, thickness, color);
    if (thickness < h - thickness) {
        int height = h - thickness * 2;
        _fill_area(fb, x, (int64_t) y + thickness, thickness, height, color);
        _fill_area(fb, (int64_t) x + w - thickness, (int64_t) y + thickness, thickness, height, color);
    }
}
