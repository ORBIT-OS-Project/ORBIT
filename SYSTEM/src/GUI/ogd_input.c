/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#include <string.h>

#include "internal.h"

static uint32_t _hit(const ogd_document_t *doc, const _ogd_box_t *boxes, int x, int y)
{
    uint32_t hit = OGD_NO_NODE;
    for (uint32_t i = 0; i < doc->count;) {
        gfx_rect_t clip = boxes[i].clip;
        if (x < clip.x || y < clip.y || (int64_t) x >= (int64_t) clip.x + clip.width
            || (int64_t) y >= (int64_t) clip.y + clip.height) {
            i = boxes[i].end;
            continue;
        }
        uint32_t flags = doc->nodes[i].header.flags;
        if ((flags & OGD_NODE_FLAG_DISABLED) != 0) {
            hit = i;
            i = boxes[i].end;
            continue;
        }
        if ((flags & OGD_NODE_FLAG_SCROLLABLE) != 0 || ogd_focusable(doc, i))
            hit = i;
        ++i;
    }
    return hit;
}

static bool _shows_hover(const ogd_document_t *doc, uint32_t index)
{
    if (index == OGD_NO_NODE)
        return false;
    const ogd_node_t *node = &doc->nodes[index].header;
    return (node->flags & OGD_NODE_FLAG_DISABLED) == 0
           && (node->type == OGD_NODE_BUTTON || node->type == OGD_NODE_CHECKBOX
               || node->type == OGD_NODE_SLIDER);
}

static bool _commit_slider(_ogd_node_t *node, int64_t value)
{
    if (ogd_signed_word(node->payload + 8u) == value)
        return false;
    ogd_write_word(node->payload + 8u, (uint32_t) value);
    return true;
}

static bool _point_slider(_ogd_node_t *node, gfx_rect_t track, int x, int y)
{
    bool vertical = (node->header.flags & OGD_NODE_FLAG_VERTICAL) != 0;
    int length = (vertical ? track.height : track.width) - 1;
    if (length <= 0 || track.width <= 0 || track.height <= 0)
        return false;
    int64_t point = vertical ? (int64_t) track.y + length - y : (int64_t) x - track.x;
    int64_t min = ogd_signed_word(node->payload), max = ogd_signed_word(node->payload + 4u);
    int64_t step = ogd_signed_word(node->payload + 12u);
    if (point <= 0)
        return _commit_slider(node, min);
    if (point >= length)
        return _commit_slider(node, max);
    int64_t offset = (point * (max - min) + length / 2) / length;
    offset = (offset + step / 2) / step * step;
    return _commit_slider(node, offset > max - min ? max : min + offset);
}

static bool _scroll(_ogd_node_t *node, const _ogd_box_t *box, _ogd_axis_t axis, int64_t delta)
{
    int max = box->scroll_max[axis];
    int current = node->scroll[axis] > max ? max : node->scroll[axis];
    int64_t target = current + delta;
    target = target < 0 ? 0 : target > max ? max : target;
    node->scroll[axis] = (int) target;
    return target != current;
}

static bool _select(ogd_document_t *doc, uint32_t caret, bool extend)
{
    bool changed = doc->caret != caret || (!extend && doc->anchor != caret);
    doc->caret = caret;
    if (!extend)
        doc->anchor = caret;
    return changed;
}

static void _toggle(_ogd_node_t *node)
{
    ogd_write_word(node->payload, !ogd_word(node->payload));
}

