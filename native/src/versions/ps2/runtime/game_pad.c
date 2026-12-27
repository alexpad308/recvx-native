#include "versions/ps2/runtime/game_pad_host.h"
#include "versions/ps2/runtime/exit_chain.h"
#include "versions/ps2/input/pad.h"
#include "versions/ps2/runtime/subtask.h"
#include <stdio.h>

int pd_port = -1;
static uint32_t mapped_press;

uint32_t recvx_game_pad_mapped_press(void)
{
    return mapped_press;
}
extern unsigned int *pad_type[4];
uint32_t recvx_game_pad_action_mask(unsigned action)
{
    if (!sys || (unsigned char)sys->keytype >= 4u || action >= 18u) return 0;
    return pad_type[(unsigned char)sys->keytype][action];
}
int recvx_game_pad_actions(const PDS_PERIPHERAL *peripheral, unsigned keytype,
    uint32_t game_flags, uint32_t *actions)
{
    if (!actions || keytype >= 4) return 0;
    uint32_t result = 0;
    if (peripheral) {
        for (unsigned i = 0; i < 18; ++i)
            if (peripheral->on & pad_type[keytype][i]) result |= 1u << i;
        if (!(game_flags & 0x80001u)) {
            if (-peripheral->y1 < -63) result |= 0x21u;
            if (-peripheral->y1 > 63) result |= 0x42u;
            if (-peripheral->x1 < -63) result |= 4u;
            if (-peripheral->x1 > 63) result |= 8u;
        }
        if (result & 1u) result &= ~0x42u;
        if (result & 8u) result &= ~4u;
    }
    *actions = result;
    return 1;
}
const PDS_PERIPHERAL *njGetPeripheral(unsigned int port)
{
    if (port != 0)
        recvx_title_required("njGetPeripheral unimplemented port");
    return recvx_pad_peripheral();
}
void recvx_game_pad_set(void)
{
    if (sys->keytype < 0 || sys->keytype > 3)
        recvx_title_required("bhSetPad keytype outside original four tables");
    if ((sys->ss_flg & 0xC00000u) == 0x400000u &&
        (!sys->pdm_dp || !sys->pdm_pd || !sys->pdm_end ||
         (uintptr_t)sys->pdm_pd < (uintptr_t)sys->pdm_dp + RECVX_PDM_SAVE_BYTES ||
         ((uintptr_t)sys->pdm_pd - (uintptr_t)sys->pdm_dp) % 4u ||
         (uintptr_t)sys->pdm_pd >= (uintptr_t)sys->pdm_end ||
         (uintptr_t)sys->pdm_end - (uintptr_t)sys->pdm_pd < 4u))
        recvx_title_required("bhSetPad demo playback requires bounded stream and message services");
    bhSetPad();
    mapped_press = sys->pad_ps;
}
void recvx_game_pad_task(void)
{
    // Borrow the last completed host service tick. Never poll/advance Pad twice.
    pd_port = recvx_pad_peripheral() ? 0 : -1;
    mapped_press = 0;
    sys->pdm_alpha = 0;
    bhSysCallPad();
    /* The generated routine uses the same host field view. Publish the
     * sampled peripheral for following tasks even when sp_flg disables the
     * source Pad conversion this frame. */
    sys->p1per = recvx_pad_peripheral();
}
float njSin(int angle)
{
    (void)angle;
    recvx_title_required("njSin original lookup table");
}
float bhMesLen(const unsigned short *message)
{
    (void)message;
    recvx_title_required("bhMesLen gameplay message font metrics");
}
void bhDispMessageEx(float x, float y, float z, int font, int priority, unsigned int color,
                     int flag)
{
    (void)x;
    (void)y;
    (void)z;
    (void)font;
    (void)priority;
    (void)color;
    (void)flag;
    recvx_title_required("bhDispMessageEx gameplay message renderer");
}

