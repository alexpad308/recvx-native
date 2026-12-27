#ifndef RECVX_SCREEN_DRAW_HOST_H
#define RECVX_SCREEN_DRAW_HOST_H

#include <stdint.h>
#include "versions/ps2/runtime/effect_runtime.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Exact scalar words produced by the PS2 H primitive, before GS/VU packing.
 * RGBA is an integer packet word, not a normalized float color. */
typedef struct RecvxScreenDrawPacketVertex {
    float stq[4];
    uint32_t rgba[4];
    float xyzf[4];
} RecvxScreenDrawPacketVertex;

typedef struct RecvxScreenDrawPacket {
    RecvxScreenDrawPacketVertex vertices[32];
    uint64_t primitive;
    uint32_t global_index, fog_rgb;
    unsigned count, emitted, fog_set, texture_accepted, fog_restored;
} RecvxScreenDrawPacket;

/* A zero return accepts each reached source service. These are call-scoped
 * borrows; a service must retain its own accepted prefix on later refusal. */
typedef struct RecvxScreenDrawServices {
    int (*set_fog_rgb)(void *context, uint32_t red, uint32_t green, uint32_t blue);
    int (*load_global_index)(void *context, uint32_t global_index);
    int (*restore_fog)(void *context);
    /* Required at the original AddPrim point, before fog restoration.
     * Refusal retains the emitted raw packet and any accepted GPU prefix. */
    int (*emit_packet)(void *context, const RecvxScreenDrawPacket *packet);
} RecvxScreenDrawServices;

/* One original H strip: count 1..32 and flag 0/1. The signed texture argument
 * reaches the original unsigned global-index service as its 32-bit bit pattern.
 * Returns 0 accepted, -1 malformed call, -2 reached required service/numeric
 * boundary. Output records accepted prefixes even if fog restore fails after
 * emission. Device submission belongs to emit_packet; this facade owns no
 * resource or persistent source state. */
int recvx_screen_draw_source(const RecvxScreenVertex *polygon, int count,
    int texture, int flag, const RecvxScreenDrawServices *services, void *context,
    RecvxScreenDrawPacket *packet, const char **reason);

#ifdef __cplusplus
}
#endif
#endif
