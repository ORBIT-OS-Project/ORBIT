#include "ui.h"

#define DEMO_TITLE "GUI Demo"
#define PROJECT_TITLE "Project"
#define REVIEW_TITLE "Readiness"
#define NAME_TEXT "Name"
#define NOTES_TEXT "Notes"
#define COMPLETION_TEXT "Completion"
#define REVIEWED_TEXT "Reviewed"
#define SUBMIT_TEXT "Submit"
#define RESET_TEXT "Reset"
#define DRAFT_TEXT "Draft"
#define REVIEW_REQUIRED "Mark the project as reviewed."

enum {
    NAME_INPUT = 1,
    NOTES_INPUT,
    COMPLETION,
    COMPLETION_METER,
    REVIEWED,
    STATUS_LABEL,
    SUBMIT,
    RESET,
    TEXT_CAPACITY = 4096,
    STATUS_CAPACITY = UI_PAD(UI_TEXT_SIZE(REVIEW_REQUIRED)),
};

#define METER_NODE \
    UI_NODE(OGD_NODE_PROGRESS, COMPLETION_METER, 0, 0, UI_PERCENT, UI_FIXED(14), 0, 0, 0)
#define METER_RANGE {0, 100, 35, 1}
#define STATUS_NODE(size) \
    UI_NODE(OGD_NODE_TEXT, STATUS_LABEL, 0, 0, UI_PERCENT, UI_TEXT(100), 0, 0, size)

typedef struct
{
    uint32_t attach[2];
    ogd_tree_t tree;
    UI_DATA_LABEL_RECORD(ogd_container_data_t, DEMO_TITLE) root;
    UI_DATA_RECORD(ogd_layout_data_t) demo_column;
    UI_DATA_RECORD(ogd_layout_data_t) panels_row;
    UI_DATA_LABEL_RECORD(ogd_container_data_t, PROJECT_TITLE) project_panel;
    UI_DATA_RECORD(ogd_layout_data_t) project_column;
    UI_LABEL_RECORD(NAME_TEXT) name_label;
    UI_DATA_RECORD(ogd_text_input_data_t) name_input;
    UI_LABEL_RECORD(NOTES_TEXT) notes_label;
    UI_DATA_RECORD(ogd_text_input_data_t) notes_input;
    UI_DATA_LABEL_RECORD(ogd_container_data_t, REVIEW_TITLE) review_panel;
    UI_DATA_RECORD(ogd_layout_data_t) review_column;
    UI_LABEL_RECORD(COMPLETION_TEXT) completion_label;
    UI_DATA_RECORD(ogd_range_data_t) completion_slider;
    UI_DATA_RECORD(ogd_range_data_t) completion_meter;
    ogd_node_t review_separator;
    UI_DATA_LABEL_RECORD(ogd_checkbox_data_t, REVIEWED_TEXT) reviewed_checkbox;
    ogd_node_t footer_separator;
    UI_DATA_RECORD(ogd_layout_data_t) actions_row;
    UI_LABEL_RECORD(SUBMIT_TEXT) submit_button;
    UI_LABEL_RECORD(RESET_TEXT) reset_button;
    UI_LABEL_RECORD(DRAFT_TEXT) status_label;
} demo_document_t;

