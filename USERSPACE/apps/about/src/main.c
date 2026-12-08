/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#include <orbit/ui.h>

#define TITLE "About ORBIT"
#define ABOUT_TEXT \
    "ORBIT is an operating system designed for simplicity and maximum portability.\n" \
    "Copyright (c) 2026, Ibrahim KAIKAA (aka. Mr.UNIX)."

enum { CLOSE_BUTTON = 1 };

static int _show_about(rsrc_handle_t surface)
{
    orbit_status_t status = ORBIT_OK;
    ui_tree_t tree;
    UI_TREE(&tree)
    {
        UI_BOX(
            &tree,
            .flags = OGD_NODE_FLAG_VERTICAL | OGD_NODE_FLAG_SCROLLABLE,
            .width = UI_FULL,
            .height = UI_FULL,
            .align = OGD_ALIGNMENT_CENTER,
            .label = TITLE)
        {
            UI_BOX(
                &tree,
                .flags = OGD_NODE_FLAG_VERTICAL,
                .width = UI_FULL,
                .padding = 12,
                .gap = 10,
                .align = OGD_ALIGNMENT_CENTER)
            {
                UI_TEXT(
                    &tree, .flags = OGD_NODE_FLAG_WRAP | OGD_NODE_FLAG_CENTER_TEXT, .label = TITLE);
                UI_TEXT(&tree, .flags = OGD_NODE_FLAG_WRAP, .label = ABOUT_TEXT);
                UI_BUTTON(&tree, .id = CLOSE_BUTTON, .padding = 4, .border = 1, .label = "Close");
            }
        }
        status = ui_set_root(surface, &tree);
    }
    if (status != ORBIT_OK)
        return 1;

    for (;;) {
        ogd_event_t ev;
        if (ui_next_event(surface, &ev) != ORBIT_OK)
            return 1;
        if (ev.type == OGD_EVENT_ACTIVATE && ev.id == CLOSE_BUTTON)
            break;
        int closing = ui_close_requested();
        if (closing < 0)
            return 1;
        if (closing)
            break;
    }
    return ui_request_close(surface) != ORBIT_OK;
}

int main(void)
{
    rsrc_handle_t surface;
    if (ui_open(&surface) != ORBIT_OK)
        return 1;
    int status = _show_about(surface);
    rsrc_close(surface);
    return status;
}
