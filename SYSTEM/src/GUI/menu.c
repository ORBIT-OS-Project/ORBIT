/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#include "internal.h"

#define MENUBAR_SUBMENU_EXTRA 10
#define MENUBAR_MAX_ITEMS 4
#define MENUBAR_WINDOW_ICON_WIDTH 27
#define MENUBAR_MENU_TOP (MENUBAR_HEIGHT - 1)
#define SCALING_ITEM_COUNT 4
#define TEXT_PADDING 6

typedef struct
{
    int x, width;
    const char *title;
    int item_count;
    const char *items[MENUBAR_MAX_ITEMS];
} _menubar_entry_t;

static const char *const _scaling_items[SCALING_ITEM_COUNT] = {"1x", "2x", "3x", "4x"};
static const _menubar_entry_t _menubar_entries[] = {
    {0, 0, NULL, 0, {NULL}},
    {0, 0, "ORBIT", 3, {"About ORBIT", "Reboot", "Shutdown"}},
    {0, 0, "File", 2, {"New Window", "Close Window"}},
    {0, 0, "Edit", 4, {"Undo", "Cut", "Copy", "Paste"}},
    {0, 0, "View", 1, {"Scaling"}},
};

static _menubar_entry_t _menu_entry(int index)
{
    _menubar_entry_t entry = _menubar_entries[index];
    int i;
    for (i = MENUBAR_MENU_ORBIT; i < index; ++i)
        entry.x += gfx_text_width(_menubar_entries[i].title) + TEXT_PADDING * 2;
    entry.width = gfx_text_width(entry.title) + TEXT_PADDING * 2;
    return entry;
}

static int _max_text_width(const char *const *labels, int count)
{
    int width = 0, i;
    for (i = 0; i < count; ++i) {
        int item_width = gfx_text_width(labels[i]);
        if (item_width > width)
            width = item_width;
    }
    return width;
}

static int _text_menu_width(int menu)
{
    _menubar_entry_t entry = _menu_entry(menu);
    int width = _max_text_width(entry.items, entry.item_count) + TEXT_PADDING * 2 + 2;
    if (menu == MENUBAR_MENU_VIEW)
        width += MENUBAR_SUBMENU_EXTRA;
    return width;
}

static gfx_rect_t _scaling_rect(const _desktop_t *desktop)
{
    _menubar_entry_t view = _menu_entry(MENUBAR_MENU_VIEW);
    gfx_rect_t rect;
    rect.width = _max_text_width(_scaling_items, SCALING_ITEM_COUNT) + TEXT_PADDING * 2 + 2;
    rect.x = view.x + _text_menu_width(MENUBAR_MENU_VIEW);
    if (rect.x + rect.width > desktop->screen.ui_width)
        rect.x = view.x - rect.width;
    if (rect.x < 0)
        rect.x = 0;
    rect.y = MENUBAR_MENU_TOP;
    rect.height = SCALING_ITEM_COUNT * MENUBAR_ITEM_HEIGHT;
    return rect;
}

int gui_menu_item_at(const gfx_rect_t *rect, int x, int y)
{
    return gui_window_inside_rect(x, y, rect) ? (y - rect->y) / MENUBAR_ITEM_HEIGHT : -1;
}

static gfx_rect_t _menubar_popup_rect(const _desktop_t *desktop, int menu)
{
    gfx_rect_t rect = {0, MENUBAR_MENU_TOP, 0, 0};
    if (menu >= MENUBAR_MENU_ORBIT && menu <= MENUBAR_MENU_VIEW) {
        _menubar_entry_t entry = _menu_entry(menu);
        rect.x = entry.x;
        rect.width = _text_menu_width(menu);
        rect.height = entry.item_count * MENUBAR_ITEM_HEIGHT;
    } else if (menu == MENUBAR_MENU_WINDOWS) {
        int i;
        rect.width = gfx_text_width("No minimized windows") + TEXT_PADDING * 2 + 2;
        if (rect.width > desktop->screen.ui_width)
            rect.width = desktop->screen.ui_width;
        rect.x = desktop->screen.ui_width - rect.width;
        for (i = 0; i < desktop->window_count; ++i)
            if (desktop->windows[i].minimized)
                rect.height += MENUBAR_ITEM_HEIGHT;
    }
    return rect;
}

