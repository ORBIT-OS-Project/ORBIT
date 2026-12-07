/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#ifndef GUI_INTERNAL_H
#define GUI_INTERNAL_H

#include <CORE/hal.h>
#include <CORE/rsmgr.h>
#include <GFX/gfx.h>
#include <GUI/desktop.h>
#include <GUI/ogd.h>
#include <GUI/surface.h>
#include <INPUT/input.h>

#define CURSOR_SIZE 16
#define WINDOW_MAX_TABS 8
#define MENUBAR_HEIGHT 18
#define MENUBAR_ITEM_HEIGHT 17
#define GUI_ABOUT_PATH "file://system/apps/about.orb"
#define GUI_DEMO_PATH "file://system/apps/gui-demo.orb"

#define OGD_MAX_NODES 1024u
#define OGD_MAX_STRING_BYTES 4096u
#define OGD_EVENT_CAPACITY 32u
#define GUI_VIEWPORT_MAX_CLIPS 32u
#define GUI_MAX_IMAGES 128u
#define GUI_MAX_IMAGE_BYTES (4u * 1024u * 1024u)

typedef struct _ogd_document ogd_document_t;

typedef struct
{
    ogd_event_t records[OGD_EVENT_CAPACITY + 1u];
    uint32_t count;
} _ogd_events_t;

typedef struct _ogd_node
{
    ogd_node_t header;
    uint32_t data_size;
    uint8_t *payload;
    int scroll[2];
    gfx_rect_t viewport_rect;
    gfx_rect_t visible_rects[GUI_VIEWPORT_MAX_CLIPS];
    gfx_rect_t clean_rect;
    uint32_t visible_count;
    bool viewport_valid;
    struct _ogd_node *parent, *first_child, *next_sibling;
} _ogd_node_t;

struct _ogd_document
{
    uint32_t count;
    _ogd_node_t *root, *focus, *hover, *pressed, *key_pressed;
    uint32_t caret, anchor, activation_key;
    int pointer_x, pointer_y;
    uint64_t last_click_ms;
    uint32_t last_click_id, click_count;
    int last_click_x, last_click_y;
};

typedef enum { OGD_X, OGD_Y } _ogd_axis_t;

typedef struct _ogd_box
{
    _ogd_node_t *node;
    const struct _ogd_box *parent;
    uint32_t end;
    int preferred, wrap_width;
    int size[2], position[2], scroll_max[2];
    gfx_rect_t area, inner, clip;
} _ogd_box_t;

typedef struct
{
    int offset, limit, page;
} _ogd_scroll_t;

typedef enum {
    OGD_POINTER_MOVE,
    OGD_POINTER_PRESS,
    OGD_POINTER_RELEASE,
    OGD_POINTER_LEAVE,
} _ogd_pointer_phase_t;

enum {
    OGD_MOD_SHIFT = 1u,
    OGD_MOD_CTRL = 2u,
    OGD_MOD_ALT = 4u,
    OGD_MOD_CAPS = 8u,
};

typedef struct
{
    uint32_t number;
    uint32_t parent_surface;
    uint64_t revision;
    gui_surface_info_t info;
    char title[32];
    bool shown;
} _gui_surface_view_t;

typedef struct
{
    gfx_rect_t rects[16];
    uint32_t count;
    bool full;
} _gui_damage_t;

typedef struct
{
    uint32_t number;
    uint64_t revision;
    char title[32];
} _gui_tab_t;

typedef struct
{
    int x, y, width, height;
    int restore_x, restore_y, restore_width, restore_height;
    _gui_tab_t tabs[WINDOW_MAX_TABS];
    int minimized, maximized;
    int tab_count, active_tab, menu_open, hovered_item, hovered_header;
    int scrollbar_hover[2];
} _gui_window_t;

typedef enum {
    GUI_DESKTOP_IDLE,
    GUI_DESKTOP_DRAG_WINDOW,
    GUI_DESKTOP_DRAG_TAB,
    GUI_DESKTOP_RESIZE_WINDOW,
    GUI_DESKTOP_SCROLL_WINDOW
} _gui_desktop_action_t;

