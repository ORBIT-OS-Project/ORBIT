/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#include <limits.h>

#include "internal.h"

#define OGD_LAYOUT_LIMIT (INT_MAX / (int) OGD_MAX_NODES)
#define OGD_CHECK_SIZE 12
#define OGD_CHECK_GAP 5
#define OGD_CHECK_FOCUS_SPACE 4
#define OGD_CAPTION_GAP 2

typedef struct
{
    const ogd_document_t *document;
    _ogd_box_t *boxes;
} _ogd_layout_t;

typedef struct
{
    const uint8_t *bytes;
    uint32_t size;
    bool multiline, wrap, password;
} _ogd_text_t;

typedef struct
{
    uint32_t end, next;
    int width;
} _ogd_line_t;

static int _min(int a, int b)
{
    return a < b ? a : b;
}

static int _max(int a, int b)
{
    return a > b ? a : b;
}

static int _extent(int64_t value)
{
    return value < 0 ? 0 : value > OGD_LAYOUT_LIMIT ? OGD_LAYOUT_LIMIT : (int) value;
}

static int _coordinate(int64_t value)
{
    return value < INT_MIN ? INT_MIN : value > INT_MAX ? INT_MAX : (int) value;
}

static int _position(int64_t value)
{
    return value < -OGD_LAYOUT_LIMIT  ? -OGD_LAYOUT_LIMIT
           : value > OGD_LAYOUT_LIMIT ? OGD_LAYOUT_LIMIT
                                      : (int) value;
}

static unsigned char _glyph(_ogd_text_t text, uint32_t *at)
{
    unsigned char ch = text.bytes[(*at)++];
    if (ch >= 0x80) {
        while (*at < text.size && (text.bytes[*at] & 0xc0) == 0x80)
            ++*at;
        ch = '?';
    }
    return text.password ? '*' : ch == '\t' || ch == '\n' || ch == '\r' ? ' ' : ch;
}

static bool _space(unsigned char ch)
{
    return ch == ' ' || ch == '\t' || ch == '\r';
}

static _ogd_line_t _line(_ogd_text_t text, uint32_t start, int limit)
{
    uint32_t at = start, split = start, resume = start;
    int width = 0, split_width = 0;
    bool after_word = false;
    while (at < text.size) {
        uint32_t next = at;
        unsigned char ch = text.bytes[at];
        if (text.multiline && ch == '\n')
            return (_ogd_line_t){at, at + 1u, width};
        if (text.wrap && _space(ch)) {
            if (after_word) {
                split = at;
                split_width = width;
                after_word = false;
            }
            resume = at + 1u;
        } else
            after_word = true;
        int advance = gfx_glyph_advance(_glyph(text, &next));
        if (text.wrap && split != start && !_space(ch) && width + advance > limit)
            return (_ogd_line_t){split, resume, split_width};
        width += advance;
        at = next;
    }
    return (_ogd_line_t){at, UINT32_MAX, width};
}

static _ogd_text_t _text(const _ogd_node_t *node)
{
    uint32_t type = node->header.type;
    uint32_t flags = node->header.flags;
    if (type == OGD_NODE_TEXT_INPUT)
        return (_ogd_text_t){
            .bytes = node->payload + sizeof(ogd_text_input_data_t),
            .size = ogd_word(node->payload),
            .multiline = (flags & OGD_NODE_FLAG_MULTILINE) != 0,
            .wrap = (flags & OGD_NODE_FLAG_WRAP) != 0,
            .password = (flags & OGD_NODE_FLAG_PASSWORD) != 0};
    if (node->parent == NULL || node->header.label_size == 0
        || (type != OGD_NODE_BOX && type != OGD_NODE_TEXT && type != OGD_NODE_BUTTON
            && type != OGD_NODE_CHECKBOX))
        return (_ogd_text_t){0};
    return (_ogd_text_t){
        .bytes = node->payload + node->data_size,
        .size = node->header.label_size,
        .multiline = type == OGD_NODE_TEXT,
        .wrap = (flags & OGD_NODE_FLAG_WRAP) != 0};
}

