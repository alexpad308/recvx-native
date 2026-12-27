#include "versions/ps2/runtime/player_weapon.h"
#include "versions/ps2/runtime/actor_graph_room_api.h"
#include "versions/ps2/runtime/player_control.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "equipment_link_fields.h"
#include <math.h>

static int weapon_object_parent(const RecvxPlayerWeaponObject *object,
    const RecvxRoomRuntimeView *room, RecvxRoomEntityState *link)
{
    if (!room || object->object_room != room || !object->object_room_generation ||
        object->object_room_generation != room->equipment_parent_generation)
        return RECVX_ROOM_REQUIRED;
    if (object->object_parent < 4u) return RECVX_ROOM_BAD_MODEL;
    link->link_valid = 1;
    link->link_parent_kind = RECVX_ROOM_LINK_OBJECT;
    link->link_parent_index = object->object_parent;
    return RECVX_ROOM_OK;
}

static int weapon_object_parent_joint(const RecvxPlayerWeaponObject *object,
    const RecvxRoomRuntimeView *room, float matrix[16])
{
    RecvxRoomEntityState link = {0};
    int result = weapon_object_parent(object, room, &link);
    if (result) return result;
    RecvxRoomObjectWork *work;
    uint32_t count;
    result = recvx_room_linked_parent_work((RecvxRoomRuntimeView *)room, &link,
        &work, &count, NULL, NULL, 0);
    if (result) return result;
    if (object->link_node >= count) return RECVX_ROOM_REQUIRED;
    memcpy(matrix, work[object->link_node].matrix, 16u * sizeof(float));
    return RECVX_ROOM_OK;
}

static int weapon_player_joint(const RecvxPlayerWeaponObject *object, float matrix[16])
{
    const RecvxPlayerResource *player=object->player;
    if(!player || !player->model_count)return RECVX_ROOM_REQUIRED;
    const RecvxPlayerModel *body=&player->models[0];
    const unsigned count=body->model.object_count;
    if(!body->work || count>256u || object->link_node>=count)return RECVX_ROOM_REQUIRED;
    if(player->appearance_data)
        return recvx_player_appearance_joint(player,body->work,count,object->link_node,matrix);
    memcpy(matrix,body->work[object->link_node].matrix,16u*sizeof(float));
    return RECVX_ROOM_OK;
}

int recvx_player_weapon_anchor(const RecvxPlayerWeaponObject *object,
    float matrix[16], uint32_t *parent_status)
{
    if (!object || !matrix || !parent_status) return RECVX_ROOM_BAD_ARGUMENT;
    const RecvxRoomObjectWork *work=NULL;
    uint32_t count=0,status=0;
    float staged[16];
    const unsigned source_parent=object->enemy_room &&
        (object->enemy_room->actor_graph_owner || object->enemy_identity_valid);
    if (object->object_room) {
        const RecvxRoomRuntimeView *room = object->object_room;
        int result = recvx_player_weapon_parent_scalar(object, room, 0, 0, 1u, &status);
        if (result) return result;
        result = weapon_object_parent_joint(object, room, staged);
        if (result) return result;
    } else if (object->enemy_room) {
        const RecvxRoomRuntimeView *room=object->enemy_room;
        /* A captured production link must not resolve the reused room/slot.
         * Independent callers without a graph retain their old contract. */
        if(source_parent) {
            uint32_t source_status;
            if(!object->enemy_identity_valid || object->enemy_identity.slot!=object->enemy_slot ||
                recvx_room_actor_graph_parent_scalar(room,object->enemy_identity,1u,&source_status))
                return RECVX_ROOM_REQUIRED;
            status=source_status;
            const int result=recvx_room_actor_graph_parent_joint(room,object->enemy_identity,
                object->link_node,staged);
            if(result) return result;
        } else {
            if(room->enemy_count>RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
                room->enemy_pool_count>RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
                object->enemy_slot>=room->enemy_pool_count) return RECVX_ROOM_BAD_MODEL;
            unsigned record=UINT32_MAX;
            for(unsigned i=0;i<room->enemy_count;++i) if(room->enemy_pool_slot[i]==object->enemy_slot) {
                if(record!=UINT32_MAX) return RECVX_ROOM_BAD_MODEL;
                record=i;
            }
            if(record==UINT32_MAX) return RECVX_ROOM_BAD_MODEL;
            const RecvxRoomEnemyContainer *container=&room->enemy_models[record];
            const unsigned number=room->actor_state[object->enemy_slot].model_number;
            if(container->model_count>RECVX_ROOM_ENEMY_MAX_MODELS || number>=container->model_count)
                return RECVX_ROOM_BAD_MODEL;
            const RecvxRoomEnemyModel *model=&container->models[number];
            work=model->face_hierarchy?RECVX_ROOM_FACE_WORK(model->face_hierarchy):model->object_work;
            count=model->face_hierarchy?model->face_hierarchy->count:model->object_count;
            status=room->enemy_state[object->enemy_slot].status_flags;
        }
    } else {
        const int result=weapon_player_joint(object,staged);
        if(result)return result;
    }
    if(object->enemy_room && !source_parent && !object->object_room) {
        if(!work || !count || count>256u || object->link_node>=count) return RECVX_ROOM_REQUIRED;
        memcpy(staged,work[object->link_node].matrix,sizeof(staged));
    }
    for(unsigned axis=0;axis<3;++axis)
        staged[12+axis]+=object->link_offset[0]*staged[axis]+
            object->link_offset[1]*staged[4+axis]+object->link_offset[2]*staged[8+axis];
    for(unsigned i=0;i<16;++i) if(!isfinite(staged[i])) return RECVX_ROOM_BAD_MODEL;
    memcpy(matrix,staged,sizeof(staged)); *parent_status=status;
    return RECVX_ROOM_OK;
}

