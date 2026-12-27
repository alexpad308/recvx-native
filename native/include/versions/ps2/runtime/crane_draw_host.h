#ifndef RECVX_CRANE_DRAW_HOST_H
#define RECVX_CRANE_DRAW_HOST_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
struct RecvxActorSourceState;
/* Exact value capture of the reached Ps2AddPrim2D input. RGB is the source
 * integer domain: textured <=127, untextured <=255; alpha <=128. */
typedef struct RecvxCraneDrawVertex {
    float stq[3], xyz[3];
    uint32_t rgba[4];
} RecvxCraneDrawVertex;
typedef struct RecvxCraneDrawPacket {
    uint64_t generation, view_serial, draw_serial, slot_epoch, primitive;
    uint32_t texture_stream, texture_slot;
    unsigned count, subdraw, subdraw_count, filter, blend_source, blend_destination;
    RecvxCraneDrawVertex vertices[4];
    unsigned effect_id;
} RecvxCraneDrawPacket;
typedef struct RecvxCraneDrawHost {
    int (*texture)(void *context, unsigned logical_texture, uint32_t *stream,
        uint32_t *slot, uint64_t *token);
    int (*emit)(void *context, uint64_t token, unsigned queue,
        unsigned source_slot, const RecvxCraneDrawPacket *packet);
} RecvxCraneDrawHost;
/* The thermometer is a final-loop screen draw, after the world queues. */
typedef struct RecvxThermometerDraw {
    uint32_t texture_stream, texture_slot;
    unsigned count;
    RecvxCraneDrawVertex quads[6][4];
} RecvxThermometerDraw;
int recvx_thermometer_draw_source(const struct RecvxActorSourceState *state,int texture_number,
    RecvxThermometerDraw *draw);

/* Invoke once at the source custom queue. Queries/presentation never call it.
 * A failure retains accepted packets and the original aspd/jno write prefix. */
int recvx_crane_draw_source(struct RecvxActorSourceState *state,unsigned slot,
    unsigned queue,uint64_t epoch,uint64_t view_serial,uint64_t draw_serial,
    const RecvxCraneDrawHost *host,void *context);
#ifdef __cplusplus
}
#endif
#endif
