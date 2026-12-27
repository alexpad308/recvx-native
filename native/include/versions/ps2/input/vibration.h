#ifndef RECVX_PS2_VIBRATION_H
#define RECVX_PS2_VIBRATION_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Fresh pdVibMxStart requests: no delay or fade writes are exposed here.
 * Host state, never a PAD_ACT disk/ABI overlay. */
typedef struct RecvxPs2Vibration {
    uint8_t active[20], level[20], ticks[20];
} RecvxPs2Vibration;
/* 0 queued, 1 source pool full (request dropped), -1 invalid. */
int recvx_ps2_vibration_start(RecvxPs2Vibration *state, unsigned pattern);
unsigned recvx_ps2_vibration_tick(RecvxPs2Vibration *state);
#ifdef __cplusplus
}
#endif
#endif
