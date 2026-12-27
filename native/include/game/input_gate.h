#ifndef RECVX_GAME_INPUT_GATE_H
#define RECVX_GAME_INPUT_GATE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* Source bhPadCheck selectors. The function returns 0 when the condition is
 * satisfied and 1 when it is not satisfied. */
int recvx_game_input_gate_check(uint32_t pad_on, uint32_t pad_press,
                                uint32_t ts_flags, unsigned bit,
                                unsigned selector);

#ifdef __cplusplus
}
#endif

#endif
