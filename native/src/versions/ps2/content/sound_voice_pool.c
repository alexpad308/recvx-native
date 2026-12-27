#include "versions/ps2/content/sound_voice_pool.h"
#include <string.h>

int recvx_sound_voice_pool_init(RecvxSoundVoicePool *pool)
{
    if (!pool) return RECVX_SOUND_PROGRAM_INVALID;
    RecvxSoundVoicePool staged = {0};
    for (unsigned core = 0; core < 2; ++core) {
        staged.free_count[core] = 24;
        for (unsigned voice = 0; voice < 24; ++voice)
            staged.free_order[core][voice] = (uint8_t)voice;
    }
    staged.initialized = 1;
    *pool = staged;
    return RECVX_SOUND_PROGRAM_OK;
}

int recvx_sound_voice_pool_valid(const RecvxSoundVoicePool *pool)
{
    if (!pool || pool->initialized != 1) return 0;
    for (unsigned core = 0; core < 2; ++core) {
        if (pool->free_count[core] > 24 || pool->occupied[core] & 0xff000000u) return 0;
        uint32_t seen = pool->occupied[core];
        for (unsigned i = 0; i < pool->free_count[core]; ++i) {
            const unsigned slot = pool->free_order[core][i];
            if (slot >= 24 || (seen & (1u << slot))) return 0;
            seen |= 1u << slot;
        }
        if (seen != 0x00ffffffu) return 0;
    }
    return 1;
}

int recvx_sound_voice_pool_peek(const RecvxSoundVoicePool *pool, unsigned flags,
                                unsigned *slot)
{
    if (!slot || flags > 255 || !recvx_sound_voice_pool_valid(pool))
        return RECVX_SOUND_PROGRAM_INVALID;
    const unsigned mask = flags & 0x30u;
    const unsigned core = mask == 0x10 ? 0 : mask == 0x20 ? 1 :
                          pool->free_count[0] < pool->free_count[1];
    if (!pool->free_count[core]) return RECVX_SOUND_PROGRAM_REQUIRED;
    *slot = core * 24 + pool->free_order[core][pool->free_count[core] - 1];
    return RECVX_SOUND_PROGRAM_OK;
}

int recvx_sound_voice_pool_acquire(RecvxSoundVoicePool *pool, unsigned flags,
    RecvxSoundVoiceSlotPrepare prepare, void *context, unsigned *slot)
{
    if (!slot) return RECVX_SOUND_PROGRAM_INVALID;
    unsigned selected;
    const int result = recvx_sound_voice_pool_peek(pool, flags, &selected);
    if (result) return result;
    if (!prepare) return RECVX_SOUND_PROGRAM_REQUIRED;
    RecvxSoundVoicePool staged = *pool;
    const unsigned core = selected / 24, voice = selected % 24;
    --staged.free_count[core];
    staged.occupied[core] |= 1u << voice;
    const int accepted = prepare(context, selected);
    if (accepted) return accepted == RECVX_SOUND_PROGRAM_INVALID ? accepted : RECVX_SOUND_PROGRAM_REQUIRED;
    *pool = staged;
    *slot = selected;
    return RECVX_SOUND_PROGRAM_OK;
}

int recvx_sound_voice_pool_return(RecvxSoundVoicePool *pool, unsigned slot)
{
    if (slot >= 48 || !recvx_sound_voice_pool_valid(pool)) return RECVX_SOUND_PROGRAM_INVALID;
    const unsigned core = slot / 24, voice = slot % 24;
    if (!(pool->occupied[core] & (1u << voice))) return RECVX_SOUND_PROGRAM_INVALID;
    RecvxSoundVoicePool staged = *pool;
    const unsigned count = staged.free_count[core];
    memmove(staged.free_order[core] + 1, staged.free_order[core], count);
    staged.free_order[core][0] = (uint8_t)voice;
    ++staged.free_count[core];
    staged.occupied[core] &= ~(1u << voice);
    *pool = staged;
    return RECVX_SOUND_PROGRAM_OK;
}
