/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#include <CORE/fs.h>
#include <CORE/hal.h>
#include <string.h>

#include "internal.h"

typedef struct _core_task_record core_task_record_t;

typedef enum {
    _TASK_RSRC_TASK = 1,
    _TASK_RSRC_ARGS,
    _TASK_RSRC_ARG,
    _TASK_RSRC_RESOURCES
} _task_rsrc_kind_t;

typedef struct
{
    uint32_t kind;
    core_task_record_t *record;
} _task_rsrc_t;

typedef struct
{
    uint32_t kind;
    uint8_t *bytes;
    uint32_t size;
} _task_arg_t;

typedef struct
{
    char *name;
    char *path;
    uint32_t rights;
    uint32_t kind;
    core_rsrc_handle_t handle;
} _task_binding_t;

struct _core_task_record
{
    _task_rsrc_t self;
    _task_rsrc_t args;
    _task_rsrc_t resources;
    core_task_id_t id;
    core_t *core;
    vm_task_t *task;
    uint32_t references;
    bool owned;
    bool killed;
    core_task_record_t *next;
    _task_arg_t *arg_entries;
    uint32_t arg_count;
    _task_binding_t *bindings;
    uint32_t binding_count;
};

static int _task_root;

static hal_lock_t _task_lock;

static core_task_record_t *_find_locked(core_t *core, core_task_id_t id)
{
    core_task_record_t *record;
    record = core->task_registry;
    while (record != NULL) {
        if (record->id == id)
            return record;
        record = record->next;
    }
    return NULL;
}

static core_task_state_t _state(const core_task_record_t *record)
{
    if (record->killed)
        return CORE_TASK_KILLED;
    return record->task == NULL ? CORE_TASK_FINISHED : CORE_TASK_RUNNING;
}

static void _unref_locked(core_task_record_t *record)
{
    core_task_record_t **link;
    if (--record->references != 0)
        return;
    link = &record->core->task_registry;
    while (*link != NULL && *link != record)
        link = &(*link)->next;
    if (*link != NULL)
        *link = record->next;
    mem_pool_free(&record->core->task_records, record);
}

static core_task_record_t *_record_of(void *resource)
{
    if (resource == (void *) &_task_root || *(const uint32_t *) resource == _TASK_RSRC_ARG)
        return NULL;
    return ((_task_rsrc_t *) resource)->record;
}

static void _release(void *resource)
{
    core_task_record_t *record = _record_of(resource);
    if (record == NULL)
        return;
    hal_lock_acquire(&_task_lock);
    _unref_locked(record);
    hal_lock_release(&_task_lock);
}

static void *_retain_locked(void *resource)
{
    core_task_record_t *record = _record_of(resource);
    if (record != NULL)
        record->references++;
    return resource;
}

static bool _read_word(const uint8_t *data, uint32_t size, uint32_t *offset, uint32_t *out)
{
    if (*offset > size || size - *offset < sizeof(*out))
        return false;
    memcpy(out, data + *offset, sizeof(*out));
    *offset += sizeof(*out);
    return true;
}

static char *_copy_string(mem_arena_t *arena, const char *string)
{
    size_t size = strlen(string) + 1u;
    char *copy = mem_arena_alloc(arena, size);
    if (copy != NULL)
        memcpy(copy, string, size);
    return copy;
}

static char *_copy_path(mem_arena_t *arena, const char *path)
{
    if (path == NULL || path[0] != '/')
        return NULL;
    return _copy_string(arena, path);
}

static bool _valid_relative_path(const char *path)
{
    while (*path != '\0') {
        const char *slash = strchr(path, '/');
        size_t size = slash == NULL ? strlen(path) : (size_t) (slash - path);
        if ((size == 1u && path[0] == '.') || (size == 2u && path[0] == '.' && path[1] == '.'))
            return false;
        if (slash == NULL)
            break;
        path = slash + 1;
    }
    return true;
}

static void _package_name(vm_task_t *task, const void **out_bytes, uint32_t *out_size)
{
    const vm_header_t *header;
    uint32_t pool_start, cursor, size;
    *out_bytes = NULL;
    *out_size = 0;
    if (task == NULL || task->program == NULL)
        return;
    header = (const vm_header_t *) task->program;
    pool_start = (uint32_t) sizeof(vm_header_t);
    if (task->program_size < pool_start || header->constants_size > task->program_size - pool_start)
        return;
    cursor = 0;
    while (cursor < header->constants_size) {
        if (header->constants_size - cursor < sizeof(size))
            return;
        memcpy(&size, (const uint8_t *) task->program + pool_start + cursor, sizeof(size));
        if (size > header->constants_size - cursor - sizeof(size))
            return;
        if (cursor == header->name) {
            *out_bytes = (const uint8_t *) task->program + pool_start + cursor + sizeof(size);
            *out_size = size;
            return;
        }
        cursor += sizeof(size) + size;
    }
}

