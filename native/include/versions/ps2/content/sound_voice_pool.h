#ifndef RECVX_SOUND_VOICE_POOL_H
#define RECVX_SOUND_VOICE_POOL_H
#include <stdint.h>
#include "versions/ps2/content/sound_program.h"
#ifdef __cplusplus
extern "C" {
#endif

/* Host slot ownership only. Global ID=core*24+voice; no serialized links.
 * Free order is head-to-tail, matching MODHSYN3060/320c/3228/64f8.
 * Voice payloads live separately and are never zeroed by slot recycling. */
typedef struct RecvxSoundVoicePool {
    uint32_t occupied[2];
    uint8_t free_order[2][24], free_count[2], initialized;
} RecvxSoundVoicePool;

/* Only for a new host owner, after all previous consumers have been closed.
 * This sets up storage, not MODHSYN/SPU/driver completion. */
int recvx_sound_voice_pool_init(RecvxSoundVoicePool *pool);
int recvx_sound_voice_pool_valid(const RecvxSoundVoicePool *pool);
/* Sample41 bits0x30: 0x10 core0, 0x20 core1; 0/0x30 choose more free,
 * ties core0. Other sample flags are ignored by this allocation primitive.
 * Empty selected core is REQUIRED (sweep/steal not implemented), not INVALID.
 * Peek never mutates. Failures retain pool and output slot. */
int recvx_sound_voice_pool_peek(const RecvxSoundVoicePool *pool, unsigned flags,
                                unsigned *slot);

/* Preparation callback owns any retained voice payload; on failure it must
 * preserve that state. It sees the chosen slot before its pool commit and
 * must not mutate this pool/reenter. Success accepts slot ownership only;
 * the caller still owns channel-list attachment and playback acceptance.
 * Missing callback is REQUIRED and does not consume a slot. */
typedef int (*RecvxSoundVoiceSlotPrepare)(void *context, unsigned slot);
int recvx_sound_voice_pool_acquire(RecvxSoundVoicePool *pool, unsigned flags,
    RecvxSoundVoiceSlotPrepare prepare, void *context, unsigned *slot);
/* Called only after owner detached the voice from channel/core lists and
 * retired its backend use. This is the free-list tail of5cd4, not note-off.
 * Double return, invalid slot or malformed pool fail unchanged. */
int recvx_sound_voice_pool_return(RecvxSoundVoicePool *pool, unsigned slot);
#ifdef __cplusplus
}
#endif
#endif
