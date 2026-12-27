#include "versions/ps2/content/sound_voice_owner.h"
#include <string.h>

static int normalize(int result)
{
    return result == RECVX_SOUND_PROGRAM_INVALID ? result : RECVX_SOUND_PROGRAM_REQUIRED;
}
static void push(RecvxSoundVoiceList *list, unsigned slot)
{
    memmove(list->slots + 1, list->slots, list->count);
    list->slots[0] = (uint8_t)slot;
    ++list->count;
}
static void remove_slot(RecvxSoundVoiceList *list, unsigned slot)
{
    for (unsigned i = 0; i < list->count; ++i) {
        if (list->slots[i] != slot) continue;
        --list->count;
        memmove(list->slots + i, list->slots + i + 1, list->count - i);
        return;
    }
}
static RecvxSoundVoiceList *channel_list(RecvxSoundVoiceOwner *owner, unsigned lane)
{
    return lane == 0 ? &owner->channel_order : lane == 1 ? &owner->sustained_order : &owner->release_order;
}
static int return_voice(RecvxSoundVoiceOwner *owner, unsigned id)
{
    RecvxSoundOwnedVoice *v = owner->slots + id;
    remove_slot(v->state == 1 ? owner->pending + id / 24 : owner->active + id / 24, id);
    remove_slot(channel_list(owner, v->channel_list), id);
    int result = recvx_sound_voice_pool_return(&owner->pool, id);
    if (result) return result;
    v->voice.work.portamento.flags = 0;
    v->voice.work.pitch_input.extra_mode = 255;
    v->note_id = 255; v->voice.pending = v->voice.work.bound = v->state = 0;
    return RECVX_SOUND_PROGRAM_OK;
}
int recvx_sound_voice_owner_init(RecvxSoundVoiceOwner *owner)
{
    if (!owner) return RECVX_SOUND_PROGRAM_INVALID;
    /* New host owner only: initial backing storage is BSS-equivalent. Never
     * call for live reservations; recycling does not memset the payload. */
    memset(owner, 0, sizeof(*owner));
    owner->retirement_enabled = 1; /* MODHSYN01c4/01d4. */
    return recvx_sound_voice_pool_init(&owner->pool);
}
int recvx_sound_voice_owner_valid(const RecvxSoundVoiceOwner *owner)
{
    if (!owner || owner->retirement_enabled > 1 || !recvx_sound_voice_pool_valid(&owner->pool) || owner->channel_order.count > 48 ||
        owner->sustained_order.count > 48 || owner->release_order.count > 48 ||
        (owner->key_off[0] | owner->key_off[1]) & 0xff000000u) return 0;
    uint64_t cores = 0, channels = 0;
    for (unsigned core = 0; core < 2; ++core) {
        for (unsigned state = 1; state <= 2; ++state) {
            const RecvxSoundVoiceList *list = state == 1 ? owner->pending + core : owner->active + core;
            if (list->count > 24) return 0;
            for (unsigned i = 0; i < list->count; ++i) {
                const unsigned id = list->slots[i];
                if (id >= 48 || id / 24 != core || owner->slots[id].state != state ||
                    (cores & (UINT64_C(1) << id))) return 0;
                cores |= UINT64_C(1) << id;
            }
        }
    }
    const RecvxSoundVoiceList *lists[3] = {&owner->channel_order, &owner->sustained_order, &owner->release_order};
    for (unsigned lane = 0; lane < 3; ++lane) {
        for (unsigned i = 0; i < lists[lane]->count; ++i) {
            const unsigned id = lists[lane]->slots[i];
            if (id >= 48 || owner->slots[id].channel_list != lane || (channels & (UINT64_C(1) << id))) return 0;
            channels |= UINT64_C(1) << id;
        }
    }
    const uint64_t occupied = owner->pool.occupied[0] | (uint64_t)owner->pool.occupied[1] << 24;
    if (channels != occupied || cores != occupied) return 0;
    for (unsigned id = 0; id < 48; ++id) {
        const RecvxSoundOwnedVoice *v = owner->slots + id;
        if (v->state > 2 || ((occupied >> id) & 1u) != (v->state != 0)) return 0;
        if (!v->state) {
            if (v->voice.pending || v->voice.work.bound) return 0;
            continue;
        }
        if (v->voice.work.key > 127 || !v->voice.velocity || v->voice.velocity > 127 ||
            v->voice.work.pitch_input.extra_mode || v->voice.work.pitch_input.instrument_mode) return 0;
        const unsigned flags = v->voice.work.portamento.flags & 0x300u;
        if (v->channel_list > 2 || (v->channel_list == 0 && flags != 0x200) ||
            (v->channel_list == 1 && flags != 0x100) ||
            (v->channel_list == 2 && (flags || v->state != 2))) return 0;
        if (v->voice.pending != (v->state == 1) || v->voice.work.bound != (v->state == 2) ||
            !!(v->voice.work.portamento.flags & 8u) != (v->state == 1)) return 0;
    }
    return 1;
}
static int staged_slot(void *context, unsigned slot)
{
    (void)context; (void)slot;
    return RECVX_SOUND_PROGRAM_OK; /* Only mutates a local staged pool. */
}
int recvx_sound_voice_owner_enqueue(RecvxSoundVoiceOwner *owner,
    uint32_t channel_id, RecvxSoundChannel *channel, uint64_t resource_id,
    const RecvxSoundProgramView *view, unsigned key, unsigned velocity,
    uint32_t note_id, const uint32_t *cadence,
    RecvxSoundVoiceReserve reserve, void *context, unsigned *slot)
{
    if (!recvx_sound_voice_owner_valid(owner) || !channel || !view || !slot ||
        key > 127 || !velocity || velocity > 127) return RECVX_SOUND_PROGRAM_INVALID;
    if (channel->program == 255) return RECVX_SOUND_PROGRAM_REQUIRED;
    if (channel->program != view->program_index || !view->rate || !view->wave_size)
        return RECVX_SOUND_PROGRAM_INVALID;
    RecvxSoundProgramNote selection = {0};
    int result = recvx_sound_program_note(view, key, velocity, &selection);
    if (result || !selection.selected) return result;
    unsigned id;
    result = recvx_sound_voice_pool_peek(&owner->pool, view->spu_attributes, &id);
    if (result) return result;
    if (!reserve) return RECVX_SOUND_PROGRAM_REQUIRED;
    RecvxSoundVoiceOwner next = *owner;
    RecvxSoundOwnedVoice *v = next.slots + id;
    result = recvx_sound_voice_stage(channel, key, velocity, 0, cadence, &v->voice);
    if (result) return result;
    v->view = *view; v->resource_id = resource_id; v->channel_id = channel_id; v->note_id = note_id;
    v->state = 1; v->channel_list = 0; v->observed_envelope = 0;
    result = recvx_sound_voice_pool_acquire(&next.pool, view->spu_attributes, staged_slot, 0, &id);
    if (result) return result;
    push(next.pending + id / 24, id);
    push(&next.channel_order, id);
    result = reserve(context, id, resource_id, view);
    if (result) return normalize(result);
    *owner = next;
    channel->expression_override = channel->pan_override = 255;
    channel->pitch_override = 65535;
    *slot = id;
    return RECVX_SOUND_PROGRAM_OK;
}
int recvx_sound_voice_owner_activate(RecvxSoundVoiceOwner *owner,
    const uint32_t *cadence, uint32_t *rng, RecvxSoundVoiceObserve observe,
    RecvxSoundVoiceActivate activate, void *context)
{
    if (!recvx_sound_voice_owner_valid(owner)) return RECVX_SOUND_PROGRAM_INVALID;
    if (owner->key_off[0] || owner->key_off[1]) return RECVX_SOUND_PROGRAM_REQUIRED;
    if (!owner->pending[0].count && !owner->pending[1].count) return RECVX_SOUND_PROGRAM_OK;
    if (!observe || !activate) return RECVX_SOUND_PROGRAM_REQUIRED;
    RecvxSoundVoiceOwner next = *owner;
    RecvxSoundVoiceActivationBatch batch = {0};
    uint32_t random = rng ? *rng : 0;
    for (unsigned core = 0; core < 2; ++core) {
        const RecvxSoundVoiceList *list = owner->pending + core;
        for (unsigned i = list->count; i > 0; --i) {
            const unsigned id = list->slots[i - 1];
            RecvxSoundOwnedVoice *v = next.slots + id;
            RecvxSoundVoiceObservation observation = {0};
            int result = observe(context, id, v->channel_id, &observation);
            if (result) return normalize(result);
            RecvxSoundVoiceActivation *entry = batch.voices + batch.count;
            result = recvx_sound_voice_initial_prepare(&v->view, &observation.channel, &v->voice,
                &observation.envelope, &observation.group, cadence, rng ? &random : 0, &entry->initial);
            if (result == RECVX_SOUND_VOICE_WAIT) continue;
            if (result) return result;
            entry->slot = id; entry->resource_id = v->resource_id; entry->view = v->view;
            ++batch.count;
            batch.key_on[core] |= 1u << (id % 24);
            v->voice.work = entry->initial.work;
            v->voice.work.portamento.flags &= 0xfff7u;
            if (!(v->view.loop & 1u)) v->voice.work.portamento.flags |= 1u;
            v->voice.work.bound = 1; v->voice.pending = 0;
            v->initialized_note = entry->initial.note;
            v->surround = v->view.program[12] & 1u;
            v->state = 2; v->endx_guard = 3;
            if (rng) random = entry->initial.next_rng;
            remove_slot(next.pending + core, id);
            push(next.active + core, id);
        }
    }
    if (!batch.count) return RECVX_SOUND_VOICE_WAIT;
    const int result = activate(context, &batch);
    if (result) return normalize(result);
    *owner = next;
    if (rng) *rng = random;
    return RECVX_SOUND_PROGRAM_OK;
}
int recvx_sound_voice_owner_cancel_pending(RecvxSoundVoiceOwner *owner,
    uint32_t channel_id, RecvxSoundChannel *channel, unsigned key,
    uint32_t note_id, const uint8_t *sustain,
    RecvxSoundVoiceCancel cancel, void *context)
{
    if (!recvx_sound_voice_owner_valid(owner) || !channel || key > 127)
        return RECVX_SOUND_PROGRAM_INVALID;
    if (!sustain) return RECVX_SOUND_PROGRAM_REQUIRED;
    uint8_t ids[48]; unsigned count = 0;
    for (unsigned i = owner->channel_order.count; i > 0; --i) {
        const unsigned id = owner->channel_order.slots[i - 1];
        const RecvxSoundOwnedVoice *v = owner->slots + id;
        if (v->channel_id != channel_id || v->voice.work.key != key ||
            (note_id != 255 && v->note_id != note_id)) continue;
        if (*sustain || v->state != 1) return RECVX_SOUND_PROGRAM_REQUIRED;
        ids[count++] = (uint8_t)id;
    }
    if (count && !cancel) return RECVX_SOUND_PROGRAM_REQUIRED;
    RecvxSoundChannel next_channel = *channel;
    int result = recvx_sound_channel_note_off_state(&next_channel, key);
    if (result) return result;
    RecvxSoundVoiceOwner next = *owner;
    for (unsigned i = 0; i < count; ++i) {
        const unsigned id = ids[i];
        result = return_voice(&next, id);
        if (result) return result;
    }
    if (count) {
        result = cancel(context, ids, count);
        if (result) return normalize(result);
    }
    *owner = next;
    *channel = next_channel;
    return RECVX_SOUND_PROGRAM_OK;
}

