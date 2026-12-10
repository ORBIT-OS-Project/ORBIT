/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#include "internal.h"
#include <limits.h>
#include <string.h>

#define MIN_WINDOW_HEIGHT 96
#define MIN_WINDOW_WIDTH 184
#define WINDOW_MENU_POPUP_WIDTH 112
#define WINDOW_TAB_WIDTH 120
#define WINDOW_HEADER_BUTTON_WIDTH 24
#define WINDOW_TAB_CLOSE_SIZE 11
#define WINDOW_SCROLLBAR_SIZE 13
#define WINDOW_BORDER_SIZE 3
#define WINDOW_FRAME_INSET 1
#define TITLE_HEIGHT 30
#define WINDOW_DRAG_SPACE 16
#define TAB_DETACH_MARGIN 6

enum {
    WINDOW_BUTTON_NONE,
    WINDOW_BUTTON_MENU,
    WINDOW_BUTTON_ADD_TAB,
    WINDOW_BUTTON_MINIMIZE,
    WINDOW_BUTTON_MAXIMIZE,
    WINDOW_BUTTON_CLOSE,
    WINDOW_BUTTON_TAB,
    WINDOW_BUTTON_TAB_CLOSE = WINDOW_BUTTON_TAB + WINDOW_MAX_TABS,
};

typedef struct
{
    gfx_rect_t frame, title, viewport, grip;
    gfx_rect_t scrollbars[2];
} _window_layout_t;

gfx_rect_t gui_window_rect(int x, int y, int width, int height)
{
    gfx_rect_t rect = {x, y, width, height};
    return rect;
}

int gui_window_inside_rect(int x, int y, const gfx_rect_t *rect)
{
    return x >= rect->x && y >= rect->y && x < rect->x + rect->width && y < rect->y + rect->height;
}

int gui_window_limit(int value, int low, int high)
{
    if (high < low)
        low = high;
    return value < low ? low : value > high ? high : value;
}

static int _window_desktop_top(const gfx_framebuffer_t *fb)
{
    return fb->ui_height > MENUBAR_HEIGHT ? MENUBAR_HEIGHT : 0;
}

static int _window_desktop_height(const gfx_framebuffer_t *fb)
{
    int height = fb->ui_height - _window_desktop_top(fb);
    return height > 0 ? height : 1;
}

static int _window_tab_width(const _gui_window_t *window)
{
    int available = window->width - 2 * (WINDOW_HEADER_BUTTON_WIDTH + WINDOW_FRAME_INSET)
                    - WINDOW_DRAG_SPACE - 3 * WINDOW_HEADER_BUTTON_WIDTH;
    int width = available / window->tab_count;
    return gui_window_limit(width, 1, WINDOW_TAB_WIDTH);
}

static gfx_rect_t _header_rect(const _gui_window_t *window, int x, int width)
{
    return gui_window_rect(x, window->y + 3, width, TITLE_HEIGHT - 4);
}

static gfx_rect_t _window_tab_rect(const _gui_window_t *window, int tab)
{
    int width = _window_tab_width(window);
    int x = window->x + WINDOW_FRAME_INSET + WINDOW_HEADER_BUTTON_WIDTH + tab * width;
    return _header_rect(window, x, width);
}

static gfx_rect_t _header_button_rect(const _gui_window_t *window, int button)
{
    int x;
    if (button == WINDOW_BUTTON_MENU)
        x = window->x + WINDOW_FRAME_INSET;
    else if (button == WINDOW_BUTTON_ADD_TAB)
        x = _window_tab_rect(window, window->tab_count).x;
    else {
        int right = window->x + window->width - WINDOW_FRAME_INSET;
        x = right - (WINDOW_BUTTON_CLOSE - button + 1) * WINDOW_HEADER_BUTTON_WIDTH;
    }
    return _header_rect(window, x, WINDOW_HEADER_BUTTON_WIDTH);
}

static int _tab_drop_slot(const _gui_window_t *window, int x)
{
    gfx_rect_t first = _window_tab_rect(window, 0);
    return gui_window_limit((x - first.x + first.width / 2) / first.width, 0, window->tab_count);
}

static int _dragged_tab_x(const _desktop_t *desktop, const _gui_window_t *window)
{
    gfx_rect_t first = _window_tab_rect(window, 0);
    int last = first.x + (window->tab_count - 1) * first.width;
    return gui_window_limit(desktop->pointer_x - desktop->drag_x, first.x, last);
}

static gfx_rect_t _window_tab_close_rect(gfx_rect_t tab)
{
    int padding = gui_window_limit((tab.width - 1) / 3, 1, WINDOW_BORDER_SIZE + 3);
    int size = gui_window_limit(tab.width - padding * 2, 1, WINDOW_TAB_CLOSE_SIZE);
    return gui_window_rect(
        tab.x + tab.width - padding - size, tab.y + (tab.height - size) / 2, size, size);
}

static int _header_item_at(const _gui_window_t *window, int x, int y)
{
    for (int button = WINDOW_BUTTON_CLOSE; button >= WINDOW_BUTTON_MENU; --button) {
        if (button == WINDOW_BUTTON_ADD_TAB && window->menu_open)
            continue;
        gfx_rect_t rect = _header_button_rect(window, button);
        if (gui_window_inside_rect(x, y, &rect))
            return button;
    }
    if (!window->menu_open) {
        for (int i = 0; i < window->tab_count; ++i) {
            gfx_rect_t tab = _window_tab_rect(window, i);
            if (gui_window_inside_rect(x, y, &tab)) {
                gfx_rect_t close = _window_tab_close_rect(tab);
                return (gui_window_inside_rect(x, y, &close) ? WINDOW_BUTTON_TAB_CLOSE
                                                             : WINDOW_BUTTON_TAB)
                       + i;
            }
        }
    }
    return WINDOW_BUTTON_NONE;
}

static gfx_rect_t _window_menu_rect(const _gui_window_t *window)
{
    return gui_window_rect(
        window->x, window->y + TITLE_HEIGHT - 1, WINDOW_MENU_POPUP_WIDTH, MENUBAR_ITEM_HEIGHT * 4);
}

static _window_layout_t _window_layout(const _gui_window_t *window)
{
    _window_layout_t layout;
    int x = window->x, y = window->y + TITLE_HEIGHT - 1;
    int right = x + window->width - WINDOW_SCROLLBAR_SIZE;
    int bottom = window->y + window->height - WINDOW_SCROLLBAR_SIZE;

    layout.frame = gui_window_rect(x, window->y, window->width, window->height);
    layout.title = gui_window_rect(x, window->y, window->width, TITLE_HEIGHT);
    layout.viewport = gui_window_rect(
        x + WINDOW_BORDER_SIZE,
        y + WINDOW_BORDER_SIZE,
        right - x - WINDOW_BORDER_SIZE - 1,
        bottom - y - WINDOW_BORDER_SIZE - 1);
    layout.scrollbars[OGD_Y] = gui_window_rect(right, y, WINDOW_SCROLLBAR_SIZE, bottom - y + 1);
    layout.scrollbars[OGD_X] = gui_window_rect(x, bottom, right - x + 1, WINDOW_SCROLLBAR_SIZE);
    layout.grip = gui_window_rect(right, bottom, WINDOW_SCROLLBAR_SIZE, WINDOW_SCROLLBAR_SIZE);
    return layout;
}

