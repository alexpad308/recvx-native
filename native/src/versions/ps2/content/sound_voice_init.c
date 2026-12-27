#include "versions/ps2/content/sound_voice_init.h"
#include <limits.h>

int recvx_sound_voice_stage(const RecvxSoundChannel *channel, unsigned key,
    unsigned velocity, unsigned instrument_mode, const uint32_t *cadence,
    RecvxSoundPendingVoice *voice)
{
    if (!channel || !voice || key > 127 || !velocity || velocity > 127 || instrument_mode > 255)
        return RECVX_SOUND_PROGRAM_INVALID;
    if (voice->pending || voice->work.bound || instrument_mode)
        return RECVX_SOUND_PROGRAM_REQUIRED;
    RecvxSoundPendingVoice next = *voice;
    next.work.key = (uint8_t)key;
    next.work.portamento.flags = 0x0208;
    next.work.portamento.offset = 0;
    next.work.pitch_input.forced = 0;
    next.work.pitch_input.extra_mode = 0;
    next.work.pitch_input.instrument_mode = (uint8_t)instrument_mode;
    next.pitch_override = channel->pitch_override;
    next.expression_override = channel->expression_override;
    next.pan_override = channel->pan_override;
    next.velocity = (uint8_t)velocity;
    int result = recvx_sound_portamento_begin(channel, key, cadence, &next.work.portamento);
    if (result) return result;
    next.pending = 1;
    *voice = next;
    return RECVX_SOUND_PROGRAM_OK;
}

int recvx_sound_voice_initial_prepare(const RecvxSoundProgramView *view,
    const RecvxSoundChannel *channel, const RecvxSoundPendingVoice *voice,
    const uint16_t *observed_envelope, const uint16_t *group,
    const uint32_t *cadence, const uint32_t *rng, RecvxSoundVoiceInitial *output)
{
    if (!view || !channel || !voice || !output || voice->pending != 1 ||
        voice->work.bound || voice->work.key > 127 || !voice->velocity || voice->velocity > 127)
        return RECVX_SOUND_PROGRAM_INVALID;
    if (!observed_envelope) return RECVX_SOUND_PROGRAM_REQUIRED;
    if (*observed_envelope >= 1000) return RECVX_SOUND_VOICE_WAIT;
    if (!group || !view->wave_size || voice->work.pitch_input.extra_mode ||
        voice->work.pitch_input.instrument_mode) return RECVX_SOUND_PROGRAM_REQUIRED;
    if (!view->rate) return RECVX_SOUND_PROGRAM_INVALID;
    RecvxSoundVoiceInitial next = {0};
    next.work = voice->work;
    next.next_rng = rng ? *rng : 0;
    next.rng_bound = rng != 0;
    uint32_t *random = rng ? &next.next_rng : 0;
    for (unsigned amplitude = 0; amplitude < 2; ++amplitude) {
        const unsigned wave = view->program[14 + amplitude];
        const unsigned flags = view->sample[40] & (amplitude ? 0x70u : 7u);
        if (flags && wave && (wave < 7 || (wave & 128u)) && !cadence)
            return RECVX_SOUND_PROGRAM_REQUIRED;
    }
    const uint32_t step = cadence ? *cadence : 0;
    int result = recvx_sound_lfo_begin(view, 0, step, random, &next.work.pitch_lfo);
    if (result) return result;
    result = recvx_sound_lfo_begin(view, 1, step, random, &next.work.volume_lfo);
    if (result) return result;
    RecvxSoundChannel current = *channel;
    current.pitch_override = voice->pitch_override;
    current.expression_override = voice->expression_override;
    current.pan_override = voice->pan_override;
    next.note.key = voice->work.key;
    result = recvx_sound_modulation_depth(view, next.note.key, voice->velocity, &current, &next.note.modulation);
    if (result) return result;
    result = recvx_sound_program_note(view, next.note.key, voice->velocity, &next.note.selection);
    if (result) return result;
    if (!next.note.selection.selected) return RECVX_SOUND_PROGRAM_INVALID;
    result = recvx_sound_voice_controls_begin(&current, &next.note.selection, &next.note.controls);
    if (result) return result;
    result = recvx_sound_program_pan(view, next.note.key, next.note.controls.pan, &next.note.pan);
    if (result) return result;
    next.work.pan = next.note.pan;
    next.work.volume_input.gain = next.note.controls.gain;
    next.work.volume_input.group = *group;
    next.work.volume_input.lfo = next.work.volume_lfo.output;
    next.work.volume_input.depth_positive = next.note.modulation.volume_positive;
    next.work.volume_input.depth_negative = next.note.modulation.volume_negative;
    /* VoiceDE is read unconditionally by40f0; ordinary allocation does not
     * invoke the a07c extra-volume reset. Preserve it from the reused payload. */
    result = recvx_sound_voice_volume(&next.work.volume_input, &next.work.pan, &next.volume);
    if (result) return result;
    next.work.left_cache = next.volume.left;
    next.work.right_cache = next.volume.right;
    result = recvx_sound_pitch_bend(view, &current, &next.note.pitch_bend);
    if (result) return result;
    next.work.pitch_input.bend = next.note.pitch_bend.offset;
    next.work.pitch_input.additive = next.work.portamento.offset;
    next.work.pitch_input.lfo = next.work.pitch_lfo.output;
    next.work.pitch_input.depth_positive = next.note.modulation.pitch_positive;
    next.work.pitch_input.depth_negative = next.note.modulation.pitch_negative;
    RecvxSoundPitchUpdate pitch = {0};
    result = recvx_sound_pitch_prepare(view, next.note.key, &next.work.pitch_input, INT32_MAX, &pitch);
    if (result) return result;
    next.pitch = pitch.pitch;
    next.work.pitch_cache = pitch.next_cache;
    result = recvx_sound_program_adsr(view, next.note.key, &next.note.adsr);
    if (result) return result;
    *output = next;
    return RECVX_SOUND_PROGRAM_OK;
}