static core_status_t _copy_arg(mem_arena_t *arena, _task_arg_t *arg, const void *bytes, uint32_t size)
{
    arg->kind = _TASK_RSRC_ARG;
    arg->size = size;
    arg->bytes = mem_arena_alloc(arena, size);
    if (arg->bytes == NULL)
        return CORE_ERROR_NO_MEMORY;
    if (size != 0)
        memcpy(arg->bytes, bytes, size);
    return CORE_OK;
}

core_status_t core_task_set_args(vm_task_t *task, const core_task_arg_t *args, uint32_t count)
{
    core_task_record_t *record;
    _task_arg_t *entries = NULL;
    core_status_t status = CORE_OK;
    uint32_t i;
    if (task == NULL || task->core == NULL || (count != 0u && args == NULL))
        return CORE_ERROR_INVALID_ARGUMENT;
    if (count > UINT32_MAX / sizeof(*entries))
        return CORE_ERROR_OUT_OF_RANGE;
    for (i = 0; i < count; i++)
        if (args[i].size != 0u && args[i].bytes == NULL)
            return CORE_ERROR_INVALID_ARGUMENT;
    if (count != 0u) {
        entries = mem_arena_alloc(&task->arena, (size_t) count * sizeof(*entries));
        if (entries == NULL)
            return CORE_ERROR_NO_MEMORY;
        for (i = 0; i < count && status == CORE_OK; i++)
            status = _copy_arg(&task->arena, &entries[i], args[i].bytes, args[i].size);
    }
    if (status != CORE_OK)
        return status;
    hal_lock_acquire(&_task_lock);
    record = _find_locked(task->core, task->id);
    if (record == NULL || record->task != task) {
        hal_lock_release(&_task_lock);
        return CORE_ERROR_NOT_FOUND;
    }
    record->arg_entries = entries;
    record->arg_count = count;
    hal_lock_release(&_task_lock);
    return CORE_OK;
}

static void _release_task(vm_task_t *task)
{
    vm_release_memory(task);
    mem_arena_deinit(&task->arena);
    task->program = NULL;
    task->marks = NULL;
    task->globals = NULL;
}

bool vm_init_task_from_memory(
    core_t *core, const uint32_t *program, uint32_t byte_size, vm_task_t *task)
{
    const vm_header_t *header;
    core_task_record_t *record;
    const void *name;
    uint32_t name_size;
    if (core == NULL || task == NULL || program == NULL || byte_size % sizeof(uint32_t) != 0u
        || byte_size < sizeof(vm_header_t))
        return false;
    header = (const vm_header_t *) program;
    if (header->magic != VM_MAGIC || header->constants_size > byte_size - sizeof(*header)
        || header->constants_size > VM_STACK_BASE - VM_CONST_BASE
        || header->global_regs > UINT32_MAX / sizeof(uint32_t)
        || header->stack_size % sizeof(uint32_t) != 0u
        || header->stack_size > VM_HEAP_BASE - VM_STACK_BASE)
        return false;
    memset(task, 0, sizeof(*task));
    task->core = core;
    for (uint32_t bin = 0; bin < VM_HEAP_BINS; bin++)
        task->heap_free[bin] = UINT32_MAX;
    mem_arena_init(&task->arena, core->allocator);
    hal_lock_acquire(&_task_lock);
    record = mem_pool_alloc(&core->task_records);
    hal_lock_release(&_task_lock);
    task->program = mem_arena_alloc(&task->arena, byte_size);
    if (record == NULL || task->program == NULL)
        goto fail;
    record->self.kind = _TASK_RSRC_TASK;
    record->self.record = record;
    record->args.kind = _TASK_RSRC_ARGS;
    record->args.record = record;
    record->resources.kind = _TASK_RSRC_RESOURCES;
    record->resources.record = record;
    record->core = core;
    record->task = task;
    record->references = 1;
    record->owned = true;
    memcpy(task->program, program, byte_size);
    task->program_size = byte_size;
    if (!vm_verify(task) || !vm_init_memory(task))
        goto fail;
    _package_name(task, &name, &name_size);
    record->arg_entries = mem_arena_alloc(&task->arena, sizeof(*record->arg_entries));
    if (record->arg_entries == NULL)
        goto fail;
    record->arg_count = 1;
    if (_copy_arg(&task->arena, record->arg_entries, name, name_size) != CORE_OK
        || core_rsrc_task_init(task) != CORE_OK)
        goto fail;
    hal_lock_acquire(&_task_lock);
    if (core->next_task_id == UINT32_MAX) {
        hal_lock_release(&_task_lock);
        core_rsrc_task_destroy(task);
        goto fail;
    }
    record->id = task->id = core->next_task_id++;
    record->next = core->task_registry;
    core->task_registry = record;
    hal_lock_release(&_task_lock);
    return true;
fail:
    hal_lock_acquire(&_task_lock);
    mem_pool_free(&core->task_records, record);
    hal_lock_release(&_task_lock);
    _release_task(task);
    return false;
}