static int release_voice(RecvxSoundVoiceOwner *owner, unsigned id,
    uint8_t cancelled[48], unsigned *count)
{
    RecvxSoundOwnedVoice *v = owner->slots + id;
    if (v->state == 1) {
        cancelled[(*count)++] = (uint8_t)id;
        return return_voice(owner, id);
    }
    int result = recvx_sound_lfo_release(&v->voice.work.pitch_lfo);
    if (result) return result;
    result = recvx_sound_lfo_release(&v->voice.work.volume_lfo);
    if (result) return result;
    remove_slot(channel_list(owner, v->channel_list), id);
    v->voice.work.portamento.flags &= 0xfcffu;
    v->channel_list = 2;
    push(&owner->release_order, id);
    owner->key_off[id / 24] |= 1u << (id % 24);
    return RECVX_SOUND_PROGRAM_OK;
}
static int cancel_batch(RecvxSoundVoiceCancel cancel, void *context,
    const uint8_t ids[48], unsigned count)
{
    if (!count) return RECVX_SOUND_PROGRAM_OK;
    if (!cancel) return RECVX_SOUND_PROGRAM_REQUIRED;
    const int result = cancel(context, ids, count);
    return result ? normalize(result) : RECVX_SOUND_PROGRAM_OK;
}
int recvx_sound_voice_owner_note_off(RecvxSoundVoiceOwner *owner,
    uint32_t channel_id, RecvxSoundChannel *channel, unsigned key,
    uint32_t note_id, const uint8_t *sustain, RecvxSoundVoiceCancel cancel, void *context)
{
    if (!recvx_sound_voice_owner_valid(owner) || !channel || key > 127)
        return RECVX_SOUND_PROGRAM_INVALID;
    if (!sustain) return RECVX_SOUND_PROGRAM_REQUIRED;
    RecvxSoundVoiceOwner next = *owner;
    RecvxSoundChannel next_channel = *channel;
    int result = recvx_sound_channel_note_off_state(&next_channel, key);
    if (result) return result;
    uint8_t cancelled[48]; unsigned count = 0;
    for (unsigned i = owner->channel_order.count; i > 0; --i) {
        const unsigned id = owner->channel_order.slots[i - 1];
        RecvxSoundOwnedVoice *v = next.slots + id;
        if (v->channel_id != channel_id || v->voice.work.key != key ||
            (note_id != 255 && note_id != v->note_id)) continue;
        if (*sustain) {
            remove_slot(&next.channel_order, id);
            v->voice.work.portamento.flags = (uint16_t)((v->voice.work.portamento.flags & 0xfcffu) | 0x100u);
            v->channel_list = 1;
            push(&next.sustained_order, id);
        } else {
            result = release_voice(&next, id, cancelled, &count);
            if (result) return result;
        }
    }
    result = cancel_batch(cancel, context, cancelled, count);
    if (result) return result;
    *owner = next; *channel = next_channel;
    return RECVX_SOUND_PROGRAM_OK;
}
int recvx_sound_extended_note_decode(const uint8_t *bytes, size_t length,
    RecvxSoundExtendedNote *output)
{
    if (!bytes || !output || length != 7) return RECVX_SOUND_PROGRAM_INVALID;
    if (bytes[0] != 0xfd || bytes[1] != 0x10) return RECVX_SOUND_PROGRAM_REQUIRED;
    const RecvxSoundExtendedNote next = {
        (uint8_t)(bytes[2] & 15u), (uint8_t)(bytes[3] & 127u), bytes[4], bytes[5]};
    *output = next;
    return RECVX_SOUND_PROGRAM_OK;
}
int recvx_sound_voice_owner_extended_note(RecvxSoundVoiceOwner *owner,
    uint32_t channel_id, RecvxSoundChannel *channel, const uint8_t *bytes, size_t length,
    uint64_t resource_id, const RecvxSoundProgramView *view, const uint32_t *cadence,
    const uint8_t *sustain, RecvxSoundVoiceReserve reserve, RecvxSoundVoiceCancel cancel,
    void *context, unsigned *slot)
{
    RecvxSoundExtendedNote note;
    int result = recvx_sound_extended_note_decode(bytes, length, &note);
    if (result) return result;
    if (!recvx_sound_voice_owner_valid(owner) || !channel || (channel_id & 15u) != note.channel)
        return RECVX_SOUND_PROGRAM_INVALID;
    if (!note.velocity)
        return recvx_sound_voice_owner_note_off(owner, channel_id, channel, note.key,
            note.note_id, sustain, cancel, context);
    if (note.velocity > 127) return RECVX_SOUND_PROGRAM_REQUIRED;
    return recvx_sound_voice_owner_enqueue(owner, channel_id, channel, resource_id, view,
        note.key, note.velocity, note.note_id, cadence, reserve, context, slot);
}
int recvx_sound_voice_owner_sustain(RecvxSoundVoiceOwner *owner,
    uint32_t channel_id, uint8_t *sustain, unsigned value,
    RecvxSoundVoiceCancel cancel, void *context)
{
    if (!recvx_sound_voice_owner_valid(owner) || !sustain || value > 255)
        return RECVX_SOUND_PROGRAM_INVALID;
    if (value || !*sustain) { *sustain = (uint8_t)value; return RECVX_SOUND_PROGRAM_OK; }
    RecvxSoundVoiceOwner next = *owner;
    uint8_t cancelled[48]; unsigned count = 0;
    for (unsigned i = 0; i < owner->sustained_order.count; ++i) {
        const unsigned id = owner->sustained_order.slots[i];
        if (next.slots[id].channel_id != channel_id) continue;
        const int result = release_voice(&next, id, cancelled, &count);
        if (result) return result;
    }
    const int result = cancel_batch(cancel, context, cancelled, count);
    if (result) return result;
    *owner = next; *sustain = 0;
    return RECVX_SOUND_PROGRAM_OK;
}
int recvx_sound_voice_owner_flush_key_off(RecvxSoundVoiceOwner *owner,
    RecvxSoundVoiceKeyOff write, void *context)
{
    if (!recvx_sound_voice_owner_valid(owner)) return RECVX_SOUND_PROGRAM_INVALID;
    if (!owner->key_off[0] && !owner->key_off[1]) return RECVX_SOUND_PROGRAM_OK;
    if (!write) return RECVX_SOUND_PROGRAM_REQUIRED;
    const uint32_t masks[2] = {owner->key_off[0], owner->key_off[1]};
    const int result = write(context, masks);
    if (result) return normalize(result);
    owner->key_off[0] = owner->key_off[1] = 0;
    return RECVX_SOUND_PROGRAM_OK;
}

