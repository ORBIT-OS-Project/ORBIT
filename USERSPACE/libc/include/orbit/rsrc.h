/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: LGPL-3.0
 */

#ifndef ORBIT_RSRC_H
#define ORBIT_RSRC_H

#include <orbit/status.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RSRC_INVALID UINT32_MAX

enum {
    RSRC_RIGHT_READ = 1u << 0,
    RSRC_RIGHT_WRITE = 1u << 1,
    RSRC_RIGHT_EXECUTE = 1u << 2,
    RSRC_RIGHT_CREATE = 1u << 3,
    RSRC_RIGHT_DELETE = 1u << 4,
};

typedef uint32_t rsrc_handle_t;
typedef uint32_t rsrc_sub_t;

orbit_status_t rsrc_request(const char *path, uint32_t rights, bool recursive);
orbit_status_t rsrc_open(const char *path, uint32_t rights, rsrc_handle_t *out_handle);
orbit_status_t rsrc_close(rsrc_handle_t handle);
orbit_status_t rsrc_describe(const char *path, void *out, uint32_t capacity, uint32_t *out_written);
orbit_status_t rsrc_list(
    rsrc_handle_t handle, uint64_t cursor, void *out, uint32_t capacity, uint32_t *out_written);
orbit_status_t rsrc_control(
    rsrc_handle_t handle,
    uint32_t op,
    const void *in,
    uint32_t in_size,
    void *out,
    uint32_t capacity,
    uint32_t *out_written);

orbit_status_t rsrc_request_async(
    const char *path, uint32_t rights, bool recursive, rsrc_sub_t *out_sub);
orbit_status_t rsrc_open_async(const char *path, uint32_t rights, rsrc_sub_t *out_sub);
orbit_status_t rsrc_close_async(rsrc_handle_t handle, rsrc_sub_t *out_sub);
orbit_status_t rsrc_describe_async(const char *path, rsrc_sub_t *out_sub);
orbit_status_t rsrc_list_async(
    rsrc_handle_t handle, uint64_t cursor, uint32_t max_bytes, rsrc_sub_t *out_sub);
orbit_status_t rsrc_control_async(
    rsrc_handle_t handle, uint32_t op, const void *in, uint32_t in_size, rsrc_sub_t *out_sub);

orbit_status_t rsrc_wait(
    const rsrc_sub_t *subs, uint32_t count, bool wait_all, orbit_status_t *out_statuses);
orbit_status_t rsrc_poll(rsrc_sub_t sub);
orbit_status_t rsrc_result(rsrc_sub_t sub, void *out, uint32_t capacity, uint32_t *out_written);

#endif
