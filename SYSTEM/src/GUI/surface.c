/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#include <CORE/tasks.h>
#include <limits.h>
#include <string.h>

#include "internal.h"

#define SURFACE_PATH "surface://"
#define SURFACE_PATH_SIZE sizeof(SURFACE_PATH "4294967295")
#define SURFACE_CLOSE_DELAY_MS 1500u

typedef struct _surface_store _surface_store_t;

typedef struct _surface_holder
{
    vm_task_t *task;
    struct _surface_holder *next;
} _surface_holder_t;

typedef struct _gui_image
{
    uint32_t id;
    uint32_t format;
    uint32_t width;
    uint32_t height;
    uint32_t byte_size;
    uint8_t *data;
    struct _gui_image *next;
} _gui_image_t;

typedef struct _surface
{
    uint32_t references, number, parent_surface;
    uint64_t revision, close_started;
    bool destroyed, presented;
    core_rsrc_job_t *reader;
    gui_surface_info_t info;
    _surface_store_t *store;
    mem_freelist_t heap;
    mem_pool_t nodes;
    ogd_document_t *document;
    _ogd_events_t events;
    _gui_image_t *images;
    uint32_t image_count, next_image_id;
    size_t image_bytes;
    vm_task_t *creator;
    _surface_holder_t *holders;
    struct _surface *next;
} _surface_t;

struct _surface_store
{
    mem_allocator_t allocator;
    mem_pool_t surface_pool, holder_pool;
    mem_arena_t scratch;
    _surface_t *surfaces;
    vm_task_t *compositor;
    gfx_framebuffer_t *screen;
    _gui_damage_t flush;
    uint64_t next_number, revision;
    uint32_t max_width, max_height;
};

static hal_lock_t _surface_lock;
static hal_lock_t _screen_lock;

void gui_surface_lock_screen(void)
{
    hal_lock_acquire(&_screen_lock);
}

void gui_surface_unlock_screen(void)
{
    hal_lock_release(&_screen_lock);
}

static _surface_t **_find_surface(_surface_store_t *store, uint32_t number)
{
    _surface_t **link = &store->surfaces;
    while (*link != NULL && (*link)->number != number)
        link = &(*link)->next;
    return link;
}

static _surface_holder_t **_find_holder(_surface_t *surface, vm_task_t *task)
{
    _surface_holder_t **link = &surface->holders;
    while (*link != NULL && (*link)->task != task)
        link = &(*link)->next;
    return link;
}

static _gui_image_t **_find_image(_surface_t *surface, uint32_t id)
{
    _gui_image_t **link = &surface->images;
    while (*link != NULL && (*link)->id != id)
        link = &(*link)->next;
    return link;
}

static uint64_t _touch(_surface_store_t *store)
{
    core_rsrc_task_notify(store->compositor);
    return ++store->revision;
}

static void _free_images(_surface_t *surface, bool native_only)
{
    _gui_image_t **link = &surface->images;
    while (*link != NULL) {
        _gui_image_t *image = *link;
        if (native_only && image->format != GUI_IMAGE_FORMAT_NATIVE) {
            link = &image->next;
            continue;
        }
        *link = image->next;
        surface->image_count--;
        surface->image_bytes -= image->byte_size;
        mem_freelist_free(&surface->heap, image->data);
        mem_freelist_free(&surface->heap, image);
    }
}

static void _destroy_surface(_surface_store_t *store, _surface_t **link)
{
    _surface_t *surface = *link;
    _surface_holder_t *holder;
    *link = surface->next;
    surface->destroyed = true;
    _touch(store);
    if (surface->reader != NULL)
        core_rsrc_job_wake(surface->reader);
    _free_images(surface, false);
    mem_pool_deinit(&surface->nodes);
    mem_freelist_deinit(&surface->heap);
    surface->document = NULL;
    while ((holder = surface->holders) != NULL) {
        surface->holders = holder->next;
        mem_pool_free(&store->holder_pool, holder);
    }
    if (--surface->references == 0)
        mem_pool_free(&store->surface_pool, surface);
}

static void _release(void *resource)
{
    _surface_t *surface = resource;
    if (surface == NULL)
        return;
    hal_lock_acquire(&_surface_lock);
    if (--surface->references == 0)
        mem_pool_free(&surface->store->surface_pool, surface);
    hal_lock_release(&_surface_lock);
}

static uint32_t _format_path(uint32_t number, char path[SURFACE_PATH_SIZE])
{
    char digits[SURFACE_PATH_SIZE];
    uint32_t count = 0, size = sizeof(SURFACE_PATH) - 1u;
    memcpy(path, SURFACE_PATH, size);
    do
        digits[count++] = (char) ('0' + number % 10u);
    while ((number /= 10u) != 0);
    while (count != 0)
        path[size++] = digits[--count];
    path[size] = '\0';
    return size;
}

static core_status_t _resolve(
    void *context,
    vm_task_t *caller,
    const char *path,
    void **out_resource,
    core_rsrc_kind_t *out_kind)
{
    _surface_store_t *store = context;
    _surface_t *surface;
    uint64_t number = 0;
    (void) caller;
    if (path[0] == '\0' || (path[0] == '/' && path[1] == '\0')) {
        *out_resource = NULL;
        *out_kind = CORE_RSRC_KIND_DIRECTORY;
        return CORE_OK;
    }
    if (*path++ != '/' || (*path == '0' && path[1] != '\0'))
        return CORE_ERROR_NOT_FOUND;
    for (; *path != '\0'; path++) {
        unsigned digit = (unsigned) (*path - '0');
        number = number * 10u + digit;
        if (digit > 9u || number > UINT32_MAX)
            return CORE_ERROR_NOT_FOUND;
    }
    hal_lock_acquire(&_surface_lock);
    surface = *_find_surface(store, (uint32_t) number);
    if (surface != NULL)
        surface->references++;
    hal_lock_release(&_surface_lock);
    if (surface == NULL)
        return CORE_ERROR_NOT_FOUND;
    *out_resource = surface;
    *out_kind = CORE_RSRC_KIND_RESOURCE;
    return CORE_OK;
}

static core_status_t _access(vm_task_t *caller, void *resource, uint32_t rights, bool shared)
{
    _surface_t *surface = resource;
    uint32_t allowed = surface == NULL ? GUI_SURFACE_RIGHT_CREATE
                                       : GUI_SURFACE_RIGHT_EDIT | GUI_SURFACE_RIGHT_EVENTS;
    core_status_t status = CORE_OK;
    if ((rights & ~allowed) != 0)
        return CORE_ERROR_PERMISSION_DENIED;
    if (surface == NULL)
        return CORE_OK;
    hal_lock_acquire(&_surface_lock);
    if (surface->destroyed)
        status = CORE_ERROR_NOT_FOUND;
    else if (surface->creator != caller && (!shared || *_find_holder(surface, caller) == NULL))
        status = CORE_ERROR_PERMISSION_DENIED;
    hal_lock_release(&_surface_lock);
    return status;
}

static core_status_t _describe(
    core_rsrc_job_t *job, void *context, void *resource, void **out_bytes, uint32_t *out_size)
{
    _surface_t *surface = resource;
    core_status_t status;
    (void) context;
    if (surface == NULL)
        return CORE_ERROR_NOT_SUPPORTED;
    hal_lock_acquire(&_surface_lock);
    status
        = surface->destroyed
              ? CORE_ERROR_NOT_FOUND
              : core_rsrc_copy_out(job, &surface->info, sizeof(surface->info), out_bytes, out_size);
    hal_lock_release(&_surface_lock);
    return status;
}

static uint32_t _viewport_size(uint32_t requested, uint32_t maximum)
{
    if (requested == 0)
        return 1u + (maximum - 1u) / 2u;
    return requested > maximum ? maximum : requested;
}

