#include "ui.h"

#define DEMO_TITLE "GUI Demo"
#define VIEWPORT_TITLE "3D Viewport"
#define CONTROLS_TITLE "Controls"
#define LABEL_TEXT "HUD Label"
#define NOTES_TEXT "Notes"
#define SPEED_TEXT "Rotation Speed"
#define SPIN_TEXT "Auto-Rotate"
#define STEP_TEXT "Step"
#define RESET_TEXT "Reset"
#define STATUS_RUNNING "Running"
#define STATUS_PAUSED "Paused"
#define STATUS_RESET "Reset"
#define DEFAULT_HUD "ORBIT 3D"

enum {
    CUBE_VIEWPORT = 1,
    NAME_INPUT,
    NOTES_INPUT,
    SPEED_SLIDER,
    SPEED_METER,
    SPIN_CHECKBOX,
    STEP_BUTTON,
    RESET_BUTTON,
    STATUS_LABEL,
    HUD_CAPACITY = 64,
    STATUS_CAPACITY = 32,
    FRAME_MS = 33,
    EV_DATA_WORD = 2,
    EV_STATE_FLAGS = 4,
    EV_RANGE_CURRENT = 4,
    EV_EXPOSE_W = 2,
    EV_EXPOSE_H = 3,
    EV_EXPOSE_MODE = 8,
    EV_EXPOSE_FMT0 = 10,
    EV_EXPOSE_FMT1 = 11,
};

#define METER_NODE \
    UI_NODE( \
        OGD_NODE_SLIDER, SPEED_METER, OGD_NODE_FLAG_READ_ONLY, 0, UI_PERCENT, UI_FIXED(12), 0, 0, 0)
#define METER_RANGE {0, 10, 3, 1}
#define STATUS_NODE(size) \
    UI_NODE(OGD_NODE_TEXT, STATUS_LABEL, 0, 0, UI_PERCENT, UI_AUTO, 0, 0, size)

typedef struct
{
    uint32_t attach[2];
    ogd_tree_t tree;
    UI_DATA_LABEL_RECORD(ogd_layout_data_t, DEMO_TITLE) root;
    UI_DATA_RECORD(ogd_layout_data_t) demo_column;
    UI_DATA_RECORD(ogd_layout_data_t) panels_row;
    UI_DATA_LABEL_RECORD(ogd_layout_data_t, VIEWPORT_TITLE) viewport_panel;
    ogd_node_t cube_viewport;
    UI_DATA_LABEL_RECORD(ogd_layout_data_t, CONTROLS_TITLE) controls_panel;
    UI_LABEL_RECORD(LABEL_TEXT) name_label;
    UI_DATA_RECORD(ogd_text_input_data_t) name_input;
    UI_LABEL_RECORD(NOTES_TEXT) notes_label;
    UI_DATA_RECORD(ogd_text_input_data_t) notes_input;
    ogd_node_t controls_separator;
    UI_LABEL_RECORD(SPEED_TEXT) speed_label;
    UI_DATA_RECORD(ogd_range_data_t) speed_slider;
    UI_DATA_RECORD(ogd_range_data_t) speed_meter;
    UI_DATA_LABEL_RECORD(ogd_checkbox_data_t, SPIN_TEXT) spin_checkbox;
    ogd_node_t footer_separator;
    UI_DATA_RECORD(ogd_layout_data_t) actions_row;
    UI_LABEL_RECORD(STEP_TEXT) step_button;
    UI_LABEL_RECORD(RESET_TEXT) reset_button;
    UI_LABEL_RECORD(STATUS_RUNNING) status_label;
} demo_document_t;

