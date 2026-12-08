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

static void _write_encoded(gfx_framebuffer_t *fb, int x, int y, uint32_t encoded)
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
        offset = (size_t) y * display->pitch + (size_t) x * pixel_bytes;
        for (byte = 0; byte < pixel_bytes; ++byte)
            buffer[offset + byte] = (uint8_t) (encoded >> (byte * 8u));
        return;
    case DISPLAY_MODE_INDEXED:
        per_byte = 8u / display->bpp;
        offset = (size_t) y * display->pitch + (size_t) x / per_byte;
        shift = (per_byte - 1u - (uint32_t) x % per_byte) * display->bpp;
        value = encoded < display->format.indexed.max_colors
                    ? encoded
                    : display->format.indexed.max_colors - 1u;
        break;
    case DISPLAY_MODE_MONOCHROME: {
        const display_monochrome_t *monochrome = &display->format.monochrome;
        uint32_t index = (uint32_t) (y % (int) monochrome->tile_h) * monochrome->tile_w
                         + (uint32_t) (x % (int) monochrome->tile_w);

        offset = (size_t) (y / (int) monochrome->tile_h) * display->pitch
                 + (size_t) (x / (int) monochrome->tile_w);
        shift = index * display->bpp;
        value = encoded < monochrome->shades ? encoded : monochrome->shades - 1u;
        break;
    }
    default:
        return;
    }

    mask = ((1u << display->bpp) - 1u) << shift;
    buffer[offset] = (uint8_t) ((buffer[offset] & ~mask) | ((value << shift) & mask));
}

