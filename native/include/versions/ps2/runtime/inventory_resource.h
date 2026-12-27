#pragma once
#include "versions/ps2/runtime/model_textures.h"

#ifdef __cplusplus
extern "C" {
#endif
typedef struct RecvxInventoryResource {
    unsigned char *data;
    size_t size;
    RecvxEffectRuntimeManifest manifest;
    RecvxEffectPaletteBankSnapshot palettes;
    RecvxModelTexture textures[5]; /* Original S_WORK.subtx[5]. */
    unsigned count;
    RecvxModelTexture quantity_textures[4]; /* Numeric banks6/7/9/10, separate from subtx. */
    unsigned quantity_count;
} RecvxInventoryResource;
/* Sparse source palbuf ownership. Unknown words are never readable colors.
 * Copying validity preserves unobserved source state without inventing zero. */
typedef struct RecvxInventoryPalettes {
    uint32_t words[4096];
    uint8_t known[4096];
    unsigned active;
} RecvxInventoryPalettes;
int recvx_inventory_palettes_merge(RecvxInventoryPalettes *state,
    const RecvxEffectPaletteBankSnapshot *source);
int recvx_inventory_palettes_push(RecvxInventoryPalettes *state,
    const RecvxEffectPaletteBankSnapshot *source);
int recvx_inventory_palettes_pop(RecvxInventoryPalettes *state);
int recvx_inventory_palette_read(const RecvxInventoryPalettes *state,
    unsigned index, uint32_t *color);
/* ITEM texture package ownership (inventory145, typewriter144). UI state,
 * palette backup and GPU acceptance are
 * separate services; this function never signals inventory completion. */
int recvx_inventory_resource_create(const unsigned char *data, size_t size,
    RecvxInventoryResource **output);
void recvx_inventory_resource_destroy(RecvxInventoryResource *resource);
/* Decode texture0 with an explicitly selected embedded numeric CLUT bank.
 * Caller owns returned RGBA; a populated or invalid output is never replaced. */
int recvx_inventory_quantity_texture(const RecvxInventoryResource *resource,
    unsigned bank, RecvxModelTexture *output);
#ifdef __cplusplus
}
#endif
