#pragma once
#include "versions/ps2/runtime/title_state_host.h"
#include "versions/ps2/runtime/system_flow.h"
#include "versions/ps2/runtime/opening.h"
#include "versions/ps2/runtime/game_pad.h"

typedef int32_t Sint32;
extern unsigned int Ps2_sys_cnt;
extern void (*bhSysTaskJumpTab[23])(void);
Sint32 njUserMain(void);
void bhSysCallFirstmovie(void);
void bhSysCallTitle(void);
void bhSysCallOpening(void);
void bhFirstGameStart(void);
void bhCheckSoftReset(void);
void PS2_jikken(void);
void njUserExit(void);
int recvx_capture_title_result(void);
int recvx_monitor_title_handoff_ready(void);
void recvx_system_trace_task(unsigned slot, const char *name, const char *event);
/* Plain scheduler cursor only; source/Game owns the durable program point. */
unsigned recvx_system_task_resume_slot(void);
void recvx_system_task_set_resume_slot(unsigned slot);
void recvx_system_task_waiting(void);
int recvx_system_task_waiting_latched(void);
void recvx_system_task_waiting_clear(void);