int recvx_sound_voice_owner_all_notes_off(RecvxSoundVoiceOwner *owner,
    uint32_t channel_id, RecvxSoundVoiceCancel cancel, void *context)
{
    if (!recvx_sound_voice_owner_valid(owner)) return RECVX_SOUND_PROGRAM_INVALID;
    RecvxSoundVoiceOwner next = *owner;
    uint8_t cancelled[48]; unsigned count = 0;
    for (unsigned lane = 0; lane < 2; ++lane) {
        const RecvxSoundVoiceList *list = lane ? &owner->sustained_order : &owner->channel_order;
        for (unsigned i = list->count; i > 0; --i) {
            const unsigned id = list->slots[i - 1];
            RecvxSoundOwnedVoice *voice = next.slots + id;
            if (voice->channel_id != channel_id) continue;
            if (voice->state == 1) {
                cancelled[count++] = (uint8_t)id;
                const int result = return_voice(&next, id);
                if (result) return result;
            } else {
                // Source5b34..5b6c has no calls to LFO release (8ea8).
                remove_slot(channel_list(&next, lane), id);
                voice->voice.work.portamento.flags &= 0xfcffu;
                voice->channel_list = 2;
                push(&next.release_order, id);
                next.key_off[id / 24] |= 1u << (id % 24);
            }
        }
    }
    const int result = cancel_batch(cancel, context, cancelled, count);
    if (result) return result;
    *owner = next;
    return RECVX_SOUND_PROGRAM_OK;
}
int recvx_sound_voice_retirement(uint16_t flags, uint8_t guard,
    uint16_t envelope, unsigned endx, RecvxSoundVoiceRetirement *output)
{
    if (!output || endx > 1) return RECVX_SOUND_PROGRAM_INVALID;
    RecvxSoundVoiceRetirement next = {envelope, guard, 0};
    if (flags & 0x300u) {
        if (guard) {
            next.guard = endx ? (uint8_t)(guard - 1) : 0;
            next.envelope = 0x7fff;
        } else next.retire = endx && !envelope;
    } else next.retire = envelope == 0;
    *output = next;
    return RECVX_SOUND_PROGRAM_OK;
}
int recvx_sound_voice_owner_reap(RecvxSoundVoiceOwner *owner,
    const RecvxSoundVoiceEndObservation *observation,
    RecvxSoundVoiceCancel retire, void *context)
{
    if (!recvx_sound_voice_owner_valid(owner)) return RECVX_SOUND_PROGRAM_INVALID;
    if (!owner->active[0].count && !owner->active[1].count) return RECVX_SOUND_PROGRAM_OK;
    if (!observation || !retire) return RECVX_SOUND_PROGRAM_REQUIRED;
    if (observation->cores_bound > 3 || observation->envelopes_bound >> 48 ||
        (observation->endx[0] | observation->endx[1]) & 0xff000000u)
        return RECVX_SOUND_PROGRAM_INVALID;
    RecvxSoundVoiceOwner next = *owner;
    uint8_t retired[48]; unsigned count = 0;
    for (unsigned core = 0; core < 2; ++core) {
        const RecvxSoundVoiceList *list = owner->active + core;
        if (list->count && !(observation->cores_bound & (1u << core))) return RECVX_SOUND_PROGRAM_REQUIRED;
        for (unsigned i = list->count; i > 0; --i) {
            const unsigned id = list->slots[i - 1];
            if (!(observation->envelopes_bound & (UINT64_C(1) << id))) return RECVX_SOUND_PROGRAM_REQUIRED;
            RecvxSoundOwnedVoice *v = next.slots + id;
            RecvxSoundVoiceRetirement decision;
            int result = recvx_sound_voice_retirement(v->voice.work.portamento.flags, v->endx_guard,
                observation->envelope[id], (observation->endx[core] >> (id % 24)) & 1u, &decision);
            if (result) return result;
            v->observed_envelope = decision.envelope; v->endx_guard = decision.guard;
            if (decision.retire) {
                retired[count++] = (uint8_t)id;
                result = return_voice(&next, id);
                if (result) return result;
            }
        }
    }
    const int result = cancel_batch(retire, context, retired, count);
    if (result) return result;
    *owner = next;
    return RECVX_SOUND_PROGRAM_OK;
}

