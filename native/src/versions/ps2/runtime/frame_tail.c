#include "versions/ps2/runtime/frame_tail.h"
#include <string.h>

void recvx_frame_clock_reset(RecvxFrameClock *clock)
{
    memset(clock, 0, sizeof(*clock));
}

const char *recvx_frame_service_name(RecvxFrameService service)
{
    static const char *const names[RECVX_FRAME_SERVICE_COUNT] = {
        "pdGetPeripheral", "SyncPath", "Ps2DrawOTag", "Ps2ClearOT",
        "EorFunc", "vsync_func", "PS2_swap/sceGsSwapDBuffDc", "VsyncFunc"};
    return service < RECVX_FRAME_SERVICE_COUNT && service >= 0 ? names[service]
                                                             : "invalid frame service";
}

static int invoke(RecvxFrameClock *clock, const RecvxFrameServices *services,
                  RecvxFrameService service)
{
    if (!services || !services->call[service])
    {
        clock->failure = recvx_frame_service_name(service);
        return 0;
    }
    if (!services->call[service](services->context, clock))
    {
        if (!clock->failure)
            clock->failure = recvx_frame_service_name(service);
        return 0;
    }
    return clock->failure == NULL;
}

int recvx_frame_tail_step(RecvxFrameClock *clock, const RecvxFrameServices *services)
{
    /* A callback may attempt recursion. Latch it even if the callback ignores
     * the nested failure, so no later service or successful frame can follow. */
    if (clock->failure)
        return 0;
    if (clock->busy)
    {
        clock->failure = "recursive PS2_jikken";
        return 0;
    }
    clock->busy = 1;
    if (clock->frames == UINT64_MAX || clock->vblanks > UINT64_MAX - 2)
    {
        clock->failure = "frame clock overflow";
        goto done;
    }
    /* Pinned ps2_dummy.c::PS2_jikken and ps2_NaSystem.c::Ps2SwapDBuff.
     * SyncPath occurs twice; ClearOT precedes EOR. Do not collapse/reorder. */
    if (!invoke(clock, services, RECVX_FRAME_PERIPHERAL) ||
        !invoke(clock, services, RECVX_FRAME_SYNC_PATH) ||
        !invoke(clock, services, RECVX_FRAME_DRAW_OT) ||
        !invoke(clock, services, RECVX_FRAME_CLEAR_OT) ||
        !invoke(clock, services, RECVX_FRAME_SYNC_PATH) ||
        !invoke(clock, services, RECVX_FRAME_EOR))
        goto done;

    /* Deterministic replacement for the interrupt-backed wait. The interrupt
     * vsync_func and registered VsyncFunc are distinct: sound synchronization
     * belongs to the once/frame VsyncFunc after swap, not either VBlank. */
    while (clock->vcount < 2)
    {
        if (!services || !services->call[RECVX_FRAME_VBLANK])
        {
            clock->failure = recvx_frame_service_name(RECVX_FRAME_VBLANK);
            goto done;
        }
        ++clock->vcount;
        ++clock->vblanks;
        if (!invoke(clock, services, RECVX_FRAME_VBLANK))
            goto done;
    }
    if (!invoke(clock, services, RECVX_FRAME_PRESENT))
        goto done;
    clock->display_buffer = (clock->display_buffer + 1) & 1;
    clock->vcount = 0;
    /* SR_CU0 printf/reset: safe no-op for host execution; it only diagnoses
     * a PS2 hardware performance counter. Host counters above stay observable. */
    if (!invoke(clock, services, RECVX_FRAME_VSYNC))
        goto done;
    ++clock->frames;
done:
    clock->busy = 0;
    return clock->failure == NULL;
}
