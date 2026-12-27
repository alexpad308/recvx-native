#pragma once
#include "versions/ps2/runtime/title_state_host.h"
#include "versions/ps2/runtime/game_pad.h"
extern int pd_port;
void bhSetPad(void);
void bhSysCallPad(void);
void recvx_game_pad_set(void);
const PDS_PERIPHERAL *njGetPeripheral(unsigned int port);
void bhReturnTitle(void);
void bhSetScreenFade(unsigned int color, float ticks);
float njSin(int angle);
float bhMesLen(const unsigned short *message);
void bhDispMessageEx(float x, float y, float z, int font, int priority, unsigned int color,
                     int flag);
