/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: LGPL-3.0
 */

#include <orbit/ui.h>
#include <stdlib.h>
#include <string.h>

#define SURFACE_PATH "task://self/resources/surface"
#define TREE_PREFIX_SIZE (2u * (uint32_t) sizeof(uint32_t))
#define TREE_HEADER_SIZE (TREE_PREFIX_SIZE + (uint32_t) sizeof(ogd_tree_t))

static uint32_t _pad4(uint32_t size)
{
    return (size + 3u) & ~3u;
}

static void _set_ogd_size(ogd_semantic_size_t *out, const ui_size_t *size)
{
    if (size->kind == 1u) {
        out->type = OGD_SEMANTIC_SIZE_FIXED;
        out->value = size->value;
    } else if (size->kind == 2u) {
        out->type = OGD_SEMANTIC_SIZE_PERCENTAGE;
        out->value = size->value;
    } else {
        out->type = OGD_SEMANTIC_SIZE_AUTO;
        out->value = 0u;
    }
}

static uint32_t _node_data_size(uint32_t type)
{
    if (type == OGD_NODE_BOX)
        return sizeof(ogd_layout_data_t);
    if (type == OGD_NODE_CHECKBOX)
        return sizeof(ogd_checkbox_data_t);
    if (type == OGD_NODE_TEXT_INPUT)
        return sizeof(ogd_text_input_data_t);
    if (type == OGD_NODE_SLIDER)
        return sizeof(ogd_range_data_t);
    return 0u;
}

static bool _tree_reserve(ui_tree_t *tree, uint32_t extra)
{
    if (tree->status != ORBIT_OK)
        return false;
    if (extra > UINT32_MAX - tree->size) {
        tree->status = ORBIT_ERR_NO_MEMORY;
        return false;
    }
    uint32_t needed = tree->size + extra;
    if (needed <= tree->capacity)
        return true;
    uint32_t cap = tree->capacity != 0 ? tree->capacity : 256u;
    while (cap < needed)
        cap = cap > UINT32_MAX / 2u ? needed : cap * 2u;
    uint8_t *next = realloc(tree->data, cap);
    if (next == NULL) {
        tree->status = ORBIT_ERR_NO_MEMORY;
        return false;
    }
    tree->data = next;
    tree->capacity = cap;
    return true;
}

static void _tree_append(ui_tree_t *tree, const void *bytes, uint32_t size)
{
    if (size == 0 || !_tree_reserve(tree, size))
        return;
    memcpy(tree->data + tree->size, bytes, size);
    tree->size += size;
}

static void _tree_append_str(ui_tree_t *tree, const char *str, uint32_t len)
{
    uint32_t padded = _pad4(len);
    if (padded == 0 || !_tree_reserve(tree, padded))
        return;
    if (len != 0)
        memcpy(tree->data + tree->size, str, len);
    if (padded > len)
        memset(tree->data + tree->size + len, 0, padded - len);
    tree->size += padded;
}

static uint32_t _tree_append_node(
    ui_tree_t *tree,
    const ogd_node_t *node,
    const void *data,
    uint32_t data_size,
    const char *text,
    uint32_t text_len,
    const char *label,
    uint32_t label_len)
{
    uint32_t offset = tree->size;
    uint32_t total = (uint32_t) sizeof(*node) + data_size + _pad4(text_len) + _pad4(label_len);
    if (!_tree_reserve(tree, total))
        return 0u;
    if (tree->depth > 0) {
        ogd_node_t *parent = (ogd_node_t *) (tree->data + tree->parents[tree->depth - 1u]);
        parent->child_count++;
    }
    ogd_tree_t *header = (ogd_tree_t *) (tree->data + TREE_PREFIX_SIZE);
    header->node_count++;

    _tree_append(tree, node, sizeof(*node));
    if (data_size != 0)
        _tree_append(tree, data, data_size);
    if (text_len != 0)
        _tree_append_str(tree, text, text_len);
    if (label_len != 0)
        _tree_append_str(tree, label, label_len);
    return offset;
}

orbit_status_t ui_open(rsrc_handle_t *out_surface)
{
    return rsrc_open(SURFACE_PATH, GUI_SURFACE_RIGHT_EDIT | GUI_SURFACE_RIGHT_EVENTS, out_surface);
}

orbit_status_t ui_request_close(rsrc_handle_t surface)
{
    return rsrc_control(surface, GUI_SURFACE_OP_REQUEST_CLOSE, NULL, 0, NULL, 0, NULL);
}