static unsigned reference(unsigned raw, unsigned type)
{
    // Action groups from audited PS2 tables, independently expressed by physical buttons.
    unsigned result = 0;
    if (raw & 0x1000)
        result |= 0x21;
    if (raw & 0x4000)
        result |= 0x42;
    if (raw & 0x8000)
        result |= 4;
    if (raw & 0x2000)
        result |= 8;
    if (raw & 8)
        result |= 0x10;
    if (raw & 4)
        result |= 0x80;
    if (raw & 0x800)
        result |= 0x20000;
    const unsigned confirm[] = {0xC0, 0x60, 0xA0, 0x80};
    const unsigned cancel[] = {0x20, 0x80, 0x40, 0x40};
    if (raw & confirm[type])
        result |= 0xB00;
    if (raw & cancel[type])
        result |= 0x1400;
    if (raw & 0x10)
        result |= 0x2000;
    if (type < 3)
    {
        if (raw & 0xC00)
            result |= 0x4000;
        if (raw & 0x100)
            result |= 0x18000;
    }
    else
    {
        if (raw & 4)
            result |= 0x4000;
        if (raw & 1)
            result |= 0x8000;
        if (raw & 0x10)
            result |= 0x10000;
    }
    if (result & 1)
        result &= ~0x42u;
    if (result & 8)
        result &= ~4u;
    return result;
}
static void sample(unsigned mask, unsigned x, unsigned y, int connected)
{
    unsigned char packet[32] = {0};
    packet[2] = (unsigned char)~(mask >> 8);
    packet[3] = (unsigned char)~mask;
    packet[4] = packet[5] = 128;
    packet[6] = (unsigned char)x;
    packet[7] = (unsigned char)y;
    packet[16] = 73;
    packet[17] = 149;
    if (!recvx_pad_tick(packet, connected))
        recvx_title_required("Game pad test sample failed");
}
#define CHECK(c)                                                                                   \
    do                                                                                             \
    {                                                                                              \
        ++checks;                                                                                  \
        if (!(c))                                                                                  \
        {                                                                                          \
            fprintf(stderr, "Game pad contract line %d\n", __LINE__);                              \
            return 0;                                                                              \
        }                                                                                          \
    } while (0)
