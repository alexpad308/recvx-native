#include "versions/ps2/content/sound_voice_tick.h"

int recvx_sound_voice_tick(const RecvxSoundProgramView *view, RecvxSoundVoiceTick *work,
    const uint16_t *group, uint32_t *rng, RecvxSoundVoiceWriteBatch write, void *context)
{
    if (!view || !work || work->bound != 1 || work->key > 127 || !view->rate)
        return RECVX_SOUND_PROGRAM_INVALID;
    if (!group || !write || work->pitch_input.extra_mode || work->pitch_input.instrument_mode)
        return RECVX_SOUND_PROGRAM_REQUIRED;
    RecvxSoundVoiceTick next = *work;
    uint32_t random = rng ? *rng : 0;
    uint32_t *random_binding = rng ? &random : 0;
    int result = recvx_sound_portamento_tick(&next.portamento);
    if (result) return result;
    result = recvx_sound_lfo_tick(&next.pitch_lfo, random_binding);
    if (result) return result;
    next.pitch_input.additive = next.portamento.offset;
    next.pitch_input.lfo = next.pitch_lfo.output;
    RecvxSoundPitchUpdate pitch = {0};
    result = recvx_sound_pitch_prepare(view, next.key, &next.pitch_input, next.pitch_cache, &pitch);
    if (result) return result;
    result = recvx_sound_lfo_tick(&next.volume_lfo, random_binding);
    if (result) return result;
    next.volume_input.group = *group;
    next.volume_input.lfo = next.volume_lfo.output;
    RecvxSoundVoiceWrites writes = {0};
    result = recvx_sound_voice_volume(&next.volume_input, &next.pan, &writes.volume);
    if (result) return result;
    writes.pitch = pitch.pitch;
    writes.pitch_write = pitch.write_required;
    writes.volume_write = writes.volume.left != next.left_cache || writes.volume.right != next.right_cache;
    if (writes.pitch_write || writes.volume_write) {
        result = write(context, &writes);
        if (result) return result == RECVX_SOUND_PROGRAM_INVALID ? result : RECVX_SOUND_PROGRAM_REQUIRED;
    }
    next.pitch_cache = pitch.next_cache;
    next.left_cache = writes.volume.left;
    next.right_cache = writes.volume.right;
    *work = next;
    if (rng) *rng = random;
    return RECVX_SOUND_PROGRAM_OK;
}
