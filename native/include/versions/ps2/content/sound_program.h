#ifndef RECVX_SOUND_PROGRAM_H
#define RECVX_SOUND_PROGRAM_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

enum RecvxSoundProgramResult {
    RECVX_SOUND_PROGRAM_OK = 0,
    RECVX_SOUND_PROGRAM_INVALID = 1,
    RECVX_SOUND_PROGRAM_REQUIRED = 2
};

/* Single-split/single-sample voice projection from a MIDI_PRG_BANK section.
 * Preserve all synthesis parameters as bounded pointer-free disk records.
 * wave_offset is relative to the supplied section, never a runtime address. */
typedef struct RecvxSoundProgramView {
    uint32_t program_index, set_index, sample_index, wave_index;
    uint32_t wave_offset, wave_size, body_size;
    uint16_t rate, adsr1, adsr2;
    uint8_t base_note, velocity_curve, loop, spu_attributes;
    uint8_t program[36], split[20], sample_set[4], sample[42];
} RecvxSoundProgramView;

/* No invented fallback for absent programs, layered voices or unknown layout.
 * Every reference is bounded by its own record and output is atomic. This
 * resolves resource identity, not note/velocity selection or synthesis parity. */
int recvx_sound_program_view(const unsigned char *data, size_t size,
                              unsigned program, RecvxSoundProgramView *view);

/* Resolve a note against a multi-split program record.  The legacy view
 * function intentionally remains single-split-only for callers that do not
 * provide a note; this variant selects the source split atomically. */
int recvx_sound_program_view_for_note(const unsigned char *data, size_t size,
                                      unsigned program, unsigned note,
                                      RecvxSoundProgramView *view);

typedef struct RecvxSoundProgramNote {
    uint32_t crossfade; /* MODHSYN 16.16 factor before channel/group gain. */
    uint16_t base_gain; /* Voice+0x16, before channel/expression/LFO/pan. */
    uint8_t selected, velocity;
} RecvxSoundProgramNote;

/* Apply MODHSYN key/velocity selection and curve-0 base gain to an already
 * validated single-sample view. Does not initialize a full voice or imply
 * playback. Unsupported curves/volume ranges return REQUIRED atomically. */
int recvx_sound_program_note(const RecvxSoundProgramView *view, unsigned note,
                            unsigned velocity, RecvxSoundProgramNote *output);

typedef struct RecvxSoundChannel {
    uint8_t program; /* 255 until an explicit program change. */
    uint8_t volume, expression; /* MODHSYN internal range 0..128. */
    int8_t pan; /* MODHSYN channel offset, -63..63. */
    uint8_t expression_override, pan_override; /* Channel+0x2f/0x30, initially 255. */
    int16_t pitch_bend; /* Channel26, initially0; live E0 list update remains separate. */
    uint16_t pitch_override; /* Channel28, initiallyffff; high bit follows channel. */
    uint16_t portamento_time; /* Channel24: CC5 byte *20, initially0. */
    uint8_t portamento_key; /* Channel33: ff off,80 armed,0..127 previous note-off. */
    uint8_t portamento_control; /* Channel34: CC84; CC65 initializes80 when arming. */
    uint8_t amplitude_modulation, pitch_modulation; /* Channel2d/2e, initially0. */
    uint8_t nrpn, nrpn_lsb, nrpn_data; /* MODHSYN Channel35..37, initiallyff. */
} RecvxSoundChannel;

typedef struct RecvxSoundModulationDepth {
    int16_t pitch_base_positive, pitch_base_negative; /* Voice24/26. */
    int16_t pitch_positive, pitch_negative; /* Voice20/22 after channel2e. */
    int8_t volume_base_positive, volume_base_negative; /* Voice51/52. */
    int8_t volume_positive, volume_negative; /* Voice4f/50 after channel2d. */
} RecvxSoundModulationDepth;

