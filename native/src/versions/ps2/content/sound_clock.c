#include "versions/ps2/content/sound_clock.h"
#include <limits.h>

enum { RECVX_IOP_CLOCK_HZ = 36864000u, RECVX_TIMER_COUNT = 0x25800u,
       RECVX_US_DENOMINATOR = 1000000u };

void recvx_sound_clock_init(RecvxSoundClock *clock)
{
    if (!clock) return;
    clock->source_hz = RECVX_IOP_CLOCK_HZ;
    clock->timer_count = RECVX_TIMER_COUNT;
    clock->phase = 0;
    clock->ticks = 0;
    clock->pending_ticks = 0;
}

int recvx_sound_clock_advance(RecvxSoundClock *clock, uint64_t elapsed_us,
                              uint32_t budget, uint32_t *due_ticks)
{
    if (due_ticks) *due_ticks = 0;
    if (!clock || clock->source_hz != RECVX_IOP_CLOCK_HZ ||
        clock->timer_count != RECVX_TIMER_COUNT ||
        clock->phase >= (uint64_t)clock->timer_count * RECVX_US_DENOMINATOR ||
        clock->pending_ticks)
        return RECVX_SOUND_CLOCK_INVALID;
    if (elapsed_us > (UINT64_MAX - clock->phase) / clock->source_hz)
        return RECVX_SOUND_CLOCK_INVALID;

    const uint64_t numerator = elapsed_us * clock->source_hz + clock->phase;
    const uint64_t denominator = (uint64_t)clock->timer_count * RECVX_US_DENOMINATOR;
    const uint64_t due = numerator / denominator;
    if (due > UINT32_MAX || due > UINT64_MAX - clock->ticks)
        return RECVX_SOUND_CLOCK_INVALID;
    if (due > budget) return RECVX_SOUND_CLOCK_BUDGET;

    RecvxSoundClock staged = *clock;
    staged.phase = numerator % denominator;
    staged.ticks += due;
    *clock = staged;
    if (due_ticks) *due_ticks = (uint32_t)due;
    return RECVX_SOUND_CLOCK_OK;
}

int recvx_sound_clock_dispatch(RecvxSoundClock *clock, uint64_t elapsed_us,
                               uint32_t budget, RecvxSoundClockTick tick,
                               void *context, uint32_t *dispatched)
{
    if (dispatched) *dispatched = 0;
    if (!clock || !tick) return RECVX_SOUND_CLOCK_INVALID;
    if ((clock->pending_ticks && elapsed_us) ||
        clock->source_hz != RECVX_IOP_CLOCK_HZ ||
        clock->timer_count != RECVX_TIMER_COUNT ||
        clock->phase >= (uint64_t)clock->timer_count * RECVX_US_DENOMINATOR)
        return RECVX_SOUND_CLOCK_INVALID;
    if (elapsed_us > (UINT64_MAX - clock->phase) / clock->source_hz)
        return RECVX_SOUND_CLOCK_INVALID;
    const uint64_t numerator = elapsed_us * clock->source_hz + clock->phase;
    const uint64_t denominator = (uint64_t)clock->timer_count * RECVX_US_DENOMINATOR;
    const uint64_t due = clock->pending_ticks ? clock->pending_ticks : numerator / denominator;
    if (due > UINT64_MAX - clock->ticks)
        return RECVX_SOUND_CLOCK_INVALID;
    if (due > budget) return RECVX_SOUND_CLOCK_BUDGET;
    clock->phase = numerator % denominator;
    clock->pending_ticks = (uint32_t)due;
    for (uint64_t i = 0; i < due; ++i) {
        const int result = tick(context, clock->ticks);
        if (result != 0) {
            if (dispatched) *dispatched = (uint32_t)i;
            return result == RECVX_SOUND_CLOCK_INVALID ?
                RECVX_SOUND_CLOCK_INVALID : RECVX_SOUND_CLOCK_REQUIRED;
        }
        ++clock->ticks;
        --clock->pending_ticks;
    }
    if (dispatched) *dispatched = (uint32_t)due;
    return RECVX_SOUND_CLOCK_OK;
}
