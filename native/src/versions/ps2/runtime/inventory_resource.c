#include "versions/ps2/runtime/inventory_resource.h"
#include <stdlib.h>
#include <string.h>

int recvx_inventory_palettes_merge(RecvxInventoryPalettes *state,
    const RecvxEffectPaletteBankSnapshot *source)
{
    if (!state || !source || state->active) return RECVX_ROOM_BAD_ARGUMENT;
    for (unsigned i = 0; i < 4096; ++i) {
        if (source->written[i]) {
            state->words[i] = source->words[i]; state->known[i] = 1;
        }
    }
    return RECVX_ROOM_OK;
}

int recvx_inventory_palettes_push(RecvxInventoryPalettes *state,
    const RecvxEffectPaletteBankSnapshot *source)
{
    if (!state || !source || state->active) return RECVX_ROOM_BAD_ARGUMENT;
    /* ITEM resources overlapping the backup page need separate ownership. */
    for (unsigned i = 3072; i < 4096; ++i)
        if (source->written[i]) return RECVX_ROOM_REQUIRED;
    memcpy(state->words + 3072, state->words, 1024 * sizeof(uint32_t));
    memcpy(state->known + 3072, state->known, 1024);
    recvx_inventory_palettes_merge(state, source);
    state->active = 1;
    return RECVX_ROOM_OK;
}

int recvx_inventory_palettes_pop(RecvxInventoryPalettes *state)
{
    if (!state || state->active != 1) return RECVX_ROOM_BAD_ARGUMENT;
    memcpy(state->words, state->words + 3072, 1024 * sizeof(uint32_t));
    memcpy(state->known, state->known + 3072, 1024);
    state->active = 0;
    return RECVX_ROOM_OK;
}

int recvx_inventory_palette_read(const RecvxInventoryPalettes *state,
    unsigned index, uint32_t *color)
{
    if (!state || !color || index >= 4096) return RECVX_ROOM_BAD_ARGUMENT;
    if (!state->known[index]) return RECVX_ROOM_REQUIRED;
    *color = state->words[index];
    return RECVX_ROOM_OK;
}

void recvx_inventory_resource_destroy(RecvxInventoryResource *resource)
{
    if (!resource) return;
    for (unsigned i = 0; i < 5; ++i) free(resource->textures[i].rgba);
    for (unsigned i = 0; i < 4; ++i) free(resource->quantity_textures[i].rgba);
    free(resource->data);
    free(resource);
}

int recvx_inventory_quantity_texture(const RecvxInventoryResource *r,unsigned bank,
    RecvxModelTexture *output)
{
    if(!r || !output || output->rgba || !r->count ||
        (bank!=5u && bank!=6u && bank!=7u && bank!=9u && bank!=10u))return RECVX_ROOM_BAD_ARGUMENT;
    const RecvxEffectTextureSlot *slot=&r->manifest.slots[0];
    if(slot->texture_index>=r->manifest.texture_count)return RECVX_ROOM_BAD_MODEL;
    const RecvxEffectRuntimeTexture *source=&r->manifest.textures[slot->texture_index];
    unsigned palette=UINT32_MAX;
    for(unsigned i=0;i<r->palettes.upload_count;++i){
        const RecvxEffectPaletteBankUpload *upload=&r->palettes.uploads[i];
        if(upload->bank==bank && upload->word_count==16u && !upload->offset){
            /* Palette index is relative to this texture, not upload ordinal. */
            for(unsigned p=0;p<source->palette_count;++p)
                if(upload->source_offset==source->clut_offset+p*128u)palette=p;
        }
    }
    if(palette==UINT32_MAX)return RECVX_ROOM_REQUIRED;
    RecvxTextureChunkView chunk;size_t next;RecvxModelTexture staged={0};
    if(recvx_effect_walk_chunk(r->data,r->size,source->chunk_offset,&chunk,&next) ||
        recvx_effect_parse_tim2(&chunk,&staged.info))return RECVX_ROOM_BAD_CHUNK;
    staged.rgba_size=(size_t)staged.info.width*staged.info.height*4u;
    if(!staged.rgba_size || staged.rgba_size>16u*1024u*1024u)return RECVX_ROOM_BAD_MODEL;
    staged.rgba=malloc(staged.rgba_size);if(!staged.rgba)return RECVX_ROOM_REQUIRED;
    if(recvx_effect_runtime_decode_source_palette(r->data,r->size,&r->manifest,
        slot->texture_index,palette,staged.rgba,staged.rgba_size)){
        free(staged.rgba);return RECVX_ROOM_BAD_CHUNK;
    }
    RecvxTextureAddressMode mode;
    if (!recvx_effect_model_texture_address_mode(&chunk, &mode)) {
        free(staged.rgba);
        return RECVX_ROOM_REQUIRED;
    }
    staged.address_mode = (uint8_t)mode;
    *output=staged;return RECVX_ROOM_OK;
}