typedef struct
{
    int track_end, thumb_start, thumb_length, travel;
} _scrollbar_t;

static _scrollbar_t _scrollbar_geometry(int extent, _ogd_scroll_t scroll)
{
    int size = WINDOW_SCROLLBAR_SIZE;
    int track = extent - 2 * size;
    if (scroll.limit <= 0 || track <= 0)
        return (_scrollbar_t){0};
    int length = (int) ((int64_t) track * scroll.page / (scroll.page + scroll.limit));
    length = gui_window_limit(length, size, track);
    int travel = track - length;
    int start = size + (int) ((int64_t) travel * scroll.offset / scroll.limit);
    return (_scrollbar_t){size + track, start, length, travel};
}

static int _scrollbar_pointer(gfx_rect_t bar, _ogd_axis_t axis, int x, int y)
{
    return axis == OGD_Y ? y - bar.y : x - bar.x;
}

static void _scrollbar_input(
    _desktop_t *desktop, const _gui_window_t *window, _ogd_axis_t axis, bool drag)
{
    uint32_t number = window->tabs[window->active_tab].number;
    if (drag && number != desktop->scroll_surface) {
        desktop->action = GUI_DESKTOP_IDLE;
        return;
    }

    core_t *core = desktop->client.core;
    _window_layout_t layout = _window_layout(window);
    gfx_rect_t bar = layout.scrollbars[axis];
    _ogd_scroll_t scroll = gui_surface_scroll(core, number, layout.viewport, axis, -1);
    _scrollbar_t geometry = _scrollbar_geometry(axis == OGD_Y ? bar.height : bar.width, scroll);
    if (geometry.thumb_length == 0)
        return;

    int point = _scrollbar_pointer(bar, axis, desktop->pointer_x, desktop->pointer_y);
    int offset = scroll.offset;
    if (drag) {
        if (geometry.travel == 0)
            return;
        int position = gui_window_limit(
            point - WINDOW_SCROLLBAR_SIZE - desktop->scroll_grab, 0, geometry.travel);
        offset = (int) ((int64_t) position * scroll.limit / geometry.travel);
    } else if (point < WINDOW_SCROLLBAR_SIZE)
        offset -= GFX_TEXT_HEIGHT;
    else if (point >= geometry.track_end)
        offset += GFX_TEXT_HEIGHT;
    else if (point < geometry.thumb_start)
        offset -= scroll.page;
    else if (point >= geometry.thumb_start + geometry.thumb_length)
        offset += scroll.page;
    else {
        desktop->action = GUI_DESKTOP_SCROLL_WINDOW;
        desktop->scroll_surface = number;
        desktop->scroll_axis = axis;
        desktop->scroll_grab = point - geometry.thumb_start;
        return;
    }
    gui_surface_scroll(core, number, layout.viewport, axis, offset < 0 ? 0 : offset);
}

_gui_window_t *gui_window_activate(_desktop_t *desktop, int index)
{
    _gui_window_t window = desktop->windows[index];
    memmove(
        desktop->windows + index,
        desktop->windows + index + 1,
        (size_t) (desktop->window_count - index - 1) * sizeof(window));
    desktop->windows[desktop->window_count - 1] = window;
    index = desktop->window_count - 1;
    desktop->windows[index].minimized = 0;
    gui_render_damage_window(desktop, desktop->windows + index);
    return desktop->windows + index;
}

static void _window_fit(const _desktop_t *desktop, _gui_window_t *window, int max_width)
{
    int top = _window_desktop_top(&desktop->screen);
    int height = _window_desktop_height(&desktop->screen);
    window->width = gui_window_limit(window->width, 1, max_width);
    window->height = gui_window_limit(window->height, 1, height);
    window->x = gui_window_limit(window->x, 0, desktop->screen.ui_width - window->width);
    window->y = gui_window_limit(window->y, top, top + height - window->height);
}

void gui_window_resize_all(_desktop_t *desktop)
{
    int desktop_top, i, max_width, max_height;
    desktop_top = _window_desktop_top(&desktop->screen);
    max_width = desktop->screen.ui_width > 2 ? desktop->screen.ui_width - 2 : 1;
    max_height = _window_desktop_height(&desktop->screen);
    for (i = 0; i < desktop->window_count; ++i) {
        _gui_window_t *window = desktop->windows + i;
        if (window->maximized) {
            window->x = 0;
            window->y = desktop_top;
            window->width = desktop->screen.ui_width;
            window->height = max_height;
            continue;
        }
        _window_fit(desktop, window, max_width);
    }
    desktop->pointer_x = desktop->pixel_x / (int) desktop->screen.display.scale;
    desktop->pointer_y = desktop->pixel_y / (int) desktop->screen.display.scale;
    desktop->damage.full = true;
}

static void _window_toggle_maximized(_desktop_t *desktop, _gui_window_t *window)
{
    int max_width = desktop->screen.ui_width;
    int max_height = _window_desktop_height(&desktop->screen);
    int desktop_top = _window_desktop_top(&desktop->screen);

    gui_render_damage_window(desktop, window);
    if (!window->maximized) {
        window->restore_x = window->x;
        window->restore_y = window->y;
        window->restore_width = window->width;
        window->restore_height = window->height;
        window->x = 0;
        window->y = desktop_top;
        window->width = max_width;
        window->height = max_height;
        window->maximized = 1;
        gui_render_damage_window(desktop, window);
        return;
    }

    window->width = window->restore_width;
    window->height = window->restore_height;
    window->x = window->restore_x;
    window->y = window->restore_y;
    _window_fit(desktop, window, max_width);
    window->maximized = 0;
    gui_render_damage_window(desktop, window);
}

static void _set_tab(_gui_tab_t *tab, const _gui_surface_view_t *surface)
{
    tab->number = surface->number;
    tab->revision = surface->revision;
    memcpy(tab->title, surface->title, sizeof(tab->title));
}

