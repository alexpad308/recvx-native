#ifndef RECVX_SOUND_VOICE_OWNER_H
#define RECVX_SOUND_VOICE_OWNER_H
#include "versions/ps2/content/sound_voice_pool.h"
#include "versions/ps2/content/sound_voice_init.h"
#ifdef __cplusplus
extern "C" {
#endif

/* Global two-core owner. Channel/resource IDs are host identity tokens, not
 * PS2 addresses. The external backend owns resource bytes for each reservation.
 * Lists are bounded head-to-tail arrays of global slot IDs (core*24+voice).
 * Filtering each channel list by channel_id reproduces its source order. */
typedef struct RecvxSoundOwnedVoice {
    RecvxSoundPendingVoice voice;
    RecvxSoundProgramView view;
    RecvxSoundNoteStart initialized_note;
    uint64_t resource_id;
    uint32_t channel_id, note_id;
    uint8_t state, endx_guard; /* 0 free,1 pending,2 active; Voice4b. */
    uint8_t channel_list; /* 0 held,1 sustained,2 releasing. */
    uint8_t surround; /* Cached Voice4e; overwritten at deferred init only. */
    uint16_t observed_envelope; /* Voice12 cached by retirement-only4a8c. */
} RecvxSoundOwnedVoice;
typedef struct RecvxSoundVoiceList { uint8_t slots[48], count; } RecvxSoundVoiceList;
typedef struct RecvxSoundVoiceOwner {
    RecvxSoundVoicePool pool;
    RecvxSoundOwnedVoice slots[48];
    RecvxSoundVoiceList pending[2], active[2], channel_order, sustained_order, release_order;
    uint32_t key_off[2]; /* Source a9e8 masks: queued until32c4 flush. */
    uint8_t retirement_enabled; /* Source aa24: init1; allocation sweep may clear. */
} RecvxSoundVoiceOwner;

/* New storage only, after closing every prior backend reservation. */
int recvx_sound_voice_owner_init(RecvxSoundVoiceOwner *owner);
int recvx_sound_voice_owner_valid(const RecvxSoundVoiceOwner *owner);

/* Reserve actual resource/backend ownership for this slot, not audible output.
 * On error preserve backend state; callback may not reenter/mutate owner or
 * channel. Missing backend is REQUIRED. Successful enqueue captures overrides
 * then resets them with pool/payload/list commit. Unselected notes do nothing
 * and retain output slot. Exhausted selected core keeps sweep/steal REQUIRED. */
typedef int (*RecvxSoundVoiceReserve)(void *context, unsigned slot,
    uint64_t resource_id, const RecvxSoundProgramView *view);
int recvx_sound_voice_owner_enqueue(RecvxSoundVoiceOwner *owner,
    uint32_t channel_id, RecvxSoundChannel *channel, uint64_t resource_id,
    const RecvxSoundProgramView *view, unsigned key, unsigned velocity,
    uint32_t note_id, const uint32_t *cadence,
    RecvxSoundVoiceReserve reserve, void *context, unsigned *slot);

typedef struct RecvxSoundExtendedNote {
    uint8_t channel, key, note_id, velocity;
} RecvxSoundExtendedNote;
/* Complete seven-byte MODMSIN message FD10, consumed by MODHSYN1398.
 * Header low nibble selects the channel;14b4 masks key to seven bits on BOTH
 * dispatch branches. Note ID/velocity are full bytes and the final byte is
 * unused. Other commands remain REQUIRED; malformed lengths are INVALID.
 * This decodes dispatch arguments only, without selecting a resource. */
int recvx_sound_extended_note_decode(const uint8_t *bytes, size_t length,
    RecvxSoundExtendedNote *output);

typedef struct RecvxSoundVoiceObservation {
    RecvxSoundChannel channel; /* Current controls for the requested channel ID. */
    uint16_t envelope, group;
} RecvxSoundVoiceObservation;
/* Read-only snapshot. REQUIRED for missing hardware envelope/group/channel.
 * Caller must serialize the sweep with channel updates and backend rendering. */
typedef int (*RecvxSoundVoiceObserve)(void *context, unsigned slot,
    uint32_t channel_id, RecvxSoundVoiceObservation *observation);
typedef struct RecvxSoundVoiceActivation {
    unsigned slot;
    uint64_t resource_id;
    RecvxSoundProgramView view;
    RecvxSoundVoiceInitial initial;
} RecvxSoundVoiceActivation;
typedef struct RecvxSoundVoiceActivationBatch {
    RecvxSoundVoiceActivation voices[48];
    unsigned count;
    uint32_t key_on[2];
} RecvxSoundVoiceActivationBatch;
/* Atomic acceptance of volume,pitch,wave/ADSR/routing in supplied order and
 * key-on masks after each core's entries, core0 then1. Failure changes nothing.
 * The owner stages all changes and RNG before calling once. No assumed ENDX,
 * cadence/group, envelope or software-synth completion. Full waiting sweep
 * returns WAIT without calling backend. Empty sweep returns OK. */
typedef int (*RecvxSoundVoiceActivate)(void *context, const RecvxSoundVoiceActivationBatch *batch);
int recvx_sound_voice_owner_activate(RecvxSoundVoiceOwner *owner,
    const uint32_t *cadence, uint32_t *rng, RecvxSoundVoiceObserve observe,
    RecvxSoundVoiceActivate activate, void *context);

/* Source5694/5840 no-sustain pending cancellation only. note_id255 matches
 * all matching-key IDs. Exact current sustain byte is required; nonzero or
 * any matching active voice is REQUIRED before mutating channel/lists/pool.
 * Backend atomically releases reservations in supplied oldest-first order.
 * No key-off or fake envelope retirement. No match still updates glide key. */
typedef int (*RecvxSoundVoiceCancel)(void *context, const uint8_t *slots, unsigned count);
int recvx_sound_voice_owner_cancel_pending(RecvxSoundVoiceOwner *owner,
    uint32_t channel_id, RecvxSoundChannel *channel, unsigned key,
    uint32_t note_id, const uint8_t *sustain,
    RecvxSoundVoiceCancel cancel, void *context);

/* Full ordinary5694: held -> sustained for nonzero sustain, otherwise pending
 * cancel or active -> releasing plus both LFO releases and queued key-off.
 * Reservation cancel callback is needed only when pending voices are freed.
 * Active release does not require a backend write until flush_key_off. */
int recvx_sound_voice_owner_note_off(RecvxSoundVoiceOwner *owner,
    uint32_t channel_id, RecvxSoundChannel *channel, unsigned key,
    uint32_t note_id, const uint8_t *sustain, RecvxSoundVoiceCancel cancel, void *context);
/* FD10 -> ordinary5f90 allocator or5694 note-off, retaining the independent
 * note ID. Caller binds the global context/channel identity, current program,
 * resource, cadence and actual backend. Velocity128..255 remains REQUIRED
 * until the allocator's wider velocity behavior is implemented. Velocity0
 * needs only the channel/sustain/cancel binding; resource/cadence/slot may be
 * absent and an existing slot output is preserved. Failures are atomic under
 * the same backend callback contracts as enqueue/note_off. */
int recvx_sound_voice_owner_extended_note(RecvxSoundVoiceOwner *owner,
    uint32_t channel_id, RecvxSoundChannel *channel, const uint8_t *bytes, size_t length,
    uint64_t resource_id, const RecvxSoundProgramView *view, const uint32_t *cadence,
    const uint8_t *sustain, RecvxSoundVoiceReserve reserve, RecvxSoundVoiceCancel cancel,
    void *context, unsigned *slot);
/* Source5974: any nonzero byte holds; transition nonzero->0 visits sustained
 * HEAD first, unlike note-off's held TAIL traversal. sustain is host-owned
 * channel32 storage and commits with lists/LFO/key-off/cancellation. */
int recvx_sound_voice_owner_sustain(RecvxSoundVoiceOwner *owner,
    uint32_t channel_id, uint8_t *sustain, unsigned value,
    RecvxSoundVoiceCancel cancel, void *context);
/* MODHSYN CC123 -> 5ab4: held TAIL first, then sustained TAIL first.
 * Cancels pending reservations; active voices enter release and queue key-off.
 * Unlike note-off/CC64, this path does NOT release either LFO or alter the
 * channel's last-note/sustain state. Existing releasing voices are untouched.
 * Cancellation callback accepts the entire pending batch atomically. */
int recvx_sound_voice_owner_all_notes_off(RecvxSoundVoiceOwner *owner,
    uint32_t channel_id, RecvxSoundVoiceCancel cancel, void *context);

/* Atomic backend write of both queued masks, core0 then1. Missing/rejected
 * sink preserves masks. Activation refuses to run until this flush completes,
 * so its observed envelopes cannot precede source32c4's key-off writes. */
typedef int (*RecvxSoundVoiceKeyOff)(void *context, const uint32_t masks[2]);
int recvx_sound_voice_owner_flush_key_off(RecvxSoundVoiceOwner *owner,
    RecvxSoundVoiceKeyOff write, void *context);

typedef struct RecvxSoundVoiceRetirement {
    uint16_t envelope;
    uint8_t guard, retire;
} RecvxSoundVoiceRetirement;
/* Source4b10..4b88 only. ENDX is an observed single-bit value. Guards apply
 * only to flags300; release flags bypass guard and retire on envelope0.
 * Held/sustained with guard>0 decrement on ENDX or clear on !ENDX, cache7fff,
 * and never retire on that same sample. No inference from PCM duration. */
int recvx_sound_voice_retirement(uint16_t flags, uint8_t guard,
    uint16_t envelope, unsigned endx, RecvxSoundVoiceRetirement *output);
typedef struct RecvxSoundVoiceEndObservation {
    uint32_t endx[2];
    uint64_t envelopes_bound;
    uint16_t envelope[48];
    uint8_t cores_bound; /* Bit0/1 identify actual ENDX snapshots. */
} RecvxSoundVoiceEndObservation;
/* Retirement-only4a8c sweep, core0 then1 oldest first. Binding required for
 * every active voice, including held and sustained. Successful callback
 * retires actual backend use for all supplied slots atomically. Updates
 * guard/envelope even when no voice retires; does not tick LFO or PCM. */
int recvx_sound_voice_owner_reap(RecvxSoundVoiceOwner *owner,
    const RecvxSoundVoiceEndObservation *observation,
    RecvxSoundVoiceCancel retire, void *context);

/* C0, B0(CC5/7/10/11/65/84), E0 on the complete three-list binding.
 * Visits held/sustained/releasing HEAD first, including pending work.
 * CC7/11/10 use cached base gain/expression/pan/surround, not a fresh note
 * projection; pending reuse can retain these from an earlier note until36b4.
 * Captured one-shot overrides remain intact. Deferred init may later resolve
 * them again with current channel state. Equal channel values skip voice writes.
 * stereo is an explicit runtime mode binding (0 mono,1 stereo).
 * Atomic channel and owner commit; no register/cache/LFO/RNG/backend writes.
 * CC64 uses owner_sustain with its separate host channel32 storage. Unsupported
 * controllers remain REQUIRED; caller supplies global channel identity. */
int recvx_sound_voice_owner_control(RecvxSoundVoiceOwner *owner,
    uint32_t channel_id, RecvxSoundChannel *channel, unsigned status,
    unsigned data1, unsigned data2, unsigned stereo);
/* MODHSYN FD02 / all-notes / selector127 subset (1398 -> f1c ->4098).
 * Update held/sustained/releasing voices, including pending; no channel bend
 * mutation, equal-value short circuit, override consumption or register write.
 * low/high are explicit seven-bit payload bytes. Validate owner/list bounds
 * before reading its owned fixed-width split records or publishing offsets. */
int recvx_sound_voice_owner_extended_pitch(RecvxSoundVoiceOwner *owner,
    uint32_t channel_id, unsigned low, unsigned high);
/* MODHSYN FD01 all-notes/selector127: updates existing three-list voice pan,
 * including pending work. Does not change channel CC10, note overrides,
 * caches or device registers. Raw0 clamps to -63; stereo is explicit. */
int recvx_sound_voice_owner_extended_pan(RecvxSoundVoiceOwner *owner,
    uint32_t channel_id, unsigned raw, unsigned stereo);

typedef struct RecvxSoundVoiceTickObservation {
    RecvxSoundVoiceEndObservation end;
    uint64_t groups_bound;
    uint16_t group[48];
} RecvxSoundVoiceTickObservation;
typedef struct RecvxSoundVoiceTickEntry {
    unsigned slot;
    RecvxSoundVoiceWrites writes;
    uint16_t envelope_feedback; /* Optional driver telemetry493c, not Voice12. */
    uint8_t retire, envelope_feedback_valid;
} RecvxSoundVoiceTickEntry;
typedef struct RecvxSoundVoiceTickBatch {
    RecvxSoundVoiceTickEntry entries[48];
    unsigned count, surviving;
} RecvxSoundVoiceTickBatch;
/* Atomic ordered transaction: core0/core1, oldest active first. A retiring
 * entry releases backend/resource use without modulation or register writes.
 * Other entries carry optional envelope telemetry then pitch/volume writes.
 * Callback accepts even a no-write batch so live backend ownership is explicit;
 * on failure it must change nothing and must not reenter/mutate owner or RNG. */
typedef int (*RecvxSoundVoiceTickAccept)(void *context, const RecvxSoundVoiceTickBatch *batch);
/* Ordinary sampled47d8. Read ENDX for both cores even when empty or retirement
 * is disabled. Read envelopes only when retirement_enabled; groups only for
 * survivors. Retiring voices consume no RNG. Stage entire owner/RNG before
 * backend acceptance, then set retirement_enabled1 (4a5c). Voice12 is NOT
 * updated here; only standalone4a8c reap writes that field. Caller provides
 * actual cadence by invoking once per source synth tick, never once per PCM
 * sample by assumption. No key-off flush/init, PCM or inferred ENDX/envelope. */
int recvx_sound_voice_owner_tick(RecvxSoundVoiceOwner *owner,
    const RecvxSoundVoiceTickObservation *observation, uint32_t *rng,
    RecvxSoundVoiceTickAccept accept, void *context);
#ifdef __cplusplus
}
#endif
#endif
