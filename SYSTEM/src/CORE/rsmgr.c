/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#include <CORE/fs.h>
#include <CORE/hal.h>
#include <string.h>

#include "internal.h"

typedef struct _core_rsrc_mount _core_rsrc_mount_t;
typedef struct _core_handle core_handle_t;

struct _core_rsrc_mount
{
    char *path;
    mem_allocator_t allocator;
    core_rsrc_ops_t ops;
    void *context;
    uint32_t references;
    bool unmounted;
    _core_rsrc_mount_t *next;
};

struct _core_handle
{
    core_rsrc_handle_t id;
    _core_rsrc_mount_t *mount;
    void *resource;
    uint32_t references;
    uint32_t rights;
    core_rsrc_kind_t kind;
    core_handle_t *next;
    core_rsrc_worker_t *worker;
    char *path;
};

struct _core_rsrc_job
{
    core_rsrc_sub_t id;
    core_rsrc_worker_t *worker;
    hal_context_t *context;
    bool finished, parked, signaled;
    uint64_t deadline_ms;
    core_rsrc_request_t request;
    core_rsrc_result_t result;
    bool cancelled;
    core_rsrc_job_t *next;
    mem_arena_t arena;
    mem_arena_t *output;
};

struct _core_rsrc_worker
{
    vm_task_t *task;
    core_t *core;
    mem_arena_t scratch;
    mem_freelist_t strings;
    core_rsrc_job_t *subs_head;
    core_rsrc_job_t *subs_tail;
    core_rsrc_job_t *cursor;
    core_handle_t *handles;
    uint32_t next_handle;
    uint32_t next_sub_id;
    hal_context_t *context;
    hal_signal_t *signal;
    hal_signal_t *work_signal;
    bool running;
    bool sleeping;
    bool stop;
    bool exited;
    struct _core_rsrc_worker *next_worker;
};

static _core_rsrc_mount_t _namespace;
static hal_lock_t _rsrc_lock;
static hal_lock_t _mount_lock;

static void _worker_run(void *argument);

bool core_rsrc_job_yield(core_rsrc_job_t *job)
{
    if (job->context != NULL)
        hal_context_switch(job->context, job->worker->context);
    return !job->cancelled;
}

void core_rsrc_task_notify(vm_task_t *task)
{
    if (task != NULL && task->rsrc_worker != NULL)
        hal_signal_raise(task->rsrc_worker->signal);
}

void core_rsrc_task_wait(vm_task_t *task, uint64_t deadline_ms)
{
    if (task->rsrc_worker != NULL && core_is_running(task->core))
        hal_signal_wait(task->rsrc_worker->signal, deadline_ms);
}

void core_rsrc_notify_all(core_t *core)
{
    core_rsrc_worker_t *worker;
    hal_lock_acquire(&_rsrc_lock);
    for (worker = core->rsrc_workers; worker != NULL; worker = worker->next_worker) {
        hal_signal_raise(worker->signal);
        if (worker->sleeping)
            hal_signal_raise(worker->work_signal);
    }
    hal_lock_release(&_rsrc_lock);
}

bool core_rsrc_job_wait(core_rsrc_job_t *job)
{
    return core_rsrc_job_wait_until(job, UINT64_MAX);
}

bool core_rsrc_job_wait_until(core_rsrc_job_t *job, uint64_t deadline_ms)
{
    vm_task_t *task = job->worker->task;
    if (job->context == NULL) {
        core_rsrc_task_wait(task, deadline_ms);
    } else {
        hal_lock_acquire(&_rsrc_lock);
        job->parked = !job->signaled && !job->worker->stop;
        job->signaled = false;
        job->deadline_ms = deadline_ms;
        hal_lock_release(&_rsrc_lock);
    }
    return core_rsrc_job_yield(job) && core_is_running(task->core);
}

void core_rsrc_job_wake(core_rsrc_job_t *job)
{
    core_rsrc_worker_t *worker = job->worker;
    bool start = false;
    hal_lock_acquire(&_rsrc_lock);
    if (job->context == NULL)
        hal_signal_raise(worker->signal);
    else if (job->parked) {
        job->parked = false;
        if (worker->sleeping)
            hal_signal_raise(worker->work_signal);
        start = !worker->running;
        worker->running = true;
    } else
        job->signaled = true;
    hal_lock_release(&_rsrc_lock);
    if (start && hal_worker_start(_worker_run, worker) != CORE_OK) {
        hal_lock_acquire(&_rsrc_lock);
        job->parked = true;
        worker->running = false;
        hal_lock_release(&_rsrc_lock);
    }
}

uint32_t core_rsrc_job_rights(const core_rsrc_job_t *job)
{
    return job->request.rights;
}

void *core_rsrc_job_alloc(core_rsrc_job_t *job, size_t size)
{
    return size == 0 ? NULL : mem_arena_alloc(job->output, size);
}

mem_arena_t *core_rsrc_task_scratch(vm_task_t *task)
{
    return task != NULL && task->rsrc_worker != NULL ? &task->rsrc_worker->scratch : NULL;
}

bool core_rsrc_task_is_active(const vm_task_t *task)
{
    return task->rsrc_worker != NULL
           && !__atomic_load_n(&task->rsrc_worker->exited, __ATOMIC_ACQUIRE);
}

static void _release_mount(_core_rsrc_mount_t *mount)
{
    bool destroy;
    if (mount == &_namespace)
        return;
    hal_lock_acquire(&_mount_lock);
    destroy = --mount->references == 0;
    hal_lock_release(&_mount_lock);
    if (destroy) {
        if (mount->ops.destroy != NULL)
            mount->ops.destroy(mount->context);
        mem_free(mount->allocator, mount, sizeof(*mount) + strlen(mount->path) + 1u);
    }
}

