#ifndef RECVX_SOUND_SEQUENCE_H
#define RECVX_SOUND_SEQUENCE_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* Validated offsets into caller-owned SPQ or sequence payload bytes, as
 * selected by the parser entrypoint. No serialized pointers. */
typedef struct RecvxSoundSequenceView {
    uint32_t program_offset, program_size;
    uint32_t environment_offset, environment_size; /* Optional type5, first16 bytes RM_SNDENV. */
    uint32_t sequence_offset, sequence_size;
    uint32_t midi_offset, midi_size, sequence_count;
    uint32_t record_offset, record_size;
    uint16_t event_offset, ticks_per_quarter;
} RecvxSoundSequenceView;

enum RecvxSoundSequenceResult {
    RECVX_SOUND_SEQUENCE_OK = 0,
    RECVX_SOUND_SEQUENCE_INVALID = 1,
    RECVX_SOUND_SEQUENCE_REQUIRED = 2,
    RECVX_SOUND_SEQUENCE_END = 3,
    RECVX_SOUND_SEQUENCE_BUDGET = 4
};

/* Source LoadSoundPackFile headers (16-byte entries, offset-zero terminator),
 * then IECS Sequences/Midi envelope. Does not interpret sequence events or
 * transfer/play sound. Output stays unchanged on failure. */
int recvx_sound_sequence_view(const unsigned char *data, size_t size,
                               unsigned bank, unsigned list,
                               RecvxSoundSequenceView *view);

/* Independent IECS sequence payload; all offsets are payload-relative and
 * program/environment fields are zero. No SPQ or device dependency. */
int recvx_sound_sequence_payload_view(const unsigned char *data, size_t size,
    unsigned list, RecvxSoundSequenceView *view);
/* Validate the bounded header table and disjoint payloads without selecting
 * a bank or interpreting header semantics. Repeated types/banks retain source
 * order; the output count excludes the terminator and is unchanged on failure. */
int recvx_sound_spq_headers(const unsigned char *data, size_t size, unsigned *headers);
/* Bounded SPQ section selection, including table/payload overlap checks.
 * Missing section is REQUIRED; failure leaves both outputs unchanged. */
int recvx_sound_spq_section(const unsigned char *data, size_t size,
    unsigned type, unsigned bank, uint32_t *offset, uint32_t *length);

/* Host cursor into one bounded IECS Midi record. time_scaled is elapsed
 * microseconds times PPQN, preserving fractional ticks without float drift. */
typedef struct RecvxSoundSequenceCursor {
    uint32_t offset, end, tick, tempo;
    uint64_t time_scaled;
    uint16_t resolution;
    uint8_t running_status, skip_delta, ended;
    /* MODMIDI sequence+0x33/34 and eight12-byte loop entries. Offsets are
     * host record offsets; no PS2 pointers or disk overlay. Opt-in for the
     * source worker; linear asset preflight does not follow back edges. */
    uint8_t loops_enabled, nrpn, loop_number, loop_jumped;
    struct {
        uint32_t offset, tick;
        uint64_t time_scaled;
        uint8_t id, remaining, running_status;
    } loops[8];
} RecvxSoundSequenceCursor;

typedef struct RecvxSoundSequenceEvent {
    uint32_t offset, tick, tempo;
    uint64_t time_us;
    uint8_t status, data1, data2, data_count;
} RecvxSoundSequenceEvent;

/* Host-owned event scheduler. The source cursor is committed one successfully
 * dispatched event at a time; a required/invalid callback leaves the cursor at
 * the failing event, while elapsed host time remains observable. */
typedef struct RecvxSoundSequenceRuntime {
    const unsigned char *data; /* caller-owned validated pack; never serialized */
    size_t size;
    RecvxSoundSequenceView view;
    RecvxSoundSequenceCursor cursor;
    uint64_t now_us;
    uint64_t now_fixed; /* Ideal host deadline in 1/128 us, not source residual. */
    uint32_t dispatched;
    uint8_t active;
} RecvxSoundSequenceRuntime;

typedef int (*RecvxSoundSequenceDispatch)(void *context,
                                          const RecvxSoundSequenceEvent *event);

int recvx_sound_sequence_begin(const unsigned char *data, size_t size,
                                const RecvxSoundSequenceView *view,
                                RecvxSoundSequenceCursor *cursor);
/* MODMIDI channel encoding: short note-off and high-bit omitted delta.
 * Tempo/end metadata and MODMIDI CC99/6/38 loop controls supported. Back
 * edges require loops_enabled, set by the source worker. Compression, SysEx
 * and unaudited channel forms return REQUIRED. Failures preserve outputs. */
int recvx_sound_sequence_next(const unsigned char *data, size_t size,
                               RecvxSoundSequenceCursor *cursor,
                               RecvxSoundSequenceEvent *event);
/* Inspect only the next delta/tick, preserving the accepted cursor. A future
 * unsupported/truncated event payload is not decoded before its tick is due. */
int recvx_sound_sequence_peek_tick(const unsigned char *data, size_t size,
                                    const RecvxSoundSequenceCursor *cursor,
                                    uint32_t *tick);

int recvx_sound_sequence_runtime_begin(const unsigned char *data, size_t size,
                                       const RecvxSoundSequenceView *view,
                                       RecvxSoundSequenceRuntime *runtime);
/* Advance by elapsed microseconds and dispatch every event whose decoded time
 * is due, using the exact time_scaled/resolution deadline (never its floor).
 * A zero callback result commits the event. Callback return values use
 * RECVX_SOUND_SEQUENCE_INVALID/REQUIRED; other nonzero values are REQUIRED.
 * BUDGET means the next due event was left queued; host time is accepted even
 * with zero budget. Retry with elapsed=0; accepted events are never replayed.
 * Failed callbacks must leave their own state unchanged.
 * After a nonzero budget is consumed, lookahead still reports parse failures
 * as INVALID/REQUIRED and leaves the cursor at that failing event. */
int recvx_sound_sequence_runtime_tick(RecvxSoundSequenceRuntime *runtime,
                                      uint64_t elapsed_us, uint32_t budget,
                                      RecvxSoundSequenceDispatch dispatch,
                                      void *context, uint32_t *events);
/* Fixed-point ideal-deadline variant for inspection. elapsed_fixed is
 * in 1/128 microseconds; now_us remains the floor for diagnostics. */
int recvx_sound_sequence_runtime_tick_fixed(RecvxSoundSequenceRuntime *runtime,
                                            uint64_t elapsed_fixed, uint32_t budget,
                                            RecvxSoundSequenceDispatch dispatch,
                                            void *context, uint32_t *events);
#ifdef __cplusplus
}
#endif
#endif
