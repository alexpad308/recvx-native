#include "versions/ps2/content/sound_midi_clock.h"
#include <limits.h>

void recvx_sound_midi_clock_init(RecvxSoundMidiClock *clock, uint32_t init_us)
{
    if (!clock) return;
    clock->init_us = init_us;
    clock->step_fixed = init_us << 7;
    clock->elapsed_fixed = 0;
    clock->wakeups = 0;
}

int recvx_sound_midi_clock_advance(RecvxSoundMidiClock *clock,
                                   uint32_t wakeups, uint32_t budget,
                                   RecvxSoundMidiWakeup callback, void *context,
                                   uint32_t *dispatched)
{
    if (dispatched) *dispatched = 0;
    if (!clock || !callback || !clock->init_us || clock->init_us > (UINT32_MAX >> 7) ||
        clock->step_fixed != (clock->init_us << 7) ||
        clock->wakeups > UINT64_MAX - wakeups ||
        clock->elapsed_fixed > UINT64_MAX - (uint64_t)clock->step_fixed * wakeups)
        return RECVX_MIDI_CLOCK_INVALID;
    if (wakeups > budget)
        return RECVX_MIDI_CLOCK_BUDGET;
    for (uint32_t i = 0; i < wakeups; ++i) {
        const uint64_t elapsed = clock->elapsed_fixed + clock->step_fixed;
        const int result = callback(context, clock->wakeups, elapsed);
        if (result != 0) {
            if (dispatched) *dispatched = i;
            return result == RECVX_MIDI_CLOCK_INVALID ?
                RECVX_MIDI_CLOCK_INVALID : RECVX_MIDI_CLOCK_REQUIRED;
        }
        clock->elapsed_fixed = elapsed;
        ++clock->wakeups;
    }
    if (dispatched) *dispatched = wakeups;
    return RECVX_MIDI_CLOCK_OK;
}
