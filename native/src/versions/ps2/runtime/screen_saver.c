#include "versions/ps2/runtime/screen_saver.h"
#include "versions/ps2/runtime/title_state_host.h"
#include <stdio.h>
#include "versions/ps2/runtime/monitor.h"

void recvx_screen_saver_reset(void)
{
}

int recvx_screen_saver_tick(void)
{
    if (!sys) {
        fputs("Screen saver rejected: system owner is null\n", stderr);
        return 0;
    }
    /* Source case 0: no peripheral means the timer increments. The native
     * system field view has no peripheral pointer yet, so this is the exact
     * boot/Opening path. Mode 1/2 drawing and input remain required. */
    if (sys->ssv_md0 != 0) {
        fprintf(stderr,"Screen saver rejected: mode=%u timer=%d pad=0x%04x special=0x%08x "
            "system=0x%08x callback=0x%08x tasks=0x%08x suppressed=0x%08x\n",
            (unsigned)sys->ssv_md0,sys->ssv_tim,(unsigned)sys->ssv_pad,
            sys->sp_flg,sys->ss_flg,sys->cb_flg,sys->tk_flg,sys->ts_flg);
        return 0;
    }
    /* bhSysCallScreenSaver case 0 is a valid idle path.  The source resets
     * the timer on pad motion/button activity; preserve that owner here while
     * keeping mode 1/2 drawing as an explicit required boundary. */
    if (sys->p1per != NULL) {
        if (sys->p1per->on != 0 || sys->p1per->x1 > 48 || sys->p1per->x1 < -48 ||
            sys->p1per->y1 > 48 || sys->p1per->y1 < -48 ||
            ((sys->cb_flg & 4u) && !(sys->cb_flg & 0x40u)) ||
            (sys->player_status_flags & 0x40000u))
            sys->ssv_tim = 0;
        else
            ++sys->ssv_tim;
    } else
        ++sys->ssv_tim;
    if (sys->ssv_tim == 10800)
        fputs("Screen saver threshold reached: bhSetScreenSaver pending\n", stderr);
    return recvx_monitor_countdown_control();
}
