/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: LGPL-3.0
 */

#include <orbit/rsrc.h>
#include <string.h>

static int _vm_requests(const char *path, uint32_t size, uint32_t rights, uint32_t recursive)
{
    asm("requests r0, r2, r3, r0\nret");
    return ORBIT_ERR_INVALID_ARGUMENT;
}

static int _vm_opens(const char *path, uint32_t size, uint32_t rights, uint32_t *handle)
{
    asm("opens r0, r2, r4, r5\n"
        "mov 0, r6\n"
        "owat r3, r6, r4\n"
        "mov r5, r0\n"
        "ret");
    return ORBIT_ERR_INVALID_ARGUMENT;
}

static int _vm_closes(uint32_t handle)
{
    asm("closes r0, r0\nret");
    return ORBIT_ERR_INVALID_ARGUMENT;
}

static int _vm_describes(
    const char *path, uint32_t size, void *out, uint32_t capacity, uint32_t *written)
{
    asm("describes r0, r2, r5\n"
        "mov 0, r6\n"
        "owat r4, r6, r3\n"
        "mov r5, r0\n"
        "ret");
    return ORBIT_ERR_INVALID_ARGUMENT;
}

static int _vm_lists(
    uint32_t handle, uint64_t cursor, void *out, uint32_t capacity, uint32_t *written)
{
    asm("lists r0, r1, r3, r6\n"
        "mov 0, r7\n"
        "owat r5, r7, r4\n"
        "mov r6, r0\n"
        "ret");
    return ORBIT_ERR_INVALID_ARGUMENT;
}

static int _vm_controls(
    uint32_t handle,
    uint32_t op,
    const void *in,
    uint32_t in_size,
    void *out,
    uint32_t capacity,
    uint32_t *written)
{
    asm("controls r0, r1, r2, r4, r7\n"
        "mov 0, r8\n"
        "owat r6, r8, r5\n"
        "mov r7, r0\n"
        "ret");
    return ORBIT_ERR_INVALID_ARGUMENT;
}

static int _vm_request(
    const char *path, uint32_t size, uint32_t rights, uint32_t recursive, uint32_t *sub)
{
    asm("request r0, r2, r3, r5, r6\n"
        "mov 0, r7\n"
        "owat r4, r7, r5\n"
        "mov r6, r0\n"
        "ret");
    return ORBIT_ERR_INVALID_ARGUMENT;
}

static int _vm_open(const char *path, uint32_t size, uint32_t rights, uint32_t *sub)
{
    asm("open r0, r2, r4, r5\n"
        "mov 0, r6\n"
        "owat r3, r6, r4\n"
        "mov r5, r0\n"
        "ret");
    return ORBIT_ERR_INVALID_ARGUMENT;
}

static int _vm_close(uint32_t handle, uint32_t *sub)
{
    asm("close r0, r2, r3\n"
        "mov 0, r4\n"
        "owat r1, r4, r2\n"
        "mov r3, r0\n"
        "ret");
    return ORBIT_ERR_INVALID_ARGUMENT;
}

static int _vm_describe(const char *path, uint32_t size, uint32_t *sub)
{
    asm("describe r0, r3, r4\n"
        "mov 0, r5\n"
        "owat r2, r5, r3\n"
        "mov r4, r0\n"
        "ret");
    return ORBIT_ERR_INVALID_ARGUMENT;
}

static int _vm_list(uint32_t handle, uint64_t cursor, uint32_t max_bytes, uint32_t *sub)
{
    asm("list r0, r1, r3, r5, r6\n"
        "mov 0, r7\n"
        "owat r4, r7, r5\n"
        "mov r6, r0\n"
        "ret");
    return ORBIT_ERR_INVALID_ARGUMENT;
}

static int _vm_control(uint32_t handle, uint32_t op, const void *in, uint32_t in_size, uint32_t *sub)
{
    asm("control r0, r1, r2, r5, r6\n"
        "mov 0, r7\n"
        "owat r4, r7, r5\n"
        "mov r6, r0\n"
        "ret");
    return ORBIT_ERR_INVALID_ARGUMENT;
}

static int _vm_wait(const uint32_t *subs, uint32_t count, uint32_t wait_all, int32_t *statuses)
{
    asm("wait r0, r1, r2, r3, r0\nret");
    return ORBIT_ERR_INVALID_ARGUMENT;
}

static int _vm_poll(uint32_t sub)
{
    asm("poll r0, r0\nret");
    return ORBIT_ERR_INVALID_ARGUMENT;
}

static int _vm_result(uint32_t sub, void *out, uint32_t capacity, uint32_t *written)
{
    asm("result r0, r1, r4\n"
        "mov 0, r5\n"
        "owat r3, r5, r2\n"
        "mov r4, r0\n"
        "ret");
    return ORBIT_ERR_INVALID_ARGUMENT;
}

orbit_status_t rsrc_request(const char *path, uint32_t rights, bool recursive)
{
    if (path == NULL)
        return ORBIT_ERR_INVALID_ARGUMENT;
    return (orbit_status_t) _vm_requests(path, (uint32_t) strlen(path), rights, recursive ? 1u : 0u);
}

orbit_status_t rsrc_open(const char *path, uint32_t rights, rsrc_handle_t *out_handle)
{
    if (path == NULL || out_handle == NULL)
        return ORBIT_ERR_INVALID_ARGUMENT;
    return (orbit_status_t) _vm_opens(path, (uint32_t) strlen(path), rights, out_handle);
}

