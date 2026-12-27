#include "versions/ps2/runtime/subtask.h"

void recvx_event_player_release(uint32_t previous_callback, uint32_t *callback,
    uint32_t *player_flags, uint32_t *player_status, uint8_t *mode3)
{
    if(!callback || !player_flags || !player_status || !mode3)return;
    if(!(*callback&4u) && (previous_callback&4u)) {
        *player_flags&=~0x10000u;
        *player_status&=~0x18000u;
        *callback&=~0x10000000u;
        *mode3=0;
    }
    if(!(*callback&1u) && (previous_callback&1u))
        *player_status&=~0x80000000u;
}

uint32_t recvx_game_skip_request(uint32_t system_flags, uint32_t state_flags,
                                uint32_t callback_flags, uint32_t pad_press)
{
    if (!(system_flags & 0x80000000u) && !(state_flags & 0x1c040008u) &&
        (callback_flags & 4u) && (pad_press & 0x10000u) &&
        !(callback_flags & 0x10000000u))
        return callback_flags | 0x10000000u;
    return callback_flags;
}

/* system.c::bhCheckSubTask, US SLUS-20184 0x132d90. Keep source priority:
 * script requests can bypass manual-menu gates, but not the outer guards. */
RecvxSubtaskRequest recvx_subtask_select(uint32_t ss, uint32_t st, uint32_t cb,
    uint32_t ts, uint32_t player, uint32_t held, uint32_t pressed,
    int mode, unsigned pause)
{
    if ((ss & 0x80000000u) || (st & 0x1c040008u) || (cb & 3u) || !(ts & 0x1000u))
        return RECVX_SUBTASK_NONE;
    if ((player & 6u) && !(cb & 4u)) return RECVX_SUBTASK_NONE;
    if (cb & 0x200000u) return RECVX_SUBTASK_TYPEWRITER;
    if (cb & 0x400000u) return RECVX_SUBTASK_COMPUTER;
    if (((!(st & 4u) && !(cb & 4u) && !(held & 0x80u) && (pressed & 0x4000u)) ||
         (cb & 0x64010u)) && !(cb & 0x2000000u) && !pause)
        return RECVX_SUBTASK_INVENTORY;
    if ((mode < 3 && !(st & 4u) && !(cb & 4u) && (pressed & 0x2000u)) ||
        (cb & 0x10000u)) return RECVX_SUBTASK_MAP;
    if (!(st & 4u) && !(cb & 4u) && (pressed & 0x8000u)) return RECVX_SUBTASK_OPTIONS;
    return RECVX_SUBTASK_NONE;
}
