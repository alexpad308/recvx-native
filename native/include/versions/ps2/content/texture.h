#ifndef RECVX_TEXTURE_H
#define RECVX_TEXTURE_H

#include "host/disc/disc.h"

#ifdef __cplusplus
extern "C"
{
#endif

    typedef struct RecvxImage
    {
        RecvxTextureInfo info;
        unsigned char *rgba;
        size_t size;
    } RecvxImage;

    /* Disk TIM2 indexed colors only, before Ps2CheckTextureAlpha mutates the data.
     * RGBA8 is straight alpha. GS alpha 0..128 is normalized to 0..255 for export.
     * Not a general TIM2 decoder or an implementation of render blending/state. */
    int recvx_decode_indexed(const unsigned char *indices, size_t index_size,
                             const unsigned char *clut, size_t clut_size, unsigned bits,
                             uint32_t width, uint32_t height, unsigned char *rgba,
                             size_t rgba_size);
    int recvx_startup_decode(RecvxDisc *disc, RecvxRange entry, unsigned page, RecvxImage *image);
    int recvx_title_decode(RecvxDisc *disc, RecvxRange title, uint32_t resource_id,
                           RecvxImage *image);
    void recvx_image_free(RecvxImage *image);

#ifdef __cplusplus
}
#endif

#endif
