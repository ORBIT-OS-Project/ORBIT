/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#include "canvas.h"
#include "files.h"
#include "fs.h"
#include "path.h"
#include <orbit/ui.h>
#include <stdbool.h>
#include <string.h>

typedef struct
{
    rsrc_handle_t surface;
    canvas_t canvas;
    char cwd[PATH_CAP];
    char status[STATUS_CAP];
    files_entry_t entries[MAX_ENTRIES];
    uint32_t entry_count;
    bool truncated;
    int32_t selected;
} files_app_t;

static files_app_t _app;

static void _set_status(const char *msg)
{
    strbuf_t buf;
    strbuf_init(&buf, _app.status, sizeof(_app.status));
    strbuf_puts(&buf, msg);
}

static void _set_status_action(const char *prefix, const char *target, orbit_status_t status)
{
    strbuf_t buf;
    strbuf_init(&buf, _app.status, sizeof(_app.status));
    strbuf_puts(&buf, prefix);
    if (target != NULL && target[0] != '\0') {
        strbuf_puts(&buf, " ");
        strbuf_puts(&buf, target);
    }
    if (status != ORBIT_OK) {
        strbuf_puts(&buf, ": ");
        strbuf_puts(&buf, fs_status_message(status));
    }
}

static void _update_default_status(void)
{
    strbuf_t buf;
    strbuf_init(&buf, _app.status, sizeof(_app.status));
    if (_app.selected >= 0 && (uint32_t) _app.selected < _app.entry_count) {
        const files_entry_t *entry = &_app.entries[_app.selected];
        strbuf_puts(&buf, entry->name);
        if (entry->kind == FS_KIND_DIR) {
            strbuf_puts(&buf, " (Folder, ");
            strbuf_put_u64(&buf, entry->child_count);
            strbuf_puts(&buf, entry->child_count == 1u ? " item)" : " items)");
        } else {
            char size_str[32];
            format_size(entry->size, size_str, sizeof(size_str));
            strbuf_puts(&buf, path_is_app(entry->name) ? " (Application, " : " (File, ");
            strbuf_puts(&buf, size_str);
            strbuf_puts(&buf, ")");
        }
        return;
    }

    strbuf_put_u64(&buf, _app.entry_count);
    strbuf_puts(&buf, _app.entry_count == 1u ? " item in " : " items in ");
    strbuf_puts(&buf, _app.cwd);
    if (_app.truncated)
        strbuf_puts(&buf, " (truncated)");
}

static void _open_directory(const char *path)
{
    uint32_t count = 0;
    bool truncated = false;
    const char *error_prefix = NULL;
    orbit_status_t status
        = fs_load_directory(path, _app.entries, MAX_ENTRIES, &count, &truncated, &error_prefix);
    if (status != ORBIT_OK) {
        _set_status_action(error_prefix, path, status);
        return;
    }

    if (path != _app.cwd)
        strcpy(_app.cwd, path);
    _app.entry_count = count;
    _app.truncated = truncated;
    _app.selected = -1;
    canvas_layout(&_app.canvas, _app.entries, _app.entry_count);
    _update_default_status();
}

static bool _activate_entry(uint32_t idx)
{
    if (idx >= _app.entry_count)
        return false;
    const files_entry_t *entry = &_app.entries[idx];
    if (entry->kind == FS_KIND_DIR) {
        char next_path[PATH_CAP];
        if (path_join(_app.cwd, entry->name, next_path, sizeof(next_path)))
            _open_directory(next_path);
        else
            _set_status("Path too long");
        return true;
    }
    if (path_is_app(entry->name)) {
        const char *error_prefix = NULL;
        orbit_status_t status = fs_launch_app(_app.cwd, entry->name, &error_prefix);
        if (status == ORBIT_OK)
            _set_status_action("Launched", entry->name, ORBIT_OK);
        else if (error_prefix == NULL)
            _set_status("Path too long");
        else
            _set_status_action(error_prefix, entry->name, status);
        ui_set_text(_app.surface, ID_STATUS, _app.status);
    }
    return false;
}

static void _build_document(ui_tree_t *tree)
{
    uint32_t up_flags = path_is_root(_app.cwd) ? OGD_NODE_FLAG_DISABLED : 0u;

    UI_BOX(
        tree,
        .flags = OGD_NODE_FLAG_VERTICAL,
        .width = UI_FULL,
        .height = UI_FULL,
        .padding = 6,
        .gap = 5,
        .align = OGD_ALIGNMENT_STRETCH,
        .label = APP_TITLE)
    {
        UI_BOX(tree, .width = UI_FULL, .gap = 4, .align = OGD_ALIGNMENT_CENTER)
        {
            UI_BUTTON(tree, .id = ID_UP, .flags = up_flags, .padding = 2, .border = 1, .label = "Up");
            UI_BUTTON(tree, .id = ID_REFRESH, .padding = 2, .border = 1, .label = "Refresh");
            UI_TEXT_INPUT(
                tree, .id = ID_PATH_INPUT, .width = UI_FULL, .height = UI_PX(27), .text = _app.cwd);
            UI_BUTTON(tree, .id = ID_GO, .padding = 2, .border = 1, .label = "Go");
        }

        UI_VIEWPORT(tree, .id = ID_CANVAS, .width = UI_FULL, .height = UI_FULL, .border = 1);

        UI_TEXT(
            tree,
            .id = ID_STATUS,
            .flags = OGD_NODE_FLAG_WRAP,
            .width = UI_FULL,
            .label = _app.status);
    }
}