static size_t _menu_rects(
    const _desktop_t *desktop, int open_menu, int hovered_item, gfx_rect_t *out, size_t capacity)
{
    size_t count = 0;
    if (count < capacity)
        out[count++] = (gfx_rect_t){0, 0, desktop->screen.ui_width, MENUBAR_HEIGHT};
    if (open_menu == MENUBAR_MENU_NONE)
        return count;
    gfx_rect_t rect = _menubar_popup_rect(desktop, open_menu);
    if (rect.height == 0 && open_menu == MENUBAR_MENU_WINDOWS)
        rect.height = MENUBAR_ITEM_HEIGHT;
    if (rect.width > 0 && rect.height > 0 && count < capacity)
        out[count++] = rect;
    if (open_menu == MENUBAR_MENU_VIEW && hovered_item == 0 && count < capacity)
        out[count++] = _scaling_rect(desktop);
    return count;
}

size_t gui_menu_rects(const _desktop_t *desktop, gfx_rect_t *out, size_t capacity)
{
    return _menu_rects(desktop, desktop->open_menu, desktop->hovered_menu_item, out, capacity);
}

static void _damage_menu_state(_desktop_t *desktop, int open_menu, int hovered_item)
{
    gfx_rect_t rects[3];
    size_t count = _menu_rects(desktop, open_menu, hovered_item, rects, 3);
    for (size_t i = 0; i < count; ++i)
        gui_render_damage_ui(desktop, rects[i].x, rects[i].y, rects[i].width, rects[i].height);
}

static void _draw_window_menu_icon(gfx_framebuffer_t *fb, int selected)
{
    int x = fb->ui_width - MENUBAR_WINDOW_ICON_WIDTH;
    int center;
    gfx_color_t color = selected ? GFX_PRIMARY_COLOR : GFX_SECONDARY_COLOR;
    if (x < 0)
        x = 0;
    if (selected)
        gfx_fill_area(fb, x, 0, fb->ui_width - x, MENUBAR_HEIGHT, GFX_SECONDARY_COLOR);

    center = x + (fb->ui_width - x) / 2;
    gfx_draw_rect(fb, center - 6, (MENUBAR_HEIGHT - 11) / 2, 10, 8, color, 1);
    gfx_draw_rect(fb, center - 3, (MENUBAR_HEIGHT - 11) / 2 + 3, 10, 8, color, 1);
}

static void _draw_menu_title(gfx_framebuffer_t *fb, const _menubar_entry_t *entry, int selected)
{
    gfx_color_t color = GFX_SECONDARY_COLOR;
    if (selected) {
        gfx_fill_area(fb, entry->x, 0, entry->width, MENUBAR_HEIGHT, GFX_SECONDARY_COLOR);
        color = GFX_PRIMARY_COLOR;
    }
    gfx_draw_text(fb, entry->x + TEXT_PADDING, 1, entry->title, color);
}

static void _draw_menu_box(gfx_framebuffer_t *fb, const gfx_rect_t *rect)
{
    int height = rect->height > 0 ? rect->height : MENUBAR_ITEM_HEIGHT;
    gfx_fill_area(fb, rect->x, rect->y, rect->width, height, GFX_PRIMARY_COLOR);
    gfx_draw_rect(fb, rect->x, rect->y, rect->width, height, GFX_SECONDARY_COLOR, 1);
}

static void _draw_menu_row(
    gfx_framebuffer_t *fb, const gfx_rect_t *rect, int row, const char *label, int selected)
{
    int top = rect->y + row * MENUBAR_ITEM_HEIGHT;
    if (selected)
        gfx_fill_area(fb, rect->x, top, rect->width, MENUBAR_ITEM_HEIGHT, GFX_SECONDARY_COLOR);
    gui_draw_label(
        fb,
        rect->x + TEXT_PADDING + 1,
        top + 1,
        rect->width - 2 * (TEXT_PADDING + 1),
        label,
        selected ? GFX_PRIMARY_COLOR : GFX_SECONDARY_COLOR);
}

void gui_menu_draw_popup(
    gfx_framebuffer_t *fb, const gfx_rect_t *rect, const char *const *items, int hovered)
{
    int i;
    _draw_menu_box(fb, rect);
    for (i = 0; i < rect->height / MENUBAR_ITEM_HEIGHT; ++i)
        _draw_menu_row(fb, rect, i, items[i], i == hovered);
}

