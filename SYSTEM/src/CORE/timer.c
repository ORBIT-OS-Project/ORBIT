#include <CORE/fs.h>
#include <CORE/hal.h>
#include <CORE/timer.h>

#include "internal.h"

static core_status_t _resolve(
    void *context, vm_task_t *caller, const char *path, void **resource, core_rsrc_kind_t *kind)
{
    (void) caller;
    while (*path == '/')
        ++path;
    if (*path != '\0')
        return CORE_ERROR_NOT_FOUND;
    *resource = context;
    *kind = CORE_RSRC_KIND_RESOURCE;
    return CORE_OK;
}

static core_status_t _access(vm_task_t *caller, void *resource, uint32_t rights, bool shared)
{
    (void) caller;
    (void) resource;
    (void) shared;
    return (rights & ~CORE_FS_RIGHT_READ) ? CORE_ERROR_PERMISSION_DENIED : CORE_OK;
}

static core_status_t _wait(core_rsrc_job_t *job, const uint8_t *input, uint32_t input_size)
{
    uint32_t duration_ms = 0;
    if (input_size != sizeof(duration_ms))
        return CORE_ERROR_INVALID_ARGUMENT;
    for (size_t i = 0; i < sizeof(duration_ms); ++i)
        duration_ms |= (uint32_t) input[i] << (8u * i);
    if (duration_ms == 0)
        return CORE_OK;

    uint64_t now_ms = hal_monotonic_ms();
    if (duration_ms >= UINT64_MAX - now_ms)
        return CORE_ERROR_OUT_OF_RANGE;
    uint64_t deadline_ms = now_ms + duration_ms;
    while (hal_monotonic_ms() < deadline_ms)
        if (!core_rsrc_job_wait_until(job, deadline_ms))
            return CORE_ERROR_BUSY;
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
    uint8_t bytes[sizeof(uint64_t)];
    core_t *core = resource;
    uint64_t value;
    uint32_t size;
    (void) context;
    (void) caller;
    switch (op) {
    case CORE_TIMER_OP_READ:
        size = sizeof(core->timer_ticks);
        value = __atomic_load_n(&core->timer_ticks, __ATOMIC_RELAXED);
        break;
    case CORE_TIMER_OP_GET_FREQUENCY:
        size = sizeof(core->timer_frequency_hz);
        value = __atomic_load_n(&core->timer_frequency_hz, __ATOMIC_RELAXED);
        break;
    case CORE_TIMER_OP_WAIT:
        return _wait(job, input, input_size);
    default:
        return CORE_ERROR_NOT_SUPPORTED;
    }
    if (input_size != 0)
        return CORE_ERROR_INVALID_ARGUMENT;
    if (max_bytes < size)
        return CORE_ERROR_OUT_OF_RANGE;
    for (uint32_t i = 0; i < size; ++i)
        bytes[i] = (uint8_t) (value >> (8u * i));
    return core_rsrc_copy_out(job, bytes, size, out_bytes, out_size);
}

core_status_t core_timer_mount(core_t *core)
{
    static const core_rsrc_ops_t _ops
        = {.resolve = _resolve, .control = _control, .access = _access};
    return core_rsrc_mount(core, CORE_TIMER_PATH, &_ops, core);
}

core_status_t core_timer_set_frequency(core_t *core, uint32_t frequency_hz)
{
    uint32_t expected = 0;
    if (core == NULL || frequency_hz == 0)
        return CORE_ERROR_INVALID_ARGUMENT;
    if (__atomic_compare_exchange_n(
            &core->timer_frequency_hz,
            &expected,
            frequency_hz,
            false,
            __ATOMIC_RELAXED,
            __ATOMIC_RELAXED)
        || expected == frequency_hz)
        return CORE_OK;
    return CORE_ERROR_BUSY;
}

void core_timer_tick(core_t *core, uint64_t ticks)
{
    if (__atomic_load_n(&core->timer_frequency_hz, __ATOMIC_RELAXED) != 0)
        __atomic_fetch_add(&core->timer_ticks, ticks, __ATOMIC_RELAXED);
}