/* Ordinary3758..38ac: key-follow/12, velocity curve*sample slope/65536,
 * signed field saturation, then channel modulation/128 and saturation again.
 * Built-in curves0..10 and source fallback11..15 supported; custom high
 * nibble requires explicit curve-table binding, never silently substitutes.
 * Uses fixed-width resource records and commits only on success. */
int recvx_sound_modulation_depth(const RecvxSoundProgramView *view, unsigned key,
    unsigned velocity, const RecvxSoundChannel *channel, RecvxSoundModulationDepth *output);

/* Channel portion of MODHSYN5694 only; caller commits with actual note-off
 * voice/list operations. Does not release any voice or accept note-off. */
int recvx_sound_channel_note_off_state(RecvxSoundChannel *channel, unsigned key);

typedef struct RecvxSoundPortamento {
    int32_t offset; /* Voice38; ordinary allocation initializes0. */
    uint16_t step, flags; /* Voice2a and10; preserve unrelated flag bits. */
} RecvxSoundPortamento;

/* Ordinary63d8 gate and4c38 setup, before pending-list36b4 initialization. Caller
 * supplies preexisting voice work; skipped setup preserves it. cadence is
 * explicit module tick duration; NULL is REQUIRED only for active setup.
 * Tick is sampled-voice4974..49e0, before pitch LFO and register update.
 * Neither operation claims scheduler/list/backend acceptance. Atomic failure. */
int recvx_sound_portamento_begin(const RecvxSoundChannel *channel, unsigned key,
    const uint32_t *cadence, RecvxSoundPortamento *work);
int recvx_sound_portamento_tick(RecvxSoundPortamento *work);

typedef struct RecvxSoundVoiceControls {
    uint16_t gain; /* Voice+0x18 halfword, before group/LFO/pan. */
    uint8_t expression_override, pan_override; /* Captured at ordinary note-on. */
    uint8_t expression; /* Voice+0x54; only override 255 follows channel. */
    int8_t pan; /* High-bit pan override follows channel; otherwise byte-64. */
} RecvxSoundVoiceControls;

/* Ordinary note-on initialization only. Does not apply later CC updates to
 * active voices or accept custom F9 commands. Failures preserve output. */
int recvx_sound_voice_controls_begin(const RecvxSoundChannel *channel,
                                     const RecvxSoundProgramNote *note,
                                     RecvxSoundVoiceControls *output);

/* Original MODHSYN channel initialization and C0/B0 controls. Unknown
 * controls are REQUIRED; invalid arguments and all failures are atomic. */
void recvx_sound_channel_init(RecvxSoundChannel *channel);
int recvx_sound_channel_control(RecvxSoundChannel *channel, unsigned status,
                                unsigned data1, unsigned data2);
/* Convenience projection of ordinary note-on Voice+0x18 gain. */
int recvx_sound_channel_gain(const RecvxSoundChannel *channel,
                             const RecvxSoundProgramNote *note, uint16_t *gain);

typedef struct RecvxSoundPan {
    int16_t base; /* Voice+0x1e: before channel pan. */
    uint8_t left, right; /* Voice+0x4c/0x4d factors, 0..128. */
    uint8_t positive; /* Voice+0x53: 0 uses negated SPU volume registers. */
} RecvxSoundPan;

/* MODHSYN 4460..467c stereo voice pan from program/split/sample and note
 * key-follow. channel_pan is the resolved voice/channel override, -63..63.
 * Does not select mono mode, resolve overrides, apply LFOs or write SPU state.
 * Invalid inputs leave output unchanged. */
int recvx_sound_program_pan(const RecvxSoundProgramView *view, unsigned note,
                            int channel_pan, RecvxSoundPan *output);
/* MODHSYN4534 existing-voice projection; preserves stored base and mono
 * polarity. No channel/override or register publication. */
int recvx_sound_voice_pan(const RecvxSoundPan *source, unsigned surround,
                          int pan, unsigned stereo, RecvxSoundPan *output);

/* Mutable projection of a voice already accepted by its owner. The owner must
 * include all three channel lists (including releasing voices), at most the
 * original two cores' 48 voices. This does not allocate or accept playback. */
