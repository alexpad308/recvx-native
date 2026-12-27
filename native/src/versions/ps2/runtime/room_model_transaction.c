#include "versions/ps2/runtime/room_resource.h"
#include "versions/ps2/runtime/actor_graph_room_api.h"
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static int error_result(char *error, size_t error_size, const char *text, int result);

static int linked_parent_state(const RecvxRoomRuntimeView *room,
    const RecvxRoomEntityState *state, const RecvxRoomEntityState **parent,
    char *error, size_t error_size);

int recvx_room_set_object_alpha(RecvxRoomRuntimeView *room, unsigned kind,
    unsigned index, unsigned first, unsigned count, unsigned alpha, unsigned frames)
{
    if (!room || room->object_count > RECVX_ROOM_RUNTIME_MAX_OBJECTS ||
        room->item_count > RECVX_ROOM_RUNTIME_MAX_ITEMS ||
        (kind != 2 && kind != 3) || alpha > 255 || !frames ||
        index >= (kind == 2 ? room->object_count : room->item_count))
        return RECVX_ROOM_BAD_ARGUMENT;
    const RecvxRoomEntityView *entity = kind == 2 ? &room->objects[index] : &room->items[index];
    if (entity->model_object_count > 256 || first > entity->model_object_count ||
        count > entity->model_object_count - first) return RECVX_ROOM_BAD_ARGUMENT;
    RecvxRoomEntityState *state = kind == 2 ? &room->object_state[index] : &room->item_state[index];
    state->alpha_first = (uint16_t)first; state->alpha_count = (uint16_t)count;
    state->alpha_target = (float)alpha; state->alpha_frames = (float)frames;
    state->flags |= 0x200000u;
    return RECVX_ROOM_OK;
}

typedef struct RoomAlphaContext {
    RecvxMldBlockView model;
    unsigned char *data;
    const RecvxRoomEntityView *entity;
    size_t steps;
    int failure;
    char *error;
    size_t error_size;
    /* Reached entered-alpha borrow; legacy APIs leave these fields zero. */
    RecvxRoomRuntimeView *entered_room;
    uint32_t entered_index;
    int entered_item, entered_material_ready, direct_model;
} RoomAlphaContext;

static int room_alpha_fail(RoomAlphaContext *work, const char *reason, int result)
{
    work->failure = result;
    if (work->error && work->error_size)
        snprintf(work->error, work->error_size, "%s; material prefix retained", reason);
    return result;
}

