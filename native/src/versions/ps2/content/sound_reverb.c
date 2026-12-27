#include "versions/ps2/content/sound_reverb.h"
#include <string.h>

static int apply(RecvxSoundReverbState *state, unsigned core, unsigned mode,
                 int16_t depth, uint8_t delay, uint8_t feedback,
                 uint32_t command)
{
    if (!state || state->configured != 1 || core >= 2 || mode >= 10)
        return RECVX_SOUND_SEQUENCE_INVALID;
    RecvxSoundReverbState next = *state;
    next.core[core].depth = depth;
    next.core[core].mode = (uint8_t)mode;
    next.core[core].delay = delay;
    next.core[core].feedback = feedback;
    next.core[core].command = command;
    ++next.generation;
    *state = next;
    return RECVX_SOUND_SEQUENCE_OK;
}

static int decode(uint32_t command, unsigned *core, unsigned *mode,
                  int16_t *depth)
{
    if ((command & 0xff000000u) != 0x44000000u)
        return RECVX_SOUND_SEQUENCE_INVALID;
    const uint32_t payload = command & 0x00ffffffu;
    const unsigned encoded = (payload >> 16) & 0xffu;
    const unsigned decoded_mode = encoded & 0x3fu;
    const unsigned core_code = encoded >> 6;
    if (core_code == 0 || core_code > 2 || decoded_mode >= 10)
        return RECVX_SOUND_SEQUENCE_INVALID;
    if (core) *core = core_code - 1;
    if (mode) *mode = decoded_mode;
    if (depth) *depth = (int16_t)(payload & 0xffffu);
    return RECVX_SOUND_SEQUENCE_OK;
}

void recvx_sound_reverb_init(RecvxSoundReverbState *state)
{
    if (!state) return;
    memset(state, 0, sizeof(*state));
    state->configured = 1;
}

int recvx_sound_reverb_enqueue_data(RecvxSoundReverbState *state,
    uint32_t command, const uint8_t data[4])
{
    if (!state || state->configured != 1)
        return state && state->configured == 1 ? RECVX_SOUND_SEQUENCE_INVALID :
            RECVX_SOUND_SEQUENCE_REQUIRED;
    if (!data) return RECVX_SOUND_SEQUENCE_INVALID;
    if (decode(command, NULL, NULL, NULL))
        return RECVX_SOUND_SEQUENCE_INVALID;
    if (state->queued >= RECVX_SOUND_REVERB_QUEUE_CAPACITY)
        return RECVX_SOUND_SEQUENCE_REQUIRED;
    RecvxSoundReverbState next = *state;
    RecvxSoundReverbQueued *entry = &next.queue[next.queue_write];
    entry->command = command;
    memcpy(entry->data, data, sizeof(entry->data));
    next.queue_write = (uint8_t)((next.queue_write + 1u) &
        (RECVX_SOUND_REVERB_QUEUE_CAPACITY - 1u));
    ++next.queued;
    *state = next;
    return RECVX_SOUND_SEQUENCE_OK;
}

int recvx_sound_reverb_enqueue(RecvxSoundReverbState *state,
    uint32_t command, uint8_t delay, uint8_t feedback)
{
    const uint8_t data[4] = {delay, feedback, 0, 0};
    return recvx_sound_reverb_enqueue_data(state, command, data);
}

int recvx_sound_reverb_drain(RecvxSoundReverbState *state)
{
    if (!state || state->configured != 1)
        return state && state->configured == 1 ? RECVX_SOUND_SEQUENCE_INVALID :
            RECVX_SOUND_SEQUENCE_REQUIRED;
    if (!state->queued)
        return RECVX_SOUND_SEQUENCE_REQUIRED;
    const RecvxSoundReverbQueued entry = state->queue[state->queue_read];
    unsigned core = 0, mode = 0;
    int16_t depth = 0;
    if (decode(entry.command, &core, &mode, &depth))
        return RECVX_SOUND_SEQUENCE_INVALID;
    RecvxSoundReverbState next = *state;
    next.queue_read = (uint8_t)((next.queue_read + 1u) &
        (RECVX_SOUND_REVERB_QUEUE_CAPACITY - 1u));
    --next.queued;
    const int result = apply(&next, core, mode, depth, entry.data[0],
        entry.data[1], entry.command);
    if (result) return result;
    *state = next;
    return RECVX_SOUND_SEQUENCE_OK;
}

