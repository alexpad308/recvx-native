#ifndef RECVX_SOUND_VOICE_INIT_H
#define RECVX_SOUND_VOICE_INIT_H
#include "versions/ps2/content/sound_voice_tick.h"
#ifdef __cplusplus
extern "C" {
#endif

/* Ordinary allocation slice; resource identity and list/slot ownership belong
 * to the caller. Reuse preserves fields not reset by62f0..6418, especially
 * VoiceDE volume additive, LFO work and the skipped portamento step. */
typedef struct RecvxSoundPendingVoice {
    RecvxSoundVoiceTick work;
    uint16_t pitch_override;
    uint8_t expression_override, pan_override, velocity, pending;
} RecvxSoundPendingVoice;

int recvx_sound_voice_stage(const RecvxSoundChannel *channel, unsigned key,
    unsigned velocity, unsigned instrument_mode, const uint32_t *cadence,
    RecvxSoundPendingVoice *voice);

enum { RECVX_SOUND_VOICE_WAIT = 3 }; /* Observed envelope >=1000; not REQUIRED. */
typedef struct RecvxSoundVoiceInitial {
    RecvxSoundVoiceTick work; /* bound remains0: preparation does not accept. */
    RecvxSoundNoteStart note;
    RecvxSoundVoiceVolume volume;
    RecvxSoundPitch pitch;
    uint32_t next_rng;
    uint8_t rng_bound;
} RecvxSoundVoiceInitial;

/* Scalar portion of deferred36b4, gated by32c4's observed envelope<1000.
 * Missing envelope/group is REQUIRED, never an assumed ready/full-volume state.
 * Uses CURRENT channel controls but ALLOCATION-captured one-shot overrides.
 * Initializes pitch then amplitude LFO; projects volume before pitch and ADSR.
 * Glide was set before enqueue, and is NOT ticked before initial pitch.
 * Pure transaction preparation: preserves voice/channel/RNG, replaces output
 * only on OK. Owner must accept registers/resource/routing/key-on/list changes
 * together before installing work and next_rng; this API accepts no playback.
 * Stereo ordinary sampled voices only; modes/no-wave/custom curves REQUIRED. */
int recvx_sound_voice_initial_prepare(const RecvxSoundProgramView *view,
    const RecvxSoundChannel *channel, const RecvxSoundPendingVoice *voice,
    const uint16_t *observed_envelope, const uint16_t *group,
    const uint32_t *cadence, const uint32_t *rng, RecvxSoundVoiceInitial *output);
#ifdef __cplusplus
}
#endif
#endif