static demo_document_t _document = {
    .attach = {OGD_ANONYMOUS, OGD_APPEND},
    .tree = {OGD_MAGIC, 20},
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
            UI_TEXT_SIZE(DEMO_TITLE)),
        .data = {0, OGD_ALIGNMENT_CENTER},
        .label = DEMO_TITLE,
    },
    .demo_column = {
        .node = UI_NODE(
            OGD_NODE_BOX,
            OGD_ANONYMOUS,
            OGD_NODE_FLAG_VERTICAL,
            3,
            UI_FIXED(490),
            UI_AUTO,
            10,
            0,
            0),
        .data = {10, OGD_ALIGNMENT_START},
    },
    .panels_row = {
        .node = UI_NODE(OGD_NODE_BOX, OGD_ANONYMOUS, 0, 2, UI_PERCENT, UI_AUTO, 0, 0, 0),
        .data = {10, OGD_ALIGNMENT_START},
    },
    .viewport_panel = {
        .node = UI_NODE(
            OGD_NODE_BOX,
            OGD_ANONYMOUS,
            OGD_NODE_FLAG_VERTICAL,
            1,
            UI_FIXED(224),
            UI_FIXED(240),
            8,
            1,
            UI_TEXT_SIZE(VIEWPORT_TITLE)),
        .data = {0, OGD_ALIGNMENT_CENTER},
        .label = VIEWPORT_TITLE,
    },
    .cube_viewport = UI_NODE(
        OGD_NODE_VIEWPORT, CUBE_VIEWPORT, 0, 0, UI_FIXED(206), UI_FIXED(204), 0, 1, 0),
    .controls_panel = {
        .node = UI_NODE(
            OGD_NODE_BOX,
            OGD_ANONYMOUS,
            OGD_NODE_FLAG_VERTICAL,
            9,
            UI_FIXED(236),
            UI_FIXED(240),
            8,
            1,
            UI_TEXT_SIZE(CONTROLS_TITLE)),
        .data = {4, OGD_ALIGNMENT_START},
        .label = CONTROLS_TITLE,
    },
    .name_label = {
        .node = UI_NODE(
            OGD_NODE_TEXT, OGD_ANONYMOUS, 0, 0, UI_PERCENT, UI_AUTO, 0, 0, UI_TEXT_SIZE(LABEL_TEXT)),
        .label = LABEL_TEXT,
    },
    .name_input = {
        .node = UI_NODE(OGD_NODE_TEXT_INPUT, NAME_INPUT, 0, 0, UI_PERCENT, UI_FIXED(23), 0, 0, 0),
        .data = {0},
    },
    .notes_label = {
        .node = UI_NODE(
            OGD_NODE_TEXT, OGD_ANONYMOUS, 0, 0, UI_PERCENT, UI_AUTO, 0, 0, UI_TEXT_SIZE(NOTES_TEXT)),
        .label = NOTES_TEXT,
    },
    .notes_input = {
        .node = UI_NODE(
            OGD_NODE_TEXT_INPUT,
            NOTES_INPUT,
            OGD_NODE_FLAG_WRAP | OGD_NODE_FLAG_MULTILINE,
            0,
            UI_PERCENT,
            UI_FIXED(42),
            0,
            0,
            0),
        .data = {0},
    },
    .controls_separator
    = UI_NODE(OGD_NODE_SEPARATOR, OGD_ANONYMOUS, 0, 0, UI_PERCENT, UI_FIXED(1), 0, 0, 0),
    .speed_label = {
        .node = UI_NODE(
            OGD_NODE_TEXT, OGD_ANONYMOUS, 0, 0, UI_PERCENT, UI_AUTO, 0, 0, UI_TEXT_SIZE(SPEED_TEXT)),
        .label = SPEED_TEXT,
    },
    .speed_slider = {
        .node = UI_NODE(OGD_NODE_SLIDER, SPEED_SLIDER, 0, 0, UI_PERCENT, UI_FIXED(17), 0, 0, 0),
        .data = {0, 10, 3, 1},
    },
    .speed_meter = {
        .node = METER_NODE,
        .data = METER_RANGE,
    },
    .spin_checkbox = {
        .node = UI_NODE(
            OGD_NODE_CHECKBOX,
            SPIN_CHECKBOX,
            0,
            0,
            UI_AUTO,
            UI_AUTO,
            0,
            0,
            UI_TEXT_SIZE(SPIN_TEXT)),
        .data = {1},
        .label = SPIN_TEXT,
    },
    .footer_separator
    = UI_NODE(OGD_NODE_SEPARATOR, OGD_ANONYMOUS, 0, 0, UI_PERCENT, UI_FIXED(1), 0, 0, 0),
    .actions_row = {
        .node = UI_NODE(OGD_NODE_BOX, OGD_ANONYMOUS, 0, 3, UI_PERCENT, UI_AUTO, 0, 0, 0),
        .data = {10, OGD_ALIGNMENT_CENTER},
    },
    .step_button = {
        .node = UI_NODE(
            OGD_NODE_BUTTON, STEP_BUTTON, 0, 0, UI_AUTO, UI_AUTO, 3, 1, UI_TEXT_SIZE(STEP_TEXT)),
        .label = STEP_TEXT,
    },
    .reset_button = {
        .node = UI_NODE(
            OGD_NODE_BUTTON, RESET_BUTTON, 0, 0, UI_AUTO, UI_AUTO, 3, 1, UI_TEXT_SIZE(RESET_TEXT)),
        .label = RESET_TEXT,
    },
    .status_label = {
        .node = STATUS_NODE(UI_TEXT_SIZE(STATUS_RUNNING)),
        .label = STATUS_RUNNING,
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

static const int32_t _sin_quarter[65] = {
    0,   25,  50,  75,  100, 125, 150, 175,  199,  224,  248,  273,  297,  321,  344, 368, 391,
    414, 437, 460, 482, 504, 526, 547, 568,  589,  609,  629,  648,  667,  686,  704, 724, 741,
    758, 774, 790, 805, 820, 834, 848, 861,  874,  886,  898,  909,  920,  930,  939, 948, 956,
    964, 971, 978, 984, 989, 994, 998, 1002, 1005, 1008, 1010, 1012, 1013, 1024,
};

static uint32_t _surface;
static uint32_t _timer;
static uint32_t _vertex_mask;
static uint32_t _vp_w;
static uint32_t _vp_h;
static uint32_t _vp_mode;
static uint32_t _vp_fmt0;
static uint32_t _vp_fmt1;
static uint32_t _has_expose;
static uint32_t _angle_x;
static uint32_t _angle_y;
static int32_t _speed;
static uint32_t _spinning;
static char _hud[HUD_CAPACITY];
static uint32_t _hud_size;
static uint32_t _draw_words[256];
static uint32_t _draw_count;

static int32_t _isin(uint32_t angle)
{
    angle &= 255u;
    if (angle <= 64u)
        return _sin_quarter[angle];
    if (angle <= 128u)
        return _sin_quarter[128u - angle];
    if (angle <= 192u)
        return -_sin_quarter[angle - 128u];
    return -_sin_quarter[256u - angle];
}

static int32_t _icos(uint32_t angle)
{
    return _isin(angle + 64u);
}

static uint32_t _encode_color(uint32_t r, uint32_t g, uint32_t b)
{
    if (_vp_mode == 0) {
        uint32_t rs = _vp_fmt0 & 255u;
        uint32_t rn = (_vp_fmt0 >> 8u) & 255u;
        uint32_t gs = (_vp_fmt0 >> 16u) & 255u;
        uint32_t gn = (_vp_fmt0 >> 24u) & 255u;
        uint32_t bs = _vp_fmt1 & 255u;
        uint32_t bn = (_vp_fmt1 >> 8u) & 255u;
        uint32_t as = (_vp_fmt1 >> 16u) & 255u;
        uint32_t an = (_vp_fmt1 >> 24u) & 255u;
        uint32_t v = ((r * ((1u << rn) - 1u) + 127u) / 255u) << rs;
        v |= ((g * ((1u << gn) - 1u) + 127u) / 255u) << gs;
        v |= ((b * ((1u << bn) - 1u) + 127u) / 255u) << bs;
        if (an > 0)
            v |= ((1u << an) - 1u) << as;
        return v;
    }
    if (_vp_mode == 1)
        return (r + g + b) > 382u ? 1u : 0u;
    uint32_t shades = (_vp_fmt0 >> 16u) & 255u;
    if (shades <= 1u)
        return 0u;
    uint32_t luma = (r + g + b) / 3u;
    return (luma * (shades - 1u) + 127u) / 255u;
}

static void _draw_word(uint32_t word)
{
    if (_draw_count < 256u)
        _draw_words[_draw_count++] = word;
}

static void _draw_fill(int32_t x, int32_t y, uint32_t w, uint32_t h, uint32_t c)
{
    _draw_word(GUI_DRAW_CMD_FILL);
    _draw_word((uint32_t) x);
    _draw_word((uint32_t) y);
    _draw_word(w);
    _draw_word(h);
    _draw_word(c);
}

static void _draw_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t c)
{
    _draw_word(GUI_DRAW_CMD_LINE);
    _draw_word((uint32_t) x0);
    _draw_word((uint32_t) y0);
    _draw_word((uint32_t) x1);
    _draw_word((uint32_t) y1);
    _draw_word(c);
}

