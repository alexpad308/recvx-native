#ifndef RECVX_PS2_ACTOR_MORPH_H
#define RECVX_PS2_ACTOR_MORPH_H

#include "versions/ps2/runtime/actor_graph.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Native-only scratch, never serialized. PS2 MDLSTR2=0x14; x64=0x20.
 * The caller owns the bounded buffer for the duration of one synchronous draw.
 * No gameplay state or persistent vertex copy is owned by this workspace. */
typedef struct RecvxActorMorphSaved {
    float pos[3];
    int *vlist;
    short *plist;
} RecvxActorMorphSaved;

typedef struct RecvxActorMorphScratch {
    RecvxActorMorphSaved saved[128];
    int *vertices[128];
    unsigned char *buffer, *cursor;
    size_t capacity;
    unsigned busy;
} RecvxActorMorphScratch;

typedef int (*RecvxActorMorphSubmit)(void *context, BH_PWORK *actor);

/* Target identity/model lifetime is checked by the room owner before borrowing
 * this leaf. Start with NULL work retains the original advance-and-yield.
 * Source return value (continue/yield) is separate from admission result.
 * Production room events use this leaf after room-owner admission; the leaf
 * itself does not establish allocation spans or model/generation ownership. */
int recvx_actor_morph_event(BH_PWORK *actor, const unsigned char *instruction,
    size_t size, int cnt2, int cnt3, unsigned *source_result);

/* Runs the complete original push/calc/put/pop scope. Caller has already run
 * draw admission and CalcModel; this function never recalculates matrices.
 * Submission is synchronous and restoration occurs even after callback failure.
 * Only bounded PS2 0x33 float4 position/normal streams are admitted here.
 * required_bytes is available without allocating a second gameplay owner. */
int recvx_actor_morph_required(const BH_PWORK *actor, size_t *required_bytes);
int recvx_actor_morph_draw(BH_PWORK *actor, RecvxActorMorphScratch *scratch,
    RecvxActorMorphSubmit submit, void *context);

#ifdef __cplusplus
}
#endif

#endif