int recvx_player_weapon_link_enemy(RecvxPlayerWeaponState *state,
    const RecvxRoomRuntimeView *room, unsigned index, unsigned slot,
    unsigned node, unsigned detach, const float offset[3])
{
    if(!state || !state->initialized || !state->resource || index>=2u)
        return RECVX_ROOM_REQUIRED;
    if(!room || !offset) return RECVX_ROOM_BAD_ARGUMENT;
    if (room->enemy_pool_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        slot >= room->enemy_pool_count) return RECVX_ROOM_BAD_ARGUMENT;
    for(unsigned i=0;i<3;++i) if(!isfinite(offset[i])) return RECVX_ROOM_BAD_ARGUMENT;
    RecvxPlayerWeaponObject staged=state->hands[index];
    staged.enemy_room=room; staged.enemy_slot=slot;
    staged.object_room=NULL;
    /* Capture the new production parent before borrowing its model/work.
     * A prior token cannot authenticate or reject this setter request. */
    staged.enemy_identity_valid = 0;
    memset(&staged.enemy_identity, 0, sizeof(staged.enemy_identity));
    if (room->actor_graph_owner) {
        if (room->enemy_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES)
            return RECVX_ROOM_BAD_MODEL;
        for (unsigned record = 0; record < room->enemy_count; ++record)
            if (room->enemy_pool_slot[record] == slot && room->actor_source_valid[record]) {
                const RecvxRoomActorSourceIdentity identity = room->actor_source_identity[record];
                if (identity.slot == slot && identity.room_generation == room->actor_graph_generation &&
                    identity.room_generation && identity.slot_generation) {
                    staged.enemy_identity = identity;
                    staged.enemy_identity_valid = 1;
                }
            }
        if (!staged.enemy_identity_valid) return RECVX_ROOM_REQUIRED;
    }
    source_EquipmentLinkFields(&staged.flags, &staged.link_node, staged.link_offset,
        node, detach, offset);
    state->hands[index]=staged;
    return RECVX_ROOM_OK;
}

int recvx_player_weapon_link(RecvxPlayerWeaponState *state, unsigned index,
    unsigned node, unsigned detach, const float offset[3])
{
    if (!state || !state->initialized || !state->resource) return RECVX_ROOM_REQUIRED;
    if (index >= 2) return RECVX_ROOM_REQUIRED;
    if (!offset) return RECVX_ROOM_BAD_ARGUMENT;
    for (unsigned axis = 0; axis < 3; ++axis)
        if (!isfinite(offset[axis])) return RECVX_ROOM_BAD_ARGUMENT;
    RecvxPlayerWeaponObject *object = &state->hands[index];
    /* Original setter stores link scalars; joint is read by consumers. */
    object->object_room = NULL;
    object->enemy_room = NULL;
    object->enemy_slot = 0;
    memset(&object->enemy_identity, 0, sizeof(object->enemy_identity));
    object->enemy_identity_valid = 0;
    source_EquipmentLinkFields(&object->flags, &object->link_node, object->link_offset,
        node, detach, offset);
    return RECVX_ROOM_OK;
}

