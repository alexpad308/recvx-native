#pragma once
#include <stddef.h>
#include <stdint.h>
#include "host/disc/disc.h"
#include "versions/ps2/runtime/room_resource.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct RecvxRoomPrefetch RecvxRoomPrefetch;
typedef struct RecvxRoomPrefetchLight {
    float position[3];
    float rgb[3];
    float near_range, far_range;
    uint32_t source, flags;
} RecvxRoomPrefetchLight;
RecvxRoomPrefetch *recvx_room_prefetch_create(RecvxDisc *disc);
void recvx_room_prefetch_destroy(RecvxRoomPrefetch *state);
/* Immutable RDX bytes only. Never initialize actors, events, audio or GPU work.
 * Demand reads preserve the canonical 64 MiB expansion/parse failure contract. */
int recvx_room_prefetch_read(RecvxRoomPrefetch *state,unsigned entry,
    unsigned char **expanded,size_t *size,unsigned *compressed_size,char *error,size_t error_size);
/* Monitor demand owns immutable input separately from expansion. Request may
 * borrow a cache result by copying it; no gameplay/GPU state is published.
 * Expand is idempotent and returns a borrowed span until take/destroy.
 * Destroy outstanding demands before their prefetch owner. */
typedef struct RecvxRoomDemand RecvxRoomDemand;
/* Canonical bounded AFS extent; a speculative cache cannot supply file size. */
int recvx_room_prefetch_entry_size(RecvxRoomPrefetch *state,unsigned entry,unsigned *size,
    char *error,size_t error_size);
unsigned recvx_room_demand_source_size(const RecvxRoomDemand *demand);
RecvxRoomDemand *recvx_room_demand_request(RecvxRoomPrefetch *state,unsigned entry,
    char *error,size_t error_size);
/* Production Monitor transport: request once, shared ADXF service pumps it.
 * Status: 1 pending, 0 accepted bytes/cache hit, -1 sticky failure. No pump.
 * Destroy Stop/Close precedes buffer release; retain failed demands until retire. */
RecvxRoomDemand *recvx_room_demand_request_async(RecvxRoomPrefetch *state,unsigned entry,
    char *error,size_t error_size);
/* Initial checkpoint only. Same ownership, larger per-request ADXF budget. */
RecvxRoomDemand *recvx_room_demand_request_checkpoint(RecvxRoomPrefetch *state,unsigned entry,
    char *error,size_t error_size);
int recvx_room_demand_waiting(const RecvxRoomDemand *demand);
int recvx_room_demand_read_status(RecvxRoomDemand *demand,char *error,size_t error_size);
int recvx_room_demand_expand(RecvxRoomDemand *demand,unsigned char **expanded,
    size_t *size,unsigned *compressed_size,char *error,size_t error_size);
int recvx_room_demand_is_duel(const RecvxRoomDemand *demand);
unsigned char *recvx_room_demand_take(RecvxRoomDemand *demand);
void recvx_room_demand_destroy(RecvxRoomDemand *demand);
/* At most four neighboring entries, breadth first to depth two. Each pump
 * reads at most 64 KiB on the disc owner; one worker expands isolated bytes.
 * Cache: 32 MiB of vector capacity, four entries, plus bounded worker/input
 * staging. Speculative failures never replace demand reads. */
void recvx_room_prefetch_seed(RecvxRoomPrefetch *state,const RecvxRoomResourceView *room,
    unsigned stage,unsigned number,unsigned room_case);
void recvx_room_prefetch_pump(RecvxRoomPrefetch *state);
/* Read-only light candidates prepared from an immutable cached RDX entry.
 * The returned span belongs to the prefetch cache entry and may be retired by
 * cache eviction or a new seed; it never publishes gameplay or GPU state. */
int recvx_room_prefetch_light_summary(RecvxRoomPrefetch *state, unsigned entry,
    const RecvxRoomPrefetchLight **lights, unsigned *count);
typedef struct RecvxRoomPrefetchStats {
    uint64_t hits,misses,prepared,discarded,pump_bytes,retained_bytes;
    unsigned entries,pending,working;
} RecvxRoomPrefetchStats;
void recvx_room_prefetch_stats(RecvxRoomPrefetch *state,RecvxRoomPrefetchStats *stats);
#ifdef __cplusplus
}
#endif