bool ogd_document_pointer(
    mem_arena_t *scratch,
    ogd_document_t *doc,
    gfx_rect_t viewport,
    gfx_rect_t bounds,
    int x,
    int y,
    _ogd_pointer_phase_t phase,
    uint32_t modifiers,
    ogd_event_t *event)
{
    if (doc == NULL)
        return false;
    if (phase == OGD_POINTER_LEAVE) {
        bool changed = _shows_hover(doc, doc->hover) || _shows_hover(doc, doc->pressed);
        doc->hover = doc->pressed = OGD_NO_NODE;
        return changed;
    }
    mem_arena_temp_t temp = mem_arena_temp_begin(scratch);
    _ogd_box_t *boxes = ogd_document_layout(scratch, doc, viewport, bounds);
    if (boxes == NULL) {
        mem_arena_temp_end(temp);
        if (phase == OGD_POINTER_RELEASE) {
            bool changed = doc->pressed != OGD_NO_NODE;
            doc->pressed = OGD_NO_NODE;
            return changed;
        }
        return false;
    }

    uint32_t hit = _hit(doc, boxes, x, y);
    bool changed = doc->hover != hit && (_shows_hover(doc, doc->hover) || _shows_hover(doc, hit));
    doc->hover = hit;
    if (phase == OGD_POINTER_PRESS && hit != OGD_NO_NODE
        && (doc->nodes[hit].header.flags & OGD_NODE_FLAG_DISABLED) == 0) {
        doc->pressed = hit;
        changed = true;
        if (ogd_focusable(doc, hit)) {
            uint32_t caret = doc->nodes[hit].header.type == OGD_NODE_TEXT_INPUT
                                 ? ogd_text_pointer(doc, hit, boxes[hit].inner, x, y)
                                 : 0;
            bool extend = doc->focus == hit && (modifiers & OGD_MOD_SHIFT) != 0;
            ogd_set_focus(doc, hit);
            _select(doc, caret, extend);
        }
    }
    uint32_t pressed = doc->pressed;
    if (pressed != OGD_NO_NODE) {
        _ogd_node_t *node = doc->nodes + pressed;
        const _ogd_box_t *box = boxes + pressed;
        uint32_t type = node->header.type;
        if (type == OGD_NODE_SLIDER) {
            if (_point_slider(node, box->inner, x, y)) {
                *event = (ogd_event_t){OGD_EVENT_CHANGE, node->header.id};
                changed = true;
            }
        } else if (
            type == OGD_NODE_TEXT_INPUT && phase != OGD_POINTER_PRESS
            && (x != doc->pointer_x || y != doc->pointer_y))
            changed |= _select(doc, ogd_text_pointer(doc, pressed, box->inner, x, y), true);
        else if ((node->header.flags & OGD_NODE_FLAG_SCROLLABLE) != 0 && phase != OGD_POINTER_PRESS) {
            changed |= _scroll(node, box, OGD_X, (int64_t) doc->pointer_x - x);
            changed |= _scroll(node, box, OGD_Y, (int64_t) doc->pointer_y - y);
        }
        if (phase == OGD_POINTER_RELEASE) {
            if (hit == pressed) {
                if (type == OGD_NODE_CHECKBOX) {
                    _toggle(node);
                    *event = (ogd_event_t){OGD_EVENT_CHANGE, node->header.id};
                } else if (type == OGD_NODE_BUTTON)
                    *event = (ogd_event_t){OGD_EVENT_ACTIVATE, node->header.id};
            }
            doc->pressed = OGD_NO_NODE;
            changed = true;
        }
    }
    doc->pointer_x = x;
    doc->pointer_y = y;
    mem_arena_temp_end(temp);
    return changed;
}

static uint32_t _previous(const uint8_t *text, uint32_t at)
{
    if (at != 0)
        while ((text[--at] & 0xc0u) == 0x80u)
            ;
    return at;
}

static uint32_t _next(const uint8_t *text, uint32_t at, uint32_t size)
{
    if (at < size)
        while (++at < size && (text[at] & 0xc0u) == 0x80u)
            ;
    return at;
}

static unsigned _encode_key(uint32_t key, uint32_t modifiers, uint8_t *bytes)
{
    bool shift = (modifiers & OGD_MOD_SHIFT) != 0;
    bool caps = (modifiers & OGD_MOD_CAPS) != 0;
    if (key < ' ' || (key >= 0x7fu && key < 0xa0u) || key > 0x10ffffu
        || (key >= 0xd800u && key <= 0xdfffu))
        return 0;
    if (key >= 'a' && key <= 'z' && shift != caps)
        key -= 'a' - 'A';
    else if (shift && key < 0x7fu) {
        const char plain[] = "1234567890`-=[]\\;',./";
        const char shifted[] = "!@#$%^&*()~_+{}|:\"<>?";
        const char *found = strchr(plain, (int) key);
        if (found != NULL)
            key = (uint32_t) shifted[found - plain];
    }
    if (key <= 0x7fu) {
        bytes[0] = (uint8_t) key;
        return 1;
    }
    unsigned count = key <= 0x7ffu ? 2u : key <= 0xffffu ? 3u : 4u;
    for (unsigned i = count - 1u; i > 0; --i) {
        bytes[i] = 0x80u | (uint8_t) (key & 0x3fu);
        key >>= 6u;
    }
    bytes[0] = (uint8_t) ((0xf0u << (4u - count)) | key);
    return count;
}