int recvx_sound_voice_owner_control(RecvxSoundVoiceOwner *owner,
    uint32_t channel_id, RecvxSoundChannel *channel, unsigned status,
    unsigned data1, unsigned data2, unsigned stereo)
{
    if (!recvx_sound_voice_owner_valid(owner) || !channel || stereo > 1 ||
        status < 0x80 || status > 0xef || data1 > 127 || data2 > 127)
        return RECVX_SOUND_PROGRAM_INVALID;
    RecvxSoundChannel next_channel = *channel;
    const unsigned kind = status & 0xf0u;
    int result = kind == 0xe0 ? recvx_sound_channel_pitch_bend(&next_channel, data1, data2, 0, 0) :
        recvx_sound_channel_control_voices(&next_channel, status, data1, data2, 0, 0, stereo);
    if (result) return result;
    const int bend = next_channel.pitch_bend != channel->pitch_bend;
    const int volume = next_channel.volume != channel->volume;
    const int expression = next_channel.expression != channel->expression;
    const int pan = next_channel.pan != channel->pan;
    if (!bend && !volume && !expression && !pan) {
        *channel = next_channel;
        return RECVX_SOUND_PROGRAM_OK;
    }
    const RecvxSoundVoiceList *lists[3] = {&owner->channel_order, &owner->sustained_order, &owner->release_order};
    uint8_t ids[48]; size_t count = 0;
    RecvxSoundControlledVoice controls[48];
    RecvxSoundBendVoice bends[48];
    for (unsigned lane = 0; lane < 3; ++lane) {
        for (unsigned i = 0; i < lists[lane]->count; ++i) {
            const unsigned id = lists[lane]->slots[i];
            const RecvxSoundOwnedVoice *v = owner->slots + id;
            if (v->channel_id != channel_id) continue;
            ids[count] = (uint8_t)id;
            if (bend) {
                bends[count] = (RecvxSoundBendVoice){
                    (uint16_t)(v->view.split[6] | (unsigned)v->view.split[7] << 8),
                    (uint16_t)(v->view.split[8] | (unsigned)v->view.split[9] << 8),
                    v->voice.pitch_override, v->voice.work.pitch_input.bend};
            } else {
                controls[count] = (RecvxSoundControlledVoice){v->initialized_note.selection.base_gain,
                    v->initialized_note.controls, v->voice.work.pan, v->surround};
            }
            ++count;
        }
    }
    /* Run the existing bounded scalar updates with the original channel so
     * their equal-value semantics remain intact, then install only changed
     * source fields. No cached pitch/volume register writes occur here. */
    next_channel = *channel;
    result = bend ? recvx_sound_channel_pitch_bend(&next_channel, data1, data2, bends, count) :
        recvx_sound_channel_control_voices(&next_channel, status, data1, data2, controls, count, stereo);
    if (result) return result;
    for (size_t i = 0; i < count; ++i) {
        RecvxSoundOwnedVoice *v = owner->slots + ids[i];
        if (bend) v->voice.work.pitch_input.bend = bends[i].offset;
        else {
            if (volume || expression) {
                v->initialized_note.controls.gain = controls[i].controls.gain;
                v->voice.work.volume_input.gain = controls[i].controls.gain;
            }
            if (expression) v->initialized_note.controls.expression = controls[i].controls.expression;
            if (pan) {
                v->initialized_note.controls.pan = controls[i].controls.pan;
                v->initialized_note.pan = controls[i].pan;
                v->voice.work.pan = controls[i].pan;
            }
        }
    }
    *channel = next_channel;
    return RECVX_SOUND_PROGRAM_OK;
}