int recvx_game_pad_contracts(void)
{
    unsigned checks = 0;
    RecvxTitleSystem saved = *sys;
    recvx_pad_reset();
    *sys = (RecvxTitleSystem){0};
    sys->sp_flg = 0x20;
    for (unsigned type = 0; type < 4; ++type)
    {
        sys->keytype = (char)type;
        unsigned previous = sys->pad_oncpy;
        for (unsigned mask = 0; mask < 65536; ++mask)
        {
            sample(mask, 128, 128, 1);
            recvx_game_pad_task();
            CHECK(sys->p1per == recvx_pad_peripheral());
            const unsigned expected = reference(mask, type);
            uint32_t borrowed = 0;
            CHECK(recvx_game_pad_actions(recvx_pad_peripheral(), type, sys->gm_flg, &borrowed));
            CHECK(borrowed == expected);
            CHECK(sys->pad_on == expected && sys->pad_oncpy == expected);
            CHECK(sys->pad_ps == (expected & ~previous) && sys->pad_rs == (previous & ~expected));
            CHECK(sys->pad_old == previous && sys->pad_ar == 149 && sys->pad_al == 73);
            CHECK(sys->pad_ax == 1 && sys->pad_ay == 1);
            previous = expected;
        }
    }
    // Axis boundaries and game flags that suppress analog-to-action conversion.
    const unsigned modes[] = {0, 1, 0x80000};
    for (unsigned dim = 0; dim < 2; ++dim)
        for (unsigned m = 0; m < 3; ++m)
            for (unsigned value = 0; value < 256; ++value)
            {
                recvx_pad_reset();
                sys->gm_flg = modes[m];
                sys->pad_on = sys->pad_oncpy = 0;
                sample(0, dim ? 128 : value, dim ? value : 128, 1);
                recvx_game_pad_task();
                const int axis = (int)value - 127;
                unsigned expected = 0;
                if (!m && axis > 63)
                    expected = dim ? 0x42 : 8;
                if (!m && axis < -63)
                    expected = dim ? 0x21 : 4;
                CHECK(sys->pad_on == expected);
                uint32_t borrowed = 0;
                CHECK(recvx_game_pad_actions(recvx_pad_peripheral(), 0, sys->gm_flg, &borrowed));
                CHECK(borrowed == expected);
                CHECK((dim ? sys->pad_ay : sys->pad_ax) == axis);
            }
    sys->gm_flg = 0;
    sys->keytype = 0;
    sys->pad_dx = sys->pad_dy = 0;
    for (unsigned tick = 0; tick < 40; ++tick)
    {
        sample(0x6000, 128, 128, 1);
        recvx_game_pad_task();
        const int expected = tick < 31 ? (int)(tick + 1) * 4 : 127;
        CHECK(sys->pad_dx == expected && sys->pad_dy == expected);
    }
    sample(0x9000, 128, 128, 1);
    recvx_game_pad_task();
    CHECK(sys->pad_dx == 0 && sys->pad_dy == 0);
    for (unsigned tick = 0; tick < 40; ++tick)
    {
        sample(0x9000, 128, 128, 1);
        recvx_game_pad_task();
        CHECK(sys->pad_dx == (tick < 32 ? -(int)(tick + 1) * 4 : -128));
    }
    sample(0, 128, 128, 1);
    recvx_game_pad_task();
    CHECK(sys->pad_dx == -64 && sys->pad_dy == -64);
    // Disconnect preserves source's pad_rs and smoothing fields while clearing active state.
    unsigned old_release = sys->pad_rs;
    sample(0, 128, 128, 0);
    recvx_game_pad_task();
    CHECK(!sys->p1per);
    CHECK(!sys->p1per && !sys->pad_on && !sys->pad_oncpy && !sys->pad_ps && !sys->pad_old);
    CHECK(!sys->pad_ax && !sys->pad_ay && !sys->pad_ar && !sys->pad_al);
    CHECK(sys->pad_rs == old_release && sys->pad_dx == -64);
    sys->pad_ps = 0x12345;
    sys->sp_flg = 0;
    sample(0xFFFF, 128, 128, 1);
    recvx_game_pad_task();
    CHECK(sys->pad_on == 0 && sys->pad_ps == 0x12345);
    sys->ss_flg = 0x40000000;
    recvx_game_pad_task();
    CHECK(sys->sp_flg == 0xFFFFFFFF && sys->ss_flg == 0);
    for (unsigned movie = 0; movie < 2; ++movie)
    {
        sys->pad_on = sys->pad_oncpy = 0;
        sys->cb_flg = movie ? 0 : 4;
        sys->tk_flg = movie ? 0x1000 : 0;
        sys->ts_flg = 0;
        recvx_game_pad_task();
        CHECK(sys->pad_on == (reference(0xFFFF, 0) & 0x1188F));
        CHECK(sys->pad_ps == sys->pad_on && sys->pad_oncpy == reference(0xFFFF, 0));
    }
    for (unsigned type = 0; type < 4; ++type)
    {
        recvx_pad_reset();
        *sys = (RecvxTitleSystem){0};
        sys->keytype = (char)type;
        sys->sp_flg = 0x20;
        sys->cb_flg = 4;
        const unsigned skip_mask = type < 3 ? 0x100u : 0x10u;
        sample(0, 128, 128, 1);
        recvx_game_pad_task();
        sample(skip_mask, 128, 128, 1);
        recvx_game_pad_task();
        CHECK(sys->pad_ps & 0x10000u);
        CHECK(recvx_game_skip_request(0, 0, sys->cb_flg, sys->pad_ps) == 0x10000004u);
        sample(skip_mask, 128, 128, 1);
        recvx_game_pad_task();
        CHECK(sys->pad_ps == 0);
        CHECK(recvx_game_skip_request(0, 0, 4, sys->pad_ps) == 4);
        sample(0, 128, 128, 1);
        recvx_game_pad_task();
        sample(skip_mask, 128, 128, 1);
        recvx_game_pad_task();
        CHECK(recvx_game_skip_request(0, 0, 4, sys->pad_ps) == 0x10000004u);
    }
    *sys = saved;
    recvx_pad_reset();
    pd_port = -1;
    printf("{\"game_pad_contracts\":true,\"checks\":%u,\"raw_masks\":262144,\"axis_cases\":1536}\n",
           checks);
    return 1;
}
void recvx_game_pad_required_test(int keytype)
{
    sys->keytype = keytype ? 4 : 0;
    sys->ss_flg = keytype ? 0 : 0x400000;
    sys->sp_flg = 0x20;
    sys->pdm_pd = NULL;
    recvx_game_pad_task();
    recvx_title_required("Game pad guard unexpectedly returned");
}