typedef struct RecvxSoundControlledVoice {
    uint16_t base_gain;
    RecvxSoundVoiceControls controls;
    RecvxSoundPan pan;
    uint8_t surround;
} RecvxSoundControlledVoice;

/* C0/B0 updates to one channel and all supplied voices commit together.
 * Equal converted channel values skip voice writes. CC11 replaces effective
 * expression; CC7 retains it; CC10 uses cached pan.base. Captured overrides
 * remain intact. stereo is 1 for stereo, 0 for mono (both factors128).
 * Caller owns the complete voice binding; NULL is valid only for count0.
 * No DSP writes or fabricated voice-list lifecycle. Failures are atomic. */
int recvx_sound_channel_control_voices(RecvxSoundChannel *channel, unsigned status,
    unsigned data1, unsigned data2, RecvxSoundControlledVoice *voices, size_t count,
    unsigned stereo);

typedef struct RecvxSoundAdsr {
    uint16_t adsr1, adsr2; /* Effective registers after sample key-follow. */
} RecvxSoundAdsr;

typedef struct RecvxSoundPitchBend {
    int32_t offset; /* Voice34, signed split range*bend/8192 toward zero. */
    uint16_t captured_override; /* Voice28; consumed only after acceptance. */
    int16_t effective_bend;
} RecvxSoundPitchBend;
int recvx_sound_pitch_bend(const RecvxSoundProgramView *view, const RecvxSoundChannel *channel,
                           RecvxSoundPitchBend *output);

/* Mutable bend slice of an accepted sampled voice. Owner supplies every
 * voice from all three channel lists (including release), at most48 entries.
 * Ranges come from the voice's split6/8. Captured override is intentionally
 * retained: live E0 ignores it and replaces offset with the channel bend. */
typedef struct RecvxSoundBendVoice {
    uint16_t range_negative, range_positive, captured_override;
    int32_t offset;
} RecvxSoundBendVoice;
/* MODHSYN07f8..08b8: low/high seven-bit MIDI bytes, centered8192. Equal
 * channel values skip voice mutation. Commit channel and all supplied offsets
 * atomically. Explicit count0 means an empty binding, not unknown lists.
 * Does not recompute pitch, touch its cache, write DSP or consume overrides. */
int recvx_sound_channel_pitch_bend(RecvxSoundChannel *channel, unsigned low,
    unsigned high, RecvxSoundBendVoice *voices, size_t count);

typedef struct RecvxSoundPitch {
    uint32_t rate_scale; /* Voice3c, integer rate conversion. */
    uint16_t note, base_note; /* Arguments to original LIBSD note-to-pitch. */
    int16_t fine;
    uint16_t note_pitch, register_pitch;
} RecvxSoundPitch;
/* Ordinary sampled voice scalar stage. Caller explicitly supplies Voice34
 * bend and the combined LFO/portamento/additive offset; no implicit zero.
 * Type1/explicit-instrument, cached-write suppression and forced Voice2c
 * override belong to the owner, not this function. Atomic output. */
int recvx_sound_program_pitch(const RecvxSoundProgramView *view, unsigned key,
    int32_t bend_offset, int32_t modulation_offset, RecvxSoundPitch *output);

typedef struct RecvxSoundPitchInput {
    int32_t bend, additive; /* Voice34 and38; owner binds their lifecycle. */
    int16_t lfo, depth_positive, depth_negative, extra;
    uint16_t forced; /* Voice2c; zero disables, nonzero bypasses final clamp. */
    uint8_t extra_mode; /* Voice57: only value1 adds signed Voiceca. */
    uint8_t instrument_mode; /* Voice59 from runtime context3, not sample-set3. */
} RecvxSoundPitchInput;

typedef struct RecvxSoundPitchUpdate {
    int32_t next_cache; /* Voice30; starts INT32_MAX at ordinary sample init. */
    RecvxSoundPitch pitch;
    uint8_t write_required;
} RecvxSoundPitchUpdate;

