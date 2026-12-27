#include "game/event_skip.h"

int recvx_game_event_skip_set(uint32_t *game_flags, unsigned operand)
{
    if (!game_flags) return -1;
    if (operand == 0)
        *game_flags |= UINT32_C(0x40000000);
    else
        *game_flags &= ~UINT32_C(0x40000000);
    return 0;
}