void ogd_document_title(const ogd_document_t *document, char *title, size_t size)
{
    size_t written = 0;
    if (size == 0)
        return;
    if (document != NULL && document->root->header.label_size != 0) {
        const _ogd_node_t *root = document->root;
        _ogd_text_t label
            = {.bytes = root->payload + root->data_size, .size = root->header.label_size};
        uint32_t at = 0;
        while (at < label.size && written + 1u < size)
            title[written++] = (char) _glyph(label, &at);
    }
    title[written] = '\0';
}

static int _inset(const _ogd_node_t *node)
{
    return _extent((int64_t) node->header.padding + node->header.border_width);
}

static int _caption(const _ogd_node_t *node)
{
    return node->header.type == OGD_NODE_BOX && node->parent != NULL && node->header.label_size != 0
               ? GFX_TEXT_HEIGHT + OGD_CAPTION_GAP
               : 0;
}

static int _decoration(uint32_t type, _ogd_axis_t axis)
{
    switch (type) {
    case OGD_NODE_BUTTON:
        return axis == OGD_X ? 10 : 6;
    case OGD_NODE_CHECKBOX:
        return axis == OGD_X ? OGD_CHECK_SIZE + OGD_CHECK_GAP : OGD_CHECK_FOCUS_SPACE;
    case OGD_NODE_TEXT_INPUT:
        return axis == OGD_X ? 8 : 6;
    default:
        return 0;
    }
}

static int _text_preferred(const _ogd_node_t *node, _ogd_box_t *box, _ogd_axis_t axis)
{
    _ogd_text_t text = _text(node);
    uint32_t type = node->header.type;
    bool vertical = (node->header.flags & OGD_NODE_FLAG_VERTICAL) != 0;
    int size = 0, decoration = _decoration(type, axis);
    uint32_t at;
    if (type == OGD_NODE_SLIDER)
        return (vertical ? axis == OGD_Y : axis == OGD_X) ? 48 : 12;
    if (type == OGD_NODE_SEPARATOR)
        return 1;
    if (axis == OGD_X) {
        int line = 0, word = 0, widest = 0;
        for (at = 0; at < text.size;) {
            unsigned char ch = text.bytes[at];
            if (text.multiline && ch == '\n') {
                size = _max(size, line);
                line = 0;
                at++;
                word = 0;
                continue;
            }
            int advance = gfx_glyph_advance(_glyph(text, &at));
            line += advance;
            word = _space(ch) ? 0 : word + advance;
            widest = _max(widest, word);
        }
        size = _max(size, line);
        if (text.wrap)
            box->wrap_width = _extent((int64_t) widest + decoration + 2 * _inset(node));
    } else if (
        text.size != 0 || type == OGD_NODE_TEXT_INPUT || type == OGD_NODE_BUTTON
        || type == OGD_NODE_CHECKBOX) {
        int width = _max(0, box->size[OGD_X] - 2 * _inset(node) - _decoration(type, OGD_X));
        for (at = 0; at != UINT32_MAX; at = _line(text, at, width).next)
            size += GFX_TEXT_HEIGHT;
    }
    return size + decoration;
}

static ogd_semantic_size_t _semantic(const _ogd_node_t *node, _ogd_axis_t axis)
{
    return axis == OGD_X ? node->header.width : node->header.height;
}

static bool _hidden(const _ogd_node_t *node)
{
    return (node->header.flags & OGD_NODE_FLAG_HIDDEN) != 0;
}

static bool _main_axis(const _ogd_node_t *node, _ogd_axis_t axis)
{
    if (node->header.type != OGD_NODE_BOX || node->header.child_count <= 1)
        return false;
    bool vertical = (node->header.flags & OGD_NODE_FLAG_VERTICAL) != 0;
    return axis == OGD_Y ? vertical : !vertical;
}

static uint32_t _alignment(const _ogd_node_t *node)
{
    if (node->header.type == OGD_NODE_BOX)
        return ogd_word(node->payload + sizeof(uint32_t));
    return OGD_ALIGNMENT_START;
}

