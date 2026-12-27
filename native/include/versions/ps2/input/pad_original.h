#pragma once
#include "pad_types.h"

/* Host runtime field contract only. Not an SDK ABI or on-disc representation. */
typedef struct
{
    unsigned int type;
} PDS_PERIPHERALINFO;
typedef struct
{
    unsigned int support, on, press;
    unsigned short l, r;
    short x1, y1, x2, y2;
    PDS_PERIPHERALINFO *info;
} PDS_PERIPHERAL;

extern PAD_WRK Pad[4];
extern REPEAT_INFO RepeatInfo[4][6];
extern int SoftResetFlag, CurrentPortId;
extern unsigned char Pad_rdata1[32];
void InitReadKeyEx(int MaxPlayer);
void SetRepeatKeyTimer(unsigned int FirstTimer, unsigned int NextTimer);
int CheckSoftResetKeyFlag(int ControllerId);
void ClearSoftResetKeyFlag(int ControllerId);
void Ps2_Read_Key(PDS_PERIPHERAL *per, PAD_WORK *pad_wk);
void Ps2_MakeRepeatKey(unsigned int Id, PAD_WORK *pad_wk);
void recvx_pad_original_set(PAD_WORK *work);
/* Last sampled raw peripheral, before Ps2_Read_Key's Title transformations. */
const PDS_PERIPHERAL *recvx_pad_peripheral(void);
const PDS_PERIPHERALINFO *recvx_pad_peripheral_info(void);