void vm_destroy_task(vm_task_t *task)
{
    core_task_record_t *record;
    if (task == NULL)
        return;
    core_rsrc_task_destroy(task);
    core_task_complete(task);
    if (task->core != NULL) {
        hal_lock_acquire(&_task_lock);
        record = _find_locked(task->core, task->id);
        if (record != NULL && record->owned) {
            record->owned = false;
            record->arg_entries = NULL;
            record->arg_count = 0;
            record->bindings = NULL;
            record->binding_count = 0;
            _unref_locked(record);
        }
        hal_lock_release(&_task_lock);
    }
    _release_task(task);
}

void core_task_complete(vm_task_t *task)
{
    core_t *core;
    core_task_record_t *record;
    if (task == NULL)
        return;
    core = task->core;
    if (core == NULL)
        return;
    core_rsrc_task_exit(task);
    hal_lock_acquire(&_task_lock);
    record = _find_locked(core, task->id);
    if (record != NULL && record->task == task)
        record->task = NULL;
    hal_lock_release(&_task_lock);
}

void core_task_cleanup(core_t *core)
{
    if (core == NULL)
        return;
    core->task_registry = NULL;
    mem_pool_deinit(&core->task_records);
    mem_pool_deinit(&core->tasks);
}

void core_task_init(core_t *core)
{
    mem_pool_init(&core->task_records, core->allocator, sizeof(core_task_record_t));
    mem_pool_init(&core->tasks, core->allocator, sizeof(vm_task_t));
}

static core_status_t _kill(core_t *core, core_task_id_t id)
{
    core_task_record_t *record;
    core_status_t status;
    hal_lock_acquire(&_task_lock);
    record = _find_locked(core, id);
    if (record == NULL)
        status = CORE_ERROR_NOT_FOUND;
    else if (record->killed)
        status = CORE_OK;
    else if (record->task == NULL)
        status = CORE_ERROR_NOT_SUPPORTED;
    else {
        record->killed = true;
        status = CORE_OK;
    }
    hal_lock_release(&_task_lock);
    return status;
}

static core_status_t _wait(core_rsrc_job_t *job, core_t *core, core_task_id_t id)
{
    core_task_record_t *record;
    for (;;) {
        hal_lock_acquire(&_task_lock);
        record = _find_locked(core, id);
        if (record == NULL || record->task == NULL || record->killed) {
            hal_lock_release(&_task_lock);
            return record == NULL ? CORE_ERROR_NOT_FOUND : CORE_OK;
        }
        hal_lock_release(&_task_lock);
        if (!core_rsrc_job_yield(job))
            return CORE_ERROR_BUSY;
    }
}

static void _format_id(core_task_id_t id, char *buffer)
{
    char reversed[10];
    int count = 0, i;
    if (id == 0) {
        buffer[0] = '0';
        buffer[1] = '\0';
        return;
    }
    while (id != 0) {
        reversed[count++] = (char) ('0' + (id % 10u));
        id /= 10u;
    }
    for (i = 0; i < count; i++)
        buffer[i] = reversed[count - 1 - i];
    buffer[count] = '\0';
}

static int _parse_id(const char *data, size_t size, core_task_id_t *out_id)
{
    uint64_t value;
    size_t i;
    if (size == 0)
        return 0;
    value = 0;
    for (i = 0; i < size; i++) {
        if (data[i] < '0' || data[i] > '9')
            return 0;
        value = value * 10u + (uint64_t) (data[i] - '0');
        if (value > (uint64_t) UINT32_MAX)
            return 0;
    }
    *out_id = (core_task_id_t) value;
    return 1;
}