static void _draw_image(uint32_t id, int32_t x, int32_t y, uint32_t c)
{
    _draw_word(GUI_DRAW_CMD_IMAGE);
    _draw_word(id);
    _draw_word((uint32_t) x);
    _draw_word((uint32_t) y);
    _draw_word(0);
    _draw_word(0);
    _draw_word(0);
    _draw_word(0);
    _draw_word(c);
}

static void _draw_text(int32_t x, int32_t y, uint32_t c, const char *s, uint32_t n)
{
    uint32_t padded = UI_PAD(n);
    if (_draw_count + 5u + padded / 4u > 256u)
        return;
    _draw_word(GUI_DRAW_CMD_TEXT);
    _draw_word((uint32_t) x);
    _draw_word((uint32_t) y);
    _draw_word(c);
    _draw_word(n);
    char *dst = (char *) (_draw_words + _draw_count);
    for (uint32_t i = 0; i < padded; ++i)
        dst[i] = i < n ? s[i] : 0;
    _draw_count += padded / 4u;
}

static void _render_cube(void)
{
    static const int32_t vx[8] = {-1, 1, 1, -1, -1, 1, 1, -1};
    static const int32_t vy[8] = {-1, -1, 1, 1, -1, -1, 1, 1};
    static const int32_t vz[8] = {-1, -1, -1, -1, 1, 1, 1, 1};
    static const uint32_t ea[12] = {0, 1, 2, 3, 4, 5, 6, 7, 0, 1, 2, 3};
    static const uint32_t eb[12] = {1, 2, 3, 0, 5, 6, 7, 4, 4, 5, 6, 7};
    if (!_has_expose || _vp_w == 0 || _vp_h == 0)
        return;

    uint32_t bg = _encode_color(0, 0, 0);
    uint32_t fg = _encode_color(255, 255, 255);
    uint32_t accent = _encode_color(120, 220, 255);
    if (accent == bg)
        accent = fg;

    int32_t sx = _isin(_angle_x), cx = _icos(_angle_x);
    int32_t sy = _isin(_angle_y), cy = _icos(_angle_y);
    int32_t w = (int32_t) _vp_w;
    int32_t h = (int32_t) _vp_h;
    int32_t half_w = w / 2;
    int32_t half_h = h / 2 + 6;
    int32_t scale = (w < h ? w : h) * 72 / 100;

    int32_t px[8], py[8];
    for (uint32_t i = 0; i < 8u; ++i) {
        int32_t x = vx[i] * 1024;
        int32_t y = vy[i] * 1024;
        int32_t z = vz[i] * 1024;

        int32_t x1 = (x * cy + z * sy) / 1024;
        int32_t z1 = (-x * sy + z * cy) / 1024;
        int32_t y2 = (y * cx - z1 * sx) / 1024;
        int32_t z2 = (y * sx + z1 * cx) / 1024;

        int32_t depth = z2 + 3400;
        if (depth < 512)
            depth = 512;
        px[i] = half_w + (x1 * scale) / depth;
        py[i] = half_h + (y2 * scale) / depth;
    }

    _draw_count = 0;
    _draw_word(CUBE_VIEWPORT);
    _draw_fill(0, 0, _vp_w, _vp_h, bg);

    for (uint32_t i = 0; i < 12u; ++i) {
        uint32_t a = ea[i], b = eb[i];
        _draw_line(px[a], py[a], px[b], py[b], i < 4u ? accent : fg);
    }

    if (_vertex_mask != 0) {
        for (uint32_t i = 0; i < 8u; ++i)
            _draw_image(_vertex_mask, px[i] - 2, py[i] - 2, fg);
    }

    const char *label = _hud_size > 0 ? _hud : DEFAULT_HUD;
    uint32_t label_len = _hud_size > 0 ? _hud_size : UI_TEXT_SIZE(DEFAULT_HUD);
    _draw_text(6, 4, fg, label, label_len);

    _ui_draw(_surface, _draw_words, _draw_count * sizeof(uint32_t));
}

