#include "versions/ps2/runtime/model_textures.h"
#include "versions/ps2/runtime/effect_runtime.h"
#include <stdio.h>
#include <stdlib.h>

static uint32_t word(const unsigned char *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 |
        (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static int fail(char *error, size_t size, const char *message, int result)
{
    if (error && size) snprintf(error, size, "%s", message);
    return result;
}

void recvx_model_textures_destroy(RecvxModelTexture *textures, uint32_t count)
{
    if (textures)
        for (uint32_t i = 0; i < count; ++i) free(textures[i].rgba);
    free(textures);
}

int recvx_model_textures_create(const RecvxMldBlockView *model,
    const unsigned char *data, size_t size, uint32_t offset, uint32_t bytes,
    RecvxModelTexture **textures, uint32_t *count, char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!model || !model->data || !data || !textures || *textures || !count ||
        offset > size || bytes > size - offset)
        return fail(error, error_size, "invalid model texture extent/output", RECVX_ROOM_BAD_ARGUMENT);
    if (model->texture_offset == UINT32_MAX)
    { *count = 0; return RECVX_ROOM_OK; }
    const size_t list = 16ull + model->texture_offset;
    if (list > model->size || model->size - list < 8)
        return fail(error, error_size, "model texture list truncated", RECVX_ROOM_BAD_MODEL);
    const uint32_t names = word(model->data + list), slots = word(model->data + list + 4);
    if (slots > 256 || 16ull + names > model->size ||
        slots * 12ull > model->size - (16ull + names))
        return fail(error, error_size, "model texture name array invalid", RECVX_ROOM_BAD_MODEL);
    RecvxModelTexture *staged = slots ? calloc(slots, sizeof(*staged)) : NULL;
    if (slots && !staged) return RECVX_ROOM_REQUIRED;
    RecvxRoomResourceView view = {0};
    view.data = data;
    view.size = (size_t)offset + bytes;
    size_t cursor = offset, total_rgba = 0;
    int result = RECVX_ROOM_OK;
    for (uint32_t i = 0; i < slots; ++i)
    {
        RecvxTextureChunkView chunk;
        size_t next = 0;
        RecvxModelTexture *t = &staged[i];
        if (recvx_effect_walk_chunk(data, view.size, cursor, &chunk, &next))
        { result = fail(error, error_size, "model texture chunk truncated", RECVX_ROOM_BAD_CHUNK); goto failed; }
        if (chunk.code != 0x324d4954u)
        { result = fail(error, error_size, "model texture non-TIM2 lane required", RECVX_ROOM_REQUIRED); goto failed; }
        if (recvx_effect_parse_tim2(&chunk, &t->info))
        { result = fail(error, error_size, "model TIM2 header invalid", RECVX_ROOM_BAD_CHUNK); goto failed; }
        /* Raw TIM2 ClampFlag is not a prepared source credential. The shared
         * source scalar producer supplies addressing without converting this
         * direct lane's immutable CLUT a second time. */
        RecvxTextureAddressMode address_mode;
        if(!recvx_effect_model_texture_address_mode(&chunk,&address_mode))
        { result = fail(error, error_size, "model TIM2 ClampFlag unsupported/truncated", RECVX_ROOM_REQUIRED); goto failed; }
        t->address_mode = (uint8_t)address_mode;
        const uint64_t rgba = (uint64_t)t->info.width * t->info.height * 4;
        if (!rgba || rgba > 16u * 1024u * 1024u || total_rgba + rgba > 64u * 1024u * 1024u)
        { result = fail(error, error_size, "model RGBA budget exceeded", RECVX_ROOM_BAD_CHUNK); goto failed; }
        t->rgba_size = (size_t)rgba;
        total_rgba += t->rgba_size;
        t->rgba = malloc(t->rgba_size);
        if (!t->rgba) { result = RECVX_ROOM_REQUIRED; goto failed; }
        result = recvx_room_decode_texture_at(&view, (uint32_t)cursor,
            t->rgba, t->rgba_size, error, error_size);
        if (result) goto failed;
        cursor = next;
    }
    if (cursor > view.size || view.size - cursor < 4 || word(data + cursor) != UINT32_MAX)
    { result = fail(error, error_size, "model texture count/end marker invalid", RECVX_ROOM_BAD_CHUNK); goto failed; }
    *textures = staged;
    *count = slots;
    return RECVX_ROOM_OK;
failed:
    recvx_model_textures_destroy(staged, slots);
    return result;
}