static void _free_task(vm_task_t *task)
{
    core_t *core = task->core;
    hal_lock_acquire(&_task_lock);
    mem_pool_free(&core->tasks, task);
    hal_lock_release(&_task_lock);
}

static void _run_spawned(void *argument)
{
    vm_task_t *task = argument;
    vm_run(task);
    vm_destroy_task(task);
    _free_task(task);
}

static core_status_t _attach_child(
    vm_task_t *spawned,
    const _task_arg_t *args,
    uint32_t arg_count,
    const _task_binding_t *resources,
    uint32_t resource_count)
{
    mem_arena_t *arena = &spawned->arena;
    _task_arg_t *child_args = mem_arena_alloc(arena, (size_t) arg_count * sizeof(*args));
    _task_binding_t *bindings = mem_arena_alloc(arena, (size_t) resource_count * sizeof(*resources));
    core_task_record_t *record;
    uint32_t i;
    if (child_args == NULL || bindings == NULL)
        return CORE_ERROR_NO_MEMORY;
    for (i = 0; i < arg_count; i++)
        if (_copy_arg(arena, &child_args[i], args[i].bytes, args[i].size) != CORE_OK)
            return CORE_ERROR_NO_MEMORY;
    for (i = 0; i < resource_count; i++) {
        bindings[i] = resources[i];
        bindings[i].name = _copy_string(arena, resources[i].name);
        bindings[i].path = _copy_string(arena, resources[i].path);
        if (bindings[i].name == NULL || bindings[i].path == NULL)
            return CORE_ERROR_NO_MEMORY;
    }
    hal_lock_acquire(&_task_lock);
    record = _find_locked(spawned->core, spawned->id);
    if (arg_count != 0u) {
        record->arg_entries = child_args;
        record->arg_count = arg_count;
    }
    record->bindings = bindings;
    record->binding_count = resource_count;
    hal_lock_release(&_task_lock);
    return CORE_OK;
}

