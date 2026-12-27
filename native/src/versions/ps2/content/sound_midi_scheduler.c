#include "versions/ps2/content/sound_midi_scheduler.h"
#include <string.h>

int recvx_sound_midi_scheduler_begin(const unsigned char *data, size_t size,
                                     const RecvxSoundSequenceView *view,
                                     uint32_t init_us,
                                     RecvxSoundMidiScheduler *scheduler)
{
    RecvxSoundMidiScheduler staged = {0};
    if (!scheduler || !init_us || init_us > (UINT32_MAX >> 7))
        return RECVX_MIDI_CLOCK_INVALID;
    recvx_sound_midi_clock_init(&staged.midi, init_us);
    const int result = recvx_sound_sequence_runtime_begin(data, size, view,
                                                           &staged.sequence);
    if (result != RECVX_SOUND_SEQUENCE_OK)
        return result == RECVX_SOUND_SEQUENCE_INVALID ?
            RECVX_MIDI_CLOCK_INVALID : RECVX_MIDI_CLOCK_REQUIRED;
    staged.active = 1;
    *scheduler = staged;
    return RECVX_MIDI_CLOCK_OK;
}

int recvx_sound_midi_scheduler_wake(RecvxSoundMidiScheduler *scheduler,
                                    uint32_t wakeups, uint32_t event_budget,
                                    RecvxSoundSequenceDispatch dispatch,
                                    void *context, uint32_t *events)
{
    if (events) *events = 0;
    if (!scheduler || !scheduler->active || !dispatch ||
        !scheduler->sequence.active || !scheduler->midi.init_us ||
        scheduler->midi.init_us > (UINT32_MAX >> 7) ||
        scheduler->midi.step_fixed != (scheduler->midi.init_us << 7) ||
        scheduler->pending_wakeups > 4096 || scheduler->scan_pending > 1 ||
        (!scheduler->scan_pending && scheduler->pending_wakeups) ||
        (scheduler->scan_pending && wakeups) ||
        scheduler->midi.elapsed_fixed > UINT64_MAX -
            (uint64_t)scheduler->scan_pending * scheduler->midi.step_fixed ||
        scheduler->sequence.now_fixed != scheduler->midi.elapsed_fixed +
            (uint64_t)scheduler->scan_pending * scheduler->midi.step_fixed)
        return RECVX_MIDI_CLOCK_INVALID;
    if (wakeups > 4096) return RECVX_MIDI_CLOCK_BUDGET;
    const uint32_t count = wakeups ? wakeups : scheduler->pending_wakeups + scheduler->scan_pending;
    if (scheduler->midi.wakeups > UINT64_MAX - count ||
        scheduler->midi.elapsed_fixed > UINT64_MAX -
            (uint64_t)scheduler->midi.step_fixed * count)
        return RECVX_MIDI_CLOCK_INVALID;
    if (wakeups) {
        scheduler->scan_pending = 1;
        scheduler->pending_wakeups = wakeups - 1;
    }
    uint32_t remaining = event_budget, total = 0;
    while (scheduler->scan_pending) {
        uint32_t delivered = 0;
        const uint64_t elapsed = scheduler->sequence.now_fixed ==
            scheduler->midi.elapsed_fixed ? scheduler->midi.step_fixed : 0;
        const int result = recvx_sound_sequence_runtime_tick_fixed(
            &scheduler->sequence, elapsed, remaining,
            dispatch, context, &delivered);
        total += delivered;
        remaining -= delivered;
        if (result != RECVX_SOUND_SEQUENCE_OK) {
            if (events) *events = total;
            if (result == RECVX_SOUND_SEQUENCE_BUDGET)
                return RECVX_MIDI_CLOCK_BUDGET;
            return result == RECVX_SOUND_SEQUENCE_INVALID ?
                RECVX_MIDI_CLOCK_INVALID : RECVX_MIDI_CLOCK_REQUIRED;
        }
        scheduler->midi.elapsed_fixed += scheduler->midi.step_fixed;
        ++scheduler->midi.wakeups;
        scheduler->scan_pending = scheduler->pending_wakeups != 0;
        if (scheduler->scan_pending) --scheduler->pending_wakeups;
    }
    if (events) *events = total;
    return RECVX_MIDI_CLOCK_OK;
}