static int _set_meter(int32_t current)
{
    int32_t *meter_value = (int32_t *) ((char *) &_meter_update + METER_VALUE_OFFSET);
    *meter_value = current;
    return _ui_edit(_surface, GUI_SURFACE_OP_UPDATE, &_meter_update, sizeof(_meter_update));
}

static int _show_status(const char *text, uint32_t size)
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
    return _ui_edit(_surface, GUI_SURFACE_OP_UPDATE, message, sizeof(_status_update) + UI_PAD(size));
}

static void _sync_hud(void)
{
    uint32_t id = NAME_INPUT, written = 0;
    if (_ui_control(_surface, GUI_SURFACE_OP_GET_VALUE, &id, sizeof(id), _hud, sizeof(_hud), &written)
        == 0)
        _hud_size = written;
}

static uint32_t _create_vertex_mask(void)
{
    static const struct
    {
        uint32_t format, width, height;
        uint8_t bits[5];
    } req = {
        .format = GUI_IMAGE_FORMAT_MASK,
        .width = 5,
        .height = 5,
        .bits = {0x20u, 0x70u, 0xf8u, 0x70u, 0x20u},
    };
    uint32_t id = 0;
    if (_ui_create_image(_surface, &req, sizeof(req), &id) != 0)
        return 0;
    return id;
}