core_status_t core_task_spawn_request(
    vm_task_t *task, const void *request, uint32_t size, core_rsrc_handle_t *out_task)
{
    const uint8_t *data = request;
    _task_arg_t *args = NULL;
    _task_binding_t *resources = NULL;
    mem_arena_t *scratch;
    mem_arena_temp_t temp;
    vm_task_t *spawned = NULL;
    core_rsrc_handle_t child = CORE_RSRC_INVALID;
    uint32_t package_handle, arg_count, resource_count, offset = 0, i, j;
    core_status_t status = CORE_ERROR_INVALID_ARGUMENT;
    if (task == NULL || task->core == NULL || data == NULL || out_task == NULL
        || (scratch = core_rsrc_task_scratch(task)) == NULL)
        return CORE_ERROR_INVALID_ARGUMENT;
    *out_task = CORE_RSRC_INVALID;
    temp = mem_arena_temp_begin(scratch);
    if (!_read_word(data, size, &offset, &package_handle)
        || !_read_word(data, size, &offset, &arg_count)
        || !_read_word(data, size, &offset, &resource_count))
        goto done;
    if (arg_count > (size - offset) / sizeof(uint32_t)
        || resource_count > (size - offset) / (3u * sizeof(uint32_t))
        || arg_count > UINT32_MAX / sizeof(*args)
        || resource_count > UINT32_MAX / sizeof(*resources))
        goto done;
    status = CORE_ERROR_NO_MEMORY;
    args = mem_arena_alloc(scratch, (size_t) arg_count * sizeof(*args));
    resources = mem_arena_alloc(scratch, (size_t) resource_count * sizeof(*resources));
    if (args == NULL || resources == NULL)
        goto done;
    status = CORE_ERROR_INVALID_ARGUMENT;
    for (i = 0; i < arg_count; i++) {
        uint32_t arg_size;
        if (!_read_word(data, size, &offset, &arg_size) || arg_size > size - offset)
            goto done;
        status = _copy_arg(scratch, &args[i], data + offset, arg_size);
        if (status != CORE_OK)
            goto done;
        status = CORE_ERROR_INVALID_ARGUMENT;
        offset += arg_size;
    }
    for (i = 0; i < resource_count; i++) {
        uint32_t name_size, rights, handle;
        if (!_read_word(data, size, &offset, &name_size)
            || !_read_word(data, size, &offset, &rights)
            || !_read_word(data, size, &offset, &handle) || name_size == 0u
            || name_size > size - offset)
            goto done;
        if (memchr(data + offset, 0, name_size) != NULL
            || memchr(data + offset, '/', name_size) != NULL)
            goto done;
        resources[i].rights = rights;
        resources[i].handle = handle;
        status = core_rsrc_share_info(
            task, handle, scratch, &resources[i].path, &resources[i].rights, &resources[i].kind);
        if (status != CORE_OK)
            goto done;
        resources[i].name = mem_arena_alloc(scratch, (size_t) name_size + 1u);
        if (resources[i].name == NULL) {
            status = CORE_ERROR_NO_MEMORY;
            goto done;
        }
        memcpy(resources[i].name, data + offset, name_size);
        for (j = 0; j < i; j++)
            if (strcmp(resources[j].name, resources[i].name) == 0) {
                status = CORE_ERROR_ALREADY_EXISTS;
                goto done;
            }
        status = CORE_ERROR_INVALID_ARGUMENT;
        offset += name_size;
    }
    if (offset != size)
        goto done;
    {
        uint8_t input[12] = {0};
        uint32_t count = UINT32_MAX;
        core_rsrc_request_t read
            = {.op = CORE_RSRC_CONTROL,
               .handle = package_handle,
               .command = CORE_FS_OP_READ,
               .bytes = input,
               .byte_count = sizeof(input),
               .max_bytes = count};
        core_rsrc_result_t result;
        memcpy(input + sizeof(uint64_t), &count, sizeof(count));
        status = core_rsrc_call(task, &read, &result, scratch);
        if (status != CORE_OK)
            goto done;
        hal_lock_acquire(&_task_lock);
        spawned = mem_pool_alloc(&task->core->tasks);
        hal_lock_release(&_task_lock);
        if (spawned == NULL) {
            status = CORE_ERROR_NO_MEMORY;
            goto done;
        }
        if (!vm_init_task_from_memory(
                task->core, (const uint32_t *) result.bytes, result.byte_count, spawned)) {
            _free_task(spawned);
            spawned = NULL;
            status = CORE_ERROR_INVALID_ARGUMENT;
            goto done;
        }
    }
    for (i = 0; i < resource_count; i++) {
        status = core_rsrc_share(task, resources[i].handle, spawned);
        if (status != CORE_OK)
            goto done;
    }
    status = _attach_child(spawned, args, arg_count, resources, resource_count);
    if (status != CORE_OK)
        goto done;
    {
        char path[sizeof("/task/") + 10u] = "/task/";
        core_rsrc_request_t open_request = {.op = CORE_RSRC_OPEN, .rights = CORE_FS_RIGHT_DESCRIBE};
        core_rsrc_result_t open_result;
        _format_id(spawned->id, path + sizeof("/task/") - 1u);
        open_request.path = path;
        status = core_rsrc_call(task, &open_request, &open_result, NULL);
        if (status != CORE_OK)
            goto done;
        child = open_result.handle;
    }
    status = hal_worker_start(_run_spawned, spawned);
    if (status != CORE_OK)
        goto done;
    spawned = NULL;
    *out_task = child;
    child = CORE_RSRC_INVALID;
    status = CORE_OK;
done:
    if (child != CORE_RSRC_INVALID) {
        core_rsrc_request_t close_request = {.op = CORE_RSRC_CLOSE, .handle = child};
        core_rsrc_result_t close_result;
        core_rsrc_call(task, &close_request, &close_result, NULL);
    }
    if (spawned != NULL) {
        vm_destroy_task(spawned);
        _free_task(spawned);
    }
    mem_arena_temp_end(temp);
    return status;
}

static bool _next_component(const char **cursor, const char **out, size_t *out_size)
{
    const char *position = *cursor;
    while (*position == '/')
        position++;
    if (*position == '\0') {
        *cursor = position;
        return false;
    }
    *out = position;
    while (*position != '\0' && *position != '/')
        position++;
    *out_size = (size_t) (position - *out);
    while (*position == '/')
        position++;
    *cursor = position;
    return true;
}

static _task_binding_t *_find_binding_locked(
    const core_task_record_t *record, const char *name, size_t size)
{
    uint32_t i;
    for (i = 0; i < record->binding_count; i++)
        if (strlen(record->bindings[i].name) == size
            && memcmp(record->bindings[i].name, name, size) == 0)
            return &record->bindings[i];
    return NULL;
}