static uint32_t room_alpha_word(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
        ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int room_alpha_object(RoomAlphaContext *work, uint32_t node, RecvxMldObjectView *object)
{
    if (node >= work->entity->model_object_count || work->model.object_offset == UINT32_MAX)
        return room_alpha_fail(work, "alpha joint owner invalid", RECVX_ROOM_BAD_MODEL);
    /* Alpha consumes only model/eval flags, never child/sibling or vertices. */
    const size_t offset = 16u + (size_t)work->model.object_offset + (size_t)node * 52u;
    if (offset > work->model.size || work->model.size - offset < 8u)
        return room_alpha_fail(work, "alpha joint fields truncated", RECVX_ROOM_BAD_MODEL);
    object->eval_flags = room_alpha_word(work->data + offset);
    object->model_offset = room_alpha_word(work->data + offset + 4u);
    return RECVX_ROOM_OK;
}

static uint32_t room_alpha_flags(RoomAlphaContext *work, uint32_t node,
    const RecvxMldObjectView *object)
{
    return work->entity->node_flags.values && node < work->entity->node_flags.count ?
        work->entity->node_flags.values[node] : object->eval_flags;
}

static int room_alpha_plist(RoomAlphaContext *work, const RecvxMldObjectView *object,
    size_t *offset)
{
    const size_t descriptor = 16u + (size_t)object->model_offset;
    if (object->model_offset == UINT32_MAX || descriptor > work->model.size ||
        work->model.size - descriptor < 24u)
        return room_alpha_fail(work, "alpha model descriptor truncated", RECVX_ROOM_BAD_MODEL);
    /* Relative CNK flag is the existing MDL pointer decoding contract. Do not
     * validate the unconsumed vertex stream or later primitive here. */
    const uint32_t plist = room_alpha_word(work->data + descriptor + 4u);
    if (!(room_alpha_word(work->data + descriptor + 20u) & 0x80000000u) || plist == UINT32_MAX)
        return room_alpha_fail(work, "alpha primitive owner required", RECVX_ROOM_REQUIRED);
    *offset = 16u + (size_t)plist;
    work->steps = work->model.size / 2u + 1u;
    return RECVX_ROOM_OK;
}

static int room_alpha_read(RoomAlphaContext *work, size_t offset, uint16_t *word)
{
    if (!work->steps--)
        return room_alpha_fail(work, "alpha primitive cycle/step budget", RECVX_ROOM_BAD_CHUNK);
    if (offset > work->model.size || work->model.size - offset < 2u)
        return room_alpha_fail(work, "alpha primitive halfword truncated", RECVX_ROOM_BAD_CHUNK);
    *word = (uint16_t)work->data[offset] | (uint16_t)((uint16_t)work->data[offset + 1u] << 8);
    return RECVX_ROOM_OK;
}

static int room_alpha_advance(RoomAlphaContext *work, size_t *offset, int halfwords)
{
    if (halfwords < 0) {
        const size_t bytes = (size_t)(-halfwords) * 2u;
        if (bytes > *offset)
            return room_alpha_fail(work, "alpha signed primitive step precedes owner", RECVX_ROOM_BAD_CHUNK);
        *offset -= bytes;
    } else {
        const size_t bytes = (size_t)halfwords * 2u;
        if (*offset > work->model.size || bytes > work->model.size - *offset)
            return room_alpha_fail(work, "alpha signed primitive step exceeds owner", RECVX_ROOM_BAD_CHUNK);
        *offset += bytes;
    }
    return RECVX_ROOM_OK;
}

static int room_alpha_byte(RoomAlphaContext *work, size_t offset, float *alpha)
{
    if (offset >= work->model.size)
        return room_alpha_fail(work, "alpha fixed first byte truncated", RECVX_ROOM_BAD_CHUNK);
    *alpha = (float)work->data[offset];
    return RECVX_ROOM_OK;
}

static int room_alpha_write(RoomAlphaContext *work, size_t offset, unsigned char alpha)
{
    if (offset >= work->model.size)
        return room_alpha_fail(work, "alpha material byte truncated", RECVX_ROOM_BAD_CHUNK);
    work->data[offset] = alpha;
    return RECVX_ROOM_OK;
}

static int room_alpha_value(RoomAlphaContext *work, float alpha)
{
    if (!isfinite(alpha) || alpha < 0.0f || alpha > 255.0f)
        return room_alpha_fail(work, "alpha conversion domain invalid", RECVX_ROOM_BAD_MODEL);
    return RECVX_ROOM_OK;
}

/* The source forms op->mlwP->objP[first] after reading pv operands even
 * when no joint will be dereferenced. Preserve that reached root identity;
 * signed cursor arithmetic does not invent an out-of-owner native pointer. */
static int room_alpha_entered_root(RoomAlphaContext *work, int32_t first, int64_t *node)
{
    if (work->direct_model) {
        if (!work->model.data)
            return room_alpha_fail(work, "entered alpha source model owner required", RECVX_ROOM_REQUIRED);
        *node = first;
        return RECVX_ROOM_OK;
    }
    RecvxMldBlockView accepted;
    int root_present;
    const int result = recvx_room_entity_model_view(work->entered_room,
        work->entered_item, work->entered_index, &accepted, &root_present,
        work->error, work->error_size);
    if (result) { work->failure = result; return result; }
    work->model = accepted;
    *node = first;
    return RECVX_ROOM_OK;
}

static int room_alpha_entered_object(RoomAlphaContext *work, int64_t node,
    RecvxMldObjectView *object)
{
    /* A signed first/count is never truncated to the public uint16 range.
     * Reject at the actual dereference, after previous material writes. */
    if (work->model.object_offset == UINT32_MAX)
        return room_alpha_fail(work, "entered alpha source object root required", RECVX_ROOM_REQUIRED);
    if (node < 0 || (uint64_t)node >= work->entity->model_object_count)
        return room_alpha_fail(work, "entered alpha signed joint outside owner", RECVX_ROOM_BAD_MODEL);
    const size_t offset = 16u + (size_t)work->model.object_offset + (size_t)node * 52u;
    if (offset > work->model.size || work->model.size - offset < 8u)
        return room_alpha_fail(work, "entered alpha joint fields truncated", RECVX_ROOM_BAD_MODEL);
    object->eval_flags = room_alpha_word(work->model.data + offset);
    object->model_offset = room_alpha_word(work->model.data + offset + 4u);
    return RECVX_ROOM_OK;
}

/* Mutable plist bytes are first consumed only after the source NULL-model /
 * hidden-node short circuit. Skipped nodes need no material allocation. */
static int room_alpha_entered_plist(RoomAlphaContext *work,
    const RecvxMldObjectView *object, size_t *offset)
{
    if (!work->entered_material_ready) {
        RecvxMldBlockView material;
        const RecvxRoomEntityView *entity = work->entity;
        if (!entity->material_data || entity->material_size != work->model.size ||
            recvx_effect_parse_mld(entity->material_data, entity->material_size, &material) ||
            material.object_count != work->model.object_count ||
            material.object_offset != work->model.object_offset)
            return room_alpha_fail(work, "entered alpha mutable material owner required", RECVX_ROOM_REQUIRED);
        work->model = material;
        work->data = entity->material_data;
        work->entered_material_ready = 1;
    }
    return room_alpha_plist(work, object, offset);
}

/* npSetOffsetUV's MIPS loop: signed length, index/U/V halfwords, U/V
 * both read before U then V stores, user bytes twice after each strip.
 * sh writes low16 bits; do/while retains the authored zero-count behavior. */
static int room_uv_write(RoomAlphaContext *work,size_t offset,uint16_t word)
{
    if(offset>work->model.size || work->model.size-offset<2u)
        return room_alpha_fail(work,"UV halfword write truncated",RECVX_ROOM_BAD_CHUNK);
    work->data[offset]=(unsigned char)word;
    work->data[offset+1u]=(unsigned char)(word>>8);
    return RECVX_ROOM_OK;
}

static int room_uv_strips(RoomAlphaContext *work,size_t *cursor,int16_t offu,int16_t offv,
    int users,int strips)
{
    size_t p=*cursor;
    do {
        uint16_t raw;
        if(room_alpha_read(work,p,&raw))return work->failure;
        int vertices=(int16_t)raw;
        if(vertices<0)vertices=-vertices;
        p+=2u;
        do {
            uint16_t u,v;
            if(room_alpha_read(work,p+2u,&u) || room_alpha_read(work,p+4u,&v))return work->failure;
            u=(uint16_t)((int32_t)(int16_t)u+(int32_t)offu);
            v=(uint16_t)((int32_t)(int16_t)v+(int32_t)offv);
            if(room_uv_write(work,p+2u,u) || room_uv_write(work,p+4u,v))return work->failure;
            p+=6u;
        } while(--vertices>0);
        if(room_alpha_advance(work,&p,users))return work->failure;
    } while(--strips>0);
    *cursor=p;
    return RECVX_ROOM_OK;
}

#include "room_alpha_material.inc"

int recvx_room_offset_plist_uv(unsigned char *data,size_t size,int16_t u,int16_t v,
    char *error,size_t error_size)
{
    if(!data || !size || size%2u || (uintptr_t)data%2u)return RECVX_ROOM_BAD_ARGUMENT;
    RoomAlphaContext work={0};
    work.data=data;work.model.size=size;work.steps=size/2u+1u;
    work.error=error;work.error_size=error_size;
    return source_npSetOffsetUV(&work,0u,u,v);
}

int recvx_room_offset_object_uv_entered(RecvxRoomRuntimeView *room,unsigned index,
    int16_t u,int16_t v,char *error,size_t error_size)
{
    if(!room || index<4u || index>=room->object_count || room->object_count>RECVX_ROOM_RUNTIME_MAX_OBJECTS)
        return RECVX_ROOM_BAD_ARGUMENT;
    RoomAlphaContext work={0};
    work.error=error;work.error_size=error_size;
    work.entered_room=room;work.entered_index=index;work.entity=&room->objects[index];
    int64_t first;RecvxMldObjectView object;size_t plist;
    if(room_alpha_entered_root(&work,0,&first) || room_alpha_entered_object(&work,first,&object) ||
       room_alpha_entered_plist(&work,&object,&plist))return work.failure;
    return source_npSetOffsetUV(&work,plist,u,v);
}

int recvx_room_offset_object_uv2_entered(RecvxRoomRuntimeView *room,unsigned index,
    int16_t u,int16_t v,char *error,size_t error_size)
{
    if(!room || index<4u || index>=room->object_count || room->object_count>RECVX_ROOM_RUNTIME_MAX_OBJECTS)
        return RECVX_ROOM_BAD_ARGUMENT;
    RoomAlphaContext work={0};
    work.error=error;work.error_size=error_size;
    work.entered_room=room;work.entered_index=index;work.entity=&room->objects[index];
    int64_t first;RecvxMldObjectView object;size_t plist;
    if(room_alpha_entered_root(&work,0,&first) || room_alpha_entered_object(&work,first,&object) ||
       room_alpha_entered_plist(&work,&object,&plist))return work.failure;
    return source_npSetOffsetUV2(&work,plist,u,v);
}

int recvx_room_change_object_alpha_entered(RecvxRoomRuntimeView *room,unsigned index,
    int count,unsigned char alpha,char *error,size_t error_size)
{
    if(!room || index>=room->object_count || room->object_count>RECVX_ROOM_RUNTIME_MAX_OBJECTS)
        return RECVX_ROOM_BAD_ARGUMENT;
    RoomAlphaContext work={0};
    work.error=error;work.error_size=error_size;
    work.entered_room=room;work.entered_index=index;work.entity=&room->objects[index];
    int64_t first;
    if(room_alpha_entered_root(&work,0,&first))return work.failure;
    return source_npChangeMatAlphaColor(&work,(uint32_t)first,count,alpha);
}

int recvx_room_control_alpha_entered(RecvxRoomRuntimeView *room, uint32_t index,
    int item, RecvxRoomEnteredAlphaOperands *operands, char *error, size_t error_size)
{
    if (!room || !operands || (item != 0 && item != 1) ||
        room->object_count > RECVX_ROOM_RUNTIME_MAX_OBJECTS ||
        room->item_count > RECVX_ROOM_RUNTIME_MAX_ITEMS ||
        index >= (item ? room->item_count : room->object_count)) return RECVX_ROOM_BAD_ARGUMENT;
    RoomAlphaContext work = {0};
    work.error = error;
    work.error_size = error_size;
    work.entered_room = room;
    work.entered_index = index;
    work.entered_item = item;
    work.entity = item ? &room->items[index] : &room->objects[index];
    return source_bhControlAlphaFadeObject_entered(operands, &work);
}

int recvx_room_control_model_alpha_entered(const RecvxMldBlockView *model,
    unsigned char *mutable_data, const RecvxRoomNodeFlags *node_flags,
    RecvxRoomEnteredAlphaOperands *operands, char *error, size_t error_size)
{
    if (!model || !operands) return RECVX_ROOM_BAD_ARGUMENT;
    /* A call-local descriptor borrows the caller's real bytes and node owner;
     * no room scalar, durable copy or synthesized O_WORK is introduced. */
    RecvxRoomEntityView entity = {0};
    entity.model_object_count = model->object_count;
    entity.material_data = mutable_data;
    entity.material_size = model->size;
    if (node_flags) entity.node_flags = *node_flags;
    RoomAlphaContext work = {0};
    work.model = *model;
    work.entity = &entity;
    work.direct_model = 1;
    work.error = error;
    work.error_size = error_size;
    return source_bhControlAlphaFadeObject_entered(operands, &work);
}

int recvx_room_tick_entity_alpha(RecvxRoomRuntimeView *room, uint32_t index, int item,
    int sleep_count, char *error, size_t error_size)
{
    if (!room || !room->resource || room->object_count > RECVX_ROOM_RUNTIME_MAX_OBJECTS ||
        room->item_count > RECVX_ROOM_RUNTIME_MAX_ITEMS || (item != 0 && item != 1) ||
        index >= (item ? room->item_count : room->object_count)) return RECVX_ROOM_BAD_ARGUMENT;
    RecvxRoomEntityState *state = item ? &room->item_state[index] : &room->object_state[index];
    if ((state->flags & 0x200001u) != 0x200001u) return RECVX_ROOM_OK;
    uint32_t status = state->status_flags;
    if (!item && (state->flags & 0x80u)) {
        const int parent_result = recvx_room_linked_parent_scalar(room,state,1u,&status);
        if (parent_result) return error_result(error,error_size,"alpha parent scalar required",parent_result);
    }
    if ((status & 0x1000000u) && (item || !sleep_count)) return RECVX_ROOM_OK;
    const RecvxRoomEntityView *entity = item ? &room->items[index] : &room->objects[index];
    RecvxMldBlockView model;
    if (!entity->pose || entity->model_data_offset > room->resource->size ||
        entity->model_size > room->resource->size - entity->model_data_offset ||
        recvx_effect_parse_mld(room->resource->data + entity->model_data_offset, entity->model_size, &model) ||
        model.object_count > 256 || state->alpha_first > model.object_count ||
        state->alpha_count > model.object_count - state->alpha_first || state->alpha_frames <= 0)
        return RECVX_ROOM_BAD_MODEL;
    RecvxRoomEntityState staged = *state;
    RecvxRoomObjectPose poses[256];
    memcpy(poses, entity->pose, model.object_count * sizeof(*poses));
    for (unsigned node = staged.alpha_first; node < (unsigned)staged.alpha_first + staged.alpha_count; ++node) {
        RecvxMldObjectView object; RecvxCnkModelView cnk;
        if (recvx_effect_mld_object(&model,node,&object)) return RECVX_ROOM_BAD_MODEL;
        const uint32_t flags = entity->node_flags.values && node < entity->node_flags.count ?
            entity->node_flags.values[node] : object.eval_flags;
        if (object.model_offset == UINT32_MAX || (flags & 8u)) continue;
        if (recvx_effect_mld_model(&model,&object,&cnk)) return RECVX_ROOM_BAD_MODEL;
        const size_t p = 0x10u + (size_t)cnk.plist_offset;
        if (p > model.size || model.size - p < 8) return RECVX_ROOM_BAD_MODEL;
        float alpha = (float)(poses[node].material_alpha_valid ? poses[node].material_alpha : model.data[p+7]);
        alpha += (staged.alpha_target-alpha)/staged.alpha_frames;
        if (alpha < 0) alpha = 0;
        if (alpha > 255) alpha = 255;
        poses[node].material_alpha = (uint8_t)alpha;
        poses[node].material_alpha_valid = 1;
    }
    staged.alpha_frames -= 1;
    if (staged.alpha_frames <= 0) staged.flags &= ~0x200000u;
    *state = staged;
    memcpy(entity->pose, poses, model.object_count * sizeof(*poses));
    return RECVX_ROOM_OK;
}

int recvx_room_tick_object_alpha(RecvxRoomRuntimeView *room, uint32_t game_flags,
    int sleep_count, char *error, size_t error_size)
{
    if (!room || !room->resource || room->object_count > RECVX_ROOM_RUNTIME_MAX_OBJECTS ||
        room->item_count > RECVX_ROOM_RUNTIME_MAX_ITEMS) return RECVX_ROOM_BAD_ARGUMENT;
    for (unsigned group = 0; group < 2; ++group) {
        const unsigned n = group ? room->item_count : room->object_count;
        if (group && (game_flags & 0x40000000u)) continue;
        for (unsigned i = 0; i < n; ++i) {
            if (!group && (game_flags & 0x40000000u) && i >= 4) break;
            const int result = recvx_room_tick_entity_alpha(room,i,(int)group,
                sleep_count,error,error_size);
            if (result) return result;
        }
    }
    return RECVX_ROOM_OK;
}

int recvx_room_tick_entity_alpha_ordered(RecvxRoomRuntimeView *room, uint32_t index, int item,
    int sleep_count, char *error, size_t error_size)
{
    if (!room || !room->resource || room->object_count > RECVX_ROOM_RUNTIME_MAX_OBJECTS ||
        room->item_count > RECVX_ROOM_RUNTIME_MAX_ITEMS || (item != 0 && item != 1) ||
        index >= (item ? room->item_count : room->object_count)) return RECVX_ROOM_BAD_ARGUMENT;
    RecvxRoomEntityState *state = item ? &room->item_state[index] : &room->object_state[index];
    if ((state->flags & 0x200001u) != 0x200001u) return RECVX_ROOM_OK;
    uint32_t status = state->status_flags;
    if (!item && (state->flags & 0x80u)) {
        const int parent_result = recvx_room_linked_parent_scalar(room,state,1u,&status);
        if (parent_result) return error_result(error,error_size,"alpha parent scalar required",parent_result);
    }
    if ((status & 0x1000000u) && (item || !sleep_count)) return RECVX_ROOM_OK;
    RoomAlphaContext work = {0};
    work.error = error;
    work.error_size = error_size;
    /* No joint iteration means no model/material read in the original body.
     * Execute only its count/flag tail, including the original float values. */
    if (!state->alpha_count) return source_bhControlAlphaFadeObject(state, &work);
    const RecvxRoomEntityView *entity = item ? &room->items[index] : &room->objects[index];
    RecvxMldBlockView accepted, material;
    int root_present;
    int result = recvx_room_entity_model_view(room, item, index, &accepted,
        &root_present, error, error_size);
    if (result) return result;
    if (!root_present || !entity->material_data || entity->material_size != accepted.size ||
        recvx_effect_parse_mld(entity->material_data, entity->material_size, &material) ||
        material.object_count != accepted.object_count || material.object_offset != accepted.object_offset)
        return RECVX_ROOM_REQUIRED;
    work.model = material;
    work.data = entity->material_data;
    work.entity = entity;
    return source_bhControlAlphaFadeObject(state, &work);
}

int recvx_room_tick_object_alpha_ordered(RecvxRoomRuntimeView *room, uint32_t game_flags,
    int sleep_count, char *error, size_t error_size)
{
    if (!room || !room->resource || room->object_count > RECVX_ROOM_RUNTIME_MAX_OBJECTS ||
        room->item_count > RECVX_ROOM_RUNTIME_MAX_ITEMS) return RECVX_ROOM_BAD_ARGUMENT;
    for (unsigned group = 0; group < 2; ++group) {
        const unsigned n = group ? room->item_count : room->object_count;
        if (group && (game_flags & 0x40000000u)) continue;
        for (unsigned i = 0; i < n; ++i) {
            if (!group && (game_flags & 0x40000000u) && i >= 4) break;
            const int result = recvx_room_tick_entity_alpha_ordered(room,i,(int)group,
                sleep_count,error,error_size);
            if (result) return result;
        }
    }
    return RECVX_ROOM_OK;
}

int recvx_room_tick_objects_alpha_ordered(RecvxRoomRuntimeView *room, uint32_t game_flags,
    int sleep_count, char *error, size_t error_size)
{
    if (!room || !room->resource || room->object_count > RECVX_ROOM_RUNTIME_MAX_OBJECTS)
        return RECVX_ROOM_BAD_ARGUMENT;
    for (uint32_t i = 0; i < room->object_count; ++i) {
        if ((game_flags & 0x40000000u) && i >= 4u) break;
        const int result = recvx_room_tick_entity_alpha_ordered(room, i, 0,
            sleep_count, error, error_size);
        if (result) return result;
    }
    return RECVX_ROOM_OK;
}

static int error_result(char *error, size_t size, const char *message, int result)
{
    if (error && size) snprintf(error, size, "%s", message);
    return result;
}

/* A source parent status read does not consume its model descriptor or joint.
 * Keep that scalar identity separate from reached matrix/work admission. */
static int linked_parent_state(const RecvxRoomRuntimeView *room,
    const RecvxRoomEntityState *state, const RecvxRoomEntityState **parent,
    char *error, size_t error_size)
{
    if (!room || !state || !parent) return RECVX_ROOM_BAD_ARGUMENT;
    *parent = NULL;
    if (!state->link_valid) return RECVX_ROOM_BAD_MODEL;
    switch (state->link_parent_kind) {
    case RECVX_ROOM_LINK_ENEMY: {
        const uint32_t slot = state->link_parent_index == 0u &&
            state->linked_enemy_slot != UINT32_MAX ? state->linked_enemy_slot :
            state->link_parent_index;
        if (room->enemy_pool_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
            slot >= room->enemy_pool_count) return RECVX_ROOM_BAD_MODEL;
        if (!recvx_room_actor_graph_link_parent_valid(room,state->link_enemy_identity,slot))
            return error_result(error,error_size,"linked enemy parent generation required",RECVX_ROOM_REQUIRED);
        *parent = &room->enemy_state[slot];
        break;
    }
    case RECVX_ROOM_LINK_PLAYER:
        if (state->link_parent_index != 0u) return RECVX_ROOM_BAD_MODEL;
        *parent = &room->player_state;
        break;
    case RECVX_ROOM_LINK_OBJECT:
        if (room->object_count > RECVX_ROOM_RUNTIME_MAX_OBJECTS ||
            state->link_parent_index >= room->object_count) return RECVX_ROOM_BAD_MODEL;
        *parent = &room->object_state[state->link_parent_index];
        break;
    case RECVX_ROOM_LINK_ITEM:
        if (room->item_count > RECVX_ROOM_RUNTIME_MAX_ITEMS ||
            state->link_parent_index >= room->item_count) return RECVX_ROOM_BAD_MODEL;
        *parent = &room->item_state[state->link_parent_index];
        break;
    default:
        return error_result(error, error_size,
            "linked parent owner kind required", RECVX_ROOM_REQUIRED);
    }
    return RECVX_ROOM_OK;
}

/* No model borrow at the original parent status/flags read. */
int recvx_room_linked_parent_scalar(const RecvxRoomRuntimeView *room,
    const RecvxRoomEntityState *state,unsigned status,uint32_t *value)
{
    if(!room || !state || !value || status>1u)return RECVX_ROOM_BAD_ARGUMENT;
    if(state->link_valid && state->link_parent_kind==RECVX_ROOM_LINK_OBJECT &&
       state->link_parent_index<3u && room->equipment_parent_bound) {
        if(!room->equipment_parent_scalar)return RECVX_ROOM_REQUIRED;
        return room->equipment_parent_scalar(room,room->equipment_parent_generation,
            state->link_parent_index,status,value);
    }
    const RecvxRoomEntityState *parent=NULL;
    const int result=linked_parent_state(room,state,&parent,NULL,0);
    if(result)return result;
    if(state->link_parent_kind==RECVX_ROOM_LINK_ENEMY)
        return recvx_room_actor_graph_parent_scalar(room,state->link_enemy_identity,status,value);
    *value=status?parent->status_flags:parent->flags;
    return RECVX_ROOM_OK;
}

int recvx_room_bind_entity_poses(RecvxRoomRuntimeView *room,
    RecvxRoomObjectPose *storage, size_t capacity, char *error, size_t error_size)
{
    size_t total = 0, cursor = 0;
    RecvxRoomObjectPose *staged;
    if (!room || !room->resource || !room->resource->data ||
        room->object_count > RECVX_ROOM_RUNTIME_MAX_OBJECTS ||
        room->item_count > RECVX_ROOM_RUNTIME_MAX_ITEMS) return RECVX_ROOM_BAD_ARGUMENT;
    for (unsigned group = 0; group < 2; ++group) {
        RecvxRoomEntityView *entities = group ? room->items : room->objects;
        const uint32_t count = group ? room->item_count : room->object_count;
        for (uint32_t i = group ? 0 : 4; i < count; ++i) {
            if (entities[i].pose || entities[i].model_object_count > 256)
                return RECVX_ROOM_BAD_ARGUMENT;
            const RecvxRoomEntityView *entity = &entities[i];
            if (entity->model_data_offset != 0u && entity->model_data_offset != UINT32_MAX) {
                RecvxMldBlockView model;
                int root_present;
                const int result = recvx_room_entity_model_view(room, (int)group, i,
                    &model, &root_present, error, error_size);
                if (result) return result;
            }
            total += entity->model_object_count;
        }
    }
    if (total > capacity || (total && !storage)) return RECVX_ROOM_BAD_ARGUMENT;
    if (!total) return RECVX_ROOM_OK;
    staged = (RecvxRoomObjectPose *)malloc(total * sizeof(*staged));
    if (!staged) return RECVX_ROOM_BAD_ARGUMENT;
    int result = RECVX_ROOM_OK;
    for (unsigned group = 0; group < 2 && !result; ++group) {
        RecvxRoomEntityView *entities = group ? room->items : room->objects;
        const uint32_t count = group ? room->item_count : room->object_count;
        for (uint32_t i = group ? 0 : 4; i < count; ++i) {
            const RecvxRoomEntityView *e = &entities[i];
            if (!e->model_object_count) continue;
            RecvxMldBlockView block;
            if (e->model_data_offset > room->resource->size ||
                e->model_size > room->resource->size - e->model_data_offset ||
                recvx_effect_parse_mld(room->resource->data + e->model_data_offset, e->model_size, &block) ||
                block.object_count != e->model_object_count ||
                recvx_room_model_pose(&block, staged + cursor, e->model_object_count, error, error_size)) {
                result = error_result(error, error_size, "object/item pose import invalid", RECVX_ROOM_BAD_MODEL);
                break;
            }
            cursor += e->model_object_count;
        }
    }
    if (!result) {
        memcpy(storage, staged, total * sizeof(*storage));
        cursor = 0;
        for (unsigned group = 0; group < 2; ++group) {
            RecvxRoomEntityView *entities = group ? room->items : room->objects;
            const uint32_t count = group ? room->item_count : room->object_count;
            for (uint32_t i = group ? 0 : 4; i < count; ++i) {
                RecvxRoomEntityView *e = &entities[i];
                if (!e->model_object_count) continue;
                e->pose = storage + cursor;
                cursor += e->model_object_count;
            }
        }
    }
    free(staged);
    return result;
}

typedef struct ModelStage {
    RecvxRoomEntityState *destination, state;
    RecvxRoomObjectPose *pose_destination, *pose;
    RecvxRoomObjectWork *work_destination, *work;
    uint32_t count;
} ModelStage;

/* Read-only preparation keeps its historical borrow point and output
 * transaction; only the enemy joint comes from the current source owner. */
static int prepare_parent_work(const RecvxRoomRuntimeView *room,
    const RecvxRoomEntityState *state,RecvxRoomObjectWork *joint,
    RecvxRoomObjectWork **work,uint32_t *count,uint32_t *node,
    char *error,size_t error_size)
{
    *node=state->link_node;
    if(state->link_parent_kind==RECVX_ROOM_LINK_ENEMY) {
        const uint32_t slot=state->link_parent_index==0u &&
            state->linked_enemy_slot!=UINT32_MAX?state->linked_enemy_slot:state->link_parent_index;
        if(!state->link_valid || state->link_enemy_identity.slot!=slot)
            return error_result(error,error_size,"prepared parent identity required",RECVX_ROOM_REQUIRED);
        const int result=recvx_room_actor_graph_parent_joint(room,
            state->link_enemy_identity,state->link_node,joint->matrix);
        if(result)return error_result(error,error_size,"prepared source parent joint required",result);
        *work=joint;*count=1u;*node=0u;
        return RECVX_ROOM_OK;
    }
    return recvx_room_linked_parent_work((RecvxRoomRuntimeView *)room,state,
        work,count,NULL,error,error_size);
}

static int prepare_linked_object_draw(const RecvxRoomRuntimeView *room,
    uint32_t index, int calculate_model, const RecvxRoomObjectDrawContext *context,
    RecvxRoomLinkedObjectDraw *output, char *error, size_t error_size);

// 先由原函数验证父对象和代次，之后只替换绘制用的休眠、阴影位。
uint32_t recvx_room_draw_parent_status(const RecvxRoomDrawVisibility *visibility,
    unsigned kind, unsigned index, uint64_t epoch, uint32_t status)
{
    if (!visibility) return status;
    switch (kind) {
    case RECVX_ROOM_LINK_PLAYER:
        return recvx_room_draw_status(status, visibility->player);
    case RECVX_ROOM_LINK_ENEMY:
        if (index < visibility->enemy_count && epoch && epoch == visibility->enemy_epoch[index])
            return recvx_room_draw_status(status, visibility->enemies[index]);
        break;
    case RECVX_ROOM_LINK_OBJECT:
        if (index >= 4u && index < visibility->object_count)
            return recvx_room_draw_status(status, visibility->objects[index]);
        break;
    case RECVX_ROOM_LINK_ITEM:
        if (index < visibility->item_count)
            return recvx_room_draw_status(status, visibility->items[index]);
        break;
    }
    return status;
}

static int draw_parent_status(const RecvxRoomRuntimeView *room, const RecvxRoomEntityState *state,
    const RecvxRoomObjectDrawContext *context, uint32_t *status)
{
    const int result=recvx_room_linked_parent_scalar(room,state,1u,status);
    if (result) return result;
    const int enemy = state->link_parent_kind == RECVX_ROOM_LINK_ENEMY;
    const unsigned index = enemy ? state->link_enemy_identity.slot : state->link_parent_index;
    const uint64_t epoch = enemy ? state->link_enemy_identity.slot_generation : 0u;
    *status = recvx_room_draw_parent_status(context->visibility, state->link_parent_kind,
        index, epoch, *status);
    return RECVX_ROOM_OK;
}

static int prepare_object_draw(const RecvxRoomRuntimeView *room,
    uint32_t index, int calculate_model, const RecvxRoomObjectDrawContext *context,
    RecvxRoomLinkedObjectDraw *output, char *error, size_t error_size)
{
    if (!room || !context || !output || room->object_count > RECVX_ROOM_RUNTIME_MAX_OBJECTS ||
        index >= room->object_count) return RECVX_ROOM_BAD_ARGUMENT;
    if (room->object_state[index].flags & 0x80u)
        return prepare_linked_object_draw(room,index,calculate_model,context,output,error,error_size);
    const RecvxRoomEntityView *entity = &room->objects[index];
    RecvxRoomLinkedObjectDraw staged = {0}; staged.state = room->object_state[index];
    if (!calculate_model && context->visibility && index < context->visibility->object_count)
        recvx_room_draw_visibility_apply(&staged.state,context->visibility->objects[index]);
    const uint32_t part = entity->id >= 1000 ? (entity->id >= 1210 ? 1u : 2u) : 4u;
    if (!(context->part_flags & 4u) || !(context->part_flags & part) ||
        !(staged.state.flags & 1u) || (staged.state.model_flags & 1u) ||
        ((staged.state.status_flags & 0x1000000u) && !context->sleep_count) ||
        ((context->game_flags & 0x4000u) && (staged.state.model_flags & 0x40u))) {
        *output = staged; return RECVX_ROOM_OK;
    }
    if (!recvx_room_object_cut_visible(context, staged.state.flags, entity->hide)) {
        *output = staged; return RECVX_ROOM_OK;
    }
    /* bhDrawObject mdflg8 selects njControl3D(0x2500). In the pinned PS2
     * consumer only model clipping (0x100) is active; 0x2400 has no reader.
     * The native triangle path already clips to the camera frustum. Preserve
     * mdflg8 in the snapshot; it adds no material override or light change. */
    if (staged.state.model_flags & ~0x58u)
        return error_result(error,error_size,"object material controls required",RECVX_ROOM_REQUIRED);
    if (calculate_model) {
        const int result = recvx_room_entity_matrix(&staged.state,NULL,0,error,error_size);
        if (result) return result;
    }
    staged.visible = 1; *output = staged;
    return RECVX_ROOM_OK;
}

static int prepare_linked_object_draw(const RecvxRoomRuntimeView *room,
    uint32_t index, int calculate_model, const RecvxRoomObjectDrawContext *context,
    RecvxRoomLinkedObjectDraw *output, char *error, size_t error_size)
{
    if (!room || !context || !output || room->object_count > RECVX_ROOM_RUNTIME_MAX_OBJECTS ||
        index >= room->object_count || room->enemy_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        room->enemy_pool_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES)
        return RECVX_ROOM_BAD_ARGUMENT;
    const RecvxRoomEntityView *entity = &room->objects[index];
    RecvxRoomLinkedObjectDraw staged = {0};
    staged.state = room->object_state[index];
    if (!calculate_model && context->visibility && index < context->visibility->object_count)
        recvx_room_draw_visibility_apply(&staged.state,context->visibility->objects[index]);
    const uint32_t part = entity->id >= 1000 ? (entity->id >= 1210 ? 1u : 2u) : 4u;
    if (!(staged.state.flags & 1u) || (staged.state.model_flags & 1u) ||
        !(context->part_flags & part) || !(context->part_flags & 4u)) {
        *output = staged;
        return RECVX_ROOM_OK;
    }
    if (!(staged.state.flags & 0x80u)) return RECVX_ROOM_BAD_MODEL;
    RecvxRoomObjectWork joint = {0};
    RecvxRoomObjectWork *work = NULL; uint32_t count = 0, node = staged.state.link_node;
    uint32_t parent_status = 0;
    if (calculate_model) {
        const int result = prepare_parent_work(room,&staged.state,&joint,
            &work,&count,&node,error,error_size);
        if (result) return result;
    }
    const int parent_result = calculate_model ?
        recvx_room_linked_parent_scalar(room,&staged.state,1u,&parent_status) :
        draw_parent_status(room,&staged.state,context,&parent_status);
    if (parent_result) return error_result(error,error_size,"linked draw parent scalar required",parent_result);
    staged.state.status_flags = (staged.state.status_flags & ~0x01000000u) |
        (parent_status & 0x01000000u);
    if (((staged.state.status_flags & 0x01000000u) && !context->sleep_count) ||
        ((context->game_flags & 0x4000u) && (staged.state.model_flags & 0x40u))) {
        *output = staged;
        return RECVX_ROOM_OK;
    }
    if (!recvx_room_object_cut_visible(context, staged.state.flags, entity->hide)) {
        *output = staged; return RECVX_ROOM_OK;
    }
    /* Linked ordinary objects reach the same bhDrawObject control seam. */
    if (staged.state.model_flags & ~0x58u)
        return error_result(error, error_size, "linked object material controls required", RECVX_ROOM_REQUIRED);
    if (calculate_model) {
        RecvxRoomEntityState root = staged.state; root.link_node = node;
        const int result = recvx_room_entity_matrix(&root, work, count, error, error_size);
        if (!result) memcpy(staged.state.matrix,root.matrix,sizeof(root.matrix));
        if (result) return result;
    }
    staged.visible = 1;
    *output = staged;
    return RECVX_ROOM_OK;
}

static int prepare_item_draw(const RecvxRoomRuntimeView *room,
    uint32_t index, int calculate_model, const RecvxRoomObjectDrawContext *context,
    RecvxRoomLinkedObjectDraw *output, char *error, size_t error_size)
{
    if (!room || !context || !output || room->item_count > RECVX_ROOM_RUNTIME_MAX_ITEMS ||
        index >= room->item_count || room->enemy_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        room->enemy_pool_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES) return RECVX_ROOM_BAD_ARGUMENT;
    const RecvxRoomEntityView *entity = &room->items[index];
    RecvxRoomLinkedObjectDraw staged = {0};
    staged.state = room->item_state[index];
    if (!calculate_model && context->visibility && index < context->visibility->item_count)
        recvx_room_draw_visibility_apply(&staged.state,context->visibility->items[index]);
    if (!(context->part_flags & 8u) || !(staged.state.flags & 1u) ||
        (staged.state.status_flags & 0x01000000u) || (staged.state.model_flags & 1u)) {
        *output = staged;
        return RECVX_ROOM_OK;
    }
    if (!recvx_room_object_cut_visible(context, staged.state.flags, entity->hide)) {
        *output = staged; return RECVX_ROOM_OK;
    }
    /* mdflg10 disables item fog; mdflg40 suppresses the optional mirror pass.
     * Preserve both in the snapshot for the renderer, never clear source flags. */
    if (staged.state.model_flags & ~0x50u)
        return error_result(error, error_size, "item material controls required", RECVX_ROOM_REQUIRED);
    if (calculate_model) {
        RecvxRoomObjectWork joint = {0};
        RecvxRoomObjectWork *work = NULL;
        uint32_t count = 0, node = staged.state.link_node;
        if (staged.state.flags & 0x80u) {
            const int parent_result = prepare_parent_work(room,&staged.state,&joint,
                &work,&count,&node,error,error_size);
            if (parent_result) return parent_result;
            if (node >= count) return RECVX_ROOM_BAD_MODEL;
        }
        RecvxRoomEntityState root = staged.state; root.link_node = node;
        const int result = recvx_room_entity_matrix(&root, work, count, error, error_size);
        if (!result) memcpy(staged.state.matrix,root.matrix,sizeof(root.matrix));
        if (result) return result;
    }
    staged.visible = 1;
    *output = staged;
    return RECVX_ROOM_OK;
}

int recvx_room_prepare_object_draw(const RecvxRoomRuntimeView *room,
    uint32_t index, const RecvxRoomObjectDrawContext *context,
    RecvxRoomLinkedObjectDraw *output, char *error, size_t error_size)
{
    return prepare_object_draw(room,index,1,context,output,error,error_size);
}

int recvx_room_prepare_linked_object_draw(const RecvxRoomRuntimeView *room,
    uint32_t index, const RecvxRoomObjectDrawContext *context,
    RecvxRoomLinkedObjectDraw *output, char *error, size_t error_size)
{
    return prepare_linked_object_draw(room,index,1,context,output,error,error_size);
}

int recvx_room_prepare_item_draw(const RecvxRoomRuntimeView *room,
    uint32_t index, const RecvxRoomObjectDrawContext *context,
    RecvxRoomLinkedObjectDraw *output, char *error, size_t error_size)
{
    return prepare_item_draw(room,index,1,context,output,error,error_size);
}

int recvx_room_object_draw_gate(const RecvxRoomRuntimeView *room,
    uint32_t index, int item, const RecvxRoomObjectDrawContext *context,
    RecvxRoomLinkedObjectDraw *output, char *error, size_t error_size)
{
    if (item != 0 && item != 1) return RECVX_ROOM_BAD_ARGUMENT;
    return item ? prepare_item_draw(room,index,0,context,output,error,error_size) :
        prepare_object_draw(room,index,0,context,output,error,error_size);
}

/* bhDrawObject consumes an already-enqueued normal/half-light work.
 * Enqueue gates are not reevaluated while Game is frozen. */
int recvx_room_stored_object_draw_gate(const RecvxRoomRuntimeView *room,
    unsigned index,unsigned group,const RecvxRoomObjectDrawContext *context,
    RecvxRoomLinkedObjectDraw *output,char *error,size_t error_size)
{
    unsigned count=0;
    if(!context || !output || index<4u || group>=2u ||
       recvx_room_object_list_count(room,group,&count))return RECVX_ROOM_REQUIRED;
    unsigned found=0;
    for(unsigned ordinal=0;ordinal<count;++ordinal) {
        unsigned candidate=0;
        if(recvx_room_object_list_index(room,group,ordinal,&candidate))return RECVX_ROOM_REQUIRED;
        if(candidate==index)found=1;
    }
    if(!found)return RECVX_ROOM_REQUIRED;
    RecvxRoomLinkedObjectDraw staged={0};staged.state=room->object_state[index];
    if(!(context->part_flags&4u)){*output=staged;return RECVX_ROOM_OK;}
    const RecvxRoomEntityView *entity=&room->objects[index];
    // 普通及半光队列保留原入队判定，绘制时只核休眠位，不重判模型隐藏位。
    if(context->visibility && index<context->visibility->object_count)
        staged.state.status_flags=recvx_room_draw_status(staged.state.status_flags,context->visibility->objects[index]);
    if(staged.state.flags&0x80u) {
        uint32_t status=0;
        const int result=draw_parent_status(room,&staged.state,context,&status);
        if(result)return error_result(error,error_size,"stored object parent scalar required",result);
        staged.state.status_flags=(staged.state.status_flags&~0x1000000u)|
            (status&0x1000000u);
        if(entity->id>=1210u && !(context->part_flags&1u)) {
            *output=staged;return RECVX_ROOM_OK;
        }
    }
    if(((staged.state.status_flags&0x1000000u) && !context->sleep_count) ||
       ((context->game_flags&0x4000u) && (staged.state.model_flags&0x40u))) {
        *output=staged;return RECVX_ROOM_OK;
    }
    if (!recvx_room_object_cut_visible(context, staged.state.flags, entity->hide)) {
        *output = staged; return RECVX_ROOM_OK;
    }
    /* mdflg1 belongs to enqueue only; the model consumer has no second gate. */
    if(staged.state.model_flags&~0x59u)
        return error_result(error,error_size,"stored object material controls required",RECVX_ROOM_REQUIRED);
    staged.visible=1;*output=staged;return RECVX_ROOM_OK;
}

/* Source special draw has only CUT visibility, then its live type switch.
 * Stored membership already witnesses the enqueue decision, including freeze.
 * Do not borrow a linked parent or reevaluate active/mdflg1/sleep here. */
int recvx_room_stored_special_draw_gate(const RecvxRoomRuntimeView *room,
    unsigned index,const RecvxRoomObjectDrawContext *context,
    RecvxRoomLinkedObjectDraw *output,char *error,size_t error_size)
{
    (void)error;(void)error_size;
    unsigned count=0;
    if(!context || !output || index<4u ||
       recvx_room_object_list_count(room,2u,&count))return RECVX_ROOM_REQUIRED;
    unsigned found=0;
    for(unsigned ordinal=0;ordinal<count;++ordinal) {
        unsigned candidate=0;
        if(recvx_room_object_list_index(room,2u,ordinal,&candidate))return RECVX_ROOM_REQUIRED;
        if(candidate==index)found=1;
    }
    if(!found)return RECVX_ROOM_REQUIRED;
    RecvxRoomLinkedObjectDraw staged={0};staged.state=room->object_state[index];
    if(!(context->part_flags&4u)){*output=staged;return RECVX_ROOM_OK;}
    const RecvxRoomEntityView *entity=&room->objects[index];
    if (!recvx_room_object_cut_visible(context, staged.state.flags, entity->hide)) {
        *output = staged; return RECVX_ROOM_OK;
    }
    unsigned type=0;
    const int result=recvx_room_object_control_type(room,index,&type);
    if(result)return result;
    staged.visible=type==5u;
    *output=staged;return RECVX_ROOM_OK;
}

static int active_model(RecvxRoomRuntimeView *room, uint32_t slot, uint32_t model_number,
    RecvxRoomObjectPose **pose, RecvxRoomObjectWork **work, uint32_t *count)
{
    uint32_t record = UINT32_MAX;
    if (slot >= room->enemy_pool_count) return RECVX_ROOM_BAD_ARGUMENT;
    for (uint32_t i = 0; i < room->enemy_count; ++i) {
        if (room->enemy_pool_slot[i] != slot) continue;
        if (record != UINT32_MAX) return RECVX_ROOM_BAD_MODEL;
        record = i;
    }
    if (record == UINT32_MAX) return RECVX_ROOM_REQUIRED;
    RecvxRoomEnemyContainer *container = &room->enemy_models[record];
    if (container->model_count > RECVX_ROOM_ENEMY_MAX_MODELS) return RECVX_ROOM_BAD_MODEL;
    if (!container->model_count) { *count = 0; return RECVX_ROOM_OK; }
    if (model_number >= container->model_count) return RECVX_ROOM_BAD_MODEL;
    RecvxRoomEnemyModel *model = &container->models[model_number];
    *pose = model->pose; *work = model->object_work; *count = model->object_count;
    if (model->face_hierarchy) {
        *pose = RECVX_ROOM_FACE_POSE(model->face_hierarchy);
        *work = RECVX_ROOM_FACE_WORK(model->face_hierarchy);
        *count = model->face_hierarchy->count;
    }
    if (!*pose || !*work || !*count || *count > 256) return RECVX_ROOM_REQUIRED;
    return RECVX_ROOM_OK;
}

int recvx_room_linked_parent_work(RecvxRoomRuntimeView *room,
    const RecvxRoomEntityState *state, RecvxRoomObjectWork **work,
    uint32_t *count, const RecvxRoomEntityState **parent_state,
    char *error, size_t error_size)
{
    if (!room || !state || !work || !count) return RECVX_ROOM_BAD_ARGUMENT;
    *work = NULL; *count = 0;
    if (parent_state) *parent_state = NULL;
    if(state->link_valid && state->link_parent_kind==RECVX_ROOM_LINK_OBJECT &&
       state->link_parent_index<3u && room->equipment_parent_bound) {
        if(!room->equipment_parent_work)
            return error_result(error,error_size,"linked equipment parent work required",RECVX_ROOM_REQUIRED);
        const int result=room->equipment_parent_work(room,room->equipment_parent_generation,
            state->link_parent_index,work,count);
        if(result)return error_result(error,error_size,"linked equipment parent work required",result);
        if(!*work || !*count || *count>256u)
            return error_result(error,error_size,"linked equipment parent work invalid",RECVX_ROOM_BAD_MODEL);
        /* There is no room entity-state alias for the session parent. */
        return RECVX_ROOM_OK;
    }
    const RecvxRoomEntityState *parent = NULL;
    const int parent_result = linked_parent_state(room, state, &parent, error, error_size);
    if (parent_result) return parent_result;
    if (parent_state) *parent_state = parent;
    switch (state->link_parent_kind) {
    case RECVX_ROOM_LINK_ENEMY: {
        const uint32_t slot = state->link_parent_index == 0u &&
            state->linked_enemy_slot != UINT32_MAX ? state->linked_enemy_slot :
            state->link_parent_index;
        RecvxRoomObjectPose *pose = NULL;
        return active_model(room, slot, room->actor_state[slot].model_number,
            &pose, work, count);
    }
    case RECVX_ROOM_LINK_PLAYER:
        *work = room->player_model_work;
        *count = room->player_model_work_count;
        break;
    case RECVX_ROOM_LINK_OBJECT:
        *work = room->objects[state->link_parent_index].object_work;
        *count = room->objects[state->link_parent_index].model_object_count;
        break;
    case RECVX_ROOM_LINK_ITEM:
        *work = room->items[state->link_parent_index].object_work;
        *count = room->items[state->link_parent_index].model_object_count;
        break;
    default:
        return error_result(error, error_size,
            "linked parent owner kind required", RECVX_ROOM_REQUIRED);
    }
    if (!*work || !*count || *count > 256u)
        return error_result(error, error_size,
            "linked parent model work missing", RECVX_ROOM_BAD_MODEL);
    return RECVX_ROOM_OK;
}

static int stage_model(ModelStage *stage, RecvxRoomEntityState *state,
    RecvxRoomObjectPose *pose, RecvxRoomObjectWork *work, uint32_t count)
{
    if (!pose || !work || !count || count > 256) return RECVX_ROOM_REQUIRED;
    stage->destination = state; stage->state = *state;
    stage->pose_destination = pose; stage->work_destination = work; stage->count = count;
    stage->pose = (RecvxRoomObjectPose *)malloc(count * sizeof(*pose));
    stage->work = (RecvxRoomObjectWork *)malloc(count * sizeof(*work));
    if (!stage->pose || !stage->work) return RECVX_ROOM_BAD_ARGUMENT;
    memcpy(stage->pose, pose, count * sizeof(*pose));
    memcpy(stage->work, work, count * sizeof(*work));
    return RECVX_ROOM_OK;
}

static int evaluate(ModelStage *stage, const RecvxRoomObjectWork *parent, uint32_t count,
    char *error, size_t error_size)
{
    int result = recvx_room_entity_matrix(&stage->state, parent, count, error, error_size);
    return result ? result : recvx_room_calc_tree(stage->pose, stage->count, stage->work,
                                                  stage->state.matrix, error, error_size);
}

/* Event object/item transactions keep their staged success-only publication.
 * Borrow an enemy joint by value; restore the logical selector before publish. */
static int evaluate_entity(RecvxRoomRuntimeView *room,ModelStage *stage,
    char *error,size_t error_size)
{
    RecvxRoomObjectWork joint={0};
    RecvxRoomObjectWork *parent=NULL;uint32_t count=0;
    if(stage->state.flags&0x80u) {
        if(stage->state.link_parent_kind==RECVX_ROOM_LINK_ENEMY) {
            const uint32_t slot=stage->state.link_parent_index==0u &&
                stage->state.linked_enemy_slot!=UINT32_MAX?
                stage->state.linked_enemy_slot:stage->state.link_parent_index;
            if(!stage->state.link_valid || stage->state.link_enemy_identity.slot!=slot)
                return error_result(error,error_size,"model transaction parent identity required",RECVX_ROOM_REQUIRED);
            const int result=recvx_room_actor_graph_parent_joint(room,
                stage->state.link_enemy_identity,stage->state.link_node,joint.matrix);
            if(result)return error_result(error,error_size,"model transaction source parent joint required",result);
            const uint32_t node=stage->state.link_node;
            stage->state.link_node=0u;
            const int evaluated=evaluate(stage,&joint,1u,error,error_size);
            stage->state.link_node=node;
            return evaluated;
        }
        const int result=recvx_room_linked_parent_work(room,&stage->state,&parent,
            &count,NULL,error,error_size);
        if(result)return result;
    }
    return evaluate(stage,parent,count,error,error_size);
}

/* Keep the player's unresolved-parent rejection at the reached scan entry.
 * A logical identity outside a known pool is not evidence of an unrelated work. */
static int player_link_parent_known(const RecvxRoomRuntimeView *room,
    const RecvxRoomEntityState *state)
{
    if (!state->link_valid) return 0;
    switch (state->link_parent_kind) {
    case RECVX_ROOM_LINK_PLAYER:
        return state->link_parent_index == 0u;
    case RECVX_ROOM_LINK_ENEMY: {
        const uint32_t slot = state->link_parent_index == 0u &&
            state->linked_enemy_slot != UINT32_MAX ? state->linked_enemy_slot :
            state->link_parent_index;
        return slot < room->enemy_pool_count;
    }
    case RECVX_ROOM_LINK_OBJECT:
        return state->link_parent_index < room->object_count;
    case RECVX_ROOM_LINK_ITEM:
        return state->link_parent_index < room->item_count;
    default: return 0;
    }
}

static int linked_parent_matches(const RecvxRoomEntityState *state,
    int root_kind, uint32_t index)
{
    if (!state || !state->link_valid) return 0;
    if (root_kind == 0)
        return state->link_parent_kind == RECVX_ROOM_LINK_PLAYER &&
            state->link_parent_index == 0u;
    if (state->link_parent_kind == (uint8_t)(root_kind == 1 ? RECVX_ROOM_LINK_ENEMY :
        root_kind == 2 ? RECVX_ROOM_LINK_OBJECT : RECVX_ROOM_LINK_ITEM)) {
        const uint32_t parent = state->link_parent_kind == RECVX_ROOM_LINK_ENEMY &&
            state->link_parent_index == 0u && state->linked_enemy_slot != UINT32_MAX ?
            state->linked_enemy_slot : state->link_parent_index;
        return parent == index;
    }
    return 0;
}

int recvx_room_calc_entity_model(RecvxRoomRuntimeView *room, uint32_t index, int item,
    char *error, size_t error_size)
{
    ModelStage stage = {0};
    if (error && error_size) *error = 0;
    if (!room || (item != 0 && item != 1) ||
        room->object_count > RECVX_ROOM_RUNTIME_MAX_OBJECTS ||
        room->item_count > RECVX_ROOM_RUNTIME_MAX_ITEMS ||
        room->enemy_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        room->enemy_pool_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        index >= (item ? room->item_count : room->object_count))
        return RECVX_ROOM_BAD_ARGUMENT;
    /* Reserved object slots0..3 belong to the player's equipment model owner. */
    if (!item && index < 4u)
        return error_result(error, error_size, "bhCalcModel equipment owner required", RECVX_ROOM_REQUIRED);
    RecvxRoomEntityView *entity = item ? &room->items[index] : &room->objects[index];
    int result = stage_model(&stage, item ? &room->item_state[index] : &room->object_state[index],
        entity->pose, entity->object_work, entity->model_object_count);
    if (result) goto done;
    result = evaluate_entity(room, &stage, error, error_size);
    if (!result) {
        *stage.destination = stage.state;
        memcpy(stage.work_destination, stage.work, stage.count * sizeof(*stage.work));
    }
done:
    if (result && error && error_size && !*error)
        snprintf(error, error_size, "bhCalcModel %s binding incomplete (%d)", item ? "item" : "object", result);
    free(stage.pose); free(stage.work);
    return result;
}

int recvx_room_tick_entity_model(RecvxRoomRuntimeView *room, uint32_t index, int item,
    int sleep_count, char *error, size_t error_size)
{
    if (!room || room->object_count > RECVX_ROOM_RUNTIME_MAX_OBJECTS ||
        room->item_count > RECVX_ROOM_RUNTIME_MAX_ITEMS || (item != 0 && item != 1) ||
        index >= (item ? room->item_count : room->object_count)) return RECVX_ROOM_BAD_ARGUMENT;
    if (!item && index < 4u)
        return error_result(error,error_size,"bhCalcModel equipment owner required",RECVX_ROOM_REQUIRED);
    RecvxRoomEntityState *state = item ? &room->item_state[index] : &room->object_state[index];
    RecvxRoomObjectWork *parent_work = NULL;
    uint32_t parent_count = 0;
    if (!item && (state->flags & 0x80u)) {
        uint32_t parent_status = 0;
        const int result = recvx_room_linked_parent_scalar(room,state,1u,&parent_status);
        if (result) return error_result(error,error_size,"model parent scalar required",result);
        state->status_flags = (state->status_flags & ~0x1000000u) |
            (parent_status & 0x1000000u);
    }
    if (!(state->flags & 1u) || ((state->status_flags & 0x1000000u) &&
        (item || !sleep_count))) return RECVX_ROOM_OK;
    if (error && error_size) *error = 0;
    int result = room->enemy_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        room->enemy_pool_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ?
        RECVX_ROOM_BAD_ARGUMENT : RECVX_ROOM_OK;
    if (!result && (state->flags & 0x80u) &&
        state->link_parent_kind != RECVX_ROOM_LINK_ENEMY)
        result = recvx_room_linked_parent_work(room,state,&parent_work,
            &parent_count,NULL,error,error_size);
    if (!result)
        result = recvx_room_calc_entity_model_ordered(room,index,item,
            parent_work,parent_count,error,error_size);
    if (result) {
        if (error && error_size && !*error)
            snprintf(error,error_size,"bhCalcModel %s binding incomplete (%d)",item ? "item" : "object",result);
        fprintf(stderr,"Native boundary failure: boundary=object.model.frame-publication "
            "caller=bhControlObjItm/bhCalcModel kind=%s index=%u flags=0x%08x "
            "status=0x%08x result=%d reason=%s prior_work_writes=retained\n",
            item ? "item" : "object",index,state->flags,state->status_flags,result,
            error && error_size ? error : "");
        return result;
    }
    return RECVX_ROOM_OK;
}

int recvx_room_tick_entity_models(RecvxRoomRuntimeView *room, uint32_t callback_flags,
    int sleep_count, char *error, size_t error_size)
{
    if (!room || room->object_count > RECVX_ROOM_RUNTIME_MAX_OBJECTS ||
        room->item_count > RECVX_ROOM_RUNTIME_MAX_ITEMS) return RECVX_ROOM_BAD_ARGUMENT;
    if (callback_flags & 0x40000000u) return RECVX_ROOM_OK;
    /* bhControlObjItm ends each active work with bhCalcModel, even when its
     * draw is hidden by the CUT or material flags. Event root/node writes
     * must reach the room-owned matrices before Camera and Light consume
     * them; a presenter-local calculation cannot publish this dependency.
     * Equipment slots0..3 keep the player model owner. Controllers/motion
     * remain with their existing owners and are not advanced here. */
    for (unsigned item = 0; item < 2u; ++item) {
        const unsigned count = item ? room->item_count : room->object_count;
        for (unsigned i = item ? 0u : 4u; i < count; ++i) {
            const int result = recvx_room_tick_entity_model(room,i,(int)item,
                sleep_count,error,error_size);
            if (result) return result;
        }
    }
    return RECVX_ROOM_OK;
}

int recvx_room_tick_objects_models(RecvxRoomRuntimeView *room, uint32_t callback_flags,
    int sleep_count, char *error, size_t error_size)
{
    if (!room || room->object_count > RECVX_ROOM_RUNTIME_MAX_OBJECTS)
        return RECVX_ROOM_BAD_ARGUMENT;
    if (callback_flags & 0x40000000u) return RECVX_ROOM_OK;
    for (uint32_t i = 4u; i < room->object_count; ++i) {
        const int result = recvx_room_tick_entity_model(room, i, 0,
            sleep_count, error, error_size);
        if (result) return result;
    }
    return RECVX_ROOM_OK;
}

int recvx_room_object_list_begin(RecvxRoomRuntimeView *room,uint64_t generation)
{
    if(!room || !generation || generation!=room->actor_graph_generation)
        return RECVX_ROOM_REQUIRED;
    memset(room->object_draw_list_count,0,sizeof(room->object_draw_list_count));
    room->object_draw_list_generation=generation;
    return RECVX_ROOM_OK;
}

int recvx_room_object_list_enqueue(RecvxRoomRuntimeView *room,unsigned index,
    uint32_t part_flags,char *error,size_t error_size)
{
    if(!room || index<4u || index>=room->object_count ||
       room->object_draw_list_generation!=room->actor_graph_generation ||
       !room->object_draw_list_generation)return RECVX_ROOM_REQUIRED;
    const RecvxRoomEntityState *state=&room->object_state[index];
    if(state->model_flags&1u)return RECVX_ROOM_OK;
    RecvxMldBlockView model;int root_present;
    const int result=recvx_room_entity_model_view(room,0,index,&model,&root_present,error,error_size);
    if(result)return result;
    if(!root_present)return RECVX_ROOM_OK;
    unsigned group=0;
    if(recvx_room_object_draw_group(room,index,&group))return RECVX_ROOM_REQUIRED;
    const unsigned id=room->objects[index].id;
    if(id>=1000u) {
        if(!(((part_flags&1u) && id>=1210u) || ((part_flags&2u) && id<1210u)))
            return RECVX_ROOM_OK;
    } else if(!(part_flags&4u))return RECVX_ROOM_OK;
    if(group>=3u || room->object_draw_list_count[group]>=32u)
        return error_result(error,error_size,"object stored32 enqueue capacity required",RECVX_ROOM_REQUIRED);
    room->object_draw_list[group][room->object_draw_list_count[group]++]=index;
    return RECVX_ROOM_OK;
}

int recvx_room_equipment_list_enqueue(RecvxRoomRuntimeView *room,unsigned index,
    uint32_t model_flags,const RecvxMldBlockView *model,unsigned id,
    uint32_t part_flags,char *error,size_t error_size)
{
    if(!room || index>=3u || !room->object_draw_list_generation ||
       room->object_draw_list_generation!=room->actor_graph_generation)return RECVX_ROOM_REQUIRED;
    if(model_flags&1u)return RECVX_ROOM_OK;
    if(!model)return error_result(error,error_size,"equipment stored model owner required",RECVX_ROOM_REQUIRED);
    if(model->object_offset==UINT32_MAX)return RECVX_ROOM_OK;
    if(!model->data || !model->object_count || !model->size)
        return error_result(error,error_size,"equipment stored model extent required",RECVX_ROOM_REQUIRED);
    /* Installed bhSetWeapon/lkmtab identities are half-light equipment. */
    if(id<1000u)return error_result(error,error_size,"equipment stored dispatch identity required",RECVX_ROOM_REQUIRED);
    if(!(((part_flags&1u) && id>=1210u) || ((part_flags&2u) && id<1210u)))return RECVX_ROOM_OK;
    if(room->object_draw_list_count[1]>=32u)
        return error_result(error,error_size,"equipment stored32 enqueue capacity required",RECVX_ROOM_REQUIRED);
    room->object_draw_list[1][room->object_draw_list_count[1]++]=index;
    return RECVX_ROOM_OK;
}

int recvx_room_object_list_count(const RecvxRoomRuntimeView *room,unsigned group,unsigned *count)
{
    if(!room || !count || group>=3u || !room->object_draw_list_generation ||
       room->object_draw_list_generation!=room->actor_graph_generation ||
       room->object_draw_list_count[group]>32u)return RECVX_ROOM_REQUIRED;
    *count=room->object_draw_list_count[group];
    return RECVX_ROOM_OK;
}

int recvx_room_object_list_index(const RecvxRoomRuntimeView *room,unsigned group,
    unsigned ordinal,unsigned *index)
{
    unsigned count=0;
    if(!index || recvx_room_object_list_count(room,group,&count) || ordinal>=count)
        return RECVX_ROOM_REQUIRED;
    const unsigned value=room->object_draw_list[group][ordinal];
    if(value<3u) { if(group!=1u)return RECVX_ROOM_REQUIRED; }
    else if(value<4u || value>=room->object_count)return RECVX_ROOM_REQUIRED;
    *index=value;return RECVX_ROOM_OK;
}

/* bhControlObjItm reads the linked parent status before sleep/active gates.
 * Reuse the existing room scalar parent mapping; do not borrow a model/joint
 * before an active controller actually reaches its link-position boundary. */
int recvx_room_object_entry_gate(RecvxRoomRuntimeView *room,unsigned index,
    int sleep_count,int *entered,char *error,size_t error_size)
{
    if(!room || !entered || index<4u || index>=room->object_count ||
       room->object_count>RECVX_ROOM_RUNTIME_MAX_OBJECTS)return RECVX_ROOM_BAD_ARGUMENT;
    *entered=0;
    RecvxRoomEntityState *state=&room->object_state[index];
    if(state->flags&0x80u) {
        uint32_t status=0;
        const int result=recvx_room_linked_parent_scalar(room,state,1u,&status);
        if(result)return error_result(error,error_size,"object entry parent scalar required",result);
        state->status_flags=(state->status_flags&~0x1000000u)|(status&0x1000000u);
    }
    *entered=(!(state->status_flags&0x1000000u) || sleep_count) && (state->flags&1u);
    return RECVX_ROOM_OK;
}

/* The reached production suffix never repeats entry admission after its
 * controller. Standalone compatibility callers still perform their own gate.
 * Both routes share room scalar/root/O_WORK and alpha -> ordered model. */
static int objects_tail_range(RecvxRoomRuntimeView *room, uint32_t callback_flags,
    int sleep_count, char *error, size_t error_size,unsigned first,unsigned limit,
    int entry_checked)
{
    if (error && error_size) *error = 0;
    if (!room || !room->resource || first>limit || limit>room->object_count ||
        room->object_count > RECVX_ROOM_RUNTIME_MAX_OBJECTS ||
        room->item_count > RECVX_ROOM_RUNTIME_MAX_ITEMS) return RECVX_ROOM_BAD_ARGUMENT;
    if (callback_flags & 0x40000000u) return RECVX_ROOM_OK;
    for (uint32_t i = first; i < limit; ++i) {
        RecvxRoomEntityState *state = &room->object_state[i];
        if (!entry_checked) {
            if (state->flags & 0x80u) {
                uint32_t parent_status = 0;
                const int result = recvx_room_linked_parent_scalar(room,state,1u,&parent_status);
                if (result) return error_result(error,error_size,"tail parent scalar required",result);
                state->status_flags = (state->status_flags & ~0x1000000u) |
                    (parent_status & 0x1000000u);
            }
            if ((state->status_flags & 0x1000000u) && !sleep_count) continue;
            if (!(state->flags & 1u)) continue;
        }
        if (state->flags & 0x200000u) {
            RecvxRoomEnteredAlphaOperands alpha;
            alpha.flags = state->flags;
            alpha.first = (int32_t)state->alpha_first;
            alpha.count = (int32_t)state->alpha_count;
            alpha.target = state->alpha_target;
            alpha.remaining = state->alpha_frames;
            const int result = recvx_room_control_alpha_entered(room, i, 0, &alpha,
                error, error_size);
            /* A later material refusal keeps the scalar/material prefix. */
            state->flags = alpha.flags;
            state->alpha_frames = alpha.remaining;
            if (result) return result;
        }
        RecvxRoomObjectWork *parent_work = NULL;
        uint32_t parent_count = 0;
        int result = room->enemy_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
            room->enemy_pool_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ?
            RECVX_ROOM_BAD_ARGUMENT : RECVX_ROOM_OK;
        if (!result && (state->flags & 0x80u) &&
            state->link_parent_kind != RECVX_ROOM_LINK_ENEMY)
            result = recvx_room_linked_parent_work(room, state, &parent_work,
                &parent_count, NULL, error, error_size);
        if (!result)
            result = recvx_room_calc_entity_model_ordered(room, i, 0,
                parent_work, parent_count, error, error_size);
        if (result) {
            if (error && error_size && !*error)
                snprintf(error, error_size, "bhCalcModel object tail binding incomplete (%d)", result);
            fprintf(stderr, "Native boundary failure: boundary=object.model.frame-publication "
                "caller=bhControlObjItm/bhCalcModel kind=object index=%u flags=0x%08x "
                "status=0x%08x result=%d reason=%s prior_work_writes=retained\n",
                i, state->flags, state->status_flags, result,
                error && error_size ? error : "");
            return result;
        }
    }
    return RECVX_ROOM_OK;
}

int recvx_room_tick_objects_tail_ordered(RecvxRoomRuntimeView *room,uint32_t callback_flags,
    int sleep_count,char *error,size_t error_size)
{
    if(!room || !room->resource || room->object_count>RECVX_ROOM_RUNTIME_MAX_OBJECTS ||
       room->item_count>RECVX_ROOM_RUNTIME_MAX_ITEMS)return RECVX_ROOM_BAD_ARGUMENT;
    /* Preserve the existing equipment alpha route. Their actual model owners
     * have already run and are never sent through the generic model service. */
    for (uint32_t i = 0; i < room->object_count && i < 4u; ++i) {
        const int result = recvx_room_tick_entity_alpha_ordered(room, i, 0,
            sleep_count, error, error_size);
        if (result) return result;
    }
    return objects_tail_range(room,callback_flags,sleep_count,error,error_size,
        room->object_count<4u?room->object_count:4u,room->object_count,0);
}

int recvx_room_tick_object_tail_index(RecvxRoomRuntimeView *room,uint32_t callback_flags,
    int sleep_count,unsigned index,char *error,size_t error_size)
{
    if(!room || index<4u || index>=room->object_count)return RECVX_ROOM_BAD_ARGUMENT;
    return objects_tail_range(room,callback_flags,sleep_count,error,error_size,index,index+1u,0);
}

int recvx_room_tick_object_tail_entered(RecvxRoomRuntimeView *room,unsigned index,
    char *error,size_t error_size)
{
    if(!room || index<4u || index>=room->object_count)return RECVX_ROOM_BAD_ARGUMENT;
    return objects_tail_range(room,0u,0,error,error_size,index,index+1u,1);
}

int recvx_room_calc_procedural_effect_model(RecvxRoomRuntimeView *room,
    RecvxEffectInstancePool *pool, uint32_t slot, char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!room || !pool || slot >= RECVX_EFFECT_INSTANCE_CAPACITY ||
        room->enemy_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        room->enemy_pool_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        room->object_count > RECVX_ROOM_RUNTIME_MAX_OBJECTS ||
        room->item_count > RECVX_ROOM_RUNTIME_MAX_ITEMS) return RECVX_ROOM_BAD_ARGUMENT;
    RecvxEffectInstance *effect = &pool->instances[slot];
    /* bhInitEffect realizes only efm0/1/7/13. bhSetRoomMdl writes texture
     * offsets into efm30..99/400..449. The procedural100..399 range retains
     * the initialized zero-node ML_WORK, so bhCalcTree has no node writes.
     * Do not infer a zero-node model from an arbitrary missing resource. */
    if (!pool->manifest || !pool->graph || effect->id < 100u || effect->id >= 400u ||
        effect->model_root || !pool->manifest->block_count ||
        pool->manifest->block_count != pool->graph->block_count ||
        pool->manifest->block_count > RECVX_EFFECT_RUNTIME_MAX_BLOCKS)
        return error_result(error, error_size, "bhCalcModel procedural empty-model provenance required", RECVX_ROOM_REQUIRED);
    for (unsigned i = 0; i < pool->manifest->block_count; ++i)
        if (pool->manifest->blocks[i].effect_index == effect->id)
            return error_result(error, error_size, "bhCalcModel effect model tree required", RECVX_ROOM_REQUIRED);
    RecvxRoomEntityState state = {0};
    state.flags = effect->flags; state.link_valid = 1; state.link_node = effect->link_node;
    memcpy(state.position, effect->position, sizeof(state.position));
    memcpy(state.angles, effect->angle, sizeof(state.angles));
    memcpy(state.link_offset, effect->link_offset, sizeof(state.link_offset));
    memcpy(state.matrix, effect->matrix, sizeof(state.matrix));
    RecvxRoomObjectWork *parent = NULL;
    uint32_t parent_count = 0;
    if (state.flags & 0x80u) {
        const uint32_t index = effect->link_index;
        if (effect->link_kind == 2u) {
            if (index >= room->enemy_pool_count) return RECVX_ROOM_BAD_MODEL;
            RecvxRoomObjectPose *pose = NULL;
            int result = active_model(room, index, room->actor_state[index].model_number,
                &pose, &parent, &parent_count);
            if (result) return result;
        } else if (effect->link_kind == 3u || effect->link_kind == 4u) {
            state.link_parent_kind=effect->link_kind==4u?RECVX_ROOM_LINK_ITEM:RECVX_ROOM_LINK_OBJECT;
            state.link_parent_index=index;
            const int result=recvx_room_linked_parent_work(room,&state,&parent,
                &parent_count,NULL,error,error_size);
            if(result)return result;
        } else return error_result(error, error_size, "bhCalcModel effect parent owner required", RECVX_ROOM_REQUIRED);
    }
    int result = recvx_room_entity_matrix(&state, parent, parent_count, error, error_size);
    if (!result) memcpy(effect->matrix, state.matrix, sizeof(effect->matrix));
    return result;
}

