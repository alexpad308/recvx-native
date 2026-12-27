#include "versions/ps2/input/vibration.h"

int recvx_ps2_vibration_start(RecvxPs2Vibration *state, unsigned pattern)
{
    /* sdfunc.c VibP / VibFlag, projected through ps2_sg_pdvib.c.
     * freq/inc are not consumed by pdVibMxStart. */
    static const uint8_t power[32] = {
        7,16,85,1,249,249,85,255,254,1,4,7,254,7,0,0,80
    };
    static const uint8_t ticks[32] = {
        6,4,6,9,6,6,9,4,4,4,6,4,6,4,9,9,
        9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9
    };
    if (!state || pattern >= 32) return -1;
    unsigned slot = 0;
    while (slot < 20 && state->active[slot]) ++slot;
    if (slot == 20) return 1;
    state->active[slot] = 1;
    state->level[slot] = power[pattern] > 85 ? 255 : (uint8_t)(power[pattern] + 170);
    state->ticks[slot] = ticks[pattern];
    return 0;
}

unsigned recvx_ps2_vibration_tick(RecvxPs2Vibration *state)
{
    unsigned level = 0;
    if (!state) return 0;
    /* Preserve the pinned source's nineteen-entry actuator scan, despite
     * its twenty-entry admission pool. Slot19 retires only on Stop. */
    for (unsigned slot = 0; slot < 19; ++slot) {
        if (!state->active[slot]) continue;
        if (!state->ticks[slot]) { state->active[slot] = 0; continue; }
        if (state->level[slot] > level) level = state->level[slot];
        --state->ticks[slot];
    }
    return level;
}