static bool _mounted(_core_rsrc_mount_t *mount)
{
    bool mounted;
    hal_lock_acquire(&_mount_lock);
    mounted = !mount->unmounted;
    hal_lock_release(&_mount_lock);
    return mounted;
}

static void _release_handle(core_handle_t *handle)
{
    bool release;
    hal_lock_acquire(&_rsrc_lock);
    release = --handle->references == 0;
    hal_lock_release(&_rsrc_lock);
    if (release) {
        core_rsrc_worker_t *worker = handle->worker;
        if (handle->mount->ops.release != NULL)
            handle->mount->ops.release(handle->resource);
        _release_mount(handle->mount);
        hal_lock_acquire(&_rsrc_lock);
        mem_freelist_free(&worker->strings, handle->path);
        mem_pool_free(&worker->core->rsrc_handles, handle);
        hal_lock_release(&_rsrc_lock);
    }
}

static core_rsrc_job_t *_find_job_locked(core_rsrc_worker_t *worker, core_rsrc_sub_t id)
{
    core_rsrc_job_t *job;
    for (job = worker->subs_head; job != NULL; job = job->next)
        if (job->id == id)
            return job;
    return NULL;
}

static core_rsrc_job_t *_next_job_locked(core_rsrc_worker_t *worker, uint64_t *deadline_ms)
{
    core_rsrc_job_t *job, *start;
    if (worker->subs_head == NULL)
        return NULL;
    start = worker->cursor != NULL && worker->cursor->next != NULL ? worker->cursor->next
                                                                   : worker->subs_head;
    job = start;
    do {
        if (job->context != NULL) {
            if (job->parked && job->deadline_ms != UINT64_MAX
                && (!core_is_running(worker->core) || job->deadline_ms <= hal_monotonic_ms()))
                job->parked = false;
            if (!job->parked) {
                worker->cursor = job;
                return job;
            }
            if (job->deadline_ms < *deadline_ms)
                *deadline_ms = job->deadline_ms;
        }
        job = job->next != NULL ? job->next : worker->subs_head;
    } while (job != start);
    return NULL;
}

static void _remove_job_locked(core_rsrc_worker_t *worker, core_rsrc_sub_t id)
{
    core_rsrc_job_t **cursor = &worker->subs_head, *previous = NULL, *job;
    while (*cursor != NULL && (*cursor)->id != id) {
        previous = *cursor;
        cursor = &(*cursor)->next;
    }
    job = *cursor;
    if (job != NULL) {
        *cursor = job->next;
        if (worker->subs_tail == job)
            worker->subs_tail = previous;
        if (worker->cursor == job)
            worker->cursor = previous;
    }
}

static size_t _path_root_size(const char *path)
{
    const char *separator = path == NULL ? NULL : strchr(path, ':');
    if (separator == NULL || separator == path || strncmp(separator, "://", 3u) != 0
        || strchr(path, '/') != separator + 1 || separator[3] == '/')
        return 0;
    return (size_t) (separator - path) + 3u;
}

static size_t _path_size(const char *path, size_t root_size)
{
    size_t size = strlen(path);
    while (size > root_size && path[size - 1u] == '/')
        size--;
    return size;
}

static const char *_namespace_child(
    const char *dir_path, size_t root_size, size_t path_size, const char *mount_path, size_t *out_len)
{
    size_t mount_size = strlen(mount_path);
    if (mount_size <= path_size || strncmp(mount_path, dir_path, path_size) != 0)
        return NULL;
    if (path_size != root_size && mount_path[path_size] != '/')
        return NULL;
    const char *seg = mount_path + path_size + (path_size == root_size ? 0u : 1u);
    if (*seg == '\0')
        return NULL;
    const char *slash = strchr(seg, '/');
    *out_len = slash == NULL ? strlen(seg) : (size_t) (slash - seg);
    return seg;
}

static bool _namespace_seen(
    const _core_rsrc_mount_t *head,
    const _core_rsrc_mount_t *limit,
    const char *dir_path,
    size_t root_size,
    size_t path_size,
    const char *seg,
    size_t seg_len)
{
    for (const _core_rsrc_mount_t *m = head; m != limit; m = m->next) {
        size_t other_len = 0;
        const char *other = _namespace_child(dir_path, root_size, path_size, m->path, &other_len);
        if (other != NULL && other_len == seg_len && memcmp(other, seg, seg_len) == 0)
            return true;
    }
    return false;
}

static core_status_t _namespace_describe(
    core_rsrc_job_t *job, core_t *core, const char *dir_path, void **out_bytes, uint32_t *out_size)
{
    size_t root_size = _path_root_size(dir_path), path_size = _path_size(dir_path, root_size);
    core_fs_info_t *info = core_rsrc_job_alloc(job, sizeof(*info));
    if (info == NULL)
        return CORE_ERROR_NO_MEMORY;
    uint64_t count = 0;
    hal_lock_acquire(&_mount_lock);
    for (const _core_rsrc_mount_t *m = core->rsrc_mounts; m != NULL; m = m->next) {
        size_t seg_len = 0;
        const char *seg = _namespace_child(dir_path, root_size, path_size, m->path, &seg_len);
        if (seg != NULL
            && !_namespace_seen(core->rsrc_mounts, m, dir_path, root_size, path_size, seg, seg_len))
            count++;
    }
    hal_lock_release(&_mount_lock);
    *info = (core_fs_info_t){
        .kind = CORE_RSRC_KIND_DIRECTORY,
        .size = 0,
        .child_count = count,
    };
    *out_bytes = info;
    *out_size = sizeof(*info);
    return CORE_OK;
}