static uint32_t _encode_color(const gfx_framebuffer_t *fb, gfx_color_t color)
{
    if (color == GFX_PRIMARY_COLOR)
        color = fb->primary_color;
    else if (color == GFX_SECONDARY_COLOR)
        color = fb->secondary_color;
    if (fb->display.mode == DISPLAY_MODE_TRUECOLOR)
        return _encode_truecolor(&fb->display.format.truecolor, color);
    return color;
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

static void _draw_pixel_encoded(gfx_framebuffer_t *fb, int x, int y, uint32_t encoded)
{
    int px, py, scale;

    if (fb == NULL)
        return;
    scale = (int) fb->display.scale;
    for (py = 0; py < scale; ++py)
        for (px = 0; px < scale; ++px)
            _write_encoded(fb, x * scale + px, y * scale + py, encoded);
}

void gfx_draw_pixel(gfx_framebuffer_t *fb, int x, int y, gfx_color_t color)
{
    if (fb == NULL)
        return;
    _draw_pixel_encoded(fb, x, y, _encode_color(fb, color));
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

static void _draw_line_encoded(
    gfx_framebuffer_t *fb, int x0, int y0, int x1, int y1, uint32_t encoded)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int sx = x0 < x1 ? 1 : -1;
    int dy = -(y1 > y0 ? y1 - y0 : y0 - y1);
    int sy = y0 < y1 ? 1 : -1;
    int error = dx + dy;
    int error2;

    for (;;) {
        _draw_pixel_encoded(fb, x0, y0, encoded);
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

void gfx_draw_line(gfx_framebuffer_t *fb, int x0, int y0, int x1, int y1, gfx_color_t color)
{
    if (fb == NULL)
        return;
    _draw_line_encoded(fb, x0, y0, x1, y1, _encode_color(fb, color));
}

void gfx_draw_line_native(gfx_framebuffer_t *fb, int x0, int y0, int x1, int y1, gfx_color_t color)
{
    if (fb == NULL)
        return;
    _draw_line_encoded(fb, x0, y0, x1, y1, color);
}

static unsigned char _font_character(unsigned char character)
{
    return character < GFX_FONT_FIRST || character > GFX_FONT_LAST ? '?' : character;
}

int gfx_glyph_advance(unsigned char character)
{
    return gfx_font_advance[_font_character(character) - GFX_FONT_FIRST];
}

static int _draw_glyph_encoded(
    gfx_framebuffer_t *fb, int x, int y, unsigned char character, uint32_t encoded)
{
    int column, row;
    unsigned char index = _font_character(character) - GFX_FONT_FIRST;
    for (row = 0; row < GFX_TEXT_HEIGHT; ++row)
        for (column = 0; column < GFX_FONT_WIDTH; ++column)
            if ((gfx_font[index][GFX_TEXT_HEIGHT - row - 1] & (0x80u >> column)) != 0)
                _draw_pixel_encoded(fb, x + column, y + row, encoded);
    return gfx_font_advance[index];
}

int gfx_draw_glyph(gfx_framebuffer_t *fb, int x, int y, unsigned char character, gfx_color_t color)
{
    if (fb == NULL)
        return 0;
    return _draw_glyph_encoded(fb, x, y, character, _encode_color(fb, color));
}

void gfx_draw_text(gfx_framebuffer_t *fb, int x, int y, const char *text, gfx_color_t color)
{
    if (fb == NULL || text == NULL)
        return;
    uint32_t encoded = _encode_color(fb, color);
    while (*text != '\0')
        x += _draw_glyph_encoded(fb, x, y, (unsigned char) *text++, encoded);
}

void gfx_draw_text_native(
    gfx_framebuffer_t *fb, int x, int y, const uint8_t *text, size_t size, gfx_color_t color)
{
    size_t at = 0;
    if (fb == NULL || text == NULL)
        return;
    while (at < size) {
        unsigned char ch = text[at++];
        if (ch >= 0x80u) {
            while (at < size && (text[at] & 0xc0u) == 0x80u)
                ++at;
            ch = '?';
        }
        x += _draw_glyph_encoded(fb, x, y, ch, color);
    }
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

int gfx_text_width_n(const uint8_t *text, size_t size)
{
    int width = 0, trailing = 0;
    size_t at = 0;
    if (text == NULL)
        return 0;
    while (at < size) {
        unsigned char ch = text[at++];
        if (ch >= 0x80u) {
            while (at < size && (text[at] & 0xc0u) == 0x80u)
                ++at;
            ch = '?';
        }
        unsigned char character = _font_character(ch);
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

static void _fill_encoded(gfx_framebuffer_t *fb, int64_t x, int64_t y, int w, int h, uint32_t encoded)
{
    int start_x, start_y, end_x, end_y, px, py, scale;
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

    if (fb->display.mode != DISPLAY_MODE_TRUECOLOR) {
        for (py = start_y; py < end_y; ++py)
            for (px = start_x; px < end_x; ++px)
                _write_encoded(fb, px, py, encoded);
        return;
    }

    pixel_bytes = ((size_t) fb->display.bpp + 7u) / 8u;
    row_size = (size_t) (end_x - start_x) * pixel_bytes;
    first_row = fb->framebuffer + (size_t) start_y * fb->display.pitch
                + (size_t) start_x * pixel_bytes;

    pixel = first_row;
    for (px = start_x; px < end_x; ++px) {
        for (byte = 0; byte < pixel_bytes; ++byte)
            pixel[byte] = (uint8_t) (encoded >> (byte * 8u));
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
    if (fb == NULL)
        return;
    _fill_encoded(fb, x, y, w, h, _encode_color(fb, color));
}

void gfx_fill_area_native(gfx_framebuffer_t *fb, int x, int y, int w, int h, gfx_color_t color)
{
    _fill_encoded(fb, x, y, w, h, color);
}

static void _draw_rect_encoded(
    gfx_framebuffer_t *fb, int x, int y, int w, int h, uint32_t encoded, int thickness)
{
    if (fb == NULL || fb->framebuffer == NULL || w <= 0 || h <= 0 || thickness <= 0)
        return;

    if (thickness > w)
        thickness = w;
    if (thickness > h)
        thickness = h;
    _fill_encoded(fb, x, y, w, thickness, encoded);
    _fill_encoded(fb, x, (int64_t) y + h - thickness, w, thickness, encoded);
    if (thickness < h - thickness) {
        int height = h - thickness * 2;
        _fill_encoded(fb, x, (int64_t) y + thickness, thickness, height, encoded);
        _fill_encoded(
            fb, (int64_t) x + w - thickness, (int64_t) y + thickness, thickness, height, encoded);
    }
}

void gfx_draw_rect(
    gfx_framebuffer_t *fb, int x, int y, int w, int h, gfx_color_t color, int thickness)
{
    if (fb == NULL)
        return;
    _draw_rect_encoded(fb, x, y, w, h, _encode_color(fb, color), thickness);
}

void gfx_draw_rect_native(
    gfx_framebuffer_t *fb, int x, int y, int w, int h, gfx_color_t color, int thickness)
{
    _draw_rect_encoded(fb, x, y, w, h, color, thickness);
}

static bool _clip_ui_rect(
    const gfx_framebuffer_t *fb,
    int dst_x,
    int dst_y,
    int w,
    int h,
    int *start_x,
    int *start_y,
    int *end_x,
    int *end_y)
{
    int sx = dst_x < 0 ? -dst_x : 0;
    int sy = dst_y < 0 ? -dst_y : 0;
    int ex = dst_x + w > fb->ui_width ? fb->ui_width - dst_x : w;
    int ey = dst_y + h > fb->ui_height ? fb->ui_height - dst_y : h;
    if (fb->clip.width > 0) {
        int scale = (int) fb->display.scale;
        int cx0 = fb->clip.x / scale;
        int cy0 = fb->clip.y / scale;
        int cx1 = (fb->clip.x + fb->clip.width + scale - 1) / scale;
        int cy1 = (fb->clip.y + fb->clip.height + scale - 1) / scale;
        if (dst_x + sx < cx0)
            sx = cx0 - dst_x;
        if (dst_y + sy < cy0)
            sy = cy0 - dst_y;
        if (dst_x + ex > cx1)
            ex = cx1 - dst_x;
        if (dst_y + ey > cy1)
            ey = cy1 - dst_y;
    }
    *start_x = sx;
    *start_y = sy;
    *end_x = ex;
    *end_y = ey;
    return sx < ex && sy < ey;
}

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
    gfx_color_t color)
{
    int start_x, start_y, end_x, end_y;
    if (fb == NULL || fb->framebuffer == NULL || bitmap == NULL || w <= 0 || h <= 0 || src_w <= 0)
        return;
    if (!_clip_ui_rect(fb, dst_x, dst_y, w, h, &start_x, &start_y, &end_x, &end_y))
        return;
    size_t row_bytes = ((size_t) src_w + 7u) / 8u;
    for (int iy = start_y; iy < end_y; ++iy) {
        const uint8_t *row = bitmap + (size_t) (src_y + iy) * row_bytes;
        for (int ix = start_x; ix < end_x; ++ix) {
            int bx = src_x + ix;
            if ((row[(size_t) bx >> 3u] & (0x80u >> (bx & 7))) != 0)
                _draw_pixel_encoded(fb, dst_x + ix, dst_y + iy, color);
        }
    }
}

void gfx_blit_native(
    gfx_framebuffer_t *fb,
    int dst_x,
    int dst_y,
    int src_x,
    int src_y,
    int w,
    int h,
    int src_w,
    const uint8_t *pixels)
{
    int start_x, start_y, end_x, end_y;
    if (fb == NULL || fb->framebuffer == NULL || pixels == NULL || w <= 0 || h <= 0 || src_w <= 0)
        return;
    if (!_clip_ui_rect(fb, dst_x, dst_y, w, h, &start_x, &start_y, &end_x, &end_y))
        return;

    if (fb->display.mode == DISPLAY_MODE_TRUECOLOR) {
        size_t pixel_bytes = ((size_t) fb->display.bpp + 7u) / 8u;
        size_t src_stride = (size_t) src_w * pixel_bytes;
        if (fb->display.scale == 1) {
            size_t copy_bytes = (size_t) (end_x - start_x) * pixel_bytes;
            for (int iy = start_y; iy < end_y; ++iy)
                memcpy(
                    fb->framebuffer + (size_t) (dst_y + iy) * fb->display.pitch
                        + (size_t) (dst_x + start_x) * pixel_bytes,
                    pixels + (size_t) (src_y + iy) * src_stride
                        + (size_t) (src_x + start_x) * pixel_bytes,
                    copy_bytes);
            return;
        }
        for (int iy = start_y; iy < end_y; ++iy) {
            const uint8_t *row = pixels + (size_t) (src_y + iy) * src_stride;
            for (int ix = start_x; ix < end_x; ++ix) {
                const uint8_t *src = row + (size_t) (src_x + ix) * pixel_bytes;
                uint32_t value = 0;
                for (size_t byte = 0; byte < pixel_bytes; ++byte)
                    value |= (uint32_t) src[byte] << (byte * 8u);
                _draw_pixel_encoded(fb, dst_x + ix, dst_y + iy, value);
            }
        }
    } else if (fb->display.mode == DISPLAY_MODE_INDEXED || fb->display.mode == DISPLAY_MODE_MONOCHROME) {
        uint32_t per_byte = 8u / fb->display.bpp;
        uint32_t mask = (1u << fb->display.bpp) - 1u;
        size_t src_stride = ((size_t) src_w * fb->display.bpp + 7u) / 8u;
        bool msb = fb->display.mode == DISPLAY_MODE_INDEXED;
        for (int iy = start_y; iy < end_y; ++iy) {
            const uint8_t *row = pixels + (size_t) (src_y + iy) * src_stride;
            for (int ix = start_x; ix < end_x; ++ix) {
                uint32_t sx = (uint32_t) (src_x + ix);
                uint32_t shift = (msb ? per_byte - 1u - sx % per_byte : sx % per_byte)
                                 * fb->display.bpp;
                _draw_pixel_encoded(fb, dst_x + ix, dst_y + iy, (row[sx / per_byte] >> shift) & mask);
            }
        }
    }
}

static uint32_t _read_encoded(const gfx_framebuffer_t *fb, int x, int y)
{
    const display_settings_t *display = &fb->display;
    const uint8_t *buffer = fb->framebuffer;
    if (display->mode == DISPLAY_MODE_INDEXED) {
        uint32_t per_byte = 8u / display->bpp;
        size_t offset = (size_t) y * display->pitch + (size_t) x / per_byte;
        uint32_t shift = (per_byte - 1u - (uint32_t) x % per_byte) * display->bpp;
        return (buffer[offset] >> shift) & ((1u << display->bpp) - 1u);
    }
    if (display->mode == DISPLAY_MODE_MONOCHROME) {
        const display_monochrome_t *mono = &display->format.monochrome;
        uint32_t index = (uint32_t) (y % (int) mono->tile_h) * mono->tile_w
                         + (uint32_t) (x % (int) mono->tile_w);
        size_t offset = (size_t) (y / (int) mono->tile_h) * display->pitch
                        + (size_t) (x / (int) mono->tile_w);
        return (buffer[offset] >> (index * display->bpp)) & ((1u << display->bpp) - 1u);
    }
    return 0;
}

void gfx_copy_rect(gfx_framebuffer_t *fb, int src_x, int src_y, int dst_x, int dst_y, int w, int h)
{
    if (fb == NULL || fb->framebuffer == NULL || w <= 0 || h <= 0)
        return;
    if (src_x < 0 || src_y < 0 || dst_x < 0 || dst_y < 0 || src_x + w > (int) fb->display.width
        || src_y + h > (int) fb->display.height || dst_x + w > (int) fb->display.width
        || dst_y + h > (int) fb->display.height)
        return;
    if (src_x == dst_x && src_y == dst_y)
        return;

    int y_start = dst_y > src_y ? h - 1 : 0;
    int y_end = dst_y > src_y ? -1 : h;
    int y_step = dst_y > src_y ? -1 : 1;

    if (fb->display.mode == DISPLAY_MODE_TRUECOLOR) {
        size_t pixel_bytes = ((size_t) fb->display.bpp + 7u) / 8u;
        size_t row_bytes = (size_t) w * pixel_bytes;
        for (int iy = y_start; iy != y_end; iy += y_step)
            memmove(
                fb->framebuffer + (size_t) (dst_y + iy) * fb->display.pitch
                    + (size_t) dst_x * pixel_bytes,
                fb->framebuffer + (size_t) (src_y + iy) * fb->display.pitch
                    + (size_t) src_x * pixel_bytes,
                row_bytes);
        return;
    }

    int x_start = (dst_y == src_y && dst_x > src_x) ? w - 1 : 0;
    int x_end = (dst_y == src_y && dst_x > src_x) ? -1 : w;
    int x_step = (dst_y == src_y && dst_x > src_x) ? -1 : 1;
    gfx_rect_t saved = fb->clip;
    fb->clip = (gfx_rect_t){0, 0, 0, 0};
    for (int iy = y_start; iy != y_end; iy += y_step)
        for (int ix = x_start; ix != x_end; ix += x_step)
            _write_encoded(fb, dst_x + ix, dst_y + iy, _read_encoded(fb, src_x + ix, src_y + iy));
    fb->clip = saved;
}