static uint32_t _creator_surface(_surface_store_t *store, vm_task_t *creator)
{
    uint32_t held = UINT32_MAX, owned = UINT32_MAX, owned_focused = UINT32_MAX;
    for (_surface_t *surface = store->surfaces; surface != NULL; surface = surface->next) {
        if (surface->destroyed)
            continue;
        bool focused = (surface->info.flags & GUI_SURFACE_FOCUSED) != 0;
        if (*_find_holder(surface, creator) != NULL) {
            if (focused)
                return surface->number;
            if (held == UINT32_MAX)
                held = surface->number;
        } else if (surface->creator == creator && surface->holders == NULL) {
            if (focused && owned_focused == UINT32_MAX)
                owned_focused = surface->number;
            else if (owned == UINT32_MAX)
                owned = surface->number;
        }
    }
    return held != UINT32_MAX ? held : owned_focused != UINT32_MAX ? owned_focused : owned;
}

static core_status_t _create(
    _surface_store_t *store, vm_task_t *creator, gui_surface_info_t info, _surface_t **out_surface)
{
    _surface_t *surface;
    if ((info.flags & ~(GUI_SURFACE_RESIZABLE | GUI_SURFACE_TAB)) != 0)
        return CORE_ERROR_INVALID_ARGUMENT;
    if (store->max_width == 0)
        return CORE_ERROR_NOT_SUPPORTED;
    if (!core_rsrc_task_is_active(creator))
        return CORE_ERROR_BUSY;
    if (store->next_number > UINT32_MAX)
        return CORE_ERROR_OUT_OF_RANGE;
    surface = mem_pool_alloc(&store->surface_pool);
    if (surface == NULL)
        return CORE_ERROR_NO_MEMORY;
    uint32_t parent_surface = (info.flags & GUI_SURFACE_TAB) != 0 ? _creator_surface(store, creator)
                                                                  : UINT32_MAX;
    info.width = _viewport_size(info.width, store->max_width);
    info.height = _viewport_size(info.height, store->max_height);
    info.flags &= GUI_SURFACE_RESIZABLE;
    *surface = (_surface_t){
        .references = 1,
        .number = (uint32_t) store->next_number++,
        .parent_surface = parent_surface,
        .revision = _touch(store),
        .info = info,
        .store = store,
        .next_image_id = 1u,
        .creator = creator,
        .next = store->surfaces,
    };
    mem_freelist_init(&surface->heap, store->allocator);
    mem_pool_init(&surface->nodes, store->allocator, sizeof(_ogd_node_t));
    store->surfaces = surface;
    *out_surface = surface;
    return CORE_OK;
}

static core_status_t _create_resource(
    core_rsrc_job_t *job,
    _surface_store_t *store,
    vm_task_t *creator,
    const void *input,
    uint32_t input_size,
    uint32_t max_bytes,
    void **out_bytes,
    uint32_t *out_size)
{
    char path[SURFACE_PATH_SIZE];
    uint32_t size = _format_path((uint32_t) store->next_number, path);
    gui_surface_info_t info;
    _surface_t *surface;
    core_status_t status;
    if (input_size != sizeof(info))
        return CORE_ERROR_INVALID_ARGUMENT;
    if (size > max_bytes)
        return CORE_ERROR_OUT_OF_RANGE;
    memcpy(&info, input, sizeof(info));
    status = _create(store, creator, info, &surface);
    if (status == CORE_OK) {
        status = core_rsrc_copy_out(job, path, size, out_bytes, out_size);
        if (status != CORE_OK)
            _destroy_surface(store, &store->surfaces);
    }
    return status;
}

static void _merge_expose(ogd_expose_event_t *dst, const ogd_expose_event_t *src)
{
    uint32_t ax0 = dst->expose_x, ay0 = dst->expose_y;
    uint32_t ax1 = ax0 + dst->expose_width, ay1 = ay0 + dst->expose_height;
    uint32_t bx0 = src->expose_x, by0 = src->expose_y;
    uint32_t bx1 = bx0 + src->expose_width, by1 = by0 + src->expose_height;
    uint32_t x0 = ax0 < bx0 ? ax0 : bx0;
    uint32_t y0 = ay0 < by0 ? ay0 : by0;
    uint32_t x1 = ax1 > bx1 ? ax1 : bx1;
    uint32_t y1 = ay1 > by1 ? ay1 : by1;
    *dst = *src;
    if (x0 > dst->width)
        x0 = dst->width;
    if (y0 > dst->height)
        y0 = dst->height;
    if (x1 > dst->width)
        x1 = dst->width;
    if (y1 > dst->height)
        y1 = dst->height;
    dst->expose_x = x0;
    dst->expose_y = y0;
    dst->expose_width = x1 > x0 ? x1 - x0 : 0;
    dst->expose_height = y1 > y0 ? y1 - y0 : 0;
}

static void _queue_event(_surface_t *surface, ogd_event_t event)
{
    if (event.type == 0 || (event.id == OGD_ANONYMOUS && event.type != OGD_EVENT_STATE))
        return;
    _ogd_events_t *queue = &surface->events;
    bool overflow = false;
    for (uint32_t i = 0; i < queue->count; ++i) {
        ogd_event_t *record = queue->records + i;
        if (record->type == event.type && record->id == event.id) {
            if (event.type == OGD_EVENT_CHANGE || event.type == OGD_EVENT_STATE) {
                record->data = event.data;
                return;
            }
            if (event.type == OGD_EVENT_EXPOSE) {
                _merge_expose(&record->data.expose, &event.data.expose);
                return;
            }
        }
        overflow |= record->type == OGD_EVENT_OVERFLOW;
    }
    if (event.type == OGD_EVENT_POINTER && event.data.pointer.kind == OGD_POINTER_EVENT_MOVE
        && queue->count > 0) {
        ogd_event_t *last = queue->records + (queue->count - 1u);
        if (last->type == OGD_EVENT_POINTER && last->id == event.id
            && last->data.pointer.kind == OGD_POINTER_EVENT_MOVE) {
            last->data = event.data;
            return;
        }
    }
    if (queue->count < OGD_EVENT_CAPACITY + overflow)
        queue->records[queue->count++] = event;
    else if (!overflow) {
        ogd_event_t over = {0};
        over.type = OGD_EVENT_OVERFLOW;
        queue->records[queue->count++] = over;
    } else
        return;
    if (surface->reader != NULL)
        core_rsrc_job_wake(surface->reader);
}

static uint32_t _focus_id(const ogd_document_t *doc)
{
    return doc == NULL || doc->focus == NULL ? OGD_ANONYMOUS : doc->focus->header.id;
}

static void _commit(
    _surface_store_t *store, _surface_t *surface, uint32_t focus, bool changed, ogd_event_t event)
{
    uint32_t current = _focus_id(surface->document);
    if (current != focus) {
        ogd_event_t out = {0}, in = {0};
        out.type = OGD_EVENT_FOCUS_OUT;
        out.id = focus;
        in.type = OGD_EVENT_FOCUS_IN;
        in.id = current;
        _queue_event(surface, out);
        _queue_event(surface, in);
    }
    _queue_event(surface, event);
    if (changed)
        surface->revision = _touch(store);
}

static void _commit_state(_surface_store_t *store, _surface_t *surface)
{
    ogd_event_t event;
    memset(&event, 0, sizeof(event));
    event.type = OGD_EVENT_STATE;
    event.data.state
        = (ogd_state_event_t){surface->info.width, surface->info.height, surface->info.flags};
    _commit(store, surface, _focus_id(surface->document), true, event);
}

static bool _image_byte_size(
    const display_settings_t *display,
    uint32_t format,
    uint32_t width,
    uint32_t height,
    uint32_t *out_bytes)
{
    uint64_t row_bytes;
    if (format == GUI_IMAGE_FORMAT_MASK)
        row_bytes = ((uint64_t) width + 7u) / 8u;
    else if (display == NULL)
        return width == 0 || height == 0 ? (*out_bytes = 0, true) : false;
    else if (display->mode == DISPLAY_MODE_TRUECOLOR)
        row_bytes = (uint64_t) width * (((uint64_t) display->bpp + 7u) / 8u);
    else if (display->mode == DISPLAY_MODE_INDEXED || display->mode == DISPLAY_MODE_MONOCHROME) {
        if (display->bpp == 0 || display->bpp > 8u || (8u % display->bpp) != 0)
            return false;
        row_bytes = ((uint64_t) width * display->bpp + 7u) / 8u;
    } else
        return false;
    if (height != 0 && row_bytes > UINT32_MAX / height)
        return false;
    *out_bytes = (uint32_t) (row_bytes * height);
    return true;
}