static core_status_t _namespace_list(
    core_rsrc_job_t *job,
    core_t *core,
    const char *dir_path,
    uint64_t cursor,
    uint32_t max_bytes,
    void **out_bytes,
    uint32_t *out_size)
{
    size_t root_size = _path_root_size(dir_path), path_size = _path_size(dir_path, root_size);
    if (max_bytes == 0)
        return core_rsrc_copy_out(job, NULL, 0, out_bytes, out_size);
    uint8_t *buffer = core_rsrc_job_alloc(job, max_bytes);
    if (buffer == NULL)
        return CORE_ERROR_NO_MEMORY;
    uint32_t written = 0;
    uint64_t position = 0;
    hal_lock_acquire(&_mount_lock);
    for (const _core_rsrc_mount_t *m = core->rsrc_mounts; m != NULL; m = m->next) {
        size_t seg_len = 0;
        const char *seg = _namespace_child(dir_path, root_size, path_size, m->path, &seg_len);
        if (seg == NULL
            || _namespace_seen(core->rsrc_mounts, m, dir_path, root_size, path_size, seg, seg_len))
            continue;
        char *name = core_rsrc_job_alloc(job, seg_len + 1u);
        if (name == NULL) {
            hal_lock_release(&_mount_lock);
            return CORE_ERROR_NO_MEMORY;
        }
        memcpy(name, seg, seg_len);
        name[seg_len] = '\0';
        if (core_rsrc_list_add(
                buffer, max_bytes, &written, &position, cursor, CORE_RSRC_KIND_DIRECTORY, name)
            < 0)
            break;
    }
    hal_lock_release(&_mount_lock);
    *out_bytes = buffer;
    *out_size = written;
    return CORE_OK;
}

static core_status_t _resolve_mount(
    core_t *core,
    vm_task_t *caller,
    const char *path,
    _core_rsrc_mount_t **out_mount,
    void **out_resource,
    core_rsrc_kind_t *out_kind)
{
    _core_rsrc_mount_t *mount, *best = NULL;
    size_t root_size = _path_root_size(path), path_size = _path_size(path, root_size);
    size_t best_size = 0;
    core_status_t status;
    bool under = false;
    hal_lock_acquire(&_mount_lock);
    for (mount = core->rsrc_mounts; mount != NULL; mount = mount->next) {
        size_t size = strlen(mount->path);
        if (size > path_size) {
            if ((path_size == root_size || mount->path[path_size] == '/')
                && strncmp(mount->path, path, path_size) == 0)
                under = true;
        } else if (
            size > best_size && strncmp(mount->path, path, size) == 0
            && (size == root_size || path[size] == '\0' || path[size] == '/')) {
            best = mount;
            best_size = size;
        }
    }
    if (best_size < path_size && under)
        best = &_namespace;
    else if (best != NULL)
        best->references++;
    hal_lock_release(&_mount_lock);
    if (best == &_namespace) {
        *out_mount = &_namespace;
        *out_resource = &_namespace;
        *out_kind = CORE_RSRC_KIND_DIRECTORY;
        return CORE_OK;
    }
    if (best == NULL)
        return CORE_ERROR_NOT_FOUND;
    if (best_size == root_size && path_size > root_size)
        best_size--;
    status = best->ops.resolve(best->context, caller, path + best_size, out_resource, out_kind);
    if (status != CORE_OK)
        _release_mount(best);
    else
        *out_mount = best;
    return status;
}

static core_handle_t *_retain_handle(core_rsrc_worker_t *worker, core_rsrc_handle_t id)
{
    core_handle_t *handle;
    if (worker == NULL)
        return NULL;
    hal_lock_acquire(&_rsrc_lock);
    for (handle = worker->handles; handle != NULL; handle = handle->next)
        if (handle->id == id) {
            handle->references++;
            break;
        }
    hal_lock_release(&_rsrc_lock);
    return handle;
}

core_status_t core_rsrc_share_info(
    vm_task_t *task,
    core_rsrc_handle_t id,
    mem_arena_t *arena,
    char **out_path,
    uint32_t *rights,
    uint32_t *kind)
{
    size_t self_path_size = sizeof("task://self") - 1u;
    core_handle_t *handle = _retain_handle(task->rsrc_worker, id);
    core_status_t status = CORE_ERROR_BAD_HANDLE;
    if (handle == NULL)
        return status;
    if (strncmp(handle->path, "task://self", self_path_size) != 0
        || (handle->path[self_path_size] != '\0' && handle->path[self_path_size] != '/')) {
        size_t size = strlen(handle->path) + 1u;
        *out_path = mem_arena_alloc(arena, size);
        if (*out_path != NULL) {
            memcpy(*out_path, handle->path, size);
            *rights &= handle->rights;
            *kind = handle->kind;
            status = CORE_OK;
        } else
            status = CORE_ERROR_NO_MEMORY;
    }
    _release_handle(handle);
    return status;
}

