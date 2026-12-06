/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: LGPL-3.0
 */

#ifndef ORBIT_UI_H
#define ORBIT_UI_H

#include <GUI/ogd.h>
#include <GUI/surface.h>
#include <orbit/rsrc.h>
#include <stdbool.h>
#include <stdint.h>

#define UI_MAX_DEPTH 64u

typedef struct
{
    uint32_t kind;
    uint32_t value;
} ui_size_t;

#define UI_AUTO {0u, 0u}
#define UI_PX(n) {1u, (uint32_t) (n)}
#define UI_PCT(n) {2u, (uint32_t) (n)}
#define UI_FULL UI_PCT(100u)

typedef struct
{
    uint32_t id;
    uint32_t flags;
    ui_size_t width;
    ui_size_t height;
    uint32_t padding;
    uint32_t foreground;
    uint32_t background;
    uint32_t border;
    uint32_t gap;
    uint32_t align;
    const char *label;
} ui_box_t;

typedef struct
{
    uint32_t id;
    uint32_t flags;
    ui_size_t width;
    ui_size_t height;
    uint32_t padding;
    uint32_t foreground;
    uint32_t background;
    uint32_t border;
    const char *label;
} ui_text_t;

typedef struct
{
    uint32_t id;
    uint32_t flags;
    ui_size_t width;
    ui_size_t height;
    uint32_t padding;
    uint32_t foreground;
    uint32_t background;
    uint32_t border;
    const char *label;
} ui_button_t;

typedef struct
{
    uint32_t id;
    uint32_t flags;
    ui_size_t width;
    ui_size_t height;
    uint32_t padding;
    uint32_t foreground;
    uint32_t background;
    uint32_t border;
    bool checked;
    const char *label;
} ui_checkbox_t;

typedef struct
{
    uint32_t id;
    uint32_t flags;
    ui_size_t width;
    ui_size_t height;
    uint32_t padding;
    uint32_t foreground;
    uint32_t background;
    uint32_t border;
    const char *text;
    const char *label;
} ui_text_input_t;

typedef struct
{
    uint32_t id;
    uint32_t flags;
    ui_size_t width;
    ui_size_t height;
    uint32_t padding;
    uint32_t foreground;
    uint32_t background;
    uint32_t border;
    int32_t min;
    int32_t max;
    int32_t value;
    int32_t step;
    const char *label;
} ui_slider_t;

typedef struct
{
    uint32_t id;
    uint32_t flags;
    ui_size_t width;
    ui_size_t height;
    uint32_t padding;
    uint32_t foreground;
    uint32_t background;
    uint32_t border;
} ui_separator_t;

typedef struct
{
    uint32_t id;
    uint32_t flags;
    ui_size_t width;
    ui_size_t height;
    uint32_t padding;
    uint32_t foreground;
    uint32_t background;
    uint32_t border;
} ui_viewport_t;

typedef struct
{
    uint8_t *data;
    uint32_t size;
    uint32_t capacity;
    uint32_t parents[UI_MAX_DEPTH];
    uint32_t depth;
    orbit_status_t status;
} ui_tree_t;

orbit_status_t ui_open(rsrc_handle_t *out_surface);
orbit_status_t ui_close(rsrc_handle_t surface);
orbit_status_t ui_request_close(rsrc_handle_t surface);
int ui_close_requested(void);

void ui_tree_init(ui_tree_t *tree);
void ui_tree_reset(ui_tree_t *tree);
void ui_tree_free(ui_tree_t *tree);

void ui_box_begin(ui_tree_t *tree, const ui_box_t *box);
void ui_box_end(ui_tree_t *tree);
void ui_text(ui_tree_t *tree, const ui_text_t *text);
void ui_button(ui_tree_t *tree, const ui_button_t *button);
void ui_checkbox(ui_tree_t *tree, const ui_checkbox_t *checkbox);
void ui_text_input(ui_tree_t *tree, const ui_text_input_t *input);
void ui_slider(ui_tree_t *tree, const ui_slider_t *slider);
void ui_separator(ui_tree_t *tree, const ui_separator_t *separator);
void ui_viewport(ui_tree_t *tree, const ui_viewport_t *viewport);

orbit_status_t ui_set_root(rsrc_handle_t surface, ui_tree_t *tree);
orbit_status_t ui_attach(rsrc_handle_t surface, uint32_t parent_id, uint32_t index, ui_tree_t *tree);
orbit_status_t ui_replace(rsrc_handle_t surface, uint32_t target_id, ui_tree_t *tree);
orbit_status_t ui_detach(rsrc_handle_t surface, uint32_t target_id);
orbit_status_t ui_set_focus(rsrc_handle_t surface, uint32_t target_id);

orbit_status_t ui_set_label(rsrc_handle_t surface, uint32_t type, uint32_t id, const char *label);
orbit_status_t ui_set_text(rsrc_handle_t surface, uint32_t id, const char *text);
orbit_status_t ui_set_button_label(rsrc_handle_t surface, uint32_t id, const char *label);
orbit_status_t ui_set_range(
    rsrc_handle_t surface, uint32_t id, int32_t min, int32_t max, int32_t value, int32_t step);
orbit_status_t ui_set_checked(rsrc_handle_t surface, uint32_t id, bool checked);
orbit_status_t ui_set_flags(rsrc_handle_t surface, uint32_t type, uint32_t id, uint32_t flags);
orbit_status_t ui_get_text(
    rsrc_handle_t surface, uint32_t id, char *out, uint32_t capacity, uint32_t *out_len);

orbit_status_t ui_next_event(rsrc_handle_t surface, ogd_event_t *out_event);
orbit_status_t ui_read_events_async(rsrc_handle_t surface, rsrc_sub_t *out_sub);
orbit_status_t ui_take_events(
    rsrc_sub_t sub, ogd_event_t *out_events, uint32_t max_events, uint32_t *out_count);

#define UI_TREE(tree) \
    for (int _ui_once = (ui_tree_init(tree), 1); _ui_once; _ui_once = 0, ui_tree_free(tree))

#define UI_BOX(tree, ...) \
    for (int _ui_once = (ui_box_begin((tree), &(ui_box_t) {__VA_ARGS__}), 1); _ui_once; \
         _ui_once = 0, ui_box_end(tree))

#define UI_TEXT(tree, ...) ui_text((tree), &(ui_text_t) {__VA_ARGS__})
#define UI_BUTTON(tree, ...) ui_button((tree), &(ui_button_t) {__VA_ARGS__})
#define UI_CHECKBOX(tree, ...) ui_checkbox((tree), &(ui_checkbox_t) {__VA_ARGS__})
#define UI_TEXT_INPUT(tree, ...) ui_text_input((tree), &(ui_text_input_t) {__VA_ARGS__})
#define UI_SLIDER(tree, ...) ui_slider((tree), &(ui_slider_t) {__VA_ARGS__})
#define UI_SEPARATOR(tree, ...) ui_separator((tree), &(ui_separator_t) {__VA_ARGS__})
#define UI_VIEWPORT(tree, ...) ui_viewport((tree), &(ui_viewport_t) {__VA_ARGS__})

#endif
