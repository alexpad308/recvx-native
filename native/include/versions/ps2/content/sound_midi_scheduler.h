#ifndef RECVX_SOUND_MIDI_SCHEDULER_H
#define RECVX_SOUND_MIDI_SCHEDULER_H
#include "versions/ps2/content/sound_midi_clock.h"
#include "versions/ps2/content/sound_sequence.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef struct RecvxSoundMidiScheduler {
    RecvxSoundMidiClock midi;
    RecvxSoundSequenceRuntime sequence;
    uint8_t active;
    uint8_t scan_pending; /* Current scan has accepted time, but still has work. */
    uint32_t pending_wakeups; /* Later, unattempted scans in this submission. */
} RecvxSoundMidiScheduler;

/* Bind one validated sequence cursor to a host ideal-deadline clock. The
 * input pack remains caller-owned and is never copied as a serialized pointer. */
int recvx_sound_midi_scheduler_begin(const unsigned char *data, size_t size,
                                     const RecvxSoundSequenceView *view,
                                     uint32_t init_us,
                                     RecvxSoundMidiScheduler *scheduler);

/* Inspection model, not MODMIDI's quantized residual/tick worker. At most 4096
 * scans may be submitted per call. Accepted events commit individually. A failed
 * callback must leave its own state unchanged. Retry with wakeups=0 to drain
 * pending scans without replaying accepted events or adding elapsed time.
 * New scans are rejected while pending work exists. */
int recvx_sound_midi_scheduler_wake(RecvxSoundMidiScheduler *scheduler,
                                    uint32_t wakeups, uint32_t event_budget,
                                    RecvxSoundSequenceDispatch dispatch,
                                    void *context, uint32_t *events);

#ifdef __cplusplus
}
#endif
#endif