core_status_t core_rsrc_share(vm_task_t *task, core_rsrc_handle_t id, vm_task_t *holder)
{
    core_handle_t *handle = _retain_handle(task->rsrc_worker, id);
    core_status_t status = CORE_OK;
    if (handle == NULL)
        return CORE_ERROR_BAD_HANDLE;
    if (!_mounted(handle->mount))
        status = CORE_ERROR_BAD_HANDLE;
    else if (handle->mount->ops.share != NULL)
        status = handle->mount->ops.share(handle->resource, holder);
    _release_handle(handle);
    return status;
}

static core_status_t _open_handle(
    core_rsrc_worker_t *worker,
    _core_rsrc_mount_t *mount,
    void *resource,
    const char *path,
    uint32_t rights,
    core_rsrc_kind_t kind,
    core_rsrc_handle_t *out_handle)
{
    size_t path_size = strlen(path) + 1u;
    core_handle_t *handle;
    char *copy;
    hal_lock_acquire(&_rsrc_lock);
    if (worker->next_handle == CORE_RSRC_INVALID) {
        hal_lock_release(&_rsrc_lock);
        return CORE_ERROR_OUT_OF_RANGE;
    }
    handle = mem_pool_alloc(&worker->core->rsrc_handles);
    copy = handle == NULL ? NULL : mem_freelist_alloc(&worker->strings, path_size);
    if (copy == NULL) {
        mem_pool_free(&worker->core->rsrc_handles, handle);
        hal_lock_release(&_rsrc_lock);
        return CORE_ERROR_NO_MEMORY;
    }
    memcpy(copy, path, path_size);
    *handle = (core_handle_t){
        .id = worker->next_handle++,
        .mount = mount,
        .resource = resource,
        .references = 1,
        .rights = rights,
        .kind = kind,
        .next = worker->handles,
        .worker = worker,
        .path = copy};
    worker->handles = handle;
    *out_handle = handle->id;
    hal_lock_release(&_rsrc_lock);
    return CORE_OK;
}

static core_status_t _dispatch(core_rsrc_job_t *job)
{
    core_rsrc_request_t *request = &job->request;
    core_rsrc_result_t *result = &job->result;
    core_rsrc_worker_t *worker = job->worker;
    _core_rsrc_mount_t *mount;
    core_rsrc_kind_t kind;
    void *resource;
    core_handle_t *handle, *removed;
    core_handle_t **cursor;
    core_status_t status;
    const char *path;
    char *rewritten;
    uint32_t rights;
    bool shared;

    switch (request->op) {
    case CORE_RSRC_REQUEST:
    case CORE_RSRC_OPEN:
    case CORE_RSRC_DESCRIBE:
        rewritten = NULL;
        rights = UINT32_MAX;
        status = core_task_rewrite(
            worker->task, request->path, job->output, &rewritten, &rights, &shared);
        if (status != CORE_OK)
            return status;
        path = rewritten != NULL ? rewritten : request->path;
        status = _resolve_mount(worker->task->core, worker->task, path, &mount, &resource, &kind);
        if (status != CORE_OK)
            return status;
        if ((request->op == CORE_RSRC_REQUEST || request->op == CORE_RSRC_OPEN)
            && (request->rights & ~rights) != 0)
            status = CORE_ERROR_PERMISSION_DENIED;
        else if (mount->ops.access != NULL)
            status = mount->ops.access(worker->task, resource, request->rights, shared);
        if (status == CORE_OK && request->op == CORE_RSRC_REQUEST)
            status = request->recursive && kind != CORE_RSRC_KIND_DIRECTORY
                         ? CORE_ERROR_NOT_DIRECTORY
                         : CORE_OK;
        else if (status == CORE_OK && request->op == CORE_RSRC_DESCRIBE)
            status = mount == &_namespace
                         ? _namespace_describe(
                               job, worker->core, path, &result->bytes, &result->byte_count)
                     : mount->ops.describe == NULL
                         ? CORE_ERROR_NOT_SUPPORTED
                         : mount->ops.describe(
                               job, mount->context, resource, &result->bytes, &result->byte_count);
        else if (status == CORE_OK)
            status
                = _open_handle(worker, mount, resource, path, request->rights, kind, &result->handle);
        if (request->op != CORE_RSRC_OPEN || status != CORE_OK) {
            if (mount->ops.release != NULL)
                mount->ops.release(resource);
            _release_mount(mount);
        }
        return status;
    case CORE_RSRC_LIST:
    case CORE_RSRC_CONTROL:
        handle = _retain_handle(worker, request->handle);
        if (handle == NULL)
            return CORE_ERROR_BAD_HANDLE;
        mount = handle->mount;
        request->rights = handle->rights;
        if (!_mounted(mount))
            status = CORE_ERROR_BAD_HANDLE;
        else if (request->op == CORE_RSRC_LIST)
            status = mount == &_namespace      ? _namespace_list(
                                                     job,
                                                     worker->core,
                                                     handle->path,
                                                     request->cursor,
                                                     request->max_bytes,
                                                     &result->bytes,
                                                     &result->byte_count)
                     : mount->ops.list == NULL ? CORE_ERROR_NOT_SUPPORTED
                                               : mount->ops.list(
                                                     job,
                                                     mount->context,
                                                     handle->resource,
                                                     request->cursor,
                                                     request->max_bytes,
                                                     &result->bytes,
                                                     &result->byte_count);
        else
            status = mount->ops.control == NULL ? CORE_ERROR_NOT_SUPPORTED
                                                : mount->ops.control(
                                                      job,
                                                      mount->context,
                                                      worker->task,
                                                      handle->resource,
                                                      request->command,
                                                      request->bytes,
                                                      request->byte_count,
                                                      request->max_bytes,
                                                      &result->bytes,
                                                      &result->byte_count);
        _release_handle(handle);
        return status;
    case CORE_RSRC_CLOSE:
        removed = NULL;
        hal_lock_acquire(&_rsrc_lock);
        cursor = &worker->handles;
        while (*cursor != NULL && (*cursor)->id != request->handle)
            cursor = &(*cursor)->next;
        if (*cursor != NULL) {
            removed = *cursor;
            *cursor = removed->next;
        }
        hal_lock_release(&_rsrc_lock);
        if (removed == NULL)
            return CORE_ERROR_BAD_HANDLE;
        _release_handle(removed);
        return CORE_OK;
    }
    return CORE_ERROR_INVALID_ARGUMENT;
}

