#ifndef RECVX_SOUND_LFO_H
#define RECVX_SOUND_LFO_H
#include "versions/ps2/content/sound_program.h"
#ifdef __cplusplus
extern "C" {
#endif

/* Host representation of MODHSYN's 40-byte LFO work. No disk/function pointer.
 * Modes0..6: disabled, delay, fade-in, full, release-delay, fade-out, stopped.
 * Tick cadence belongs to the owner; this is not a per-audio-sample oscillator. */
typedef struct RecvxSoundLfo {
    uint32_t gain, fade_step, phase, phase_step;
    uint16_t delay, remaining;
    int16_t output;
    uint8_t mode, release_enabled, waveform, bound;
} RecvxSoundLfo;

/* MODHSYN30..7c conversion of its initialization interval (microseconds) to
 * a9e0, used by LFO/glide initialization. Preserve the source uint32 shift
 * before unsigned multiplication, including wrap. This configures a step;
 * it neither measures elapsed time nor invokes a synth tick. TSNDDRV supplies
 * 4167 at397c/3980 (result1066), independently of its hardware timer counter. */
uint32_t recvx_sound_synth_step(uint32_t interval_us);

/* Ordinary8b64 parameters: sample40 low bits for pitch, high bits for amp;
 * delay/fade in sample32/34 or36/38; program wave14/15, phase16/17,
 * random amount18/19, cycle20/22. step is original module fixed-point tick
 * duration. Nonzero modes require explicit RNG state, even random amount0.
 * Disabled setup preserves unused work fields and RNG, matching source.
 * Custom/table waves are REQUIRED; zero active cadence/cycle is INVALID.
 * Both output work and RNG commit only on success. */
int recvx_sound_lfo_begin(const RecvxSoundProgramView *view, unsigned amplitude,
    uint32_t step, uint32_t *rng, RecvxSoundLfo *work);
int recvx_sound_lfo_tick(RecvxSoundLfo *work, uint32_t *rng);
int recvx_sound_lfo_release(RecvxSoundLfo *work);
#ifdef __cplusplus
}
#endif
#endif