orbit_status_t ui_close(rsrc_handle_t surface)
{
    orbit_status_t status = ui_request_close(surface);
    orbit_status_t close_status = rsrc_close(surface);
    return status != ORBIT_OK ? status : close_status;
}

int ui_close_requested(void)
{
    gui_surface_info_t info;
    uint32_t written = 0;
    orbit_status_t status = rsrc_describe(SURFACE_PATH, &info, sizeof(info), &written);
    if (status != ORBIT_OK)
        return (int) status;
    return (info.flags & GUI_SURFACE_CLOSE_REQUESTED) != 0 ? 1 : 0;
}

void ui_tree_init(ui_tree_t *tree)
{
    memset(tree, 0, sizeof(*tree));
    ui_tree_reset(tree);
}

void ui_tree_reset(ui_tree_t *tree)
{
    tree->size = 0;
    tree->depth = 0;
    tree->status = ORBIT_OK;
    if (!_tree_reserve(tree, TREE_HEADER_SIZE))
        return;
    memset(tree->data, 0, TREE_HEADER_SIZE);
    ogd_tree_t *header = (ogd_tree_t *) (tree->data + TREE_PREFIX_SIZE);
    header->magic = OGD_MAGIC;
    header->node_count = 0;
    tree->size = TREE_HEADER_SIZE;
}

void ui_tree_free(ui_tree_t *tree)
{
    free(tree->data);
    memset(tree, 0, sizeof(*tree));
}

void ui_box_begin(ui_tree_t *tree, const ui_box_t *box)
{
    ui_box_t empty = {0};
    if (box == NULL)
        box = &empty;
    if (tree->depth >= UI_MAX_DEPTH) {
        tree->status = ORBIT_ERR_OUT_OF_RANGE;
        return;
    }
    uint32_t label_len = box->label != NULL ? (uint32_t) strlen(box->label) : 0u;
    ogd_node_t node = {
        .type = OGD_NODE_BOX,
        .id = box->id,
        .flags = box->flags,
        .child_count = 0,
        .padding = box->padding,
        .foreground = box->foreground,
        .background = box->background,
        .border_width = box->border,
        .label_size = label_len,
    };
    _set_ogd_size(&node.width, &box->width);
    _set_ogd_size(&node.height, &box->height);
    ogd_layout_data_t data = {.gap = box->gap, .alignment = box->align};
    uint32_t offset
        = _tree_append_node(tree, &node, &data, sizeof(data), NULL, 0, box->label, label_len);
    if (tree->status == ORBIT_OK)
        tree->parents[tree->depth++] = offset;
}

void ui_box_end(ui_tree_t *tree)
{
    if (tree->depth == 0) {
        tree->status = ORBIT_ERR_INVALID_ARGUMENT;
        return;
    }
    tree->depth--;
}

void ui_text(ui_tree_t *tree, const ui_text_t *text)
{
    ui_text_t empty = {0};
    if (text == NULL)
        text = &empty;
    uint32_t label_len = text->label != NULL ? (uint32_t) strlen(text->label) : 0u;
    ogd_node_t node = {
        .type = OGD_NODE_TEXT,
        .id = text->id,
        .flags = text->flags,
        .padding = text->padding,
        .foreground = text->foreground,
        .background = text->background,
        .border_width = text->border,
        .label_size = label_len,
    };
    _set_ogd_size(&node.width, &text->width);
    _set_ogd_size(&node.height, &text->height);
    _tree_append_node(tree, &node, NULL, 0, NULL, 0, text->label, label_len);
}

void ui_button(ui_tree_t *tree, const ui_button_t *button)
{
    ui_button_t empty = {0};
    if (button == NULL)
        button = &empty;
    uint32_t label_len = button->label != NULL ? (uint32_t) strlen(button->label) : 0u;
    ogd_node_t node = {
        .type = OGD_NODE_BUTTON,
        .id = button->id,
        .flags = button->flags,
        .padding = button->padding,
        .foreground = button->foreground,
        .background = button->background,
        .border_width = button->border,
        .label_size = label_len,
    };
    _set_ogd_size(&node.width, &button->width);
    _set_ogd_size(&node.height, &button->height);
    _tree_append_node(tree, &node, NULL, 0, NULL, 0, button->label, label_len);
}