static void _execute_job(core_rsrc_job_t *job)
{
    job->result.status = !job->cancelled && core_is_running(job->worker->task->core)
                             ? _dispatch(job)
                             : CORE_ERROR_BUSY;
    if (job->result.status == CORE_OK && job->result.byte_count > job->request.max_bytes)
        job->result.status = CORE_ERROR_OUT_OF_RANGE;
    if (job->result.status != CORE_OK) {
        job->result
            = (core_rsrc_result_t){.status = job->result.status, .handle = CORE_RSRC_INVALID};
    }
}

static void _job_trampoline(void *argument)
{
    core_rsrc_job_t *job = argument;
    _execute_job(job);
    job->finished = true;
    hal_context_switch(job->context, job->worker->context);
    __builtin_unreachable();
}

static void _worker_run(void *argument)
{
    core_rsrc_worker_t *worker = argument;
    for (;;) {
        core_rsrc_job_t *job;
        uint64_t deadline_ms = UINT64_MAX;
        hal_lock_acquire(&_rsrc_lock);
        worker->sleeping = false;
        job = _next_job_locked(worker, &deadline_ms);
        if (job == NULL) {
            worker->sleeping = deadline_ms != UINT64_MAX;
            worker->running = worker->sleeping;
            hal_lock_release(&_rsrc_lock);
            if (deadline_ms == UINT64_MAX)
                return;
            hal_signal_wait(worker->work_signal, deadline_ms);
            continue;
        }
        job->cancelled = worker->stop;
        hal_lock_release(&_rsrc_lock);
        hal_context_switch(worker->context, job->context);
        if (job->finished) {
            hal_context_destroy(job->context);
            hal_lock_acquire(&_rsrc_lock);
            job->context = NULL;
            hal_signal_raise(worker->signal);
            hal_lock_release(&_rsrc_lock);
        }
    }
}

static void _worker_stop(core_rsrc_worker_t *worker)
{
    core_rsrc_job_t *job;
    bool running, resume = false;
    hal_lock_acquire(&_rsrc_lock);
    worker->stop = true;
    if (worker->sleeping)
        hal_signal_raise(worker->work_signal);
    for (job = worker->subs_head; job != NULL; job = job->next) {
        resume |= job->parked;
        job->parked = false;
    }
    resume &= !worker->running;
    worker->running |= resume;
    hal_lock_release(&_rsrc_lock);
    if (resume)
        _worker_run(worker);
    for (;;) {
        hal_lock_acquire(&_rsrc_lock);
        running = worker->running;
        hal_lock_release(&_rsrc_lock);
        if (!running)
            return;
    }
}

static void _job_free(core_t *core, core_rsrc_job_t *job)
{
    mem_arena_deinit(&job->arena);
    hal_lock_acquire(&_rsrc_lock);
    mem_pool_free(&core->rsrc_jobs, job);
    hal_lock_release(&_rsrc_lock);
}

static void _worker_free(core_rsrc_worker_t *worker)
{
    core_t *core = worker->core;
    core_rsrc_job_t *job;
    core_handle_t *handle;
    while ((job = worker->subs_head) != NULL) {
        worker->subs_head = job->next;
        _job_free(core, job);
    }
    while ((handle = worker->handles) != NULL) {
        worker->handles = handle->next;
        _release_handle(handle);
    }
    if (worker->context != NULL)
        hal_context_destroy(worker->context);
    if (worker->signal != NULL)
        hal_signal_destroy(worker->signal);
    if (worker->work_signal != NULL)
        hal_signal_destroy(worker->work_signal);
    mem_arena_deinit(&worker->scratch);
    mem_freelist_deinit(&worker->strings);
    hal_lock_acquire(&_rsrc_lock);
    mem_pool_free(&core->rsrc_workers_pool, worker);
    hal_lock_release(&_rsrc_lock);
}

void core_rsrc_init(core_t *core)
{
    mem_pool_init(&core->rsrc_handles, core->allocator, sizeof(core_handle_t));
    mem_pool_init(&core->rsrc_jobs, core->allocator, sizeof(core_rsrc_job_t));
    mem_pool_init(&core->rsrc_workers_pool, core->allocator, sizeof(core_rsrc_worker_t));
}

core_status_t core_rsrc_task_init(vm_task_t *task)
{
    core_rsrc_worker_t *worker;
    if (task == NULL || task->core == NULL)
        return CORE_ERROR_INVALID_ARGUMENT;
    hal_lock_acquire(&_rsrc_lock);
    worker = mem_pool_alloc(&task->core->rsrc_workers_pool);
    hal_lock_release(&_rsrc_lock);
    if (worker == NULL)
        return CORE_ERROR_NO_MEMORY;
    worker->task = task;
    worker->core = task->core;
    mem_arena_init(&worker->scratch, task->core->allocator);
    mem_freelist_init(&worker->strings, task->core->allocator);
    worker->next_handle = 1;
    worker->next_sub_id = 1;
    worker->context = hal_context_create(NULL, NULL);
    if (worker->context == NULL || (worker->signal = hal_signal_create()) == NULL
        || (worker->work_signal = hal_signal_create()) == NULL) {
        _worker_free(worker);
        return CORE_ERROR_NO_MEMORY;
    }
    hal_lock_acquire(&_rsrc_lock);
    worker->next_worker = task->core->rsrc_workers;
    task->core->rsrc_workers = worker;
    hal_lock_release(&_rsrc_lock);
    task->rsrc_worker = worker;
    return CORE_OK;
}