core_status_t core_task_rewrite(
    vm_task_t *task,
    const char *path,
    mem_arena_t *arena,
    char **out_path,
    uint32_t *out_rights,
    bool *out_shared)
{
    const char *cursor = path, *component;
    core_task_record_t *record;
    _task_binding_t *binding;
    char *redirect;
    uint32_t rights;
    size_t size;
    *out_path = NULL;
    *out_rights = UINT32_MAX;
    *out_shared = false;
    if (task == NULL || task->core == NULL || path == NULL)
        return CORE_ERROR_INVALID_ARGUMENT;
    if (!_next_component(&cursor, &component, &size) || size != 4u
        || memcmp(component, "task", 4u) != 0)
        return CORE_OK;
    if (!_next_component(&cursor, &component, &size) || size != 4u
        || memcmp(component, "self", 4u) != 0)
        return CORE_OK;
    if (!_next_component(&cursor, &component, &size) || size != 9u
        || memcmp(component, "resources", 9u) != 0)
        return CORE_OK;
    if (!_next_component(&cursor, &component, &size))
        return CORE_OK;
    if (!_valid_relative_path(cursor))
        return CORE_ERROR_NOT_FOUND;
    hal_lock_acquire(&_task_lock);
    record = _find_locked(task->core, task->id);
    if (record == NULL || record->task != task) {
        hal_lock_release(&_task_lock);
        return CORE_ERROR_NOT_FOUND;
    }
    binding = _find_binding_locked(record, component, size);
    if (binding == NULL) {
        hal_lock_release(&_task_lock);
        return CORE_ERROR_NOT_FOUND;
    }
    if (*cursor == '\0') {
        redirect = _copy_path(arena, binding->path);
        *out_shared = binding->kind == CORE_RSRC_KIND_RESOURCE;
    } else if (binding->kind != CORE_RSRC_KIND_DIRECTORY) {
        hal_lock_release(&_task_lock);
        return CORE_ERROR_NOT_FOUND;
    } else {
        size_t path_size = strlen(binding->path);
        size_t relative_size = strlen(cursor);
        size_t separator = path_size != 0u && binding->path[path_size - 1u] == '/' ? 0u : 1u;
        if (path_size > SIZE_MAX - relative_size - separator - 1u) {
            hal_lock_release(&_task_lock);
            return CORE_ERROR_OUT_OF_RANGE;
        }
        redirect = mem_arena_alloc(arena, path_size + separator + relative_size + 1u);
        if (redirect != NULL) {
            memcpy(redirect, binding->path, path_size);
            if (separator != 0u)
                redirect[path_size++] = '/';
            memcpy(redirect + path_size, cursor, relative_size);
            redirect[path_size + relative_size] = '\0';
        }
    }
    rights = binding->rights;
    hal_lock_release(&_task_lock);
    if (redirect == NULL)
        return CORE_ERROR_NO_MEMORY;
    *out_path = redirect;
    *out_rights = rights;
    return CORE_OK;
}

static core_status_t _found(
    void *resource, core_rsrc_kind_t kind, void **out_resource, core_rsrc_kind_t *out_kind)
{
    hal_lock_acquire(&_task_lock);
    *out_resource = _retain_locked(resource);
    hal_lock_release(&_task_lock);
    *out_kind = kind;
    return CORE_OK;
}