static void _measure(_ogd_layout_t *layout, _ogd_axis_t axis)
{
    uint32_t index = layout->document->count;
    while (index-- != 0) {
        const _ogd_node_t *node = layout->boxes[index].node;
        _ogd_box_t *box = layout->boxes + index;
        ogd_semantic_size_t size = _semantic(node, axis);
        int64_t preferred = 0;
        if (_hidden(node))
            continue;
        if (size.type == OGD_SEMANTIC_SIZE_FIXED)
            preferred = size.value;
        else if (size.type == OGD_SEMANTIC_SIZE_AUTO) {
            if (node->header.type == OGD_NODE_BOX) {
                bool main = _main_axis(node, axis), first = true;
                int gap = main ? _extent(ogd_word(node->payload)) : 0;
                for (uint32_t child = index + 1u; child < box->end;
                     child = layout->boxes[child].end) {
                    if (_hidden(layout->boxes[child].node))
                        continue;
                    int extent = layout->boxes[child].preferred;
                    if (main) {
                        preferred += extent + (first ? 0 : gap);
                        first = false;
                    } else
                        preferred = _max((int) preferred, extent);
                }
                if (axis == OGD_X)
                    preferred = _max((int) preferred, _text_preferred(node, box, axis));
                else
                    preferred += _caption(node);
                preferred += 2 * _inset(node);
            } else
                preferred = _text_preferred(node, box, axis) + 2 * _inset(node);
        }
        box->preferred = _extent(preferred);
    }
}

static int _preferred(_ogd_layout_t *layout, uint32_t index, _ogd_axis_t axis, int available)
{
    ogd_semantic_size_t size = _semantic(layout->boxes[index].node, axis);
    return size.type == OGD_SEMANTIC_SIZE_PERCENTAGE
               ? (int) ((int64_t) available * size.value / 100)
               : layout->boxes[index].preferred;
}

static int _protected(_ogd_layout_t *layout, uint32_t index, _ogd_axis_t axis, int size)
{
    _ogd_box_t *box = layout->boxes + index;
    if (axis == OGD_X && box->wrap_width != 0)
        return _min(size, box->wrap_width);
    if (box->node->header.type == OGD_NODE_VIEWPORT
        && _semantic(box->node, axis).type == OGD_SEMANTIC_SIZE_PERCENTAGE)
        return _min(size, 2 * _inset(box->node));
    if (axis == OGD_X && box->node->header.type == OGD_NODE_TEXT_INPUT
        && _semantic(box->node, axis).type == OGD_SEMANTIC_SIZE_PERCENTAGE)
        return _min(size, 2 * _inset(box->node) + _decoration(OGD_NODE_TEXT_INPUT, axis) + 1);
    return size;
}

static void _place(_ogd_layout_t *layout, uint32_t index, _ogd_axis_t axis)
{
    const _ogd_node_t *node = layout->boxes[index].node;
    _ogd_box_t *parent = layout->boxes + index;
    bool main = _main_axis(node, axis), first = true;
    bool scroll = (node->header.flags & OGD_NODE_FLAG_SCROLLABLE) != 0;
    uint32_t alignment = _alignment(node), child;
    int lead = _inset(node) + (axis == OGD_Y ? _caption(node) : 0),
        gap = main ? _extent(ogd_word(node->payload)) : 0;
    int available = _max(0, parent->size[axis] - lead - _inset(node));
    int64_t preferred = 0, flex = 0, overflow = 0, cumulative = 0, removed = 0;
    int max_cross = 0;
    int cursor = _position((int64_t) parent->position[axis] + lead);
    for (child = index + 1u; child < parent->end; child = layout->boxes[child].end) {
        _ogd_box_t *box = layout->boxes + child;
        if (_hidden(layout->boxes[child].node))
            continue;
        int size = _preferred(layout, child, axis, available);
        int minimum = _protected(layout, child, axis, size);
        if (main) {
            preferred += size + (first ? 0 : gap);
            flex += size - minimum;
            first = false;
        } else {
            if (!scroll && size > available)
                size = _max(available, minimum);
            else if (
                alignment == OGD_ALIGNMENT_STRETCH
                && _semantic(layout->boxes[child].node, axis).type != OGD_SEMANTIC_SIZE_FIXED)
                size = _max(size, available);
            if (size > max_cross)
                max_cross = size;
        }
        box->size[axis] = size;
    }
    if (main) {
        if (scroll && preferred > available) {
            parent->scroll_max[axis] = _extent(preferred - available);
            cursor = _position(
                (int64_t) cursor - _min(node->scroll[axis], parent->scroll_max[axis]));
        } else if (preferred > available) {
            overflow = preferred - available;
            if (overflow > flex)
                overflow = flex;
        }
    } else if (scroll && max_cross > available) {
        parent->scroll_max[axis] = max_cross - available;
        cursor = _position((int64_t) cursor - _min(node->scroll[axis], parent->scroll_max[axis]));
    }
    for (child = index + 1u; child < parent->end; child = layout->boxes[child].end) {
        _ogd_box_t *box = layout->boxes + child;
        if (_hidden(layout->boxes[child].node))
            continue;
        if (main) {
            if (overflow != 0) {
                cumulative += box->size[axis] - _protected(layout, child, axis, box->size[axis]);
                int64_t share = overflow * cumulative / flex;
                box->size[axis] -= (int) (share - removed);
                removed = share;
            }
            box->position[axis] = cursor;
            cursor = _position((int64_t) cursor + box->size[axis] + gap);
        } else {
            int slack = available - box->size[axis];
            if (scroll && slack < 0)
                slack = 0;
            int offset = alignment == OGD_ALIGNMENT_END      ? slack
                         : alignment == OGD_ALIGNMENT_CENTER ? slack / 2
                                                             : 0;
            box->position[axis] = _position((int64_t) cursor + offset);
        }
        _place(layout, child, axis);
    }
}

