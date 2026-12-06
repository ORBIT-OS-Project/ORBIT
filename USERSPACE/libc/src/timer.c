/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: LGPL-3.0
 */

#include <orbit/timer.h>

#define TIMER_PATH "device://timer"
#define TIMER_OP_READ 1u
#define TIMER_OP_GET_FREQUENCY 2u
#define TIMER_OP_WAIT 3u

orbit_status_t timer_open(rsrc_handle_t *out_timer)
{
    return rsrc_open(TIMER_PATH, RSRC_RIGHT_READ, out_timer);
}

orbit_status_t timer_close(rsrc_handle_t timer)
{
    return rsrc_close(timer);
}

orbit_status_t timer_now(rsrc_handle_t timer, uint64_t *out_ticks)
{
    uint32_t written = 0;
    if (out_ticks == NULL)
        return ORBIT_ERR_INVALID_ARGUMENT;
    orbit_status_t status
        = rsrc_control(timer, TIMER_OP_READ, NULL, 0, out_ticks, sizeof(*out_ticks), &written);
    if (status != ORBIT_OK)
        return status;
    return written == sizeof(*out_ticks) ? ORBIT_OK : ORBIT_ERR_INVALID_ARGUMENT;
}

orbit_status_t timer_frequency(rsrc_handle_t timer, uint32_t *out_hz)
{
    uint32_t written = 0;
    if (out_hz == NULL)
        return ORBIT_ERR_INVALID_ARGUMENT;
    orbit_status_t status
        = rsrc_control(timer, TIMER_OP_GET_FREQUENCY, NULL, 0, out_hz, sizeof(*out_hz), &written);
    if (status != ORBIT_OK)
        return status;
    return written == sizeof(*out_hz) ? ORBIT_OK : ORBIT_ERR_INVALID_ARGUMENT;
}

orbit_status_t timer_sleep_ms(rsrc_handle_t timer, uint32_t ms)
{
    return rsrc_control(timer, TIMER_OP_WAIT, &ms, sizeof(ms), NULL, 0, NULL);
}

orbit_status_t timer_wait_async(rsrc_handle_t timer, uint32_t ms, rsrc_sub_t *out_sub)
{
    return rsrc_control_async(timer, TIMER_OP_WAIT, &ms, sizeof(ms), out_sub);
}
