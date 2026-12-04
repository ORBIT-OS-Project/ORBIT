#ifndef CORE_TIMER_H
#define CORE_TIMER_H

#include <CORE/core.h>

#define CORE_TIMER_PATH "device://timer"
#define CORE_TIMER_OP_READ 1u
#define CORE_TIMER_OP_GET_FREQUENCY 2u
#define CORE_TIMER_OP_WAIT 3u

core_status_t core_timer_set_frequency(core_t *core, uint32_t frequency_hz);
void core_timer_tick(core_t *core, uint64_t ticks);

#endif