static gfx_rect_t _intersect(gfx_rect_t a, gfx_rect_t b)
{
    int x = _max(a.x, b.x), y = _max(a.y, b.y);
    int64_t ar = (int64_t) a.x + a.width, br = (int64_t) b.x + b.width;
    int64_t ab = (int64_t) a.y + a.height, bb = (int64_t) b.y + b.height;
    int64_t w = (ar < br ? ar : br) - x, h = (ab < bb ? ab : bb) - y;
    return (gfx_rect_t){x, y, w > 0 ? (int) w : 0, h > 0 ? (int) h : 0};
}

static gfx_rect_t _inset_rect(gfx_rect_t rect, int x, int y)
{
    rect.x = _coordinate((int64_t) rect.x + x);
    rect.y = _coordinate((int64_t) rect.y + y);
    rect.width = _max(0, rect.width - 2 * x);
    rect.height = _max(0, rect.height - 2 * y);
    return rect;
}

static void _geometry(_ogd_layout_t *layout, uint32_t index, gfx_rect_t viewport, gfx_rect_t clip)
{
    const _ogd_node_t *node = layout->boxes[index].node;
    _ogd_box_t *box = layout->boxes + index;
    if (_hidden(node))
        return;
    box->area = (gfx_rect_t){
        _coordinate((int64_t) viewport.x + box->position[OGD_X]),
        _coordinate((int64_t) viewport.y + box->position[OGD_Y]),
        box->size[OGD_X],
        box->size[OGD_Y]};
    box->clip = _intersect(box->area, clip);
    box->inner = _inset_rect(box->area, _inset(node), _inset(node));
    gfx_rect_t content = box->inner;
    int caption = _min(content.height, _caption(node));
    content.y = _coordinate((int64_t) content.y + caption);
    content.height -= caption;
    clip = _intersect(box->clip, content);
    for (uint32_t child = index + 1u; child < box->end; child = layout->boxes[child].end)
        _geometry(layout, child, viewport, clip);
}

static bool _clip(gfx_framebuffer_t *fb, gfx_rect_t area)
{
    int scale = (int) fb->display.scale;
    area = _intersect(area, (gfx_rect_t){0, 0, fb->ui_width, fb->ui_height});
    if (area.width == 0 || area.height == 0)
        return false;
    int x = area.x * scale, y = area.y * scale;
    int right = _min(_coordinate(((int64_t) area.x + area.width) * scale), (int) fb->display.width);
    int bottom
        = _min(_coordinate(((int64_t) area.y + area.height) * scale), (int) fb->display.height);
    gfx_rect_t clip = {x, y, right - x, bottom - y};
    if (fb->clip.width > 0)
        clip = _intersect(clip, fb->clip);
    if (clip.width == 0 || clip.height == 0)
        return false;
    fb->clip = clip;
    return true;
}

static void _fill(gfx_framebuffer_t *fb, gfx_rect_t rect, gfx_color_t color)
{
    gfx_fill_area(fb, rect.x, rect.y, rect.width, rect.height, color);
}

