#ifndef RECVX_SOUND_CLOCK_H
#define RECVX_SOUND_CLOCK_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

enum {
    RECVX_SOUND_CLOCK_OK = 0,
    RECVX_SOUND_CLOCK_INVALID = 1,
    RECVX_SOUND_CLOCK_REQUIRED = 2,
    RECVX_SOUND_CLOCK_BUDGET = 4
};

/* Pinned TSNDDRV + IOPRP213/TIMEMANI source1/prescale1 maps to36.864 MHz.
 * Production validates both modules through sound_timer.h before binding.
 * The phase is
 * source timer cycles expressed over one microsecond denominator; it is not a
 * wall-clock sample counter and it does not invoke MODMIDI/MODHSYN. */
typedef struct RecvxSoundClock {
    uint32_t source_hz;
    uint32_t timer_count;
    uint64_t phase;
    uint64_t ticks;
    uint32_t pending_ticks;
} RecvxSoundClock;

/* Initialize the audited nominal profile without checking input content.
 * Does not establish live interrupt/worker delivery. */
void recvx_sound_clock_init(RecvxSoundClock *clock);

/* Convert elapsed host microseconds into nominal host timer ticks.
 * The staged phase/tick total commits only when all due interrupts fit budget;
 * BUDGET leaves both unchanged. This reports cadence only; the caller must
 * separately bind each returned tick to the source worker and backend. */
int recvx_sound_clock_advance(RecvxSoundClock *clock, uint64_t elapsed_us,
                              uint32_t budget, uint32_t *due_ticks);

typedef int (*RecvxSoundClockTick)(void *context, uint64_t tick);

/* Stage elapsed time and commit each accepted callback. Failed callbacks must
 * not mutate their state. Retry pending ticks with elapsed_us=0; new elapsed
 * time is rejected while work remains. Budget failure changes nothing. */
int recvx_sound_clock_dispatch(RecvxSoundClock *clock, uint64_t elapsed_us,
                               uint32_t budget, RecvxSoundClockTick tick,
                               void *context, uint32_t *dispatched);

#ifdef __cplusplus
}
#endif
#endif