void core_rsrc_task_exit(vm_task_t *task)
{
    _core_rsrc_mount_t *mount;
    if (task->rsrc_worker == NULL)
        return;
    hal_lock_acquire(&_mount_lock);
    if (!__atomic_exchange_n(&task->rsrc_worker->exited, true, __ATOMIC_ACQ_REL))
        for (mount = task->core->rsrc_mounts; mount != NULL; mount = mount->next)
            if (mount->ops.task_exit != NULL)
                mount->ops.task_exit(mount->context, task);
    hal_lock_release(&_mount_lock);
}

void core_rsrc_task_destroy(vm_task_t *task)
{
    core_rsrc_worker_t *worker, **cursor;
    if (task == NULL || (worker = task->rsrc_worker) == NULL)
        return;
    _worker_stop(worker);
    core_rsrc_task_exit(task);
    hal_lock_acquire(&_rsrc_lock);
    cursor = &task->core->rsrc_workers;
    while (*cursor != NULL && *cursor != worker)
        cursor = &(*cursor)->next_worker;
    if (*cursor != NULL)
        *cursor = worker->next_worker;
    hal_lock_release(&_rsrc_lock);
    task->rsrc_worker = NULL;
    _worker_free(worker);
}

void core_rsrc_deinit(core_t *core)
{
    _core_rsrc_mount_t *mount, *next;
    core_rsrc_worker_t *worker, *workers;
    if (core == NULL)
        return;
    hal_lock_acquire(&_rsrc_lock);
    workers = core->rsrc_workers;
    core->rsrc_workers = NULL;
    hal_lock_release(&_rsrc_lock);
    hal_lock_acquire(&_mount_lock);
    mount = core->rsrc_mounts;
    core->rsrc_mounts = NULL;
    for (next = mount; next != NULL; next = next->next)
        next->unmounted = true;
    hal_lock_release(&_mount_lock);
    while (workers != NULL) {
        worker = workers;
        workers = worker->next_worker;
        _worker_stop(worker);
        worker->task->rsrc_worker = NULL;
        _worker_free(worker);
    }
    for (; mount != NULL; mount = next) {
        next = mount->next;
        _release_mount(mount);
    }
    mem_pool_deinit(&core->rsrc_handles);
    mem_pool_deinit(&core->rsrc_jobs);
    mem_pool_deinit(&core->rsrc_workers_pool);
}

core_status_t core_rsrc_mount(
    core_t *core, const char *path, const core_rsrc_ops_t *ops, void *context)
{
    _core_rsrc_mount_t *mount;
    size_t root_size = _path_root_size(path), path_size;
    if (core == NULL || ops == NULL || ops->resolve == NULL || root_size == 0)
        return CORE_ERROR_INVALID_ARGUMENT;
    path_size = _path_size(path, root_size);
    if (path_size > SIZE_MAX - sizeof(*mount) - 1u)
        return CORE_ERROR_INVALID_ARGUMENT;
    hal_lock_acquire(&_mount_lock);
    for (mount = core->rsrc_mounts; mount != NULL; mount = mount->next)
        if (strlen(mount->path) == path_size && strncmp(mount->path, path, path_size) == 0) {
            hal_lock_release(&_mount_lock);
            return CORE_ERROR_ALREADY_EXISTS;
        }
    mount = mem_alloc(core->allocator, sizeof(*mount) + path_size + 1u);
    if (mount == NULL) {
        hal_lock_release(&_mount_lock);
        return CORE_ERROR_NO_MEMORY;
    }
    mount->allocator = core->allocator;
    memcpy(mount + 1, path, path_size);
    ((char *) (mount + 1))[path_size] = '\0';
    mount->path = (char *) (mount + 1);
    mount->ops = *ops;
    mount->context = context;
    mount->references = 1;
    mount->unmounted = false;
    mount->next = core->rsrc_mounts;
    core->rsrc_mounts = mount;
    hal_lock_release(&_mount_lock);
    return CORE_OK;
}

core_status_t core_rsrc_unmount(core_t *core, const char *path)
{
    _core_rsrc_mount_t **link, *mount;
    hal_lock_acquire(&_mount_lock);
    link = &core->rsrc_mounts;
    while (*link != NULL && strcmp((*link)->path, path) != 0)
        link = &(*link)->next;
    mount = *link;
    if (mount != NULL) {
        *link = mount->next;
        mount->unmounted = true;
    }
    hal_lock_release(&_mount_lock);
    if (mount == NULL)
        return CORE_ERROR_NOT_FOUND;
    _release_mount(mount);
    return CORE_OK;
}

void *core_rsrc_mount_context(core_t *core, const char *path, const core_rsrc_ops_t *ops)
{
    _core_rsrc_mount_t *mount;
    void *context = NULL;
    hal_lock_acquire(&_mount_lock);
    for (mount = core->rsrc_mounts; mount != NULL; mount = mount->next) {
        if (mount->ops.resolve == ops->resolve && strcmp(mount->path, path) == 0) {
            context = mount->context;
            break;
        }
    }
    hal_lock_release(&_mount_lock);
    return context;
}