static gfx_color_t _color(uint32_t role)
{
    return role == OGD_COLOR_SURFACE ? GFX_PRIMARY_COLOR : GFX_SECONDARY_COLOR;
}

static gfx_color_t _contrast(gfx_color_t color)
{
    return color == GFX_PRIMARY_COLOR ? GFX_SECONDARY_COLOR : GFX_PRIMARY_COLOR;
}

static gfx_rect_t _text_area(gfx_rect_t inner, bool multiline)
{
    gfx_rect_t area = _inset_rect(inner, _decoration(OGD_NODE_TEXT_INPUT, OGD_X) / 2, 3);
    if (!multiline && area.height > GFX_TEXT_HEIGHT) {
        area.y += (area.height - GFX_TEXT_HEIGHT) / 2;
        area.height = GFX_TEXT_HEIGHT;
    }
    return area;
}

static bool _line_contains(_ogd_line_t line, uint32_t caret)
{
    return line.next == UINT32_MAX || caret < line.next;
}

static int _glyph_x(_ogd_text_t text, uint32_t start, uint32_t end)
{
    int x = 0;
    while (start < end)
        x += gfx_glyph_advance(_glyph(text, &start));
    return x;
}

static uint32_t _line_caret(_ogd_text_t text, _ogd_line_t line, uint32_t start, int x)
{
    while (start < line.end) {
        uint32_t next = start;
        int width = gfx_glyph_advance(_glyph(text, &next));
        if (x < (width + 1) / 2)
            break;
        x -= width;
        start = next;
    }
    return start;
}

static void _text_offset(_ogd_text_t text, gfx_rect_t area, uint32_t caret, int *x, int *y)
{
    *x = *y = 0;
    for (uint32_t start = 0, row = 0;; ++row) {
        _ogd_line_t line = _line(text, start, area.width);
        if (_line_contains(line, caret)) {
            int column = _glyph_x(text, start, caret < line.end ? caret : line.end);
            *x = _max(0, column - _max(0, area.width - 1));
            *y = _max(0, (int) (row + 1u) * GFX_TEXT_HEIGHT - area.height);
            return;
        }
        start = line.next;
    }
}

uint32_t ogd_text_pointer(
    const ogd_document_t *doc, const _ogd_node_t *node, gfx_rect_t inner, int x, int y)
{
    _ogd_text_t text = _text(node);
    gfx_rect_t area = _text_area(inner, text.multiline);
    int sx = 0, sy = 0;
    if (node == doc->focus)
        _text_offset(text, area, doc->caret, &sx, &sy);
    int row = _max(0, y - area.y + sy) / GFX_TEXT_HEIGHT;
    for (uint32_t start = 0;;) {
        _ogd_line_t line = _line(text, start, area.width);
        if (row-- == 0 || line.next == UINT32_MAX)
            return _line_caret(text, line, start, x - area.x + sx);
        start = line.next;
    }
}

uint32_t ogd_text_navigation(const ogd_document_t *doc, gfx_rect_t inner, uint32_t key)
{
    _ogd_text_t text = _text(doc->focus);
    int width = _text_area(inner, text.multiline).width;
    for (uint32_t start = 0, previous = UINT32_MAX;;) {
        _ogd_line_t line = _line(text, start, width);
        if (_line_contains(line, doc->caret)) {
            if (key == INPUT_KEY_HOME)
                return start;
            if (key == INPUT_KEY_END)
                return line.end;
            uint32_t next = key == INPUT_KEY_UP ? previous : line.next;
            if (next == UINT32_MAX)
                return doc->caret;
            int x = _glyph_x(text, start, doc->caret < line.end ? doc->caret : line.end);
            return _line_caret(text, _line(text, next, width), next, x);
        }
        previous = start;
        start = line.next;
    }
}

