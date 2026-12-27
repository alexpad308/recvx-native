#ifndef RECVX_SOUND_MIDI_SOURCE_SCHEDULER_H
#define RECVX_SOUND_MIDI_SOURCE_SCHEDULER_H
#include "versions/ps2/content/sound_sequence.h"
#ifdef __cplusplus
extern "C" {
#endif

/* Bounded host translation of MODMIDI 0x948/0xf78/0x14bc/0x1570. No timer,
 * synth or serialized pointer binding is implied by this state. */
typedef struct RecvxSoundMidiSourceScheduler {
    const unsigned char *data; /* Immutable, caller-owned sequence bytes. */
    size_t size;
    RecvxSoundSequenceCursor cursor, eot_cursor;
    uint32_t increment, residual, period, source_tick, tempo, scale;
    uint64_t wakeups; /* Completed worker calls, excluding a suspended call. */
    uint32_t dispatched, pending_wakeups;
    uint16_t used_channels;
    uint8_t active, ended, scan_pending, cleanup_pending, cleanup_index;
} RecvxSoundMidiSourceScheduler;

/* Both shifts wrap at uint32 width before the two unsigned divisions. A zero
 * period is REQUIRED (source would spin); malformed divisors are INVALID. */
int recvx_sound_midi_source_period(uint32_t tempo, uint16_t ppqn, uint32_t scale,
                                   uint32_t *period);
int recvx_sound_midi_source_begin(const unsigned char *data, size_t size,
                                  const RecvxSoundSequenceView *view,
                                  uint32_t increment, uint32_t scale,
                                  RecvxSoundMidiSourceScheduler *scheduler);

/* MODMIDI 0x14bc emits CC64=0 then CC123=0 for each used channel, ascending.
 * Each successful callback commits one cleanup message; failure must leave
 * the callback's own state unchanged. It must represent actual acceptance
 * when used for playback; an inspection callback is not a synth binding. */
typedef int (*RecvxSoundMidiSourceCleanup)(void *context, unsigned channel,
                                           unsigned controller);

/* Add uint32 residual once per worker call, drain ALL due events at the
 * current tick, then subtract period and advance uint32 tick. work_budget
 * counts each event (including EOT), tick subtraction and cleanup message.
 * At most 4096 wakeups can be submitted. Accepted prefixes remain committed;
 * failures/budget retain the current and later scans for wakeups=0 retry.
 * New wakeups while suspended are INVALID. EOT completion (ended/residual=0)
 * waits for all cleanup messages; missing cleanup returns REQUIRED. Source
 * callback results are OK/INVALID/REQUIRED. events excludes EOT and cleanup.
 * Callbacks must not reenter or mutate the scheduler or its immutable bytes.
 * Missing event dispatch is REQUIRED before accepting a new scan.
 * No more worker calls run after completion; queued later wakeups are dropped. */
int recvx_sound_midi_source_wake(RecvxSoundMidiSourceScheduler *scheduler,
                                 uint32_t wakeups, uint32_t work_budget,
                                 RecvxSoundSequenceDispatch dispatch,
                                 RecvxSoundMidiSourceCleanup cleanup,
                                 void *context, uint32_t *events);
#ifdef __cplusplus
}
#endif
#endif