int recvx_room_calc_enemy_model(RecvxRoomRuntimeView *room, uint32_t slot,
    char *error, size_t error_size)
{
    ModelStage stage = {0};
    RecvxRoomObjectPose *pose = NULL;
    RecvxRoomObjectWork *work = NULL, *parent = NULL;
    uint32_t count = 0, parent_count = 0;
    if (error && error_size) *error = 0;
    if (!room || room->enemy_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        room->enemy_pool_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES || slot >= room->enemy_pool_count ||
        room->actor_state[slot].pool_slot != slot) return RECVX_ROOM_BAD_ARGUMENT;
    int result = active_model(room, slot, room->actor_state[slot].model_number, &pose, &work, &count);
    if (result) goto done;
    result = stage_model(&stage, &room->enemy_state[slot], pose, work, count);
    if (result) goto done;
    if (stage.state.flags & 0x80u) {
        const uint32_t parent_slot = stage.state.linked_enemy_slot;
        if (!stage.state.link_valid || parent_slot >= room->enemy_pool_count) {
            result = RECVX_ROOM_BAD_MODEL; goto done;
        }
        result = active_model(room, parent_slot, room->actor_state[parent_slot].model_number,
                              &pose, &parent, &parent_count);
        if (result) goto done;
    }
    result = evaluate(&stage, parent, parent_count, error, error_size);
    if (!result) {
        *stage.destination = stage.state;
        memcpy(stage.work_destination, stage.work, stage.count * sizeof(*stage.work));
    }
done:
    if (result && error && error_size && !*error)
        snprintf(error, error_size, "bhCalcModel enemy binding incomplete (%d)", result);
    free(stage.pose); free(stage.work);
    return result;
}

