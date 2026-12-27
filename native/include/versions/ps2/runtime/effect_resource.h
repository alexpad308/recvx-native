#ifndef RECVX_EFFECT_RESOURCE_H
#define RECVX_EFFECT_RESOURCE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

    enum RecvxEffectResourceError
    {
        RECVX_EFFECT_OK = 0,
        RECVX_EFFECT_BAD_ARGUMENT = 1,
        RECVX_EFFECT_TRUNCATED = 2,
        RECVX_EFFECT_BAD_MAGIC = 3,
        RECVX_EFFECT_BAD_HEADER = 4,
        RECVX_EFFECT_BAD_OFFSET = 5,
        RECVX_EFFECT_BAD_OBJECT = 6,
        RECVX_EFFECT_BAD_CHUNK = 7,
    };

    /* SYSTEM effect 1 includes modifier meshes with 32 and 62 faces. */
    enum { RECVX_MODIFIER_MAX_PLANES = 64 };

    /* PS2 TIM2 ClampFlag projected to the native sampler contract. */
    typedef enum RecvxTextureAddressMode
    {
        RECVX_TEXTURE_ADDRESS_CLAMP = 0,
        RECVX_TEXTURE_ADDRESS_REPEAT = 1,
    } RecvxTextureAddressMode;

    typedef struct RecvxMldObjectView
    {
        uint32_t eval_flags;
        uint32_t model_offset;
        uint32_t child_offset;
        uint32_t sibling_offset;
    } RecvxMldObjectView;

    typedef struct RecvxCnkModelView
    {
        uint32_t vlist_offset;
        uint32_t plist_offset;
        float center_x;
        float center_y;
        float center_z;
        float radius;
        uint8_t relative_data;
    } RecvxCnkModelView;

    typedef struct RecvxMldBlockView
    {
        const unsigned char *data;
        size_t size;
        uint8_t status;
        uint16_t object_count;
        uint32_t texture_offset;
        uint32_t object_offset;
    } RecvxMldBlockView;

    typedef struct RecvxTextureChunkView
    {
        const unsigned char *header;
        const unsigned char *payload;
        size_t offset;
        uint32_t code;
        uint32_t size;
    } RecvxTextureChunkView;

    typedef struct RecvxTim2View
    {
        uint32_t global_index;
        uint32_t total_size;
        uint32_t image_size;
        uint32_t clut_size;
        uint16_t header_size;
        uint16_t clut_colors;
        uint8_t pict_format;
        uint8_t org_color_type;
        uint8_t clut_type;
        uint8_t image_type;
        uint16_t width;
        uint16_t height;
        size_t image_offset;
        size_t clut_offset;
    } RecvxTim2View;

    typedef struct RecvxCnkChunkView
    {
        size_t offset;
        uint8_t opcode;
        uint8_t head_bits;
        uint16_t size_units;
        size_t step_bytes;
        uint8_t terminator;
    } RecvxCnkChunkView;

    typedef struct RecvxPaletteDescriptorView
    {
        uint32_t descriptor;
        uint32_t value;
        uint8_t flag;
        uint8_t bank;
        uint16_t offset;
    } RecvxPaletteDescriptorView;

    int recvx_effect_parse_mld(const unsigned char *data, size_t size,
                               RecvxMldBlockView *view);
    int recvx_effect_mld_object(const RecvxMldBlockView *block, uint32_t index,
                                RecvxMldObjectView *object);
    int recvx_effect_mld_model(const RecvxMldBlockView *block,
                               const RecvxMldObjectView *object,
                               RecvxCnkModelView *model);
    int recvx_effect_walk_chunk(const unsigned char *data, size_t size, size_t offset,
                                RecvxTextureChunkView *chunk, size_t *next_offset);
    int recvx_effect_parse_tim2(const RecvxTextureChunkView *chunk, RecvxTim2View *view);
    int recvx_effect_decode_indexed_first_palette(const RecvxTextureChunkView *chunk,
                                                  const RecvxTim2View *view,
                                                  unsigned char *rgba, size_t rgba_size);
    int recvx_effect_decode_indexed_palette(const RecvxTextureChunkView *chunk,
                                            const RecvxTim2View *view, size_t palette_index,
                                            unsigned char *rgba, size_t rgba_size);
    int recvx_effect_walk_cnk(const unsigned char *data, size_t size, size_t offset,
                              RecvxCnkChunkView *chunk, size_t *next_offset);
    int recvx_effect_parse_pli(const RecvxTextureChunkView *chunk,
                               RecvxPaletteDescriptorView *descriptors, size_t capacity,
                               size_t *count);
    const char *recvx_effect_error_name(int error);

#ifdef __cplusplus
}
#endif

#endif