static demo_document_t _document = {
    .attach = {OGD_ANONYMOUS, OGD_APPEND},
    .tree = {OGD_MAGIC, 21},
    .root = {
        .node = UI_NODE(OGD_NODE_CONTAINER, OGD_ANONYMOUS, OGD_NODE_FLAG_SCROLLABLE, 1, UI_PERCENT, UI_PERCENT, 0, 0, UI_TEXT_SIZE(DEMO_TITLE)),
        .data = {OGD_ALIGNMENT_CENTER},
        .label = DEMO_TITLE,
    },
    .demo_column = {
        .node = UI_NODE(OGD_NODE_COLUMN, OGD_ANONYMOUS, 0, 3, UI_FIXED(448), UI_CHILDREN, 10, 0, 0),
        .data = {10, OGD_ALIGNMENT_START},
    },
    .panels_row = {
        .node = UI_NODE(OGD_NODE_ROW, OGD_ANONYMOUS, 0, 2, UI_PERCENT, UI_CHILDREN, 0, 0, 0),
        .data = {12, OGD_ALIGNMENT_START},
    },
    .project_panel = {
        .node = UI_NODE(OGD_NODE_CONTAINER, OGD_ANONYMOUS, 0, 1, UI_FIXED(226), UI_FIXED(174), 10, 1, UI_TEXT_SIZE(PROJECT_TITLE)),
        .data = {OGD_ALIGNMENT_START},
        .label = PROJECT_TITLE,
    },
    .project_column = {
        .node = UI_NODE(OGD_NODE_COLUMN, OGD_ANONYMOUS, 0, 4, UI_PERCENT, UI_CHILDREN, 0, 0, 0),
        .data = {5, OGD_ALIGNMENT_START},
    },
    .name_label = {
        .node = UI_NODE(OGD_NODE_TEXT, OGD_ANONYMOUS, 0, 0, UI_PERCENT, UI_TEXT(100), 0, 0, UI_TEXT_SIZE(NAME_TEXT)),
        .label = NAME_TEXT,
    },
    .name_input = {
        .node = UI_NODE(OGD_NODE_TEXT_INPUT, NAME_INPUT, 0, 0, UI_PERCENT, UI_FIXED(25), 0, 0, 0),
        .data = {0},
    },
    .notes_label = {
        .node = UI_NODE(OGD_NODE_TEXT, OGD_ANONYMOUS, 0, 0, UI_PERCENT, UI_TEXT(100), 0, 0, UI_TEXT_SIZE(NOTES_TEXT)),
        .label = NOTES_TEXT,
    },
    .notes_input = {
        .node = UI_NODE(OGD_NODE_TEXT_INPUT, NOTES_INPUT, OGD_NODE_FLAG_WRAP | OGD_NODE_FLAG_MULTILINE, 0, UI_PERCENT, UI_FIXED(57), 0, 0, 0),
        .data = {0},
    },
    .review_panel = {
        .node = UI_NODE(OGD_NODE_CONTAINER, OGD_ANONYMOUS, 0, 1, UI_FIXED(190), UI_FIXED(174), 10, 1, UI_TEXT_SIZE(REVIEW_TITLE)),
        .data = {OGD_ALIGNMENT_START},
        .label = REVIEW_TITLE,
    },
    .review_column = {
        .node = UI_NODE(OGD_NODE_COLUMN, OGD_ANONYMOUS, 0, 5, UI_PERCENT, UI_CHILDREN, 0, 0, 0),
        .data = {6, OGD_ALIGNMENT_START},
    },
    .completion_label = {
        .node = UI_NODE(OGD_NODE_TEXT, OGD_ANONYMOUS, 0, 0, UI_PERCENT, UI_TEXT(100), 0, 0, UI_TEXT_SIZE(COMPLETION_TEXT)),
        .label = COMPLETION_TEXT,
    },
    .completion_slider = {
        .node = UI_NODE(OGD_NODE_SLIDER, COMPLETION, 0, 0, UI_PERCENT, UI_FIXED(19), 0, 0, 0),
        .data = {0, 100, 35, 1},
    },
    .completion_meter = {
        .node = METER_NODE,
        .data = METER_RANGE,
    },
    .review_separator = UI_NODE(OGD_NODE_SEPARATOR, OGD_ANONYMOUS, 0, 0, UI_PERCENT, UI_FIXED(1), 0, 0, 0),
    .reviewed_checkbox = {
        .node = UI_NODE(OGD_NODE_CHECKBOX, REVIEWED, 0, 0, UI_TEXT(100), UI_TEXT(100), 0, 0, UI_TEXT_SIZE(REVIEWED_TEXT)),
        .data = {0},
        .label = REVIEWED_TEXT,
    },
    .footer_separator = UI_NODE(OGD_NODE_SEPARATOR, OGD_ANONYMOUS, 0, 0, UI_PERCENT, UI_FIXED(1), 0, 0, 0),
    .actions_row = {
        .node = UI_NODE(OGD_NODE_ROW, OGD_ANONYMOUS, 0, 3, UI_PERCENT, UI_CHILDREN, 0, 0, 0),
        .data = {10, OGD_ALIGNMENT_CENTER},
    },
    .submit_button = {
        .node = UI_NODE(OGD_NODE_BUTTON, SUBMIT, 0, 0, UI_TEXT(100), UI_TEXT(100), 3, 1, UI_TEXT_SIZE(SUBMIT_TEXT)),
        .label = SUBMIT_TEXT,
    },
    .reset_button = {
        .node = UI_NODE(OGD_NODE_BUTTON, RESET, 0, 0, UI_TEXT(100), UI_TEXT(100), 3, 1, UI_TEXT_SIZE(RESET_TEXT)),
        .label = RESET_TEXT,
    },
    .status_label = {
        .node = STATUS_NODE(UI_TEXT_SIZE(DRAFT_TEXT)),
        .label = DRAFT_TEXT,
    },
};

typedef struct
{
    uint32_t fields;
    ogd_tree_t tree;
    ogd_node_t node;
    ogd_range_data_t range;
} meter_update_t;

typedef struct
{
    uint32_t fields;
    ogd_tree_t tree;
    ogd_node_t node;
} status_update_t;

enum {
    METER_VALUE_OFFSET = offsetof(meter_update_t, range.current),
    RANGE_VALUE = offsetof(ogd_range_data_t, current) / sizeof(uint32_t),
    STATUS_LENGTH = offsetof(status_update_t, node.label_size) / sizeof(uint32_t),
};