static void _draw_text(
    gfx_framebuffer_t *fb,
    _ogd_text_t text,
    gfx_rect_t area,
    bool center,
    gfx_color_t color,
    const ogd_document_t *selection)
{
    gfx_rect_t saved = fb->clip;
    int line_height = GFX_TEXT_HEIGHT, y = area.y;
    uint32_t at = 0;
    if ((text.size == 0 && selection == NULL) || !_clip(fb, area))
        return;
    if (center && !text.multiline)
        y = _coordinate((int64_t) y + _max(0, area.height - line_height) / 2);
    int sx = 0, sy = 0;
    if (selection != NULL)
        _text_offset(text, area, selection->caret, &sx, &sy);
    y -= sy;
    int scale = (int) fb->display.scale;
    int right = (fb->clip.x + fb->clip.width - 1) / scale;
    int bottom = (fb->clip.y + fb->clip.height - 1) / scale;
    while (at != UINT32_MAX && y <= bottom) {
        _ogd_line_t line = _line(text, at, area.width);
        int x = area.x - sx;
        if (center)
            x = _coordinate((int64_t) x + _max(0, area.width - line.width) / 2);
        int start_x = x;
        for (uint32_t i = at; i < line.end && x <= right;) {
            uint32_t start = i;
            unsigned char ch = _glyph(text, &i);
            int advance = gfx_glyph_advance(ch);
            gfx_color_t ink = color;
            if (selection != NULL
                && start
                       >= (selection->anchor < selection->caret ? selection->anchor
                                                                : selection->caret)
                && start
                       < (selection->anchor > selection->caret ? selection->anchor
                                                               : selection->caret)) {
                _fill(fb, (gfx_rect_t){x, y, advance, line_height}, color);
                ink = _contrast(color);
            }
            if (x >= -OGD_LAYOUT_LIMIT && y >= -OGD_LAYOUT_LIMIT)
                gfx_draw_glyph(fb, x, y, ch, ink);
            x += advance;
        }
        if (selection != NULL && selection->caret >= at && _line_contains(line, selection->caret)) {
            uint32_t caret = selection->caret < line.end ? selection->caret : line.end;
            int caret_x = start_x + _glyph_x(text, at, caret);
            _fill(fb, (gfx_rect_t){caret_x, y, 1, line_height}, color);
        }
        y += line_height;
        at = line.next;
    }
    fb->clip = saved;
}

static void _draw_checkbox(
    gfx_framebuffer_t *fb,
    const _ogd_node_t *node,
    gfx_rect_t area,
    gfx_color_t fg,
    gfx_color_t bg,
    bool hovered,
    bool focused)
{
    if (area.width <= 0 || area.height <= 0)
        return;
    _ogd_text_t text = _text(node);
    int height = _min(area.height, GFX_TEXT_HEIGHT);
    int y = area.y + _max(0, area.height - height - OGD_CHECK_FOCUS_SPACE / 2) / 2;
    int size = _min(OGD_CHECK_SIZE, _min(height, area.width));
    gfx_rect_t check = {area.x, y + (height - size) / 2, size, size};
    _fill(fb, check, hovered ? fg : bg);
    gfx_draw_rect(fb, check.x, check.y, size, size, fg, 1);
    if (ogd_word(node->payload) != 0) {
        gfx_color_t mark = hovered ? bg : fg;
        if (size >= 7) {
            int x = check.x;
            int top = check.y;
            gfx_draw_line(fb, x + 2, top + size / 2, x + size / 2 - 1, top + size - 3, mark);
            gfx_draw_line(fb, x + size / 2 - 1, top + size - 3, x + size - 3, top + 2, mark);
        } else
            _fill(fb, _inset_rect(check, 1, 1), mark);
    }

    int offset = _min(area.width, OGD_CHECK_SIZE + OGD_CHECK_GAP);
    gfx_rect_t label = {area.x + offset, y, area.width - offset, height};
    _draw_text(fb, text, label, false, fg, NULL);
    if (focused) {
        label.width = _min(label.width, _line(text, 0, label.width).width);
        gfx_rect_t underline = label.width > 0 ? label : check;
        underline.y = _min(y + height, area.y + area.height - 1);
        underline.height = 1;
        _fill(fb, underline, fg);
    }
}

static gfx_rect_t _range_rect(gfx_rect_t area, bool vertical, gfx_rect_t part)
{
    if (vertical)
        return (gfx_rect_t){
            area.x + part.y, area.y + area.height - part.x - part.width, part.height, part.width};
    part.x += area.x;
    part.y += area.y;
    return part;
}