static core_status_t _validate_request(const core_rsrc_request_t *request)
{
    switch (request->op) {
    case CORE_RSRC_REQUEST:
    case CORE_RSRC_OPEN:
    case CORE_RSRC_DESCRIBE:
        if (_path_root_size(request->path) == 0
            || (request->op != CORE_RSRC_DESCRIBE && request->rights == 0))
            return CORE_ERROR_INVALID_ARGUMENT;
        break;
    case CORE_RSRC_LIST:
    case CORE_RSRC_CLOSE:
        break;
    case CORE_RSRC_CONTROL:
        if (request->byte_count != 0 && request->bytes == NULL)
            return CORE_ERROR_INVALID_ARGUMENT;
        break;
    default:
        return CORE_ERROR_INVALID_ARGUMENT;
    }
    return CORE_OK;
}

core_status_t core_rsrc_call(
    vm_task_t *task,
    const core_rsrc_request_t *request,
    core_rsrc_result_t *out_result,
    mem_arena_t *scratch)
{
    core_rsrc_job_t job = {0};
    mem_arena_temp_t temp;
    core_status_t status;
    if (out_result == NULL)
        return CORE_ERROR_INVALID_ARGUMENT;
    *out_result = (core_rsrc_result_t){.handle = CORE_RSRC_INVALID};
    if (task == NULL || request == NULL)
        return out_result->status = CORE_ERROR_INVALID_ARGUMENT;
    if (task->rsrc_worker == NULL || !core_is_running(task->core))
        return out_result->status = CORE_ERROR_BUSY;
    status = _validate_request(request);
    if (status != CORE_OK)
        return out_result->status = status;
    job.worker = task->rsrc_worker;
    job.request = *request;
    job.result = *out_result;
    job.output = scratch != NULL ? scratch : &job.worker->scratch;
    temp = mem_arena_temp_begin(job.output);
    _execute_job(&job);
    if (scratch == NULL) {
        mem_arena_temp_end(temp);
        job.result.bytes = NULL;
        job.result.byte_count = 0;
    }
    *out_result = job.result;
    return out_result->status;
}

core_status_t core_rsrc_submit(
    vm_task_t *task, const core_rsrc_request_t *request, core_rsrc_sub_t *out_sub)
{
    core_status_t status;
    core_rsrc_worker_t *worker;
    core_rsrc_job_t *sub;
    core_rsrc_sub_t id;
    size_t data_size = 0;
    void *data;
    bool start;
    if (task == NULL || request == NULL || out_sub == NULL)
        return CORE_ERROR_INVALID_ARGUMENT;
    worker = task->rsrc_worker;
    if (worker == NULL || !core_is_running(task->core))
        return CORE_ERROR_BUSY;
    status = _validate_request(request);
    if (status != CORE_OK)
        return status;
    if (request->op == CORE_RSRC_REQUEST || request->op == CORE_RSRC_OPEN
        || request->op == CORE_RSRC_DESCRIBE)
        data_size = strlen(request->path) + 1u;
    else if (request->op == CORE_RSRC_CONTROL)
        data_size = request->byte_count;
    hal_lock_acquire(&_rsrc_lock);
    sub = mem_pool_alloc(&task->core->rsrc_jobs);
    hal_lock_release(&_rsrc_lock);
    if (sub == NULL)
        return CORE_ERROR_NO_MEMORY;
    mem_arena_init(&sub->arena, task->core->allocator);
    sub->output = &sub->arena;
    sub->worker = worker;
    sub->request = *request;
    if (request->op != CORE_RSRC_LIST)
        sub->request.max_bytes = UINT32_MAX;
    data = mem_arena_alloc(&sub->arena, data_size);
    if (data == NULL) {
        _job_free(task->core, sub);
        return CORE_ERROR_NO_MEMORY;
    }
    if (request->op == CORE_RSRC_REQUEST || request->op == CORE_RSRC_OPEN
        || request->op == CORE_RSRC_DESCRIBE) {
        memcpy(data, request->path, data_size);
        sub->request.path = data;
    } else if (request->op == CORE_RSRC_CONTROL) {
        if (data_size != 0)
            memcpy(data, request->bytes, data_size);
        sub->request.bytes = data;
    }
    sub->result = (core_rsrc_result_t){.handle = CORE_RSRC_INVALID};
    sub->context = hal_context_create(_job_trampoline, sub);
    if (sub->context == NULL) {
        _job_free(task->core, sub);
        return CORE_ERROR_NO_MEMORY;
    }
    hal_lock_acquire(&_rsrc_lock);
    if (worker->stop || worker->next_sub_id == CORE_RSRC_INVALID) {
        status = worker->stop ? CORE_ERROR_BUSY : CORE_ERROR_OUT_OF_RANGE;
        hal_lock_release(&_rsrc_lock);
        hal_context_destroy(sub->context);
        _job_free(task->core, sub);
        return status;
    }
    sub->id = id = worker->next_sub_id++;
    if (worker->subs_tail != NULL)
        worker->subs_tail->next = sub;
    else
        worker->subs_head = sub;
    worker->subs_tail = sub;
    start = !worker->running;
    if (start)
        worker->running = true;
    if (worker->sleeping)
        hal_signal_raise(worker->work_signal);
    hal_lock_release(&_rsrc_lock);
    *out_sub = id;
    if (!start)
        return CORE_OK;
    status = hal_worker_start(_worker_run, worker);
    if (status != CORE_OK) {
        core_rsrc_job_t *queued;
        hal_lock_acquire(&_rsrc_lock);
        _remove_job_locked(worker, id);
        for (queued = worker->subs_head; queued != NULL; queued = queued->next) {
            if (queued->context == NULL)
                continue;
            hal_context_destroy(queued->context);
            queued->context = NULL;
            queued->result.status = status;
        }
        worker->running = false;
        hal_lock_release(&_rsrc_lock);
        hal_context_destroy(sub->context);
        _job_free(task->core, sub);
        return status;
    }
    return CORE_OK;
}