static void _draw_minimized_menu(_desktop_t *desktop, int hovered_item)
{
    gfx_framebuffer_t *fb = &desktop->screen;
    int row = 0, i;
    gfx_rect_t rect = _menubar_popup_rect(desktop, MENUBAR_MENU_WINDOWS);
    _draw_menu_box(fb, &rect);
    if (rect.height == 0) {
        _draw_menu_row(fb, &rect, 0, "No minimized windows", 0);
        return;
    }
    for (i = 0; i < desktop->window_count; ++i) {
        _gui_window_t *window = desktop->windows + i;
        if (window->minimized) {
            _draw_menu_row(
                fb, &rect, row, window->tabs[window->active_tab].title, row == hovered_item);
            ++row;
        }
    }
}

void gui_menu_draw_bar(_desktop_t *desktop)
{
    gfx_framebuffer_t *fb = &desktop->screen;
    _menubar_menu_t menu = (_menubar_menu_t) desktop->open_menu;
    int i;
    gfx_fill_area(fb, 0, 0, fb->ui_width, MENUBAR_HEIGHT, GFX_PRIMARY_COLOR);
    gfx_draw_line(
        fb, 0, MENUBAR_HEIGHT - 1, fb->ui_width - 1, MENUBAR_HEIGHT - 1, GFX_SECONDARY_COLOR);
    for (i = MENUBAR_MENU_ORBIT; i <= MENUBAR_MENU_VIEW; ++i) {
        _menubar_entry_t entry = _menu_entry(i);
        _draw_menu_title(fb, &entry, menu == (_menubar_menu_t) i || desktop->hovered_menu == i);
    }
    _draw_window_menu_icon(
        fb, menu == MENUBAR_MENU_WINDOWS || desktop->hovered_menu == MENUBAR_MENU_WINDOWS);
    if (menu >= MENUBAR_MENU_ORBIT && menu <= MENUBAR_MENU_VIEW) {
        _menubar_entry_t entry = _menu_entry(menu);
        gfx_rect_t rect = _menubar_popup_rect(desktop, menu);
        gui_menu_draw_popup(fb, &rect, entry.items, desktop->hovered_menu_item);
        if (menu == MENUBAR_MENU_VIEW) {
            gfx_draw_text(
                fb,
                rect.x + rect.width - TEXT_PADDING - gfx_text_width(">"),
                rect.y + 1,
                ">",
                desktop->hovered_menu_item == 0 ? GFX_PRIMARY_COLOR : GFX_SECONDARY_COLOR);
            if (desktop->hovered_menu_item == 0) {
                rect = _scaling_rect(desktop);
                gui_menu_draw_popup(fb, &rect, _scaling_items, desktop->hovered_submenu_item);
            }
        }
    } else if (menu == MENUBAR_MENU_WINDOWS)
        _draw_minimized_menu(desktop, desktop->hovered_menu_item);
}

static _menubar_menu_t _menubar_menu_at(const _desktop_t *desktop, int x, int y)
{
    int i;
    if (y < 0 || y >= MENUBAR_HEIGHT)
        return MENUBAR_MENU_NONE;
    for (i = MENUBAR_MENU_ORBIT; i <= MENUBAR_MENU_VIEW; ++i) {
        _menubar_entry_t entry = _menu_entry(i);
        if (x >= entry.x && x < entry.x + entry.width)
            return (_menubar_menu_t) i;
    }
    if (x >= desktop->screen.ui_width - MENUBAR_WINDOW_ICON_WIDTH && x < desktop->screen.ui_width)
        return MENUBAR_MENU_WINDOWS;
    return MENUBAR_MENU_NONE;
}

static int _menubar_menu_item_at(const _desktop_t *desktop, int x, int y)
{
    gfx_rect_t rect = _menubar_popup_rect(desktop, desktop->open_menu);
    return gui_menu_item_at(&rect, x, y);
}

static int _scaling_item_at(const _desktop_t *desktop, int x, int y)
{
    gfx_rect_t rect = _scaling_rect(desktop);
    return desktop->open_menu == MENUBAR_MENU_VIEW ? gui_menu_item_at(&rect, x, y) : -1;
}

static int _minimized_window_at(const _desktop_t *desktop, int row)
{
    int index;
    for (index = 0; index < desktop->window_count; ++index)
        if (desktop->windows[index].minimized && row-- == 0)
            return index;
    return -1;
}