static _gui_window_t *_allocate_window(_desktop_t *desktop)
{
    if (desktop->window_count >= desktop->window_capacity) {
        if (desktop->window_capacity > INT_MAX / 2)
            return NULL;
        int capacity = desktop->window_capacity == 0 ? 4 : desktop->window_capacity * 2;
        if ((size_t) capacity > SIZE_MAX / sizeof(_gui_window_t))
            return NULL;
        _gui_window_t *windows = mem_resize(
            core_allocator(desktop->client.core),
            desktop->windows,
            (size_t) desktop->window_capacity * sizeof(*windows),
            (size_t) capacity * sizeof(*windows));
        if (windows == NULL)
            return NULL;
        desktop->windows = windows;
        desktop->window_capacity = capacity;
    }
    _gui_window_t *window = desktop->windows + desktop->window_count++;
    *window = (_gui_window_t){.tab_count = 1, .hovered_item = -1};
    return window;
}

static bool _open_window(_desktop_t *desktop, const _gui_surface_view_t *surface)
{
    int offset = desktop->window_count % 8 * 6;
    _gui_window_t *window = _allocate_window(desktop);
    if (window == NULL)
        return false;
    int top = _window_desktop_top(&desktop->screen);
    int work_height = _window_desktop_height(&desktop->screen);
    int screen_width = desktop->screen.ui_width;
    int chrome_width = WINDOW_SCROLLBAR_SIZE + WINDOW_BORDER_SIZE + 2;
    int chrome_height = TITLE_HEIGHT + WINDOW_SCROLLBAR_SIZE + WINDOW_BORDER_SIZE + 1;
    int width = surface->info.width >= (uint32_t) screen_width ? screen_width
                                                               : (int) surface->info.width;
    int height = surface->info.height >= (uint32_t) work_height ? work_height
                                                                : (int) surface->info.height;
    width += gui_window_limit(screen_width - width, 0, chrome_width);
    height += gui_window_limit(work_height - height, 0, chrome_height);
    width = gui_window_limit(width, MIN_WINDOW_WIDTH, screen_width);
    height = gui_window_limit(height, MIN_WINDOW_HEIGHT, work_height);
    window->x = gui_window_limit((screen_width - width) / 2 + offset, 0, screen_width - width);
    window->y = gui_window_limit((work_height - height) / 2 + offset, 0, work_height - height)
                + top;
    window->width = width;
    window->height = height;
    _set_tab(&window->tabs[0], surface);
    gui_render_damage_window(desktop, window);
    return true;
}

static int _window_at(const _desktop_t *desktop, int count)
{
    int i;
    for (i = count - 1; i >= 0; --i) {
        const _gui_window_t *window = desktop->windows + i;
        _window_layout_t layout = _window_layout(window);
        if (!window->minimized
            && gui_window_inside_rect(desktop->pointer_x, desktop->pointer_y, &layout.frame))
            return i;
    }
    return -1;
}

static int _window_fusion_target_at(const _desktop_t *desktop)
{
    if (desktop->action != GUI_DESKTOP_DRAG_WINDOW || !desktop->drag_started)
        return -1;
    int index = _window_at(desktop, desktop->window_count - 1);
    if (index < 0)
        return -1;
    const _gui_window_t *target = desktop->windows + index;
    const _gui_window_t *source = desktop->windows + desktop->window_count - 1;
    gfx_rect_t controls = _header_button_rect(target, WINDOW_BUTTON_MINIMIZE);
    if (target->menu_open || target->tab_count + source->tab_count > WINDOW_MAX_TABS
        || desktop->pointer_x >= controls.x || desktop->pointer_y >= target->y + TITLE_HEIGHT)
        return -1;
    return index;
}

static void _remove_window(_desktop_t *desktop, int index)
{
    gui_render_damage_window(desktop, desktop->windows + index);
    memmove(
        desktop->windows + index,
        desktop->windows + index + 1,
        (size_t) (desktop->window_count - index - 1) * sizeof(*desktop->windows));
    --desktop->window_count;
}

static void _set_fusion_target(_desktop_t *desktop, int target)
{
    int previous = desktop->fusion_target;
    if (previous >= 0 && previous != target)
        gui_render_damage_window(desktop, desktop->windows + previous);
    if (target >= 0)
        gui_render_damage_window(desktop, desktop->windows + target);
    desktop->fusion_target = target;
}

static void _end_window_action(_desktop_t *desktop)
{
    if ((desktop->action == GUI_DESKTOP_DRAG_TAB && desktop->drag_started)
        || desktop->fusion_target >= 0)
        gui_render_damage_window(desktop, desktop->windows + desktop->window_count - 1);
    _set_fusion_target(desktop, -1);
    desktop->action = GUI_DESKTOP_IDLE;
    desktop->drag_started = 0;
}

static void _remove_tab(_desktop_t *desktop, _gui_window_t *window, int tab)
{
    if (window->tab_count == 1) {
        _remove_window(desktop, (int) (window - desktop->windows));
        return;
    }
    gui_render_damage_window(desktop, window);
    --window->tab_count;
    memmove(
        window->tabs + tab,
        window->tabs + tab + 1,
        (size_t) (window->tab_count - tab) * sizeof(*window->tabs));
    if (window->active_tab > tab || window->active_tab >= window->tab_count)
        --window->active_tab;
}

static void _drag_tab(_desktop_t *desktop, _gui_window_t *window)
{
    gfx_rect_t strip = gui_window_rect(
        window->x - TAB_DETACH_MARGIN,
        window->y - TAB_DETACH_MARGIN,
        window->width + 2 * TAB_DETACH_MARGIN,
        TITLE_HEIGHT + 2 * TAB_DETACH_MARGIN);
    if (gui_window_inside_rect(desktop->pointer_x, desktop->pointer_y, &strip)) {
        int from = window->active_tab;
        int to = _tab_drop_slot(window, _dragged_tab_x(desktop, window));
        if (from == to)
            return;
        _gui_tab_t *tabs = window->tabs;
        _gui_tab_t tab = tabs[from];
        if (from < to)
            memmove(tabs + from, tabs + from + 1, (size_t) (to - from) * sizeof(tab));
        else
            memmove(tabs + to + 1, tabs + to, (size_t) (from - to) * sizeof(tab));
        tabs[to] = tab;
        window->active_tab = to;
        return;
    }

    int width = window->maximized ? window->restore_width : window->width;
    int height = window->maximized ? window->restore_height : window->height;
    if (window->tab_count > 1) {
        int source_index = desktop->window_count - 1;
        _gui_window_t *detached = _allocate_window(desktop);
        if (detached == NULL)
            return;
        window = desktop->windows + source_index;
        detached->tabs[0] = window->tabs[window->active_tab];
        _remove_tab(desktop, window, window->active_tab);
        window = detached;
    }
    window->maximized = 0;
    window->width = width;
    window->height = height;
    gfx_rect_t first = _window_tab_rect(window, 0);
    desktop->drag_x = first.x - window->x + gui_window_limit(desktop->drag_x, 0, first.width - 1);
    desktop->action = GUI_DESKTOP_DRAG_WINDOW;
}