int recvx_sound_voice_owner_extended_pitch(RecvxSoundVoiceOwner *owner,
    uint32_t channel_id, unsigned low, unsigned high)
{
    if (!recvx_sound_voice_owner_valid(owner) || low > 127 || high > 127)
        return RECVX_SOUND_PROGRAM_INVALID;
    const RecvxSoundVoiceList *lists[3] = {&owner->channel_order, &owner->sustained_order,
                                          &owner->release_order};
    unsigned count = 0;
    uint8_t ids[48];
    int32_t offsets[48];
    const int bend = (int)(low + high * 128u) - 8192;
    for (unsigned lane = 0; lane < 3; ++lane) {
        for (unsigned i = 0; i < lists[lane]->count; ++i) {
            const unsigned id = lists[lane]->slots[i];
            const RecvxSoundOwnedVoice *v = owner->slots + id;
            if (v->channel_id != channel_id) continue;
            const unsigned at = bend < 0 ? 6 : 8;
            const unsigned range = (unsigned)v->view.split[at] | (unsigned)v->view.split[at+1] << 8;
            ids[count] = (uint8_t)id;
            offsets[count++] = (int32_t)((int64_t)range * bend / 8192);
        }
    }
    for (unsigned i = 0; i < count; ++i)
        owner->slots[ids[i]].voice.work.pitch_input.bend = offsets[i];
    return RECVX_SOUND_PROGRAM_OK;
}