int recvx_room_bind_object_motion(RecvxRoomRuntimeView *room,
    RecvxRoomActorState *storage, size_t capacity)
{
    if (!room || room->object_count > RECVX_ROOM_RUNTIME_MAX_OBJECTS ||
        room->object_motion_state || room->object_motion_capacity ||
        capacity < room->object_count || (room->object_count && !storage))
        return RECVX_ROOM_BAD_ARGUMENT;
    for (uint32_t i = 0; i < room->object_count; ++i) {
        const RecvxRoomEntityView *entity = &room->objects[i];
        RecvxRoomActorState *motion = &storage[i];
        memset(motion, 0, sizeof(*motion));
        motion->id = entity->id; motion->type = entity->type & 0xffu;
        motion->floor = entity->floor; motion->model_version = entity->model_version;
        motion->pool_slot = i;
        for (unsigned axis = 0; axis < 3; ++axis)
            motion->scale[axis] = motion->previous_scale[axis] = 1;
    }
    room->object_motion_state = storage; room->object_motion_capacity = capacity;
    return RECVX_ROOM_OK;
}

typedef struct PlayerModelRoot {
    RecvxRoomActorState *actor;
    RecvxRoomEntityState *entity;
    RecvxRoomObjectPose *pose;
    RecvxRoomObjectWork *work;
    uint32_t count;
} PlayerModelRoot;