int recvx_player_weapon_pose(RecvxPlayerWeaponState *state,
    char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!state || !state->initialized || !state->resource)
        return RECVX_ROOM_BAD_ARGUMENT;
    RecvxRoomObjectWork staged[2][256];
    RecvxRoomEntityState model[2] = {0};
    for (unsigned index = 0; index < 2; ++index) {
        const RecvxPlayerWeaponObject *object = &state->hands[index];
        const RecvxWeaponHand *hand = object->hand;
        if (!hand && !(object->flags & (1u | 0x80u))) continue;
        if (!hand || !hand->pose || !hand->work || !hand->model.object_count ||
            hand->model.object_count > 256u)
            return RECVX_ROOM_REQUIRED;
        memcpy(staged[index], hand->work, hand->model.object_count * sizeof(*hand->work));
        RecvxRoomObjectWork parent = {0};
        const RecvxRoomObjectWork *parent_work = NULL;
        if (object->flags & 0x80u) {
            uint32_t parent_status;
            const int result = recvx_player_weapon_anchor(object, parent.matrix, &parent_status);
            if (result) return result;
            parent_work = &parent;
        }
        /* Independent entry/stair API keeps its pair transaction. The source
         * model service consumes root fields on local state, never a tick. */
        model[index].flags = object->flags;
        model[index].link_valid = (object->flags & 0x80u) != 0u;
        /* anchor already applied link_offset once; selector is local node0. */
        memcpy(model[index].position, object->position, sizeof(object->position));
        memcpy(model[index].angles, object->angles, sizeof(object->angles));
        memcpy(model[index].matrix, object->matrix, sizeof(object->matrix));
        const int result = recvx_room_calc_model_ordered(&model[index], hand->pose,
            hand->model.object_count, staged[index], parent_work, parent_work ? 1u : 0u,
            error, error_size);
        if (result) return result;
    }
    for (unsigned index = 0; index < 2; ++index) {
        RecvxPlayerWeaponObject *object = &state->hands[index];
        RecvxWeaponHand *hand = object->hand;
        if (!hand) continue;
        memcpy(object->matrix, model[index].matrix, sizeof(object->matrix));
        memcpy(hand->work, staged[index], hand->model.object_count * sizeof(*hand->work));
    }
    return RECVX_ROOM_OK;
}

#include "player_weapon_object.inc"

int recvx_player_equipment_weapon(int link_node,unsigned type,
    int32_t *angle_x,int32_t *angle_y,int32_t *angle_z,
    uint8_t player_mode0,uint8_t player_mode1)
{
    if(!angle_x || !angle_y || !angle_z)return RECVX_ROOM_BAD_ARGUMENT;
    return source_bhObjWpn(link_node,type,angle_x,angle_y,angle_z,player_mode0,player_mode1);
}

int recvx_player_weapon_parent_scalar(const RecvxPlayerWeaponObject *object,
    const RecvxRoomRuntimeView *room, uint32_t player_flags, uint32_t player_status,
    unsigned status, uint32_t *value)
{
    if (!object || !value || status > 1u) return RECVX_ROOM_BAD_ARGUMENT;
    if (object->object_room) {
        RecvxRoomEntityState link = {0};
        const int result = weapon_object_parent(object, room, &link);
        return result ? result : recvx_room_linked_parent_scalar(room, &link, status, value);
    }
    if (!object->enemy_room) {
        if (!object->player) return RECVX_ROOM_REQUIRED;
        *value = status ? player_status : player_flags;
        return RECVX_ROOM_OK;
    }
    if (object->enemy_room != room || !room || !object->enemy_identity_valid ||
        room->enemy_pool_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        room->enemy_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        object->enemy_slot >= room->enemy_pool_count ||
        object->enemy_slot != object->enemy_identity.slot)
        return RECVX_ROOM_REQUIRED;
    return recvx_room_actor_graph_parent_scalar(room, object->enemy_identity, status, value);
}

