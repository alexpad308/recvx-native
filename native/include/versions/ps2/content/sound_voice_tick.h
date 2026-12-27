#ifndef RECVX_SOUND_VOICE_TICK_H
#define RECVX_SOUND_VOICE_TICK_H
#include "versions/ps2/content/sound_lfo.h"
#ifdef __cplusplus
extern "C" {
#endif

/* Mutable ordinary sampled voice slice. Owner binds resource identity, key,
 * controls, complete lifecycle and cadence; this is not allocation or ADSR. */
typedef struct RecvxSoundVoiceTick {
    RecvxSoundPortamento portamento;
    RecvxSoundLfo pitch_lfo, volume_lfo;
    RecvxSoundPitchInput pitch_input;
    RecvxSoundVoiceVolumeInput volume_input;
    RecvxSoundPan pan;
    int32_t pitch_cache;
    uint16_t left_cache, right_cache;
    uint8_t key, bound;
} RecvxSoundVoiceTick;

typedef struct RecvxSoundVoiceWrites {
    RecvxSoundPitch pitch;
    RecvxSoundVoiceVolume volume;
    uint8_t pitch_write, volume_write;
} RecvxSoundVoiceWrites;

/* Accept the entire register batch atomically; on error backend must remain
 * unchanged. Called after all computations succeed, pitch before volume.
 * Missing sink is REQUIRED even on a no-write tick: no live voice binding.
 * RNG may be NULL if neither LFO requires randomness at this step.
 * group is an explicit current owner binding, not an assumed full volume.
 * On failure preserve work and RNG. Mode57/59 other than ordinary0 are REQUIRED.
 * Order: glide -> pitch LFO -> pitch -> volume LFO -> volume. Volume cache
 * compares magnitudes only, matching source even when polarity changed.
 * Does not read ENDX/envelope, retire voices, advance PCM or infer wall time. */
typedef int (*RecvxSoundVoiceWriteBatch)(void *context, const RecvxSoundVoiceWrites *writes);
int recvx_sound_voice_tick(const RecvxSoundProgramView *view, RecvxSoundVoiceTick *work,
    const uint16_t *group, uint32_t *rng, RecvxSoundVoiceWriteBatch write, void *context);
#ifdef __cplusplus
}
#endif
#endif