static meter_update_t _meter_update = {
    .fields = OGD_UPDATE_DATA,
    .tree = {OGD_MAGIC, 1},
    .node = METER_NODE,
    .range = METER_RANGE,
};

static const status_update_t _status_update = {
    .fields = OGD_UPDATE_LABEL,
    .tree = {OGD_MAGIC, 1},
    .node = STATUS_NODE(0),
};

static int _get_value(
    uint32_t surface, uint32_t id, uint32_t *value, uint32_t capacity, uint32_t *size)
{
    return _ui_control(surface, GUI_SURFACE_OP_GET_VALUE, &id, sizeof(id), value, capacity, size);
}

static int _get_completion(uint32_t surface, uint32_t *current)
{
    uint32_t value[sizeof(ogd_range_data_t) / sizeof(uint32_t)];
    uint32_t size;
    int status = _get_value(surface, COMPLETION, value, sizeof(value), &size);
    if (status)
        return status;
    if (size != sizeof(value))
        return -1;
    *current = value[RANGE_VALUE];
    return 0;
}

static int _refresh_meter(uint32_t surface)
{
    uint32_t current;
    int status = _get_completion(surface, &current);
    if (status)
        return status;
    int32_t *meter_value = (int32_t *) ((char *) &_meter_update + METER_VALUE_OFFSET);
    *meter_value = (int32_t) current;
    return _ui_edit(surface, GUI_SURFACE_OP_UPDATE, &_meter_update, sizeof(_meter_update));
}

static int _show_status(uint32_t surface, const char *text, uint32_t size)
{
    uint32_t message[(sizeof(_status_update) + STATUS_CAPACITY) / sizeof(uint32_t)] = {0};
    if (size > STATUS_CAPACITY)
        return -1;

    char *bytes = (char *) message;
    const char *header = (const char *) &_status_update;
    for (uint32_t i = 0; i < sizeof(_status_update); i++)
        bytes[i] = header[i];
    for (uint32_t i = 0; i < size; i++)
        bytes[sizeof(_status_update) + i] = text[i];
    message[STATUS_LENGTH] = size;
    return _ui_edit(surface, GUI_SURFACE_OP_UPDATE, message, sizeof(_status_update) + UI_PAD(size));
}

#define SHOW_STATUS(surface, text) _show_status(surface, text, UI_TEXT_SIZE(text))

static int _submit(uint32_t surface, uint32_t *text_buffer)
{
    uint32_t size;
    int status = _get_value(surface, NAME_INPUT, text_buffer, TEXT_CAPACITY, &size);
    if (status)
        return status;
    if (!size)
        return SHOW_STATUS(surface, "Enter a project name.");

    uint32_t completion;
    status = _get_completion(surface, &completion);
    if (status)
        return status;
    if (completion != 100)
        return SHOW_STATUS(surface, "Set completion to 100%.");

    uint32_t reviewed;
    status = _get_value(surface, REVIEWED, &reviewed, sizeof(reviewed), &size);
    if (status)
        return status;
    if (size != sizeof(reviewed))
        return -1;
    if (!reviewed)
        return SHOW_STATUS(surface, REVIEW_REQUIRED);
    return SHOW_STATUS(surface, "Project is ready.");
}

static int _run_demo(uint32_t surface)
{
    if (_ui_edit(surface, GUI_SURFACE_OP_ATTACH, &_document, sizeof(_document)))
        return 1;

    uint32_t *replace = (uint32_t *) &_document + 1;
    *replace = OGD_ANONYMOUS;
    uint32_t text_buffer[TEXT_CAPACITY / sizeof(uint32_t)];

    for (;;) {
        uint32_t event[UI_EVENT_WORDS];
        if (_ui_event(surface, event))
            return 1;
        uint32_t type = event[UI_EVENT_TYPE];
        uint32_t id = event[UI_EVENT_ID];
        int status = 0;

        if (type == OGD_EVENT_CHANGE && id == COMPLETION) {
            status = _refresh_meter(surface);
        } else if (type == OGD_EVENT_STATE || type == OGD_EVENT_OVERFLOW) {
            int state = _ui_close_requested();
            if (state < 0)
                return 1;
            if (state)
                return _ui_close_surface(surface) != 0;
            if (type == OGD_EVENT_OVERFLOW)
                status = _refresh_meter(surface);
        } else if (type == OGD_EVENT_ACTIVATE) {
            if (id == SUBMIT || id == NAME_INPUT)
                status = _submit(surface, text_buffer);
            else if (id == RESET)
                status = _ui_edit(
                    surface, GUI_SURFACE_OP_REPLACE, replace, sizeof(_document) - sizeof(*replace));
        }

        if (status)
            return 1;
    }
}

int main(void)
{
    uint32_t surface;
    if (_ui_open(&surface))
        return 1;
    int status = _run_demo(surface);
    _ui_close_handle(surface);
    return status;
}
