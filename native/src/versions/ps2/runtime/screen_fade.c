#include "versions/ps2/runtime/screen_fade.h"
#include "versions/ps2/runtime/title_state_host.h"
#include <math.h>
#include <stdio.h>

int recvx_screen_fade_color(uint32_t *argb)
{
    if (!argb || !sys) return -1;
    const float channels[] = {sys->fade_an, sys->fade_rn, sys->fade_gn, sys->fade_bn};
    for (unsigned i = 0; i < 4; ++i)
        if (!isfinite(channels[i]) || channels[i] < 0 || channels[i] > 255) return -1;
    *argb = ((uint32_t)channels[0]<<24) | ((uint32_t)channels[1]<<16) |
        ((uint32_t)channels[2]<<8) | (uint32_t)channels[3];
    return sys->fade_an > 0;
}

int recvx_screen_fade_contracts(void)
{
    const RecvxTitleSystem saved = *sys;
    int ok = 1;
    uint32_t argb;
    sys->cb_flg = 0x80400000u;
    sys->fade_an = 255; sys->fade_rn = sys->fade_gn = sys->fade_bn = 0;
    sys->fade_ap = 128; sys->fade_rp = 17; sys->fade_gp = 34; sys->fade_bp = 51;
    bhSetScreenFade(0, 10);
    ok = sys->fade_pbk == 0x80112233u && sys->cb_flg == 0x80400002u &&
        sys->fade_hkn == 11 && sys->fade_ct == 0 && sys->fade_ao == 255;
    const float expected[] = {255,229.5f,204,178.5f,153,127.5f,102,76.5f,51,0};
    for (unsigned i = 0; i < 10; ++i) {
        bhControlScreenFade();
        ok = ok && sys->fade_an == expected[i] && sys->fade_ct == (float)(i+1) &&
            (sys->cb_flg & 2u) == (i == 9 ? 0u : 2u) &&
            recvx_screen_fade_color(&argb) == (i == 9 ? 0 : 1) &&
            argb == ((uint32_t)expected[i]<<24);
    }
    ok = ok && sys->cb_flg == 0x80400000u;
    bhSetScreenFade(0xff804020u, 4);
    bhControlScreenFade(); bhControlScreenFade();
    ok = ok && sys->fade_an == 63.75f && sys->fade_rn == 32;
    bhSetScreenFade(0x4004080cu, 1);
    ok = ok && sys->fade_ao == 63.75f && sys->fade_ro == 32 && sys->fade_pbk == 0xff804020u;
    bhControlScreenFade();
    ok = ok && recvx_screen_fade_color(&argb) == 1 && argb == 0x4004080cu && !(sys->cb_flg & 2u);
    for (int duration = -1; duration <= 0; ++duration) {
        bhSetScreenFade(0, (float)duration); bhControlScreenFade();
        ok = ok && sys->fade_hkn == 1 && recvx_screen_fade_color(&argb) == 0 && argb == 0;
    }
    sys->fade_an = sys->fade_ap = 0;
    sys->fade_rn = sys->fade_rp = 0;
    sys->fade_gn = sys->fade_gp = 0;
    sys->fade_bn = sys->fade_bp = 0;
    bhSetScreenFade(0xff000000u, 5.0f);
    for (unsigned tick = 0; tick < 5; ++tick) bhControlScreenFade();
    ok = ok && sys->fade_pbk == 0 && sys->fade_an == 255 && !(sys->cb_flg & 2u);
    const uint32_t callback_before_close = sys->cb_flg;
    bhSetScreenFade(sys->fade_pbk, 3.0f);
    const float close_alpha[] = {255, 170, 0};
    for (unsigned tick = 0; tick < 3; ++tick) {
        bhControlScreenFade();
        ok = ok && sys->fade_an == close_alpha[tick] &&
            recvx_screen_fade_color(&argb) == (tick == 2 ? 0 : 1);
    }
    ok = ok && sys->cb_flg == callback_before_close && sys->fade_ap == 0;
    sys->fade_an = NAN; argb = 0x12345678;
    ok = ok && recvx_screen_fade_color(&argb) == -1 && argb == 0x12345678;
    *sys = saved;
    fprintf(stderr, "Gameplay fade source timing/retarget/flags/color contracts=%s\n", ok ? "pass" : "fail");
    return ok;
}