void gui_menu_update_hover(_desktop_t *desktop)
{
    int open = desktop->open_menu;
    int old_item = desktop->hovered_menu_item;
    int old_submenu = desktop->hovered_submenu_item;
    int menu, item = -1, submenu = -1;

    menu = (int) _menubar_menu_at(desktop, desktop->pointer_x, desktop->pointer_y);
    if (desktop->open_menu != MENUBAR_MENU_NONE && menu != MENUBAR_MENU_NONE
        && menu != desktop->open_menu) {
        desktop->open_menu = menu;
        desktop->hovered_menu_item = -1;
        desktop->hovered_submenu_item = -1;
    }
    item = _menubar_menu_item_at(desktop, desktop->pointer_x, desktop->pointer_y);
    if (item < 0 && desktop->open_menu == MENUBAR_MENU_VIEW && desktop->hovered_menu_item == 0)
        submenu = _scaling_item_at(desktop, desktop->pointer_x, desktop->pointer_y);
    if (item < 0 && submenu >= 0)
        item = desktop->hovered_menu_item;
    if (open != desktop->open_menu || menu != desktop->hovered_menu || item != old_item
        || submenu != old_submenu) {
        _damage_menu_state(desktop, open, old_item);
        _damage_menu_state(desktop, desktop->open_menu, item);
    }
    desktop->hovered_menu = menu;
    desktop->hovered_menu_item = item;
    desktop->hovered_submenu_item = submenu;
}

void gui_menu_close(_desktop_t *desktop)
{
    _damage_menu_state(desktop, desktop->open_menu, desktop->hovered_menu_item);
    desktop->open_menu = MENUBAR_MENU_NONE;
    desktop->hovered_menu_item = -1;
    desktop->hovered_submenu_item = -1;
    desktop->action = GUI_DESKTOP_IDLE;
}

static void _activate_menu_item(_desktop_t *desktop, _menubar_menu_t menu, int item)
{
    int index = gui_window_focused(desktop);
    if (menu == MENUBAR_MENU_ORBIT && item == 0)
        gui_desktop_open_app(desktop, GUI_ABOUT_PATH, NULL, NULL);
    else if (menu == MENUBAR_MENU_ORBIT && item == 1)
        hal_reboot(desktop->client.core);
    else if (menu == MENUBAR_MENU_ORBIT && item == 2)
        hal_shutdown(desktop->client.core);
    else if (menu == MENUBAR_MENU_FILE && item == 0)
        gui_desktop_open_app(desktop, GUI_DEMO_PATH, "New Window", NULL);
    else if (menu == MENUBAR_MENU_FILE && item == 1 && index >= 0)
        gui_window_close(desktop, index);
}

static void _set_display_scale(_desktop_t *desktop, int scale)
{
    uint32_t value = (uint32_t) gui_window_limit(scale, 1, SCALING_ITEM_COUNT);
    if (desktop->screen.display.scale == value)
        return;
    if (!gui_display_control(desktop, DISPLAY_OP_SET_SCALE, &value, sizeof(value)))
        return;
    gfx_framebuffer_set_scale(&desktop->screen, value);
    gui_window_resize_all(desktop);
}

int gui_menu_bar_pointer_press(_desktop_t *desktop, int x, int y)
{
    _menubar_menu_t menu;
    int index, item;
    menu = _menubar_menu_at(desktop, x, y);
    if (menu != MENUBAR_MENU_NONE) {
        _damage_menu_state(desktop, desktop->open_menu, desktop->hovered_menu_item);
        desktop->open_menu = desktop->open_menu == (int) menu ? MENUBAR_MENU_NONE : (int) menu;
        desktop->hovered_menu_item = -1;
        desktop->hovered_submenu_item = -1;
        desktop->action = GUI_DESKTOP_IDLE;
        _damage_menu_state(desktop, desktop->open_menu, -1);
        return 1;
    }
    if (desktop->open_menu == MENUBAR_MENU_VIEW) {
        item = _scaling_item_at(desktop, x, y);
        if (item >= 0) {
            _set_display_scale(desktop, item + 1);
            gui_menu_close(desktop);
            return 1;
        }
    }
    item = _menubar_menu_item_at(desktop, x, y);
    if (item >= 0) {
        menu = (_menubar_menu_t) desktop->open_menu;
        if (menu == MENUBAR_MENU_WINDOWS) {
            index = _minimized_window_at(desktop, item);
            gui_menu_close(desktop);
            if (index >= 0)
                gui_window_activate(desktop, index);
            return 1;
        }
        if (menu == MENUBAR_MENU_VIEW && item == 0)
            return 1;
        _activate_menu_item(desktop, menu, item);
        gui_menu_close(desktop);
        return 1;
    }
    if (desktop->open_menu != MENUBAR_MENU_NONE) {
        gui_menu_close(desktop);
        return 1;
    }
    return 0;
}
