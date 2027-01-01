#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* Narrow host boundary for the persistent bhSysCallSndMonitor service. The
 * initial New Game state has an empty bank queue; later room/voice/weapon
 * requests continue through the same task while their owners advance. */
int recvx_sound_monitor_tick(void);
const char *recvx_sound_monitor_failure(void);
void recvx_sound_monitor_reset(void);
unsigned recvx_sound_monitor_ticks(void);

#ifdef __cplusplus
}
#endif