static int _handle_event(const uint32_t *ev)
{
    uint32_t type = ev[UI_EVENT_TYPE];
    uint32_t id = ev[UI_EVENT_ID];
    if (type == OGD_EVENT_EXPOSE && id == CUBE_VIEWPORT) {
        _vp_w = ev[EV_EXPOSE_W];
        _vp_h = ev[EV_EXPOSE_H];
        _vp_mode = ev[EV_EXPOSE_MODE];
        _vp_fmt0 = ev[EV_EXPOSE_FMT0];
        _vp_fmt1 = ev[EV_EXPOSE_FMT1];
        _has_expose = 1;
        _render_cube();
        return 0;
    }
    if (type == OGD_EVENT_STATE)
        return (ev[EV_STATE_FLAGS] & GUI_SURFACE_CLOSE_REQUESTED) != 0;
    if (type == OGD_EVENT_OVERFLOW) {
        if (_ui_close_requested() != 0)
            return 1;
        _sync_hud();
        _render_cube();
        return 0;
    }
    if (type == OGD_EVENT_CHANGE) {
        if (id == SPEED_SLIDER) {
            _speed = (int32_t) ev[EV_RANGE_CURRENT];
            _set_meter(_speed);
        } else if (id == SPIN_CHECKBOX) {
            _spinning = ev[EV_DATA_WORD];
            if (_spinning)
                _show_status(STATUS_RUNNING, UI_TEXT_SIZE(STATUS_RUNNING));
            else
                _show_status(STATUS_PAUSED, UI_TEXT_SIZE(STATUS_PAUSED));
        } else if (id == NAME_INPUT) {
            _sync_hud();
            _render_cube();
        }
        return 0;
    }
    if (type == OGD_EVENT_ACTIVATE) {
        if (id == STEP_BUTTON) {
            _angle_y = (_angle_y + 10u) & 255u;
            _angle_x = (_angle_x + 6u) & 255u;
            _render_cube();
        } else if (id == RESET_BUTTON) {
            uint32_t *replace = (uint32_t *) &_document + 1;
            *replace = OGD_ANONYMOUS;
            _ui_edit(_surface, GUI_SURFACE_OP_REPLACE, replace, sizeof(_document) - sizeof(*replace));
            _angle_x = 24u;
            _angle_y = 32u;
            _speed = 3;
            _spinning = 1;
            _hud_size = 0;
            _show_status(STATUS_RESET, UI_TEXT_SIZE(STATUS_RESET));
            _render_cube();
        }
    }
    return 0;
}