static core_status_t _create_image(
    core_rsrc_job_t *job,
    _surface_store_t *store,
    _surface_t *surface,
    const uint8_t *input,
    uint32_t input_size,
    uint32_t max_bytes,
    void **out_bytes,
    uint32_t *out_size)
{
    if (input_size < 12u)
        return CORE_ERROR_INVALID_ARGUMENT;
    uint32_t format = ogd_word(input);
    uint32_t width = ogd_word(input + 4u);
    uint32_t height = ogd_word(input + 8u);
    uint32_t expected = 0;
    const display_settings_t *display = store->screen != NULL ? &store->screen->display : NULL;
    if (width == 0 || height == 0 || format > GUI_IMAGE_FORMAT_MASK
        || !_image_byte_size(display, format, width, height, &expected)
        || input_size - 12u != expected)
        return CORE_ERROR_INVALID_ARGUMENT;
    if (max_bytes < sizeof(uint32_t) || surface->image_count >= GUI_MAX_IMAGES
        || expected > GUI_MAX_IMAGE_BYTES - surface->image_bytes || surface->next_image_id == 0)
        return CORE_ERROR_OUT_OF_RANGE;

    _gui_image_t *image = mem_freelist_alloc(&surface->heap, sizeof(*image));
    if (image == NULL)
        return CORE_ERROR_NO_MEMORY;
    uint8_t *data = mem_freelist_alloc(&surface->heap, expected);
    if (data == NULL) {
        mem_freelist_free(&surface->heap, image);
        return CORE_ERROR_NO_MEMORY;
    }
    memcpy(data, input + 12u, expected);
    uint32_t id = surface->next_image_id++;
    *image = (_gui_image_t){
        .id = id,
        .format = format,
        .width = width,
        .height = height,
        .byte_size = expected,
        .data = data,
        .next = surface->images,
    };
    uint8_t id_bytes[4];
    ogd_write_word(id_bytes, id);
    core_status_t status = core_rsrc_copy_out(job, id_bytes, sizeof(id_bytes), out_bytes, out_size);
    if (status != CORE_OK) {
        mem_freelist_free(&surface->heap, data);
        mem_freelist_free(&surface->heap, image);
        return status;
    }
    surface->images = image;
    surface->image_count++;
    surface->image_bytes += expected;
    return CORE_OK;
}

static core_status_t _destroy_image(_surface_t *surface, const uint8_t *input, uint32_t input_size)
{
    if (input_size != 4u)
        return CORE_ERROR_INVALID_ARGUMENT;
    uint32_t id = ogd_word(input);
    _gui_image_t **link = _find_image(surface, id);
    if (*link == NULL)
        return CORE_ERROR_NOT_FOUND;
    _gui_image_t *image = *link;
    *link = image->next;
    surface->image_count--;
    surface->image_bytes -= image->byte_size;
    mem_freelist_free(&surface->heap, image->data);
    mem_freelist_free(&surface->heap, image);
    return CORE_OK;
}

static core_status_t _text_width(
    core_rsrc_job_t *job,
    const uint8_t *input,
    uint32_t input_size,
    uint32_t max_bytes,
    void **out_bytes,
    uint32_t *out_size)
{
    if (input_size > OGD_MAX_STRING_BYTES || max_bytes < sizeof(uint32_t))
        return CORE_ERROR_OUT_OF_RANGE;
    if (input_size != 0 && (input == NULL || !ogd_valid_utf8(input, input_size)))
        return CORE_ERROR_INVALID_ARGUMENT;
    uint8_t width_bytes[4];
    ogd_write_word(width_bytes, (uint32_t) gfx_text_width_n(input, input_size));
    return core_rsrc_copy_out(job, width_bytes, sizeof(width_bytes), out_bytes, out_size);
}

static core_status_t _draw_step(
    const display_settings_t *display,
    _surface_t *surface,
    const uint8_t *bytes,
    uint32_t size,
    uint32_t *offset,
    uint32_t *out_cmd,
    const uint8_t **out_args,
    bool validate)
{
    if (size - *offset < 4u)
        return CORE_ERROR_INVALID_ARGUMENT;
    uint32_t cmd = ogd_word(bytes + *offset);
    uint32_t pos = *offset + 4u;
    uint32_t advance = 0;
    switch (cmd) {
    case GUI_DRAW_CMD_FILL:
    case GUI_DRAW_CMD_LINE:
        advance = 20u;
        break;
    case GUI_DRAW_CMD_RECT:
        advance = 24u;
        break;
    case GUI_DRAW_CMD_CLIP:
        advance = 16u;
        break;
    case GUI_DRAW_CMD_CLEAR_CLIP:
        advance = 0;
        break;
    case GUI_DRAW_CMD_TEXT: {
        if (size - pos < 16u)
            return CORE_ERROR_INVALID_ARGUMENT;
        uint32_t text_size = ogd_word(bytes + pos + 12u);
        if (validate && text_size > OGD_MAX_STRING_BYTES)
            return CORE_ERROR_OUT_OF_RANGE;
        uint32_t padded = ogd_padded_size(text_size);
        if (size - pos - 16u < padded || (validate && !ogd_valid_utf8(bytes + pos + 16u, text_size)))
            return CORE_ERROR_INVALID_ARGUMENT;
        advance = 16u + padded;
        break;
    }
    case GUI_DRAW_CMD_PIXELS: {
        if (size - pos < 16u)
            return CORE_ERROR_INVALID_ARGUMENT;
        uint32_t pixel_bytes = 0;
        if (!_image_byte_size(
                display,
                GUI_IMAGE_FORMAT_NATIVE,
                ogd_word(bytes + pos + 8u),
                ogd_word(bytes + pos + 12u),
                &pixel_bytes))
            return CORE_ERROR_INVALID_ARGUMENT;
        uint32_t padded = ogd_padded_size(pixel_bytes);
        if (padded < pixel_bytes || size - pos - 16u < padded)
            return CORE_ERROR_INVALID_ARGUMENT;
        advance = 16u + padded;
        break;
    }
    case GUI_DRAW_CMD_IMAGE: {
        if (size - pos < 32u)
            return CORE_ERROR_INVALID_ARGUMENT;
        if (validate) {
            _gui_image_t *image = *_find_image(surface, ogd_word(bytes + pos));
            uint32_t sx = ogd_word(bytes + pos + 12u), sy = ogd_word(bytes + pos + 16u);
            uint32_t w = ogd_word(bytes + pos + 20u), h = ogd_word(bytes + pos + 24u);
            if (image == NULL)
                return CORE_ERROR_NOT_FOUND;
            if (sx > image->width || sy > image->height
                || ((w != 0 || h != 0) && (w > image->width - sx || h > image->height - sy)))
                return CORE_ERROR_OUT_OF_RANGE;
        }
        advance = 32u;
        break;
    }
    default:
        return CORE_ERROR_INVALID_ARGUMENT;
    }
    if (size - pos < advance)
        return CORE_ERROR_INVALID_ARGUMENT;
    *out_cmd = cmd;
    *out_args = bytes + pos;
    *offset = pos + advance;
    return CORE_OK;
}

static gfx_rect_t _ui_to_screen(gfx_rect_t ui, uint32_t scale)
{
    int64_t x = (int64_t) ui.x * scale, y = (int64_t) ui.y * scale;
    int64_t w = (int64_t) ui.width * scale, h = (int64_t) ui.height * scale;
    x = x < INT_MIN ? INT_MIN : x > INT_MAX ? INT_MAX : x;
    y = y < INT_MIN ? INT_MIN : y > INT_MAX ? INT_MAX : y;
    w = w < 0 ? 0 : w > INT_MAX ? INT_MAX : w;
    h = h < 0 ? 0 : h > INT_MAX ? INT_MAX : h;
    return (gfx_rect_t){(int) x, (int) y, (int) w, (int) h};
}