static int motion_model_links(RecvxRoomRuntimeView *room, uint32_t slot, int root_kind,
    int advance, int calculate_links, const PlayerModelRoot *player,
    const RecvxRoomActorState *proposed, RecvxEffectInstancePool *effects,
    char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!room || !proposed || root_kind < 0 || root_kind > 3 ||
        (root_kind == 0 && (!player || !player->actor || !player->entity)) ||
        room->enemy_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        room->enemy_pool_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        room->object_count > RECVX_ROOM_RUNTIME_MAX_OBJECTS ||
        room->item_count > RECVX_ROOM_RUNTIME_MAX_ITEMS ||
        (root_kind != 0 &&
         (slot >= (root_kind == 2 ? room->object_count : root_kind == 3 ? room->item_count : room->enemy_pool_count) ||
          proposed->pool_slot != slot))) return RECVX_ROOM_BAD_ARGUMENT;
    const int player_root = root_kind == 0;
    const int item_root = root_kind == 3;
    const int entity_root = root_kind == 2 || item_root;
    if (root_kind == 2 && (!room->object_motion_state ||
        slot >= room->object_motion_capacity || slot < 4u))
        return RECVX_ROOM_REQUIRED;
    if (calculate_links && !effects)
        return error_result(error, error_size, "model links effect pool required", RECVX_ROOM_REQUIRED);
    const size_t capacity = calculate_links ?
        1u + room->enemy_pool_count + room->object_count + room->item_count : 1u;
    ModelStage *stages = (ModelStage *)calloc(capacity, sizeof(*stages));
    RecvxEffectInstancePool *effect_stage = calculate_links ?
        (RecvxEffectInstancePool *)malloc(sizeof(*effect_stage)) : NULL;
    if (!stages || (calculate_links && !effect_stage)) {
        free(stages); free(effect_stage);
        return RECVX_ROOM_BAD_ARGUMENT;
    }
    if (effect_stage) memcpy(effect_stage, effects, sizeof(*effects));
    size_t used = 1;
    RecvxRoomObjectPose *pose = NULL;
    RecvxRoomObjectWork *work = NULL, *parent = NULL;
    uint32_t count = 0, parent_count = 0;
    RecvxRoomObjectPose *motion_pose = NULL;
    RecvxRoomObjectWork *motion_work = NULL;
    RecvxRoomObjectPose *alias_pose_destination = NULL;
    RecvxRoomObjectWork *alias_work_destination = NULL;
    uint32_t motion_count = 0;
    RecvxRoomActorState actor = *proposed;
    int result = RECVX_ROOM_OK;
    if (player_root) {
        if (actor.model_number) { result = RECVX_ROOM_REQUIRED; goto done; }
        pose = player->pose; work = player->work; count = player->count;
    } else if (entity_root) {
        const RecvxRoomEntityView *entity = item_root ? &room->items[slot] : &room->objects[slot];
        pose = entity->pose; work = entity->object_work;
        count = entity->model_object_count;
        if (actor.model_number && !(item_root && slot == 1u && entity->id == 95u))
            result = RECVX_ROOM_REQUIRED;
    } else result = active_model(room, slot, actor.model_number, &pose, &work, &count);
    if (result) goto done;
    result = stage_model(&stages[0], player_root ? player->entity : root_kind == 2 ? &room->object_state[slot] :
                         item_root ? &room->item_state[slot] : &room->enemy_state[slot], pose, work, count);
    if (result) goto done;
    motion_count = count;
    const int source_layout_alias = item_root && slot == 1u && count == 2u &&
        room->item_count > 2u && room->items[slot].id == 95u &&
        room->items[slot + 1u].id == 104u &&
        room->items[slot + 1u].model_object_count == 3u &&
        room->items[slot + 1u].pose && room->items[slot + 1u].object_work &&
        proposed->motion_bank && proposed->motion_number < proposed->motion_bank->slot_count &&
        proposed->motion_bank->slots[proposed->motion_number].object_count == 3u;
    if (source_layout_alias) {
        /* PS2 bhSetMotion walks the contiguous O_WORK allocation according
         * to MTN::obj_num. RM_0000 item1's motion3 has three channels while
         * its MLD declares two nodes; the third source write lands on item2's
         * first work record. Consume that bounded alias in temporary storage,
         * then publish only the declared item1 hierarchy plus the exact
         * adjacent destination after the complete transaction succeeds. */
        motion_count = count + 1u;
        motion_pose = (RecvxRoomObjectPose *)malloc(motion_count * sizeof(*motion_pose));
        motion_work = (RecvxRoomObjectWork *)malloc(motion_count * sizeof(*motion_work));
        if (!motion_pose || !motion_work) { result = RECVX_ROOM_BAD_ARGUMENT; goto done; }
        memcpy(motion_pose, pose, count * sizeof(*motion_pose));
        memcpy(motion_work, work, count * sizeof(*motion_work));
        motion_pose[count] = room->items[slot + 1u].pose[0];
        motion_work[count] = room->items[slot + 1u].object_work[0];
        alias_pose_destination = room->items[slot + 1u].pose;
        alias_work_destination = room->items[slot + 1u].object_work;
        fprintf(stderr, "Room item motion bounded alias: item=%u id=%u channels=%u declared=%u alias_item=%u alias_id=%u scope=source-layout-compatibility\n",
                slot, room->items[slot].id, motion_count, count, slot + 1u,
                room->items[slot + 1u].id);
    }
    if (!entity_root && (stages[0].state.flags & 0x80u)) {
        result = recvx_room_linked_parent_work(room, &stages[0].state, &parent,
            &parent_count, NULL, error, error_size);
        if (result) goto done;
    }
    int loop_result;
    result = recvx_room_set_motion(&actor, advance ? actor.motion_add : 0,
        advance ? actor.motion_mode : 0,
        motion_pose ? motion_pose : stages[0].pose, motion_count,
        motion_work ? motion_work : stages[0].work, &loop_result, error, error_size);
    if (!result && motion_pose) {
        memcpy(stages[0].pose, motion_pose, count * sizeof(*stages[0].pose));
        memcpy(stages[0].work, motion_work, count * sizeof(*stages[0].work));
    }
    if (result) goto done;
    if (item_root && !calculate_links) {
        /* SetMotion has already updated the item and its local pose when
         * the original caller reaches CalcModel. */
        room->item_motion_state[slot] = actor;
        memcpy(stages[0].pose_destination, stages[0].pose, count * sizeof(*pose));
        if (alias_pose_destination)
            memcpy(alias_pose_destination, motion_pose + count, sizeof(*alias_pose_destination));
    }
    result = entity_root ? evaluate_entity(room,&stages[0],error,error_size) :
        evaluate(&stages[0],parent,parent_count,error,error_size);
    if (result) goto done;
    if (!calculate_links) goto publish;
    /* bhCalcLinkModel only visits direct children. No visibility/sleep filter. */
    for (uint32_t i = 0; i < room->enemy_pool_count; ++i) {
        RecvxRoomEntityState *s = &room->enemy_state[i];
        if ((root_kind == 1 && i == slot) || (s->flags & 0x81u) != 0x81u) continue;
        if (player_root && !player_link_parent_known(room, s)) {
            if (error && error_size) snprintf(error, error_size,
                "player CalcLinkModel unresolved model parent: group=0 slot=%u", i);
            result = RECVX_ROOM_REQUIRED; goto done;
        }
        if (!s->link_valid) continue;
        if (!linked_parent_matches(s, root_kind, slot)) continue;
        result = active_model(room, i, room->actor_state[i].model_number, &pose, &work, &count);
        if (result) goto done;
        if (!count) continue; /* Source mlwP == NULL gate. */
        if (player_root) {
            result = error_result(error, error_size,
                "player CalcLinkModel enemy source owner required", RECVX_ROOM_REQUIRED);
            goto done;
        }
        ModelStage *stage = &stages[used++];
        result = stage_model(stage, s, pose, work, count);
        if (!result) result = evaluate(stage, stages[0].work, stages[0].count, error, error_size);
        if (result) goto done;
    }
    for (unsigned group = 0; group < 2; ++group) {
        RecvxRoomEntityView *entities = group ? room->items : room->objects;
        RecvxRoomEntityState *states = group ? room->item_state : room->object_state;
        const uint32_t n = group ? room->item_count : room->object_count;
        for (uint32_t i = 0; i < n; ++i) {
            RecvxRoomEntityState *s = &states[i];
            /* Original CalcLinkModel excludes pp before testing child flags. */
            if (i == slot && root_kind == (group ? 3 : 2)) continue;
            if ((s->flags & 0x81u) != 0x81u) continue;
            if (player_root && !player_link_parent_known(room, s)) {
                if (error && error_size) snprintf(error, error_size,
                    "player CalcLinkModel unresolved model parent: group=%u slot=%u", group + 1u, i);
                result = RECVX_ROOM_REQUIRED; goto done;
            }
            if (!s->link_valid) continue;
            if (player_root && !group && i < 4u && entities[i].model_object_count &&
                linked_parent_matches(s, root_kind, slot)) {
                result = error_result(error, error_size,
                    "player CalcLinkModel equipment owner required", RECVX_ROOM_REQUIRED);
                goto done;
            }
            if (!linked_parent_matches(s, root_kind, slot) ||
                !entities[i].model_object_count) continue;
            /* This direct child scan bypasses linked_parent_work. Validate the
             * captured enemy allocation only for a reached matching child. */
            if (root_kind == 1 &&
                !recvx_room_actor_graph_link_parent_valid(room,s->link_enemy_identity,slot)) {
                result = error_result(error,error_size,
                    "model links enemy parent generation required",RECVX_ROOM_REQUIRED);
                goto done;
            }
            ModelStage *stage = &stages[used++];
            result = stage_model(stage, s, entities[i].pose, entities[i].object_work, entities[i].model_object_count);
            if (!result) result = evaluate(stage, stages[0].work, stages[0].count, error, error_size);
            if (result) goto done;
        }
    }
    for (uint32_t i = 0; i < RECVX_EFFECT_INSTANCE_CAPACITY; ++i) {
        RecvxEffectInstance *effect = &effect_stage->instances[i];
        if ((effect->flags & 0x81u) != 0x81u ||
            effect->link_kind != (uint32_t)(root_kind + 1) ||
            effect->link_index != slot) continue;
        RecvxRoomEntityState s = {0};
        /* Effect branch never applies bhCalcModel's 0x1000 rotation reset. */
        s.flags = 0x80; s.link_valid = 1; s.link_node = effect->link_node;
        memcpy(s.link_offset, effect->link_offset, sizeof(s.link_offset));
        memcpy(s.angles, effect->angle, sizeof(s.angles));
        result = recvx_room_entity_matrix(&s, stages[0].work, stages[0].count, error, error_size);
        if (result) goto done;
        memcpy(effect->matrix, s.matrix, sizeof(effect->matrix));
    }
