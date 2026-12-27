#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Host-owned values, never a SYS_WORK disk overlay. Mode bytes correspond to
 * the PS2 little-endian word but are packed explicitly by the native caller. */
typedef struct RecvxMonitorQueue
{
    uint32_t entries[8];
    uint32_t active;
    unsigned count;
    unsigned dispatching;
} RecvxMonitorQueue;

/* Source Monitor prelude. A full queue retains pending unchanged and still
 * dispatches its head. Nested begin and corrupt count fail without mutation. */
int recvx_monitor_queue_begin(RecvxMonitorQueue *queue, uint32_t *pending);
/* Source epilogue. Only low mode byte zero completes/pops a request; a submode
 * transition remains at the head until the following task tick. */
int recvx_monitor_queue_finish(RecvxMonitorQueue *queue, uint32_t mode);

#ifdef __cplusplus
}
#endif
