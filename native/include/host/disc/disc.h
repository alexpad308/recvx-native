#ifndef RECVX_DISC_H
#define RECVX_DISC_H

#include <stdint.h>
#include <stdio.h>
#include <wchar.h>

#ifdef __cplusplus
extern "C"
{
#endif

    /* Immutable byte ranges, never PS2 runtime structs or host pointer overlays. */
    typedef struct RecvxRange
    {
        uint64_t offset;
        uint64_t size;
    } RecvxRange;

    typedef struct RecvxDisc
    {
        FILE *file;
        const unsigned char *memory;      /* Optional borrowed bounded in-memory content view. */
        struct RecvxDirectory *directory; /* Owned extracted-disc backend, if selected. */
        uint64_t size;
        uint64_t volume_size;
        RecvxRange root;
        char error[192];
    } RecvxDisc;

    typedef struct RecvxAfs
    {
        RecvxRange file;
        uint32_t count;
    } RecvxAfs;

    typedef struct RecvxTextureInfo
    {
        uint32_t resource_id;
        uint32_t resource_offset;
        uint32_t texture_offset;
        uint32_t global_index;
        uint32_t image_size;
        uint32_t clut_size;
        uint16_t width;
        uint16_t height;
        uint16_t clut_colors;
        uint8_t image_type;
    } RecvxTextureInfo;

    int recvx_disc_open(RecvxDisc *disc, const wchar_t *path);
    int recvx_content_view(RecvxDisc *view, const void *bytes, size_t size);
    void recvx_disc_close(RecvxDisc *disc);
    int recvx_disc_find(RecvxDisc *disc, const char *path, RecvxRange *result);
    int recvx_disc_read(RecvxDisc *disc, RecvxRange range, uint64_t offset, void *data,
                        size_t size);
    int recvx_afs_open(RecvxDisc *disc, RecvxRange range, RecvxAfs *archive);
    int recvx_afs_entry(RecvxDisc *disc, const RecvxAfs *archive, uint32_t index,
                        RecvxRange *entry);
    int recvx_startup_texture(RecvxDisc *disc, RecvxRange entry, unsigned page, RecvxTextureInfo *info);
    /* ADV.AFS entry 2, resources 0 and 2, as consumed by Adv_BioCvTitle.
     * Header validation only: does not decode pixels, relocate or mutate data. */
    int recvx_title_texture(RecvxDisc *disc, RecvxRange title, uint32_t resource_id,
                            RecvxTextureInfo *info);

#ifdef __cplusplus
}
#endif

#endif