static bool _edit(
    mem_freelist_t *heap,
    ogd_document_t *doc,
    _ogd_node_t *node,
    uint32_t first,
    uint32_t end,
    const uint8_t *insert,
    unsigned count)
{
    uint32_t size = ogd_word(node->payload);
    uint32_t next = size - (end - first) + count;
    if (next > OGD_MAX_STRING_BYTES || (first == end && count == 0)
        || (node->header.flags & OGD_NODE_FLAG_READ_ONLY) != 0)
        return false;
    uint32_t data_size = (uint32_t) sizeof(ogd_text_input_data_t) + ogd_padded_size(next);
    uint8_t *payload
        = mem_freelist_alloc(heap, data_size + ogd_padded_size(node->header.label_size));
    if (payload == NULL)
        return false;
    uint8_t *data = payload + sizeof(ogd_text_input_data_t);
    const uint8_t *text = node->payload + sizeof(ogd_text_input_data_t);
    ogd_write_word(payload, next);
    memcpy(data, text, first);
    memcpy(data + first, insert, count);
    memcpy(data + first + count, text + end, size - end);
    memset(data + next, 0, ogd_padded_size(next) - next);
    memcpy(payload + data_size, node->payload + node->data_size, node->header.label_size);
    mem_freelist_free(heap, node->payload);
    node->payload = payload;
    node->data_size = data_size;
    _select(doc, first + count, false);
    return true;
}

static bool _text_key(
    mem_freelist_t *heap,
    ogd_document_t *doc,
    _ogd_node_t *node,
    gfx_rect_t inner,
    uint32_t key,
    uint32_t modifiers,
    ogd_event_t *output)
{
    bool extend = (modifiers & OGD_MOD_SHIFT) != 0, ctrl = (modifiers & OGD_MOD_CTRL) != 0;
    uint32_t first = doc->caret < doc->anchor ? doc->caret : doc->anchor;
    uint32_t end = doc->caret > doc->anchor ? doc->caret : doc->anchor;
    uint32_t size = ogd_word(node->payload);
    const uint8_t *text = node->payload + sizeof(ogd_text_input_data_t);
    switch (key) {
    case INPUT_KEY_LEFT:
        return _select(doc, !extend && first != end ? first : _previous(text, doc->caret), extend);
    case INPUT_KEY_RIGHT:
        return _select(doc, !extend && first != end ? end : _next(text, doc->caret, size), extend);
    case INPUT_KEY_HOME:
    case INPUT_KEY_END:
        if (ctrl)
            return _select(doc, key == INPUT_KEY_HOME ? 0 : size, extend);
        return _select(doc, ogd_text_navigation(doc, inner, key), extend);
    case INPUT_KEY_UP:
    case INPUT_KEY_DOWN:
        return _select(doc, ogd_text_navigation(doc, inner, key), extend);
    case 'a':
        if (ctrl) {
            bool changed = doc->anchor != 0 || doc->caret != size;
            doc->anchor = 0;
            doc->caret = size;
            return changed;
        }
        break;
    }
    if (ctrl)
        return false;
    uint8_t bytes[4] = {'\n'};
    unsigned count = 0;
    if (key == INPUT_KEY_BACKSPACE) {
        if (first == end)
            first = _previous(text, first);
    } else if (key == INPUT_KEY_DELETE) {
        if (first == end)
            end = _next(text, end, size);
    } else {
        count = key == INPUT_KEY_ENTER || key == INPUT_KEY_PAD_ENTER
                    ? (node->header.flags & OGD_NODE_FLAG_MULTILINE) != 0
                    : _encode_key(key, modifiers, bytes);
        if (count == 0)
            return false;
    }
    if (!_edit(heap, doc, node, first, end, bytes, count))
        return false;
    *output = (ogd_event_t){OGD_EVENT_CHANGE, node->header.id};
    return true;
}

static bool _tab(ogd_document_t *doc, const _ogd_box_t *boxes, bool backward)
{
    uint32_t index = doc->focus;
    for (uint32_t i = 0; i < doc->count; ++i) {
        index = backward ? (index == OGD_NO_NODE || index == 0 ? doc->count - 1u : index - 1u)
                         : (index == OGD_NO_NODE || index + 1u == doc->count ? 0 : index + 1u);
        if (boxes[index].clip.width > 0 && boxes[index].clip.height > 0 && ogd_focusable(doc, index))
            return ogd_set_focus(doc, index);
    }
    return false;
}

static bool _page(ogd_document_t *doc, const _ogd_box_t *boxes, uint32_t index, bool forward)
{
    for (; index != OGD_NO_NODE; index = ogd_parent(doc, index)) {
        const _ogd_box_t *box = boxes + index;
        if ((doc->nodes[index].header.flags & (OGD_NODE_FLAG_HIDDEN | OGD_NODE_FLAG_DISABLED)) != 0)
            return false;
        _ogd_axis_t axis = box->scroll_max[OGD_Y] > 0 ? OGD_Y : OGD_X;
        int span = axis == OGD_Y ? box->inner.height : box->inner.width;
        if (box->scroll_max[axis] != 0
            && _scroll(doc->nodes + index, box, axis, forward ? span : -span))
            return true;
    }
    return false;
}