int recvx_sound_voice_owner_extended_pan(RecvxSoundVoiceOwner *owner,
    uint32_t channel_id, unsigned raw, unsigned stereo)
{
    if (!recvx_sound_voice_owner_valid(owner) || raw > 127 || stereo > 1)
        return RECVX_SOUND_PROGRAM_INVALID;
    const RecvxSoundVoiceList *lists[3] = {&owner->channel_order, &owner->sustained_order,
                                          &owner->release_order};
    unsigned count = 0;
    uint8_t ids[48];
    RecvxSoundPan pans[48];
    const int pan = raw ? (int)raw - 64 : -63;
    for (unsigned lane = 0; lane < 3; ++lane) {
        for (unsigned i = 0; i < lists[lane]->count; ++i) {
            const unsigned id = lists[lane]->slots[i];
            const RecvxSoundOwnedVoice *v = owner->slots + id;
            if (v->channel_id != channel_id) continue;
            const int result = recvx_sound_voice_pan(&v->voice.work.pan, v->surround,
                pan, stereo, &pans[count]);
            if (result) return result;
            ids[count++] = (uint8_t)id;
        }
    }
    for (unsigned i = 0; i < count; ++i)
        owner->slots[ids[i]].voice.work.pan = pans[i];
    return RECVX_SOUND_PROGRAM_OK;
}