static void _draw_slider(
    gfx_framebuffer_t *fb,
    gfx_rect_t area,
    bool vertical,
    int value,
    gfx_color_t fg,
    gfx_color_t bg,
    bool highlighted)
{
    int length = vertical ? area.height : area.width;
    int cross = vertical ? area.width : area.height;
    int width = _min(9, length), height = _min(13, cross);
    int start = _max(0, _min(value - width / 2, length - width));
    int active = _min(3, cross);
    int inset = (cross - height) / 2;
    gfx_rect_t track = {0, cross / 2, length, 1};
    gfx_rect_t fill = {0, (cross - active) / 2, start + width / 2 + 1, active};
    gfx_rect_t thumb = _range_rect(area, vertical, (gfx_rect_t){start, inset, width, height});
    _fill(fb, _range_rect(area, vertical, track), fg);
    _fill(fb, _range_rect(area, vertical, fill), fg);
    _fill(fb, thumb, highlighted ? fg : bg);
    gfx_draw_rect(fb, thumb.x, thumb.y, thumb.width, thumb.height, fg, 1);
    if (width >= 5 && height >= 7) {
        int center = vertical ? (width - 1) / 2 : width / 2;
        gfx_rect_t grip = {start + center, inset + 2, 1, height - 4};
        _fill(fb, _range_rect(area, vertical, grip), highlighted ? bg : fg);
    }
}

static void _draw_range(
    gfx_framebuffer_t *fb,
    const _ogd_node_t *node,
    gfx_rect_t rect,
    gfx_color_t fg,
    gfx_color_t bg,
    bool highlighted)
{
    if (rect.width <= 0 || rect.height <= 0)
        return;
    bool slider = (node->header.flags & OGD_NODE_FLAG_READ_ONLY) == 0;
    bool vertical = (node->header.flags & OGD_NODE_FLAG_VERTICAL) != 0;
    if (!slider) {
        gfx_draw_rect(fb, rect.x, rect.y, rect.width, rect.height, fg, 1);
        rect = _inset_rect(rect, 1, 1);
    }
    int length = vertical ? rect.height : rect.width;
    int64_t minimum = ogd_signed_word(node->payload);
    int64_t maximum = ogd_signed_word(node->payload + 4u);
    int64_t current = ogd_signed_word(node->payload + 8u);
    int span = slider ? length - 1 : length;
    int value = minimum == maximum ? (slider ? 0 : span)
                                   : (int) ((current - minimum) * span / (maximum - minimum));
    if (slider)
        _draw_slider(fb, rect, vertical, value, fg, bg, highlighted);
    else {
        gfx_rect_t fill = {0, 0, value, vertical ? rect.width : rect.height};
        _fill(fb, _range_rect(rect, vertical, fill), fg);
    }
}

