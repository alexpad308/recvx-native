#include "versions/ps2/runtime/effect_resource.h"

#include <string.h>

static uint16_t read_u16(const unsigned char *data)
{
    return (uint16_t)data[0] | (uint16_t)((uint16_t)data[1] << 8);
}

static uint32_t read_u32(const unsigned char *data)
{
    return (uint32_t)data[0] | ((uint32_t)data[1] << 8) | ((uint32_t)data[2] << 16) |
           ((uint32_t)data[3] << 24);
}

static float read_float(const unsigned char *data)
{
    uint32_t bits = read_u32(data);
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static int relative_range_ok(uint32_t offset, size_t bytes, size_t block_size)
{
    return offset != UINT32_MAX && (size_t)offset <= block_size && bytes <= block_size - offset;
}

int recvx_effect_parse_mld(const unsigned char *data, size_t size, RecvxMldBlockView *view)
{
    uint16_t data_top;
    uint16_t object_count;
    uint32_t texture_offset;
    uint32_t object_offset;

    if (!data || !view)
        return RECVX_EFFECT_BAD_ARGUMENT;
    if (size < 16)
        return RECVX_EFFECT_TRUNCATED;
    if (memcmp(data, "MDL", 3) != 0)
        return RECVX_EFFECT_BAD_MAGIC;

    data_top = read_u16(data + 4);
    object_count = read_u16(data + 6);
    texture_offset = read_u32(data + 8);
    object_offset = read_u32(data + 12);
    if (data_top != 0x10)
        return RECVX_EFFECT_BAD_HEADER;
    if (object_offset != UINT32_MAX && object_offset > size - data_top)
        return RECVX_EFFECT_BAD_OFFSET;
    if (texture_offset != UINT32_MAX && texture_offset > size - data_top)
        return RECVX_EFFECT_BAD_OFFSET;

    view->data = data;
    view->size = size;
    view->status = data[3];
    view->object_count = object_count;
    view->texture_offset = texture_offset;
    view->object_offset = object_offset;
    if (object_offset != UINT32_MAX &&
        (size_t)object_count > (size - data_top - object_offset) / 0x34u)
        return RECVX_EFFECT_BAD_OBJECT;
    return RECVX_EFFECT_OK;
}

int recvx_effect_mld_object(const RecvxMldBlockView *block, uint32_t index,
                            RecvxMldObjectView *object)
{
    const unsigned char *raw;
    if (!block || !object)
        return RECVX_EFFECT_BAD_ARGUMENT;
    if (index >= block->object_count || block->object_offset == UINT32_MAX)
        return RECVX_EFFECT_BAD_OBJECT;
    raw = block->data + 0x10u + (size_t)block->object_offset + (size_t)index * 0x34u;
    object->eval_flags = read_u32(raw);
    object->model_offset = read_u32(raw + 4);
    object->child_offset = read_u32(raw + 0x2C);
    object->sibling_offset = read_u32(raw + 0x30);
    if (object->model_offset != UINT32_MAX &&
        !relative_range_ok(object->model_offset, 4, block->size - 0x10u))
        return RECVX_EFFECT_BAD_OBJECT;
    if (object->child_offset != UINT32_MAX &&
        !relative_range_ok(object->child_offset, 4, block->size - 0x10u))
        return RECVX_EFFECT_BAD_OBJECT;
    if (object->sibling_offset != UINT32_MAX &&
        !relative_range_ok(object->sibling_offset, 4, block->size - 0x10u))
        return RECVX_EFFECT_BAD_OBJECT;
    return RECVX_EFFECT_OK;
}

int recvx_effect_mld_model(const RecvxMldBlockView *block,
                           const RecvxMldObjectView *object,
                           RecvxCnkModelView *model)
{
    const unsigned char *raw;
    uint32_t radius_bits;
    int relative;
    if (!block || !object || !model)
        return RECVX_EFFECT_BAD_ARGUMENT;
    if (object->model_offset == UINT32_MAX ||
        !relative_range_ok(object->model_offset, 24, block->size - 0x10u))
        return RECVX_EFFECT_BAD_OBJECT;
    raw = block->data + 0x10u + object->model_offset;
    radius_bits = read_u32(raw + 20);
    relative = (radius_bits & 0x80000000u) != 0;
    model->vlist_offset = read_u32(raw);
    model->plist_offset = read_u32(raw + 4);
    model->center_x = read_float(raw + 8);
    model->center_y = read_float(raw + 12);
    model->center_z = read_float(raw + 16);
    model->radius = read_float(raw + 20);
    model->relative_data = (uint8_t)relative;
    if (relative)
    {
        if (model->vlist_offset != UINT32_MAX &&
            !relative_range_ok(model->vlist_offset, 4, block->size - 0x10u))
            return RECVX_EFFECT_BAD_OBJECT;
        if (model->plist_offset != UINT32_MAX &&
            !relative_range_ok(model->plist_offset, 2, block->size - 0x10u))
            return RECVX_EFFECT_BAD_OBJECT;
        if (model->radius < 0.0f)
            model->radius = -model->radius;
    }
    return RECVX_EFFECT_OK;
}

int recvx_effect_walk_chunk(const unsigned char *data, size_t size, size_t offset,
                            RecvxTextureChunkView *chunk, size_t *next_offset)
{
    uint32_t payload_size;
    size_t payload_offset;
    if (!data || !chunk || !next_offset)
        return RECVX_EFFECT_BAD_ARGUMENT;
    if (offset > size || size - offset < 32)
        return RECVX_EFFECT_TRUNCATED;
    payload_size = read_u32(data + offset + 4);
    payload_offset = offset + 32;
    if ((size_t)payload_size > size - payload_offset)
        return RECVX_EFFECT_BAD_CHUNK;
    chunk->header = data + offset;
    chunk->payload = data + payload_offset;
    chunk->offset = offset;
    chunk->code = read_u32(data + offset);
    chunk->size = payload_size;
    *next_offset = payload_offset + payload_size;
    return RECVX_EFFECT_OK;
}

int recvx_effect_parse_tim2(const RecvxTextureChunkView *chunk, RecvxTim2View *view)
{
    const unsigned char *data;
    if (!chunk || !view)
        return RECVX_EFFECT_BAD_ARGUMENT;
    if (chunk->code != 0x324D4954u || chunk->size < 0x98u)
        return RECVX_EFFECT_BAD_CHUNK;
    data = chunk->payload;
    if (memcmp(data, "TIM2", 4) != 0)
        return RECVX_EFFECT_BAD_CHUNK;
    view->global_index = read_u32(data + 8);
    view->total_size = read_u32(data + 0x80);
    view->clut_size = read_u32(data + 0x84);
    view->image_size = read_u32(data + 0x88);
    view->header_size = read_u16(data + 0x8C);
    view->clut_colors = read_u16(data + 0x8E);
    view->pict_format = data[0x90];
    view->org_color_type = data[0x0C];
    view->clut_type = data[0x92];
    view->image_type = data[0x93];
    view->width = read_u16(data + 0x94);
    view->height = read_u16(data + 0x96);
    if (view->header_size < 0x80u || view->total_size > chunk->size - 0x80u ||
        view->image_size > view->total_size ||
        view->clut_size > view->total_size ||
        (uint64_t)view->header_size + view->image_size + view->clut_size > view->total_size)
        return RECVX_EFFECT_BAD_CHUNK;
    /* Offsets in this view are relative to the TIM2 payload. The TIM2 file
     * header is 0x80 bytes, followed by the picture header. */
    view->image_offset = 0x80u + view->header_size;
    view->clut_offset = view->image_offset + view->image_size;
    if (view->image_offset > chunk->size || view->image_size > chunk->size - view->image_offset ||
        view->clut_offset > chunk->size || view->clut_size > chunk->size - view->clut_offset)
        return RECVX_EFFECT_BAD_CHUNK;
    return RECVX_EFFECT_OK;
}

int recvx_effect_decode_indexed_palette(const RecvxTextureChunkView *chunk,
                                        const RecvxTim2View *view, size_t palette_index,
                                        unsigned char *rgba, size_t rgba_size)
{
    /* PS2 isVQ treats formats5..8 as indexed. Observed ITEM[145] format7
     * input is linear; Tim2_Format_Check performs Conv8to32 only later for
     * GS P32 upload. Native RGBA does not perform that transfer conversion. */
    const unsigned char *image;
    const unsigned char *clut;
    uint64_t pixels;
    unsigned colors;
    size_t image_bytes;

    if (!chunk || !view || !rgba || (view->pict_format != 5u && view->pict_format != 7u) || view->clut_type != 3u ||
        (view->image_type != 4u && view->image_type != 5u))
        return RECVX_EFFECT_BAD_ARGUMENT;
    pixels = (uint64_t)view->width * view->height;
    colors = view->image_type == 4u ? 16u : 256u;
    size_t palette_stride = view->image_type == 4u ? 128u : 1024u;
    image_bytes = view->image_type == 4u ? (size_t)((pixels + 1u) / 2u) : (size_t)pixels;
    if (pixels > SIZE_MAX / 4u || rgba_size != (size_t)pixels * 4u ||
        view->image_size != image_bytes ||
        palette_index > (view->clut_size / palette_stride) ||
        (palette_index + 1u) * palette_stride > view->clut_size)
        return RECVX_EFFECT_BAD_CHUNK;
    image = chunk->payload + view->image_offset;
    clut = chunk->payload + view->clut_offset + palette_index * palette_stride;
    for (size_t i = 0; i < (size_t)pixels; ++i)
    {
        unsigned index;
        unsigned source;
        unsigned char *dst = rgba + i * 4u;
        if (view->image_type == 4u)
            index = (image[i / 2u] >> ((i & 1u) * 4u)) & 0xFu;
        else
            index = image[i];
        source = view->image_type == 4u
                     ? index + (index >= 8u ? 8u : 0u)
                     : (index & ~24u) | ((index & 8u) << 1) | ((index & 16u) >> 1);
        memcpy(dst, clut + source * 4u, 4u);
        if (view->org_color_type == 0u || view->org_color_type == 1u ||
            view->org_color_type == 2u || view->org_color_type == 6u)
        {
            if (dst[0] == 0u && dst[1] == 0u && dst[2] == 0u && dst[3] != 0u)
                dst[3] = 0u;
            if (view->org_color_type == 2u)
                dst[3] = (unsigned char)((((unsigned)dst[3] | (dst[3] >> 4)) + 1u) >> 1);
            else if (view->org_color_type == 6u)
                dst[3] = (unsigned char)((dst[3] + 1u) >> 1);
        }
    }
    return RECVX_EFFECT_OK;
}

int recvx_effect_decode_indexed_first_palette(const RecvxTextureChunkView *chunk,
                                              const RecvxTim2View *view,
                                              unsigned char *rgba, size_t rgba_size)
{
    return recvx_effect_decode_indexed_palette(chunk, view, 0, rgba, rgba_size);
}

int recvx_effect_walk_cnk(const unsigned char *data, size_t size, size_t offset,
                          RecvxCnkChunkView *chunk, size_t *next_offset)
{
    uint8_t opcode;
    uint16_t size_units;
    size_t step;

    if (!data || !chunk || !next_offset)
        return RECVX_EFFECT_BAD_ARGUMENT;
    if (offset > size || size - offset < 4)
        return RECVX_EFFECT_TRUNCATED;

    opcode = data[offset];
    size_units = read_u16(data + offset + 2);
    if (opcode == 0xFFu)
    {
        step = 0;
    }
    else if (opcode == 0x08u)
    {
        /* njCnkCtTid consumes the header and one 16-bit texture word. */
        step = 4;
    }
    else if (opcode == 0x11u || opcode == 0x12u)
    {
        /* njCnkCmD/njCnkCmA consume one ARGB/NRGB material word. */
        step = 8u;
    }
    else if (opcode == 0x13u)
    {
        /* njCnkCmDa consumes the header and eight material bytes. */
        step = 12;
    }
    else if (opcode >= 0x20u && opcode <= 0x37u)
    {
        step = 4u + (size_t)size_units * 4u;
    }
    else if (opcode <= 0x4Bu)
    {
        step = 4u + (size_t)size_units * 2u;
    }
    else
    {
        return RECVX_EFFECT_BAD_CHUNK;
    }

    if (step != 0 && (step < 4 || step > size - offset))
        return RECVX_EFFECT_BAD_CHUNK;
    chunk->offset = offset;
    chunk->opcode = opcode;
    chunk->head_bits = data[offset + 1];
    chunk->size_units = size_units;
    chunk->step_bytes = step;
    chunk->terminator = (uint8_t)(opcode == 0xFFu);
    *next_offset = offset + step;
    return RECVX_EFFECT_OK;
}

int recvx_effect_parse_pli(const RecvxTextureChunkView *chunk,
                           RecvxPaletteDescriptorView *descriptors, size_t capacity,
                           size_t *count)
{
    uint32_t descriptor_count;
    const unsigned char *data;

    if (!chunk || !count)
        return RECVX_EFFECT_BAD_ARGUMENT;
    if (chunk->code != 0x00494C50u || chunk->size < 4u)
        return RECVX_EFFECT_BAD_CHUNK;
    data = chunk->payload;
    descriptor_count = read_u32(data);
    if (descriptor_count > (chunk->size - 4u) / 8u ||
        4u + (size_t)descriptor_count * 8u != chunk->size)
        return RECVX_EFFECT_BAD_CHUNK;
    if (descriptor_count > capacity || (descriptor_count != 0 && !descriptors))
        return RECVX_EFFECT_BAD_ARGUMENT;
    for (size_t i = 0; i < descriptor_count; ++i)
    {
        uint32_t value = read_u32(data + 8u + i * 8u);
        descriptors[i].descriptor = read_u32(data + 4u + i * 8u);
        descriptors[i].value = value;
        descriptors[i].flag = (uint8_t)(value & 0xFFu);
        descriptors[i].bank = (uint8_t)((value >> 8) & 0xFFu);
        descriptors[i].offset = (uint16_t)(value >> 16);
    }
    *count = descriptor_count;
    return RECVX_EFFECT_OK;
}

const char *recvx_effect_error_name(int error)
{
    switch (error)
    {
    case RECVX_EFFECT_OK:
        return "ok";
    case RECVX_EFFECT_BAD_ARGUMENT:
        return "bad_argument";
    case RECVX_EFFECT_TRUNCATED:
        return "truncated";
    case RECVX_EFFECT_BAD_MAGIC:
        return "bad_magic";
    case RECVX_EFFECT_BAD_HEADER:
        return "bad_header";
    case RECVX_EFFECT_BAD_OFFSET:
        return "bad_offset";
    case RECVX_EFFECT_BAD_OBJECT:
        return "bad_object";
    case RECVX_EFFECT_BAD_CHUNK:
        return "bad_chunk";
    default:
        return "unknown";
    }
}
