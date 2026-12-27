#ifndef RECVX_SOUND_MIDI_CLOCK_H
#define RECVX_SOUND_MIDI_CLOCK_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

enum {
    RECVX_MIDI_CLOCK_OK = 0,
    RECVX_MIDI_CLOCK_INVALID = 1,
    RECVX_MIDI_CLOCK_REQUIRED = 2,
    RECVX_MIDI_CLOCK_BUDGET = 4
};

/* MODMIDI stores the per-wakeup increment at 0x3b20. This host cumulative
 * clock is not MODMIDI's uint32 residual/current MIDI tick state. */
typedef struct RecvxSoundMidiClock {
    uint32_t init_us;
    uint32_t step_fixed;
    uint64_t elapsed_fixed;
    uint64_t wakeups;
} RecvxSoundMidiClock;

void recvx_sound_midi_clock_init(RecvxSoundMidiClock *clock, uint32_t init_us);

typedef int (*RecvxSoundMidiWakeup)(void *context, uint64_t wakeup,
                                    uint64_t elapsed_fixed);

/* Commit each accepted callback. Budget failure changes nothing; callback
 * failure preserves the accepted prefix. Retry only wakeups-dispatched.
 * A failing callback must not mutate its state. */
int recvx_sound_midi_clock_advance(RecvxSoundMidiClock *clock,
                                   uint32_t wakeups, uint32_t budget,
                                   RecvxSoundMidiWakeup callback, void *context,
                                   uint32_t *dispatched);

#ifdef __cplusplus
}
#endif
#endif
