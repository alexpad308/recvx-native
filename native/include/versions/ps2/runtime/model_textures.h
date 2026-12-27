#pragma once
#include "versions/ps2/runtime/room_resource.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct RecvxModelTexture
{
    RecvxTim2View info;
    unsigned char *rgba;
    size_t rgba_size;
    uint8_t address_mode; /* RecvxTextureAddressMode; default clamp. */
} RecvxModelTexture;

/* Bounded TIM2-only bhSetMemPvpTexture lane. Output stays untouched on
 * failure. PLI/palette-bank commands require a separate supported service.
 * Source -1 is a code terminator; no payload size is followed after it. */
int recvx_model_textures_create(const RecvxMldBlockView *model,
    const unsigned char *data, size_t size, uint32_t offset, uint32_t bytes,
    RecvxModelTexture **textures, uint32_t *count, char *error, size_t error_size);
void recvx_model_textures_destroy(RecvxModelTexture *textures, uint32_t count);

#ifdef __cplusplus
}
#endif
