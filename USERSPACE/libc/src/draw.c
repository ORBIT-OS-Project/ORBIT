/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: LGPL-3.0
 */

#include <orbit/draw.h>
#include <stdlib.h>
#include <string.h>

static bool _draw_reserve(ui_draw_t *draw, uint32_t extra_words)
{
    if (draw->status != ORBIT_OK)
        return false;
    if (extra_words > UINT32_MAX - draw->count) {
        draw->status = ORBIT_ERR_NO_MEMORY;
        return false;
    }
    uint32_t needed = draw->count + extra_words;
    if (needed <= draw->capacity)
        return true;
    uint32_t cap = draw->capacity != 0 ? draw->capacity : 256u;
    while (cap < needed)
        cap = cap > UINT32_MAX / 2u ? needed : cap * 2u;
    uint32_t *next = realloc(draw->words, (size_t) cap * sizeof(uint32_t));
    if (next == NULL) {
        draw->status = ORBIT_ERR_NO_MEMORY;
        return false;
    }
    draw->words = next;
    draw->capacity = cap;
    return true;
}

static void _draw_word(ui_draw_t *draw, uint32_t word)
{
    if (!_draw_reserve(draw, 1u))
        return;
    draw->words[draw->count] = word;
    draw->count++;
}

void ui_draw_init(ui_draw_t *draw)
{
    memset(draw, 0, sizeof(*draw));
}

void ui_draw_free(ui_draw_t *draw)
{
    free(draw->words);
    memset(draw, 0, sizeof(*draw));
}

void ui_draw_begin(ui_draw_t *draw, uint32_t viewport_id)
{
    draw->count = 0;
    draw->status = ORBIT_OK;
    _draw_word(draw, viewport_id);
}

orbit_status_t ui_draw_flush(rsrc_handle_t surface, ui_draw_t *draw)
{
    if (draw == NULL)
        return ORBIT_ERR_INVALID_ARGUMENT;
    if (draw->status != ORBIT_OK)
        return draw->status;
    if (draw->count == 0)
        return ORBIT_ERR_INVALID_ARGUMENT;
    return rsrc_control(
        surface,
        GUI_SURFACE_OP_DRAW,
        draw->words,
        draw->count * (uint32_t) sizeof(uint32_t),
        NULL,
        0,
        NULL);
}

void ui_draw_fill(ui_draw_t *draw, int32_t x, int32_t y, uint32_t w, uint32_t h, uint32_t color)
{
    if (!_draw_reserve(draw, 6u))
        return;
    uint32_t *out = draw->words + draw->count;
    out[0] = GUI_DRAW_CMD_FILL;
    out[1] = (uint32_t) x;
    out[2] = (uint32_t) y;
    out[3] = w;
    out[4] = h;
    out[5] = color;
    draw->count += 6u;
}

void ui_draw_rect(ui_draw_t *draw, int32_t x, int32_t y, uint32_t w, uint32_t h, uint32_t color)
{
    if (!_draw_reserve(draw, 7u))
        return;
    uint32_t *out = draw->words + draw->count;
    out[0] = GUI_DRAW_CMD_RECT;
    out[1] = (uint32_t) x;
    out[2] = (uint32_t) y;
    out[3] = w;
    out[4] = h;
    out[5] = color;
    out[6] = 1u;
    draw->count += 7u;
}

void ui_draw_line(ui_draw_t *draw, int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t color)
{
    if (!_draw_reserve(draw, 6u))
        return;
    uint32_t *out = draw->words + draw->count;
    out[0] = GUI_DRAW_CMD_LINE;
    out[1] = (uint32_t) x0;
    out[2] = (uint32_t) y0;
    out[3] = (uint32_t) x1;
    out[4] = (uint32_t) y1;
    out[5] = color;
    draw->count += 6u;
}

void ui_draw_text_n(
    ui_draw_t *draw, int32_t x, int32_t y, uint32_t color, const char *text, uint32_t len)
{
    if (text == NULL)
        len = 0;
    uint32_t padded = (len + 3u) & ~3u;
    uint32_t text_words = padded / 4u;
    if (!_draw_reserve(draw, 5u + text_words))
        return;
    uint32_t *out = draw->words + draw->count;
    out[0] = GUI_DRAW_CMD_TEXT;
    out[1] = (uint32_t) x;
    out[2] = (uint32_t) y;
    out[3] = color;
    out[4] = len;
    draw->count += 5u;
    if (padded != 0) {
        char *dst = (char *) (draw->words + draw->count);
        if (len != 0)
            memcpy(dst, text, len);
        if (padded > len)
            memset(dst + len, 0, padded - len);
        draw->count += text_words;
    }
}

void ui_draw_text(ui_draw_t *draw, int32_t x, int32_t y, uint32_t color, const char *text)
{
    ui_draw_text_n(draw, x, y, color, text, text != NULL ? (uint32_t) strlen(text) : 0u);
}