static core_status_t _draw_viewport(
    _surface_store_t *store, _surface_t *surface, const uint8_t *input, uint32_t input_size)
{
    if (input_size < 4u)
        return CORE_ERROR_INVALID_ARGUMENT;
    uint32_t node_id = ogd_word(input);
    if (node_id == OGD_ANONYMOUS || surface->document == NULL)
        return CORE_ERROR_NOT_FOUND;
    _ogd_node_t *node = ogd_find_node(surface->document->root, node_id);
    if (node == NULL)
        return CORE_ERROR_NOT_FOUND;
    if (node->header.type != OGD_NODE_VIEWPORT)
        return CORE_ERROR_INVALID_ARGUMENT;

    const uint8_t *bytes = input + 4u;
    uint32_t size = input_size - 4u, offset = 0, cmd = 0;
    const uint8_t *args = NULL;
    const display_settings_t *display = store->screen != NULL ? &store->screen->display : NULL;
    while (offset < size) {
        core_status_t status = _draw_step(display, surface, bytes, size, &offset, &cmd, &args, true);
        if (status != CORE_OK)
            return status;
    }
    if (store->screen == NULL || !node->viewport_valid || node->visible_count == 0 || size == 0)
        return CORE_OK;

    gfx_framebuffer_t *fb = store->screen;
    gfx_rect_t saved_clip = fb->clip, batch_clip = {0};
    int ox = node->viewport_rect.x, oy = node->viewport_rect.y;
    bool has_clip = false, drew = false;
    offset = 0;

    while (offset < size) {
        _draw_step(display, surface, bytes, size, &offset, &cmd, &args, false);
        if (cmd == GUI_DRAW_CMD_CLIP) {
            uint32_t cw = ogd_word(args + 8u), ch = ogd_word(args + 12u);
            has_clip = true;
            batch_clip = (cw == 0 || ch == 0) ? (gfx_rect_t){0, 0, 0, 0}
                                              : _ui_to_screen(
                                                    (gfx_rect_t){
                                                        ox + (int) ogd_signed_word(args),
                                                        oy + (int) ogd_signed_word(args + 4u),
                                                        (int) cw,
                                                        (int) ch},
                                                    fb->display.scale);
            continue;
        }
        if (cmd == GUI_DRAW_CMD_CLEAR_CLIP) {
            has_clip = false;
            continue;
        }
        for (uint32_t v = 0; v < node->visible_count; ++v) {
            gfx_rect_t eff = has_clip ? gui_rect_intersect(node->visible_rects[v], batch_clip)
                                      : node->visible_rects[v];
            if (eff.width <= 0 || eff.height <= 0)
                continue;
            fb->clip = eff;
            switch (cmd) {
            case GUI_DRAW_CMD_FILL:
                gfx_fill_area_native(
                    fb,
                    ox + (int) ogd_signed_word(args),
                    oy + (int) ogd_signed_word(args + 4u),
                    (int) ogd_word(args + 8u),
                    (int) ogd_word(args + 12u),
                    ogd_word(args + 16u));
                break;
            case GUI_DRAW_CMD_RECT:
                gfx_draw_rect_native(
                    fb,
                    ox + (int) ogd_signed_word(args),
                    oy + (int) ogd_signed_word(args + 4u),
                    (int) ogd_word(args + 8u),
                    (int) ogd_word(args + 12u),
                    ogd_word(args + 16u),
                    (int) ogd_word(args + 20u));
                break;
            case GUI_DRAW_CMD_LINE:
                gfx_draw_line_native(
                    fb,
                    ox + (int) ogd_signed_word(args),
                    oy + (int) ogd_signed_word(args + 4u),
                    ox + (int) ogd_signed_word(args + 8u),
                    oy + (int) ogd_signed_word(args + 12u),
                    ogd_word(args + 16u));
                break;
            case GUI_DRAW_CMD_TEXT:
                gfx_draw_text_native(
                    fb,
                    ox + (int) ogd_signed_word(args),
                    oy + (int) ogd_signed_word(args + 4u),
                    args + 16u,
                    ogd_word(args + 12u),
                    ogd_word(args + 8u));
                break;
            case GUI_DRAW_CMD_PIXELS:
                gfx_blit_native(
                    fb,
                    ox + (int) ogd_signed_word(args),
                    oy + (int) ogd_signed_word(args + 4u),
                    0,
                    0,
                    (int) ogd_word(args + 8u),
                    (int) ogd_word(args + 12u),
                    (int) ogd_word(args + 8u),
                    args + 16u);
                break;
            case GUI_DRAW_CMD_IMAGE: {
                _gui_image_t *image = *_find_image(surface, ogd_word(args));
                int dx = ox + (int) ogd_signed_word(args + 4u);
                int dy = oy + (int) ogd_signed_word(args + 8u);
                uint32_t sx = ogd_word(args + 12u), sy = ogd_word(args + 16u);
                uint32_t w = ogd_word(args + 20u), h = ogd_word(args + 24u);
                if (w == 0 && h == 0) {
                    w = image->width - sx;
                    h = image->height - sy;
                }
                if (image->format == GUI_IMAGE_FORMAT_NATIVE)
                    gfx_blit_native(
                        fb,
                        dx,
                        dy,
                        (int) sx,
                        (int) sy,
                        (int) w,
                        (int) h,
                        (int) image->width,
                        image->data);
                else
                    gfx_draw_bitmap_native(
                        fb,
                        dx,
                        dy,
                        (int) sx,
                        (int) sy,
                        (int) w,
                        (int) h,
                        (int) image->width,
                        image->data,
                        ogd_word(args + 28u));
                break;
            }
            }
            gui_damage_add(&store->flush, eff, fb->display.width, fb->display.height);
            drew = true;
        }
    }

    fb->clip = saved_clip;
    if (drew) {
        node->clean_rect = node->visible_rects[0];
        for (uint32_t i = 1; i < node->visible_count; ++i)
            gui_rect_union(&node->clean_rect, &node->visible_rects[i]);
        if (store->compositor != NULL)
            core_rsrc_task_notify(store->compositor);
    }
    return CORE_OK;
}

static core_status_t _read_events(
    core_rsrc_job_t *job,
    _surface_t *surface,
    uint32_t input_size,
    uint32_t capacity,
    void **output,
    uint32_t *size)
{
    if (input_size != 0)
        return CORE_ERROR_INVALID_ARGUMENT;
    uint32_t count = capacity / sizeof(ogd_event_t);
    if (count == 0)
        return CORE_ERROR_OUT_OF_RANGE;
    if (surface->reader != NULL)
        return CORE_ERROR_BUSY;
    surface->reader = job;
    _ogd_events_t *queue = &surface->events;
    while (queue->count == 0 && !surface->destroyed) {
        hal_lock_release(&_surface_lock);
        bool active = core_rsrc_job_wait(job);
        hal_lock_acquire(&_surface_lock);
        if (!active && !surface->destroyed) {
            surface->reader = NULL;
            return CORE_ERROR_BUSY;
        }
    }
    surface->reader = NULL;
    if (surface->destroyed)
        return CORE_ERROR_BAD_HANDLE;
    if (count > queue->count)
        count = queue->count;
    core_status_t status
        = core_rsrc_copy_out(job, queue->records, count * sizeof(ogd_event_t), output, size);
    if (status == CORE_OK) {
        queue->count -= count;
        memmove(queue->records, queue->records + count, queue->count * sizeof(ogd_event_t));
    }
    return status;
}