typedef enum {
    MENUBAR_MENU_NONE,
    MENUBAR_MENU_ORBIT,
    MENUBAR_MENU_FILE,
    MENUBAR_MENU_EDIT,
    MENUBAR_MENU_VIEW,
    MENUBAR_MENU_WINDOWS
} _menubar_menu_t;

typedef struct
{
    vm_task_t client;
    mem_arena_t frame;
    core_rsrc_handle_t display, mouse, keyboard;
    uint64_t surface_revision;
    uint8_t *transfer;
    size_t transfer_size;
    gfx_framebuffer_t screen;
    _gui_damage_t damage;
    _gui_window_t *windows;
    int window_count, window_capacity;
    int open_menu, hovered_menu, hovered_menu_item, hovered_submenu_item;
    int pointer_x, pointer_y, pixel_x, pixel_y;
    bool pointer_pressed;
    uint64_t pointer_hover, pointer_capture;
    uint32_t held_modifiers;
    bool caps_lock, caps_held;
    _gui_desktop_action_t action;
    int drag_x, drag_y, drag_started, fusion_target;
    uint32_t scroll_surface;
    _ogd_axis_t scroll_axis;
    int scroll_grab;
    uint8_t *cursor_under;
    size_t cursor_under_size;
    gfx_rect_t cursor_saved_rect;
    bool cursor_drawn;
} _desktop_t;

static inline uint32_t ogd_word(const uint8_t *bytes)
{
    return (uint32_t) bytes[0] | ((uint32_t) bytes[1] << 8u) | ((uint32_t) bytes[2] << 16u)
           | ((uint32_t) bytes[3] << 24u);
}

static inline int64_t ogd_signed_word(const uint8_t *bytes)
{
    return (int32_t) ogd_word(bytes);
}

static inline void ogd_write_word(uint8_t *bytes, uint32_t value)
{
    for (unsigned i = 0; i < sizeof(value); i++)
        bytes[i] = (uint8_t) (value >> (i * 8u));
}

static inline uint32_t ogd_padded_size(uint32_t size)
{
    return (size + 3u) & ~3u;
}

static inline bool gui_rect_intersects(const gfx_rect_t *a, const gfx_rect_t *b)
{
    return a->x < b->x + b->width && b->x < a->x + a->width && a->y < b->y + b->height
           && b->y < a->y + a->height;
}

static inline void gui_rect_union(gfx_rect_t *rect, const gfx_rect_t *other)
{
    int right = rect->x + rect->width > other->x + other->width ? rect->x + rect->width
                                                                : other->x + other->width;
    int bottom = rect->y + rect->height > other->y + other->height ? rect->y + rect->height
                                                                   : other->y + other->height;
    if (other->x < rect->x)
        rect->x = other->x;
    if (other->y < rect->y)
        rect->y = other->y;
    rect->width = right - rect->x;
    rect->height = bottom - rect->y;
}

static inline gfx_rect_t gui_rect_intersect(gfx_rect_t a, gfx_rect_t b)
{
    int x = a.x > b.x ? a.x : b.x;
    int y = a.y > b.y ? a.y : b.y;
    int64_t ar = (int64_t) a.x + a.width, br = (int64_t) b.x + b.width;
    int64_t ab = (int64_t) a.y + a.height, bb = (int64_t) b.y + b.height;
    int64_t w = (ar < br ? ar : br) - x, h = (ab < bb ? ab : bb) - y;
    return (gfx_rect_t) {x, y, w > 0 ? (int) w : 0, h > 0 ? (int) h : 0};
}