static void _paint(const _ogd_layout_t *layout, gfx_framebuffer_t *fb, uint32_t i, bool focused)
{
    const ogd_document_t *doc = layout->document;
    const _ogd_box_t *box = layout->boxes + i;
    const _ogd_node_t *node = box->node;
    uint32_t type = node->header.type;
    gfx_rect_t saved = fb->clip;
    gfx_rect_t area = box->area;
    if (!_clip(fb, box->clip))
        return;
    gfx_color_t fg = _color(node->header.foreground);
    gfx_color_t bg = GFX_PRIMARY_COLOR;
    gfx_color_t outline = GFX_SECONDARY_COLOR;
    bool has_focus = focused && doc->focus == node;
    bool enabled = (node->header.flags & OGD_NODE_FLAG_DISABLED) == 0;
    bool hovered = enabled && doc->hover == node;
    int border = _extent(node->header.border_width);
    if (node->header.background != OGD_COLOR_DEFAULT) {
        bg = _color(node->header.background);
        _fill(fb, area, bg);
        if (fg == bg && node->header.foreground == OGD_COLOR_DEFAULT)
            fg = GFX_PRIMARY_COLOR;
        if (outline == bg && type != OGD_NODE_BUTTON)
            outline = fg;
    } else if (type == OGD_NODE_BUTTON)
        _fill(fb, area, bg);
    gfx_draw_rect(fb, area.x, area.y, area.width, area.height, outline, border);
    gfx_rect_t inner = box->inner;
    _ogd_text_t text = _text(node);
    switch (type) {
    case OGD_NODE_BOX:
        if (text.size != 0) {
            gfx_rect_t caption = inner;
            caption.height = _min(inner.height, GFX_TEXT_HEIGHT);
            _draw_text(fb, text, caption, false, fg, NULL);
        }
        break;
    case OGD_NODE_TEXT:
        _draw_text(fb, text, inner, (node->header.flags & OGD_NODE_FLAG_CENTER_TEXT) != 0, fg, NULL);
        break;
    case OGD_NODE_BUTTON: {
        gfx_rect_t label = _inset_rect(inner, _decoration(type, OGD_X) / 2, 3);
        if (enabled) {
            bool pressed = (hovered && doc->pressed == node) || doc->key_pressed == node;
            if (hovered || pressed) {
                bg = _contrast(bg);
                _fill(fb, _inset_rect(area, border, border), bg);
                gfx_draw_rect(fb, area.x, area.y, area.width, area.height, outline, border);
                fg = _contrast(bg);
            }
            if (pressed && label.height > 0) {
                label.y++;
                label.height--;
            }
        }
        _draw_text(fb, text, label, true, fg, NULL);
        break;
    }
    case OGD_NODE_TEXT_INPUT:
        gfx_draw_rect(fb, inner.x, inner.y, inner.width, inner.height, outline, 1);
        _draw_text(fb, text, _text_area(inner, text.multiline), false, fg, has_focus ? doc : NULL);
        break;
    case OGD_NODE_CHECKBOX:
        _draw_checkbox(fb, node, inner, fg, bg, hovered, has_focus);
        break;
    case OGD_NODE_SLIDER:
        _draw_range(fb, node, inner, fg, bg, hovered || has_focus || doc->pressed == node);
        break;
    case OGD_NODE_SEPARATOR:
        if ((node->header.flags & OGD_NODE_FLAG_VERTICAL) != 0) {
            inner.x += inner.width / 2;
            inner.width = _min(1, inner.width);
        } else {
            inner.y += inner.height / 2;
            inner.height = _min(1, inner.height);
        }
        _fill(fb, inner, fg);
        break;
    }
    if (has_focus && type != OGD_NODE_CHECKBOX && type != OGD_NODE_SLIDER) {
        gfx_rect_t focus = _inset_rect(area, 1, 1);
        gfx_draw_rect(fb, focus.x, focus.y, focus.width, focus.height, _contrast(bg), 1);
    }
    fb->clip = saved;
    for (uint32_t child = i + 1u; child < box->end; child = layout->boxes[child].end)
        _paint(layout, fb, child, focused);
}

static uint32_t _init_boxes(
    _ogd_box_t *boxes, _ogd_node_t *node, uint32_t index, const _ogd_box_t *parent)
{
    uint32_t end = index + 1u;
    for (_ogd_node_t *child = node->first_child; child != NULL; child = child->next_sibling)
        end = _init_boxes(boxes, child, end, &boxes[index]);
    boxes[index] = (_ogd_box_t){.node = node, .end = end, .parent = parent};
    return end;
}

_ogd_box_t *ogd_document_layout(
    mem_arena_t *arena, const ogd_document_t *document, gfx_rect_t viewport, gfx_rect_t bounds)
{
    _ogd_box_t *boxes = mem_arena_alloc(arena, document->count * sizeof(*boxes));
    if (boxes == NULL)
        return NULL;
    _init_boxes(boxes, document->root, 0, NULL);
    _ogd_layout_t layout = {document, boxes};
    for (_ogd_axis_t axis = OGD_X; axis <= OGD_Y; axis++) {
        int available = _extent(axis == OGD_X ? viewport.width : viewport.height);
        _measure(&layout, axis);
        int root = _preferred(&layout, 0, axis, available);
        boxes[0].size[axis] = _max(_min(root, available), _protected(&layout, 0, axis, root));
        _place(&layout, 0, axis);
    }
    _geometry(&layout, 0, viewport, bounds);
    return boxes;
}

void ogd_document_paint(
    const ogd_document_t *document, _ogd_box_t *boxes, gfx_framebuffer_t *fb, bool focused)
{
    _ogd_layout_t layout = {document, boxes};
    _paint(&layout, fb, 0, focused);
}