static core_status_t _control(
    core_rsrc_job_t *job,
    void *context,
    vm_task_t *caller,
    void *resource,
    uint32_t op,
    const void *input,
    uint32_t input_size,
    uint32_t max_bytes,
    void **out_bytes,
    uint32_t *out_size)
{
    _surface_store_t *store = context;
    _surface_t *surface = resource;
    uint32_t right = op == GUI_SURFACE_OP_CREATE ? GUI_SURFACE_RIGHT_CREATE
                     : (op == GUI_SURFACE_OP_GET_VALUE || op == GUI_SURFACE_OP_READ_EVENTS)
                         ? GUI_SURFACE_RIGHT_EVENTS
                         : GUI_SURFACE_RIGHT_EDIT;
    core_status_t status;
    if (op < GUI_SURFACE_OP_ATTACH || op > GUI_SURFACE_OP_TEXT_WIDTH
        || (surface == NULL) != (op == GUI_SURFACE_OP_CREATE))
        return CORE_ERROR_NOT_SUPPORTED;
    if ((core_rsrc_job_rights(job) & right) == 0)
        return CORE_ERROR_PERMISSION_DENIED;
    if (op == GUI_SURFACE_OP_DRAW)
        hal_lock_acquire(&_screen_lock);
    hal_lock_acquire(&_surface_lock);
    if (surface == NULL)
        status
            = _create_resource(job, store, caller, input, input_size, max_bytes, out_bytes, out_size);
    else if (surface->destroyed)
        status = CORE_ERROR_BAD_HANDLE;
    else if (op == GUI_SURFACE_OP_READ_EVENTS)
        status = _read_events(job, surface, input_size, max_bytes, out_bytes, out_size);
    else if (op == GUI_SURFACE_OP_REQUEST_CLOSE) {
        status = input_size == 0 ? CORE_OK : CORE_ERROR_INVALID_ARGUMENT;
        if (status == CORE_OK)
            _destroy_surface(store, _find_surface(store, surface->number));
    } else if (op == GUI_SURFACE_OP_DRAW)
        status = _draw_viewport(store, surface, input, input_size);
    else if (op == GUI_SURFACE_OP_CREATE_IMAGE)
        status
            = _create_image(job, store, surface, input, input_size, max_bytes, out_bytes, out_size);
    else if (op == GUI_SURFACE_OP_DESTROY_IMAGE)
        status = _destroy_image(surface, input, input_size);
    else if (op == GUI_SURFACE_OP_TEXT_WIDTH)
        status = _text_width(job, input, input_size, max_bytes, out_bytes, out_size);
    else {
        uint32_t focus = _focus_id(surface->document);
        status = ogd_document_control(
            &surface->heap,
            &surface->nodes,
            job,
            &surface->document,
            &surface->events,
            op,
            input,
            input_size,
            max_bytes,
            out_bytes,
            out_size);
        if (status == CORE_OK && op != GUI_SURFACE_OP_GET_VALUE)
            _commit(store, surface, focus, true, (ogd_event_t){0});
    }
    hal_lock_release(&_surface_lock);
    if (op == GUI_SURFACE_OP_DRAW)
        hal_lock_release(&_screen_lock);
    return status;
}

static core_status_t _share(void *resource, vm_task_t *task)
{
    _surface_t *surface = resource;
    _surface_holder_t *holder;
    core_status_t status = CORE_OK;
    if (surface == NULL)
        return CORE_OK;
    hal_lock_acquire(&_surface_lock);
    if (surface->destroyed)
        status = CORE_ERROR_BAD_HANDLE;
    else if (surface->creator != task && *_find_holder(surface, task) == NULL) {
        holder = mem_pool_alloc(&surface->store->holder_pool);
        if (holder == NULL)
            status = CORE_ERROR_NO_MEMORY;
        else {
            holder->task = task;
            holder->next = surface->holders;
            surface->holders = holder;
        }
    }
    hal_lock_release(&_surface_lock);
    return status;
}

static void _task_exit(void *context, vm_task_t *task)
{
    _surface_store_t *store = context;
    _surface_t **link;
    hal_lock_acquire(&_surface_lock);
    if (store->compositor == task)
        store->compositor = NULL;
    link = &store->surfaces;
    while (*link != NULL) {
        _surface_t *surface = *link;
        _surface_holder_t **holder_link = _find_holder(surface, task);
        if (*holder_link != NULL) {
            _surface_holder_t *holder = *holder_link;
            *holder_link = holder->next;
            mem_pool_free(&store->holder_pool, holder);
        }
        if (surface->creator == task)
            surface->creator = NULL;
        if (surface->creator == NULL && surface->holders == NULL)
            _destroy_surface(store, link);
        else
            link = &surface->next;
    }
    hal_lock_release(&_surface_lock);
}

static void _clear(_surface_store_t *store)
{
    while (store->surfaces != NULL)
        _destroy_surface(store, &store->surfaces);
}

static void _destroy_store(_surface_store_t *store)
{
    mem_arena_deinit(&store->scratch);
    mem_pool_deinit(&store->holder_pool);
    mem_pool_deinit(&store->surface_pool);
    mem_free(store->allocator, store, sizeof(*store));
}

static void _destroy(void *context)
{
    hal_lock_acquire(&_surface_lock);
    _clear(context);
    hal_lock_release(&_surface_lock);
    _destroy_store(context);
}

static const core_rsrc_ops_t _surface_ops = {
    .resolve = _resolve,
    .describe = _describe,
    .control = _control,
    .destroy = _destroy,
    .release = _release,
    .access = _access,
    .share = _share,
    .task_exit = _task_exit,
};

static _surface_store_t *_store(core_t *core)
{
    return core_rsrc_mount_context(core, SURFACE_PATH, &_surface_ops);
}

core_status_t gui_surface_mount(vm_task_t *compositor, uint32_t width, uint32_t height)
{
    mem_allocator_t allocator = core_allocator(compositor->core);
    _surface_store_t *store = mem_alloc(allocator, sizeof(*store));
    core_status_t status;
    if (store == NULL)
        return CORE_ERROR_NO_MEMORY;
    *store = (_surface_store_t){
        .allocator = allocator, .compositor = compositor, .max_width = width, .max_height = height};
    mem_pool_init(&store->surface_pool, allocator, sizeof(_surface_t));
    mem_pool_init(&store->holder_pool, allocator, sizeof(_surface_holder_t));
    mem_arena_init(&store->scratch, allocator);
    status = core_rsrc_mount(compositor->core, SURFACE_PATH, &_surface_ops, store);
    if (status != CORE_OK)
        _destroy_store(store);
    return status;
}

void gui_surface_unmount(core_t *core)
{
    _surface_store_t *store = _store(core);
    if (store == NULL)
        return;
    hal_lock_acquire(&_surface_lock);
    _clear(store);
    store->compositor = NULL;
    store->screen = NULL;
    store->max_width = 0;
    hal_lock_release(&_surface_lock);
    core_rsrc_unmount(core, SURFACE_PATH);
}

void gui_surface_set_screen(core_t *core, gfx_framebuffer_t *screen)
{
    _surface_store_t *store = _store(core);
    if (store == NULL)
        return;
    hal_lock_acquire(&_surface_lock);
    store->screen = screen;
    hal_lock_release(&_surface_lock);
}

static void _emit_expose(
    _surface_t *surface,
    const display_settings_t *display,
    const _ogd_node_t *node,
    gfx_rect_t local)
{
    if (node->header.id == OGD_ANONYMOUS || node->viewport_rect.width <= 0
        || node->viewport_rect.height <= 0 || local.width <= 0 || local.height <= 0)
        return;
    ogd_event_t event = {0};
    event.type = OGD_EVENT_EXPOSE;
    event.id = node->header.id;
    event.data.expose = (ogd_expose_event_t){
        .width = (uint32_t) node->viewport_rect.width,
        .height = (uint32_t) node->viewport_rect.height,
        .expose_x = (uint32_t) local.x,
        .expose_y = (uint32_t) local.y,
        .expose_width = (uint32_t) local.width,
        .expose_height = (uint32_t) local.height,
        .mode = display->mode,
        .bpp = display->bpp,
    };
    memcpy(event.data.expose.format, &display->format, sizeof(event.data.expose.format));
    _queue_event(surface, event);
}

static void _expose_all_viewports(
    _surface_t *surface, const display_settings_t *display, _ogd_node_t *node)
{
    if (node == NULL)
        return;
    if (node->header.type == OGD_NODE_VIEWPORT && node->viewport_valid && node->visible_count > 0) {
        node->clean_rect = (gfx_rect_t){0};
        _emit_expose(
            surface,
            display,
            node,
            (gfx_rect_t){0, 0, node->viewport_rect.width, node->viewport_rect.height});
    }
    for (_ogd_node_t *child = node->first_child; child != NULL; child = child->next_sibling)
        _expose_all_viewports(surface, display, child);
}