static int weapon_parent_joint(const RecvxPlayerWeaponObject *object,
    const RecvxRoomRuntimeView *room, float matrix[16])
{
    if (object->object_room) return weapon_object_parent_joint(object, room, matrix);
    if (object->enemy_room) {
        if (object->enemy_room != room || !room || !object->enemy_identity_valid)
            return RECVX_ROOM_REQUIRED;
        return recvx_room_actor_graph_parent_joint(room, object->enemy_identity,
            object->link_node, matrix);
    }
    return weapon_player_joint(object,matrix);
}

static int weapon_model_one(RecvxPlayerWeaponObject *object,
    const RecvxRoomRuntimeView *room, char *error, size_t error_size)
{
    int result;
    RecvxRoomObjectWork parent = {0};
    const RecvxRoomObjectWork *parent_work = NULL;
    if (object->flags & 0x80u) {
        result = weapon_parent_joint(object, room, parent.matrix);
        if (result) return result;
        parent_work = &parent;
    }
    /* Call-local field adapter only. The session hand remains the scalar
     * owner, and all O_WORK node writes target the actual weapon resource.
     * bhCalcModel's root prefix must publish even if tree validation fails. */
    RecvxRoomEntityState model = {0};
    model.flags = object->flags;
    model.status_flags = object->status_flags;
    model.model_flags = object->model_flags;
    model.link_valid = (object->flags & 0x80u) != 0u;
    model.link_node = 0; /* Immediate one-joint borrow; original selector stays in object. */
    memcpy(model.link_offset, object->link_offset, sizeof(model.link_offset));
    memcpy(model.position, object->position, sizeof(model.position));
    memcpy(model.angles, object->angles, sizeof(model.angles));
    memcpy(model.matrix, object->matrix, sizeof(model.matrix));
    RecvxWeaponHand *hand = object->hand;
    result = recvx_room_calc_model_ordered(&model, hand ? hand->pose : NULL,
        hand ? hand->model.object_count : 0u, hand ? hand->work : NULL,
        parent_work, parent_work ? 1u : 0u, error, error_size);
    memcpy(object->matrix, model.matrix, sizeof(object->matrix));
    return result;
}

static float weapon_action_sine(int32_t angle)
{
    float sine, cosine;
    recvx_player_sincos(angle, &sine, &cosine);
    return sine;
}

static int weapon_action_point(const RecvxEquipmentActionWork *object,
    const RecvxRoomRuntimeView *room, const float point[3],
    RecvxRoomEquipmentEffectFields *fields)
{
    if (!object->work || object->count <= 2u)
        return RECVX_ROOM_REQUIRED;
    const int result = recvx_room_actor_graph_equipment_effect_fields(room, fields);
    if (result) return result;
    const float *matrix = object->work[2].matrix;
    for (unsigned axis = 0; axis < 3u; ++axis)
        *fields->position[axis] = matrix[axis] * point[0] + matrix[4u + axis] * point[1] +
            matrix[8u + axis] * point[2] + matrix[12u + axis];
    return RECVX_ROOM_OK;
}

/* Borrowed SYS.ef fields have already been written in source order. The
 * allocation service consumes a call-local request; exhaustion is authored. */
static int weapon_action_effect(const RecvxRoomEquipmentEffectFields *fields,
    RecvxWeaponActionEffect submit, void *context, char *error, size_t error_size)
{
    if (submit) {
        RecvxEffectSpawn request = {0};
        request.flags = *fields->flags; request.id = *fields->id;
        request.type = *fields->type; request.model_version = *fields->model_version;
        request.floor = *fields->floor;
        request.angle_x = *fields->angle_x; request.angle_y = *fields->angle_y;
        for (unsigned axis = 0; axis < 3u; ++axis) {
            request.position[axis] = *fields->position[axis];
            request.scale[axis] = *fields->scale[axis];
        }
        const int slot = submit(context, &request);
        if (slot >= -1) return RECVX_ROOM_OK;
    }
    if (error && error_size) snprintf(error, error_size,
        "equipment hands ActionWeapon effect2/type9/model1 allocation required");
    return RECVX_ROOM_REQUIRED;
}

