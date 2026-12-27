#include "versions/ps2/content/sound_driver_groups.h"
#include <string.h>

void recvx_sound_driver_groups_init(RecvxSoundDriverGroups *state)
{
    if (!state) return;
    memset(state, 0, sizeof(*state));
    for (unsigned group = 0; group < 16; ++group) state->volume[group] = 256;
    for (unsigned port = 0; port < 10; ++port)
        for (unsigned channel = 0; channel < 16; ++channel)
            state->routes[port][channel] = (uint16_t)(1u << port);
    state->configured = 1;
}

int recvx_sound_driver_group_value(const RecvxSoundDriverGroups *state,
    unsigned group, uint16_t *value)
{
    if (!state || !value || group >= 16) return RECVX_SOUND_SEQUENCE_INVALID;
    if (state->configured != 1) return RECVX_SOUND_SEQUENCE_REQUIRED;
    *value = state->volume[group];
    return RECVX_SOUND_SEQUENCE_OK;
}

int recvx_sound_driver_group_route(const RecvxSoundDriverGroups *state,
    unsigned port, unsigned channel, uint16_t *mask)
{
    if (!state || !mask || port >= 10 || channel >= 16)
        return RECVX_SOUND_SEQUENCE_INVALID;
    if (state->configured != 1) return RECVX_SOUND_SEQUENCE_REQUIRED;
    *mask = state->routes[port][channel];
    return RECVX_SOUND_SEQUENCE_OK;
}

int recvx_sound_driver_group_set(RecvxSoundDriverGroups *state,
    unsigned first, unsigned count, unsigned value)
{
    if (!state || first >= 16 || !count || count > 16 - first || value > 65535)
        return RECVX_SOUND_SEQUENCE_INVALID;
    if (state->configured != 1) return RECVX_SOUND_SEQUENCE_REQUIRED;
    for (unsigned i = 0; i < count; ++i) state->volume[first + i] = (uint16_t)value;
    return RECVX_SOUND_SEQUENCE_OK;
}

int recvx_sound_driver_group_command(RecvxSoundDriverGroups *state,
    const unsigned char *bytes, size_t size)
{
    if (!state || !bytes) return RECVX_SOUND_SEQUENCE_INVALID;
    if (state->configured != 1) return RECVX_SOUND_SEQUENCE_REQUIRED;
    if (size != 3 || bytes[0] != 0x23) return RECVX_SOUND_SEQUENCE_INVALID;
    const unsigned value = ((unsigned)bytes[1] << 8) | bytes[2];
    return recvx_sound_driver_group_set(state, 0, 10, value);
}