static core_status_t _resolve(
    void *context,
    vm_task_t *caller,
    const char *path,
    void **out_resource,
    core_rsrc_kind_t *out_kind)
{
    core_t *core = context;
    const char *cursor = path, *component;
    core_task_record_t *record;
    core_task_id_t id;
    size_t size;
    uint32_t index = 0;
    if (core == NULL || path == NULL || out_resource == NULL || out_kind == NULL)
        return CORE_ERROR_INVALID_ARGUMENT;
    if (path[0] != '\0' && path[0] != '/')
        return CORE_ERROR_INVALID_ARGUMENT;
    if (!_next_component(&cursor, &component, &size)) {
        *out_resource = &_task_root;
        *out_kind = CORE_RSRC_KIND_DIRECTORY;
        return CORE_OK;
    }
    if (size == 4u && memcmp(component, "self", 4u) == 0) {
        if (caller == NULL || caller->core != core)
            return CORE_ERROR_NOT_FOUND;
        hal_lock_acquire(&_task_lock);
        record = _find_locked(core, caller->id);
        if (record == NULL || record->task != caller) {
            hal_lock_release(&_task_lock);
            return CORE_ERROR_NOT_FOUND;
        }
        hal_lock_release(&_task_lock);
        if (!_next_component(&cursor, &component, &size)) {
            return _found(&record->self, CORE_RSRC_KIND_RESOURCE, out_resource, out_kind);
        }
        if (size == 4u && memcmp(component, "args", 4u) == 0) {
            if (!_next_component(&cursor, &component, &size)) {
                return _found(&record->args, CORE_RSRC_KIND_DIRECTORY, out_resource, out_kind);
            }
            if (!_parse_id(component, size, &index))
                return CORE_ERROR_NOT_FOUND;
            if (_next_component(&cursor, &component, &size))
                return CORE_ERROR_NOT_FOUND;
            hal_lock_acquire(&_task_lock);
            if (record->task != caller || index >= record->arg_count) {
                hal_lock_release(&_task_lock);
                return CORE_ERROR_NOT_FOUND;
            }
            *out_resource = &record->arg_entries[index];
            *out_kind = CORE_RSRC_KIND_RESOURCE;
            hal_lock_release(&_task_lock);
            return CORE_OK;
        }
        if (size == 9u && memcmp(component, "resources", 9u) == 0) {
            if (_next_component(&cursor, &component, &size))
                return CORE_ERROR_NOT_FOUND;
            return _found(&record->resources, CORE_RSRC_KIND_DIRECTORY, out_resource, out_kind);
        }
        return CORE_ERROR_NOT_FOUND;
    }
    if (!_parse_id(component, size, &id))
        return CORE_ERROR_NOT_FOUND;
    if (_next_component(&cursor, &component, &size))
        return CORE_ERROR_NOT_FOUND;
    hal_lock_acquire(&_task_lock);
    record = _find_locked(core, id);
    if (record != NULL)
        *out_resource = _retain_locked(&record->self);
    hal_lock_release(&_task_lock);
    if (record == NULL)
        return CORE_ERROR_NOT_FOUND;
    *out_kind = CORE_RSRC_KIND_RESOURCE;
    return CORE_OK;
}

static core_status_t _describe(
    core_rsrc_job_t *job, void *context, void *resource, void **out_bytes, uint32_t *out_size)
{
    core_t *core = context;
    core_task_record_t *record;
    core_fs_info_t info;
    uint32_t kind;
    if (resource == (void *) &_task_root) {
        info = (core_fs_info_t){.kind = CORE_RSRC_KIND_DIRECTORY};
        hal_lock_acquire(&_task_lock);
        for (record = core->task_registry; record != NULL; record = record->next)
            info.child_count++;
        hal_lock_release(&_task_lock);
        return core_rsrc_copy_out(job, &info, sizeof(info), out_bytes, out_size);
    }
    kind = *(const uint32_t *) resource;
    if (kind == _TASK_RSRC_TASK) {
        core_task_info_t task_info;
        core_task_record_t *found;
        record = ((const _task_rsrc_t *) resource)->record;
        hal_lock_acquire(&_task_lock);
        found = _find_locked(core, record->id);
        if (found == NULL) {
            hal_lock_release(&_task_lock);
            return CORE_ERROR_NOT_FOUND;
        }
        task_info.id = found->id;
        task_info.state = (uint32_t) _state(found);
        hal_lock_release(&_task_lock);
        return core_rsrc_copy_out(job, &task_info, sizeof(task_info), out_bytes, out_size);
    }
    info = (core_fs_info_t){.kind = CORE_RSRC_KIND_DIRECTORY};
    if (kind == _TASK_RSRC_ARG) {
        const _task_arg_t *arg = resource;
        info.kind = CORE_RSRC_KIND_RESOURCE;
        info.size = arg->size;
    } else if (kind == _TASK_RSRC_ARGS || kind == _TASK_RSRC_RESOURCES) {
        record = ((const _task_rsrc_t *) resource)->record;
        hal_lock_acquire(&_task_lock);
        info.child_count = kind == _TASK_RSRC_ARGS ? record->arg_count : record->binding_count;
        hal_lock_release(&_task_lock);
    } else
        return CORE_ERROR_NOT_FOUND;
    return core_rsrc_copy_out(job, &info, sizeof(info), out_bytes, out_size);
}