void gui_surface_display_changed(core_t *core, const display_settings_t *settings)
{
    _surface_store_t *store = _store(core);
    if (store == NULL || settings == NULL)
        return;
    hal_lock_acquire(&_surface_lock);
    for (_surface_t *surface = store->surfaces; surface != NULL; surface = surface->next) {
        _free_images(surface, true);
        if (surface->document != NULL)
            _expose_all_viewports(surface, settings, surface->document->root);
    }
    hal_lock_release(&_surface_lock);
}

static uint32_t _compute_visible_rects(
    gfx_rect_t base,
    const gfx_rect_t *occluders,
    size_t occluder_count,
    gfx_rect_t *out,
    uint32_t capacity)
{
    gfx_rect_t temp[GUI_VIEWPORT_MAX_CLIPS];
    uint32_t count = 0;
    if (base.width <= 0 || base.height <= 0 || capacity == 0)
        return 0;
    out[count++] = base;
    for (size_t i = 0; i < occluder_count && count > 0; ++i) {
        uint32_t next = 0;
        for (uint32_t j = 0; j < count && next < capacity; ++j)
            next += gui_rect_subtract(out[j], occluders[i], temp + next, capacity - next);
        memcpy(out, temp, next * sizeof(*out));
        count = next;
    }
    return count;
}

static void _clear_viewports(_ogd_node_t *node)
{
    if (node == NULL)
        return;
    node->visible_count = 0;
    node->viewport_valid = false;
    node->clean_rect = (gfx_rect_t){0};
    for (_ogd_node_t *child = node->first_child; child != NULL; child = child->next_sibling)
        _clear_viewports(child);
}

static _surface_t *_acquire(core_t *core, uint32_t number, _surface_store_t **out_store)
{
    _surface_store_t *store = _store(core);
    _surface_t *surface;
    if (store == NULL)
        return NULL;
    hal_lock_acquire(&_surface_lock);
    surface = *_find_surface(store, number);
    if (surface == NULL)
        hal_lock_release(&_surface_lock);
    *out_store = store;
    return surface;
}

static gfx_rect_t _layout_viewport(const _surface_t *surface, gfx_rect_t viewport)
{
    if (surface->presented && (surface->info.flags & GUI_SURFACE_RESIZABLE) == 0) {
        viewport.width = (int) surface->info.width;
        viewport.height = (int) surface->info.height;
    }
    return viewport;
}

void gui_surface_sync_viewports(
    core_t *core,
    uint32_t number,
    gfx_rect_t viewport,
    const gfx_rect_t *occluders,
    size_t occluder_count,
    bool visible)
{
    _surface_store_t *store;
    hal_lock_acquire(&_screen_lock);
    _surface_t *surface = _acquire(core, number, &store);
    if (surface == NULL) {
        hal_lock_release(&_screen_lock);
        return;
    }
    ogd_document_t *doc = surface->document;
    if (doc == NULL || store->screen == NULL) {
        hal_lock_release(&_surface_lock);
        hal_lock_release(&_screen_lock);
        return;
    }
    if (!visible || (doc->root->header.flags & OGD_NODE_FLAG_HIDDEN) != 0 || viewport.width <= 0
        || viewport.height <= 0) {
        _clear_viewports(doc->root);
        hal_lock_release(&_surface_lock);
        hal_lock_release(&_screen_lock);
        return;
    }

    mem_arena_temp_t temp = mem_arena_temp_begin(&store->scratch);
    _ogd_box_t *boxes
        = ogd_document_layout(&store->scratch, doc, _layout_viewport(surface, viewport), viewport);
    if (boxes != NULL) {
        const display_settings_t *display = &store->screen->display;
        gfx_rect_t screen_bounds = {0, 0, (int) display->width, (int) display->height};
        for (uint32_t i = 0; i < doc->count; ++i) {
            _ogd_node_t *node = boxes[i].node;
            if (node->header.type != OGD_NODE_VIEWPORT)
                continue;
            bool hidden = (node->header.flags & OGD_NODE_FLAG_HIDDEN) != 0;
            for (const _ogd_node_t *p = node->parent; p != NULL && !hidden; p = p->parent)
                hidden = (p->header.flags & OGD_NODE_FLAG_HIDDEN) != 0;
            if (hidden || boxes[i].inner.width <= 0 || boxes[i].inner.height <= 0) {
                node->visible_count = 0;
                node->viewport_valid = false;
                node->clean_rect = (gfx_rect_t){0};
                continue;
            }
            gfx_rect_t content = boxes[i].inner;
            gfx_rect_t clipped = gui_rect_intersect(content, boxes[i].clip);
            gfx_rect_t screen_rect
                = gui_rect_intersect(_ui_to_screen(clipped, display->scale), screen_bounds);
            gfx_rect_t new_rects[GUI_VIEWPORT_MAX_CLIPS];
            uint32_t new_count = _compute_visible_rects(
                screen_rect, occluders, occluder_count, new_rects, GUI_VIEWPORT_MAX_CLIPS);
            bool changed
                = !node->viewport_valid
                  || memcmp(&node->viewport_rect, &content, sizeof(content)) != 0
                  || node->visible_count != new_count
                  || (new_count != 0
                      && memcmp(node->visible_rects, new_rects, new_count * sizeof(*new_rects))
                             != 0);
            bool full_keep = false;
            gfx_rect_t new_clean = node->clean_rect;
            if (changed) {
                new_clean = (gfx_rect_t){0};
                if (node->viewport_valid && node->clean_rect.width > 0
                    && node->clean_rect.height > 0 && node->visible_count == 1 && new_count == 1) {
                    gfx_rect_t old_clean
                        = gui_rect_intersect(node->visible_rects[0], node->clean_rect);
                    int dx = (content.x - node->viewport_rect.x) * (int) display->scale;
                    int dy = (content.y - node->viewport_rect.y) * (int) display->scale;
                    gfx_rect_t shifted
                        = {old_clean.x + dx, old_clean.y + dy, old_clean.width, old_clean.height};
                    gfx_rect_t keep = gui_rect_intersect(new_rects[0], shifted);
                    if (keep.width > 0 && keep.height > 0) {
                        gfx_copy_rect(
                            store->screen,
                            keep.x - dx,
                            keep.y - dy,
                            keep.x,
                            keep.y,
                            keep.width,
                            keep.height);
                        new_clean = keep;
                        full_keep = content.width == node->viewport_rect.width
                                    && content.height == node->viewport_rect.height
                                    && memcmp(&keep, &new_rects[0], sizeof(keep)) == 0;
                    }
                }
            }
            node->viewport_rect = content;
            node->visible_count = new_count;
            if (new_count != 0)
                memcpy(node->visible_rects, new_rects, new_count * sizeof(*new_rects));
            node->viewport_valid = true;
            node->clean_rect = new_clean;
            if (changed && !full_keep && new_count > 0)
                _emit_expose(
                    surface, display, node, (gfx_rect_t){0, 0, content.width, content.height});
        }
    }
    mem_arena_temp_end(temp);
    hal_lock_release(&_surface_lock);
    hal_lock_release(&_screen_lock);
}

static void _expose_damage_node(
    _surface_t *surface,
    const display_settings_t *display,
    const _ogd_node_t *node,
    gfx_rect_t screen_damage)
{
    if (node == NULL)
        return;
    if (node->header.type == OGD_NODE_VIEWPORT && node->viewport_valid && node->visible_count > 0) {
        gfx_rect_t hit = {0};
        for (uint32_t i = 0; i < node->visible_count; ++i) {
            gfx_rect_t part = gui_rect_intersect(node->visible_rects[i], screen_damage);
            if (part.width <= 0 || part.height <= 0)
                continue;
            if (hit.width == 0)
                hit = part;
            else
                gui_rect_union(&hit, &part);
        }
        if (hit.width > 0 && hit.height > 0) {
            int scale = (int) display->scale;
            int x0 = hit.x / scale - node->viewport_rect.x;
            int y0 = hit.y / scale - node->viewport_rect.y;
            int x1 = (hit.x + hit.width + scale - 1) / scale - node->viewport_rect.x;
            int y1 = (hit.y + hit.height + scale - 1) / scale - node->viewport_rect.y;
            if (x0 < 0)
                x0 = 0;
            if (y0 < 0)
                y0 = 0;
            if (x1 > node->viewport_rect.width)
                x1 = node->viewport_rect.width;
            if (y1 > node->viewport_rect.height)
                y1 = node->viewport_rect.height;
            if (x1 > x0 && y1 > y0)
                _emit_expose(surface, display, node, (gfx_rect_t){x0, y0, x1 - x0, y1 - y0});
        }
    }
    for (const _ogd_node_t *child = node->first_child; child != NULL; child = child->next_sibling)
        _expose_damage_node(surface, display, child, screen_damage);
}