static orbit_status_t _render_ui(bool initial)
{
    orbit_status_t status = ORBIT_OK;
    ui_tree_t tree;
    UI_TREE(&tree)
    {
        _build_document(&tree);
        status = initial ? ui_set_root(_app.surface, &tree)
                         : ui_replace(_app.surface, OGD_ANONYMOUS, &tree);
    }
    return status;
}

static void _navigate_from_input(void)
{
    char raw[PATH_CAP];
    char normalized[PATH_CAP];
    uint32_t len = 0;
    if (ui_get_text(_app.surface, ID_PATH_INPUT, raw, sizeof(raw), &len) != ORBIT_OK)
        return;
    if (!path_normalize(raw, normalized, sizeof(normalized))) {
        _set_status("Path must start with file://");
        return;
    }
    _open_directory(normalized);
}

static void _handle_canvas_pointer(const ogd_pointer_event_t *ptr)
{
    if (ptr->kind != OGD_POINTER_EVENT_PRESS)
        return;
    int32_t idx = canvas_hit_test(
        &_app.canvas, _app.entries, _app.entry_count, _app.selected, ptr->x, ptr->y);
    if (idx >= 0 && ptr->clicks >= 2u) {
        _app.selected = idx;
        if (_activate_entry((uint32_t) idx))
            _render_ui(false);
        return;
    }
    if (_app.selected != idx) {
        _app.selected = idx;
        _update_default_status();
        ui_set_text(_app.surface, ID_STATUS, _app.status);
        canvas_render(&_app.canvas, _app.entries, _app.entry_count, _app.selected);
    }
}

static int _handle_event(const ogd_event_t *ev)
{
    if (ev->type == OGD_EVENT_STATE) {
        if ((ev->data.state.flags & GUI_SURFACE_CLOSE_REQUESTED) != 0)
            return 1;
        if ((ev->data.state.flags & GUI_SURFACE_VISIBLE) != 0 && _app.canvas.has_expose)
            canvas_render(&_app.canvas, _app.entries, _app.entry_count, _app.selected);
        return 0;
    }
    if (ev->type == OGD_EVENT_OVERFLOW) {
        if (ui_close_requested() != 0)
            return 1;
        _render_ui(false);
        return 0;
    }
    if (ev->type == OGD_EVENT_EXPOSE) {
        if (ev->id == ID_CANVAS) {
            if (canvas_set_expose(&_app.canvas, &ev->data.expose))
                canvas_layout(&_app.canvas, _app.entries, _app.entry_count);
            canvas_render(&_app.canvas, _app.entries, _app.entry_count, _app.selected);
        }
        return 0;
    }
    if (ev->type == OGD_EVENT_POINTER) {
        if (ev->id == ID_CANVAS)
            _handle_canvas_pointer(&ev->data.pointer);
        return 0;
    }
    if (ev->type != OGD_EVENT_ACTIVATE)
        return 0;

    if (ev->id == ID_UP) {
        char parent[PATH_CAP];
        if (path_parent(_app.cwd, parent, sizeof(parent)))
            _open_directory(parent);
    } else if (ev->id == ID_REFRESH) {
        _open_directory(_app.cwd);
    } else if (ev->id == ID_GO || ev->id == ID_PATH_INPUT) {
        _navigate_from_input();
    } else {
        return 0;
    }
    _render_ui(false);
    return 0;
}

static int _run(rsrc_handle_t surface)
{
    memset(&_app, 0, sizeof(_app));
    _app.surface = surface;
    _app.selected = -1;
    canvas_init(&_app.canvas, surface);

    strcpy(_app.cwd, ROOT_PATH);
    _open_directory(_app.cwd);

    int exit_code = 1;
    if (_render_ui(true) == ORBIT_OK) {
        for (;;) {
            ogd_event_t ev;
            if (ui_next_event(surface, &ev) != ORBIT_OK)
                break;
            if (_handle_event(&ev) != 0) {
                exit_code = ui_request_close(surface) != ORBIT_OK;
                break;
            }
            int closing = ui_close_requested();
            if (closing < 0)
                break;
            if (closing) {
                exit_code = ui_request_close(surface) != ORBIT_OK;
                break;
            }
        }
    }

    canvas_free(&_app.canvas);
    return exit_code;
}

int main(void)
{
    rsrc_handle_t surface;
    if (ui_open(&surface) != ORBIT_OK)
        return 1;
    int status = _run(surface);
    rsrc_close(surface);
    return status;
}