void gui_window_close(_desktop_t *desktop, int index)
{
    _gui_window_t *window = desktop->windows + index;
    uint64_t now = hal_monotonic_ms();
    for (int tab = 0; tab < window->tab_count; ++tab)
        gui_surface_request_close(&desktop->client, window->tabs[tab].number, now);
    _end_window_action(desktop);
}

static _gui_surface_view_t *_view(_gui_surface_view_t *views, size_t count, uint32_t number)
{
    for (size_t i = 0; i < count; i++)
        if (views[i].number == number)
            return &views[i];
    return NULL;
}

bool gui_window_sync_surfaces(_desktop_t *desktop)
{
    uint64_t revision = desktop->surface_revision;
    _gui_surface_view_t *views;
    size_t count;
    bool ok = true;
    size_t i;
    int index;
    if (!gui_surface_snapshot(desktop->client.core, &desktop->frame, &revision, &views, &count))
        return false;
    if (revision == desktop->surface_revision)
        return true;
    desktop->surface_revision = revision;
    for (index = 0; index < desktop->window_count;) {
        _gui_window_t *window = desktop->windows + index;
        int tab = 0, window_count = desktop->window_count;
        while (tab < window->tab_count) {
            _gui_tab_t *entry = &window->tabs[tab];
            _gui_surface_view_t *view = _view(views, count, entry->number);
            if (view == NULL) {
                _end_window_action(desktop);
                _remove_tab(desktop, window, tab);
                if (desktop->open_menu == MENUBAR_MENU_WINDOWS)
                    desktop->damage.full = true;
                if (window_count != desktop->window_count)
                    break;
                continue;
            }
            view->shown = true;
            if (entry->revision != view->revision) {
                _set_tab(entry, view);
                gui_render_damage_window(desktop, window);
                if (desktop->fusion_target >= 0 && index == desktop->window_count - 1)
                    gui_render_damage_window(desktop, desktop->windows + desktop->fusion_target);
                if (window->minimized && desktop->open_menu == MENUBAR_MENU_WINDOWS)
                    desktop->damage.full = true;
            }
            tab++;
        }
        if (window_count == desktop->window_count)
            index++;
    }
    for (i = 0; i < count && ok; i++)
        if (!views[i].shown) {
            bool attached = false;
            _end_window_action(desktop);
            if (views[i].parent_surface != UINT32_MAX) {
                for (index = desktop->window_count - 1; index >= 0 && !attached; --index) {
                    _gui_window_t *window = desktop->windows + index;
                    if (window->tab_count >= WINDOW_MAX_TABS)
                        continue;
                    for (int tab = 0; tab < window->tab_count; ++tab) {
                        if (window->tabs[tab].number == views[i].parent_surface) {
                            _set_tab(&window->tabs[window->tab_count], &views[i]);
                            window->active_tab = window->tab_count++;
                            window->minimized = 0;
                            gui_window_activate(desktop, index);
                            attached = true;
                            break;
                        }
                    }
                }
            }
            if (!attached)
                ok = _open_window(desktop, &views[i]);
        }
    return ok;
}

static void _insert_tabs(_gui_window_t *target, const _gui_window_t *source, int slot)
{
    int count = source->tab_count;
    memmove(
        target->tabs + slot + count,
        target->tabs + slot,
        (size_t) (target->tab_count - slot) * sizeof(*target->tabs));
    memcpy(target->tabs + slot, source->tabs, (size_t) count * sizeof(*target->tabs));
    target->tab_count += count;
}

static void _window_fuse(_desktop_t *desktop, int target_index)
{
    _gui_window_t *source = desktop->windows + desktop->window_count - 1;
    _gui_window_t *target = desktop->windows + target_index;
    int slot = _tab_drop_slot(target, desktop->pointer_x);
    _insert_tabs(target, source, slot);
    target->active_tab = slot + source->active_tab;
    _remove_window(desktop, desktop->window_count - 1);
    gui_window_activate(desktop, target_index);
}

static void _window_pointer_move(_desktop_t *desktop, int x, int y)
{
    _gui_window_t *window;
    int dx, dy;
    dx = gui_window_limit(x, 0, desktop->screen.ui_width - 1) - desktop->pointer_x;
    dy = gui_window_limit(y, 0, desktop->screen.ui_height - 1) - desktop->pointer_y;
    if (dx == 0 && dy == 0)
        return;
    desktop->pointer_x += dx;
    desktop->pointer_y += dy;
    if (desktop->action == GUI_DESKTOP_IDLE || desktop->window_count == 0)
        return;
    window = desktop->windows + desktop->window_count - 1;
    if (desktop->action == GUI_DESKTOP_SCROLL_WINDOW) {
        if ((desktop->scroll_axis == OGD_Y ? dy : dx) != 0)
            _scrollbar_input(desktop, window, desktop->scroll_axis, true);
        return;
    }
    if (desktop->action != GUI_DESKTOP_RESIZE_WINDOW && !desktop->drag_started) {
        int from_x = x - desktop->drag_x, from_y = y - desktop->drag_y;
        if (from_x >= -3 && from_x <= 3 && from_y >= -3 && from_y <= 3)
            return;
        int left = desktop->action == GUI_DESKTOP_DRAG_TAB
                       ? _window_tab_rect(window, window->active_tab).x
                       : window->x;
        desktop->drag_x -= left;
        desktop->drag_y -= window->y;
        desktop->drag_started = 1;
    }
    gui_render_damage_window(desktop, window);
    if (desktop->action == GUI_DESKTOP_DRAG_TAB) {
        _drag_tab(desktop, window);
        window = desktop->windows + desktop->window_count - 1;
    }
    if (!window->maximized && desktop->action == GUI_DESKTOP_DRAG_WINDOW) {
        window->x = desktop->pointer_x - desktop->drag_x;
        window->y = desktop->pointer_y - desktop->drag_y;
        _window_fit(desktop, window, desktop->screen.ui_width);
    } else if (!window->maximized && desktop->action == GUI_DESKTOP_RESIZE_WINDOW) {
        window->width = gui_window_limit(
            window->width + dx, MIN_WINDOW_WIDTH, desktop->screen.ui_width - window->x);
        window->height = gui_window_limit(
            window->height + dy, MIN_WINDOW_HEIGHT, desktop->screen.ui_height - window->y);
    }
    gui_render_damage_window(desktop, window);
    _set_fusion_target(desktop, _window_fusion_target_at(desktop));
}