static int _run_demo(uint32_t surface)
{
    static const char timer_path[] = "device://timer";
    static uint32_t ev_buf[33 * UI_EVENT_WORDS];
    _surface = surface;
    _angle_x = 24u;
    _angle_y = 32u;
    _speed = 3;
    _spinning = 1;
    if (_ui_edit(surface, GUI_SURFACE_OP_ATTACH, &_document, sizeof(_document)))
        return 1;
    _vertex_mask = _create_vertex_mask();

    int has_timer = _ui_open_resource(timer_path, UI_TEXT_SIZE(timer_path), 1u, &_timer) == 0;
    uint32_t ignored = 0, frame_ms = FRAME_MS;
    uint32_t ev_sub = 0, tm_sub = 0;
    int ev_pending = 0, tm_pending = 0;

    for (;;) {
        if (!ev_pending) {
            if (_ui_control_async(surface, GUI_SURFACE_OP_READ_EVENTS, &ignored, 0, &ev_sub) != 0)
                break;
            ev_pending = 1;
        }
        if (has_timer && _spinning && !tm_pending) {
            if (_ui_control_async(_timer, 3u, &frame_ms, sizeof(frame_ms), &tm_sub) == 0)
                tm_pending = 1;
        }

        uint32_t subs[2];
        int32_t statuses[2] = {0, 0};
        uint32_t count = 0;
        int ev_idx = -1, tm_idx = -1;
        if (ev_pending) {
            ev_idx = (int) count;
            subs[count++] = ev_sub;
        }
        if (tm_pending) {
            tm_idx = (int) count;
            subs[count++] = tm_sub;
        }
        if (_ui_wait(subs, count, 0, statuses) != 0)
            break;

        if (ev_idx >= 0 && statuses[ev_idx] != -10) {
            uint32_t written = 0;
            ev_pending = 0;
            if (_ui_result(ev_sub, ev_buf, sizeof(ev_buf), &written) != 0
                || (written % sizeof(ogd_event_t)) != 0)
                break;
            uint32_t n = written / sizeof(ogd_event_t);
            for (uint32_t i = 0; i < n; ++i) {
                if (_handle_event(ev_buf + i * UI_EVENT_WORDS) != 0) {
                    if (has_timer)
                        _ui_close_handle(_timer);
                    return _ui_close_surface(surface) != 0;
                }
            }
        }
        if (tm_idx >= 0 && statuses[tm_idx] != -10) {
            uint32_t dummy = 0, written = 0;
            tm_pending = 0;
            _ui_result(tm_sub, &dummy, 0, &written);
            if (_spinning && _speed > 0 && _has_expose) {
                _angle_y = (_angle_y + (uint32_t) _speed) & 255u;
                _angle_x = (_angle_x + (uint32_t) ((_speed + 1) / 2)) & 255u;
                _render_cube();
            }
        }
    }
    if (has_timer)
        _ui_close_handle(_timer);
    return 1;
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
