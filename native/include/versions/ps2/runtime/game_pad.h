#pragma once
#include <stdint.h>
#include "versions/ps2/input/pad_original.h"
#ifdef __cplusplus
extern "C"
{
#endif
    void recvx_game_pad_task(void);
    uint32_t recvx_game_pad_action_mask(unsigned action);
    /* Last mapped press before the source cutscene input mask. */
    uint32_t recvx_game_pad_mapped_press(void);
    /* Read-only functional view while bhSetPad is gated during a door. */
    int recvx_game_pad_actions(const PDS_PERIPHERAL *peripheral, unsigned keytype,
        uint32_t game_flags, uint32_t *actions);
    int recvx_game_pad_contracts(void);
    void recvx_game_pad_required_test(int keytype);
#ifdef __cplusplus
}
#endif