static void _window_pointer_press(_desktop_t *desktop, int index, int x, int y)
{
    _gui_window_t *window = gui_window_activate(desktop, index);
    int item = _header_item_at(window, x, y);
    if (window->menu_open) {
        window->menu_open = 0;
        if (item < WINDOW_BUTTON_MINIMIZE || item > WINDOW_BUTTON_CLOSE) {
            gfx_rect_t rect = _window_menu_rect(window);
            int row = gui_menu_item_at(&rect, x, y);
            if (row < 0)
                return;
            int commands[]
                = {WINDOW_BUTTON_MINIMIZE,
                   WINDOW_BUTTON_MAXIMIZE,
                   WINDOW_BUTTON_TAB_CLOSE + window->active_tab,
                   WINDOW_BUTTON_CLOSE};
            item = commands[row];
        }
    }
    switch (item) {
    case WINDOW_BUTTON_MENU:
        window->menu_open = 1;
        return;
    case WINDOW_BUTTON_ADD_TAB: {
        uint32_t number;
        if (window->tab_count < WINDOW_MAX_TABS
            && gui_desktop_open_app(desktop, GUI_FILES_PATH, "Files", &number)) {
            window->tabs[window->tab_count] = (_gui_tab_t){.number = number};
            window->active_tab = window->tab_count++;
        }
        return;
    }
    case WINDOW_BUTTON_MINIMIZE:
        window->minimized = 1;
        return;
    case WINDOW_BUTTON_MAXIMIZE:
        _window_toggle_maximized(desktop, window);
        return;
    case WINDOW_BUTTON_CLOSE:
        gui_window_close(desktop, desktop->window_count - 1);
        return;
    case WINDOW_BUTTON_NONE:
        break;
    default:
        if (item >= WINDOW_BUTTON_TAB_CLOSE) {
            int tab = item - WINDOW_BUTTON_TAB_CLOSE;
            gui_surface_request_close(&desktop->client, window->tabs[tab].number, hal_monotonic_ms());
        } else {
            window->active_tab = item - WINDOW_BUTTON_TAB;
            desktop->action = GUI_DESKTOP_DRAG_TAB;
        }
        return;
    }
    _window_layout_t layout = _window_layout(window);
    if (gui_window_inside_rect(x, y, &layout.title)) {
        if (!window->maximized)
            desktop->action = GUI_DESKTOP_DRAG_WINDOW;
    } else if (gui_window_inside_rect(x, y, &layout.grip)) {
        if (!window->maximized)
            desktop->action = GUI_DESKTOP_RESIZE_WINDOW;
    } else if (gui_window_inside_rect(x, y, &layout.scrollbars[OGD_Y])) {
        _scrollbar_input(desktop, window, OGD_Y, false);
    } else if (gui_window_inside_rect(x, y, &layout.scrollbars[OGD_X])) {
        _scrollbar_input(desktop, window, OGD_X, false);
    } else if (gui_window_inside_rect(x, y, &layout.viewport))
        desktop->pointer_capture = (uint64_t) window->tabs[window->active_tab].number + 1u;
}

static void _window_pointer_button(_desktop_t *desktop, int pressed)
{
    int index, top, x, y;
    if (!pressed) {
        int target = _window_fusion_target_at(desktop);
        _end_window_action(desktop);
        if (target >= 0)
            _window_fuse(desktop, target);
        return;
    }
    desktop->drag_x = desktop->pointer_x;
    desktop->drag_y = desktop->pointer_y;
    desktop->drag_started = 0;
    x = desktop->pointer_x;
    y = desktop->pointer_y;
    top = _window_at(desktop, desktop->window_count);
    for (index = 0; index < desktop->window_count; ++index) {
        _gui_window_t *window = desktop->windows + index;
        if (window->menu_open && index != top) {
            window->menu_open = 0;
            gui_render_damage_window(desktop, window);
        }
    }
    if (gui_menu_bar_pointer_press(desktop, x, y) || y < _window_desktop_top(&desktop->screen))
        return;
    if (top >= 0)
        _window_pointer_press(desktop, top, x, y);
}

void gui_draw_label(
    gfx_framebuffer_t *fb, int x, int y, int width, const char *label, gfx_color_t color)
{
    char text[32];
    int length = 0;
    while (*label && length < (int) sizeof(text) - 1) {
        text[length] = *label++;
        text[length + 1] = '\0';
        if (gfx_text_width(text) > width)
            break;
        ++length;
    }
    text[length] = '\0';
    gfx_draw_text(fb, x, y, text, color);
}

static void _draw_header_highlight(gfx_framebuffer_t *fb, gfx_rect_t rect)
{
    gfx_fill_area(fb, rect.x + 2, rect.y + 2, rect.width - 4, rect.height - 4, GFX_SECONDARY_COLOR);
}

static void _draw_close_icon(gfx_framebuffer_t *fb, gfx_rect_t rect, gfx_color_t ink)
{
    int mark = gui_window_limit(rect.width - 2, 1, 7);
    int x = rect.x + (rect.width - mark) / 2;
    int y = rect.y + (rect.height - mark) / 2;
    gfx_draw_line(fb, x, y, x + mark - 1, y + mark - 1, ink);
    gfx_draw_line(fb, x + mark - 1, y, x, y + mark - 1, ink);
}

static void _draw_header_buttons(gfx_framebuffer_t *fb, const _gui_window_t *window, bool can_hover)
{
    for (int button = WINDOW_BUTTON_MENU; button <= WINDOW_BUTTON_CLOSE; ++button) {
        if (button == WINDOW_BUTTON_ADD_TAB && window->tab_count == WINDOW_MAX_TABS)
            continue;
        gfx_rect_t rect = _header_button_rect(window, button);
        bool selected = (can_hover && window->hovered_header == button)
                        || (button == WINDOW_BUTTON_MENU && window->menu_open);
        gfx_color_t ink = selected ? GFX_PRIMARY_COLOR : GFX_SECONDARY_COLOR;
        int x = rect.x + (rect.width - 1) / 2;
        int y = rect.y + (rect.height - 1) / 2;
        if (selected)
            _draw_header_highlight(fb, rect);
        switch (button) {
        case WINDOW_BUTTON_MENU:
            for (int offset = -3; offset <= 3; offset += 3)
                gfx_draw_line(fb, x - 4, y + offset, x + 4, y + offset, ink);
            break;
        case WINDOW_BUTTON_ADD_TAB:
            gfx_draw_line(fb, x - 4, y, x + 4, y, ink);
            gfx_draw_line(fb, x, y - 4, x, y + 4, ink);
            break;
        case WINDOW_BUTTON_MINIMIZE:
            gfx_draw_line(fb, x - 3, y + 2, x + 3, y + 2, ink);
            break;
        case WINDOW_BUTTON_MAXIMIZE:
            if (window->maximized) {
                gfx_color_t face = selected ? GFX_SECONDARY_COLOR : GFX_PRIMARY_COLOR;
                gfx_draw_rect(fb, x - 1, y - 3, 5, 5, ink, 1);
                gfx_fill_area(fb, x - 3, y - 1, 5, 5, face);
                gfx_draw_rect(fb, x - 3, y - 1, 5, 5, ink, 1);
            } else
                gfx_draw_rect(fb, x - 3, y - 3, 7, 7, ink, 1);
            break;
        case WINDOW_BUTTON_CLOSE:
            _draw_close_icon(fb, rect, ink);
            break;
        }
    }
}

