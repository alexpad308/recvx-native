#include "game/map_busy.h"

int recvx_game_map_busy_check(uint32_t state_flags, unsigned expected_busy)
{
    const int busy = (state_flags & (UINT32_C(0x40000) | UINT32_C(0x8))) != 0;
    return busy == (expected_busy != 0) ? 0 : 1;
}