void ui_checkbox(ui_tree_t *tree, const ui_checkbox_t *checkbox)
{
    ui_checkbox_t empty = {0};
    if (checkbox == NULL)
        checkbox = &empty;
    uint32_t label_len = checkbox->label != NULL ? (uint32_t) strlen(checkbox->label) : 0u;
    ogd_node_t node = {
        .type = OGD_NODE_CHECKBOX,
        .id = checkbox->id,
        .flags = checkbox->flags,
        .padding = checkbox->padding,
        .foreground = checkbox->foreground,
        .background = checkbox->background,
        .border_width = checkbox->border,
        .label_size = label_len,
    };
    _set_ogd_size(&node.width, &checkbox->width);
    _set_ogd_size(&node.height, &checkbox->height);
    ogd_checkbox_data_t data = {.checked = checkbox->checked ? 1u : 0u};
    _tree_append_node(tree, &node, &data, sizeof(data), NULL, 0, checkbox->label, label_len);
}

void ui_text_input(ui_tree_t *tree, const ui_text_input_t *input)
{
    ui_text_input_t empty = {0};
    if (input == NULL)
        input = &empty;
    uint32_t text_len = input->text != NULL ? (uint32_t) strlen(input->text) : 0u;
    uint32_t label_len = input->label != NULL ? (uint32_t) strlen(input->label) : 0u;
    ogd_node_t node = {
        .type = OGD_NODE_TEXT_INPUT,
        .id = input->id,
        .flags = input->flags,
        .padding = input->padding,
        .foreground = input->foreground,
        .background = input->background,
        .border_width = input->border,
        .label_size = label_len,
    };
    _set_ogd_size(&node.width, &input->width);
    _set_ogd_size(&node.height, &input->height);
    ogd_text_input_data_t data = {.text_size = text_len};
    _tree_append_node(
        tree, &node, &data, sizeof(data), input->text, text_len, input->label, label_len);
}

void ui_slider(ui_tree_t *tree, const ui_slider_t *slider)
{
    ui_slider_t empty = {0};
    if (slider == NULL)
        slider = &empty;
    uint32_t label_len = slider->label != NULL ? (uint32_t) strlen(slider->label) : 0u;
    ogd_node_t node = {
        .type = OGD_NODE_SLIDER,
        .id = slider->id,
        .flags = slider->flags,
        .padding = slider->padding,
        .foreground = slider->foreground,
        .background = slider->background,
        .border_width = slider->border,
        .label_size = label_len,
    };
    _set_ogd_size(&node.width, &slider->width);
    _set_ogd_size(&node.height, &slider->height);
    ogd_range_data_t data = {
        .minimum = slider->min,
        .maximum = slider->max,
        .current = slider->value,
        .step = slider->step > 0 ? slider->step : 1,
    };
    _tree_append_node(tree, &node, &data, sizeof(data), NULL, 0, slider->label, label_len);
}

void ui_separator(ui_tree_t *tree, const ui_separator_t *separator)
{
    ui_separator_t empty = {0};
    if (separator == NULL)
        separator = &empty;
    ogd_node_t node = {
        .type = OGD_NODE_SEPARATOR,
        .id = separator->id,
        .flags = separator->flags,
        .padding = separator->padding,
        .foreground = separator->foreground,
        .background = separator->background,
        .border_width = separator->border,
    };
    _set_ogd_size(&node.width, &separator->width);
    _set_ogd_size(&node.height, &separator->height);
    _tree_append_node(tree, &node, NULL, 0, NULL, 0, NULL, 0);
}

void ui_viewport(ui_tree_t *tree, const ui_viewport_t *viewport)
{
    ui_viewport_t empty = {0};
    if (viewport == NULL)
        viewport = &empty;
    ogd_node_t node = {
        .type = OGD_NODE_VIEWPORT,
        .id = viewport->id,
        .flags = viewport->flags,
        .padding = viewport->padding,
        .foreground = viewport->foreground,
        .background = viewport->background,
        .border_width = viewport->border,
    };
    _set_ogd_size(&node.width, &viewport->width);
    _set_ogd_size(&node.height, &viewport->height);
    _tree_append_node(tree, &node, NULL, 0, NULL, 0, NULL, 0);
}

