#include "versions/ps2/runtime/actor_morph.h"
#include <math.h>
#include <string.h>

typedef struct { float x, y, z, w; } NJS_POINT4;
typedef struct {
    unsigned char ucType, ucAttr;
    unsigned short usSize, usIndexOfs, usIndexMax;
    unsigned char padding[56];
} HDR_PS;

_Static_assert(sizeof(HDR_PS) == 64, "PS2 vertex header is fixed-width");
_Static_assert(sizeof(RecvxActorMorphSaved) == 32, "x64 native MDLSTR2 field view");

static unsigned morph_u16(const unsigned char *p)
{
    return (unsigned)p[0] | (unsigned)p[1] << 8;
}

/* Preserve original integer/float conversions in extracted source only. */
#pragma warning(push)
#pragma warning(disable: 4101 4244)
#include "actor_morph_source.inc"
#pragma warning(pop)

int recvx_actor_morph_event(BH_PWORK *actor, const unsigned char *instruction,
    size_t size, int cnt2, int cnt3, unsigned *source_result)
{
    if (!instruction || !source_result || !size) return RECVX_ACTOR_SOURCE_INVALID;
    const unsigned opcode = instruction[0];
    const size_t width = opcode == 0x4f ? 6u : opcode == 0x84 ? 8u :
        opcode == 0x55 ? 2u : opcode == 0x85 ? 4u : 0u;
    if (!width) return RECVX_ACTOR_SOURCE_REQUIRED;
    if (size < width) return RECVX_ACTOR_SOURCE_INVALID;
    if (opcode == 0x4f || opcode == 0x84) {
        if (instruction[1] > 1u) return RECVX_ACTOR_SOURCE_REQUIRED;
        if (!actor || !actor->mlwP || instruction[3] >= 16u || instruction[4] >= 16u ||
            !actor->mbp[instruction[3]] || !actor->mbp[instruction[4]])
            return RECVX_ACTOR_SOURCE_REQUIRED;
    } else if (actor && cnt3 == 0) return RECVX_ACTOR_SOURCE_INVALID;
    const unsigned char *cursor = instruction;
    unsigned result;
    switch (opcode) {
    case 0x4f: result = source_bhCyoutenHenkeiSet(&cursor, actor, cnt2, cnt3); break;
    case 0x84: result = source_bhCyoutenHenkeiSetEX(&cursor, actor, cnt2, cnt3); break;
    case 0x55: result = source_bhCyoutenHenkeiStart(&cursor, actor, cnt2, cnt3); break;
    default: result = source_bhCyoutenHenkeiStartEX(&cursor, actor, cnt2, cnt3); break;
    }
    *source_result = result;
    return RECVX_ACTOR_SOURCE_OK;
}

static int morph_stream(const NJS_CNK_MODEL *model, size_t *bytes)
{
    if (!model || !model->vlist || model->vlist_size < 64u ||
        (uintptr_t)model->vlist % 4u) return RECVX_ACTOR_SOURCE_REQUIRED;
    const unsigned char *data = (const unsigned char *)model->vlist;
    if (data[0] != 0x33u) return RECVX_ACTOR_SOURCE_REQUIRED;
    const unsigned count = morph_u16(data + 6);
    if (count > 4096u) return RECVX_ACTOR_SOURCE_REQUIRED;
    *bytes = 64u + (size_t)count * 32u;
    if (*bytes > model->vlist_size) return RECVX_ACTOR_SOURCE_INVALID;
    return RECVX_ACTOR_SOURCE_OK;
}

int recvx_actor_morph_required(const BH_PWORK *actor, size_t *required_bytes)
{
    if (!actor || !required_bytes || !actor->mlwP) return RECVX_ACTOR_SOURCE_INVALID;
    size_t total = 0;
    if (actor->mdflg & 2u) {
        if (!actor->obj_a || !actor->obj_b || actor->mlwP->obj_num > 128u ||
            !isfinite(actor->shp_ct)) return RECVX_ACTOR_SOURCE_REQUIRED;
        for (unsigned node = 0; node < actor->mlwP->obj_num; ++node) {
            const NJS_CNK_OBJECT *a = &actor->obj_a[node], *b = &actor->obj_b[node];
            if (!a->model || (a->evalflags & 8u)) continue;
            size_t a_bytes, b_bytes;
            int result = morph_stream(a->model, &a_bytes);
            if (result) return result;
            result = morph_stream(b->model, &b_bytes);
            if (result) return result;
            (void)b_bytes;
            /* Original reserves count*32+76 then always adds 1..64 bytes. */
            size_t amount = a_bytes + 12u;
            total += amount + 64u - (amount & 63u);
        }
    }
    *required_bytes = total;
    return RECVX_ACTOR_SOURCE_OK;
}

int recvx_actor_morph_draw(BH_PWORK *actor, RecvxActorMorphScratch *scratch,
    RecvxActorMorphSubmit submit, void *context)
{
    if (!scratch || !submit || scratch->busy) return RECVX_ACTOR_SOURCE_REQUIRED;
    size_t bytes;
    int result = recvx_actor_morph_required(actor, &bytes);
    if (result) return result;
    if (bytes > scratch->capacity || (bytes && (!scratch->buffer ||
        (uintptr_t)scratch->buffer % 16u))) return RECVX_ACTOR_SOURCE_REQUIRED;
    scratch->busy = 1;
    result = source_morph_draw(scratch, actor, submit, context);
    scratch->busy = 0;
    scratch->cursor = NULL;
    memset(scratch->vertices, 0, sizeof(scratch->vertices));
    memset(scratch->saved, 0, sizeof(scratch->saved));
    return result;
}
