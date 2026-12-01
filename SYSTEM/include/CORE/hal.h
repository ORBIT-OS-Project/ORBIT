/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#ifndef HAL_H
#define HAL_H

#include <CORE/core.h>

typedef uintptr_t hal_lock_t;
void hal_lock_acquire(hal_lock_t *lock);
void hal_lock_release(hal_lock_t *lock);

typedef struct _hal_context hal_context_t;

hal_context_t *hal_context_create(void (*entry)(void *), void *argument);
void hal_context_destroy(hal_context_t *context);
void hal_context_switch(hal_context_t *from, hal_context_t *to);

typedef struct _hal_signal hal_signal_t;

hal_signal_t *hal_signal_create(void);
void hal_signal_destroy(hal_signal_t *signal);
void hal_signal_raise(hal_signal_t *signal);
void hal_signal_wait(hal_signal_t *signal, uint64_t deadline_ms);

uint64_t hal_monotonic_ms(void);
core_status_t hal_worker_start(void (*run)(void *), void *context);

void hal_shutdown(core_t *core);
void hal_reboot(core_t *core);

#endif