#include "player_weapon_action.inc"

int recvx_player_equipment_action(RecvxEquipmentActionWork *work,
    const RecvxRoomRuntimeView *room, uint8_t player_mode0, uint8_t player_mode1,
    unsigned player_id, RecvxWeaponActionEffect effect, void *context,
    char *error, size_t error_size)
{
    if (!work || !work->flags || !work->mode0) return RECVX_ROOM_BAD_ARGUMENT;
    return source_bhActionWeapon(work, room, player_mode0, player_mode1,
        player_id, effect, context, error, error_size);
}

static int weapon_action_model(void *context, const RecvxRoomRuntimeView *room,
    char *error, size_t error_size)
{
    return weapon_model_one(context, room, error, error_size);
}

static int weapon_control_one(RecvxPlayerWeaponObject *object,
    const RecvxRoomRuntimeView *room, uint32_t player_flags, uint32_t player_status,
    uint8_t player_mode0, uint8_t player_mode1, unsigned player_id, int32_t sleep_count,
    RecvxWeaponActionEffect action_effect, void *action_context,
    RecvxEquipmentEnqueue enqueue, void *enqueue_context, unsigned index,
    char *error, size_t error_size)
{
    uint32_t parent_flags = 0, parent_status = 0;
    int result;
    if (object->flags & 0x80u) {
        result = recvx_player_weapon_parent_scalar(object, room, player_flags, player_status, 1u, &parent_status);
        if (result) return result;
        object->status_flags = (object->status_flags & ~0x1000000u) |
            (parent_status & 0x1000000u);
    }
    if ((object->status_flags & 0x1000000u) && !sleep_count) return RECVX_ROOM_OK;
    if (!(object->flags & 1u)) return RECVX_ROOM_OK;
    memcpy(object->previous_position, object->position, sizeof(object->position));
    memcpy(object->previous_angles, object->angles, sizeof(object->angles));
    if (object->flags & 0x80u) {
        float parent_matrix[16];
        result = weapon_parent_joint(object, room, parent_matrix);
        if (result) return result;
        /* Existing affine service; retain source CalcPoint's component order.
         * A later required service keeps these writes and the backup prefix. */
        for (unsigned axis = 0; axis < 3u; ++axis)
            object->position[axis] = object->link_offset[0] * parent_matrix[axis] +
                object->link_offset[1] * parent_matrix[4u + axis] +
                object->link_offset[2] * parent_matrix[8u + axis] + parent_matrix[12u + axis];
        result = recvx_player_weapon_parent_scalar(object, room, player_flags, player_status, 0u, &parent_flags);
        if (result) return result;
        if (!(parent_flags & 0x10u) && (object->flags & 0x10u)) object->flags &= ~0x10000u;
        else if (object->flags & 0x10u) object->flags |= 0x10000u;
    }
    if (object->flags & 0xC80000u) {
        RecvxEquipmentActionWork action = {&object->flags, &object->mode0,
            object->hand ? object->hand->pose : NULL, object->hand ? object->hand->work : NULL,
            object->hand ? object->hand->model.object_count : 0u, weapon_action_model, object};
        result = recvx_player_equipment_action(&action, room, player_mode0, player_mode1,
            player_id, action_effect, action_context, error, error_size);
        if (result) return result;
    }
    /* Only the installed bhSetWeapon dispatch identity is adopted here. */
    if (object->id != 1210u) return RECVX_ROOM_REQUIRED;
    result = recvx_player_equipment_weapon((int)object->link_node, object->type,
        &object->angles[0], &object->angles[1], &object->angles[2], player_mode0, player_mode1);
    if (result) return result;
    /* Enqueue before wall/alpha/model; a late failure retains this prefix. */
    if (enqueue) {
        result = enqueue(enqueue_context, index, error, error_size);
        if (result) return result;
    }
    if (object->flags & 0x10000u) {
        if (error && error_size) snprintf(error, error_size, "equipment hands bhCheckWall required");
        return RECVX_ROOM_REQUIRED;
    }
    if (object->flags & 0x200000u) {
        if (!object->hand) return RECVX_ROOM_REQUIRED;
        RecvxRoomEnteredAlphaOperands alpha = {0};
        alpha.flags = object->flags;
        alpha.first = object->alpha_first;
        alpha.count = object->alpha_count;
        alpha.target = object->alpha_target;
        alpha.remaining = object->alpha_remaining;
        result = recvx_room_control_model_alpha_entered(&object->hand->model,
            object->hand->material_data, &object->hand->node_flags,
            &alpha, error, error_size);
        /* Retain every accepted byte and source tail even on later failure. */
        object->flags = alpha.flags;
        object->alpha_remaining = alpha.remaining;
        if (result) return result;
    }
    return weapon_model_one(object, room, error, error_size);
}

