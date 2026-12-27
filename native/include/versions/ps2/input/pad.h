#pragma once
#include <stdint.h>
#include "pad_types.h"

#ifdef __cplusplus
extern "C"
{
#endif
    /* One logical device, consumed once per caller-owned logic tick. Original
     * Ps2_Read_Key mirrors it into four Pad slots; this is not four-player support.
     * packet is the 32-byte PS2 wire packet BEFORE the source XOR transformations.
     * No SDK handshake, vibration, or soft-reset chord emulation is claimed. */
    /* Native movie controls accept both original cancel buttons.
     * Raw Pad bits, before bhSetPad maps actions and masks cinematic input. */
    enum { RECVX_MOVIE_SKIP_BUTTONS = 0x100u | 0x800u };
    void recvx_pad_reset(void);
    int recvx_pad_tick(const uint8_t packet[32], int connected);
    const PAD_WRK *recvx_pad_state(unsigned int port);
    const PAD_WORK *recvx_pad_raw(void);
    /* This sample only, before Pad_set merges the previous left stick. */
    unsigned recvx_pad_directions(void);
#ifdef __cplusplus
}
#endif