/* MODHSYN3ef8..4084 sampled voice: combine signed LFO/additive/bend, skip
 * unchanged offsets, project pitch, then apply forced register/cache value.
 * Input dependencies must be bound by owner; zero is not a missing sentinel.
 * Type1 instruments remain REQUIRED when a write is needed. Atomic output. */
int recvx_sound_pitch_prepare(const RecvxSoundProgramView *view, unsigned key,
    const RecvxSoundPitchInput *input, int32_t cache, RecvxSoundPitchUpdate *output);
/* Callback must accept the register into its real voice state or return a
 * failure without mutation. Missing/rejecting callback preserves cache.
 * No-change skips the callback, including when unbound. Does not tick a voice. */
typedef int (*RecvxSoundPitchWrite)(void *context, const RecvxSoundPitch *pitch);
int recvx_sound_pitch_update(const RecvxSoundProgramView *view, unsigned key,
    const RecvxSoundPitchInput *input, int32_t *cache,
    RecvxSoundPitchWrite write, void *context);

/* MODHSYN3594/3638: signed slope*(key-center)/12, per-field saturation.
 * Reads fixed sample bytes18..31. Does not evaluate the hardware envelope.
 * Invalid arguments preserve output. */
int recvx_sound_program_adsr(const RecvxSoundProgramView *view, unsigned key,
                             RecvxSoundAdsr *output);

typedef struct RecvxSoundNoteStart {
    RecvxSoundProgramNote selection;
    RecvxSoundVoiceControls controls;
    RecvxSoundPan pan;
    RecvxSoundAdsr adsr;
    RecvxSoundPitchBend pitch_bend;
    RecvxSoundModulationDepth modulation;
    uint8_t key;
} RecvxSoundNoteStart;

/* Accept one ordinary single-sample voice, capturing expression/pan/pitch.
 * Callback must leave its state
 * unchanged on non-OK results. OK means a voice was actually accepted, not
 * just inspected. Unselected notes call no backend and consume no overrides.
 * Accepted notes reset channel expression/pan to255 and pitch to65535.
 * A missing backend is REQUIRED for selected notes. Failure preserves channel.
 * Program view is borrowed for the call; backend must own any retained data. */
typedef int (*RecvxSoundNoteAccept)(void *context, const RecvxSoundProgramView *view,
                                   const RecvxSoundNoteStart *note);
int recvx_sound_note_start(RecvxSoundChannel *channel, const RecvxSoundProgramView *view,
                           unsigned key, unsigned velocity,
                           RecvxSoundNoteAccept accept, void *context);

/* Explicit host inputs to MODHSYN40f0; callers own their lifecycle. No implicit
 * zero modulation or full group volume when a binding is missing. */
typedef struct RecvxSoundVoiceVolumeInput {
    uint16_t gain, group;
    int16_t additive, lfo;
    int8_t depth_positive, depth_negative;
} RecvxSoundVoiceVolumeInput;

typedef struct RecvxSoundVoiceVolume {
    uint16_t left, right; /* Cached magnitudes, 0..0x3fff. */
    uint16_t register_left, register_right; /* Fixed SPU volume encoding. */
} RecvxSoundVoiceVolume;

/* Complete scalar volume stage: signed low32 products, toward-zero divisions,
 * LFO, pan, magnitude clamp and phase encoding. No SPU writes, cached-write
 * suppression, mixing, envelope or modulation scheduling. Atomic output. */
int recvx_sound_voice_volume(const RecvxSoundVoiceVolumeInput *input,
                             const RecvxSoundPan *pan, RecvxSoundVoiceVolume *output);
/* Checked sparse/out-of-range MODHSYN binding; 1 only for a valid authored
 * null program. Malformed/unsupported envelopes return 0, retaining the
 * caller's original parser rejection. No resource/voice is allocated. */
int recvx_sound_program_authored_empty(const unsigned char *data, size_t size, unsigned program);
#ifdef __cplusplus
}
#endif
#endif