int recvx_player_weapon_motion(RecvxPlayerWeaponState *state, unsigned index,
    int32_t add, uint32_t mode, char *error, size_t error_size)
{
    if (!state || index >= 2u) return RECVX_ROOM_BAD_ARGUMENT;
    if (!state->initialized || !state->resource) return RECVX_ROOM_REQUIRED;
    RecvxPlayerWeaponObject *object = &state->hands[index];
    RecvxWeaponHand *hand = object->hand;
    if (!hand || hand != &state->resource->hands[index]) return RECVX_ROOM_REQUIRED;
    int loop_result;
    return recvx_room_set_motion(&object->motion, add, mode, hand->pose,
        hand->model.object_count, hand->work, &loop_result, error, error_size);
}

int recvx_player_weapon_model(RecvxPlayerWeaponState *state, unsigned index,
    const RecvxRoomRuntimeView *room, char *error, size_t error_size)
{
    if (!state || index >= 2u) return RECVX_ROOM_BAD_ARGUMENT;
    if (!state->initialized) return RECVX_ROOM_REQUIRED;
    return weapon_model_one(&state->hands[index], room, error, error_size);
}

int recvx_player_weapon_control_listed(RecvxPlayerWeaponState *state,
    const RecvxRoomRuntimeView *room, uint32_t special_flags,
    uint32_t player_flags, uint32_t player_status,
    uint8_t player_mode0, uint8_t player_mode1, unsigned player_id, int32_t sleep_count,
    RecvxWeaponActionEffect action_effect, void *action_context,
    RecvxEquipmentEnqueue enqueue, void *enqueue_context, char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!state) return RECVX_ROOM_BAD_ARGUMENT;
    if (state->control_failed) return RECVX_ROOM_REQUIRED;
    if (!(special_flags & 4u) || !state->initialized) return RECVX_ROOM_OK;
    if (!state->resource) { state->control_failed = 1; return RECVX_ROOM_REQUIRED; }
    for (unsigned index = 0; index < 2u; ++index) {
        const int result = weapon_control_one(&state->hands[index], room,
            player_flags, player_status, player_mode0, player_mode1, player_id, sleep_count,
            action_effect, action_context, enqueue, enqueue_context, index,
            error, error_size);
        if (result) {
            state->control_failed = 1;
            fprintf(stderr, "Native boundary failure: boundary=equipment.hands.source caller=bhControlObjItm "
                "index=%u id=%u type=%u flags=0x%08x status=0x%08x link_node=%u "
                "parent_generation=%llu slot_generation=%llu partial_writes=retained replay=refused reason=%s\n",
                index, (unsigned)state->hands[index].id, (unsigned)state->hands[index].type,
                state->hands[index].flags, state->hands[index].status_flags, state->hands[index].link_node,
                (unsigned long long)state->hands[index].enemy_identity.room_generation,
                (unsigned long long)state->hands[index].enemy_identity.slot_generation,
                error && error_size && *error ? error : "required source dependency");
            return result;
        }
    }
    return RECVX_ROOM_OK;
}

int recvx_player_weapon_control(RecvxPlayerWeaponState *state,
    const RecvxRoomRuntimeView *room, uint32_t special_flags,
    uint32_t player_flags, uint32_t player_status,
    uint8_t player_mode0, uint8_t player_mode1, unsigned player_id, int32_t sleep_count,
    RecvxWeaponActionEffect action_effect, void *action_context, char *error, size_t error_size)
{
    return recvx_player_weapon_control_listed(state, room, special_flags,
        player_flags, player_status, player_mode0, player_mode1, player_id, sleep_count,
        action_effect, action_context, NULL, NULL, error, error_size);
}