static core_status_t _list(
    core_rsrc_job_t *job,
    void *context,
    void *resource,
    uint64_t cursor,
    uint32_t max_bytes,
    void **out_bytes,
    uint32_t *out_size)
{
    core_t *core = context;
    uint8_t *buffer;
    uint64_t position;
    uint32_t written;
    core_task_record_t *record;
    uint32_t kind = 0;
    uint32_t i;
    if (resource != (void *) &_task_root) {
        kind = *(const uint32_t *) resource;
        if (kind != _TASK_RSRC_ARGS && kind != _TASK_RSRC_RESOURCES)
            return CORE_ERROR_NOT_DIRECTORY;
    }
    if (max_bytes == 0)
        return core_rsrc_copy_out(job, NULL, 0, out_bytes, out_size);
    buffer = core_rsrc_job_alloc(job, max_bytes);
    if (buffer == NULL)
        return CORE_ERROR_NO_MEMORY;
    position = 0;
    written = 0;
    hal_lock_acquire(&_task_lock);
    record = kind == 0 ? core->task_registry : ((const _task_rsrc_t *) resource)->record;
    for (i = 0; record != NULL; i++) {
        char id[11];
        const char *name = id;
        uint32_t entry_kind = CORE_RSRC_KIND_RESOURCE;
        if (kind == 0)
            _format_id(record->id, id);
        else if (kind == _TASK_RSRC_ARGS) {
            if (i >= record->arg_count)
                break;
            _format_id(i, id);
        } else {
            if (i >= record->binding_count)
                break;
            name = record->bindings[i].name;
            entry_kind = record->bindings[i].kind;
        }
        if (core_rsrc_list_add(buffer, max_bytes, &written, &position, cursor, entry_kind, name) < 0)
            break;
        if (kind == 0)
            record = record->next;
    }
    hal_lock_release(&_task_lock);
    *out_bytes = buffer;
    *out_size = written;
    return CORE_OK;
}

static core_status_t _read_arg(
    core_rsrc_job_t *job,
    const _task_arg_t *arg,
    uint32_t op,
    const void *input,
    uint32_t input_size,
    uint32_t max_bytes,
    void **out_bytes,
    uint32_t *out_size)
{
    uint64_t offset;
    uint32_t count;
    if (op != (uint32_t) CORE_FS_OP_READ)
        return CORE_ERROR_NOT_SUPPORTED;
    if (input_size != 12u)
        return CORE_ERROR_INVALID_ARGUMENT;
    memcpy(&offset, input, sizeof(offset));
    memcpy(&count, (const uint8_t *) input + sizeof(offset), sizeof(count));
    if (offset >= arg->size)
        return core_rsrc_copy_out(job, NULL, 0, out_bytes, out_size);
    if (count > arg->size - (uint32_t) offset)
        count = arg->size - (uint32_t) offset;
    if (count > max_bytes)
        return CORE_ERROR_OUT_OF_RANGE;
    return core_rsrc_copy_out(job, arg->bytes + (uint32_t) offset, count, out_bytes, out_size);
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
    core_t *core = context;
    core_task_record_t *record;
    core_task_id_t target;
    uint32_t kind;
    *out_bytes = NULL;
    *out_size = 0;
    if (core == NULL || resource == (void *) &_task_root)
        return CORE_ERROR_INVALID_ARGUMENT;
    kind = *(const uint32_t *) resource;
    if (kind == _TASK_RSRC_ARG)
        return _read_arg(job, resource, op, input, input_size, max_bytes, out_bytes, out_size);
    if (kind == _TASK_RSRC_ARGS || kind == _TASK_RSRC_RESOURCES)
        return op == (uint32_t) CORE_FS_OP_READ ? CORE_ERROR_IS_DIRECTORY
                                                : CORE_ERROR_NOT_SUPPORTED;
    if (kind != _TASK_RSRC_TASK || input_size != 0u)
        return CORE_ERROR_INVALID_ARGUMENT;
    record = ((const _task_rsrc_t *) resource)->record;
    hal_lock_acquire(&_task_lock);
    if (_find_locked(core, record->id) == NULL) {
        hal_lock_release(&_task_lock);
        return CORE_ERROR_NOT_FOUND;
    }
    target = record->id;
    hal_lock_release(&_task_lock);
    if (op == (uint32_t) CORE_TASK_OP_KILL)
        return _kill(core, target);
    if (op == (uint32_t) CORE_TASK_OP_WAIT) {
        if (caller != NULL && caller->core == core && caller->id == target)
            return CORE_ERROR_INVALID_ARGUMENT;
        return _wait(job, core, target);
    }
    return CORE_ERROR_NOT_SUPPORTED;
}

static const core_rsrc_ops_t _task_ops = {
    .resolve = _resolve,
    .describe = _describe,
    .list = _list,
    .control = _control,
    .release = _release,
};

core_status_t core_task_mount(core_t *core)
{
    return core_rsrc_mount(core, "/task", &_task_ops, core);
}
