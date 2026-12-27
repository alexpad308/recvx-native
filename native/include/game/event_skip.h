#ifndef RECVX_GAME_EVENT_SKIP_H
#define RECVX_GAME_EVENT_SKIP_H

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* Source bhEventSkipSet writes the game skip marker in gm_flg. Any nonzero
 * source operand clears the marker; zero sets it. */
int recvx_game_event_skip_set(uint32_t *game_flags, unsigned operand);

#ifdef __cplusplus
}
#endif

#endif