int recvx_player_stand_state(RecvxPlayerStandState *state)
{
    if (!state || state->weapon_class >= 2 || !isfinite(state->x) || !isfinite(state->z))
        return RECVX_ROOM_BAD_ARGUMENT;
    RecvxPlayerStandState staged = *state;
    staged.damage_level = staged.hp >= 120 ?
        ((staged.status_flags & RECVX_POISON_MASK) ? 1u : 0u) : staged.hp >= RECVX_HP_ORANGE_MIN ? 1u : 2u;
    staged.flags = (staged.flags & 0xC96EFFFBu) | 8u;
    staged.status_flags &= ~0x18000u;
    staged.mode = 1;
    staged.saved_x = staged.x;
    staged.saved_z = staged.z;
    staged.motion_number = (uint16_t)(42u + staged.damage_level);
    staged.interpolation_rate = staged.interpolation_count = 0;
    staged.frame = 0;
    *state = staged;
    return RECVX_ROOM_OK;
}

static int fail(char *error, size_t size, const char *message, int result)
{
    if (error && size) snprintf(error, size, "%s", message);
    return result;
}

void recvx_player_weapon_destroy(RecvxPlayerWeaponState *state)
{
    if (!state) return;
    for (unsigned i = 0; i < RECVX_ROOM_MOTION_SLOTS; ++i) free(state->motion_bytes[i]);
    recvx_weapon_resource_destroy(state->resource);
    memset(state, 0, sizeof(*state));
}

#include "player_weapon_install.inc"