static void _draw_window_tab(
    gfx_framebuffer_t *fb,
    const _gui_window_t *window,
    int index,
    gfx_rect_t rect,
    bool can_hover,
    bool incoming)
{
    bool active = index == window->active_tab;
    bool hovered = incoming
                   || (can_hover && !active && window->hovered_header == WINDOW_BUTTON_TAB + index
                       && rect.width > 4);
    gfx_rect_t close = _window_tab_close_rect(rect);
    gfx_color_t color = hovered ? GFX_PRIMARY_COLOR : GFX_SECONDARY_COLOR;
    if (active) {
        gfx_fill_area(fb, rect.x, rect.y, rect.width, rect.height + 1, GFX_PRIMARY_COLOR);
        gfx_draw_rect(fb, rect.x, rect.y, rect.width, rect.height + 1, GFX_SECONDARY_COLOR, 1);
        gfx_fill_area(fb, rect.x + 1, rect.y + rect.height, rect.width - 2, 1, GFX_PRIMARY_COLOR);
    } else if (hovered)
        _draw_header_highlight(fb, rect);
    else if (index + 1 < window->tab_count && index + 1 != window->active_tab)
        gfx_fill_area(
            fb, rect.x + rect.width - 1, rect.y + 5, 1, rect.height - 10, GFX_SECONDARY_COLOR);
    gui_draw_label(
        fb,
        rect.x + 8,
        rect.y + (rect.height - GFX_TEXT_HEIGHT) / 2,
        incoming ? rect.width - 16 : close.x - rect.x - 12,
        window->tabs[index].title,
        color);
    if (incoming)
        return;
    if (can_hover && window->hovered_header == WINDOW_BUTTON_TAB_CLOSE + index) {
        gfx_fill_area(fb, close.x, close.y, close.width, close.height, color);
        color = GFX_PRIMARY_COLOR;
    }
    _draw_close_icon(fb, close, color);
}

static void _draw_window_tabs(
    _desktop_t *desktop, const _gui_window_t *window, const _gui_window_t *incoming)
{
    _gui_window_t preview;
    int first = 0, count = 0;
    if (incoming != NULL) {
        preview = *window;
        first = _tab_drop_slot(window, desktop->pointer_x);
        count = incoming->tab_count;
        _insert_tabs(&preview, incoming, first);
        if (preview.active_tab >= first)
            preview.active_tab += count;
        window = &preview;
    }
    gfx_framebuffer_t *fb = &desktop->screen;
    gfx_rect_t strip = _window_layout(window).title;
    if (strip.y == MENUBAR_HEIGHT) {
        --strip.y;
        ++strip.height;
    }
    gfx_draw_rect(fb, strip.x, strip.y, strip.width, strip.height, GFX_SECONDARY_COLOR, 1);
    bool dragging = desktop->action == GUI_DESKTOP_DRAG_TAB && desktop->drag_started
                    && window == desktop->windows + desktop->window_count - 1;
    bool can_hover = !dragging && incoming == NULL;
    _draw_header_buttons(fb, window, can_hover);
    for (int i = 0; i < window->tab_count; ++i)
        if (!dragging || i != window->active_tab)
            _draw_window_tab(
                fb,
                window,
                i,
                _window_tab_rect(window, i),
                can_hover,
                i >= first && i < first + count);
    if (dragging) {
        int active = window->active_tab;
        gfx_rect_t rect = _window_tab_rect(window, active);
        rect.x = _dragged_tab_x(desktop, window);
        _draw_window_tab(fb, window, active, rect, false, false);
    }
}

static void _fill_scrollbar_part(
    gfx_framebuffer_t *fb,
    gfx_rect_t bar,
    bool vertical,
    int start,
    int length,
    int inset,
    gfx_color_t color)
{
    int cross = WINDOW_SCROLLBAR_SIZE - 2 * inset;
    gfx_fill_area(
        fb,
        bar.x + (vertical ? inset : start),
        bar.y + (vertical ? start : inset),
        vertical ? cross : length,
        vertical ? length : cross,
        color);
}

static void _draw_scroll_arrow(
    gfx_framebuffer_t *fb, gfx_rect_t bar, bool vertical, int offset, bool reverse, bool hovered)
{
    int size = WINDOW_SCROLLBAR_SIZE;
    int center = size / 2;
    if (hovered)
        _fill_scrollbar_part(fb, bar, vertical, offset + 1, size - 2, 1, GFX_SECONDARY_COLOR);
    gfx_color_t color = hovered ? GFX_PRIMARY_COLOR : GFX_SECONDARY_COLOR;
    for (int row = 0; row < 3; ++row) {
        int along = offset + center + (reverse ? 1 - row : row - 1);
        _fill_scrollbar_part(fb, bar, vertical, along, 1, center - row, color);
    }
}

static void _draw_resize_grip(gfx_framebuffer_t *fb, int x, int y, int size)
{
    gfx_draw_rect(fb, x, y, size, size, GFX_SECONDARY_COLOR, 1);
    int right = x + size - 3;
    int bottom = y + size - 3;
    for (int stroke = 2; stroke <= 8; stroke += 3)
        gfx_draw_line(fb, right - stroke, bottom, right, bottom - stroke, GFX_SECONDARY_COLOR);
}

static void _draw_scrollbar_grip(
    gfx_framebuffer_t *fb, gfx_rect_t bar, bool vertical, int start, int length, gfx_color_t color)
{
    if (length < 7)
        return;
    int center = start + (length - 1) / 2;
    int inset = WINDOW_SCROLLBAR_SIZE / 2 - 2;
    for (int offset = -2; offset <= 2; offset += 2)
        _fill_scrollbar_part(fb, bar, vertical, center + offset, 1, inset, color);
}

