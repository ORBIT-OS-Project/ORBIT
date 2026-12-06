/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#include <orbit/draw.h>
#include <orbit/timer.h>
#include <orbit/ui.h>
#include <stdbool.h>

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
    FRAME_MS = 33,
};

static const int32_t _sin_quarter[65] = {
    0,   25,  50,  75,  100, 125, 150, 175,  199,  224,  248,  273,  297,  321,  344, 368, 391,
    414, 437, 460, 482, 504, 526, 547, 568,  589,  609,  629,  648,  667,  686,  704, 724, 741,
    758, 774, 790, 805, 820, 834, 848, 861,  874,  886,  898,  909,  920,  930,  939, 948, 956,
    964, 971, 978, 984, 989, 994, 998, 1002, 1005, 1008, 1010, 1012, 1013, 1024,
};

static rsrc_handle_t _surface;
static rsrc_handle_t _timer;
static ui_draw_t _draw;
static ogd_expose_event_t _expose;
static bool _has_expose;
static uint32_t _angle_x;
static uint32_t _angle_y;
static int32_t _speed;
static bool _spinning;
static char _hud[HUD_CAPACITY];
static uint32_t _hud_size;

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

static void _build_document(ui_tree_t *tree)
{
    UI_BOX(
        tree,
        .flags = OGD_NODE_FLAG_VERTICAL | OGD_NODE_FLAG_SCROLLABLE,
        .width = UI_FULL,
        .height = UI_FULL,
        .align = OGD_ALIGNMENT_CENTER,
        .label = "GUI Demo")
    {
        UI_BOX(
            tree,
            .flags = OGD_NODE_FLAG_VERTICAL,
            .width = UI_PX(490),
            .padding = 10,
            .gap = 10,
            .align = OGD_ALIGNMENT_START)
        {
            UI_BOX(tree, .width = UI_FULL, .gap = 10, .align = OGD_ALIGNMENT_START)
            {
                UI_BOX(
                    tree,
                    .flags = OGD_NODE_FLAG_VERTICAL,
                    .width = UI_PX(224),
                    .height = UI_PX(240),
                    .padding = 8,
                    .border = 1,
                    .align = OGD_ALIGNMENT_CENTER,
                    .label = "3D Viewport")
                {
                    UI_VIEWPORT(
                        tree,
                        .id = CUBE_VIEWPORT,
                        .width = UI_PX(206),
                        .height = UI_PX(204),
                        .border = 1);
                }

                UI_BOX(
                    tree,
                    .flags = OGD_NODE_FLAG_VERTICAL,
                    .width = UI_PX(236),
                    .height = UI_PX(240),
                    .padding = 8,
                    .border = 1,
                    .gap = 4,
                    .align = OGD_ALIGNMENT_START,
                    .label = "Controls")
                {
                    UI_TEXT(tree, .width = UI_FULL, .label = "HUD Label");
                    UI_TEXT_INPUT(tree, .id = NAME_INPUT, .width = UI_FULL, .height = UI_PX(23));
                    UI_TEXT(tree, .width = UI_FULL, .label = "Notes");
                    UI_TEXT_INPUT(
                        tree,
                        .id = NOTES_INPUT,
                        .flags = OGD_NODE_FLAG_WRAP | OGD_NODE_FLAG_MULTILINE,
                        .width = UI_FULL,
                        .height = UI_PX(42));
                    UI_SEPARATOR(tree, .width = UI_FULL, .height = UI_PX(1));
                    UI_TEXT(tree, .width = UI_FULL, .label = "Rotation Speed");
                    UI_SLIDER(
                        tree,
                        .id = SPEED_SLIDER,
                        .width = UI_FULL,
                        .height = UI_PX(17),
                        .min = 0,
                        .max = 10,
                        .value = 3,
                        .step = 1);
                    UI_SLIDER(
                        tree,
                        .id = SPEED_METER,
                        .flags = OGD_NODE_FLAG_READ_ONLY,
                        .width = UI_FULL,
                        .height = UI_PX(12),
                        .min = 0,
                        .max = 10,
                        .value = 3,
                        .step = 1);
                    UI_CHECKBOX(tree, .id = SPIN_CHECKBOX, .checked = true, .label = "Auto-Rotate");
                }
            }

            UI_SEPARATOR(tree, .width = UI_FULL, .height = UI_PX(1));

            UI_BOX(tree, .width = UI_FULL, .gap = 10, .align = OGD_ALIGNMENT_CENTER)
            {
                UI_BUTTON(tree, .id = STEP_BUTTON, .padding = 3, .border = 1, .label = "Step");
                UI_BUTTON(tree, .id = RESET_BUTTON, .padding = 3, .border = 1, .label = "Reset");
                UI_TEXT(tree, .id = STATUS_LABEL, .width = UI_FULL, .label = "Running");
            }
        }
    }
}

static void _render_cube(void)
{
    static const int32_t vx[8] = {-1, 1, 1, -1, -1, 1, 1, -1};
    static const int32_t vy[8] = {-1, -1, 1, 1, -1, -1, 1, 1};
    static const int32_t vz[8] = {-1, -1, -1, -1, 1, 1, 1, 1};
    static const uint32_t ea[12] = {0, 1, 2, 3, 4, 5, 6, 7, 0, 1, 2, 3};
    static const uint32_t eb[12] = {1, 2, 3, 0, 5, 6, 7, 4, 4, 5, 6, 7};
    if (!_has_expose || _expose.width == 0 || _expose.height == 0)
        return;

    uint32_t bg = ui_color_rgb(&_expose, 0, 0, 0);
    uint32_t fg = ui_color_rgb(&_expose, 255, 255, 255);
    uint32_t accent = ui_color_rgb(&_expose, 120, 220, 255);
    if (accent == bg)
        accent = fg;

    int32_t sx = _isin(_angle_x), cx = _icos(_angle_x);
    int32_t sy = _isin(_angle_y), cy = _icos(_angle_y);
    int32_t w = (int32_t) _expose.width;
    int32_t h = (int32_t) _expose.height;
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

    UI_DRAW(_surface, &_draw, CUBE_VIEWPORT)
    {
        ui_draw_fill(&_draw, 0, 0, _expose.width, _expose.height, bg);

        for (uint32_t i = 0; i < 12u; ++i) {
            uint32_t a = ea[i], b = eb[i];
            ui_draw_line(&_draw, px[a], py[a], px[b], py[b], i < 4u ? accent : fg);
        }

        ui_draw_text(&_draw, 6, 4, fg, _hud_size > 0 ? _hud : DEFAULT_HUD);
    }
}

