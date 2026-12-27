#ifndef RECVX_GAME_MAP_BUSY_H
#define RECVX_GAME_MAP_BUSY_H

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* Returns source-style predicate status: 0 when the expected busy state
 * matches, 1 when it does not. */
int recvx_game_map_busy_check(uint32_t state_flags, unsigned expected_busy);

#ifdef __cplusplus
}
#endif

#endif