static void _draw_scrollbar(
    gfx_framebuffer_t *fb, gfx_rect_t bar, _ogd_axis_t axis, _ogd_scroll_t scroll, int point)
{
    bool vertical = axis == OGD_Y;
    int size = WINDOW_SCROLLBAR_SIZE;
    int extent = vertical ? bar.height : bar.width;
    _scrollbar_t geometry = _scrollbar_geometry(extent, scroll);
    gfx_draw_rect(fb, bar.x, bar.y, bar.width, bar.height, GFX_SECONDARY_COLOR, 1);
    if (geometry.thumb_length == 0) {
        _draw_scrollbar_grip(fb, bar, vertical, 0, extent, GFX_SECONDARY_COLOR);
        return;
    }
    int end = geometry.track_end;
    int start = geometry.thumb_start;
    int length = geometry.thumb_length;
    bool thumb_hover = point >= start && point < start + length;
    _fill_scrollbar_part(fb, bar, vertical, size - 1, 1, 0, GFX_SECONDARY_COLOR);
    _fill_scrollbar_part(fb, bar, vertical, end, 1, 0, GFX_SECONDARY_COLOR);
    _fill_scrollbar_part(fb, bar, vertical, start - 1, 1, 0, GFX_SECONDARY_COLOR);
    _fill_scrollbar_part(fb, bar, vertical, start + length, 1, 0, GFX_SECONDARY_COLOR);
    if (thumb_hover)
        _fill_scrollbar_part(fb, bar, vertical, start, length, 1, GFX_SECONDARY_COLOR);
    _draw_scroll_arrow(fb, bar, vertical, 0, false, point >= 0 && point < size);
    _draw_scroll_arrow(fb, bar, vertical, end, true, point >= end);
    _draw_scrollbar_grip(
        fb, bar, vertical, start, length, thumb_hover ? GFX_PRIMARY_COLOR : GFX_SECONDARY_COLOR);
}

static void _draw_window_menu(gfx_framebuffer_t *fb, const _gui_window_t *window)
{
    const char *items[] = {"Minimize", "Maximize", "Close Tab", "Close Window"};
    gfx_rect_t rect = _window_menu_rect(window);
    if (window->maximized)
        items[1] = "Restore";
    if (window->menu_open)
        gui_menu_draw_popup(fb, &rect, items, window->hovered_item);
}

static bool _draw_window(
    _desktop_t *desktop, const _gui_window_t *window, const _gui_window_t *incoming)
{
    gfx_framebuffer_t *fb = &desktop->screen;
    _window_layout_t layout = _window_layout(window);
    if (window->minimized)
        return true;
    gfx_rect_t frame = layout.frame;
    gfx_fill_area(fb, frame.x, frame.y, frame.width, frame.height, GFX_PRIMARY_COLOR);
    _ogd_scroll_t scroll[2];
    if (!gui_surface_draw(
            desktop->client.core,
            window->tabs[window->active_tab].number,
            fb,
            layout.viewport,
            scroll))
        return false;
    int body_top = layout.title.y + layout.title.height - 1;
    gfx_draw_rect(
        fb,
        frame.x,
        body_top,
        frame.width,
        frame.y + frame.height - body_top,
        GFX_SECONDARY_COLOR,
        1);
    _draw_scrollbar(
        fb, layout.scrollbars[OGD_Y], OGD_Y, scroll[OGD_Y], window->scrollbar_hover[OGD_Y] - 1);
    _draw_scrollbar(
        fb, layout.scrollbars[OGD_X], OGD_X, scroll[OGD_X], window->scrollbar_hover[OGD_X] - 1);
    _draw_resize_grip(fb, layout.grip.x, layout.grip.y, layout.grip.width);
    _draw_window_tabs(desktop, window, incoming);
    _draw_window_menu(fb, window);
    return true;
}

static void _scrollbar_update_hover(_desktop_t *desktop, _gui_window_t *window, bool can_hover)
{
    _window_layout_t layout = _window_layout(window);
    int x = desktop->pointer_x, y = desktop->pointer_y;
    can_hover = can_hover && !gui_window_inside_rect(x, y, &layout.grip);
    for (_ogd_axis_t axis = OGD_X; axis <= OGD_Y; axis++) {
        gfx_rect_t bar = layout.scrollbars[axis];
        int point = 0;
        if (can_hover && gui_window_inside_rect(x, y, &bar))
            point = _scrollbar_pointer(bar, axis, x, y) + 1;
        if (point != window->scrollbar_hover[axis]) {
            window->scrollbar_hover[axis] = point;
            if (!window->minimized)
                gui_render_damage_ui(desktop, bar.x, bar.y, bar.width, bar.height);
        }
    }
}

static void _window_update_hover(_desktop_t *desktop)
{
    int x = desktop->pointer_x, y = desktop->pointer_y;
    int top = desktop->open_menu == MENUBAR_MENU_NONE ? _window_at(desktop, desktop->window_count)
                                                      : -1;
    for (int i = 0; i < desktop->window_count; ++i) {
        _gui_window_t *window = desktop->windows + i;
        int header = i == top ? _header_item_at(window, x, y) : WINDOW_BUTTON_NONE;
        int item = -1;
        if (i == top && window->menu_open) {
            gfx_rect_t rect = _window_menu_rect(window);
            item = gui_menu_item_at(&rect, x, y);
        }
        _scrollbar_update_hover(desktop, window, i == top && !window->menu_open);
        if (header != window->hovered_header || item != window->hovered_item) {
            window->hovered_header = header;
            window->hovered_item = item;
            gui_render_damage_window(desktop, window);
        }
    }
}

static int _drawn_window_count(const _desktop_t *desktop)
{
    return desktop->fusion_target >= 0 ? desktop->window_count - 1 : desktop->window_count;
}

bool gui_window_draw(_desktop_t *desktop)
{
    int count = _drawn_window_count(desktop);
    const _gui_window_t *source = count < desktop->window_count ? desktop->windows + count : NULL;
    for (int i = 0; i < count; ++i)
        if (!_draw_window(desktop, desktop->windows + i, i == desktop->fusion_target ? source : NULL))
            return false;
    return true;
}

static int _move_axis(int position, int32_t delta, uint32_t scale, uint32_t extent)
{
    int64_t next = (int64_t) position + (int64_t) delta * scale;
    return next < 0 ? 0 : next >= extent ? (int) (extent - 1u) : (int) next;
}

int gui_window_focused(const _desktop_t *desktop)
{
    for (int index = desktop->window_count - 1; index >= 0; --index)
        if (!desktop->windows[index].minimized)
            return index;
    return -1;
}

static uint32_t _modifiers(const _desktop_t *desktop)
{
    uint32_t held = desktop->held_modifiers;
    return ((held & 0x03u) != 0 ? OGD_MOD_SHIFT : 0u) | ((held & 0x0cu) != 0 ? OGD_MOD_CTRL : 0u)
           | ((held & 0xf0u) != 0 ? OGD_MOD_ALT : 0u) | (desktop->caps_lock ? OGD_MOD_CAPS : 0u);
}

