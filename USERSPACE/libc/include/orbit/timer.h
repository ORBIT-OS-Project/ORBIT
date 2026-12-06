/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: LGPL-3.0
 */

#ifndef ORBIT_TIMER_H
#define ORBIT_TIMER_H

#include <orbit/rsrc.h>

orbit_status_t timer_open(rsrc_handle_t *out_timer);
orbit_status_t timer_close(rsrc_handle_t timer);
orbit_status_t timer_now(rsrc_handle_t timer, uint64_t *out_ticks);
orbit_status_t timer_frequency(rsrc_handle_t timer, uint32_t *out_hz);
orbit_status_t timer_sleep_ms(rsrc_handle_t timer, uint32_t ms);
orbit_status_t timer_wait_async(rsrc_handle_t timer, uint32_t ms, rsrc_sub_t *out_sub);

#endif
