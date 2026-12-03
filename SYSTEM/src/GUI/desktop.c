/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#include <CORE/fs.h>

#include "internal.h"
#include <string.h>

bool gui_display_control(_desktop_t *desktop, uint32_t command, const void *input, uint32_t size)
{
    core_rsrc_result_t result;
    core_rsrc_request_t request
        = {.op = CORE_RSRC_CONTROL,
           .handle = desktop->display,
           .command = command,
           .bytes = input,
           .byte_count = size};
    return core_rsrc_call(&desktop->client, &request, &result, NULL) == CORE_OK;
}

static bool _open_device(_desktop_t *desktop, const char *path, core_rsrc_handle_t *handle)
{
    core_rsrc_result_t result;
    core_rsrc_request_t request = {.op = CORE_RSRC_OPEN, .path = path, .rights = 1};
    if (core_rsrc_call(&desktop->client, &request, &result, NULL) != CORE_OK)
        return false;
    *handle = result.handle;
    return true;
}

bool gui_desktop_open_app(
    _desktop_t *desktop, const char *path, const char *fallback_title, uint32_t *number)
{
    core_rsrc_request_t request = {.op = CORE_RSRC_OPEN, .rights = CORE_FS_RIGHT_READ, .path = path};
    core_rsrc_result_t result;
    core_status_t status = core_rsrc_call(&desktop->client, &request, &result, NULL);
    if (status == CORE_ERROR_NOT_FOUND && fallback_title != NULL)
        return gui_surface_create_native(
            &desktop->client,
            fallback_title,
            strcmp(fallback_title, "Files") == 0 ? "No files open." : "",
            number);
    if (status != CORE_OK)
        return false;
    bool launched = gui_surface_spawn(&desktop->client, result.handle, number);
    request = (core_rsrc_request_t){.op = CORE_RSRC_CLOSE, .handle = result.handle};
    core_rsrc_call(&desktop->client, &request, &result, NULL);
    return launched;
}

static bool _read_input(_desktop_t *desktop, core_rsrc_handle_t handle)
{
    core_rsrc_result_t result;
    size_t i;
    core_rsrc_request_t request
        = {.op = CORE_RSRC_CONTROL,
           .handle = handle,
           .command = INPUT_OP_READ,
           .max_bytes = UINT32_MAX};
    if (core_rsrc_call(&desktop->client, &request, &result, &desktop->frame) != CORE_OK)
        return false;
    if (handle == desktop->mouse) {
        int old_x = desktop->pointer_x, old_y = desktop->pointer_y;
        const input_mouse_event_t *events = result.bytes;
        for (i = 0;
             i < result.byte_count / sizeof(*events) && core_is_running(desktop->client.core);
             ++i)
            gui_window_input(desktop, events[i]);
        if (old_x != desktop->pointer_x || old_y != desktop->pointer_y) {
            gui_render_damage_ui(desktop, old_x, old_y, CURSOR_SIZE, CURSOR_SIZE);
            gui_render_damage_ui(
                desktop, desktop->pointer_x, desktop->pointer_y, CURSOR_SIZE, CURSOR_SIZE);
        }
    } else {
        const input_key_event_t *events = result.bytes;
        for (i = 0; i < result.byte_count / sizeof(*events); ++i)
            gui_window_key(desktop, events[i]);
    }
    return true;
}

static bool _desktop_loop(_desktop_t *desktop)
{
    core_t *core = desktop->client.core;

    while (core_is_running(core)) {
        mem_arena_reset(&desktop->frame);
        if (!_read_input(desktop, desktop->mouse) || !_read_input(desktop, desktop->keyboard))
            return !core_is_running(core);
        if (!core_is_running(core))
            break;
        uint64_t deadline = gui_surface_expire(core, hal_monotonic_ms());
        if (!gui_window_sync_surfaces(desktop))
            return false;
        gui_window_present(desktop);
        if (!gui_render_desktop(desktop))
            return false;
        core_rsrc_task_wait(&desktop->client, deadline);
    }
    return true;
}

bool gui_desktop_launch(core_t *core, const char *display_path)
{
    _desktop_t desktop;
    const display_settings_t *settings;
    size_t rows, allocation;
    core_rsrc_result_t result;
    core_rsrc_request_t request;
    bool success = false;

    if (core == NULL || display_path == NULL)
        return false;
    memset(&desktop, 0, sizeof(desktop));
    desktop.client.core = core;
    mem_arena_init(&desktop.frame, core_allocator(core));
    if (core_rsrc_task_init(&desktop.client) != CORE_OK)
        return false;
    if (!_open_device(&desktop, display_path, &desktop.display)
        || !_open_device(&desktop, INPUT_MOUSE_PATH, &desktop.mouse)
        || !_open_device(&desktop, INPUT_KEYBOARD_PATH, &desktop.keyboard))
        goto cleanup;
    request = (core_rsrc_request_t){
        .op = CORE_RSRC_CONTROL,
        .handle = desktop.display,
        .command = DISPLAY_OP_MODE_INFO,
        .max_bytes = sizeof(*settings)};
    if (core_rsrc_call(&desktop.client, &request, &result, &desktop.frame) != CORE_OK
        || result.byte_count != sizeof(*settings))
        goto cleanup;
    settings = result.bytes;
    rows = settings->height;
    if (rows == 0 || settings->pitch == 0 || settings->pitch > UINT32_MAX - sizeof(uint64_t))
        goto cleanup;
    if (settings->mode == DISPLAY_MODE_MONOCHROME) {
        uint8_t tile_h = settings->format.monochrome.tile_h;
        if (tile_h == 0)
            goto cleanup;
        rows = 1u + (rows - 1u) / tile_h;
    }
    allocation = sizeof(uint64_t) + settings->pitch;
    if (settings->pitch > (SIZE_MAX - allocation) / rows)
        goto cleanup;
    allocation += settings->pitch * rows;
    desktop.transfer = mem_alloc(core_allocator(core), allocation);
    desktop.transfer_size = allocation;
    if (desktop.transfer == NULL)
        goto cleanup;
    if (!gfx_framebuffer_init(
            &desktop.screen, settings, desktop.transfer + sizeof(uint64_t) + settings->pitch))
        goto cleanup;
    desktop.fusion_target = -1;
    desktop.hovered_menu_item = -1;
    desktop.hovered_submenu_item = -1;
    desktop.pixel_x = settings->width / 2;
    desktop.pixel_y = settings->height / 2;
    gui_window_resize_all(&desktop);
    if (gui_surface_mount(&desktop.client, desktop.screen.ui_width, desktop.screen.ui_height)
        != CORE_OK)
        goto cleanup;
    gui_desktop_open_app(&desktop, GUI_ABOUT_PATH, "Files", NULL);
    success = _desktop_loop(&desktop);
    gui_surface_unmount(core);
cleanup:
    core_rsrc_task_destroy(&desktop.client);
    mem_arena_deinit(&desktop.frame);
    mem_free(core_allocator(core), desktop.transfer, desktop.transfer_size);
    mem_free(
        core_allocator(core),
        desktop.windows,
        (size_t) desktop.window_capacity * sizeof(*desktop.windows));
    return success;
}
