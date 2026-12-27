#include "versions/ps2/content/texture.h"
#include <stdlib.h>
#include <string.h>

int recvx_decode_indexed(const unsigned char *indices, size_t index_size, const unsigned char *clut,
                         size_t clut_size, unsigned bits, uint32_t width, uint32_t height,
                         unsigned char *rgba, size_t rgba_size)
{
    uint64_t count = (uint64_t)width * height;
    if (!indices || !clut || !rgba || !width || !height || (bits != 4 && bits != 8) ||
        count > SIZE_MAX / 4 || rgba_size != count * 4 ||
        index_size != (bits == 4 ? (count + 1) / 2 : count) ||
        clut_size != (bits == 4 ? 128u : 1024u))
        return 0;
    unsigned char palette[256][4];
    unsigned colors = bits == 4 ? 16u : 256u;
    for (unsigned i = 0; i < colors; i++)
    {
        /* ps2_texture.c::ClutCopy/ClutCopy256. No host struct overlay. */
        unsigned source =
            bits == 4 ? i + (i >= 8 ? 8 : 0) : (i & ~24u) | ((i & 8u) << 1) | ((i & 16u) >> 1);
        memcpy(palette[i], clut + source * 4, 4);
        /* adv.c::SetPvrInfo sets PictFormat=0 before Ps2CheckTextureAlpha.
         * isVQ(0)
         * chooses the branch that only applies Ps2AlphaIsHalf for
         * OrgColorType=6. In
         * this path opaque black must stay opaque. */
        unsigned a = palette[i][3];
        a = (a + 1) / 2;
        palette[i][3] = (unsigned char)((a * 255 + 64) / 128);
    }
    for (size_t i = 0; i < (size_t)count; i++)
    {
        unsigned index = bits == 4 ? (indices[i / 2] >> ((i & 1) * 4)) & 15 : indices[i];
        memcpy(rgba + i * 4, palette[index], 4);
    }
    return 1;
}

static int decode_adv(RecvxDisc *disc, RecvxRange title, RecvxImage *image, unsigned format)
{
    unsigned char header[176];
    unsigned char *data = NULL;
    const RecvxTextureInfo *info = &image->info;
    if (!recvx_disc_read(disc, title, info->texture_offset, header, sizeof(header)))
        return 0;
    /* Only the pristine title variant proven against the pinned disc. Other
     * color formats, palettes, mipmaps or already-mutated buffers must fail. */
    if (header[12] != 6 || header[14] || header[15] ||
        header[144] != format || header[146] != 3 ||
        info->clut_size != (info->image_type == 4 ? 128u : 1024u) ||
        (uint64_t)info->width * info->height > 16u * 1024u * 1024u)
    {
        snprintf(disc->error, sizeof(disc->error), "Unsupported title color/layout variant");
        return 0;
    }
    size_t data_size = (size_t)info->image_size + info->clut_size;
    image->size = (size_t)info->width * info->height * 4;
    data = malloc(data_size);
    image->rgba = malloc(image->size);
    if (!data || !image->rgba)
    {
        snprintf(disc->error, sizeof(disc->error), "Title decode allocation failed");
        goto error;
    }
    if (!recvx_disc_read(disc, title, (uint64_t)info->texture_offset + 256, data, data_size))
        goto error;
    /* Original disk indices are row-major. Ps2PxlconvCheck/Conv4to32 arrange
     * them for the
     * alternate GS upload path later, in the mutable runtime
     * copy. Applying that
     * rearrangement to host sampling would scramble them. */
    if (!recvx_decode_indexed(data, info->image_size, data + info->image_size, info->clut_size,
                              info->image_type == 4 ? 4 : 8, info->width, info->height, image->rgba,
                              image->size))
    {
        snprintf(disc->error, sizeof(disc->error), "Invalid title indexed pixel data");
        goto error;
    }
    free(data);
    return 1;
error:
    free(data);
    recvx_image_free(image);
    return 0;
}

int recvx_title_decode(RecvxDisc *disc, RecvxRange title, uint32_t resource_id, RecvxImage *image)
{
    memset(image, 0, sizeof(*image));
    return recvx_title_texture(disc, title, resource_id, &image->info) &&
           decode_adv(disc, title, image, image->info.image_type == 4 ? 6u : 7u);
}

int recvx_startup_decode(RecvxDisc *disc, RecvxRange entry, unsigned page, RecvxImage *image)
{
    memset(image, 0, sizeof(*image));
    if (!recvx_startup_texture(disc, entry, page, &image->info)) return 0;
    if (image->info.width != 1024 || image->info.height != 512 ||
        image->info.image_type != (page == 1 ? 4 : 5)) {
        snprintf(disc->error, sizeof(disc->error), "Unsupported startup picture");
        return 0;
    }
    return decode_adv(disc, entry, image, page == 1 ? 5u : 7u);
}

void recvx_image_free(RecvxImage *image)
{
    free(image->rgba);
    memset(image, 0, sizeof(*image));
}
