#include "ui.h"

#define TITLE "About ORBIT"
#define ABOUT_TEXT \
    "ORBIT is an operating system designed for simplicity and maximum portability.\n" \
    "Copyright (c) 2026, Ibrahim KAIKAA (aka. Mr.UNIX)."
#define CLOSE_TEXT "Close"

enum { CLOSE_BUTTON = 1 };

typedef struct
{
    uint32_t attach[2];
    ogd_tree_t tree;
    UI_DATA_LABEL_RECORD(ogd_layout_data_t, TITLE) root;
    UI_DATA_RECORD(ogd_layout_data_t) column;
    UI_LABEL_RECORD(TITLE) title;
    UI_LABEL_RECORD(ABOUT_TEXT) text;
    UI_LABEL_RECORD(CLOSE_TEXT) close;
} about_document_t;

static const about_document_t _document = {
    .attach = {OGD_ANONYMOUS, OGD_APPEND},
    .tree = {OGD_MAGIC, 5},
    .root = {
        .node = UI_NODE(
            OGD_NODE_BOX,
            OGD_ANONYMOUS,
            OGD_NODE_FLAG_VERTICAL | OGD_NODE_FLAG_SCROLLABLE,
            1,
            UI_PERCENT,
            UI_PERCENT,
            0,
            0,
            UI_TEXT_SIZE(TITLE)),
        .data = {0, OGD_ALIGNMENT_CENTER},
        .label = TITLE,
    },
    .column = {
        .node = UI_NODE(
            OGD_NODE_BOX,
            OGD_ANONYMOUS,
            OGD_NODE_FLAG_VERTICAL,
            3,
            UI_PERCENT,
            UI_AUTO,
            12,
            0,
            0),
        .data = {10, OGD_ALIGNMENT_CENTER},
    },
    .title = {
        .node = UI_NODE(
            OGD_NODE_TEXT,
            OGD_ANONYMOUS,
            OGD_NODE_FLAG_WRAP | OGD_NODE_FLAG_CENTER_TEXT,
            0,
            UI_AUTO,
            UI_AUTO,
            0,
            0,
            UI_TEXT_SIZE(TITLE)),
        .label = TITLE,
    },
    .text = {
        .node = UI_NODE(
            OGD_NODE_TEXT,
            OGD_ANONYMOUS,
            OGD_NODE_FLAG_WRAP,
            0,
            UI_AUTO,
            UI_AUTO,
            0,
            0,
            UI_TEXT_SIZE(ABOUT_TEXT)),
        .label = ABOUT_TEXT,
    },
    .close = {
        .node = UI_NODE(
            OGD_NODE_BUTTON,
            CLOSE_BUTTON,
            0,
            0,
            UI_AUTO,
            UI_AUTO,
            4,
            1,
            UI_TEXT_SIZE(CLOSE_TEXT)),
        .label = CLOSE_TEXT,
    },
};

static int _show_about(uint32_t surface)
{
    if (_ui_edit(surface, GUI_SURFACE_OP_ATTACH, &_document, sizeof(_document)))
        return 1;

    for (;;) {
        uint32_t event[UI_EVENT_WORDS];
        if (_ui_event(surface, event))
            return 1;
        if (event[UI_EVENT_TYPE] == OGD_EVENT_ACTIVATE && event[UI_EVENT_ID] == CLOSE_BUTTON)
            break;

        int state = _ui_close_requested();
        if (state < 0)
            return 1;
        if (state)
            break;
    }
    return _ui_close_surface(surface) != 0;
}

int main(void)
{
    uint32_t surface;
    if (_ui_open(&surface))
        return 1;
    int status = _show_about(surface);
    _ui_close_handle(surface);
    return status;
}