orbit_status_t ui_attach(rsrc_handle_t surface, uint32_t parent_id, uint32_t index, ui_tree_t *tree)
{
    if (tree == NULL)
        return ORBIT_ERR_INVALID_ARGUMENT;
    if (tree->status != ORBIT_OK)
        return tree->status;
    if (tree->depth != 0 || tree->size < TREE_HEADER_SIZE)
        return ORBIT_ERR_INVALID_ARGUMENT;
    uint32_t *prefix = (uint32_t *) tree->data;
    prefix[0] = parent_id;
    prefix[1] = index;
    return rsrc_control(surface, GUI_SURFACE_OP_ATTACH, tree->data, tree->size, NULL, 0, NULL);
}

orbit_status_t ui_set_root(rsrc_handle_t surface, ui_tree_t *tree)
{
    return ui_attach(surface, OGD_ANONYMOUS, OGD_APPEND, tree);
}

orbit_status_t ui_replace(rsrc_handle_t surface, uint32_t target_id, ui_tree_t *tree)
{
    if (tree == NULL)
        return ORBIT_ERR_INVALID_ARGUMENT;
    if (tree->status != ORBIT_OK)
        return tree->status;
    if (tree->depth != 0 || tree->size < TREE_HEADER_SIZE)
        return ORBIT_ERR_INVALID_ARGUMENT;
    uint32_t *prefix = (uint32_t *) tree->data;
    prefix[1] = target_id;
    return rsrc_control(
        surface,
        GUI_SURFACE_OP_REPLACE,
        tree->data + sizeof(uint32_t),
        tree->size - (uint32_t) sizeof(uint32_t),
        NULL,
        0,
        NULL);
}

orbit_status_t ui_detach(rsrc_handle_t surface, uint32_t target_id)
{
    return rsrc_control(surface, GUI_SURFACE_OP_DETACH, &target_id, sizeof(target_id), NULL, 0, NULL);
}

orbit_status_t ui_set_focus(rsrc_handle_t surface, uint32_t target_id)
{
    return rsrc_control(
        surface, GUI_SURFACE_OP_SET_FOCUS, &target_id, sizeof(target_id), NULL, 0, NULL);
}

static orbit_status_t _send_update(
    rsrc_handle_t surface,
    uint32_t fields,
    const ogd_node_t *node,
    const void *data,
    uint32_t data_size,
    const char *label,
    uint32_t label_len)
{
    uint32_t padded_label = _pad4(label_len);
    uint32_t total = (uint32_t) sizeof(uint32_t) + (uint32_t) sizeof(ogd_tree_t)
                     + (uint32_t) sizeof(*node) + data_size + padded_label;
    uint8_t *buf = malloc(total);
    if (buf == NULL)
        return ORBIT_ERR_NO_MEMORY;
    uint32_t pos = 0;
    ogd_tree_t tree = {.magic = OGD_MAGIC, .node_count = 1u};
    memcpy(buf + pos, &fields, sizeof(fields));
    pos += sizeof(fields);
    memcpy(buf + pos, &tree, sizeof(tree));
    pos += sizeof(tree);
    memcpy(buf + pos, node, sizeof(*node));
    pos += sizeof(*node);
    if (data_size != 0) {
        if (data != NULL)
            memcpy(buf + pos, data, data_size);
        else
            memset(buf + pos, 0, data_size);
        pos += data_size;
    }
    if (padded_label != 0) {
        if (label_len != 0)
            memcpy(buf + pos, label, label_len);
        if (padded_label > label_len)
            memset(buf + pos + label_len, 0, padded_label - label_len);
    }
    orbit_status_t status = rsrc_control(surface, GUI_SURFACE_OP_UPDATE, buf, total, NULL, 0, NULL);
    free(buf);
    return status;
}

orbit_status_t ui_set_label(rsrc_handle_t surface, uint32_t type, uint32_t id, const char *label)
{
    uint32_t label_len = label != NULL ? (uint32_t) strlen(label) : 0u;
    uint32_t data_size = _node_data_size(type);
    ogd_range_data_t dummy_range = {.step = 1};
    const void *dummy = type == OGD_NODE_SLIDER ? (const void *) &dummy_range : NULL;
    ogd_node_t node = {
        .type = type,
        .id = id,
        .width = {OGD_SEMANTIC_SIZE_AUTO, 0u},
        .height = {OGD_SEMANTIC_SIZE_AUTO, 0u},
        .label_size = label_len,
    };
    return _send_update(surface, OGD_UPDATE_LABEL, &node, dummy, data_size, label, label_len);
}

orbit_status_t ui_set_text(rsrc_handle_t surface, uint32_t id, const char *text)
{
    return ui_set_label(surface, OGD_NODE_TEXT, id, text);
}