void gui_window_key(_desktop_t *desktop, input_key_event_t input)
{
    if (input.key >= INPUT_KEY_LEFT_SHIFT && input.key <= INPUT_KEY_RIGHT_META) {
        uint32_t bit = 1u << (input.key - INPUT_KEY_LEFT_SHIFT);
        if (input.pressed)
            desktop->held_modifiers |= bit;
        else
            desktop->held_modifiers &= ~bit;
        return;
    }
    if (input.key == INPUT_KEY_CAPS_LOCK) {
        if (input.pressed && !desktop->caps_held)
            desktop->caps_lock = !desktop->caps_lock;
        desktop->caps_held = input.pressed;
        return;
    }
    if (desktop->open_menu != MENUBAR_MENU_NONE) {
        if (input.pressed && input.key == INPUT_KEY_ESCAPE)
            gui_menu_close(desktop);
        return;
    }
    int focused = gui_window_focused(desktop);
    if (focused < 0)
        return;
    _gui_window_t *window = desktop->windows + focused;
    if (window->menu_open) {
        if (input.pressed && input.key == INPUT_KEY_ESCAPE) {
            window->menu_open = 0;
            gui_render_damage_window(desktop, window);
        }
        return;
    }
    gfx_rect_t viewport = _window_layout(window).viewport;
    if (viewport.width > 0 && viewport.height > 0)
        gui_surface_key(
            desktop->client.core,
            window->tabs[window->active_tab].number,
            viewport,
            input,
            _modifiers(desktop));
}

static uint64_t _pointer_surface(const _desktop_t *desktop, gfx_rect_t *viewport)
{
    if (desktop->open_menu != MENUBAR_MENU_NONE)
        return 0;
    if (desktop->pointer_capture != 0) {
        for (int i = 0; i < desktop->window_count; ++i) {
            const _gui_window_t *window = desktop->windows + i;
            if (!window->minimized && !window->menu_open
                && (uint64_t) window->tabs[window->active_tab].number + 1u
                       == desktop->pointer_capture) {
                *viewport = _window_layout(window).viewport;
                return desktop->pointer_capture;
            }
        }
        return 0;
    }
    if (desktop->pointer_y < _window_desktop_top(&desktop->screen))
        return 0;
    int index = _window_at(desktop, desktop->window_count);
    if (index < 0 || desktop->windows[index].menu_open)
        return 0;
    const _gui_window_t *window = desktop->windows + index;
    *viewport = _window_layout(window).viewport;
    return gui_window_inside_rect(desktop->pointer_x, desktop->pointer_y, viewport)
               ? (uint64_t) window->tabs[window->active_tab].number + 1u
               : 0;
}

static void _surface_pointer(
    _desktop_t *desktop, uint64_t target, gfx_rect_t viewport, _ogd_pointer_phase_t phase)
{
    if (target != 0)
        gui_surface_pointer(
            desktop->client.core,
            (uint32_t) (target - 1u),
            viewport,
            desktop->pointer_x,
            desktop->pointer_y,
            phase,
            _modifiers(desktop));
}

static void _update_surface_pointer(_desktop_t *desktop, _ogd_pointer_phase_t phase)
{
    bool capture = desktop->pointer_capture != 0;
    gfx_rect_t viewport = {0};
    uint64_t target = _pointer_surface(desktop, &viewport);
    if (desktop->pointer_hover != target) {
        _surface_pointer(desktop, desktop->pointer_hover, (gfx_rect_t){0}, OGD_POINTER_LEAVE);
        desktop->pointer_hover = target;
    }
    if (capture || !desktop->pointer_pressed)
        _surface_pointer(desktop, target, viewport, capture ? phase : OGD_POINTER_MOVE);
    if (phase == OGD_POINTER_RELEASE || target == 0)
        desktop->pointer_capture = 0;
}

static gfx_rect_t _scale_rect(gfx_rect_t rect, uint32_t scale)
{
    return (gfx_rect_t){
        rect.x * (int) scale,
        rect.y * (int) scale,
        rect.width * (int) scale,
        rect.height * (int) scale};
}

static size_t _window_occluders(
    const _desktop_t *desktop, int index, int drawn_count, gfx_rect_t *out, size_t capacity)
{
    size_t count = gui_menu_rects(desktop, out, capacity);
    for (int j = index; j < drawn_count && count < capacity; ++j) {
        const _gui_window_t *above = desktop->windows + j;
        if (above->minimized)
            continue;
        if (j > index)
            out[count++] = (gfx_rect_t){above->x, above->y, above->width, above->height};
        if (above->menu_open && count < capacity)
            out[count++] = _window_menu_rect(above);
    }
    uint32_t scale = desktop->screen.display.scale;
    for (size_t i = 0; i < count; ++i)
        out[i] = _scale_rect(out[i], scale);
    return count;
}

void gui_window_present(_desktop_t *desktop)
{
    int drawn_count = _drawn_window_count(desktop);
    int focused = desktop->open_menu == MENUBAR_MENU_NONE ? gui_window_focused(desktop) : -1;
    for (int i = 0; i < desktop->window_count; ++i) {
        const _gui_window_t *window = desktop->windows + i;
        gfx_rect_t viewport = _window_layout(window).viewport;
        gfx_rect_t occluders[64];
        size_t occluder_count = _window_occluders(
            desktop, i, drawn_count, occluders, sizeof(occluders) / sizeof(occluders[0]));
        for (int tab = 0; tab < window->tab_count; ++tab) {
            uint32_t flags = 0;
            bool visible = i < drawn_count && !window->minimized && tab == window->active_tab
                           && viewport.width > 0 && viewport.height > 0;
            if (visible) {
                flags = GUI_SURFACE_VISIBLE;
                if (i == focused && !window->menu_open)
                    flags |= GUI_SURFACE_FOCUSED;
            }
            gui_surface_present(desktop->client.core, window->tabs[tab].number, viewport, flags);
            gui_surface_sync_viewports(
                desktop->client.core,
                window->tabs[tab].number,
                viewport,
                occluders,
                occluder_count,
                visible);
        }
    }
    if (!desktop->pointer_pressed)
        _update_surface_pointer(desktop, OGD_POINTER_MOVE);
    _window_update_hover(desktop);
}

void gui_window_input(_desktop_t *desktop, input_mouse_event_t input)
{
    const display_settings_t *display = &desktop->screen.display;
    desktop->pixel_x = _move_axis(desktop->pixel_x, input.dx, display->scale, display->width);
    desktop->pixel_y = _move_axis(desktop->pixel_y, input.dy, display->scale, display->height);
    _window_pointer_move(
        desktop, desktop->pixel_x / (int) display->scale, desktop->pixel_y / (int) display->scale);

    _ogd_pointer_phase_t phase = OGD_POINTER_MOVE;
    if (input.pressed != desktop->pointer_pressed) {
        desktop->pointer_pressed = input.pressed;
        phase = input.pressed ? OGD_POINTER_PRESS : OGD_POINTER_RELEASE;
        _window_pointer_button(desktop, input.pressed);
    }
    _update_surface_pointer(desktop, phase);
    gui_menu_update_hover(desktop);
}