void gui_surface_expose_damage(core_t *core, uint32_t number, gfx_rect_t screen_damage)
{
    _surface_store_t *store;
    _surface_t *surface = _acquire(core, number, &store);
    if (surface == NULL)
        return;
    if (surface->document != NULL && store->screen != NULL)
        _expose_damage_node(surface, &store->screen->display, surface->document->root, screen_damage);
    hal_lock_release(&_surface_lock);
}

static size_t _collect_clean_node(
    const _ogd_node_t *node, gfx_rect_t *out_rects, size_t count, size_t capacity)
{
    if (node == NULL)
        return count;
    if (node->header.type == OGD_NODE_VIEWPORT && node->viewport_valid && node->clean_rect.width > 0
        && node->clean_rect.height > 0) {
        for (uint32_t i = 0; i < node->visible_count && count < capacity; ++i) {
            gfx_rect_t part = gui_rect_intersect(node->visible_rects[i], node->clean_rect);
            if (part.width > 0 && part.height > 0)
                out_rects[count++] = part;
        }
    }
    for (const _ogd_node_t *child = node->first_child; child != NULL; child = child->next_sibling)
        count = _collect_clean_node(child, out_rects, count, capacity);
    return count;
}

size_t gui_surface_clean_viewports(core_t *core, gfx_rect_t *out_rects, size_t capacity)
{
    _surface_store_t *store = _store(core);
    size_t count = 0;
    if (store == NULL || out_rects == NULL || capacity == 0)
        return 0;
    hal_lock_acquire(&_surface_lock);
    for (const _surface_t *surface = store->surfaces; surface != NULL; surface = surface->next)
        if (surface->document != NULL)
            count = _collect_clean_node(surface->document->root, out_rects, count, capacity);
    hal_lock_release(&_surface_lock);
    return count;
}

bool gui_surface_take_flush(core_t *core, _gui_damage_t *out_flush)
{
    _surface_store_t *store = _store(core);
    if (store == NULL || out_flush == NULL)
        return false;
    hal_lock_acquire(&_surface_lock);
    *out_flush = store->flush;
    store->flush.count = 0;
    store->flush.full = false;
    hal_lock_release(&_surface_lock);
    return out_flush->full || out_flush->count > 0;
}

bool gui_surface_spawn(vm_task_t *creator, core_rsrc_handle_t package, uint32_t *number)
{
    _surface_store_t *store = _store(creator->core);
    const uint32_t rights = GUI_SURFACE_RIGHT_EDIT | GUI_SURFACE_RIGHT_EVENTS;
    _surface_t *surface;
    if (store == NULL)
        return false;
    hal_lock_acquire(&_surface_lock);
    core_status_t status
        = _create(store, creator, (gui_surface_info_t){.flags = GUI_SURFACE_RESIZABLE}, &surface);
    uint32_t id = status == CORE_OK ? surface->number : 0;
    hal_lock_release(&_surface_lock);
    if (status != CORE_OK)
        return false;

    char path[SURFACE_PATH_SIZE];
    _format_path(id, path);
    core_rsrc_request_t request = {.op = CORE_RSRC_OPEN, .rights = rights, .path = path};
    core_rsrc_result_t result;
    status = core_rsrc_call(creator, &request, &result, NULL);
    if (status == CORE_OK) {
        core_rsrc_handle_t child;
        const char binding[] = "surface";
        uint32_t words[] = {package, 0, 1, sizeof(binding) - 1u, rights, result.handle};
        uint8_t spawn[sizeof(words) + sizeof(binding) - 1u];
        memcpy(spawn, words, sizeof(words));
        memcpy(spawn + sizeof(words), binding, sizeof(binding) - 1u);
        status = core_task_spawn_request(creator, spawn, sizeof(spawn), &child);
        request = (core_rsrc_request_t){.op = CORE_RSRC_CLOSE, .handle = result.handle};
        core_rsrc_call(creator, &request, &result, NULL);
        if (status == CORE_OK) {
            request.handle = child;
            core_rsrc_call(creator, &request, &result, NULL);
        }
    }

    hal_lock_acquire(&_surface_lock);
    _surface_t **link = _find_surface(store, id);
    if (*link != NULL) {
        if (status != CORE_OK || (*link)->holders == NULL)
            _destroy_surface(store, link);
        else
            (*link)->creator = NULL;
    }
    hal_lock_release(&_surface_lock);
    if (status == CORE_OK && number != NULL)
        *number = id;
    return status == CORE_OK;
}

bool gui_surface_create_native(
    vm_task_t *creator, const char *title, const char *text, uint32_t *number)
{
    _surface_store_t *store = _store(creator->core);
    uint32_t title_size = (uint32_t) strlen(title), text_size = (uint32_t) strlen(text);
    uint32_t count = text_size == 0 ? 1u : 2u;
    const uint32_t prefix[] = {OGD_ANONYMOUS, OGD_APPEND, OGD_MAGIC, count};
    const ogd_node_t nodes[] = {
        {.type = OGD_NODE_BOX,
         .flags = OGD_NODE_FLAG_VERTICAL,
         .child_count = count - 1u,
         .padding = 10,
         .width = {OGD_SEMANTIC_SIZE_PERCENTAGE, 100},
         .height = {OGD_SEMANTIC_SIZE_PERCENTAGE, 100},
         .label_size = title_size},
        {.type = OGD_NODE_TEXT,
         .flags = OGD_NODE_FLAG_WRAP,
         .width = {OGD_SEMANTIC_SIZE_PERCENTAGE, 100},
         .height = {OGD_SEMANTIC_SIZE_AUTO, 0},
         .label_size = text_size},
    };
    uint32_t root_size = sizeof(ogd_node_t) + sizeof(ogd_layout_data_t);
    uint32_t size = sizeof(prefix) + root_size + ogd_padded_size(title_size)
                    + (count - 1u) * sizeof(ogd_node_t) + ogd_padded_size(text_size);
    uint8_t *tree, *at;
    mem_arena_temp_t temp;
    _surface_t *surface;
    core_status_t status;
    if (store == NULL)
        return false;
    hal_lock_acquire(&_surface_lock);
    temp = mem_arena_temp_begin(&store->scratch);
    at = tree = mem_arena_alloc(&store->scratch, size);
    if (tree == NULL) {
        hal_lock_release(&_surface_lock);
        return false;
    }
    memcpy(at, prefix, sizeof(prefix));
    at += sizeof(prefix);
    memcpy(at, nodes, sizeof(*nodes));
    memcpy(at + root_size, title, title_size);
    at += root_size + ogd_padded_size(title_size);
    if (count == 2) {
        memcpy(at, nodes + 1, sizeof(*nodes));
        memcpy(at + sizeof(*nodes), text, text_size);
    }
    status = _create(store, creator, (gui_surface_info_t){.flags = GUI_SURFACE_RESIZABLE}, &surface);
    if (status == CORE_OK) {
        status = ogd_document_control(
            &surface->heap,
            &surface->nodes,
            NULL,
            &surface->document,
            &surface->events,
            GUI_SURFACE_OP_ATTACH,
            tree,
            size,
            0,
            NULL,
            NULL);
        if (status != CORE_OK)
            _destroy_surface(store, &store->surfaces);
        else if (number != NULL)
            *number = surface->number;
    }
    mem_arena_temp_end(temp);
    hal_lock_release(&_surface_lock);
    return status == CORE_OK;
}