core_status_t core_rsrc_copy_out(
    core_rsrc_job_t *job, const void *bytes, uint32_t size, void **out_bytes, uint32_t *out_size)
{
    void *copy;
    if (size == 0) {
        *out_bytes = NULL;
        *out_size = 0;
        return CORE_OK;
    }
    copy = core_rsrc_job_alloc(job, size);
    if (copy == NULL)
        return CORE_ERROR_NO_MEMORY;
    memcpy(copy, bytes, size);
    *out_bytes = copy;
    *out_size = size;
    return CORE_OK;
}

int core_rsrc_list_add(
    uint8_t *buffer,
    uint32_t capacity,
    uint32_t *inout_written,
    uint64_t *inout_position,
    uint64_t cursor,
    uint32_t kind,
    const char *name)
{
    uint32_t entry_size;
    size_t name_size;
    name_size = strlen(name);
    if (name_size > UINT32_MAX - 8u)
        return -1;
    entry_size = 8u + (uint32_t) name_size;
    if (*inout_position + entry_size <= cursor) {
        *inout_position += entry_size;
        return 0;
    }
    if (entry_size > capacity - *inout_written)
        return -1;
    memcpy(buffer + *inout_written, &entry_size, 4u);
    memcpy(buffer + *inout_written + 4u, &kind, 4u);
    if (name_size != 0)
        memcpy(buffer + *inout_written + 8u, name, name_size);
    *inout_written += entry_size;
    *inout_position += entry_size;
    return 1;
}

core_status_t core_rsrc_wait(
    vm_task_t *task,
    const core_rsrc_sub_t *subs,
    uint32_t sub_count,
    uint32_t flags,
    core_status_t *statuses)
{
    core_rsrc_worker_t *worker;
    core_rsrc_job_t *job;
    uint32_t i, j, completed;
    bool ready;
    if (task == NULL || subs == NULL || statuses == NULL || sub_count == 0
        || (flags & ~(CORE_WAIT_ALL | CORE_WAIT_BLOCK)) != 0)
        return CORE_ERROR_INVALID_ARGUMENT;
    worker = task->rsrc_worker;
    if (worker == NULL)
        return CORE_ERROR_INVALID_ARGUMENT;
    for (i = 0; i < sub_count; i++)
        for (j = 0; j < i; j++)
            if (subs[j] == subs[i])
                return CORE_ERROR_INVALID_ARGUMENT;
    for (;;) {
        completed = 0;
        hal_lock_acquire(&_rsrc_lock);
        for (i = 0; i < sub_count; i++) {
            job = _find_job_locked(worker, subs[i]);
            if (job == NULL) {
                hal_lock_release(&_rsrc_lock);
                return CORE_ERROR_INVALID_ARGUMENT;
            }
            statuses[i] = job->context == NULL ? job->result.status : CORE_ERROR_BUSY;
            if (job->context == NULL)
                completed++;
        }
        ready = (flags & CORE_WAIT_ALL) ? completed == sub_count : completed != 0;
        hal_lock_release(&_rsrc_lock);
        if (ready || !(flags & CORE_WAIT_BLOCK) || !core_is_running(task->core))
            return CORE_OK;
        core_rsrc_task_wait(task, UINT64_MAX);
    }
}

core_status_t core_rsrc_take(
    vm_task_t *task,
    core_rsrc_sub_t sub,
    uint32_t capacity,
    core_rsrc_result_t *out_result,
    mem_arena_t *scratch)
{
    core_rsrc_worker_t *worker;
    core_rsrc_job_t *entry;
    core_status_t status = CORE_OK;
    void *bytes = NULL;
    if (task == NULL || out_result == NULL || scratch == NULL
        || (worker = task->rsrc_worker) == NULL)
        return CORE_ERROR_INVALID_ARGUMENT;
    hal_lock_acquire(&_rsrc_lock);
    entry = _find_job_locked(worker, sub);
    if (entry == NULL)
        status = CORE_ERROR_INVALID_ARGUMENT;
    else if (entry->context != NULL)
        status = CORE_ERROR_BUSY;
    else if (
        entry->result.byte_count > capacity
        || (entry->result.handle != CORE_RSRC_INVALID && capacity < sizeof(entry->result.handle)))
        status = CORE_ERROR_OUT_OF_RANGE;
    else if (
        entry->result.byte_count != 0
        && (bytes = mem_arena_alloc(scratch, entry->result.byte_count)) == NULL)
        status = CORE_ERROR_NO_MEMORY;
    else {
        *out_result = entry->result;
        if (bytes != NULL)
            memcpy(bytes, entry->result.bytes, entry->result.byte_count);
        out_result->bytes = bytes;
        _remove_job_locked(worker, sub);
    }
    hal_lock_release(&_rsrc_lock);
    if (status == CORE_OK)
        _job_free(task->core, entry);
    return status;
}
