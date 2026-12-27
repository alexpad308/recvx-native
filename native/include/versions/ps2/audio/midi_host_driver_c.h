#pragma once
#include "versions/ps2/audio/midi_host_session.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct RecvxMidiHostDriver RecvxMidiHostDriver;

typedef struct RecvxMidiHostDriverSnapshot {
    RecvxMidiHostSnapshot session;
    uint64_t completed;
    unsigned prepared, phase, waits, worker_event, queued_pitch, queued_pan;
} RecvxMidiHostDriverSnapshot;

enum { RECVX_MIDI_DRIVER_WAITING = 8 };

/* Own exactly one copied bank/list and unstarted session. No port/clock or
 * device is inferred. Non-null *output is rejected without replacing it.
 * prepare binds the same owned session atomically; failure remains retryable.
 * A loaded but unprepared driver rejects submit/advance/worker/render. */
int recvx_midi_driver_load(const unsigned char *pack, size_t size,
    unsigned bank, unsigned list, RecvxMidiHostDriver **output);
/* Separate copied bank1 payloads; no synthetic SPQ or playback implied. */
int recvx_midi_driver_load_bank1(const unsigned char *sequence, size_t sequence_size,
    const unsigned char *program, size_t program_size, unsigned list,
    RecvxMidiHostDriver **output);
/* Holds the same mutex as commands and entire worker/render periods. Waiting8
 * means a command owns the driver; REQUIRED means the session is not quiescent.
 * This does not detach a borrowed production driver or stop a device service. */
int recvx_midi_driver_replace_bank1_program(RecvxMidiHostDriver *driver,
    const unsigned char *program, size_t size);
void recvx_midi_driver_destroy(RecvxMidiHostDriver *driver);
/* Calls on a live owner are serialized, including the entire period's
 * worker/render transaction. Stop/join all users before destroy. Sink
 * callbacks execute inside this boundary and must not reenter this driver. */
int recvx_midi_driver_prepare(RecvxMidiHostDriver *driver, const RecvxMidiHostConfig *config);
int recvx_midi_driver_snapshot(const RecvxMidiHostDriver *driver,
    RecvxMidiHostDriverSnapshot *output);
/* Preparation is permanent for this driver lifetime. No playback snapshot. */
int recvx_midi_driver_prepared(const RecvxMidiHostDriver *driver);
/* Repeated self-contained embedded cues can reuse immutable preflight.
 * Other records retain worker serialization and live channel checks. */
int recvx_midi_driver_validate_record(RecvxMidiHostDriver *driver, unsigned bank, unsigned list);
/* Submit OK means owned, not completed. advance may return Waiting8.
 * Pending commands are retried with advance, never resubmitted. */
int recvx_midi_driver_submit(RecvxMidiHostDriver *driver, const unsigned char *bytes, size_t size);
int recvx_midi_driver_submit_start_change(RecvxMidiHostDriver *driver,
    const unsigned char *start, size_t start_length,
    const unsigned char *change, size_t change_length);
int recvx_midi_driver_advance(RecvxMidiHostDriver *driver, uint32_t budget);
int recvx_midi_driver_worker(RecvxMidiHostDriver *driver, uint32_t budget);
int recvx_midi_driver_render_submit(RecvxMidiHostDriver *driver, unsigned frames,
    RecvxMidiHostSink sink, void *context);
/* Service one 200-frame interval. A rejected sink retains the pending render;
 * retry renders it without executing another worker. No command is advanced.
 * Null sink is REQUIRED before any worker mutation. */
int recvx_midi_driver_period(RecvxMidiHostDriver *driver, uint32_t budget,
    RecvxMidiHostSink sink, void *context);
/* Sum pre-DSP buses for one interval and publish through one accepting sink.
 * All rendered backends commit only after that sink accepts. Workers already
 * accepted before a later failure retain their pending intervals for retry.
 * Drivers must be unique; locks use stable address order. */
int recvx_midi_driver_group_period(RecvxMidiHostDriver *const *drivers, unsigned count,
    uint32_t budget, RecvxMidiHostSink sink, void *context);
#ifdef __cplusplus
}
#endif
