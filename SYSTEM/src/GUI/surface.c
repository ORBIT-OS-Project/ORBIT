/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#include <CORE/tasks.h>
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

typedef struct _surface
{
    uint32_t references, number;
    uint64_t revision, close_started;
    bool destroyed, presented;
    core_rsrc_job_t *reader;
    gui_surface_info_t info;
    _surface_store_t *store;
    mem_freelist_t heap;
    mem_pool_t nodes;
    ogd_document_t *document;
    _ogd_events_t events;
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
    uint64_t next_number, revision;
    uint32_t max_width, max_height;
};

static hal_lock_t _surface_lock;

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

static uint64_t _touch(_surface_store_t *store)
{
    core_rsrc_task_notify(store->compositor);
    return ++store->revision;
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

static core_status_t _create(
    _surface_store_t *store, vm_task_t *creator, gui_surface_info_t info, _surface_t **out_surface)
{
    _surface_t *surface;
    if ((info.flags & ~GUI_SURFACE_RESIZABLE) != 0)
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
    info.width = _viewport_size(info.width, store->max_width);
    info.height = _viewport_size(info.height, store->max_height);
    *surface = (_surface_t){
        .references = 1,
        .number = (uint32_t) store->next_number++,
        .revision = _touch(store),
        .info = info,
        .store = store,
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

static void _queue_event(_surface_t *surface, ogd_event_t event)
{
    if (event.type == 0 || (event.id == OGD_ANONYMOUS && event.type != OGD_EVENT_STATE))
        return;
    _ogd_events_t *queue = &surface->events;
    bool overflow = false;
    for (uint32_t i = 0; i < queue->count; ++i) {
        ogd_event_t *record = queue->records + i;
        if ((event.type == OGD_EVENT_CHANGE || event.type == OGD_EVENT_STATE)
            && record->type == event.type && record->id == event.id)
            return;
        overflow |= record->type == OGD_EVENT_OVERFLOW;
    }
    if (queue->count < OGD_EVENT_CAPACITY + overflow)
        queue->records[queue->count++] = event;
    else if (!overflow)
        queue->records[queue->count++] = (ogd_event_t){OGD_EVENT_OVERFLOW, 0};
    else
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
        _queue_event(surface, (ogd_event_t){OGD_EVENT_FOCUS_OUT, focus});
        _queue_event(surface, (ogd_event_t){OGD_EVENT_FOCUS_IN, current});
    }
    _queue_event(surface, event);
    if (changed)
        surface->revision = _touch(store);
}

static void _commit_state(_surface_store_t *store, _surface_t *surface)
{
    _commit(store, surface, _focus_id(surface->document), true, (ogd_event_t){OGD_EVENT_STATE, 0});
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
    uint32_t right = op == GUI_SURFACE_OP_CREATE      ? GUI_SURFACE_RIGHT_CREATE
                     : op >= GUI_SURFACE_OP_GET_VALUE ? GUI_SURFACE_RIGHT_EVENTS
                                                      : GUI_SURFACE_RIGHT_EDIT;
    core_status_t status;
    if (op < GUI_SURFACE_OP_ATTACH || op > GUI_SURFACE_OP_CREATE
        || (surface == NULL) != (op == GUI_SURFACE_OP_CREATE))
        return CORE_ERROR_NOT_SUPPORTED;
    if ((core_rsrc_job_rights(job) & right) == 0)
        return CORE_ERROR_PERMISSION_DENIED;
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
    } else {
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
    store->max_width = 0;
    hal_lock_release(&_surface_lock);
    core_rsrc_unmount(core, SURFACE_PATH);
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
        {.type = OGD_NODE_COLUMN,
         .child_count = count - 1u,
         .padding = 10,
         .width = {OGD_SEMANTIC_SIZE_PERCENTAGE, 100, 0},
         .height = {OGD_SEMANTIC_SIZE_PERCENTAGE, 100, 0},
         .label_size = title_size},
        {.type = OGD_NODE_TEXT,
         .flags = OGD_NODE_FLAG_WRAP,
         .width = {OGD_SEMANTIC_SIZE_PERCENTAGE, 100, 0},
         .height = {OGD_SEMANTIC_SIZE_TEXT, 0, 100},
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

static gfx_rect_t _layout_viewport(const _surface_t *surface, gfx_rect_t viewport)
{
    if (surface->presented && (surface->info.flags & GUI_SURFACE_RESIZABLE) == 0) {
        viewport.width = (int) surface->info.width;
        viewport.height = (int) surface->info.height;
    }
    return viewport;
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