void ui_draw_image_sub(
    ui_draw_t *draw,
    uint32_t image_id,
    int32_t x,
    int32_t y,
    uint32_t src_x,
    uint32_t src_y,
    uint32_t src_w,
    uint32_t src_h,
    uint32_t color)
{
    if (!_draw_reserve(draw, 9u))
        return;
    uint32_t *out = draw->words + draw->count;
    out[0] = GUI_DRAW_CMD_IMAGE;
    out[1] = image_id;
    out[2] = (uint32_t) x;
    out[3] = (uint32_t) y;
    out[4] = src_x;
    out[5] = src_y;
    out[6] = src_w;
    out[7] = src_h;
    out[8] = color;
    draw->count += 9u;
}

void ui_draw_image(ui_draw_t *draw, uint32_t image_id, int32_t x, int32_t y, uint32_t color)
{
    ui_draw_image_sub(draw, image_id, x, y, 0, 0, 0, 0, color);
}

void ui_draw_clip(ui_draw_t *draw, int32_t x, int32_t y, uint32_t w, uint32_t h)
{
    if (!_draw_reserve(draw, 5u))
        return;
    uint32_t *out = draw->words + draw->count;
    out[0] = GUI_DRAW_CMD_CLIP;
    out[1] = (uint32_t) x;
    out[2] = (uint32_t) y;
    out[3] = w;
    out[4] = h;
    draw->count += 5u;
}

void ui_draw_clear_clip(ui_draw_t *draw)
{
    _draw_word(draw, GUI_DRAW_CMD_CLEAR_CLIP);
}

uint32_t ui_color_rgb(const ogd_expose_event_t *expose, uint8_t r, uint8_t g, uint8_t b)
{
    if (expose == NULL)
        return 0u;
    if (expose->mode == 0u) {
        uint32_t rs = expose->format[0];
        uint32_t rn = expose->format[1];
        uint32_t gs = expose->format[2];
        uint32_t gn = expose->format[3];
        uint32_t bs = expose->format[4];
        uint32_t bn = expose->format[5];
        uint32_t as = expose->format[6];
        uint32_t an = expose->format[7];
        uint32_t v = (((uint32_t) r * ((1u << rn) - 1u) + 127u) / 255u) << rs;
        v |= (((uint32_t) g * ((1u << gn) - 1u) + 127u) / 255u) << gs;
        v |= (((uint32_t) b * ((1u << bn) - 1u) + 127u) / 255u) << bs;
        if (an > 0u)
            v |= ((1u << an) - 1u) << as;
        return v;
    }
    if (expose->mode == 1u)
        return ((uint32_t) r + (uint32_t) g + (uint32_t) b) > 382u ? 1u : 0u;
    uint32_t shades = expose->format[2];
    if (shades <= 1u)
        return 0u;
    uint32_t luma = ((uint32_t) r + (uint32_t) g + (uint32_t) b) / 3u;
    return (luma * (shades - 1u) + 127u) / 255u;
}

orbit_status_t ui_image_create_mask(
    rsrc_handle_t surface, uint32_t width, uint32_t height, const uint8_t *bits, uint32_t *out_id)
{
    if (width == 0 || height == 0 || bits == NULL || out_id == NULL)
        return ORBIT_ERR_INVALID_ARGUMENT;
    uint32_t row_bytes = (width + 7u) / 8u;
    if (height > UINT32_MAX / row_bytes)
        return ORBIT_ERR_OUT_OF_RANGE;
    uint32_t byte_size = row_bytes * height;
    uint32_t header[3] = {GUI_IMAGE_FORMAT_MASK, width, height};
    uint32_t total = (uint32_t) sizeof(header) + byte_size;
    uint8_t *buf = malloc(total);
    if (buf == NULL)
        return ORBIT_ERR_NO_MEMORY;
    memcpy(buf, header, sizeof(header));
    memcpy(buf + sizeof(header), bits, byte_size);
    uint32_t written = 0;
    orbit_status_t status = rsrc_control(
        surface, GUI_SURFACE_OP_CREATE_IMAGE, buf, total, out_id, sizeof(*out_id), &written);
    free(buf);
    if (status != ORBIT_OK)
        return status;
    return written == sizeof(*out_id) ? ORBIT_OK : ORBIT_ERR_INVALID_ARGUMENT;
}

orbit_status_t ui_image_destroy(rsrc_handle_t surface, uint32_t image_id)
{
    return rsrc_control(
        surface, GUI_SURFACE_OP_DESTROY_IMAGE, &image_id, sizeof(image_id), NULL, 0, NULL);
}

orbit_status_t ui_text_width_n(
    rsrc_handle_t surface, const char *text, uint32_t len, uint32_t *out_width)
{
    if (out_width == NULL || (len != 0 && text == NULL))
        return ORBIT_ERR_INVALID_ARGUMENT;
    uint32_t written = 0;
    orbit_status_t status = rsrc_control(
        surface, GUI_SURFACE_OP_TEXT_WIDTH, text, len, out_width, sizeof(*out_width), &written);
    if (status != ORBIT_OK)
        return status;
    return written == sizeof(*out_width) ? ORBIT_OK : ORBIT_ERR_INVALID_ARGUMENT;
}

orbit_status_t ui_text_width(rsrc_handle_t surface, const char *text, uint32_t *out_width)
{
    if (text == NULL)
        return ORBIT_ERR_INVALID_ARGUMENT;
    return ui_text_width_n(surface, text, (uint32_t) strlen(text), out_width);
}