unsigned recvx_sound_reverb_pending(const RecvxSoundReverbState *state)
{
    return state && state->configured == 1 ? state->queued : 0;
}

int recvx_sound_reverb_peek_packet(const RecvxSoundReverbState *state,
    uint8_t packet[RECVX_SOUND_REVERB_PACKET_SIZE])
{
    if (!state || !packet)
        return RECVX_SOUND_SEQUENCE_INVALID;
    if (state->configured != 1)
        return RECVX_SOUND_SEQUENCE_REQUIRED;
    if (!state->queued)
        return RECVX_SOUND_SEQUENCE_REQUIRED;
    const RecvxSoundReverbQueued *entry = &state->queue[state->queue_read];
    if (decode(entry->command, NULL, NULL, NULL))
        return RECVX_SOUND_SEQUENCE_INVALID;
    packet[0] = (uint8_t)(entry->command >> 24);
    packet[1] = (uint8_t)(entry->command >> 16);
    packet[2] = (uint8_t)(entry->command >> 8);
    packet[3] = (uint8_t)entry->command;
    /* The source cd == 68 branch passes n == 6 to makebuff8. */
    memcpy(packet + 4, entry->data, 2);
    return RECVX_SOUND_SEQUENCE_OK;
}

int recvx_sound_reverb_submit(RecvxSoundReverbState *state,
    RecvxSoundReverbPacketSink sink, void *context)
{
    if (!state) return RECVX_SOUND_SEQUENCE_INVALID;
    if (!sink) return RECVX_SOUND_SEQUENCE_REQUIRED;
    uint8_t packet[RECVX_SOUND_REVERB_PACKET_SIZE];
    const int peek = recvx_sound_reverb_peek_packet(state, packet);
    if (peek) return peek;
    const int accepted = sink(context, packet, sizeof(packet));
    if (accepted)
        return accepted == RECVX_SOUND_SEQUENCE_INVALID ? accepted :
            RECVX_SOUND_SEQUENCE_REQUIRED;
    return recvx_sound_reverb_drain(state);
}

int recvx_sound_reverb_command(RecvxSoundReverbState *state,
    uint32_t command, uint8_t delay, uint8_t feedback)
{
    if (!state || state->configured != 1)
        return state && state->configured == 1 ? RECVX_SOUND_SEQUENCE_INVALID :
            RECVX_SOUND_SEQUENCE_REQUIRED;
    unsigned core = 0, mode = 0;
    int16_t depth = 0;
    if (decode(command, &core, &mode, &depth))
        return RECVX_SOUND_SEQUENCE_INVALID;
    RecvxSoundReverbState next = *state;
    const int result = apply(&next, core, mode, depth, delay, feedback, command);
    if (result) return result;
    *state = next;
    return RECVX_SOUND_SEQUENCE_OK;
}

int recvx_sound_reverb_pair(RecvxSoundReverbState *state, int16_t depth,
    uint8_t mode, uint8_t delay, uint8_t feedback)
{
    if (!state || state->configured != 1 || mode >= 10)
        return state && state->configured == 1 ? RECVX_SOUND_SEQUENCE_INVALID :
            RECVX_SOUND_SEQUENCE_REQUIRED;
    RecvxSoundReverbState next = *state;
    for (unsigned core = 0; core < 2; ++core) {
        const unsigned encoded = mode | ((core + 1u) << 6);
        const uint32_t command = 0x44000000u |
            ((encoded << 16) | ((uint16_t)depth));
        unsigned decoded_core = 0, decoded_mode = 0;
        int16_t decoded_depth = 0;
        const int decode_result = decode(command, &decoded_core, &decoded_mode,
            &decoded_depth);
        if (decode_result) return decode_result;
        const int result = apply(&next, decoded_core, decoded_mode, decoded_depth,
            delay, feedback, command);
        if (result) return result;
    }
    *state = next;
    return RECVX_SOUND_SEQUENCE_OK;
}