static inline uint32_t gui_rect_subtract(
    gfx_rect_t rect, gfx_rect_t cut, gfx_rect_t *out, uint32_t capacity)
{
    gfx_rect_t hit = gui_rect_intersect(rect, cut);
    if (hit.width <= 0 || hit.height <= 0) {
        if (capacity > 0)
            out[0] = rect;
        return capacity > 0 ? 1u : 0u;
    }
    uint32_t count = 0;
    if (hit.y > rect.y && count < capacity)
        out[count++] = (gfx_rect_t) {rect.x, rect.y, rect.width, hit.y - rect.y};
    if (hit.y + hit.height < rect.y + rect.height && count < capacity)
        out[count++] = (gfx_rect_t) {
            rect.x, hit.y + hit.height, rect.width, rect.y + rect.height - hit.y - hit.height};
    if (hit.x > rect.x && count < capacity)
        out[count++] = (gfx_rect_t) {rect.x, hit.y, hit.x - rect.x, hit.height};
    if (hit.x + hit.width < rect.x + rect.width && count < capacity)
        out[count++] = (gfx_rect_t) {
            hit.x + hit.width, hit.y, rect.x + rect.width - hit.x - hit.width, hit.height};
    return count;
}

static inline void gui_damage_add(
    _gui_damage_t *damage, gfx_rect_t rect, uint32_t width, uint32_t height)
{
    if (damage->full || rect.width <= 0 || rect.height <= 0)
        return;
    rect = gui_rect_intersect(rect, (gfx_rect_t) {0, 0, (int) width, (int) height});
    if (rect.width <= 0 || rect.height <= 0)
        return;
    for (uint32_t i = 0; i < damage->count;) {
        if (gui_rect_intersects(&rect, damage->rects + i)) {
            gui_rect_union(&rect, damage->rects + i);
            damage->rects[i] = damage->rects[--damage->count];
            i = 0;
            continue;
        }
        ++i;
    }
    if (damage->count >= sizeof(damage->rects) / sizeof(damage->rects[0])) {
        damage->full = true;
        return;
    }
    damage->rects[damage->count++] = rect;
}

bool ogd_valid_utf8(const uint8_t *bytes, uint32_t size);

core_status_t ogd_document_control(
    mem_freelist_t *heap,
    mem_pool_t *nodes,
    core_rsrc_job_t *job,
    ogd_document_t **document,
    _ogd_events_t *events,
    uint32_t op,
    const uint8_t *input,
    uint32_t input_size,
    uint32_t max_bytes,
    void **out_bytes,
    uint32_t *out_size);
_ogd_node_t *ogd_find_node(_ogd_node_t *root, uint32_t id);
bool ogd_focusable(const _ogd_node_t *node);
bool ogd_set_focus(ogd_document_t *doc, _ogd_node_t *node);
void ogd_reset_pointer(ogd_document_t *doc);
_ogd_box_t *ogd_document_layout(
    mem_arena_t *arena, const ogd_document_t *doc, gfx_rect_t viewport, gfx_rect_t bounds);
uint32_t ogd_text_pointer(
    const ogd_document_t *doc, const _ogd_node_t *node, gfx_rect_t area, int x, int y);
uint32_t ogd_text_navigation(const ogd_document_t *doc, gfx_rect_t inner, uint32_t key);
bool ogd_document_pointer(
    mem_arena_t *scratch,
    ogd_document_t *doc,
    gfx_rect_t viewport,
    gfx_rect_t bounds,
    int x,
    int y,
    _ogd_pointer_phase_t phase,
    uint32_t modifiers,
    ogd_event_t *event);
bool ogd_document_key(
    mem_freelist_t *heap,
    mem_arena_t *scratch,
    ogd_document_t *doc,
    gfx_rect_t viewport,
    gfx_rect_t bounds,
    input_key_event_t event,
    uint32_t modifiers,
    ogd_event_t *output);

void ogd_document_paint(
    const ogd_document_t *document, _ogd_box_t *boxes, gfx_framebuffer_t *fb, bool focused);
void ogd_document_title(const ogd_document_t *document, char *title, size_t size);

