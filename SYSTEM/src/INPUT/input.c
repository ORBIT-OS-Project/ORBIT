/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#include <CORE/hal.h>
#include <CORE/rsmgr.h>
#include <INPUT/input.h>
#include <string.h>

#define QUEUE_CAPACITY 128u

static hal_lock_t _lock;

typedef struct
{
    mem_allocator_t allocator;
    vm_task_t *reader;
    uint32_t head, count, event_size;
    uint8_t events[];
} _input_queue_t;

static core_status_t _resolve(
    void *context, vm_task_t *caller, const char *path, void **resource, core_rsrc_kind_t *kind)
{
    if (caller->program != NULL)
        return CORE_ERROR_PERMISSION_DENIED;
    if (*path && strcmp(path, "/") != 0)
        return CORE_ERROR_NOT_FOUND;
    *resource = context;
    *kind = CORE_RSRC_KIND_RESOURCE;
    return CORE_OK;
}

static core_status_t _read(
    core_rsrc_job_t *job, _input_queue_t *queue, uint32_t capacity, void **out, uint32_t *size)
{
    uint32_t count = capacity / queue->event_size;
    if (!count)
        return CORE_ERROR_OUT_OF_RANGE;
    if (count > queue->count)
        count = queue->count;
    if (!count)
        return CORE_OK;
    uint8_t *bytes = core_rsrc_job_alloc(job, count * queue->event_size);
    if (!bytes)
        return CORE_ERROR_NO_MEMORY;
    for (uint32_t i = 0; i < count; ++i) {
        memcpy(
            bytes + i * queue->event_size,
            queue->events + queue->head * queue->event_size,
            queue->event_size);
        queue->head = (queue->head + 1u) % QUEUE_CAPACITY;
    }
    queue->count -= count;
    *out = bytes;
    *size = count * queue->event_size;
    return CORE_OK;
}

static core_status_t _write(_input_queue_t *queue, const void *input, uint32_t size)
{
    uint32_t pressed;
    if (size != queue->event_size)
        return CORE_ERROR_INVALID_ARGUMENT;
    memcpy(&pressed, (const uint8_t *) input + size - sizeof(pressed), sizeof(pressed));
    if (pressed > 1)
        return CORE_ERROR_INVALID_ARGUMENT;
    if (queue->count == QUEUE_CAPACITY)
        return CORE_ERROR_BUSY;
    uint32_t tail = (queue->head + queue->count) % QUEUE_CAPACITY;
    memcpy(queue->events + tail * size, input, size);
    ++queue->count;
    core_rsrc_task_notify(queue->reader);
    return CORE_OK;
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
    _input_queue_t *queue = resource;
    core_status_t status;
    (void) context;
    hal_lock_acquire(&_lock);
    switch (op) {
    case INPUT_OP_READ:
        queue->reader = caller;
        status = input_size ? CORE_ERROR_INVALID_ARGUMENT
                            : _read(job, queue, max_bytes, out_bytes, out_size);
        break;
    case INPUT_OP_WRITE:
        status = _write(queue, input, input_size);
        break;
    default:
        status = CORE_ERROR_NOT_SUPPORTED;
    }
    hal_lock_release(&_lock);
    return status;
}

static void _task_exit(void *context, vm_task_t *task)
{
    _input_queue_t *queue = context;
    hal_lock_acquire(&_lock);
    if (queue->reader == task)
        queue->reader = NULL;
    hal_lock_release(&_lock);
}

static void _destroy(void *context)
{
    _input_queue_t *queue = context;
    mem_free(queue->allocator, queue, sizeof(*queue) + QUEUE_CAPACITY * queue->event_size);
}

static core_status_t _mount(core_t *core, const char *path, uint32_t size)
{
    static const core_rsrc_ops_t ops
        = {.resolve = _resolve, .control = _control, .destroy = _destroy, .task_exit = _task_exit};
    _input_queue_t *queue;
    core_status_t status;

    queue = mem_alloc(core->allocator, sizeof(*queue) + QUEUE_CAPACITY * size);
    if (!queue)
        return CORE_ERROR_NO_MEMORY;
    *queue = (_input_queue_t){.allocator = core->allocator, .event_size = size};
    status = core_rsrc_mount(core, path, &ops, queue);
    if (status != CORE_OK)
        _destroy(queue);
    return status;
}

core_status_t input_init(core_t *core)
{
    core_status_t status;
    if (!core)
        return CORE_ERROR_INVALID_ARGUMENT;
    status = _mount(core, INPUT_KEYBOARD_PATH, sizeof(input_key_event_t));
    if (status != CORE_OK)
        return status;
    return _mount(core, INPUT_MOUSE_PATH, sizeof(input_mouse_event_t));
}

static bool _send(vm_task_t *client, core_rsrc_handle_t handle, const void *event, uint32_t size)
{
    core_rsrc_request_t request
        = {.op = CORE_RSRC_CONTROL,
           .handle = handle,
           .command = INPUT_OP_WRITE,
           .bytes = event,
           .byte_count = size};
    core_rsrc_result_t result;
    return core_rsrc_call(client, &request, &result, NULL) == CORE_OK;
}

bool input_send_key(vm_task_t *client, core_rsrc_handle_t keyboard, uint32_t key, bool pressed)
{
    input_key_event_t event = {key, pressed};
    return _send(client, keyboard, &event, sizeof(event));
}

bool input_send_mouse(
    vm_task_t *client, core_rsrc_handle_t mouse, int32_t dx, int32_t dy, bool pressed)
{
    input_mouse_event_t event = {dx, dy, pressed};
    return _send(client, mouse, &event, sizeof(event));
}