int recvx_inventory_resource_create(const unsigned char *data, size_t size,
    RecvxInventoryResource **output)
{
    if (!data || size < 4 || size > 16u * 1024u * 1024u || !output || *output)
        return RECVX_ROOM_BAD_ARGUMENT;
    RecvxInventoryResource *r = calloc(1, sizeof(*r));
    if (!r) return RECVX_ROOM_REQUIRED;
    int result = RECVX_ROOM_BAD_CHUNK;
    r->data = malloc(size);
    if (!r->data) { result = RECVX_ROOM_REQUIRED; goto failed; }
    memcpy(r->data, data, size); r->size = size;
    if (recvx_effect_append_texture_stream(r->data, size, 0, &r->manifest) ||
        !r->manifest.texture_slot_count || r->manifest.texture_slot_count > 5)
        goto failed;
    if (recvx_effect_runtime_stage_source_palettes(r->data, size, &r->manifest, &r->palettes))
        goto failed;
    size_t total = 0;
    for (unsigned i = 0; i < r->manifest.texture_slot_count; ++i) {
        const RecvxEffectTextureSlot *slot = &r->manifest.slots[i];
        const RecvxEffectRuntimeTexture *source = &r->manifest.textures[slot->texture_index];
        RecvxTextureChunkView chunk;
        size_t next;
        RecvxModelTexture *texture = &r->textures[i];
        if (slot->palette_index == UINT16_MAX) { result = RECVX_ROOM_REQUIRED; goto failed; }
        if (recvx_effect_walk_chunk(r->data, size, source->chunk_offset, &chunk, &next) ||
            recvx_effect_parse_tim2(&chunk, &texture->info)) goto failed;
        const uint64_t bytes = (uint64_t)texture->info.width * texture->info.height * 4;
        if (!bytes || bytes > 16u * 1024u * 1024u || total + bytes > 32u * 1024u * 1024u)
            goto failed;
        texture->rgba_size = (size_t)bytes; total += (size_t)bytes;
        texture->rgba = malloc(texture->rgba_size);
        if (!texture->rgba) { result = RECVX_ROOM_REQUIRED; goto failed; }
        if (recvx_effect_runtime_decode_indexed(r->data,size,&r->manifest,slot->texture_index,
            slot->palette_index,texture->rgba,texture->rgba_size)) goto failed;
        RecvxTextureAddressMode mode;
        if (!recvx_effect_model_texture_address_mode(&chunk, &mode)) {
            result = RECVX_ROOM_REQUIRED;
            goto failed;
        }
        texture->address_mode = (uint8_t)mode;
        ++r->count;
    }
    if(r->count==5u){
        static const unsigned banks[4]={6,7,9,10};
        for(unsigned i=0;i<4;++i){
            result=recvx_inventory_quantity_texture(r,banks[i],&r->quantity_textures[i]);
            if(result)goto failed;
            ++r->quantity_count;
        }
    }
    *output = r;
    return RECVX_ROOM_OK;
failed:
    recvx_inventory_resource_destroy(r);
    return result;
}