orbit_status_t ui_set_button_label(rsrc_handle_t surface, uint32_t id, const char *label)
{
    return ui_set_label(surface, OGD_NODE_BUTTON, id, label);
}

orbit_status_t ui_set_range(
    rsrc_handle_t surface, uint32_t id, int32_t min, int32_t max, int32_t value, int32_t step)
{
    ogd_node_t node = {
        .type = OGD_NODE_SLIDER,
        .id = id,
        .width = {OGD_SEMANTIC_SIZE_AUTO, 0u},
        .height = {OGD_SEMANTIC_SIZE_AUTO, 0u},
    };
    ogd_range_data_t data = {
        .minimum = min,
        .maximum = max,
        .current = value,
        .step = step > 0 ? step : 1,
    };
    return _send_update(surface, OGD_UPDATE_DATA, &node, &data, sizeof(data), NULL, 0);
}

orbit_status_t ui_set_checked(rsrc_handle_t surface, uint32_t id, bool checked)
{
    ogd_node_t node = {
        .type = OGD_NODE_CHECKBOX,
        .id = id,
        .width = {OGD_SEMANTIC_SIZE_AUTO, 0u},
        .height = {OGD_SEMANTIC_SIZE_AUTO, 0u},
    };
    ogd_checkbox_data_t data = {.checked = checked ? 1u : 0u};
    return _send_update(surface, OGD_UPDATE_DATA, &node, &data, sizeof(data), NULL, 0);
}

orbit_status_t ui_set_flags(rsrc_handle_t surface, uint32_t type, uint32_t id, uint32_t flags)
{
    uint32_t data_size = _node_data_size(type);
    uint8_t dummy[16] = {0};
    if (type == OGD_NODE_SLIDER) {
        ogd_range_data_t range = {.step = 1};
        memcpy(dummy, &range, sizeof(range));
    }
    ogd_node_t node = {
        .type = type,
        .id = id,
        .flags = flags,
        .width = {OGD_SEMANTIC_SIZE_AUTO, 0u},
        .height = {OGD_SEMANTIC_SIZE_AUTO, 0u},
    };
    return _send_update(
        surface, OGD_UPDATE_FLAGS, &node, data_size != 0 ? dummy : NULL, data_size, NULL, 0);
}

orbit_status_t ui_get_text(
    rsrc_handle_t surface, uint32_t id, char *out, uint32_t capacity, uint32_t *out_len)
{
    if (out == NULL || capacity == 0)
        return ORBIT_ERR_INVALID_ARGUMENT;
    uint32_t written = 0;
    orbit_status_t status = rsrc_control(
        surface, GUI_SURFACE_OP_GET_VALUE, &id, sizeof(id), out, capacity - 1u, &written);
    if (status != ORBIT_OK)
        return status;
    out[written] = '\0';
    if (out_len != NULL)
        *out_len = written;
    return ORBIT_OK;
}

orbit_status_t ui_next_event(rsrc_handle_t surface, ogd_event_t *out_event)
{
    if (out_event == NULL)
        return ORBIT_ERR_INVALID_ARGUMENT;
    uint32_t written = 0;
    orbit_status_t status = rsrc_control(
        surface, GUI_SURFACE_OP_READ_EVENTS, NULL, 0, out_event, sizeof(*out_event), &written);
    if (status != ORBIT_OK)
        return status;
    return written == sizeof(*out_event) ? ORBIT_OK : ORBIT_ERR_INVALID_ARGUMENT;
}

orbit_status_t ui_read_events_async(rsrc_handle_t surface, rsrc_sub_t *out_sub)
{
    return rsrc_control_async(surface, GUI_SURFACE_OP_READ_EVENTS, NULL, 0, out_sub);
}

orbit_status_t ui_take_events(
    rsrc_sub_t sub, ogd_event_t *out_events, uint32_t max_events, uint32_t *out_count)
{
    if (out_events == NULL || max_events == 0 || out_count == NULL)
        return ORBIT_ERR_INVALID_ARGUMENT;
    uint32_t written = 0;
    orbit_status_t status
        = rsrc_result(sub, out_events, max_events * (uint32_t) sizeof(ogd_event_t), &written);
    if (status != ORBIT_OK)
        return status;
    if (written % (uint32_t) sizeof(ogd_event_t) != 0)
        return ORBIT_ERR_INVALID_ARGUMENT;
    *out_count = written / (uint32_t) sizeof(ogd_event_t);
    return ORBIT_OK;
}
