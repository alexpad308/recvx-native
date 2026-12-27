#ifndef RECVX_SOUND_DRIVER_GROUPS_H
#define RECVX_SOUND_DRIVER_GROUPS_H
#include "versions/ps2/content/sound_sequence.h"
#ifdef __cplusplus
extern "C" {
#endif

/* TSNDDRV has ten MIDI outputs and sixteen HSyn contexts. Identity is an
 * index into host storage, never an IOP pointer or a MIDI channel number. */
typedef struct RecvxSoundDriverGroups
{
    uint16_t volume[16];
    uint16_t routes[10][16];
    uint8_t configured;
} RecvxSoundDriverGroups;

/* Fresh storage only. Translate TSNDDRV 4300/39f4/3ea4 configuration;
 * this does not claim that IOP initialization or worker delivery executed. */
void recvx_sound_driver_groups_init(RecvxSoundDriverGroups *state);
int recvx_sound_driver_group_value(const RecvxSoundDriverGroups *state,
    unsigned group, uint16_t *value);
int recvx_sound_driver_group_route(const RecvxSoundDriverGroups *state,
    unsigned port, unsigned channel, uint16_t *mask);
/* A serialized source control write, independent of MIDI master/CC7. Range
 * 0..9 is TSNDDRV1b74, 10..15 is1bf8. One group models MODHSYN1b08.
 * Registers change on a later owner tick, not here. Failure changes nothing. */
int recvx_sound_driver_group_set(RecvxSoundDriverGroups *state,
    unsigned first, unsigned count, unsigned value);
/* TSNDDRV command0x23 payload: one 16-bit big-endian value. The source
 * dispatches it to all groups0..9 through1b74. No queue consumption implied. */
int recvx_sound_driver_group_command(RecvxSoundDriverGroups *state,
    const unsigned char *bytes, size_t size);
#ifdef __cplusplus
}
#endif
#endif