bool ogd_document_key(
    mem_freelist_t *heap,
    mem_arena_t *scratch,
    ogd_document_t *doc,
    gfx_rect_t viewport,
    gfx_rect_t bounds,
    input_key_event_t event,
    uint32_t modifiers,
    ogd_event_t *output)
{
    if (doc == NULL)
        return false;
    uint32_t key = event.key;
    bool activate = key == ' ' || key == INPUT_KEY_ENTER || key == INPUT_KEY_PAD_ENTER;
    if (!event.pressed) {
        if (doc->key_pressed == OGD_NO_NODE || key != doc->activation_key)
            return false;
        _ogd_node_t *node = doc->nodes + doc->key_pressed;
        doc->key_pressed = OGD_NO_NODE;
        if (node->header.type == OGD_NODE_CHECKBOX) {
            _toggle(node);
            *output = (ogd_event_t){OGD_EVENT_CHANGE, node->header.id};
        } else
            *output = (ogd_event_t){OGD_EVENT_ACTIVATE, node->header.id};
        return true;
    }
    if ((modifiers & OGD_MOD_ALT) != 0)
        return false;
    uint32_t index = doc->focus;
    bool tab = key == INPUT_KEY_TAB;
    bool page = key == INPUT_KEY_PAGE_UP || key == INPUT_KEY_PAGE_DOWN;
    bool text = index != OGD_NO_NODE && doc->nodes[index].header.type == OGD_NODE_TEXT_INPUT;
    bool text_navigation = text
                           && (key == INPUT_KEY_HOME || key == INPUT_KEY_END || key == INPUT_KEY_UP
                               || key == INPUT_KEY_DOWN);
    gfx_rect_t inner = {0};
    if (tab || page || text_navigation) {
        mem_arena_temp_t temp = mem_arena_temp_begin(scratch);
        _ogd_box_t *boxes = ogd_document_layout(scratch, doc, viewport, bounds);
        if (boxes == NULL) {
            mem_arena_temp_end(temp);
            return false;
        }
        bool changed = false;
        if (tab)
            changed = _tab(doc, boxes, (modifiers & OGD_MOD_SHIFT) != 0);
        else if (page)
            changed = _page(doc, boxes, index, key == INPUT_KEY_PAGE_DOWN)
                      || _page(doc, boxes, doc->hover, key == INPUT_KEY_PAGE_DOWN)
                      || _page(doc, boxes, 0, key == INPUT_KEY_PAGE_DOWN);
        else
            inner = boxes[index].inner;
        mem_arena_temp_end(temp);
        if (!text_navigation)
            return changed;
    }
    if (index == OGD_NO_NODE)
        return false;
    _ogd_node_t *node = doc->nodes + index;
    if (text) {
        if ((key == INPUT_KEY_ENTER || key == INPUT_KEY_PAD_ENTER)
            && (node->header.flags & OGD_NODE_FLAG_MULTILINE) == 0
            && (modifiers & OGD_MOD_CTRL) == 0) {
            *output = (ogd_event_t){OGD_EVENT_ACTIVATE, node->header.id};
            return false;
        }
        return _text_key(heap, doc, node, inner, key, modifiers, output);
    }
    if (activate && (node->header.type == OGD_NODE_BUTTON || node->header.type == OGD_NODE_CHECKBOX)
        && doc->key_pressed == OGD_NO_NODE) {
        doc->key_pressed = index;
        doc->activation_key = key;
        return true;
    }
    if (node->header.type != OGD_NODE_SLIDER)
        return false;
    int64_t min = ogd_signed_word(node->payload), max = ogd_signed_word(node->payload + 4u);
    int64_t current = ogd_signed_word(node->payload + 8u);
    int64_t step = ogd_signed_word(node->payload + 12u);
    int64_t value;
    switch (key) {
    case INPUT_KEY_HOME:
        value = min;
        break;
    case INPUT_KEY_END:
        value = max;
        break;
    case INPUT_KEY_LEFT:
    case INPUT_KEY_DOWN:
        value = current - step < min ? min : current - step;
        break;
    case INPUT_KEY_RIGHT:
    case INPUT_KEY_UP:
        value = current + step > max ? max : current + step;
        break;
    default:
        return false;
    }
    if (!_commit_slider(node, value))
        return false;
    *output = (ogd_event_t){OGD_EVENT_CHANGE, node->header.id};
    return true;
}
