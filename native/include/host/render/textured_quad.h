#ifndef RECVX_TEXTURED_QUAD_H
#define RECVX_TEXTURED_QUAD_H

#include <stdint.h>

/* Logical screen endpoints, normalized UVs, full-byte ARGB modulation.
 * Local texture indices are resolved by the caller. Greater depth is in front.
 * Alpha blending and clamp/linear sampling are required. No resource owner. */
typedef struct RecvxTexturedQuad {
    float left, top, right, bottom;
    float u0, v0, u1, v1;
    float depth;
    uint32_t argb;
    uint32_t texture;
} RecvxTexturedQuad;

/* Call-scoped view of prepared quads. The caller retains item storage and
 * published textures for the entire submission; no resource ownership. */
typedef struct RecvxTexturedQuadView {
    uint32_t logical_width, logical_height, count;
    const RecvxTexturedQuad *items;
} RecvxTexturedQuadView;

/* Concrete title batch; values are owned, with no borrowed resource pointers. */
typedef struct RecvxTexturedQuadBatch {
    uint32_t logical_width, logical_height, count;
    RecvxTexturedQuad items[10];
} RecvxTexturedQuadBatch;

#endif