bool gui_surface_snapshot(
    core_t *core, mem_arena_t *arena, uint64_t *revision, _gui_surface_view_t **views, size_t *count)
{
    _surface_store_t *store = _store(core);
    _surface_t *surface;
    size_t size = 0;
    *views = NULL;
    *count = 0;
    if (store == NULL)
        return true;
    hal_lock_acquire(&_surface_lock);
    if (*revision != store->revision) {
        for (surface = store->surfaces; surface != NULL; surface = surface->next)
            size++;
        if (size != 0) {
            if (size > SIZE_MAX / sizeof(**views)
                || (*views = mem_arena_alloc(arena, size * sizeof(**views))) == NULL) {
                hal_lock_release(&_surface_lock);
                return false;
            }
            *count = size;
            for (surface = store->surfaces; surface != NULL; surface = surface->next) {
                _gui_surface_view_t *view = &(*views)[--size];
                *view = (_gui_surface_view_t){
                    .number = surface->number,
                    .parent_surface = surface->parent_surface,
                    .revision = surface->revision,
                    .info = surface->info,
                };
                ogd_document_title(surface->document, view->title, sizeof(view->title));
                if (view->title[0] == '\0')
                    memcpy(view->title, "Untitled", sizeof("Untitled"));
            }
        }
        *revision = store->revision;
    }
    hal_lock_release(&_surface_lock);
    return true;
}

static _ogd_scroll_t _root_scroll(const _ogd_node_t *root, const _ogd_box_t *box, _ogd_axis_t axis)
{
    int limit = box->scroll_max[axis];
    if (limit == 0 || (root->header.flags & (OGD_NODE_FLAG_HIDDEN | OGD_NODE_FLAG_DISABLED)) != 0)
        return (_ogd_scroll_t){0};
    int offset = root->scroll[axis] < limit ? root->scroll[axis] : limit;
    int page = axis == OGD_X ? box->inner.width : box->inner.height;
    return (_ogd_scroll_t){offset, limit, page};
}

bool gui_surface_draw(
    core_t *core, uint32_t number, gfx_framebuffer_t *fb, gfx_rect_t viewport, _ogd_scroll_t *scroll)
{
    scroll[OGD_X] = scroll[OGD_Y] = (_ogd_scroll_t){0};
    _surface_store_t *store;
    _surface_t *surface = _acquire(core, number, &store);
    if (surface == NULL)
        return true;
    bool drawn = true;
    ogd_document_t *doc = surface->document;
    if (doc != NULL && (doc->root->header.flags & OGD_NODE_FLAG_HIDDEN) == 0 && viewport.width > 0
        && viewport.height > 0) {
        mem_arena_temp_t temp = mem_arena_temp_begin(&store->scratch);
        _ogd_box_t *boxes = ogd_document_layout(
            &store->scratch, doc, _layout_viewport(surface, viewport), viewport);
        drawn = boxes != NULL;
        if (drawn) {
            scroll[OGD_X] = _root_scroll(doc->root, boxes, OGD_X);
            scroll[OGD_Y] = _root_scroll(doc->root, boxes, OGD_Y);
            ogd_document_paint(doc, boxes, fb, (surface->info.flags & GUI_SURFACE_FOCUSED) != 0);
        }
        mem_arena_temp_end(temp);
    }
    hal_lock_release(&_surface_lock);
    return drawn;
}

_ogd_scroll_t gui_surface_scroll(
    core_t *core, uint32_t number, gfx_rect_t viewport, _ogd_axis_t axis, int offset)
{
    _ogd_scroll_t info = {0};
    _surface_store_t *store;
    _surface_t *surface = _acquire(core, number, &store);
    if (surface == NULL)
        return info;
    ogd_document_t *doc = surface->document;
    if (doc != NULL) {
        mem_arena_temp_t temp = mem_arena_temp_begin(&store->scratch);
        _ogd_box_t *boxes = ogd_document_layout(
            &store->scratch, doc, _layout_viewport(surface, viewport), viewport);
        if (boxes != NULL) {
            info = _root_scroll(doc->root, boxes, axis);
            int target = offset < info.limit ? offset : info.limit;
            if (target >= 0 && info.limit > 0) {
                doc->root->scroll[axis] = target;
                if (target != info.offset)
                    surface->revision = _touch(store);
                info.offset = target;
            }
        }
        mem_arena_temp_end(temp);
    }
    hal_lock_release(&_surface_lock);
    return info;
}

void gui_surface_present(core_t *core, uint32_t number, gfx_rect_t viewport, uint32_t flags)
{
    _surface_store_t *store;
    _surface_t *surface = _acquire(core, number, &store);
    if (surface == NULL)
        return;
    gui_surface_info_t *info = &surface->info, old = *info;
    info->flags = (old.flags & ~(GUI_SURFACE_VISIBLE | GUI_SURFACE_FOCUSED)) | flags;
    if ((flags & GUI_SURFACE_VISIBLE) != 0
        && (!surface->presented || (info->flags & GUI_SURFACE_RESIZABLE) != 0)) {
        surface->presented = true;
        info->width = (uint32_t) viewport.width;
        info->height = (uint32_t) viewport.height;
    }
    if (surface->document != NULL && (old.flags & ~flags & GUI_SURFACE_FOCUSED) != 0)
        ogd_reset_pointer(surface->document);
    if (memcmp(&old, info, sizeof(old)) != 0)
        _commit_state(store, surface);
    hal_lock_release(&_surface_lock);
}

void gui_surface_request_close(vm_task_t *compositor, uint32_t number, uint64_t now)
{
    _surface_store_t *store;
    _surface_t *surface = _acquire(compositor->core, number, &store);
    if (surface == NULL)
        return;
    if (surface->creator == compositor && surface->holders == NULL)
        _destroy_surface(store, _find_surface(store, number));
    else if ((surface->info.flags & GUI_SURFACE_CLOSE_REQUESTED) == 0) {
        surface->info.flags |= GUI_SURFACE_CLOSE_REQUESTED;
        surface->close_started = now;
        _commit_state(store, surface);
    }
    hal_lock_release(&_surface_lock);
}

uint64_t gui_surface_expire(core_t *core, uint64_t now)
{
    _surface_store_t *store = _store(core);
    uint64_t deadline = UINT64_MAX;
    if (store == NULL)
        return deadline;
    hal_lock_acquire(&_surface_lock);
    for (_surface_t **link = &store->surfaces; *link != NULL;) {
        _surface_t *surface = *link;
        uint64_t expiry = surface->close_started + SURFACE_CLOSE_DELAY_MS;
        if ((surface->info.flags & GUI_SURFACE_CLOSE_REQUESTED) == 0)
            link = &surface->next;
        else if (now - surface->close_started >= SURFACE_CLOSE_DELAY_MS)
            _destroy_surface(store, link);
        else {
            deadline = expiry < deadline ? expiry : deadline;
            link = &surface->next;
        }
    }
    hal_lock_release(&_surface_lock);
    return deadline;
}

void gui_surface_pointer(
    core_t *core,
    uint32_t number,
    gfx_rect_t viewport,
    int x,
    int y,
    _ogd_pointer_phase_t phase,
    uint32_t modifiers)
{
    _surface_store_t *store;
    _surface_t *surface = _acquire(core, number, &store);
    if (surface == NULL)
        return;
    uint32_t focus = _focus_id(surface->document);
    ogd_event_t event = {0};
    bool changed = ogd_document_pointer(
        &store->scratch,
        surface->document,
        _layout_viewport(surface, viewport),
        viewport,
        x,
        y,
        phase,
        modifiers,
        &event);
    _commit(store, surface, focus, changed, event);
    hal_lock_release(&_surface_lock);
}

void gui_surface_key(
    core_t *core, uint32_t number, gfx_rect_t viewport, input_key_event_t key, uint32_t modifiers)
{
    _surface_store_t *store;
    _surface_t *surface = _acquire(core, number, &store);
    if (surface == NULL)
        return;
    uint32_t focus = _focus_id(surface->document);
    ogd_event_t event = {0};
    bool changed = ogd_document_key(
        &surface->heap,
        &store->scratch,
        surface->document,
        _layout_viewport(surface, viewport),
        viewport,
        key,
        modifiers,
        &event);
    _commit(store, surface, focus, changed, event);
    hal_lock_release(&_surface_lock);
}
