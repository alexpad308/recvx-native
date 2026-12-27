#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Ps2SwapDBuff's host service boundary. These are operations, not game tasks.
 * Every service is required. Test doubles must never be installed by the game.
 * Two deterministic VBlank ticks are a bring-up clock, not measured PS2 timing. */
typedef enum RecvxFrameService
{
    RECVX_FRAME_PERIPHERAL,
    RECVX_FRAME_SYNC_PATH,
    RECVX_FRAME_DRAW_OT,
    RECVX_FRAME_CLEAR_OT,
    RECVX_FRAME_EOR,
    RECVX_FRAME_VBLANK,
    RECVX_FRAME_PRESENT,
    RECVX_FRAME_VSYNC,
    RECVX_FRAME_SERVICE_COUNT
} RecvxFrameService;

typedef struct RecvxFrameClock
{
    uint64_t frames;
    uint64_t vblanks;
    unsigned vcount;
    unsigned display_buffer;
    int busy;
    const char *failure;
} RecvxFrameClock;

/* Return nonzero only after the service completed. VBlank callbacks see the
 * incremented counters. Present sees the old buffer; VSync sees the new one
 * and vcount == 0. A failed frame cannot be retried without a session reset. */
typedef int (*RecvxFrameCallback)(void *context, const RecvxFrameClock *clock);
typedef struct RecvxFrameServices
{
    RecvxFrameCallback call[RECVX_FRAME_SERVICE_COUNT];
    void *context;
} RecvxFrameServices;

void recvx_frame_clock_reset(RecvxFrameClock *clock);
const char *recvx_frame_service_name(RecvxFrameService service);
int recvx_frame_tail_step(RecvxFrameClock *clock, const RecvxFrameServices *services);

#ifdef __cplusplus
}
#endif