core_status_t gui_surface_mount(vm_task_t *compositor, uint32_t width, uint32_t height);
void gui_surface_unmount(core_t *core);
void gui_surface_set_screen(core_t *core, gfx_framebuffer_t *screen);
void gui_surface_lock_screen(void);
void gui_surface_unlock_screen(void);
void gui_surface_display_changed(core_t *core, const display_settings_t *settings);
void gui_surface_sync_viewports(
    core_t *core,
    uint32_t number,
    gfx_rect_t viewport,
    const gfx_rect_t *occluders,
    size_t occluder_count,
    bool visible);
void gui_surface_expose_damage(core_t *core, uint32_t number, gfx_rect_t screen_damage);
size_t gui_surface_clean_viewports(core_t *core, gfx_rect_t *out_rects, size_t capacity);
bool gui_surface_take_flush(core_t *core, _gui_damage_t *out_flush);
bool gui_surface_spawn(vm_task_t *creator, core_rsrc_handle_t package, uint32_t *number);
bool gui_surface_create_native(
    vm_task_t *creator, const char *title, const char *text, uint32_t *number);
bool gui_surface_snapshot(
    core_t *core, mem_arena_t *arena, uint64_t *revision, _gui_surface_view_t **views, size_t *count);
bool gui_surface_draw(
    core_t *core, uint32_t number, gfx_framebuffer_t *fb, gfx_rect_t viewport, _ogd_scroll_t *scroll);
_ogd_scroll_t gui_surface_scroll(
    core_t *core, uint32_t number, gfx_rect_t viewport, _ogd_axis_t axis, int offset);
void gui_surface_present(core_t *core, uint32_t number, gfx_rect_t viewport, uint32_t flags);
void gui_surface_request_close(vm_task_t *compositor, uint32_t number, uint64_t now);
uint64_t gui_surface_expire(core_t *core, uint64_t now);
void gui_surface_pointer(
    core_t *core,
    uint32_t number,
    gfx_rect_t viewport,
    int x,
    int y,
    _ogd_pointer_phase_t phase,
    uint32_t modifiers);
void gui_surface_key(
    core_t *core, uint32_t number, gfx_rect_t viewport, input_key_event_t event, uint32_t modifiers);

bool gui_desktop_open_app(
    _desktop_t *desktop, const char *path, const char *fallback_title, uint32_t *number);

bool gui_display_control(_desktop_t *desktop, uint32_t command, const void *input, uint32_t size);

void gui_window_resize_all(_desktop_t *desktop);
gfx_rect_t gui_window_rect(int x, int y, int width, int height);
int gui_window_inside_rect(int x, int y, const gfx_rect_t *rect);
int gui_window_limit(int value, int low, int high);
_gui_window_t *gui_window_activate(_desktop_t *desktop, int index);
void gui_window_close(_desktop_t *desktop, int index);
bool gui_window_sync_surfaces(_desktop_t *desktop);
bool gui_window_draw(_desktop_t *desktop);
void gui_window_input(_desktop_t *desktop, input_mouse_event_t input);
void gui_window_key(_desktop_t *desktop, input_key_event_t input);
void gui_window_present(_desktop_t *desktop);
int gui_window_focused(const _desktop_t *desktop);

void gui_draw_label(
    gfx_framebuffer_t *fb, int x, int y, int width, const char *label, gfx_color_t color);

int gui_menu_item_at(const gfx_rect_t *rect, int x, int y);
size_t gui_menu_rects(const _desktop_t *desktop, gfx_rect_t *out, size_t capacity);
void gui_menu_draw_popup(
    gfx_framebuffer_t *fb, const gfx_rect_t *rect, const char *const *items, int hovered);
void gui_menu_draw_bar(_desktop_t *desktop);
void gui_menu_close(_desktop_t *desktop);
void gui_menu_update_hover(_desktop_t *desktop);
int gui_menu_bar_pointer_press(_desktop_t *desktop, int x, int y);

void gui_render_damage_ui(_desktop_t *desktop, int x, int y, int width, int height);
void gui_render_damage_window(_desktop_t *desktop, const _gui_window_t *window);
bool gui_render_desktop(_desktop_t *desktop);

#endif