static int collect_tick_writes(void *context, const RecvxSoundVoiceWrites *writes)
{
    *(RecvxSoundVoiceWrites *)context = *writes;
    return RECVX_SOUND_PROGRAM_OK; /* Staging only; no backend acceptance. */
}
int recvx_sound_voice_owner_tick(RecvxSoundVoiceOwner *owner,
    const RecvxSoundVoiceTickObservation *observation, uint32_t *rng,
    RecvxSoundVoiceTickAccept accept, void *context)
{
    if (!recvx_sound_voice_owner_valid(owner)) return RECVX_SOUND_PROGRAM_INVALID;
    if (!observation || !accept) return RECVX_SOUND_PROGRAM_REQUIRED;
    if (observation->end.cores_bound > 3 || observation->end.envelopes_bound >> 48 ||
        observation->groups_bound >> 48 ||
        (observation->end.endx[0] | observation->end.endx[1]) & 0xff000000u)
        return RECVX_SOUND_PROGRAM_INVALID;
    if (observation->end.cores_bound != 3) return RECVX_SOUND_PROGRAM_REQUIRED;
    RecvxSoundVoiceOwner next = *owner;
    RecvxSoundVoiceTickBatch batch = {0};
    uint32_t random = rng ? *rng : 0;
    for (unsigned core = 0; core < 2; ++core) {
        const RecvxSoundVoiceList *list = owner->active + core;
        for (unsigned i = list->count; i > 0; --i) {
            const unsigned id = list->slots[i - 1];
            RecvxSoundOwnedVoice *v = next.slots + id;
            RecvxSoundVoiceTickEntry *entry = batch.entries + batch.count++;
            entry->slot = id;
            if (owner->retirement_enabled) {
                if (!(observation->end.envelopes_bound & (UINT64_C(1) << id))) return RECVX_SOUND_PROGRAM_REQUIRED;
                RecvxSoundVoiceRetirement decision;
                int result = recvx_sound_voice_retirement(v->voice.work.portamento.flags, v->endx_guard,
                    observation->end.envelope[id], (observation->end.endx[core] >> (id % 24)) & 1u, &decision);
                if (result) return result;
                v->endx_guard = decision.guard;
                if (decision.retire) {
                    entry->retire = 1;
                    result = return_voice(&next, id);
                    if (result) return result;
                    continue;
                }
                entry->envelope_feedback = decision.envelope;
                entry->envelope_feedback_valid = 1;
            }
            if (!(observation->groups_bound & (UINT64_C(1) << id))) return RECVX_SOUND_PROGRAM_REQUIRED;
            if (!v->view.wave_size) return RECVX_SOUND_PROGRAM_REQUIRED;
            const int result = recvx_sound_voice_tick(&v->view, &v->voice.work, observation->group + id,
                rng ? &random : 0, collect_tick_writes, &entry->writes);
            if (result) return result;
            ++batch.surviving;
        }
    }
    const int result = accept(context, &batch);
    if (result) return normalize(result);
    next.retirement_enabled = 1;
    *owner = next;
    if (rng) *rng = random;
    return RECVX_SOUND_PROGRAM_OK;
}