publish:
    for (size_t i = 0; i < used; ++i) {
        ModelStage *stage = &stages[i];
        *stage->destination = stage->state;
        memcpy(stage->pose_destination, stage->pose, stage->count * sizeof(*stage->pose));
        memcpy(stage->work_destination, stage->work, stage->count * sizeof(*stage->work));
    }
    if (alias_pose_destination) {
        memcpy(alias_pose_destination, motion_pose + count, sizeof(*alias_pose_destination));
        memcpy(alias_work_destination, motion_work + count, sizeof(*alias_work_destination));
    }
    if (player_root) *player->actor = actor;
    else if (root_kind == 2) room->object_motion_state[slot] = actor;
    else if (item_root) room->item_motion_state[slot] = actor;
    else room->actor_state[slot] = actor;
    if (effect_stage) {
        /* Only matrices are owned by this operation. */
        for (uint32_t i = 0; i < RECVX_EFFECT_INSTANCE_CAPACITY; ++i)
            memcpy(effects->instances[i].matrix, effect_stage->instances[i].matrix,
                sizeof(effects->instances[i].matrix));
    }
done:
    if (result && error && error_size && !*error)
        snprintf(error, error_size, "motion/model/link transaction incomplete (%d)", result);
    for (size_t i = 0; i < used; ++i) { free(stages[i].pose); free(stages[i].work); }
    free(stages); free(effect_stage);
    free(motion_pose); free(motion_work);
    return result;
}