static void _sync_hud(void)
{
    uint32_t len = 0;
    if (ui_get_text(_surface, NAME_INPUT, _hud, sizeof(_hud), &len) == ORBIT_OK)
        _hud_size = len;
}

static int _handle_event(const ogd_event_t *ev)
{
    if (ev->type == OGD_EVENT_EXPOSE && ev->id == CUBE_VIEWPORT) {
        _expose = ev->data.expose;
        _has_expose = true;
        _render_cube();
        return 0;
    }
    if (ev->type == OGD_EVENT_STATE)
        return (ev->data.state.flags & GUI_SURFACE_CLOSE_REQUESTED) != 0;
    if (ev->type == OGD_EVENT_OVERFLOW) {
        if (ui_close_requested() != 0)
            return 1;
        _sync_hud();
        _render_cube();
        return 0;
    }
    if (ev->type == OGD_EVENT_CHANGE) {
        if (ev->id == SPEED_SLIDER) {
            _speed = ev->data.range.current;
            ui_set_range(_surface, SPEED_METER, 0, 10, _speed, 1);
        } else if (ev->id == SPIN_CHECKBOX) {
            _spinning = ev->data.checkbox.checked != 0;
            ui_set_text(_surface, STATUS_LABEL, _spinning ? "Running" : "Paused");
        } else if (ev->id == NAME_INPUT) {
            _sync_hud();
            _render_cube();
        }
        return 0;
    }
    if (ev->type == OGD_EVENT_ACTIVATE) {
        if (ev->id == STEP_BUTTON) {
            _angle_y = (_angle_y + 10u) & 255u;
            _angle_x = (_angle_x + 6u) & 255u;
            _render_cube();
        } else if (ev->id == RESET_BUTTON) {
            ui_tree_t tree;
            UI_TREE(&tree)
            {
                _build_document(&tree);
                ui_replace(_surface, OGD_ANONYMOUS, &tree);
            }
            _angle_x = 24u;
            _angle_y = 32u;
            _speed = 3;
            _spinning = true;
            _hud_size = 0;
            ui_set_text(_surface, STATUS_LABEL, "Reset");
            _render_cube();
        }
    }
    return 0;
}

static int _run_demo(rsrc_handle_t surface)
{
    static ogd_event_t ev_buf[33];
    _surface = surface;
    _angle_x = 24u;
    _angle_y = 32u;
    _speed = 3;
    _spinning = true;
    ui_draw_init(&_draw);

    orbit_status_t status = ORBIT_OK;
    ui_tree_t tree;
    UI_TREE(&tree)
    {
        _build_document(&tree);
        status = ui_set_root(surface, &tree);
    }
    if (status != ORBIT_OK) {
        ui_draw_free(&_draw);
        return 1;
    }

    bool has_timer = timer_open(&_timer) == ORBIT_OK;
    rsrc_sub_t ev_sub = 0, tm_sub = 0;
    bool ev_pending = false, tm_pending = false;

    for (;;) {
        if (!ev_pending) {
            if (ui_read_events_async(surface, &ev_sub) != ORBIT_OK)
                break;
            ev_pending = true;
        }
        if (has_timer && _spinning && !tm_pending) {
            if (timer_wait_async(_timer, FRAME_MS, &tm_sub) == ORBIT_OK)
                tm_pending = true;
        }

        rsrc_sub_t subs[2];
        orbit_status_t statuses[2] = {ORBIT_OK, ORBIT_OK};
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
        if (rsrc_wait(subs, count, false, statuses) != ORBIT_OK)
            break;

        if (ev_idx >= 0 && statuses[ev_idx] != ORBIT_ERR_BUSY) {
            uint32_t n = 0;
            ev_pending = false;
            if (ui_take_events(ev_sub, ev_buf, 33, &n) != ORBIT_OK)
                break;
            for (uint32_t i = 0; i < n; ++i) {
                if (_handle_event(&ev_buf[i]) != 0) {
                    if (has_timer)
                        timer_close(_timer);
                    ui_draw_free(&_draw);
                    return ui_request_close(surface) != ORBIT_OK;
                }
            }
        }
        if (tm_idx >= 0 && statuses[tm_idx] != ORBIT_ERR_BUSY) {
            tm_pending = false;
            rsrc_result(tm_sub, NULL, 0, NULL);
            if (_spinning && _speed > 0 && _has_expose) {
                _angle_y = (_angle_y + (uint32_t) _speed) & 255u;
                _angle_x = (_angle_x + (uint32_t) ((_speed + 1) / 2)) & 255u;
                _render_cube();
            }
        }
    }
    if (has_timer)
        timer_close(_timer);
    ui_draw_free(&_draw);
    return 1;
}

int main(void)
{
    rsrc_handle_t surface;
    if (ui_open(&surface) != ORBIT_OK)
        return 1;
    int status = _run_demo(surface);
    rsrc_close(surface);
    return status;
}
