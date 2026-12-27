#include "versions/ps2/input/pad.h"
#include "versions/ps2/input/pad_original.h"
#include <stddef.h>
#include <string.h>

_Static_assert(sizeof(PAD_WRK) == 0x3c, "PAD_WRK layout");
_Static_assert(offsetof(PAD_WRK, on) == 0x14, "PAD_WRK on");
_Static_assert(offsetof(PAD_WRK, Calibrate) == 0x38, "PAD_WRK calibration");
_Static_assert(sizeof(PAD_WORK) == 0x42, "PAD_WORK layout");
_Static_assert(offsetof(PAD_WORK, time1) == 0x12, "PAD_WORK repeat timers");
_Static_assert(offsetof(PAD_WORK, lh) == 0x34, "PAD_WORK analog");

static PAD_WORK work;
static int initialized;
static PDS_PERIPHERAL sampled;
static PDS_PERIPHERALINFO sampled_info;

void recvx_pad_reset(void)
{
    memset(Pad, 0, sizeof(Pad));
    memset(&work, 0, sizeof(work));
    memset(&sampled, 0, sizeof(sampled));
    memset(&sampled_info, 0, sizeof(sampled_info));
    /* Native first-connect policy: seed neutral PREVIOUS axes. Original BSS
     * startup may synthesize an initial direction; do not leak that into host. */
    work.lh = work.lv = work.rh = work.rv = 127;
    memset(Pad_rdata1, 0, 32);
    InitReadKeyEx(1);
    initialized = 1;
}

int recvx_pad_tick(const uint8_t packet[32], int connected)
{
    PDS_PERIPHERALINFO info = {0};
    PDS_PERIPHERAL per = {0};
    if (!initialized || (connected != 0 && connected != 1) || (connected && !packet))
        return 0;
    if (connected)
    {
        memcpy(Pad_rdata1, packet, 32);
        for (unsigned int i = 2; i < 8; ++i)
            Pad_rdata1[i] ^= 255;
        recvx_pad_original_set(&work);
        info.type = 1;
        per.support = 55541;
        per.on = work.on;
        per.press = work.push;
        per.l = Pad_rdata1[16];
        per.r = Pad_rdata1[17];
        per.x1 = (short)(Pad_rdata1[6] - 128);
        per.y1 = (short)(Pad_rdata1[7] - 128);
        /* Original pdGetPeripheral deliberately exposes no right-stick axes. */
    }
    else
    {
        const unsigned short previous = work.on;
        memset(&work, 0, sizeof(work));
        work.old = work.release = previous;
        work.lh = work.lv = work.rh = work.rv = 127;
        /* Explicit host disconnect/focus policy: no retained synthetic edges. */
        for (unsigned int i = 0; i < 4; ++i)
            Pad[i].on2 = Pad[i].on2old = Pad[i].press2 = 0;
    }
    per.info = &info;
    sampled_info = info;
    sampled = per;
    sampled.info = &sampled_info;
    Ps2_Read_Key(&per, &work);
    return 1;
}

const PAD_WRK *recvx_pad_state(unsigned int port)
{
    return initialized && port < 4 ? &Pad[port] : NULL;
}

const PAD_WORK *recvx_pad_raw(void)
{
    return initialized ? &work : NULL;
}

unsigned recvx_pad_directions(void)
{
    return initialized && sampled_info.type ? (unsigned)Pad_rdata1[2] >> 4 : 0u;
}

const PDS_PERIPHERAL *recvx_pad_peripheral(void)
{
    return initialized && sampled_info.type ? &sampled : NULL;
}

const PDS_PERIPHERALINFO *recvx_pad_peripheral_info(void)
{
    return initialized ? &sampled_info : NULL;
}