orbit_status_t rsrc_close(rsrc_handle_t handle)
{
    return (orbit_status_t) _vm_closes(handle);
}

orbit_status_t rsrc_describe(const char *path, void *out, uint32_t capacity, uint32_t *out_written)
{
    uint32_t dummy = 0;
    uint32_t written = 0;
    if (path == NULL || (out == NULL && capacity != 0))
        return ORBIT_ERR_INVALID_ARGUMENT;
    orbit_status_t status = (orbit_status_t)
        _vm_describes(path, (uint32_t) strlen(path), out != NULL ? out : &dummy, capacity, &written);
    if (out_written != NULL)
        *out_written = written;
    return status;
}

orbit_status_t rsrc_list(
    rsrc_handle_t handle, uint64_t cursor, void *out, uint32_t capacity, uint32_t *out_written)
{
    uint32_t dummy = 0;
    uint32_t written = 0;
    if (out == NULL && capacity != 0)
        return ORBIT_ERR_INVALID_ARGUMENT;
    orbit_status_t status = (orbit_status_t)
        _vm_lists(handle, cursor, out != NULL ? out : &dummy, capacity, &written);
    if (out_written != NULL)
        *out_written = written;
    return status;
}

orbit_status_t rsrc_control(
    rsrc_handle_t handle,
    uint32_t op,
    const void *in,
    uint32_t in_size,
    void *out,
    uint32_t capacity,
    uint32_t *out_written)
{
    uint32_t dummy = 0;
    uint32_t written = 0;
    if ((in == NULL && in_size != 0) || (out == NULL && capacity != 0))
        return ORBIT_ERR_INVALID_ARGUMENT;
    orbit_status_t status = (orbit_status_t) _vm_controls(
        handle,
        op,
        in != NULL ? in : &dummy,
        in_size,
        out != NULL ? out : &dummy,
        capacity,
        &written);
    if (out_written != NULL)
        *out_written = written;
    return status;
}

orbit_status_t rsrc_request_async(
    const char *path, uint32_t rights, bool recursive, rsrc_sub_t *out_sub)
{
    if (path == NULL || out_sub == NULL)
        return ORBIT_ERR_INVALID_ARGUMENT;
    return (orbit_status_t)
        _vm_request(path, (uint32_t) strlen(path), rights, recursive ? 1u : 0u, out_sub);
}

orbit_status_t rsrc_open_async(const char *path, uint32_t rights, rsrc_sub_t *out_sub)
{
    if (path == NULL || out_sub == NULL)
        return ORBIT_ERR_INVALID_ARGUMENT;
    return (orbit_status_t) _vm_open(path, (uint32_t) strlen(path), rights, out_sub);
}

orbit_status_t rsrc_close_async(rsrc_handle_t handle, rsrc_sub_t *out_sub)
{
    if (out_sub == NULL)
        return ORBIT_ERR_INVALID_ARGUMENT;
    return (orbit_status_t) _vm_close(handle, out_sub);
}

orbit_status_t rsrc_describe_async(const char *path, rsrc_sub_t *out_sub)
{
    if (path == NULL || out_sub == NULL)
        return ORBIT_ERR_INVALID_ARGUMENT;
    return (orbit_status_t) _vm_describe(path, (uint32_t) strlen(path), out_sub);
}

orbit_status_t rsrc_list_async(
    rsrc_handle_t handle, uint64_t cursor, uint32_t max_bytes, rsrc_sub_t *out_sub)
{
    if (out_sub == NULL)
        return ORBIT_ERR_INVALID_ARGUMENT;
    return (orbit_status_t) _vm_list(handle, cursor, max_bytes, out_sub);
}

orbit_status_t rsrc_control_async(
    rsrc_handle_t handle, uint32_t op, const void *in, uint32_t in_size, rsrc_sub_t *out_sub)
{
    uint32_t dummy = 0;
    if ((in == NULL && in_size != 0) || out_sub == NULL)
        return ORBIT_ERR_INVALID_ARGUMENT;
    return (orbit_status_t) _vm_control(handle, op, in != NULL ? in : &dummy, in_size, out_sub);
}

orbit_status_t rsrc_wait(
    const rsrc_sub_t *subs, uint32_t count, bool wait_all, orbit_status_t *out_statuses)
{
    if (subs == NULL || out_statuses == NULL || count == 0)
        return ORBIT_ERR_INVALID_ARGUMENT;
    return (orbit_status_t) _vm_wait(subs, count, wait_all ? 1u : 0u, (int32_t *) out_statuses);
}

orbit_status_t rsrc_poll(rsrc_sub_t sub)
{
    return (orbit_status_t) _vm_poll(sub);
}

orbit_status_t rsrc_result(rsrc_sub_t sub, void *out, uint32_t capacity, uint32_t *out_written)
{
    uint32_t dummy = 0;
    uint32_t written = 0;
    if (out == NULL && capacity != 0)
        return ORBIT_ERR_INVALID_ARGUMENT;
    orbit_status_t status
        = (orbit_status_t) _vm_result(sub, out != NULL ? out : &dummy, capacity, &written);
    if (out_written != NULL)
        *out_written = written;
    return status;
}
