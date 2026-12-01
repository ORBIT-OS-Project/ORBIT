/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#ifndef GUI_OGD_H
#define GUI_OGD_H

#include <stdint.h>

#define OGD_MAGIC 0xfdfd0001u
#define OGD_APPEND UINT32_MAX
#define OGD_ANONYMOUS 0u

typedef struct
{
    uint32_t magic;
    uint32_t node_count;
} ogd_tree_t;

enum {
    OGD_SEMANTIC_SIZE_FIXED = 0x00,
    OGD_SEMANTIC_SIZE_PERCENTAGE = 0x01,
    OGD_SEMANTIC_SIZE_CHILDREN_SUM = 0x02,
    OGD_SEMANTIC_SIZE_TEXT = 0x03,
};

typedef struct
{
    uint32_t type;
    uint32_t value;
    uint32_t strictness;
} ogd_semantic_size_t;

enum {
    OGD_NODE_COLUMN = 0x01,
    OGD_NODE_ROW,
    OGD_NODE_CONTAINER,
    OGD_NODE_TEXT,
    OGD_NODE_BUTTON,
    OGD_NODE_CHECKBOX,
    OGD_NODE_TEXT_INPUT,
    OGD_NODE_SLIDER,
    OGD_NODE_PROGRESS,
    OGD_NODE_SEPARATOR,
};

enum {
    OGD_NODE_FLAG_HIDDEN = 1u << 0,
    OGD_NODE_FLAG_DISABLED = 1u << 1,
    OGD_NODE_FLAG_WRAP = 1u << 2,
    OGD_NODE_FLAG_READ_ONLY = 1u << 3,
    OGD_NODE_FLAG_PASSWORD = 1u << 4,
    OGD_NODE_FLAG_VERTICAL = 1u << 5,
    OGD_NODE_FLAG_SCROLLABLE = 1u << 6,
    OGD_NODE_FLAG_MULTILINE = 1u << 7,
    OGD_NODE_FLAG_CENTER_TEXT = 1u << 8,
};

enum {
    OGD_ALIGNMENT_START = 0,
    OGD_ALIGNMENT_CENTER = 1,
    OGD_ALIGNMENT_END = 2,
    OGD_ALIGNMENT_STRETCH = 3,
};

enum {
    OGD_COLOR_DEFAULT = 0,
    OGD_COLOR_SURFACE = 1,
    OGD_COLOR_TEXT = 2,
    OGD_COLOR_ACCENT = 3,
    OGD_COLOR_MUTED = 4,
    OGD_COLOR_OUTLINE = 5,
};

typedef struct
{
    uint32_t type;
    uint32_t id;
    uint32_t flags;
    uint32_t child_count;
    ogd_semantic_size_t width;
    ogd_semantic_size_t height;
    uint32_t padding;
    uint32_t foreground;
    uint32_t background;
    uint32_t border_width;
    uint32_t label_size;
} ogd_node_t;

typedef struct
{
    uint32_t gap;
    uint32_t alignment;
} ogd_layout_data_t;

typedef struct
{
    uint32_t alignment;
} ogd_container_data_t;

typedef struct
{
    uint32_t checked;
} ogd_checkbox_data_t;

typedef struct
{
    uint32_t text_size;
} ogd_text_input_data_t;

typedef struct
{
    int32_t minimum;
    int32_t maximum;
    int32_t current;
    int32_t step;
} ogd_range_data_t;

enum {
    OGD_UPDATE_FLAGS = 1u << 0,
    OGD_UPDATE_LABEL = 1u << 1,
    OGD_UPDATE_DATA = 1u << 2,
    OGD_UPDATE_WIDTH = 1u << 3,
    OGD_UPDATE_HEIGHT = 1u << 4,
    OGD_UPDATE_PADDING = 1u << 5,
    OGD_UPDATE_FOREGROUND = 1u << 6,
    OGD_UPDATE_BACKGROUND = 1u << 7,
    OGD_UPDATE_BORDER_WIDTH = 1u << 8,
};

enum {
    OGD_EVENT_ACTIVATE = 1,
    OGD_EVENT_CHANGE,
    OGD_EVENT_FOCUS_IN,
    OGD_EVENT_FOCUS_OUT,
    OGD_EVENT_STATE,
    OGD_EVENT_OVERFLOW,
};

typedef struct
{
    uint32_t type, id;
} ogd_event_t;

#endif