int recvx_player_weapon_install(RecvxPlayerWeaponState *state,
    RecvxPlayerResource *player, uint32_t *player_flags, int8_t floor,
    unsigned weapon, RecvxWeaponResource **resource, RecvxWeaponPublish publish,
    void *context, char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!state || !player || !player_flags || !resource || !*resource ||
        !publish || weapon >= 30 || !player->model_count ||
        player->model_count > RECVX_PLAYER_MODELS || player->motion.slot_count > RECVX_ROOM_MOTION_SLOTS ||
        state->motion.slot_count > RECVX_ROOM_MOTION_SLOTS ||
        player->models[0].model.object_count <= 13 || !player->models[0].work)
        return fail(error, error_size, "weapon player bindings invalid", RECVX_ROOM_BAD_ARGUMENT);
    RecvxWeaponResource *r = *resource;
    RecvxWeaponResource *previous = state->resource;
    if (r == previous || r->motion.slot_count > RECVX_ROOM_MOTION_SLOTS - 100)
        return RECVX_ROOM_BAD_ARGUMENT;
    if (state->initialized && (!previous ||
        state->hands[0].player != player || state->hands[1].player != player))
        return fail(error, error_size, "weapon player owner changed", RECVX_ROOM_REQUIRED);
    const RecvxModelTexture *textures[512];
    unsigned texture_count = 0;
    RecvxPlayerWeaponObject hands[2] = {0};
    RecvxRoomObjectWork body_work[14];
    memcpy(body_work, player->models[0].work, sizeof(body_work));
    uint32_t installed_player_flags = *player_flags;
    uint32_t installed_weapon_class = state->exp0_weapon_class;
    for (unsigned i = 0; i < 2; ++i)
    {
        RecvxWeaponHand *h = &r->hands[i];
        if (!h->model.data && !h->texture_bytes) {
            /* bhReadWeaponData bypasses bhSetWeapon and the model binding
             * when both sections are empty. Retain the original hand work.
             * The host republishes any retained decoded textures in the batch. */
            if (state->initialized) hands[i] = state->hands[i];
            hands[i].player = player;
            h = hands[i].hand;
            if (!h) continue;
            if (h != &previous->hands[i])
                return fail(error, error_size, "retained weapon hand owner changed", RECVX_ROOM_REQUIRED);
        } else {
            source_bhSetWeapon(&hands[i], (int)weapon, (int)i, player,
                &installed_player_flags, &installed_weapon_class, body_work, floor);
            hands[i].hand = h;
            /* Keep O_WRK.mdflg initialized by bhSetWeapon. MLD status is a
             * disk byte and can spuriously disable fog or change draw mode. */
        }
        if (!h->model_data || h->model.data != h->model_data ||
            !h->model.object_count || !h->work || !h->pose ||
            !h->texture_bytes || h->texture_count > 256 || !h->textures || !h->texture_count)
            return fail(error, error_size, "weapon model/texture installation required", RECVX_ROOM_REQUIRED);
        hands[i].texture_first = texture_count;
        for (unsigned t = 0; t < h->texture_count; ++t) textures[texture_count++] = &h->textures[t];
    }
    if (r->scope_atlas.rgba) {
        if (texture_count >= sizeof(textures) / sizeof(textures[0]))
            return fail(error, error_size, "weapon scope texture capacity", RECVX_ROOM_REQUIRED);
        textures[texture_count++] = &r->scope_atlas;
    }
    RecvxRoomMotionBank *motion = malloc(sizeof(*motion));
    unsigned char **copies = calloc(RECVX_ROOM_MOTION_SLOTS, sizeof(*copies));
    if (!motion || !copies) { free(motion); free(copies); return RECVX_ROOM_REQUIRED; }
    *motion = state->initialized ? state->motion : player->motion;
    int result = RECVX_ROOM_OK;
    for (unsigned i = 0; i < r->motion.slot_count; ++i)
    {
        const RecvxRoomMotionWork *source = &r->motion.slots[i];
        if (!source->data) continue; /* Source zero slot does not clear MN_WORK. */
        const unsigned index = 100 + i;
        if (!source->size || source->size > r->motion_bytes)
        { result = RECVX_ROOM_BAD_CHUNK; goto failed; }
        copies[index] = malloc(source->size);
        if (!copies[index]) { result = RECVX_ROOM_REQUIRED; goto failed; }
        memcpy(copies[index], source->data, source->size);
        motion->slots[index] = *source;
        motion->slots[index].data = copies[index];
    }
    if (r->motion_bytes && motion->slot_count < 100 + r->motion.slot_count)
        motion->slot_count = 100 + r->motion.slot_count;
    motion->loaded_count = 0;
    for (unsigned i = 0; i < motion->slot_count; ++i)
        if (motion->slots[i].data) ++motion->loaded_count;
    /* Mixed source origins: no meaningful single disk end offset. */
    motion->end_offset = 0;
    if (publish(context, textures, texture_count))
    { result = fail(error, error_size, "weapon GPU batch failed", RECVX_ROOM_REQUIRED); goto failed; }
    /* No fallible operations after the GPU publication. */
    const unsigned nodes[] = {7, 8, 9, 11, 12, 13};
    for (unsigned i = 0; i < 6; ++i)
        player->models[0].work[nodes[i]].flags = body_work[nodes[i]].flags;
    *player_flags = installed_player_flags;
    state->exp0_weapon_class = installed_weapon_class;
    for (unsigned i = 0; i < 2; ++i) {
        if (!hands[i].hand) continue;
        RecvxWeaponHand *h = &r->hands[i];
        if (hands[i].hand != h) {
            *h = *hands[i].hand;
            memset(hands[i].hand, 0, sizeof(*h));
            hands[i].hand = h;
        } else {
            memset(h->work, 0, h->model.object_count * sizeof(*h->work));
        }
    }
    for (unsigned i = 0; i < RECVX_ROOM_MOTION_SLOTS; ++i)
        if (copies[i])
        {
            free(state->motion_bytes[i]);
            state->motion_bytes[i] = copies[i];
            copies[i] = NULL;
        }
    state->motion = *motion;
    recvx_weapon_resource_destroy(previous);
    state->resource = r;
    memcpy(state->hands, hands, sizeof(hands));
    state->installed_weapon = (uint8_t)weapon;
    /* The source equipment classes separate the long guns at weapon 10.
     * IDs 21/22 are event-only and have no installed player hand pair. */
    player->appearance_support_hand = weapon >= 10u && weapon <= 20u;
    state->initialized = 1;
    state->control_failed = 0;
    *resource = NULL;
failed:
    for (unsigned i = 0; i < RECVX_ROOM_MOTION_SLOTS; ++i) free(copies[i]);
    free(copies); free(motion);
    return result;
}