int recvx_room_player_motion_model_links(RecvxRoomRuntimeView *room,
    RecvxRoomActorState *actor, RecvxRoomEntityState *entity,
    const RecvxRoomActorState *proposed, RecvxRoomObjectPose *pose,
    RecvxRoomObjectWork *work, uint32_t count, RecvxEffectInstancePool *effects,
    char *error, size_t error_size)
{
    const PlayerModelRoot player = {actor, entity, pose, work, count};
    int result = recvx_room_actor_graph_player_model_publish(room, pose, work, count,
        entity, 0, error, error_size);
    if (!result) result = motion_model_links(room, 0, 0, 0, 1, &player, proposed, effects, error, error_size);
    if (!result) result = recvx_room_actor_graph_player_model_publish(room, pose, work, count,
        entity, 1, error, error_size);
    return result;
}

int recvx_room_motion_model_links(RecvxRoomRuntimeView *room, uint32_t slot,
    const RecvxRoomActorState *proposed, RecvxEffectInstancePool *effects,
    char *error, size_t error_size)
{
    return motion_model_links(room, slot, 1, 0, 1, NULL, proposed, effects, error, error_size);
}

int recvx_room_item_motion_model_links(RecvxRoomRuntimeView *room, uint32_t index,
    const RecvxRoomActorState *proposed, RecvxEffectInstancePool *effects,
    char *error, size_t error_size)
{
    return motion_model_links(room, index, 3, 0, 1, NULL, proposed, effects, error, error_size);
}

int recvx_room_item_motion_model(RecvxRoomRuntimeView *room, uint32_t index,
    int advance, char *error, size_t error_size)
{
    if (!room || index >= room->item_count || index >= RECVX_ROOM_RUNTIME_MAX_ITEMS)
        return RECVX_ROOM_BAD_ARGUMENT;
    return motion_model_links(room, index, 3, advance, 0, NULL,
        &room->item_motion_state[index], NULL, error, error_size);
}

int recvx_room_object_motion_model_links(RecvxRoomRuntimeView *room, uint32_t index,
    const RecvxRoomActorState *proposed, RecvxEffectInstancePool *effects,
    char *error, size_t error_size)
{
    return motion_model_links(room, index, 2, 0, 1, NULL, proposed, effects, error, error_size);
}
int recvx_room_step_object_motion_model(RecvxRoomRuntimeView *room, uint32_t index,
    const RecvxRoomActorState *proposed, RecvxEffectInstancePool *effects,
    char *error, size_t error_size)
{
    return motion_model_links(room, index, 2, 1, 0, NULL, proposed, effects, error, error_size);
}
