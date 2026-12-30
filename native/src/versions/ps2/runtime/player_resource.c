#include "versions/ps2/runtime/player_resource.h"
#include "versions/ps2/runtime/player_control.h"
#include "versions/ps2/runtime/player_knife.h"
#include "versions/ps2/runtime/actor_graph_room_api.h"
#include <limits.h>
#include <stddef.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "equipment_link_fields.h"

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

/* Empty pre-graph fixtures can prove a negative from source entry gates.
 * An eligible actor requires its real graph-owned capsule and link identity. */
static int backward_near_enemy(const RecvxRoomRuntimeView *room,
    const float origin[3], int32_t angle_y, int *found,
    char *error, size_t error_size)
{
    if (!room || !origin || !found || room->enemy_pool_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES)
        return fail(error,error_size,"backward near-enemy owner required",RECVX_ROOM_REQUIRED);
    if (room->actor_graph_owner) {
        const int result=recvx_room_actor_graph_search_near_enemy(room,room->actor_graph_owner,
            origin,angle_y,13653,30.0f);
        if(result<0)return fail(error,error_size,"backward capsule/wall source query rejected",
            result==-2 ? RECVX_ROOM_REQUIRED : RECVX_ROOM_BAD_MODEL);
        *found=result;return RECVX_ROOM_OK;
    }
    for(unsigned i=0;i<room->enemy_pool_count;++i) {
        const RecvxRoomEntityState *e=&room->enemy_state[i];
        if((e->flags&0x21u)==0x21u && !(e->flags&0x8002u) &&
            !(room->actor_state[i].flags2&0x10u) && !(e->status_flags&0x41000000u))
            return fail(error,error_size,"backward enemy capsule owner required",RECVX_ROOM_REQUIRED);
    }
    *found=0;return RECVX_ROOM_OK;
}

#include "player_trans_z.inc"

int recvx_player_trans_z_track(const RecvxPlayerResource *resource, unsigned track,
    RecvxPlayerTransZView *output, char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!resource || !resource->data || !output || track >= (unsigned)INT_MAX ||
        resource->auxiliary_offset > resource->size ||
        resource->auxiliary_bytes > resource->size - resource->auxiliary_offset)
        return fail(error, error_size, "player transZ owner/track invalid", RECVX_ROOM_BAD_ARGUMENT);
    const int result = source_bhGetTransZ(resource, (int)track, output);
    if (result) return fail(error, error_size, result == RECVX_ROOM_REQUIRED ?
        "player transZ track absent" : "player transZ stream truncated/malformed", result);
    return RECVX_ROOM_OK;
}

int recvx_player_trans_z_sample(RecvxPlayerTransZView track, unsigned frame,
    float *output, char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!track.data || !output || (track.size & 3u))
        return fail(error, error_size, "player transZ track view invalid", RECVX_ROOM_BAD_ARGUMENT);
    if ((size_t)frame >= track.size / 4u)
        return fail(error, error_size, "player transZ frame absent", RECVX_ROOM_REQUIRED);
    const uint32_t bits = word(track.data + (size_t)frame * 4u);
    float value;
    memcpy(&value, &bits, sizeof(value));
    if (!isfinite(value))
        return fail(error, error_size, "player transZ sample nonfinite", RECVX_ROOM_BAD_MODEL);
    *output = value;
    return RECVX_ROOM_OK;
}

int recvx_player_trans_z(const RecvxPlayerResource *resource, unsigned track,
    unsigned frame, float *output, char *error, size_t error_size)
{
    if (!output) return fail(error, error_size, "player transZ output invalid", RECVX_ROOM_BAD_ARGUMENT);
    RecvxPlayerTransZView view = {0};
    const int result = recvx_player_trans_z_track(resource, track, &view, error, error_size);
    if (result) return result;
    return recvx_player_trans_z_sample(view, frame, output, error, error_size);
}

int recvx_player_body_pose(RecvxPlayerResource *resource,
    const RecvxRoomMotionWork *motion, uint32_t frame, const float base[16],
    char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!resource || !resource->model_count || resource->model_count > RECVX_PLAYER_MODELS ||
        !motion || !base)
        return fail(error, error_size, "player body pose owner missing", RECVX_ROOM_BAD_ARGUMENT);
    for (unsigned component = 0; component < 16u; ++component)
        if (!isfinite(base[component]))
            return fail(error, error_size, "player body base nonfinite", RECVX_ROOM_BAD_ARGUMENT);
    RecvxPlayerModel *model = &resource->models[0];
    const uint32_t count = model->model.object_count;
    if (!count || count > 256u || !model->pose || !model->work)
        return fail(error, error_size, "player body pose storage invalid", RECVX_ROOM_BAD_MODEL);
    RecvxRoomObjectPose pose[256];
    RecvxRoomObjectWork work[256];
    memcpy(pose, model->pose, count * sizeof(*pose));
    memcpy(work, model->work, count * sizeof(*work));
    int result = recvx_room_apply_motion(motion, frame, pose, count, work, error, error_size);
    if (result) return result;
    result = recvx_room_calc_tree(pose, count, work, base, error, error_size);
    if (result) return result;
    memcpy(model->pose, pose, count * sizeof(*pose));
    memcpy(model->work, work, count * sizeof(*work));
    resource->shoulder_walk_pose=0;
    return RECVX_ROOM_OK;
}

int recvx_player_body_motion(RecvxPlayerResource *resource,
    RecvxRoomActorState *actor, const float base[16], char *error, size_t error_size)
{
    return recvx_player_body_step(resource, actor, 0, base, error, error_size);
}

/* bhControlPlayer applies the leg anchor after motion sampling, independently
 * of the selected controller/weapon. Previous O_WORK is the anchor owner. */
static int player_sampled_leg_fix(uint32_t flags, const RecvxRoomObjectPose *pose,
    unsigned count, const RecvxRoomObjectWork *previous, RecvxRoomEntityState *entity,
    char *error, size_t error_size)
{
    if (!(flags & 0x40000u)) return RECVX_ROOM_OK;
    if (flags & 0x8000000u)
        return fail(error,error_size,"player XYZ fix owner required",RECVX_ROOM_REQUIRED);
    const int result=recvx_player_fix_position(pose,count,previous,entity,
        (flags&0x80000u)!=0,entity->position);
    return result ? fail(error,error_size,"player foot anchor required",result) : RECVX_ROOM_OK;
}

static int player_body_step(RecvxPlayerResource *resource,
    RecvxRoomActorState *actor, int32_t add, const float base[16],
    RecvxRoomEntityState *entity, uint32_t flags,RecvxRoomRuntimeView *head_room,
    char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!resource || !actor || !base || !resource->model_count ||
        resource->model_count > RECVX_PLAYER_MODELS)
        return fail(error, error_size, "player body motion owner missing", RECVX_ROOM_BAD_ARGUMENT);
    for (unsigned component = 0; component < 16u; ++component)
        if (!isfinite(base[component]))
            return fail(error, error_size, "player body base nonfinite", RECVX_ROOM_BAD_ARGUMENT);
    RecvxPlayerModel *model = &resource->models[0];
    const uint32_t count = model->model.object_count;
    if (!count || count > 256u || !model->pose || !model->work)
        return fail(error, error_size, "player body motion storage invalid", RECVX_ROOM_BAD_MODEL);
    RecvxRoomObjectPose pose[256];
    RecvxRoomObjectWork work[256];
    RecvxRoomActorState staged = *actor;
    memcpy(pose, model->pose, count * sizeof(*pose));
    memcpy(work, model->work, count * sizeof(*work));
    int loop = 0;
    int result = recvx_room_set_motion(&staged, add, staged.motion_mode, pose, count, work,
                                      &loop, error, error_size);
    if (result) return result;
    RecvxRoomEntityState root={0};
    if (entity) {
        root=*entity;
        if (!resource->shoulder_walk_pose || (flags&0x8000000u)) {
            result=player_sampled_leg_fix(flags,pose,count,model->work,&root,error,error_size);
            if (result) return result;
        }
        result=recvx_room_entity_matrix(&root,NULL,0,error,error_size);
        if (result) return result;
    }
    if(head_room) {
        result=recvx_room_actor_graph_player_basic_pose_boundary(head_room,resource,&root,&staged,
            pose,count,0,error,error_size);
        memcpy(model->pose,pose,count*sizeof(*pose));*actor=staged;if(entity)*entity=root;
        if(result)return result;
    }
    result = recvx_room_calc_tree(pose, count, work, entity ? root.matrix : base, error, error_size);
    if (result) return result;
    memcpy(model->pose, pose, count * sizeof(*pose));
    memcpy(model->work, work, count * sizeof(*work));
    resource->shoulder_walk_pose=0;
    if(head_room) {
        result=recvx_room_actor_graph_player_basic_pose_boundary(head_room,resource,&root,&staged,
            pose,count,1,error,error_size);
        *actor=staged;if(entity)*entity=root;
        if(result)return result;
    }
    *actor = staged;
    if (entity) *entity=root;
    return RECVX_ROOM_OK;
}

int recvx_player_body_step(RecvxPlayerResource *resource,
    RecvxRoomActorState *actor, int32_t add, const float base[16], char *error, size_t error_size)
{
    return player_body_step(resource,actor,add,base,NULL,0,NULL,error,error_size);
}

int recvx_player_body_control_step(RecvxPlayerResource *resource,
    RecvxRoomActorState *actor, RecvxRoomEntityState *entity, uint32_t flags,
    RecvxRoomRuntimeView *head_room,char *error, size_t error_size)
{
    if (!actor || !entity) return RECVX_ROOM_BAD_ARGUMENT;
    return player_body_step(resource,actor,actor->motion_add,entity->matrix,entity,flags,head_room,error,error_size);
}

static int hair_angle(int64_t angle)
{
    const unsigned wrapped = (unsigned)((uint64_t)angle & 65535u);
    return wrapped < 32768u ? (int)wrapped : (int)wrapped - 65536;
}

static void hair_rotate(float matrix[16], unsigned first, unsigned second, int angle)
{
    const float radians = (float)hair_angle(angle) * 0.00009587379924f;
    const float sine = sinf(radians), cosine = cosf(radians);
    for (unsigned axis = 0; axis < 3; ++axis) {
        const float left = matrix[first * 4u + axis], right = matrix[second * 4u + axis];
        matrix[first * 4u + axis] = left * cosine + right * sine;
        matrix[second * 4u + axis] = right * cosine - left * sine;
    }
}

/* Source EXP offsets; only host-allocated, aligned work is viewed as typed. */
typedef char HairMotionSize[(sizeof(RecvxPlayerHairWork) == 0x30u) ? 1 : -1];
typedef char HairMotionAngles[(offsetof(RecvxPlayerHairWork, angles) == 0x18u) ? 1 : -1];
typedef char HairMotionVelocity[(offsetof(RecvxPlayerHairWork, velocity) == 0x24u) ? 1 : -1];
typedef char HairScratchSize[(sizeof(RecvxPlayerHairScratch) == 0x4000u) ? 1 : -1];
typedef char HairScratchTargets[(offsetof(RecvxPlayerHairScratch, targets) == 0x1000u) ? 1 : -1];
typedef char HairScratchSegments[(offsetof(RecvxPlayerHairScratch, segments) == 0x2000u) ? 1 : -1];
/* Each original angle read stays after the accepted EXP3 prefix. */
static int hair_motion_angle(const RecvxRoomObjectPose *pose,uint32_t count,
    const int32_t parent_angles[3],const RecvxPlayerHairObject *object,
    unsigned node,unsigned axis,int32_t *angle)
{
    if(object && object->enemy_room &&
        (object->enemy_room->actor_graph_owner || object->enemy_identity_valid)) {
        if(!object->enemy_identity_valid || object->enemy_identity.slot!=object->enemy_slot)
            return RECVX_ROOM_REQUIRED;
        return recvx_room_actor_graph_parent_angle(object->enemy_room,
            object->enemy_identity,node,axis,angle);
    }
    if(node==UINT32_MAX) {
        if(!parent_angles)return RECVX_ROOM_REQUIRED;
        *angle=parent_angles[axis];return RECVX_ROOM_OK;
    }
    if(!pose || node>=count)return RECVX_ROOM_REQUIRED;
    *angle=pose[node].angles[axis];return RECVX_ROOM_OK;
}
#include "player_hair_motion.inc"

/* Standalone sampling keeps its existing atomic output contract. The entered
 * object controller below lends the authoritative motion owner directly. */
static int hair_parent_motion(const RecvxRoomObjectPose *pose, uint32_t count,
    const int32_t player_angles[3], const float anchor[16],
    RecvxPlayerHairMotion *state, char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!state || !player_angles || !anchor)
        return fail(error, error_size, "hair motion owner missing", RECVX_ROOM_BAD_ARGUMENT);
    RecvxPlayerHairWork staged;
    memcpy(staged.position, state->position, sizeof(staged.position));
    memcpy(staged.previous_position, state->previous_position, sizeof(staged.previous_position));
    memcpy(staged.angles, state->angles, sizeof(staged.angles));
    memcpy(staged.previous_angles, state->previous_angles, sizeof(staged.previous_angles));
    memcpy(staged.velocity, state->velocity, sizeof(staged.velocity));
    const int result = source_bhCalcHair(pose, count, player_angles, anchor,
        NULL, &staged, error, error_size);
    if (!result) {
        memcpy(state->position, staged.position, sizeof(staged.position));
        memcpy(state->previous_position, staged.previous_position, sizeof(staged.previous_position));
        memcpy(state->angles, staged.angles, sizeof(staged.angles));
        memcpy(state->previous_angles, staged.previous_angles, sizeof(staged.previous_angles));
        memcpy(state->velocity, staged.velocity, sizeof(staged.velocity));
    }
    return result;
}

int recvx_player_hair_motion(const RecvxPlayerResource *resource,
    const int32_t player_angles[3], const float anchor[16],
    RecvxPlayerHairMotion *state, char *error, size_t error_size)
{
    if (!resource || !resource->model_count || resource->model_count > RECVX_PLAYER_MODELS)
        return fail(error, error_size, "hair motion owner missing", RECVX_ROOM_BAD_ARGUMENT);
    return hair_parent_motion(resource->models[0].pose, resource->models[0].model.object_count,
        player_angles, anchor, state, error, error_size);
}

int recvx_player_hair_skin(const RecvxPlayerResource *resource,
    const RecvxPlayerHairChain *chain, const float anchor[16],
    const float entity_position[3], RecvxRoomSkinVertex *output, size_t capacity,
    char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!resource || !chain || !anchor || !entity_position || !output ||
        resource->model_count <= 4u || resource->model_count > RECVX_PLAYER_MODELS)
        return fail(error, error_size, "hair skin owner missing", RECVX_ROOM_BAD_ARGUMENT);
    const RecvxPlayerModel *model = &resource->models[4];
    if (model->model.object_count != 4 || !model->pose || !model->work ||
        !model->skin || !model->bind_vertices)
        return fail(error, error_size, "hair skin four-node model required", RECVX_ROOM_REQUIRED);
    RecvxRoomObjectPose pose[4];
    RecvxRoomObjectWork work[4];
    float object_base[16];
    for (unsigned component = 0; component < 16; ++component)
        if (!isfinite(anchor[component]))
            return fail(error, error_size, "hair skin anchor nonfinite", RECVX_ROOM_BAD_ARGUMENT);
    memcpy(object_base, anchor, sizeof(object_base));
    memset(object_base, 0, 12u * sizeof(float));
    object_base[0] = object_base[5] = object_base[10] = 1;
    memcpy(pose, model->pose, sizeof(pose));
    memcpy(work, model->work, sizeof(work));
    for (unsigned node = 0; node < 4; ++node) {
        pose[node].angles[0] = chain->angles[node][0];
        pose[node].angles[1] = chain->angles[node][1];
    }
    int result = recvx_room_calc_tree(pose, 4, work, object_base, error, error_size);
    if (result) return result;
    return recvx_room_skin_evaluate(model->skin, model->bind_vertices,
        pose, work, 4, 0, entity_position, output, capacity, error, error_size);
}

static void hair_point(const float matrix[16], const float input[3], float output[3])
{
    for (unsigned axis = 0; axis < 3; ++axis)
        output[axis] = input[0]*matrix[axis] + input[1]*matrix[4u + axis] +
            input[2]*matrix[8u + axis] + matrix[12u + axis];
}

static float hair_chain_length(const float point[3])
{
    return sqrtf(point[0] * point[0] + point[1] * point[1] + point[2] * point[2]);
}

static int hair_chain_unit(float point[3])
{
    const float length = hair_chain_length(point);
    if (!isfinite(length) || length == 0.0f) return RECVX_ROOM_REQUIRED;
    for (unsigned axis = 0; axis < 3u; ++axis) point[axis] /= length;
    return RECVX_ROOM_OK;
}

/* bhObjClpn reaches node5 twice per segment, after scratch/chain writes. */
static int hair_chain_parent_point(const RecvxRoomObjectWork *work,uint32_t count,
    const RecvxPlayerHairObject *object,const float point[3],float output[3])
{
    if(object && object->enemy_room &&
        (object->enemy_room->actor_graph_owner || object->enemy_identity_valid)) {
        float matrix[16];
        if(!object->enemy_identity_valid || object->enemy_identity.slot!=object->enemy_slot)
            return RECVX_ROOM_REQUIRED;
        const int result=recvx_room_actor_graph_parent_joint(object->enemy_room,
            object->enemy_identity,5u,matrix);
        if(result)return result;
        hair_point(matrix,point,output);return RECVX_ROOM_OK;
    }
    if(!work || count<=5u)return RECVX_ROOM_REQUIRED;
    hair_point(work[5].matrix,point,output);return RECVX_ROOM_OK;
}
#include "player_hair_chain.inc"

/* Standalone facade retains isolated publication. Production calls the same
 * original range directly against the session chain and actual node pose. */
static int hair_parent_chain(const RecvxRoomObjectWork *work, uint32_t count,
    const RecvxPlayerHairMotion *motion, const float anchor[16],
    int forced_down, RecvxPlayerHairChain *state, char *error, size_t error_size)
{
    if (!state || !motion || !anchor || (forced_down != 0 && forced_down != 1))
        return RECVX_ROOM_BAD_ARGUMENT;
    RecvxPlayerHairWork physics = {0};
    memcpy(physics.velocity, motion->velocity, sizeof(physics.velocity));
    memcpy(physics.angles, motion->angles, sizeof(physics.angles));
    RecvxPlayerHairScratch scratch = {0};
    memcpy(scratch.history, state->history, sizeof(scratch.history));
    memcpy(scratch.targets, state->targets, sizeof(scratch.targets));
    memcpy(scratch.segments, state->segments, sizeof(scratch.segments));
    RecvxPlayerHairChainControl control = {0};
    memcpy(control.filtered, state->filtered, sizeof(control.filtered));
    control.speed = state->speed;
    memcpy(control.control_position, state->control_position, sizeof(control.control_position));
    memcpy(control.angles, state->angles, sizeof(control.angles));
    int32_t cursor = state->cursor;
    const int result = source_bhObjClpn_chain(work, count, NULL, &physics, anchor,
        forced_down ? 0x100u : 0u, &control, &scratch, &cursor, NULL, 0u, error, error_size);
    if (!result) {
        memcpy(state->history, scratch.history, sizeof(scratch.history));
        memcpy(state->targets, scratch.targets, sizeof(scratch.targets));
        memcpy(state->segments, scratch.segments, sizeof(scratch.segments));
        memcpy(state->filtered, control.filtered, sizeof(control.filtered));
        state->speed = control.speed;
        memcpy(state->control_position, control.control_position, sizeof(control.control_position));
        memcpy(state->angles, control.angles, sizeof(control.angles));
        state->cursor = (uint8_t)cursor;
    }
    return result;
}

int recvx_player_hair_project(const RecvxPlayerHairParent *parent, const float previous_root[16],
    RecvxPlayerHairMotion *motion, RecvxPlayerHairChain *chain, char *error, size_t error_size)
{
    if (!parent || !parent->entity || !parent->actor || !parent->pose || !parent->work ||
        parent->count < 6u || !previous_root || !motion || !chain)
        return fail(error, error_size, "projected hair parent missing", RECVX_ROOM_BAD_ARGUMENT);
    RecvxPlayerHairMotion next = *motion;
    int result = hair_parent_motion(parent->pose, parent->count, parent->entity->angles,
        previous_root, &next, error, error_size);
    if (!result) result = hair_parent_chain(parent->work, parent->count, &next, previous_root,
        (parent->actor->flags2 & 0x100u) != 0u, chain, error, error_size);
    if (!result) *motion = next;
    return result;
}

int recvx_player_hair_chain(const RecvxPlayerResource *resource,
    const RecvxPlayerHairMotion *motion, const float anchor[16],
    int forced_down, RecvxPlayerHairChain *state, char *error, size_t error_size)
{
    if (!resource || !resource->model_count || resource->model_count > RECVX_PLAYER_MODELS)
        return fail(error, error_size, "hair chain owner missing", RECVX_ROOM_BAD_ARGUMENT);
    return hair_parent_chain(resource->models[0].work, resource->models[0].model.object_count,
        motion, anchor, forced_down, state, error, error_size);
}

#include "player_hair_install.inc"
/* Borrow validity belongs at the original EXP read, after accepted prefixes. */
static int hair_exp_require(const RecvxPlayerHairObject *object,
    const RecvxRoomRuntimeView *room, unsigned motion, char *error, size_t error_size)
{
    const void *work = motion ? (const void *)object->exp3 : (const void *)object->exp0;
    if (!work || ((uintptr_t)work & 31u) ||
        (object->exp_room_generation && (!room || object->exp_room_generation != room->actor_graph_generation)))
        return fail(error, error_size, motion ? "hair EXP3 owner required" : "hair EXP0 owner required", RECVX_ROOM_REQUIRED);
    return RECVX_ROOM_OK;
}
#include "player_hair_reset.inc"
#include "player_hair_exp.inc"
#include "player_hair_controller.inc"

int recvx_player_hair_install(const RecvxPlayerResource *resource,
    unsigned player_id, RecvxPlayerHairObject *object)
{
    if (!resource || !object || resource->model_count <= 4u ||
        resource->model_count > RECVX_PLAYER_MODELS) return RECVX_ROOM_BAD_ARGUMENT;
    RecvxPlayerHairObject staged = {0};
    const int result = recvx_player_hair_reset_install(resource, player_id, &staged);
    if (result) return result;
    *object = staged;
    return RECVX_ROOM_OK;
}

int recvx_player_hair_reset_install(const RecvxPlayerResource *resource,
    unsigned player_id, RecvxPlayerHairObject *object)
{
    if(!resource || !object || resource->model_count>RECVX_PLAYER_MODELS)
        return RECVX_ROOM_BAD_ARGUMENT;
    if (player_id != 0u && player_id != 3u) return RECVX_ROOM_REQUIRED;
    /* Both original branches bind object slot 2 to the installed model 4. */
    const int result = player_id == 0u ?
        source_hair_install(resource, object) : source_glasses_install(resource, object);
    if(result)return result;
    object->installed=1;return RECVX_ROOM_OK;
}

int recvx_player_hair_parent(const RecvxPlayerResource *resource,
    const RecvxPlayerHairObject *object, RecvxPlayerHairParent *output)
{
    if (!resource || !object || !output || !resource->model_count ||
        resource->model_count > RECVX_PLAYER_MODELS) return RECVX_ROOM_BAD_ARGUMENT;
    RecvxPlayerHairParent parent = {0};
    if (object->enemy_room) {
        const RecvxRoomRuntimeView *room = object->enemy_room;
        if (room->actor_graph_owner || object->enemy_identity_valid) {
            uint32_t source_status;
            if (!object->enemy_identity_valid ||
                object->enemy_identity.slot != object->enemy_slot ||
                recvx_room_actor_graph_parent_scalar(room, object->enemy_identity,
                    1u, &source_status)) return RECVX_ROOM_REQUIRED;
        }
        if (room->enemy_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
            room->enemy_pool_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
            object->enemy_slot >= room->enemy_pool_count) return RECVX_ROOM_BAD_MODEL;
        unsigned record = UINT32_MAX;
        for (unsigned i = 0; i < room->enemy_count; ++i) {
            if (room->enemy_pool_slot[i] != object->enemy_slot) continue;
            if (record != UINT32_MAX) return RECVX_ROOM_BAD_MODEL;
            record = i;
        }
        if (record == UINT32_MAX) return RECVX_ROOM_BAD_MODEL;
        parent.actor = &room->actor_state[object->enemy_slot];
        parent.entity = &room->enemy_state[object->enemy_slot];
        const RecvxRoomEnemyContainer *container = &room->enemy_models[record];
        if (container->model_count > RECVX_ROOM_ENEMY_MAX_MODELS ||
            parent.actor->model_number >= container->model_count) return RECVX_ROOM_BAD_MODEL;
        const RecvxRoomEnemyModel *model = &container->models[parent.actor->model_number];
        parent.skin = model->skin;
        parent.bind_vertices = model->skin_vertices;
        parent.pose = model->face_hierarchy ? RECVX_ROOM_FACE_POSE(model->face_hierarchy) : model->pose;
        parent.work = model->face_hierarchy ? RECVX_ROOM_FACE_WORK(model->face_hierarchy) : model->object_work;
        parent.count = model->face_hierarchy ? model->face_hierarchy->count : model->object_count;
    } else {
        parent.skin = resource->models[0].skin;
        parent.bind_vertices = resource->models[0].bind_vertices;
        parent.pose = resource->models[0].pose;
        parent.work = resource->models[0].work;
        parent.count = resource->models[0].model.object_count;
    }
    /* Anchor-only callers need evaluated work, not local motion channels.
     * bhCalcHair validates its six-node pose chain when it actually runs. */
    if (!parent.work || !parent.count || parent.count > 256u ||
        object->link_node >= parent.count) return RECVX_ROOM_REQUIRED;
    *output = parent;
    return RECVX_ROOM_OK;
}

/* Joint-only consumers do not require the parent's published pose tree.
 * Copy the reached source joint into caller-owned storage; no pointer escapes. */
static int hair_parent_joint(const RecvxPlayerResource *resource,
    const RecvxPlayerHairObject *object,float matrix[16])
{
    if(object->enemy_room &&
        (object->enemy_room->actor_graph_owner || object->enemy_identity_valid)) {
        if(!object->enemy_identity_valid || object->enemy_identity.slot!=object->enemy_slot)
            return RECVX_ROOM_REQUIRED;
        return recvx_room_actor_graph_parent_joint(object->enemy_room,
            object->enemy_identity,object->link_node,matrix);
    }
    RecvxPlayerHairParent parent;
    const int result=recvx_player_hair_parent(resource,object,&parent);
    if(result)return result;
    memcpy(matrix,parent.work[object->link_node].matrix,16u*sizeof(float));
    return RECVX_ROOM_OK;
}

typedef struct HairActionContext {
    RecvxPlayerResource *resource;
    RecvxPlayerHairObject *object;
} HairActionContext;

static int hair_action_model(void *context, const RecvxRoomRuntimeView *room,
    char *error, size_t error_size)
{
    (void)room;
    HairActionContext *hair = context;
    return recvx_player_hair_model(hair->resource, hair->object, error, error_size);
}

int recvx_player_hair_object_tick_listed(RecvxPlayerResource *resource, const RecvxRoomRuntimeView *room,
    const int32_t player_angles[3], const float previous_root[16],
    uint32_t special_flags, uint32_t parent_flags, uint32_t parent_status, uint32_t *parent_flags2,
    unsigned sleep_tail, RecvxPlayerHairObject *object,
    uint8_t player_mode0, uint8_t player_mode1, unsigned player_id,
    RecvxWeaponActionEffect action_effect, void *action_context,
    unsigned char *player_etc, size_t player_etc_size,
    unsigned char *(*allocate)(int size, int alignment),
    RecvxEquipmentEnqueue enqueue, void *enqueue_context,
    char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!object || !parent_flags2)
        return fail(error, error_size, "hair object owner invalid", RECVX_ROOM_BAD_ARGUMENT);
    if (!(special_flags & 4u)) return RECVX_ROOM_OK;
    if ((object->flags & 0x80u) && object->enemy_room) {
        if (!object->enemy_identity_valid || object->enemy_identity.slot != object->enemy_slot)
            return fail(error, error_size, "hair parent status identity required", RECVX_ROOM_REQUIRED);
        const int scalar_result = recvx_room_actor_graph_parent_scalar(object->enemy_room,
            object->enemy_identity, 1u, &parent_status);
        if (scalar_result)
            return fail(error, error_size, "hair parent status source required", scalar_result);
    }
    RecvxPlayerHairParent parent = {0};
    RecvxPlayerHairObject staged = *object;
    if (staged.flags & 0x80u)
        staged.status_flags = (staged.status_flags & ~0x1000000u) | (parent_status & 0x1000000u);
    if ((staged.status_flags & 0x1000000u) && !sleep_tail) {
        *object = staged;
        return RECVX_ROOM_OK;
    }
    if (!(staged.flags & 1u)) { *object = staged; return RECVX_ROOM_OK; }
    if (!staged.installed) {
        *object = staged;
        return fail(error, error_size, "active head attachment not installed", RECVX_ROOM_REQUIRED);
    }
    memcpy(staged.previous_position, staged.position, sizeof(staged.position));
    memcpy(staged.previous_angles, staged.angles, sizeof(staged.angles));
    *object = staged;
    if (staged.flags & 0x80u) {
        float joint[16];
        const int parent_result = hair_parent_joint(resource, object, joint);
        if (parent_result)
            return fail(error, error_size, "hair source parent joint required", parent_result);
        if(!object->enemy_room ||
            !(object->enemy_room->actor_graph_owner || object->enemy_identity_valid)) {
            const int legacy_result=recvx_player_hair_parent(resource,object,&parent);
            if(legacy_result)return legacy_result;
            if(parent.entity)player_angles=parent.entity->angles;
        }
        for (unsigned axis = 0; axis < 3u; ++axis)
            object->position[axis] = staged.link_offset[0] * joint[axis] +
                staged.link_offset[1] * joint[4u + axis] + staged.link_offset[2] * joint[8u + axis] + joint[12u + axis];
        if (object->enemy_room) {
            const int scalar_result = recvx_room_actor_graph_parent_scalar(object->enemy_room,
                object->enemy_identity, 0u, &parent_flags);
            if (scalar_result)
                return fail(error, error_size, "hair parent flags source required", scalar_result);
        }
        if (!(parent_flags & 0x10u) && (object->flags & 0x10u)) object->flags &= ~0x10000u;
        else if (object->flags & 0x10u) object->flags |= 0x10000u;
        staged = *object;
    }
    if (staged.flags & 0xC80000u) {
        RecvxPlayerModel *hair = resource && resource->model_count > 4u &&
            resource->model_count <= RECVX_PLAYER_MODELS ? &resource->models[4] : NULL;
        HairActionContext context = {resource, object};
        RecvxEquipmentActionWork action = {&object->flags, &object->mode,
            hair ? hair->pose : NULL, hair ? hair->work : NULL,
            hair ? hair->model.object_count : 0u, hair_action_model, &context};
        const int result = recvx_player_equipment_action(&action, room,
            player_mode0, player_mode1, player_id, action_effect, action_context, error, error_size);
        if (result) return result;
    }
    /* ID1212 independently reaches the authored empty bhObjWssg.
     * Its linked model still passes through the common object tail. */
    if (object->id != 1212u) {
        const int result = source_bhObjClpn(resource, room, &parent, player_angles,
            previous_root, parent_flags2, object, player_etc, player_etc_size, allocate, error, error_size);
        if (result) return result;
    }
    if (enqueue) {
        const int result = enqueue(enqueue_context, 2u, error, error_size);
        if (result) return result;
    }
    /* Never run the model tail past a reached unsupported service. */
    if (object->flags & 0x10000u)
        return fail(error, error_size, "equipment hair bhCheckWall required", RECVX_ROOM_REQUIRED);
    if (object->flags & 0x200000u) {
        RecvxPlayerModel *hair = &resource->models[4];
        RecvxRoomEnteredAlphaOperands alpha = {0};
        alpha.flags = object->flags;
        /* iwk reads the same source pv bytes that the chain just wrote. */
        memcpy(&alpha.count, &object->chain.control_position[0][1], sizeof(alpha.count));
        alpha.target = object->chain.control_position[1][0];
        alpha.remaining = object->chain.control_position[1][1];
        memcpy(&alpha.first, &object->chain.control_position[0][0], sizeof(alpha.first));
        const int result = recvx_room_control_model_alpha_entered(&hair->model,
            hair->material_data, &hair->node_flags, &alpha, error, error_size);
        object->flags = alpha.flags;
        object->chain.control_position[1][1] = alpha.remaining;
        if (result) return result;
    }
    return RECVX_ROOM_OK;
}

int recvx_player_hair_object_tick(RecvxPlayerResource *resource, const RecvxRoomRuntimeView *room,
    const int32_t player_angles[3], const float previous_root[16],
    uint32_t special_flags, uint32_t parent_flags, uint32_t parent_status, uint32_t *parent_flags2,
    unsigned sleep_tail, RecvxPlayerHairObject *object,
    uint8_t player_mode0, uint8_t player_mode1, unsigned player_id,
    RecvxWeaponActionEffect action_effect, void *action_context,
    unsigned char *player_etc, size_t player_etc_size,
    unsigned char *(*allocate)(int size, int alignment),
    char *error, size_t error_size)
{
    return recvx_player_hair_object_tick_listed(resource, room, player_angles, previous_root,
        special_flags, parent_flags, parent_status, parent_flags2, sleep_tail, object,
        player_mode0, player_mode1, player_id, action_effect, action_context,
        player_etc, player_etc_size, allocate, NULL, NULL, error, error_size);
}

int recvx_player_hair_sample(RecvxPlayerResource *resource, RecvxPlayerHairObject *object,
    int32_t add, uint32_t mode, char *error, size_t error_size)
{
    if (!resource || !object || !object->installed || resource->model_count <= 4u ||
        resource->model_count > RECVX_PLAYER_MODELS) return RECVX_ROOM_REQUIRED;
    RecvxPlayerModel *hair = &resource->models[4];
    int loop_result;
    return recvx_room_set_motion(&object->animation, add, mode, hair->pose,
        hair->model.object_count, hair->work, &loop_result, error, error_size);
}

int recvx_player_hair_model(RecvxPlayerResource *resource,
    RecvxPlayerHairObject *object, char *error, size_t error_size)
{
    if (!resource || !object || resource->model_count <= 4u ||
        resource->model_count > RECVX_PLAYER_MODELS) return RECVX_ROOM_BAD_ARGUMENT;
    object->model_ready = 0;
    RecvxRoomObjectWork parent = {0};
    const RecvxRoomObjectWork *parent_work = NULL;
    if (object->flags & 0x80u) {
        const int selected = hair_parent_joint(resource, object, parent.matrix);
        if (selected) return selected;
        parent_work = &parent;
    }
    RecvxRoomEntityState model = {0};
    model.flags = object->flags;
    memcpy(model.position, object->position, sizeof(model.position));
    memcpy(model.angles, object->angles, sizeof(model.angles));
    model.link_valid = (object->flags & 0x80u) != 0u;
    model.link_node = 0u; /* Immediate one-joint value borrow. */
    memcpy(model.link_offset, object->link_offset, sizeof(model.link_offset));
    memcpy(model.matrix, object->matrix, sizeof(model.matrix));
    RecvxPlayerModel *hair = &resource->models[4];
    /* A missing/malformed node tree is read after source root writes. Pass a
     * rejecting tree shape through that reached service and retain the root. */
    const uint32_t authored_count = object->id == 1212u ? 1u : 4u;
    const uint32_t count = hair->model.object_count == authored_count ? authored_count : 0u;
    const int result = recvx_room_calc_model_ordered(&model, hair->pose,
        count, hair->work, parent_work, parent_work ? 1u : 0u, error, error_size);
    memcpy(object->matrix, model.matrix, sizeof(object->matrix));
    if (!result) object->model_ready = 1;
    return result;
}

int recvx_player_hair_model_skin(const RecvxPlayerResource *resource,
    const RecvxPlayerHairObject *object, const float entity_position[3],
    RecvxRoomSkinVertex *output, size_t capacity, char *error, size_t error_size)
{
    if (!resource || !object || !entity_position || !output || resource->model_count <= 4u ||
        resource->model_count > RECVX_PLAYER_MODELS) return RECVX_ROOM_BAD_ARGUMENT;
    if (!object->model_ready) return RECVX_ROOM_REQUIRED;
    const RecvxPlayerModel *hair = &resource->models[4];
    if (!hair->skin || !hair->bind_vertices || !hair->pose || !hair->work ||
        hair->model.object_count != 4u) return RECVX_ROOM_REQUIRED;
    return recvx_room_skin_evaluate(hair->skin, hair->bind_vertices,
        hair->pose, hair->work, hair->model.object_count, 0u, entity_position,
        output, capacity, error, error_size);
}

int recvx_player_hair_link(const RecvxPlayerResource *resource,
    RecvxPlayerHairObject *object, unsigned node, unsigned detach, const float offset[3])
{
    if (!resource || !object || !object->installed || resource->model_count <= 4u ||
        resource->model_count > RECVX_PLAYER_MODELS)
        return RECVX_ROOM_REQUIRED;
    if (!offset) return RECVX_ROOM_BAD_ARGUMENT;
    for (unsigned axis = 0; axis < 3; ++axis)
        if (!isfinite(offset[axis])) return RECVX_ROOM_BAD_ARGUMENT;
    object->enemy_room = NULL;
    object->enemy_slot = 0;
    memset(&object->enemy_identity, 0, sizeof(object->enemy_identity));
    object->enemy_identity_valid = 0;
    source_EquipmentLinkFields(&object->flags, &object->link_node, object->link_offset,
        node, detach, offset);
    return RECVX_ROOM_OK;
}

int recvx_player_hair_link_enemy(const RecvxPlayerResource *resource,
    RecvxPlayerHairObject *object, const RecvxRoomRuntimeView *room,
    unsigned slot, unsigned node, unsigned detach, const float offset[3])
{
    if (!resource || !object || !object->installed || resource->model_count <= 4u ||
        resource->model_count > RECVX_PLAYER_MODELS)
        return RECVX_ROOM_REQUIRED;
    if (!room || !offset) return RECVX_ROOM_BAD_ARGUMENT;
    if (room->enemy_pool_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        slot >= room->enemy_pool_count) return RECVX_ROOM_BAD_ARGUMENT;
    for (unsigned axis = 0; axis < 3; ++axis)
        if (!isfinite(offset[axis])) return RECVX_ROOM_BAD_ARGUMENT;
    RecvxPlayerHairObject staged = *object;
    staged.enemy_room = room;
    staged.enemy_slot = slot;
    /* Resolve the new request before borrowing any parent model/work. A stale
     * prior link must neither reject nor authenticate this new setter. */
    memset(&staged.enemy_identity, 0, sizeof(staged.enemy_identity));
    staged.enemy_identity_valid = 0;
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
    *object = staged;
    return RECVX_ROOM_OK;
}

int recvx_player_hair_anchor(const RecvxPlayerResource *resource,
    const RecvxPlayerHairObject *object, float output[16], char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!resource || !object || !output || resource->model_count <= 4u ||
        resource->model_count > RECVX_PLAYER_MODELS ||
        !(object->flags & 0x80u)) return RECVX_ROOM_REQUIRED;
    float staged[16];
    const int result = hair_parent_joint(resource, object, staged);
    if (result) return fail(error, error_size, "hair anchor source parent joint required", result);
    const float *head = staged;
    for (unsigned axis = 0; axis < 3; ++axis)
        staged[12 + axis] += object->link_offset[0] * head[axis] +
            object->link_offset[1] * head[4 + axis] + object->link_offset[2] * head[8 + axis];
    for (unsigned component = 0; component < 16; ++component)
        if (!isfinite(staged[component])) return RECVX_ROOM_BAD_ARGUMENT;
    memcpy(output, staged, sizeof(staged));
    return RECVX_ROOM_OK;
}

int recvx_player_ponytail_base(const RecvxPlayerResource *resource,
    float output[16], char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!resource || !output || !resource->model_count ||
        resource->model_count > RECVX_PLAYER_MODELS)
        return fail(error, error_size, "ponytail player owner missing", RECVX_ROOM_BAD_ARGUMENT);
    const RecvxPlayerModel *body = &resource->models[0];
    if (!body->work || body->model.object_count <= 5u)
        return fail(error, error_size, "ponytail head node missing", RECVX_ROOM_REQUIRED);
    const float *head = body->work[5].matrix;
    float prepared[16];
    memcpy(prepared, head, sizeof(prepared));
    for (unsigned axis = 0; axis < 3; ++axis)
        prepared[12u + axis] += 1.5869f * head[4u + axis] + 0.7747f * head[8u + axis];
    for (unsigned component = 0; component < 16; ++component)
        if (!isfinite(prepared[component]))
            return fail(error, error_size, "ponytail head matrix nonfinite", RECVX_ROOM_BAD_ARGUMENT);
    memcpy(output, prepared, sizeof(prepared));
    return RECVX_ROOM_OK;
}

int recvx_player_body_skin(const RecvxPlayerResource *resource,
    const float entity_position[3], RecvxRoomSkinVertex *output, size_t capacity,
    char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!resource || !resource->model_count ||
        resource->model_count > RECVX_PLAYER_MODELS || !entity_position || !output)
        return fail(error, error_size, "player body skin owner missing", RECVX_ROOM_BAD_ARGUMENT);
    const RecvxPlayerModel *model = &resource->models[0];
    if (!model->skin || !model->bind_vertices || !model->pose || !model->work)
        return fail(error, error_size, "player body skin storage missing", RECVX_ROOM_REQUIRED);
    return recvx_room_skin_evaluate(model->skin, model->bind_vertices,
        model->pose, model->work, model->model.object_count, 0, entity_position,
        output, capacity, error, error_size);
}

static void player_model_destroy(RecvxPlayerModel *model)
{
    free(model->material_data);
    free(model->node_flags.values);
    free(model->pose);
    free(model->work);
    free(model->skin);
    free(model->bind_vertices);
    recvx_model_textures_destroy(model->textures, model->texture_count);
}

void recvx_player_resource_clear_appearance(RecvxPlayerResource *resource)
{
    if (!resource) return;
    free(resource->cinematic_face);
    resource->cinematic_face = NULL;
    resource->cinematic_story = 0;
    player_model_destroy(&resource->appearance);
    free(resource->cinematic_data);
    resource->cinematic_data = NULL;
    memset(&resource->appearance, 0, sizeof(resource->appearance));
    free(resource->appearance_data);
    resource->appearance_data = NULL;
    resource->appearance_skinned_hands = 0;
}

void recvx_player_resource_destroy(RecvxPlayerResource *r)
{
    if (!r) return;
    for (unsigned i = 0; i < RECVX_PLAYER_MODELS; ++i)
        player_model_destroy(&r->models[i]);
    recvx_player_resource_clear_appearance(r);
    free(r->egg_model_data);
    free(r->data);
    free(r);
}

static int model_create(const unsigned char *data, RecvxPlayerModel *m,
    int mutable_material, char *error, size_t error_size)
{
    if (recvx_effect_parse_mld(data + m->offset, m->size, &m->model) ||
        m->model.object_count > 256)
        return fail(error, error_size, "player MLD header invalid", RECVX_ROOM_BAD_MODEL);
    const unsigned count = m->model.object_count;
    /* Texture-only ML_WORK slots are real entries (US10 models 1 and 2).
     * bhMlbBinRealize preserves their null objP and zero obj_num. */
    if (!count)
    {
        if (m->model.object_offset != UINT32_MAX || m->skin_size)
            return fail(error, error_size, "player empty MLD has object/SKIN data", RECVX_ROOM_BAD_MODEL);
        return RECVX_ROOM_OK;
    }
    m->pose = calloc(count, sizeof(*m->pose));
    m->work = calloc(count, sizeof(*m->work));
    if (!m->pose || !m->work) return RECVX_ROOM_REQUIRED;
    int result = recvx_room_model_pose(&m->model, m->pose, count, error, error_size);
    if (result) return result;
    if (mutable_material) {
        m->material_data = malloc(m->model.size);
        m->node_flags.values = calloc(count, sizeof(*m->node_flags.values));
        m->node_flags.count = count;
        if (!m->material_data || !m->node_flags.values) return RECVX_ROOM_REQUIRED;
        memcpy(m->material_data, m->model.data, m->model.size);
        for (unsigned i = 0; i < count; ++i) {
            RecvxMldObjectView object;
            if (recvx_effect_mld_object(&m->model, i, &object)) return RECVX_ROOM_BAD_MODEL;
            m->node_flags.values[i] = object.eval_flags;
        }
    }
    if (!m->skin_size) return RECVX_ROOM_OK;
    m->skin = calloc(1, sizeof(*m->skin));
    if (!m->skin) return RECVX_ROOM_REQUIRED;
    result = recvx_room_skin_parse(&m->model, data + m->skin_offset,
        m->skin_size, m->skin, error, error_size);
    if (result) return result;
    if (!m->skin->vertex_count || m->skin->vertex_count > 128u * 8190u)
        return fail(error, error_size, "player SKIN vertex bound invalid", RECVX_ROOM_BAD_MODEL);
    m->bind_vertices = calloc(m->skin->vertex_count, sizeof(*m->bind_vertices));
    if (!m->bind_vertices) return RECVX_ROOM_REQUIRED;
    return recvx_room_skin_convert(&m->model, m->skin, m->bind_vertices,
        m->skin->vertex_count, error, error_size);
}

static int section(RecvxPlayerResource *r, size_t *cursor, uint32_t *offset,
    uint32_t *bytes)
{
    if (*cursor > r->size || r->size - *cursor < 4) return RECVX_ROOM_TRUNCATED;
    *bytes = word(r->data + *cursor);
    *cursor += 4;
    if (*bytes > r->size - *cursor) return RECVX_ROOM_TRUNCATED;
    *offset = (uint32_t)*cursor;
    *cursor += *bytes;
    return RECVX_ROOM_OK;
}

int recvx_player_resource_create(const unsigned char *data, size_t size,
    RecvxPlayerResource **output, char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!data || !output || *output || size < 16 || size > 16u * 1024u * 1024u)
        return fail(error, error_size, "invalid player resource arguments", RECVX_ROOM_BAD_ARGUMENT);
    RecvxPlayerResource *r = calloc(1, sizeof(*r));
    if (!r) return RECVX_ROOM_REQUIRED;
    r->data = malloc(size);
    if (!r->data) { free(r); return RECVX_ROOM_REQUIRED; }
    memcpy(r->data, data, size);
    r->size = size;
    size_t cursor = 0;
    uint32_t model_offset = 0;
    int result = section(r, &cursor, &model_offset, &r->model_bytes);
    if (result) goto failed;
    const size_t end = cursor;
    size_t block = model_offset;
    uint32_t skin_offset = 0, skin_size = 0;
    for (;;)
    {
        if (end - block < 4) { result = RECVX_ROOM_TRUNCATED; goto failed; }
        const uint32_t bytes = word(r->data + block);
        block += 4; /* Source dt1 is payload size, not the prefixed block size. */
        if (bytes == UINT32_MAX) break;
        if (!bytes) { ++r->zero_count; continue; }
        if (bytes < 4 || bytes > end - block)
        { result = RECVX_ROOM_TRUNCATED; goto failed; }
        if (!memcmp(r->data + block, "SKIN", 4))
        {
            if (skin_offset || bytes < 8 || r->model_count == RECVX_PLAYER_MODELS)
            { result = RECVX_ROOM_BAD_MODEL; goto failed; }
            skin_offset = (uint32_t)block + 4;
            skin_size = bytes - 4;
            ++r->skin_count;
        }
        else
        {
            if (r->model_count == RECVX_PLAYER_MODELS)
            { result = RECVX_ROOM_BAD_MODEL; goto failed; }
            RecvxPlayerModel *m = &r->models[r->model_count];
            m->offset = (uint32_t)block; m->size = bytes;
            m->skin_offset = skin_offset; m->skin_size = skin_size;
            result = model_create(r->data, m, r->model_count == 0u || r->model_count == 4u, error, error_size);
            if (result) goto failed;
            r->node_count += m->model.object_count;
            if (m->skin) r->vertex_count += m->skin->vertex_count;
            ++r->model_count;
            skin_offset = skin_size = 0;
        }
        block += bytes;
    }
    if (skin_offset || !r->model_count || r->models[0].model.object_count <= 5)
    { result = RECVX_ROOM_BAD_MODEL; goto failed; }
    /* bhReadPlayerData derives hd_pos from the first model's node 5. */
    memcpy(r->head_position, r->models[0].pose[5].position, sizeof(r->head_position));
    result = section(r, &cursor, &r->motion_offset, &r->motion_bytes);
    if (result) goto failed;
    RecvxRoomResourceView view = {0};
    view.data = r->data; view.size = r->size;
    result = recvx_room_motion_bank(&view, r->motion_offset,
        r->motion_offset + r->motion_bytes, &r->motion, error, error_size);
    if (result) goto failed;
    result = section(r, &cursor, &r->auxiliary_offset, &r->auxiliary_bytes);
    if (result) goto failed;
    r->texture_offset = (uint32_t)cursor;
    for (uint32_t i = 0; i < r->model_count; ++i)
    {
        RecvxPlayerModel *m = &r->models[i];
        if (m->model.texture_offset == UINT32_MAX) continue;
        if (cursor > size || size - cursor < 4)
        { result = RECVX_ROOM_TRUNCATED; goto failed; }
        uint32_t bytes = word(r->data + cursor);
        cursor += 4;
        /* Player data uses source 32-byte alignment, weapon data uses 64. */
        if (bytes & 0x80000000u)
        {
            cursor = (cursor + 31u) & ~(size_t)31u;
            bytes &= 0x7fffffffu;
        }
        if (cursor > size || bytes > size - cursor)
        { result = RECVX_ROOM_TRUNCATED; goto failed; }
        m->texture_offset = (uint32_t)cursor;
        m->texture_bytes = bytes;
        result = recvx_model_textures_create(&m->model, r->data, size,
            m->texture_offset, bytes, &m->textures, &m->texture_count, error, error_size);
        if (result) goto failed;
        r->texture_count += m->texture_count;
        for (uint32_t t = 0; t < m->texture_count; ++t)
            r->rgba_bytes += m->textures[t].rgba_size;
        if (r->rgba_bytes > 64u * 1024u * 1024u)
        { result = RECVX_ROOM_BAD_CHUNK; goto failed; }
        cursor += bytes;
    }
    r->texture_owner=r;
    uint32_t first=0;
    for(unsigned i=0;i<r->model_count;++i) {
        r->texture_lists[i].first=first;
        r->texture_lists[i].count=r->models[i].texture_count;
        first+=r->models[i].texture_count;
    }
    *output = r;
    return RECVX_ROOM_OK;
failed:
    if (error && error_size && !*error)
        snprintf(error, error_size, "player CPU sections invalid (status %d)", result);
    recvx_player_resource_destroy(r);
    return result;
}

int recvx_player_resource_install_claire_eggs(RecvxPlayerResource *alternate,
    RecvxPlayerResource *original, unsigned profile)
{
    if (!alternate || !original || alternate == original || profile >= 4u ||
        alternate->texture_owner != alternate || original->texture_owner != original ||
        !alternate->data || !original->data || alternate->egg_model_data || original->egg_model_data ||
        alternate->model_count != (profile == 0u || profile == 3u ? 5u : 4u) ||
        original->model_count != 8u || alternate->models[0].model.object_count != RECVX_PLAYER_BODY_JOINTS ||
        alternate->motion_offset > alternate->size || original->motion_offset > original->size ||
        !alternate->motion_bytes || alternate->motion_bytes > alternate->size - alternate->motion_offset ||
        original->motion_bytes > original->size - original->motion_offset ||
        alternate->motion.slot_count != 100u || original->motion.slot_count != 100u)
        return RECVX_ROOM_REQUIRED;
    if (profile == 0u) {
        if (alternate->motion_bytes != original->motion_bytes ||
            memcmp(alternate->data + alternate->motion_offset, original->data + original->motion_offset,
                alternate->motion_bytes)) return RECVX_ROOM_REQUIRED;
    } else {
        /* Only the empty campaign reaction and egg slots can inherit Claire's
         * tracks. They point into the same owned bytes as the two models. */
        for (unsigned i = 90u; i <= 97u; ++i) {
            const RecvxRoomMotionWork *track = &original->motion.slots[i];
            if (alternate->motion.slots[i].data || !track->data || !track->frame_count ||
                track->object_count != (i < 93u ? RECVX_PLAYER_BODY_JOINTS : 5u))
                return RECVX_ROOM_REQUIRED;
        }
    }

    for (unsigned i = 6u; i <= 7u; ++i) {
        const RecvxPlayerModel *model = &original->models[i];
        if (model->model.object_count != (i == 6u ? 2u : 5u) ||
            !model->pose || !model->work || !model->texture_count || !model->textures ||
            (i == 7u && !model->skin))
            return RECVX_ROOM_REQUIRED;
    }
    size_t rgba = alternate->rgba_bytes;
    for (unsigned i = 6u; i <= 7u; ++i)
        for (unsigned t = 0; t < original->models[i].texture_count; ++t)
            rgba += original->models[i].textures[t].rgba_size;
    if (rgba > 64u * 1024u * 1024u) return RECVX_ROOM_REQUIRED;

    /* The model and SKIN views point into these bytes. The alternate motion
     * bank and body textures keep their own original resource identity. */
    if (profile != 0u) {
        for (unsigned i = 90u; i <= 97u; ++i) {
            alternate->motion.slots[i] = original->motion.slots[i];
            ++alternate->motion.loaded_count;
        }
        alternate->motion.end_offset = 0;
    }
    alternate->egg_model_data = original->data;
    original->data = NULL;
    for (unsigned i = 6u; i <= 7u; ++i) {
        RecvxPlayerModel *model = &alternate->models[i];
        *model = original->models[i];
        memset(&original->models[i], 0, sizeof(*model));
        alternate->texture_lists[i].first = alternate->texture_count;
        alternate->texture_lists[i].count = model->texture_count;
        alternate->texture_count += model->texture_count;
        alternate->node_count += model->model.object_count;
        if (model->skin) {
            ++alternate->skin_count;
            alternate->vertex_count += model->skin->vertex_count;
        }
    }
    alternate->rgba_bytes = rgba;
    alternate->model_count = 8u;
    return RECVX_ROOM_OK;
}

static int player_appearance_rig(RecvxPlayerResource *resource, const RecvxPlayerModel *model,
    unsigned count, unsigned id, char *error, size_t error_size)
{
    /* Model-local roles certified from the original RDX trees. The five
     * face children of the story rig follow the sampled head. */
    static const int8_t story[27] = {
        0,1,2,3,4,5, -1,-1,-1,-1,-1, 6,7,8,9,10,11,12,13, 14,15,16,17,18,19,20,21
    };
    static const int8_t prisoner[18] = {
        0,1, 14,15,16,18,19,20, 2,3,4,5, 7,8,9,11,12,13
    };
    /* Nodes 5 and 9 weight the backs of the thighs, not toes. Follow
     * the same thigh basis at their own bind offsets (zero local turn). */
    static const int8_t anatomist[20] = {
        0,1, 14,15,16,14, 18,19,20,18, 2,3,4,5, 7,8,9,11,12,13
    };
    static const int8_t scripted_prisoner[18] = {
        0,1,2,3,4,5, 7,8,9, 11,12,13, 14,15,16,18,19,20
    };
    static const uint8_t anatomist_parents[20] = {
        UINT8_MAX,0, 1,2,3,2, 1,6,7,6, 1,10,11,12, 11,14,15,11,17,18
    };
    static const uint8_t scripted_prisoner_parents[18] = {
        UINT8_MAX,0,1,2,3,4, 3,6,7, 3,9,10, 1,12,13,1,15,16
    };
    static const uint8_t story_parents[27] = {
        UINT8_MAX,0,1,2,3,4, 5,5,5,5,5, 3,11,12,13, 3,15,16,17, 1,19,20,21, 1,23,24,25
    };
    static const uint8_t prisoner_parents[18] = {
        UINT8_MAX,0, 1,2,3, 1,5,6, 1,8,9,10, 9,12,13, 9,15,16
    };
    const RecvxPlayerModel *body = &resource->models[0];
    RecvxRoomObjectPose rest[RECVX_PLAYER_BODY_JOINTS];
    if (!model->skin || model->model.object_count != count || model->skin->bone_count != count ||
        body->model.object_count != RECVX_PLAYER_BODY_JOINTS || !body->work || !body->pose ||
        recvx_room_model_pose(&body->model, rest, RECVX_PLAYER_BODY_JOINTS, error, error_size))
        return fail(error, error_size, "player appearance requires a compatible SKIN rig", RECVX_ROOM_BAD_MODEL);

    const int8_t *map = NULL;
    const uint8_t *expected_parents = NULL;
    if (count == 27u) {
        map = story;
        expected_parents = story_parents;
    } else if (id == 26u && count == 20u) {
        map = anatomist;
        expected_parents = anatomist_parents;
    } else if (id == 51u && count == 18u) {
        map = scripted_prisoner;
        expected_parents = scripted_prisoner_parents;
    } else if (id == 1u && count == 18u) {
        map = prisoner;
        expected_parents = prisoner_parents;
    }
    if (!map && count != RECVX_PLAYER_BODY_JOINTS)
        return fail(error, error_size, "player appearance joint count", RECVX_ROOM_BAD_MODEL);
    uint8_t parents[RECVX_PLAYER_APPEARANCE_JOINTS];
    memset(parents, UINT8_MAX, sizeof(parents));
    for (unsigned node = 0; node < count; ++node) {
        for (unsigned child = model->pose[node].child; child != UINT32_MAX; child = model->pose[child].sibling)
            parents[child] = (uint8_t)node;
        if (model->skin->bone_nodes[node] != node ||
            (node && parents[node] >= node) ||
            (map && parents[node] != expected_parents[node]) ||
            (!map && (model->pose[node].child != rest[node].child || model->pose[node].sibling != rest[node].sibling)))
            return fail(error, error_size, "player appearance joint mapping", RECVX_ROOM_BAD_MODEL);
        for (unsigned axis = 0; axis < 3u; ++axis)
            if (model->pose[node].angles[axis])
                return fail(error, error_size, "player appearance bind angles", RECVX_ROOM_BAD_MODEL);
    }
    for (unsigned node = 0; node < RECVX_PLAYER_BODY_JOINTS; ++node) {
        for (unsigned axis = 0; axis < 3u; ++axis)
            if (rest[node].angles[axis])
                return fail(error, error_size, "player body bind angles", RECVX_ROOM_BAD_MODEL);
        for (unsigned child = rest[node].child; child != UINT32_MAX; child = rest[child].sibling)
            for (unsigned axis = 0; axis < 3u; ++axis)
                rest[child].position[axis] += rest[node].position[axis];
    }

    /* A wrist can exist solely to attach the separate equipment hand.
     * Count vertices from the visible body SKIN, which may be owned by a
     * different node than the wrist receiving the weight. */
    unsigned skinned_hands = 0;
    for (unsigned i = 0; i < 128u; ++i) {
        const RecvxRoomSkinGroup *group = &model->skin->groups[i];
        if (!group->vertex_count) continue;
        RecvxMldObjectView owner;
        if (recvx_effect_mld_object(&model->model, group->owner_node, &owner))
            return fail(error, error_size, "player appearance SKIN owner", RECVX_ROOM_BAD_MODEL);
        if (owner.eval_flags & 8u) continue;
        for (uint32_t v = 0; v < group->vertex_count; ++v) {
            const uint32_t bone = model->bind_vertices[group->first_vertex + v].packed_weight >> 24;
            const int source = map ? map[bone] : (int)bone;
            if (source == 9) skinned_hands |= 1u;
            if (source == 13) skinned_hands |= 2u;
        }
    }
    resource->appearance_skinned_hands = (uint8_t)skinned_hands;
    memset(resource->appearance_target_nodes, -1, sizeof(resource->appearance_target_nodes));
    for (unsigned node = 0; node < count; ++node) {
        const int source = map ? map[node] : (int)node;
        const int parent = node ? (map ? map[parents[node]] : parents[node]) : -1;
        resource->appearance_source_nodes[node] = (int8_t)source;
        resource->appearance_parents[node] = parents[node];
        /* A secondary weight pivot must not replace the joint for attachments. */
        if (source >= 0 && resource->appearance_target_nodes[source] < 0)
            resource->appearance_target_nodes[source] = (int8_t)node;
        for (unsigned axis = 0; axis < 3u; ++axis) {
            float offset = model->pose[node].position[axis];
            if (source >= 0 && parent >= 0)
                offset -= rest[source].position[axis] - rest[parent].position[axis];
            resource->appearance_bone_offsets[node][axis] = offset;
        }
    }
    const int left_shoulder = resource->appearance_target_nodes[11];
    const int left_elbow = resource->appearance_target_nodes[12];
    const int left_wrist = resource->appearance_target_nodes[13];
    const int right_wrist = resource->appearance_target_nodes[9];
    if (left_shoulder < 0 || left_elbow < 0 || left_wrist < 0 || right_wrist < 0 ||
        right_wrist >= left_wrist || parents[left_elbow] != (unsigned)left_shoulder ||
        parents[left_wrist] != (unsigned)left_elbow)
        return fail(error, error_size, "player appearance arm mapping", RECVX_ROOM_BAD_MODEL);
    return RECVX_ROOM_OK;
}

int recvx_player_resource_install_appearance(RecvxPlayerResource *resource,
    unsigned char *data, size_t size, unsigned record, unsigned id, unsigned joints,
    char *error, size_t error_size)
{
    if (!resource || !resource->model_count || resource->appearance_data || resource->cinematic_data ||
        !data || size > UINT32_MAX)
        return fail(error, error_size, "player appearance input", RECVX_ROOM_BAD_ARGUMENT);
    RecvxRoomResourceView room = {0};
    int result = recvx_room_parse(data, size, &room, error, error_size);
    if (result) return result;
    RecvxRoomRuntimeView *runtime = calloc(1, sizeof(*runtime));
    if (!runtime) return RECVX_ROOM_REQUIRED;
    RecvxPlayerModel model = {0};
    result = recvx_room_build_runtime(&room, runtime, error, error_size);
    if (result) goto done;
    if (record >= runtime->enemy_count || runtime->enemies[record].id != id ||
        !runtime->enemy_models[record].model_count) {
        result = fail(error, error_size, "player appearance enemy record", RECVX_ROOM_BAD_MODEL);
        goto done;
    }
    const RecvxRoomEnemyModel *original = &runtime->enemy_models[record].models[0];
    model.offset = original->offset;
    model.size = original->size;
    model.skin_offset = original->skin_offset;
    model.skin_size = original->skin_size;
    result = model_create(data, &model, 0, error, error_size);
    if (result) goto done;

    RecvxMldBlockView texture_model = {0};
    uint32_t stream = 0, offset = 0, names = 0;
    size_t end = 0;
    result = recvx_room_enemy_texture_stream(runtime, record, 0, &stream, &texture_model, error, error_size);
    if (!result) result = recvx_room_model_texture_stream(&room, &texture_model, stream,
        &offset, &end, &names, error, error_size);
    if (result) goto done;
    model.texture_offset = offset;
    model.texture_bytes = (uint32_t)(end - offset);
    result = recvx_model_textures_create(&texture_model, data, size, offset, model.texture_bytes,
        &model.textures, &model.texture_count, error, error_size);
    if (result) goto done;
    if (!names || model.texture_count != names || resource->texture_count > 256u ||
        names > 256u - resource->texture_count) {
        result = fail(error, error_size, "player appearance texture capacity", RECVX_ROOM_BAD_MODEL);
        goto done;
    }
    result = player_appearance_rig(resource, &model, joints, id, error, error_size);
    if (result) goto done;
    if (joints == 27u) {
        /* Retain no room-arena, animation controller or live actor pointers.
         * The detached MASK service uses the converted face group's bind space. */
        const RecvxRoomEnemyContainer *container = &runtime->enemy_models[record];
        RecvxRoomMaskView mask;
        RecvxRoomFaceHierarchy *face = calloc(1, sizeof(*face));
        if (!face) { result = RECVX_ROOM_REQUIRED; goto done; }
        if (!container->mask_count ||
            recvx_room_mask_parse(data + container->mask_offset, container->mask_size,
                &mask, error, error_size) ||
            recvx_room_face_hierarchy(&model.model, &mask, face, error, error_size) ||
            face->count != 31u || face->face_node != 1u || face->tooth_node >= face->count ||
            face->tongue_node >= face->count || face->eye_nodes[0] >= face->count ||
            face->eye_nodes[1] >= face->count) {
            free(face);
            result = fail(error, error_size, "cinematic MASK hierarchy", RECVX_ROOM_BAD_MODEL);
            goto done;
        }
        const RecvxRoomSkinGroup *group = NULL;
        for (unsigned n = 0; n < 128u; ++n) {
            const RecvxRoomSkinGroup *g = &model.skin->groups[n];
            if (g->vertex_count && g->owner_node == face->source_nodes[face->face_node]) group = g;
        }
        if (!group || group->first_vertex > model.skin->vertex_count ||
            group->vertex_count > model.skin->vertex_count - group->first_vertex ||
            recvx_room_face_init_jaw(face, model.bind_vertices + group->first_vertex,
                group->vertex_count, error, error_size)) {
            free(face);
            result = fail(error, error_size, "cinematic MASK face group or jaw", RECVX_ROOM_BAD_MODEL);
            goto done;
        }
        face->face_source = model.bind_vertices + group->first_vertex;
        resource->cinematic_face = face;
    }
    resource->appearance = model;
    resource->appearance_data = data;
done:
    if (result) player_model_destroy(&model);
    free(runtime);
    return result;
}

static int player_appearance_work(const RecvxPlayerResource *resource,
    const RecvxRoomObjectWork *source, unsigned count, RecvxRoomObjectWork *work)
{
    work[0] = source[0];
    /* Reuse source rotations and sample travel. Apply the target rest offset
     * in the target parent's basis. Extra face joints follow that parent.
     * Skipped player joints still contribute to the sampled relative travel. */
    for (unsigned node = 1; node < count; ++node) {
        const unsigned parent = resource->appearance_parents[node];
        const int source_node = resource->appearance_source_nodes[node];
        const int source_parent = resource->appearance_source_nodes[parent];
        const float *basis = work[parent].matrix;
        const float *offset = resource->appearance_bone_offsets[node];
        work[node] = source_node >= 0 ? source[source_node] : work[parent];
        for (unsigned axis = 0; axis < 3u; ++axis) {
            const float relative = source_node >= 0 ?
                source[source_node].matrix[12u + axis] - source[source_parent].matrix[12u + axis] : 0.0f;
            work[node].matrix[12u + axis] = basis[12u + axis] + relative +
                basis[axis] * offset[0] + basis[4u + axis] * offset[1] + basis[8u + axis] * offset[2];
        }
    }
    if (resource->appearance_support_hand) {
        const unsigned wrist = (unsigned)resource->appearance_target_nodes[13];
        if (wrist < count) {
            const unsigned right = (unsigned)resource->appearance_target_nodes[9];
            const unsigned shoulder = (unsigned)resource->appearance_target_nodes[11];
            const unsigned elbow = (unsigned)resource->appearance_target_nodes[12];
            float target[3];
            /* Projected wrists keep their sampled rotation. Moving the left
             * wrist by the right wrist's own shift preserves the source pair
             * transform, including its changes while reloading. */
            for (unsigned axis = 0; axis < 3u; ++axis)
                target[axis] = source[13].matrix[12u+axis] +
                    (work[right].matrix[12u+axis] - source[9].matrix[12u+axis]);
            if (recvx_player_arm_follow(work[shoulder].matrix, work[elbow].matrix, work[wrist].matrix, target))
                return RECVX_ROOM_BAD_MODEL;
        }
    }
    return RECVX_ROOM_OK;
}

/* SKIN removes this rotation from the projected world basis to blend joint
 * vertices with the parent. A collapsed shoulder or spine can have a
 * different parent than the corresponding source joint. */
int recvx_player_local_angles(const float parent[16], const float matrix[16],
    int32_t angles[3])
{
    float inverse[16], local[16];
    if (recvx_player_matrix_inverse(parent, inverse)) return RECVX_ROOM_BAD_MODEL;
    recvx_player_matrix_multiply(inverse, matrix, local);
    const float cosine = hypotf(local[0], local[1]);
    const float units = 32768.0f / 3.14159265358979323846f;
    const float pitch = atan2f(-local[2], cosine);
    const int singular = cosine < 0.0001f;
    const float roll = singular ? atan2f(-local[9], local[5]) : atan2f(local[6], local[10]);
    const float yaw = singular ? 0.0f : atan2f(local[1], local[0]);
    if (!isfinite(cosine) || !isfinite(pitch) || !isfinite(roll) || !isfinite(yaw))
        return RECVX_ROOM_BAD_MODEL;
    angles[0] = (int32_t)roundf(units * roll);
    angles[1] = (int32_t)roundf(units * pitch);
    angles[2] = (int32_t)roundf(units * yaw);
    return RECVX_ROOM_OK;
}

int recvx_player_appearance_pose(const RecvxPlayerResource *resource,
    RecvxRoomObjectPose pose[RECVX_PLAYER_APPEARANCE_JOINTS],
    RecvxRoomObjectWork work[RECVX_PLAYER_APPEARANCE_JOINTS])
{
    if (!resource || !resource->appearance_data || !pose || !work)
        return RECVX_ROOM_BAD_ARGUMENT;
    const RecvxPlayerModel *source = &resource->models[0];
    const RecvxPlayerModel *model = &resource->appearance;
    const unsigned count = model->model.object_count;
    memcpy(pose, model->pose, count * sizeof(*pose));
    if (player_appearance_work(resource, source->work, count, work)) return RECVX_ROOM_BAD_MODEL;
    memcpy(pose[0].angles, source->pose[0].angles, sizeof(pose[0].angles));
    for (unsigned node = 1; node < count; ++node) {
        const unsigned parent = resource->appearance_parents[node];
        if (resource->appearance_source_nodes[node] >= 0 &&
            recvx_player_local_angles(work[parent].matrix, work[node].matrix, pose[node].angles))
            return RECVX_ROOM_BAD_MODEL;
    }
    return RECVX_ROOM_OK;
}

int recvx_player_appearance_joint(const RecvxPlayerResource *resource,
    const RecvxRoomObjectWork *source_work, unsigned count, unsigned node, float matrix[16])
{
    if (!source_work || !matrix || node >= count) return RECVX_ROOM_BAD_ARGUMENT;
    const float *source = source_work[node].matrix;
    RecvxRoomObjectWork work[RECVX_PLAYER_APPEARANCE_JOINTS];
    if (resource && resource->appearance_data && node) {
        if (count != RECVX_PLAYER_BODY_JOINTS) return RECVX_ROOM_BAD_MODEL;
        const int joint = resource->appearance_target_nodes[node];
        if (joint >= 0) {
            unsigned project_count = (unsigned)joint + 1u;
            if (resource->appearance_support_hand && (node == 11u || node == 12u))
                project_count = (unsigned)resource->appearance_target_nodes[13] + 1u;
            if (player_appearance_work(resource, source_work, project_count, work)) return RECVX_ROOM_BAD_MODEL;
            source = work[joint].matrix;
        }
    }
    for (unsigned i = 0; i < 16u; ++i)
        if (!isfinite(source[i])) return RECVX_ROOM_BAD_MODEL;
    memcpy(matrix, source, 16u * sizeof(float));
    return RECVX_ROOM_OK;
}

const void *recvx_player_texture_list(const RecvxPlayerResource *resource,unsigned model)
{
    const RecvxPlayerResource *owner=resource?resource->texture_owner:NULL;
    return owner && owner->texture_owner==owner && model<owner->model_count &&
        owner->models[model].textures && owner->texture_lists[model].count ?
        &owner->texture_lists[model]:NULL;
}

int recvx_player_texture_view(const RecvxPlayerResource *resource,const void *list,
    unsigned *first,unsigned *count)
{
    const RecvxPlayerResource *owner=resource?resource->texture_owner:NULL;
    if(!owner || owner->texture_owner!=owner || !list || !first || !count)return RECVX_ROOM_REQUIRED;
    for(unsigned i=0;i<owner->model_count;++i)if(list==&owner->texture_lists[i]) {
        const RecvxPlayerTextureList *view=&owner->texture_lists[i];
        if(!owner->models[i].textures || view->count!=owner->models[i].texture_count ||
            !view->count || view->first>owner->texture_count ||
            view->count>owner->texture_count-view->first)return RECVX_ROOM_REQUIRED;
        *first=view->first;*count=view->count;return RECVX_ROOM_OK;
    }
    return RECVX_ROOM_REQUIRED;
}

static void player_take_item(RecvxRoomActorState *actor,RecvxPlayerActionWork *work,
    const RecvxRoomRuntimeView *room,uint32_t i,const RecvxRoomCollisionRecord *record,
    uint32_t callback,uint32_t *state_flags,uint32_t *callback_flags,
    uint32_t *interaction_index,uint16_t *item_id)
{
    const unsigned target=record->parameters[0];
    RecvxRoomActorState staged = *actor;
    RecvxPlayerActionWork extra = *work;
    uint32_t state = *state_flags;
    callback |= 0x100u;
    if (record->attributes & 1u) {
        extra.flags |= 0x10000u; extra.status |= 0x10000u; state |= 4u;
        staged.mode[0] = 1; staged.mode[1] = 0; staged.mode[2] = 19; staged.mode[3] = 0;
    } else { state &= ~4u; callback |= 0x10u; }
    *actor = staged; *work = extra; *state_flags = state; *callback_flags = callback;
    *interaction_index = i; *item_id = room->items[target].id;
}

static uint32_t interaction_reject(int32_t yaw)
{
    const unsigned quadrant=((uint32_t)yaw+8192u)&0xc000u;
    return quadrant==0x8000u ? 0x400u : quadrant==0x4000u ? 0x800u :
        quadrant==0u ? 0x1000u : 0x2000u;
}

/* Only a missed local examine edge can start this short, item-specific
 * retry. Sample the same forward offset that WallEx eased into the pose.
 * Never retry a door, stair, inactive lid, dynamic drop or scripted box. */
static void moving_pickup(RecvxRoomActorState *actor,RecvxPlayerActionWork *work,
    const RecvxRoomEntityState *entity,const RecvxPlayerCollisionProbe *probe,
    const RecvxRoomRuntimeView *room,uint32_t frame,int retry,float sn,float cs,
    uint32_t *state_flags,uint32_t *callback_flags,uint32_t *interaction_index,uint16_t *item_id)
{
    if(!room->actor_graph_owner || !room->actor_graph_generation || room->item_count>128u ||
       actor->mode[1] || (work->status&0x20030u) || (*callback_flags&0x100u) ||
       work->door_pending || work->examine_pending || work->stair_pending || work->item_box_pending ||
       !isfinite(probe->radius_current) || !isfinite(sn) || !isfinite(cs))return;
    const int moving=actor->mode[2]>=3u && actor->mode[2]<=6u;
    if(!moving && !(retry && actor->mode[2]==0u))return;
    const float reach=2.0f+fminf(3.0f,fmaxf(0.0f,probe->radius_current));
    const float from[3]={entity->position[0],entity->position[1]+6.0f,entity->position[2]};
    const uint32_t reject=interaction_reject(entity->angles[1]);
    uint32_t best=UINT32_MAX;
    float nearest=0.0f;
    int delayed=0;
    for(uint32_t i=0;i<room->collision.counts[1];++i) {
        if(retry && i!=work->pickup_record)continue;
        const RecvxRoomCollisionRecord *rec=&room->collision.records[1][i];
        const unsigned target=rec->parameters[0];
        if(!(rec->flags&1u) || rec->type!=4u || rec->floor!=actor->floor ||
           (rec->attributes&(2u|reject)) || target>=room->item_count ||
           !(room->item_state[target].flags&1u) ||
           (retry && (work->pickup_item!=room->items[target].id || work->pickup_target!=target)))
            continue;
        const float x0=rec->position[0],z0=rec->position[2];
        const float x1=x0+rec->extent[0],z1=z0+rec->extent[2];
        if(!isfinite(x0) || !isfinite(z0) || !isfinite(x1) || !isfinite(z1) || x1<x0 || z1<z0)continue;
        for(float step=1.5f;step<=reach+1.5f;step+=0.25f) {
            const float x=from[0]-sn*step,z=from[2]-cs*step;
            const float px=fminf(x1,fmaxf(x0,x)),pz=fminf(z1,fmaxf(z0,z));
            const float dx=px-x,dz=pz-z;
            if(dx*dx+dz*dz>0.25f)continue;
            const float delta[3]={px-from[0],0.0f,pz-from[2]};
            const float distance=delta[0]*delta[0]+delta[2]*delta[2];
            if((best!=UINT32_MAX && distance>=nearest) ||
               !recvx_room_actor_graph_pickup_clear(room,from,delta))break;
            best=i;nearest=distance;
            delayed=distance>(reach+0.5f)*(reach+0.5f);
            break;
        }
    }
    if(best==UINT32_MAX)return;
    const RecvxRoomCollisionRecord *rec=&room->collision.records[1][best];
    if(delayed) {
        if(!moving)return;
        if(!retry)work->pickup_frame=frame;
        work->pickup_record=best;
        work->pickup_target=rec->parameters[0];
        work->pickup_item=room->items[work->pickup_target].id;
        work->pickup_floor=actor->floor;
        work->pickup_generation=room->actor_graph_generation;
        return;
    }
    uint32_t callback=*callback_flags;
    if(rec->attributes&0x10u)callback|=0x20000u;
    player_take_item(actor,work,room,best,rec,callback,state_flags,callback_flags,interaction_index,item_id);
}

static int player_interaction(RecvxRoomActorState *actor,
    RecvxPlayerActionWork *work, const RecvxRoomEntityState *entity,
    const RecvxPlayerCollisionProbe *probe, const RecvxRoomRuntimeView *room,
    uint32_t pad_press, uint32_t game_flags, uint32_t *state_flags, uint32_t *callback_flags,
    uint32_t *interaction_index, uint16_t *item_id,
    RecvxMessageRuntime *message, RecvxMessageModalInput *pad,
    const RecvxPlayerBasicFrameInput *input)
{
    if (!actor || !work || !entity || !probe || !room || !state_flags ||
        !callback_flags || !interaction_index || !item_id) return RECVX_ROOM_BAD_ARGUMENT;
    const int assist=input && input->pickup_assist && !(game_flags&9u) && !input->push_walk;
    const uint32_t frame=assist ? input->gameplay_frame : 0u;
    const int retry=assist && !(pad_press&0x200u) && work->pickup_generation &&
        work->pickup_generation==room->actor_graph_generation && work->pickup_floor==actor->floor &&
        frame-work->pickup_frame<=4u;
    work->pickup_generation=0;
    if (actor->mode[0] != 1u || (work->status & 0x10080u) ||
        (work->flags & 0x4000004u) || (*callback_flags & 0x4017u) ||
        (!(pad_press & 0x200u) && !retry)) return RECVX_ROOM_OK;
    if (room->collision.counts[1] && !room->collision.records[1]) return RECVX_ROOM_REQUIRED;
    const float radians = (float)(entity->angles[1] & 65535) * (6.283185307179586f / 65536.0f);
    const float sn = sinf(radians), cs = cosf(radians);
    if(retry) {
        if(room->collision.counts[1]>UINT32_MAX-64u)return RECVX_ROOM_REQUIRED;
        moving_pickup(actor,work,entity,probe,room,frame,1,sn,cs,
            state_flags,callback_flags,interaction_index,item_id);
        return RECVX_ROOM_OK;
    }
    const float distances[5] = {4.5f - probe->radius_current, 0.75f, 4.5f,
        6.0f - probe->radius_current, 2.0f};
    uint32_t callback = *callback_flags & ~0x100u;
    uint32_t selected_index = *interaction_index;
    RecvxRoomCollisionRecord box_misc[64],box_floors[64];RecvxRoomCollisionView dynamic={0};
    if(room->actor_graph_owner && recvx_room_actor_graph_dynamic_floors(room,
        box_misc,box_floors,&dynamic,NULL,0))return RECVX_ROOM_REQUIRED;
    int descent_blocked=0;
    const size_t static_count=room->collision.counts[1];
    if(static_count>UINT32_MAX-64u)return RECVX_ROOM_REQUIRED;
    for (uint32_t i = 0; i < static_count+dynamic.counts[1]; ++i) {
        const RecvxRoomCollisionRecord *record = i<static_count?
            &room->collision.records[1][i]:&dynamic.records[1][i-static_count];
        if (!(record->flags & 1u)) continue;
        if (record->type > 4u) continue;
        const unsigned type = record->type;
        const float x = (type == 0u || type == 3u ? probe->forward_position[0] : entity->position[0]) - distances[type] * sn;
        const float z = (type == 0u || type == 3u ? probe->forward_position[2] : entity->position[2]) - distances[type] * cs;
        if (!isfinite(x) || !isfinite(z)) return RECVX_ROOM_BAD_ARGUMENT;
        if (record->floor != actor->floor || x < record->position[0] ||
            x > record->position[0] + record->extent[0] || z < record->position[2] ||
            z > record->position[2] + record->extent[2]) continue;
        fprintf(stderr,"Player interaction candidate: record=%u type=%u floor=%d attributes=0x%08x parameters=%u/%u/%u/%u point=%.4f,%.4f angle=%d scope=cpu-request\n",
            i,type,record->floor,record->attributes,record->parameters[0],record->parameters[1],
            record->parameters[2],record->parameters[3],x,z,entity->angles[1]);
        selected_index = i;
        if(type==1u) {
            /* Original bhCheckExmAtari sets cb_flg/8 before type dispatch.
             * Room scripts consume the same interaction on stair entry. */
            callback|=0x100u;
            /* bhCheckExmAtari case1 returns even when the gate is closed.
             * Do not silently accept a stair interaction before its complete
             * ownership/control/retirement family is bound here. */
            if(!(work->status&0x10u) && !(record->attributes&0x400000u)) {
                if(room->actor_graph_owner && !(record->attributes&1u)) {
                    work->stair_pending=1;work->stair_index=i;
                    *callback_flags=callback;*interaction_index=i;
                    return RECVX_ROOM_OK;
                }
                fprintf(stderr,"Native boundary failure: boundary=player.interaction.stair dependency=player-stair-family caller=bhCheckExmAtari record=%u floor=%d attributes=0x%08x parameters=%u/%u/%u/%u\n",
                    i,record->floor,record->attributes,record->parameters[0],record->parameters[1],
                    record->parameters[2],record->parameters[3]);
                return RECVX_ROOM_REQUIRED;
            }
            *callback_flags=callback|0x100u;*interaction_index=i;
            return RECVX_ROOM_OK;
        }
        if(type==2u) {
            callback|=0x100u;
            if(!(work->status&0x20u) && record->parameters[0]==0u) {
                if(!room->actor_graph_owner)return RECVX_ROOM_REQUIRED;
                work->stair_pending=1;work->stair_index=i;
                *callback_flags=callback;*interaction_index=i;
                return RECVX_ROOM_OK;
            }
            if(!(work->status&0x20u) && record->parameters[0]!=0u)descent_blocked=1;
            if(record->parameters[0]!=0u || (work->status&0x20u))continue;
            *callback_flags=callback;*interaction_index=i;return RECVX_ROOM_OK;
        }
        if (type != 0u && type != 3u && type != 4u) continue;
        if (record->attributes & interaction_reject(entity->angles[1])) continue;
        if (type == 0u) {
            /* The shared door owner validates the catalog variant, entrance
             * and source procedure before loading the authored target. */
            if ((game_flags & 0x1u) || (game_flags & 0x8u) ||
                record->parameters[0] > 255u || record->parameters[1] > 255u ||
                record->parameters[2] > 255u || record->parameters[3] > 255u)
                continue;
            RecvxPlayerActionWork extra = *work;
            extra.door_pending = 1;
            extra.door_stage = (uint8_t)record->parameters[0];
            extra.door_room = (uint8_t)record->parameters[1];
            extra.door_position = (uint8_t)record->parameters[2];
            extra.door_type = (uint8_t)record->parameters[3];
            extra.door_attributes = (uint16_t)record->attributes;
            extra.status |= 0x80000000u;
            *work = extra;
            *callback_flags = callback | 0x101u;
            *interaction_index = i;
            return RECVX_ROOM_OK;
        }
        if (type == 3u) {
            if (*state_flags & 0x80u) {
                *callback_flags=callback|0x100u;*interaction_index=i;
                return RECVX_ROOM_OK;
            }
            const int fixed=(record->attributes&9u)!=0;
            if (!(record->attributes&0x8009u)) {
                *callback_flags=callback|0x100u;*interaction_index=i;
                return RECVX_ROOM_OK;
            }
            if(!message || !pad || pad->valid || !room->resource)return RECVX_ROOM_REQUIRED;
            RecvxMessageRuntime staged_message=*message;
            RecvxMessageModalInput staged_pad=*pad;
            uint32_t state=*state_flags, callbacks=callback|0x100u;
            if ((record->attributes&0x8000u) && recvx_message_set_room(room->resource,record->parameters[1],
                &staged_message,&state,&callbacks,NULL,0)) return RECVX_ROOM_REQUIRED;
            staged_pad.saved_on=pad->on;staged_pad.saved_press=pad->press;
            staged_pad.saved_old=pad->old;staged_pad.press=0;staged_pad.valid=1;
            *message=staged_message;*pad=staged_pad;
            if(fixed) {
                work->examine_pending=1;work->examine_camera=record->parameters[0];
                work->examine_key=record->parameters[2];work->examine_attributes=record->attributes;
                state|=0x84u;callbacks|=8u;
            }
            if(record->attributes&0x8000u){state|=0x2004u;callbacks|=0x20u;}
            *state_flags=state;*callback_flags=callbacks;
            *interaction_index=i;
            return RECVX_ROOM_OK;
        }
        if (type != 4u) continue;
        const unsigned target = record->parameters[0];
        if (!(record->attributes & 2u)) {
            /* Original SYS.itwp has 128 cleared slots. A disabled item (also
             * an unpopulated slot) falls through to the same-index object lid.
             * Keep a malformed index distinct from a valid inactive slot. */
            if(target>=128u || room->item_count>128u)
                return RECVX_ROOM_REQUIRED;
            if(record->attributes&0x10u)callback|=0x20000u;
            if(target<room->item_count && (room->item_state[target].flags&1u)) {
                player_take_item(actor,work,room,i,record,callback,state_flags,callback_flags,interaction_index,item_id);
                return RECVX_ROOM_OK;
            }
        } else if(record->attributes&0xcu) {
            callback|=(record->attributes&4u)?0x80000u:0x100000u;
        }
        *callback_flags=callback|0x100u;
        *interaction_index=i;
        if(target==255u) {
            *callback_flags|=0x40000u;
            return RECVX_ROOM_OK;
        }
        if(!room->actor_graph_owner || target>=room->object_count)
            return RECVX_ROOM_REQUIRED;
        work->item_box_pending=1;work->item_box_index=i;
        return RECVX_ROOM_OK;
    }
    /* Authored interactions win. Dynamic loot has no ATR or script bit. */
    float drop[3];
    if(!(game_flags&9u) && recvx_room_axe_drop(room,drop,0)) {
        const float dx=drop[0]-entity->position[0],dz=drop[2]-entity->position[2];
        if(dx*dx+dz*dz<=36.0f && fabsf(drop[1]-entity->position[1])<3.0f &&
           -dx*sn-dz*cs>=-1.0f) {
            *item_id=RECVX_AXE_TYPE;
            *callback_flags=callback|0x10u;
            *state_flags&=~4u;
            return RECVX_ROOM_OK;
        }
    }
    if(!(work->status&0x20u) && (work->status&0x20000u) && !descent_blocked) {
        if(!room->actor_graph_owner)return RECVX_ROOM_REQUIRED;
        work->stair_pending=1;work->stair_index=UINT32_MAX;
    }
    *callback_flags = callback;
    *interaction_index = selected_index;
    if(assist)moving_pickup(actor,work,entity,probe,room,frame,0,sn,cs,
        state_flags,callback_flags,interaction_index,item_id);
    return RECVX_ROOM_OK;
}

int recvx_player_item_interaction(RecvxRoomActorState *actor,
    RecvxPlayerActionWork *work, const RecvxRoomEntityState *entity,
    const RecvxPlayerCollisionProbe *probe, const RecvxRoomRuntimeView *room,
    uint32_t pad_press, uint32_t *state_flags, uint32_t *callback_flags,
    uint32_t *interaction_index, uint16_t *item_id)
{
    return player_interaction(actor,work,entity,probe,room,pad_press,0,
        state_flags,callback_flags,interaction_index,item_id,NULL,NULL,NULL);
}

int recvx_player_pickup_action(RecvxRoomActorState *actor,
    RecvxPlayerActionWork *work, uint32_t *state_flags, uint32_t *callback_flags)
{
    if (!actor || !work || !state_flags || !callback_flags ||
        actor->mode[2] != 19u) return RECVX_ROOM_BAD_ARGUMENT;
    RecvxRoomActorState staged = *actor;
    RecvxPlayerActionWork extra = *work;
    uint32_t state = *state_flags | 4u, callback = *callback_flags;
    if (staged.mode[3] == 0u) {
        if (!staged.motion_bank || staged.motion_bank->slot_count > RECVX_ROOM_MOTION_SLOTS ||
            staged.motion_bank->slot_count <= 45u ||
            !staged.motion_bank->slots[45].data ||
            staged.motion_bank->slots[45].frame_count < 6u)
            return RECVX_ROOM_REQUIRED;
        extra.flags |= 0x10000u; extra.status |= 0x10000u;
        extra.expansion_flags = (extra.expansion_flags & ~4u) | 0x1e0u;
        staged.flags2 |= 1u; staged.motion_number = 45u;
        staged.interpolation_rate = 49152; staged.interpolation_count = 4;
        staged.motion_add = 65536; staged.frame = 0;
        extra.radius_padding = 0; staged.mode[3] = 1;
    }
    if (staged.mode[3] == 1u) {
        if (!staged.motion_bank || staged.motion_bank->slot_count > RECVX_ROOM_MOTION_SLOTS ||
            staged.motion_number >= RECVX_ROOM_MOTION_SLOTS ||
            staged.motion_number >= staged.motion_bank->slot_count ||
            !staged.motion_bank->slots[staged.motion_number].data || staged.frame < 0 ||
            staged.motion_bank->slots[staged.motion_number].frame_count < 6u)
            return RECVX_ROOM_REQUIRED;
        if (staged.frame / 65536 >=
            (int32_t)staged.motion_bank->slots[staged.motion_number].frame_count - 6)
            extra.flags &= ~8u;
        if (extra.flags & 0x400000u) {
            extra.flags &= ~0x10000u; extra.status &= ~0x10000u;
            staged.motion_add = 0; state &= ~4u; callback |= 0x10u;
        }
    }
    *actor = staged; *work = extra;
    *state_flags = state; *callback_flags = callback;
    return RECVX_ROOM_OK;
}

static int backward_entry(RecvxRoomActorState *actor, RecvxPlayerActionWork *work,
    char *error, size_t error_size)
{
    static const unsigned short backward[2][3]={{16,18,19},{17,18,19}};
    const unsigned target=backward[work->weapon_type][work->damage_level];
    const RecvxRoomMotionBank *bank=actor->motion_bank;
    if(!bank || target>=bank->slot_count || !bank->slots[target].data)
        return fail(error,error_size,"backward target motion required",RECVX_ROOM_REQUIRED);
    if(actor->mode[3]==0) {
        actor->flags2&=~1u;work->flags&=~0x40C0000u;work->expansion_flags|=4u;
        if(work->flags&0x2000000u) {
            if(actor->motion_number>=bank->slot_count || !bank->slots[actor->motion_number].data)
                return fail(error,error_size,"backward source motion required",RECVX_ROOM_REQUIRED);
            if(recvx_player_frame_remap(bank->slots[actor->motion_number].frame_count,
                bank->slots[target].frame_count,actor->frame,&actor->frame))return RECVX_ROOM_BAD_ARGUMENT;
        } else actor->frame=1638400;
        work->flags&=~0x800000u;actor->interpolation_rate=49152;
        actor->interpolation_count=8;actor->motion_add=65536;
        actor->counters[0]=0;work->radius_padding=-1.0f;actor->mode[3]=1;
    }
    actor->motion_number=target;
    return RECVX_ROOM_OK;
}

static int near_backward_entry(RecvxRoomActorState *actor, RecvxPlayerActionWork *work,
    char *error, size_t error_size)
{
    static const unsigned short run[2][3]={{4,7,8},{6,7,8}};
    const unsigned target=work->weapon_type ? 54u : 52u;
    const unsigned remap=run[work->weapon_type][work->damage_level];
    const RecvxRoomMotionBank *bank=actor->motion_bank;
    if(!bank || target>=bank->slot_count || !bank->slots[target].data)
        return fail(error,error_size,"near backward motion required",RECVX_ROOM_REQUIRED);
    if(actor->mode[3]==0) {
        if(actor->motion_number>=bank->slot_count || remap>=bank->slot_count ||
            !bank->slots[actor->motion_number].data || !bank->slots[remap].data)
            return fail(error,error_size,"near backward remap motion required",RECVX_ROOM_REQUIRED);
        if(recvx_player_frame_remap(bank->slots[actor->motion_number].frame_count,
            bank->slots[remap].frame_count,actor->frame,&actor->frame))return RECVX_ROOM_BAD_ARGUMENT;
        work->flags&=~0xc0000u;actor->flags2&=~1u;work->expansion_flags|=4u;
        actor->motion_number=target;actor->interpolation_rate=49152;actor->interpolation_count=8;
        actor->motion_add=65536;actor->counters[0]=0;work->radius_padding=-1.0f;actor->mode[3]=1;
    }
    return RECVX_ROOM_OK;
}

int recvx_player_basic_action(const RecvxPlayerResource *resource,
    RecvxRoomActorState *actor, RecvxPlayerActionWork *work,
    uint32_t game_flags, const float position[3], int32_t angle_y,
    float output[3], char *error, size_t error_size)
{
    static const unsigned short motions[2][3][3]={
        {{42,39,0},{43,40,2},{44,41,3}},{{42,39,1},{43,40,2},{44,41,3}}};
    static const unsigned tracks[3]={0,1,2};
    if(!resource || !actor || !work || !position || !output ||
        work->weapon_type>1 || work->damage_level>2 || work->player_id>3)
        return fail(error,error_size,"invalid basic action input",RECVX_ROOM_BAD_ARGUMENT);
    for(unsigned i=0;i<3;++i)
        if(!isfinite(position[i]) || !isfinite(work->stop_position[i]) || !isfinite(work->stop_delta[i]))
            return fail(error,error_size,"nonfinite basic action position",RECVX_ROOM_BAD_ARGUMENT);
    if(actor->mode[2]>=9 && actor->mode[2]<=11) {
        if(actor->mode[3]>1 || (work->status&0x100000u))
            return fail(error,error_size,"backward substate/water effect required",RECVX_ROOM_REQUIRED);
        RecvxRoomActorState staged=*actor; RecvxPlayerActionWork extra=*work;
        int result=backward_entry(&staged,&extra,error,error_size);
        if(result)return result;
        if(staged.frame<0)return RECVX_ROOM_BAD_ARGUMENT;
        float speed,pos[3];
        result=recvx_player_trans_z(resource,6u+extra.damage_level,
            (unsigned)(staged.frame/65536)+1u,&speed,error,error_size);
        if(result)return result;
        extra.speed=-speed;
        /* bhAddSpeed(plp,32768): reverse heading, not direct key displacement. */
        const int32_t opposite=(int32_t)((uint32_t)angle_y+32768u);
        if(recvx_player_speed_position(position,opposite,0,extra.speed,pos))return RECVX_ROOM_BAD_ARGUMENT;
        *actor=staged;*work=extra;memcpy(output,pos,sizeof(pos));return RECVX_ROOM_OK;
    }
    if(actor->mode[2]>5 || actor->mode[3]>1)
        return fail(error,error_size,"basic action branch requires service",RECVX_ROOM_REQUIRED);
    RecvxRoomActorState staged=*actor;RecvxPlayerActionWork extra=*work;
    float pos[3];memcpy(pos,position,sizeof(pos));
    const unsigned damage=(game_flags&0x1000000u) ? 0 : extra.damage_level;
    const unsigned action=staged.mode[2]==0 ? 0 : staged.mode[2]<3 ? 1 : 2;
    if(staged.mode[3]==0) {
        staged.flags2&=~1u;extra.expansion_flags|=4u;
        staged.motion_number=motions[extra.weapon_type][damage][action];
        staged.interpolation_rate=42598;staged.interpolation_count=action==0 ? 5 : 8;
        if (action==2 && (extra.flags&0x800000u)) {
            const unsigned target=motions[extra.weapon_type][damage][2];
            const RecvxRoomMotionBank *bank=actor->motion_bank;
            if(!bank || actor->motion_number>=bank->slot_count || target>=bank->slot_count ||
                !bank->slots[actor->motion_number].data || !bank->slots[target].data)
                return fail(error,error_size,"walk release motion unavailable",RECVX_ROOM_REQUIRED);
            if(recvx_player_frame_remap(bank->slots[actor->motion_number].frame_count,
                bank->slots[target].frame_count,actor->frame,&staged.frame))
                return fail(error,error_size,"walk release frame remap invalid",RECVX_ROOM_BAD_ARGUMENT);
        } else staged.frame=action==2 ? 327680 : 0;
        extra.radius_padding=action==2 ? 2.0f : 0;
        if(action==0) {
            extra.flags&=~((extra.status&0x8000u)?0x2801000u:0x2811000u);
            staged.motion_add=65536;staged.counters[3]=0;
            extra.stop_delta[0]=0.3f*(extra.stop_position[0]-pos[0]);
            extra.stop_delta[2]=0.3f*(extra.stop_position[2]-pos[2]);
        } else if(action==1) extra.flags&=~0x28C0000u;
        else {extra.flags&=~0x8C0000u;staged.motion_add=65536;}
        staged.mode[3]=1;
    }
    if(action==0) {
        if(staged.interpolation_count==0) extra.flags&=~0xC0000u;
        else if(staged.interpolation_count>2) {
            pos[0]+=extra.stop_delta[0];pos[2]+=extra.stop_delta[2];
        }
        if(staged.counters[3]==INT32_MAX) return RECVX_ROOM_BAD_ARGUMENT;
        ++staged.counters[3];
        if(staged.counters[3]>300 && extra.damage_level==0 &&
            (extra.player_id!=1 || extra.weapon_number!=1)) {
            extra.flags|=0x10000u;staged.mode[2]=13;staged.mode[3]=0;
        }
    } else if(action==2) {
        staged.motion_number=motions[extra.weapon_type][damage][2];extra.flags|=0x2000000u;
        if(staged.frame<0) return RECVX_ROOM_BAD_ARGUMENT;
        int result=recvx_player_trans_z(resource,tracks[damage],(unsigned)(staged.frame/65536)+1,
            &extra.speed,error,error_size);
        if(result) return result;
        if(extra.status&0x100000u) extra.speed*=0.8f;
        if(game_flags&0x1000000u) {
            if(extra.damage_level==1) extra.speed*=0.8f;
            else if(extra.damage_level==2) extra.speed*=0.6f;
        }
        if(recvx_player_speed_position(pos,angle_y,0,extra.speed,pos)) return RECVX_ROOM_BAD_ARGUMENT;
    }
    for(unsigned i=0;i<3;++i) if(!isfinite(pos[i])) return RECVX_ROOM_BAD_ARGUMENT;
    *actor=staged;*work=extra;memcpy(output,pos,sizeof(pos));return RECVX_ROOM_OK;
}

static int player_injury_frame(RecvxRoomActorState *actor, unsigned old_slot,
    unsigned new_slot, char *error, size_t error_size)
{
    const RecvxRoomMotionBank *bank=actor->motion_bank;
    if(!bank || old_slot>=bank->slot_count || new_slot>=bank->slot_count ||
        !bank->slots[old_slot].data || !bank->slots[new_slot].data)
        return fail(error,error_size,"injury motion bank unavailable",RECVX_ROOM_REQUIRED);
    if(recvx_player_frame_remap(bank->slots[old_slot].frame_count,
        bank->slots[new_slot].frame_count,actor->frame,&actor->frame))
        return fail(error,error_size,"injury frame remap invalid",RECVX_ROOM_BAD_ARGUMENT);
    return RECVX_ROOM_OK;
}

#include "player_injury.inc"

static int player_injury_motion_published(RecvxRoomActorState *actor,
    RecvxPlayerActionWork *work, int32_t hp, unsigned action, int *changed,
    char *error, size_t error_size)
{
    if(!actor || !work || !changed || action>6u || work->weapon_type>1u || work->damage_level>2u)
        return fail(error,error_size,"invalid injury motion input",RECVX_ROOM_BAD_ARGUMENT);
    return source_bhCheckPlayerKegaMotion(actor,work,hp,(int)work->weapon_type,
        (int)work->damage_level,(int)action,changed,error,error_size);
}

int recvx_player_injury_motion(RecvxRoomActorState *actor, RecvxPlayerActionWork *work,
    int32_t hp, unsigned action, int *changed, char *error, size_t error_size)
{
    if(!actor || !work || !changed)
        return fail(error,error_size,"invalid injury motion input",RECVX_ROOM_BAD_ARGUMENT);
    RecvxRoomActorState staged=*actor;RecvxPlayerActionWork extra=*work;
    int source_changed;
    const int result=player_injury_motion_published(&staged,&extra,hp,action,
        &source_changed,error,error_size);
    if(result)return result;
    *actor=staged;*work=extra;*changed=source_changed;return RECVX_ROOM_OK;
}

static int basic_input_step(const RecvxPlayerResource *resource,
    RecvxRoomActorState *actor, RecvxPlayerActionWork *work, int32_t hp,
    uint32_t game_flags, uint32_t pad_on, uint32_t pad_old,
    int32_t pad_dx, int32_t pad_ax, uint32_t *system_flags,
    int32_t *angle_y, const float position[3], float output[3],
    char *error, size_t error_size, RecvxRoomActorState *footstep_action,
    const RecvxRoomRuntimeView *backward_room, const float backward_probe[3], int *source_prefix)
{
    if(source_prefix)*source_prefix=0;
    if(footstep_action)memset(footstep_action,0,sizeof(*footstep_action));
    if(!resource || !actor || !work || !system_flags || !angle_y || !position || !output)
        return fail(error,error_size,"invalid player input transaction",RECVX_ROOM_BAD_ARGUMENT);
    if(work->weapon_type>1 || work->damage_level>2 || work->player_id>3 ||
        pad_dx < -128 || pad_dx > 127 || pad_ax < -128 || pad_ax > 127)
        return fail(error,error_size,"invalid player input state",RECVX_ROOM_BAD_ARGUMENT);
    for(unsigned axis=0;axis<3;++axis)
        if(!isfinite(position[axis]) || !isfinite(work->stop_position[axis]) ||
            !isfinite(work->stop_delta[axis]))
            return fail(error,error_size,"nonfinite player input position",RECVX_ROOM_BAD_ARGUMENT);
    if(work->status&0x80u)
        return fail(error,error_size,"push action owner required",RECVX_ROOM_REQUIRED);
    const int timed_turn=(work->flags&0x4100000u)==0x4100000u;
    if((work->flags&0x4100000u) && (!timed_turn || actor->mode[2]!=6u ||
        actor->mode[3]!=1u || work->turn_ticks<1 || work->turn_ticks>7))
        return fail(error,error_size,"player timed turn owner required",RECVX_ROOM_REQUIRED);
    RecvxRoomActorState staged=*actor;RecvxPlayerActionWork extra=*work;
    RecvxPlayerPadState pad={extra.flags,extra.status,*system_flags,
        staged.mode[1],staged.mode[2],staged.mode[3]};
    if((pad_on&0x10u) && (extra.flags&0x20000u) && !(extra.flags&0x4000000u) &&
        !(extra.status&0x10400u))
        return fail(error,error_size,"attack transition service required",RECVX_ROOM_REQUIRED);
    if(!(extra.flags&0x10000u) && recvx_player_pad_state(&pad,pad_on,pad_old))
        return RECVX_ROOM_BAD_ARGUMENT;
    /* bhCPM2_act_sta clears directional pad_on on interruption; the adapter
     * borrows its snapshot, so preserve the resulting next-entry reset here. */
    if(actor->mode[2]==13 && pad.mode2!=13)pad.mode3=0;
    if(pad.mode1!=0)
        return fail(error,error_size,"attack action service required",RECVX_ROOM_REQUIRED);
    if(pad.mode2==13) {
        /* bhCPM2_act_sta: entry clip 9, followed by looping clip 10. */
        const RecvxRoomMotionBank *bank=staged.motion_bank;
        if(!bank || bank->slot_count<=10 || !bank->slots[9].data || !bank->slots[10].data ||
            !bank->slots[9].frame_count || !bank->slots[10].frame_count)
            return fail(error,error_size,"idle motion bank unavailable",RECVX_ROOM_REQUIRED);
        if(staged.mode[3]>2 || staged.frame<0)
            return fail(error,error_size,"idle cursor invalid",RECVX_ROOM_BAD_ARGUMENT);
        if(staged.mode[3]==0) {
            extra.flags|=0xD0000u;staged.flags2&=~1u;extra.expansion_flags|=4u;
            staged.motion_number=9;staged.interpolation_rate=49152;
            staged.interpolation_count=8;staged.motion_add=65536;staged.frame=0;
            extra.radius_padding=0;staged.mode[3]=1;
        }
        if(staged.mode[3]==1 &&
            (unsigned)(staged.frame/65536)>=bank->slots[9].frame_count-1u) {
            staged.motion_number=10;staged.interpolation_rate=49152;
            staged.interpolation_count=4;staged.motion_add=65536;staged.frame=0;
            staged.mode[3]=2;
        }
        /* Source short-circuits the injury callback when input interrupts idle. */
        if(pad_on&0x1Fu)extra.flags&=~0x10000u;
        else {
            int changed;
            if(source_prefix)*source_prefix=1;
            int result=player_injury_motion_published(&staged,&extra,hp,6,&changed,error,error_size);
            if(result) {
                *actor=staged;*work=extra;*system_flags=pad.system_flags;
                memcpy(output,position,3*sizeof(float));return result;
            }
            if(changed)extra.flags&=~0x10000u;
        }
        *actor=staged;*work=extra;*system_flags=pad.system_flags;
        memcpy(output,position,3*sizeof(float));return RECVX_ROOM_OK;
    }
    if(pad.mode2==6 && pad.mode3>1) {
        /* bhCPM2_act_run default performs only the injury callback. */
        staged.mode[1]=pad.mode1;staged.mode[2]=pad.mode2;staged.mode[3]=pad.mode3;
        staged.motion_mode=0;extra.flags=pad.flags;extra.status=pad.status_flags;
        int changed;
        if(source_prefix)*source_prefix=1;
        const int result=player_injury_motion_published(&staged,&extra,hp,3,&changed,error,error_size);
        if(result) {
            *actor=staged;*work=extra;*system_flags=pad.system_flags;
            memcpy(output,position,3*sizeof(float));return result;
        }
        *actor=staged;*work=extra;*system_flags=pad.system_flags;
        memcpy(output,position,3*sizeof(float));return RECVX_ROOM_OK;
    }
    if (!timed_turn && actor->mode[2]==6 && actor->mode[3]==1 &&
        (!(pad_on&1u) || !(pad_on&0x400u))) {
        /* bhCPM2_act_run returns before turning, displacement and injury
         * dispatch. Keep the run pose until next tick's walk/stand entry. */
        const unsigned damage=(game_flags&0x1000000u)?0u:extra.damage_level;
        if(damage>2u || actor->frame<0)
            return fail(error,error_size,"run release cursor invalid",RECVX_ROOM_BAD_ARGUMENT);
        int result=recvx_player_trans_z(resource,3u+damage,
            (unsigned)(actor->frame/65536)+1u,&extra.speed,error,error_size);
        if(result)return result;
        if(extra.status&0x100000u)extra.speed*=0.8f;
        if(game_flags&0x1000000u) {
            if(extra.damage_level==1u)extra.speed*=0.8f;
            else if(extra.damage_level==2u)extra.speed*=0.6f;
        }
        extra.flags=(extra.flags|0x2000000u)&~0x10000u;
        staged.motion_mode=0;
        staged.mode[2]=(pad_on&1u)?3:0;
        staged.mode[3]=0;
        if(pad_on&1u)extra.flags|=0x800000u;
        *actor=staged;*work=extra;
        memcpy(output,position,3*sizeof(float));
        return RECVX_ROOM_OK;
    }
    staged.mode[1]=pad.mode1;staged.mode[2]=pad.mode2;staged.mode[3]=pad.mode3;
    /* bhCPM0_action resets mtn_md before dispatching basic actions. */
    staged.motion_mode=0;
    extra.flags=pad.flags;extra.status=pad.status_flags;
    int32_t angle=*angle_y;float rate;
    const int running=staged.mode[2]==6;
    const int backward=staged.mode[2]>=9 && staged.mode[2]<=11;
    const int near_backward=staged.mode[2]==12u;
    const int quick_entry=(backward || near_backward) && ((pad_on&~pad_old)&0x400u);
    int result=recvx_player_basic_turn((running || near_backward) ? 3 : staged.mode[2],angle,extra.damage_level,game_flags,
        extra.status,pad_on,pad_dx,pad_ax,&angle,&rate,&staged.motion_add);
    if(result) {
        if (error && error_size) {
            snprintf(error, error_size,
                "unsupported basic direction: mode2=%u running=%u pad=0x%08x result=%d",
                (unsigned)staged.mode[2], (unsigned)running, pad_on, result);
        }
        return result==1 ? RECVX_ROOM_REQUIRED : RECVX_ROOM_BAD_ARGUMENT;
    }
    if (running && !timed_turn && (pad_on&1u) && (pad_on&0x400u)) {
        /* bhCPM2_act_run uses 4.5 rather than the walk handler's 4.0. */
        int64_t run_angle = *angle_y;
        const int delta = (int)(182.04445f * (4.5f * rate));
        if (pad_on & 8u) run_angle -= delta;
        if (pad_on & 4u) run_angle += delta;
        if (run_angle < INT32_MIN || run_angle > INT32_MAX)
            return fail(error,error_size,"run turn overflow",RECVX_ROOM_BAD_ARGUMENT);
        angle = (int32_t)run_angle;
    }
    float pos[3];
    memcpy(pos,position,sizeof(pos));
    if(quick_entry) {
        if(staged.mode[3]>1u || (extra.status&0x100000u))
            return fail(error,error_size,"quick turn substate/deep-water effect required",RECVX_ROOM_REQUIRED);
        result=near_backward ? near_backward_entry(&staged,&extra,error,error_size) :
            backward_entry(&staged,&extra,error,error_size);
        if(result)return result;
        static const unsigned short run_motion[2][3]={{4,7,8},{6,7,8}};
        const unsigned target=run_motion[extra.weapon_type][extra.damage_level];
        const RecvxRoomMotionBank *bank=staged.motion_bank;
        if(target>=bank->slot_count || !bank->slots[target].data)
            return fail(error,error_size,"quick turn run motion required",RECVX_ROOM_REQUIRED);
        if(recvx_player_frame_remap(bank->slots[staged.motion_number].frame_count,
            bank->slots[target].frame_count,staged.frame,&staged.frame))return RECVX_ROOM_BAD_ARGUMENT;
        extra.flags|=0x4110000u;extra.expansion_flags|=4u;
        extra.turn_target_y=(int32_t)((uint32_t)angle+32768u);extra.turn_ticks=8;
        extra.radius_padding=3;extra.status|=0x200u;
        staged.mode[2]=6;staged.mode[3]=1;staged.motion_number=target;
        staged.interpolation_rate=42598;staged.interpolation_count=16;staged.motion_add=65536;
        /* act_bk2's floor-effect branch breaks out of case1 into its
         * original backward displacement/injury tail instead of returning. */
        if(near_backward && (staged.flags2&8u)) {
            int changed;
            if(recvx_player_speed_position(position,angle,32768,extra.speed,pos))
                return RECVX_ROOM_BAD_ARGUMENT;
            if(source_prefix)*source_prefix=1;
            result=player_injury_motion_published(&staged,&extra,hp,5,&changed,error,error_size);
            if(result) {
                *actor=staged;*work=extra;*system_flags=pad.system_flags;*angle_y=angle;
                memcpy(output,pos,sizeof(pos));return result;
            }
        }
        *actor=staged;*work=extra;*system_flags=pad.system_flags;*angle_y=angle;
        memcpy(output,pos,sizeof(pos));return RECVX_ROOM_OK;
    }
    if(backward && !quick_entry && extra.damage_level==0) {
        result=backward_entry(&staged,&extra,error,error_size);
        if(result)return result;
        int found;
        result=backward_near_enemy(backward_room,backward_probe,angle,&found,error,error_size);
        if(result)return result;
        if(found) {
            staged.mode[2]=12;staged.mode[3]=0;
            *actor=staged;*work=extra;*system_flags=pad.system_flags;*angle_y=angle;
            memcpy(output,position,3*sizeof(float));return RECVX_ROOM_OK;
        }
    }
    if(near_backward) {
        if(staged.mode[3]>1u || (extra.status&0x100000u))
            return fail(error,error_size,"near backward substate/water effect required",RECVX_ROOM_REQUIRED);
        result=near_backward_entry(&staged,&extra,error,error_size);
        if(result)return result;
        int found=0;
        if(pad_on&2u) {
            result=backward_near_enemy(backward_room,backward_probe,angle,&found,error,error_size);
            if(result)return result;
        }
        if(!(pad_on&2u) || !found) {
            if(pad_on&2u)extra.flags|=0x800000u;
            staged.mode[2]=(pad_on&2u) ? 9 : 0;staged.mode[3]=0;
            /* These source breaks leave the switch before its default
             * displacement/injury tail. Resume normal entry next tick. */
            *actor=staged;*work=extra;*system_flags=pad.system_flags;*angle_y=angle;
            memcpy(output,position,3*sizeof(float));return RECVX_ROOM_OK;
        }
        else {
            if(staged.frame<0)return RECVX_ROOM_BAD_ARGUMENT;
            result=recvx_player_trans_z(resource,10u,(unsigned)(staged.frame/65536)+1u,
                &extra.speed,error,error_size);
            if(result)return result;
            extra.speed=-extra.speed;
            int64_t turned=angle;
            const int delta=(int)(182.04445f*(4.0f*rate));
            if(pad_on&8u)turned-=delta;
            if(pad_on&4u)turned+=delta;
            if(turned<INT32_MIN || turned>INT32_MAX)return RECVX_ROOM_BAD_ARGUMENT;
            angle=(int32_t)turned;
            if(footstep_action)*footstep_action=staged;
        }
        if(recvx_player_speed_position(position,angle,32768,extra.speed,pos))return RECVX_ROOM_BAD_ARGUMENT;
    }
    if (!running && !near_backward) {
        result=recvx_player_basic_action(resource,&staged,&extra,game_flags,position,angle,pos,error,error_size);
        if(result) return result;
        if(footstep_action)*footstep_action=staged;
        if(staged.mode[2]>=3 && staged.mode[2]<=5 && (pad_on&0x400u)) {
            extra.flags|=0x10000u;
            staged.mode[2]=6;staged.mode[3]=0;
            *actor=staged;*work=extra;*system_flags=pad.system_flags;*angle_y=angle;
            memcpy(output,pos,sizeof(pos));return RECVX_ROOM_OK;
        }
    }
    if (running) {
        if(timed_turn) {
            float sine,cosine;
            if(recvx_player_sincos((int32_t)((uint32_t)extra.turn_target_y+16384u),&sine,&cosine))
                return RECVX_ROOM_BAD_ARGUMENT;
            extra.flags|=0x2000000u;extra.speed=0;
            pos[0]-=0.2f*sine;pos[2]-=0.2f*cosine;
            extra.stop_position[0]=pos[0];extra.stop_position[2]=pos[2];
            if(footstep_action)*footstep_action=staged;
        } else {
        /* bhCPM2_act_run uses the fourth PlMtnAct entry and the fourth
         * trans-Z family (PlyTrsZ[3][dmlvl]). Do not evaluate the walk
         * handler or its trajectory before this independent source action. */
        const unsigned damage = (game_flags & 0x1000000u) ? 0u : extra.damage_level;
        const unsigned weapon = extra.weapon_type;
        static const unsigned short run_motion[2][3] = {
            {4u, 7u, 8u}, {6u, 7u, 8u}
        };
        if (weapon > 1u || damage > 2u)
            return fail(error, error_size, "run motion selector invalid", RECVX_ROOM_BAD_ARGUMENT);
        const unsigned next_motion = run_motion[weapon][damage];
        /* bhCPM2_act_run enters through mode3, even when the retained clip
         * already matches. Clip identity cannot replace the action state. */
        if (staged.mode[3] == 0) {
            if (!staged.motion_bank || next_motion >= staged.motion_bank->slot_count ||
                !staged.motion_bank->slots[next_motion].data)
                return fail(error, error_size, "run motion bank unavailable", RECVX_ROOM_REQUIRED);
            extra.flags &= ~0xC0000u;
            staged.flags2 &= ~1u;
            if (actor->motion_number >= staged.motion_bank->slot_count ||
                !staged.motion_bank->slots[actor->motion_number].data)
                return fail(error, error_size, "run source motion unavailable", RECVX_ROOM_REQUIRED);
            if (recvx_player_frame_remap(
                    staged.motion_bank->slots[actor->motion_number].frame_count,
                    staged.motion_bank->slots[next_motion].frame_count,
                    actor->frame, &staged.frame))
                return fail(error, error_size, "run frame remap invalid", RECVX_ROOM_BAD_ARGUMENT);
            staged.motion_number = next_motion;
            staged.interpolation_rate = 42598;
            staged.interpolation_count = 4;
            staged.motion_add = 65536;
            extra.radius_padding = 3.0f;
            extra.expansion_flags |= 4u;
            extra.flags |= 0x2000000u;
            staged.mode[3] = 1;
        } else {
            extra.flags |= 0x2000000u;
        }
        float run_speed;
        /* Sample the remapped run cursor as bhCPM2_act_run does. */
        unsigned sample = (unsigned)(staged.frame / 65536) + 1u;
        result = recvx_player_trans_z(resource, 3u + damage, sample,
            &run_speed, error, error_size);
        if (result) return result;
        if (extra.status & 0x100000u) run_speed *= 0.8f;
        if (game_flags & 0x1000000u) {
            if (extra.damage_level == 1u) run_speed *= 0.8f;
            else if (extra.damage_level == 2u) run_speed *= 0.6f;
        }
        /* Source case0 falls through to the same case1 release checks.
         * Publish entry Hokan, but skip turning, displacement and injury. */
        if(!(pad_on&1u) || !(pad_on&0x400u)) {
            extra.speed=run_speed;extra.flags&=~0x10000u;
            staged.mode[2]=(pad_on&1u)?3:0;staged.mode[3]=0;
            if(pad_on&1u)extra.flags|=0x800000u;
            *actor=staged;*work=extra;*system_flags=pad.system_flags;
            memcpy(output,position,3*sizeof(float));return RECVX_ROOM_OK;
        }
        if (recvx_player_speed_position(position, angle, 0, run_speed, pos))
            return fail(error, error_size, "run displacement invalid", RECVX_ROOM_BAD_ARGUMENT);
        extra.speed = run_speed;
        if(footstep_action)*footstep_action=staged;
        }
    }
    /* Stand can request idle mode13; injury callback still receives stand action0. */
    const unsigned action=pad.mode2==0 ? 0 : pad.mode2<3 ? 1 : running ? 3 : backward ? 4 : near_backward ? 5 : 2;
    int changed;
    if(source_prefix)*source_prefix=1;
    result=player_injury_motion_published(&staged,&extra,hp,action,&changed,error,error_size);
    if(result) {
        *actor=staged;*work=extra;*system_flags=pad.system_flags;*angle_y=angle;
        memcpy(output,pos,sizeof(pos));return result;
    }
    *actor=staged;*work=extra;*system_flags=pad.system_flags;*angle_y=angle;
    memcpy(output,pos,sizeof(pos));return RECVX_ROOM_OK;
}

int recvx_player_basic_input_step(const RecvxPlayerResource *resource,
    RecvxRoomActorState *actor, RecvxPlayerActionWork *work, int32_t hp,
    uint32_t game_flags, uint32_t pad_on, uint32_t pad_old,
    int32_t pad_dx, int32_t pad_ax, uint32_t *system_flags,
    int32_t *angle_y, const float position[3], float output[3],
    char *error, size_t error_size)
{
    if(!actor || !work || !system_flags || !angle_y || !position || !output)
        return fail(error,error_size,"invalid player input transaction",RECVX_ROOM_BAD_ARGUMENT);
    RecvxRoomActorState staged=*actor;RecvxPlayerActionWork extra=*work;
    uint32_t system=*system_flags;int32_t angle=*angle_y;float pos[3];
    const int result=basic_input_step(resource,&staged,&extra,hp,game_flags,pad_on,pad_old,
        pad_dx,pad_ax,&system,&angle,position,pos,error,error_size,NULL,NULL,NULL,NULL);
    if(result)return result;
    *actor=staged;*work=extra;*system_flags=system;*angle_y=angle;
    memcpy(output,pos,sizeof(pos));return RECVX_ROOM_OK;
}

int recvx_player_lighter_pose(unsigned player_id, const float body_anchor[16],
    const float arm_base[16], const float root[16], RecvxRoomObjectPose *pose,
    RecvxRoomObjectWork *work, uint32_t count, float target[3],
    char *error, size_t error_size)
{
    if (player_id > 3u || !body_anchor || !arm_base || !root || !pose || !work ||
        !target || count <= 9u || count > 256u) return RECVX_ROOM_BAD_ARGUMENT;
    RecvxRoomObjectPose staged_pose[256];
    RecvxRoomObjectWork staged_work[256];
    memcpy(staged_pose, pose, count * sizeof(*pose));
    memcpy(staged_work, work, count * sizeof(*work));
    const float local[3]={player_id==0 ? 1.8f : 2.4f,-3.0f,player_id==0 ? -3.0f : -3.5f};
    float staged_target[3];
    for (unsigned axis=0;axis<3;++axis) {
        staged_target[axis]=body_anchor[axis]*local[0]+body_anchor[4+axis]*local[1]+
            body_anchor[8+axis]*local[2]+body_anchor[12+axis];
        if (!isfinite(staged_target[axis])) return RECVX_ROOM_BAD_MODEL;
    }
    if (recvx_player_arm_ik(arm_base,staged_target,staged_pose[7].position,
        staged_pose[8].position[0],staged_pose[9].position[0],35498,
        staged_pose[7].angles,&staged_pose[8].angles[1]))
        return fail(error,error_size,"lighter arm IK required",RECVX_ROOM_REQUIRED);
    staged_pose[9].angles[1]=-910;
    const int result=recvx_room_calc_tree(staged_pose,count,staged_work,root,error,error_size);
    if (result) return result;
    memcpy(pose,staged_pose,count*sizeof(*pose));
    memcpy(work,staged_work,count*sizeof(*work));
    memcpy(target,staged_target,sizeof(staged_target));
    return RECVX_ROOM_OK;
}

typedef struct PlayerCylinderContext {
    RecvxRoomActorState *actor;
    RecvxPlayerActionWork *action;
    RecvxRoomEntityState *entity;
    const RecvxPlayerBasicFrameInput *input;
} PlayerCylinderContext;

static int player_cylinder_effect(void *context,const RecvxRoomCollisionRecord *wall,
    const float candidate[3],uint32_t *flags)
{
    PlayerCylinderContext *c=context;
    if(!c || !c->input || !c->input->state_flags)return RECVX_ROOM_REQUIRED;
    c->action->flags=*flags;
    const int result=recvx_room_actor_graph_cylinder_effect(
        (RecvxRoomRuntimeView *)c->input->interaction_room,wall,candidate,c->actor,c->action,
        c->entity,c->input->state_flags,c->input->effects);
    *flags=c->action->flags;
    return result;
}

/* Keep action poses authoritative. The temporary lower-body mix affects
 * this model's matrices only. Pose sampling and leg anchoring on the next
 * tick must not feed the walking offset back into the firing animation. */
static int player_shoulder_tree(const RecvxShoulderCommand *cmd,const RecvxRoomActorState *actor,int moving_aim,
    const RecvxRoomObjectPose *pose,RecvxRoomObjectWork *nodes,const float root[16],
    char *error,size_t error_size)
{
    RecvxRoomObjectPose mixed[RECVX_PLAYER_BODY_JOINTS];
    memcpy(mixed,pose,sizeof(mixed));
    if (moving_aim) {
        const RecvxRoomMotionBank *bank=actor->motion_bank;
        if (!bank || cmd->walk_clip>=bank->slot_count || cmd->walk_clip>=RECVX_ROOM_MOTION_SLOTS)
            return fail(error,error_size,"shoulder walk bank required",RECVX_ROOM_REQUIRED);
        RecvxRoomObjectPose walk[RECVX_PLAYER_BODY_JOINTS];
        memcpy(walk,pose,sizeof(walk));
        int result=recvx_room_apply_motion(&bank->slots[cmd->walk_clip],cmd->walk_frame,
            walk,RECVX_PLAYER_BODY_JOINTS,nodes,error,error_size);
        if (result) return result;
        for (unsigned node=14u;node<RECVX_PLAYER_BODY_JOINTS;++node) {
            if (nodes[node].flags&6u) continue;
            for (unsigned axis=0;axis<3u;++axis) {
                const int32_t angle=pose[node].angles[axis];
                const unsigned bits=((unsigned)walk[node].angles[axis]-(unsigned)angle)&65535u;
                const int delta=bits>=32768u ? (int)bits-65536 : (int)bits;
                const int turn=(int)roundf((float)delta*cmd->walk_weight)+
                    ((node==14u || node==18u) && axis==1u ? cmd->leg_yaw : 0);
                mixed[node].angles[axis]=(int32_t)((unsigned)angle+(unsigned)turn);
            }
        }
    }
    const int sampled=recvx_room_calc_tree(mixed,RECVX_PLAYER_BODY_JOINTS,nodes,root,error,error_size);
    if (sampled || !cmd->bend || ((nodes[2].flags|nodes[3].flags)&1u)) return sampled;
    /* A twisted gun pose need not have local X parallel to the player's
     * right. Hinge around the same world axis at both spine joints, then
     * let bhCalcTree rebuild the arms, head and attachments from the chest. */
    const float length=sqrtf(root[0]*root[0]+root[1]*root[1]+root[2]*root[2]);
    if (!isfinite(length) || length<0.00001f)
        return fail(error,error_size,"shoulder model axis invalid",RECVX_ROOM_BAD_MODEL);
    const float x=root[0]/length,y=root[1]/length,z=root[2]/length;
    const float half=(float)cmd->bend*0.00004793689962f;
    const float sn=sinf(half),cs=cosf(half),d=1.0f-cs;
    float rotation[16]={
        cs+d*x*x,d*x*y+sn*z,d*x*z-sn*y,0,
        d*x*y-sn*z,cs+d*y*y,d*y*z+sn*x,0,
        d*x*z+sn*y,d*y*z-sn*x,cs+d*z*z,0,
        0,0,0,1};
    for (unsigned joint=2u;joint<=3u;++joint) {
        const float *pivot=nodes[joint].matrix+12;
        for (unsigned k=0;k<3u;++k)
            rotation[12u+k]=pivot[k]-(rotation[k]*pivot[0]+
                rotation[4u+k]*pivot[1]+rotation[8u+k]*pivot[2]);
        for (unsigned j=joint;j<=3u;++j)
            recvx_player_matrix_multiply(rotation,nodes[j].matrix,nodes[j].matrix);
        nodes[joint].flags|=1u;
    }
    const int bent=recvx_room_calc_tree(mixed,RECVX_PLAYER_BODY_JOINTS,nodes,root,error,error_size);
    nodes[2].flags&=~1u;
    nodes[3].flags&=~1u;
    return bent;
}

static int motion_collision_floor_step(RecvxPlayerResource *resource,
    RecvxRoomActorState *actor, RecvxPlayerActionWork *work,
    RecvxRoomEntityState *entity, RecvxPlayerCollisionProbe *probe, int32_t *push_count,
    const RecvxRoomCollisionRecord *walls, size_t wall_count,
    const RecvxRoomCollisionRecord *dynamic_walls, size_t dynamic_count,
    float room_height, const float *ground, size_t ground_count,
    const float previous[3], float radius, float height, const RecvxRoomCollisionView *floor_records,
    const RecvxRoomCollisionView *dynamic_floor_records, RecvxPlayerFloorState *floor_state,
    const RecvxPlayerBasicFrameInput *interaction, char *error, size_t error_size)
{
    if(!resource || !actor || !work || !entity || !probe || !push_count || !previous ||
        !resource->model_count) return RECVX_ROOM_BAD_ARGUMENT;
    RecvxPlayerModel *body=&resource->models[0];const uint32_t count=body->model.object_count;
    if(!count || count>256 || !body->pose || !body->work) return RECVX_ROOM_BAD_MODEL;
    RecvxRoomObjectPose pose[256];RecvxRoomObjectWork nodes[256];
    memcpy(pose,body->pose,count*sizeof(*pose));memcpy(nodes,body->work,count*sizeof(*nodes));
    RecvxRoomActorState staged=*actor;RecvxPlayerActionWork extra=*work;
    RecvxRoomEntityState object=*entity;RecvxPlayerCollisionProbe front=*probe;
    int loop;
    int result=recvx_room_set_motion(&staged,staged.motion_add,staged.motion_mode,pose,count,nodes,&loop,error,error_size);
    if(result)return result;
    if(!staged.motion_bank || staged.motion_number>=staged.motion_bank->slot_count ||
        !staged.motion_bank->slots[staged.motion_number].frame_count) {
        if(error && error_size)snprintf(error,error_size,
            "player motion metadata required: motion=%u bank=%s slots=%u",
            staged.motion_number,staged.motion_bank?"bound":"missing",
            staged.motion_bank?staged.motion_bank->slot_count:0u);
        return RECVX_ROOM_REQUIRED;
    }
    if(staged.frame/65536 >= (int32_t)staged.motion_bank->slots[staged.motion_number].frame_count-1)
        extra.flags|=0x400000u;
    else extra.flags&=~0x400000u;
    const int knife_swing=extra.weapon_number==2u && staged.mode[2]==69u;
    const int moving_aim=interaction && interaction->shoulder.walk_weight>0.0f &&
        staged.mode[1]==1u && (staged.mode[2]==65u || knife_swing) && count==RECVX_PLAYER_BODY_JOINTS;
    /* Do not plant a gun pose against a translated overlay foot on the first
     * shot, release, or hotkey switch. Resume on the next source leg pair.
     * The independent XYZ lock still requires its original owner. */
    if ((!moving_aim && !resource->shoulder_walk_pose) || (extra.flags&0x8000000u)) {
        result=player_sampled_leg_fix(extra.flags,pose,count,body->work,&object,error,error_size);
        if(result)return result;
    }
    /* Slow strafe is a displacement request, before the same WallEx,
     * dynamic box, floor and model owners as recoil. Never bypass a lock. */
    if (interaction && interaction->shoulder.aim && staged.mode[0]==1u &&
        staged.mode[1]==1u && ((staged.mode[2]>=65u && staged.mode[2]<=67u) || knife_swing) &&
        (extra.flags&0x10u) && !(extra.flags&0x2c000000u) &&
        !(extra.status&0x01020080u) &&
        (interaction->shoulder.step_x!=0.0f || interaction->shoulder.step_z!=0.0f)) {
        object.position[0]+=interaction->shoulder.step_x;
        object.position[2]+=interaction->shoulder.step_z;
        extra.flags|=0x200000u;
    }
    /* bhControlPlayer applies the recoil written by the attack after the
     * foot anchor and before collision. Preserve the remaining speed. */
    if ((extra.flags & 0x20000000u) && extra.speed > 0.0f) {
        extra.flags |= 0x200000u;
        if (recvx_player_speed_position(object.position,object.angles[1],32768,extra.speed,object.position))
            return fail(error,error_size,"player recoil position invalid",RECVX_ROOM_BAD_ARGUMENT);
        extra.speed *= 0.5f;
        if (extra.speed < 0.1f) {
            extra.flags &= ~0x20000000u;
            extra.speed = 0.0f;
        }
    }
    RecvxPlayerCollisionState collision={extra.flags,extra.status,*push_count,staged.floor};
    PlayerCylinderContext cylinder={&staged,&extra,&object,interaction};
    if(interaction && interaction->interaction_room) {
        collision.cylinder_effect=player_cylinder_effect;collision.effect_context=&cylinder;
    }
    front.radius_target=extra.radius_padding;front.mode0=staged.mode[0];
    memcpy(front.stop_position,extra.stop_position,sizeof(front.stop_position));
    int source_boxes=0;
    for(size_t i=0;i<dynamic_count;++i)if(dynamic_walls[i].attributes&0x10000u)source_boxes=1;
    /* Landing/climb state0x20000 owns source Dansa limits even without a
     * movable box in this room. Preserve that owner through ordinary frames. */
    if((source_boxes || (extra.status&0x20000u)) && interaction && interaction->interaction_room) {
        int32_t pushing=*push_count;uint32_t state=*interaction->state_flags;
        result=recvx_room_actor_graph_push((RecvxRoomRuntimeView*)interaction->interaction_room,
            &staged,&extra,&object,&front,&pushing,previous,resource,interaction,&state,0,error,error_size);
        *interaction->state_flags=state;
        collision.flags=extra.flags;collision.status=extra.status;collision.push_count=pushing;
        /* This is original WallEx work on the live owner. Keep the accepted
         * collision prefix if a later floor/model/device service refuses. */
        *actor=staged;*work=extra;*entity=object;*probe=front;*push_count=pushing;
    } else result=recvx_player_collision_pair(walls,wall_count,dynamic_walls,dynamic_count,
        room_height,ground,ground_count,&collision,&front,previous,object.position,
        object.angles[1],radius,height,object.position,error,error_size);
    if(result) {
        if(error && error_size && !error[0])snprintf(error,error_size,
            "player collision pair rejected: result=%d walls=%zu dynamic=%zu flags=0x%08x status=0x%08x",
            result,wall_count,dynamic_count,collision.flags,collision.status);
        return result;
    }
    extra.flags=collision.flags;extra.status=collision.status;
    memcpy(extra.stop_position,front.stop_position,sizeof(extra.stop_position));
    if (extra.flags & 0x200000u) {
        extra.camera_target_x = extra.stop_position[0];
        extra.camera_target_z = extra.stop_position[2];
        extra.camera_target_valid = 1;
    }
    RecvxPlayerFloorState floor_result={0};
    if(floor_state) {
        if(!floor_records || !dynamic_floor_records)return RECVX_ROOM_BAD_ARGUMENT;
        floor_result=*floor_state;floor_result.flags=extra.flags;floor_result.status=extra.status;
        floor_result.flags2=staged.flags2;
        result=recvx_player_floor_control(floor_records,dynamic_floor_records,staged.floor,
            object.position,object.angles[1],radius,front.forward_position[0],front.forward_position[2],
            front.radius_current,&floor_result);
        if(result)return result;
        extra.status=floor_result.status;staged.flags2=floor_result.flags2;
    }
    if (interaction && interaction->interaction_room && !interaction->mode_owns_examine) {
        result = player_interaction(&staged, &extra, &object, &front,
            interaction->interaction_room, interaction->pad_press, interaction->game_flags,
            interaction->state_flags,
            interaction->callback_flags, interaction->interaction_index, interaction->interaction_item_id,
            interaction->interaction_message, interaction->interaction_pad, interaction);
        if (result) return fail(error,error_size,"item interaction owner required",result);
    }
    object.flags=extra.flags;object.status_flags=extra.status;
    if(interaction && interaction->interaction_room) {
        result=recvx_room_actor_graph_player_basic_pose_boundary(
            (RecvxRoomRuntimeView*)interaction->interaction_room,resource,&object,&staged,pose,count,0,error,error_size);
        /* Source Head is not atomic. Preserve sampled pose, scalar and EXP/RNG
         * prefix before a later model/node/consumer failure. */
        memcpy(body->pose,pose,count*sizeof(*pose));
        *actor=staged;*work=extra;*entity=object;*probe=front;*push_count=collision.push_count;
        if(floor_state)*floor_state=floor_result;
        if(result)return result;
    }
    result=recvx_room_entity_matrix(&object,NULL,0,error,error_size);
    if(result)return result;
    if (interaction && interaction->shoulder.steer && staged.mode[1]==1u &&
        count==RECVX_PLAYER_BODY_JOINTS && (interaction->shoulder.bend || moving_aim))
        result=player_shoulder_tree(&interaction->shoulder,&staged,moving_aim,pose,nodes,object.matrix,error,error_size);
    else result=recvx_room_calc_tree(pose,count,nodes,object.matrix,error,error_size);
    if(result)return result;
    if (extra.weapon_number == 1u) {
        if (count <= 9u) return RECVX_ROOM_BAD_MODEL;
        float target[3];
        /* bhControlPlayer's IK reads the previously published anchors, while
         * pose/work above contain the newly sampled motion tree. */
        float body_anchor[16], arm_base[16];
        memcpy(body_anchor,body->work[4].matrix,sizeof(body_anchor));
        memcpy(arm_base,body->work[6].matrix,sizeof(arm_base));
        result=recvx_player_lighter_pose(extra.player_id,body_anchor,arm_base,
            object.matrix,pose,nodes,count,target,error,error_size);
        if(result)return result;
    }
    memcpy(body->pose,pose,count*sizeof(*pose));memcpy(body->work,nodes,count*sizeof(*nodes));
    resource->shoulder_walk_pose=(uint8_t)moving_aim;
    /* The enclosing basic frame still owns knife contact/audio after model.
     * Its common retirement/ground publication must follow that consumer. */
    *actor=staged;*work=extra;*entity=object;*probe=front;*push_count=collision.push_count;
    if(floor_state)*floor_state=floor_result;
    return RECVX_ROOM_OK;
}

int recvx_player_motion_collision_step(RecvxPlayerResource *resource,
    RecvxRoomActorState *actor, RecvxPlayerActionWork *work,
    RecvxRoomEntityState *entity, RecvxPlayerCollisionProbe *probe, int32_t *push_count,
    const RecvxRoomCollisionRecord *walls, size_t wall_count,
    const RecvxRoomCollisionRecord *dynamic_walls, size_t dynamic_count,
    float room_height, const float *ground, size_t ground_count,
    const float previous[3], float radius, float height, char *error, size_t error_size)
{
    return motion_collision_floor_step(resource,actor,work,entity,probe,push_count,walls,wall_count,
        dynamic_walls,dynamic_count,room_height,ground,ground_count,previous,radius,height,
        NULL,NULL,NULL,NULL,error,error_size);
}

/* Call-local receipt of action/injury/damage/firearm source work before later stages.
 * WAITING retains the old tick so the same cadence can be retried. */
typedef struct PlayerActionPrefix {
    int valid;
    int source_basic;
    int collision_valid;int32_t push_count;RecvxPlayerCollisionProbe collision;
    RecvxRoomActorState actor;
    RecvxPlayerActionWork work;
    RecvxRoomEntityState entity;
    uint32_t system;
} PlayerActionPrefix;

/* Production basic actions execute the coherent original C bodies on the
 * existing room BH_PWORK. The standalone projection API above remains a
 * bounded CPU-only adapter; it has no effect/audio owner. */
static int player_basic_source_step(RecvxPlayerResource *resource,
    RecvxRoomActorState *actor,RecvxPlayerActionWork *work,RecvxRoomEntityState *entity,
    RecvxPlayerCollisionProbe *probe,int32_t *push_count,const float previous[3],
    RecvxPlayerBasicFrameInput *input,uint32_t *system,int *used,
    char *error,size_t error_size)
{
    *used=0;
    if(!input->interaction_room)return RECVX_ROOM_OK;
    RecvxPlayerPadState pad={work->flags,work->status,*system,
        actor->mode[1],actor->mode[2],actor->mode[3]};
    if(!(work->flags&0x10000u) && recvx_player_pad_state(&pad,input->pad_on,input->pad_old))
        return RECVX_ROOM_BAD_ARGUMENT;
    if(actor->mode[2]==13u && pad.mode2!=13u)pad.mode3=0;
    if(pad.mode1!=0u || !(pad.mode2<=6u ||
        (pad.mode2>=9u && pad.mode2<=13u)))return RECVX_ROOM_OK;
    *used=1;
    actor->mode[1]=pad.mode1;actor->mode[2]=pad.mode2;actor->mode[3]=pad.mode3;
    actor->motion_mode=0;
    work->flags=pad.flags;work->status=pad.status_flags;*system=pad.system_flags;
    return recvx_room_actor_graph_player_basic_action((RecvxRoomRuntimeView*)input->interaction_room,
        actor,work,entity,probe,push_count,previous,resource,input,system,error,error_size);
}

static int player_basic_frame(RecvxPlayerResource *resource, RecvxRoomActorState *actor,
    RecvxPlayerActionWork *work, RecvxRoomEntityState *entity,
    RecvxPlayerCollisionProbe *probe, int32_t *push_count, uint32_t *system_flags,
    const RecvxPlayerBasicFrameInput *input, char *error, size_t error_size,
    PlayerActionPrefix *prefix)
{
    if(!resource || !resource->model_count || !actor || !work || !entity || !probe || !push_count || !system_flags || !input)
        return RECVX_ROOM_BAD_ARGUMENT;
    if (work->camera_target_valid > 1u || (work->camera_target_valid &&
        (!isfinite(work->camera_target_x) || !isfinite(work->camera_target_z))))
        return fail(error,error_size,"invalid EXP camera target",RECVX_ROOM_BAD_ARGUMENT);
    RecvxRoomActorState staged=*actor;RecvxPlayerActionWork extra=*work;
    RecvxRoomEntityState object=*entity;RecvxPlayerCollisionProbe front=*probe;
    uint32_t system=*system_flags;int32_t pushing=*push_count;
    float previous[3];memcpy(previous,object.position,sizeof(previous));
    if (!extra.camera_target_valid) {
        extra.camera_target_x = previous[0];
        extra.camera_target_z = previous[2];
        extra.camera_target_valid = 1;
    }
    memcpy(staged.previous_position,previous,sizeof(previous));
    memcpy(staged.previous_angles,object.angles,sizeof(object.angles));
    if (input->shoulder.steer) object.angles[1]=input->shoulder.yaw;
    memcpy(front.previous_probe,front.probe,sizeof(front.probe));
    /* Capture the executed action before run transition and injury remapping. */
    RecvxRoomActorState footstep_action;
    memset(&footstep_action, 0, sizeof(footstep_action));
    uint32_t pickup_state = input->state_flags ? *input->state_flags : 0;
    uint32_t pickup_callback = input->callback_flags ? *input->callback_flags : 0;
    uint32_t interaction_index = input->interaction_index ? *input->interaction_index : 0;
    uint16_t interaction_item_id = input->interaction_item_id ? *input->interaction_item_id : 0;
    RecvxPlayerBasicFrameInput interaction = *input;
    RecvxMessageRuntime staged_message={0};
    RecvxMessageModalInput staged_pad={0};
    if (input->interaction_message) {
        staged_message=*input->interaction_message;interaction.interaction_message=&staged_message;
    }
    if (input->interaction_pad) {
        staged_pad=*input->interaction_pad;interaction.interaction_pad=&staged_pad;
    }
    if (input->interaction_room) {
        if (!input->state_flags || !input->callback_flags || !input->interaction_index || !input->interaction_item_id)
            return fail(error,error_size,"item interaction state owners required",RECVX_ROOM_REQUIRED);
        interaction.state_flags = &pickup_state; interaction.callback_flags = &pickup_callback;
        interaction.interaction_index = &interaction_index; interaction.interaction_item_id = &interaction_item_id;
    }
    const int damage=staged.mode[0]==2u;
    const int push_active=!damage && staged.mode[1]==0u && (staged.mode[2]==18u || staged.mode[2]==22u);
    const int pickup = !damage && staged.mode[1] == 0u && staged.mode[2] == 19u;
    const int attack_active=!damage && !push_active && extra.weapon_number>=2u && extra.weapon_number<23u &&
        ((staged.mode[1]==1u && (extra.flags&0x10000u)) ||
        ((input->pad_on&0x10u) && (extra.flags&0x20000u) && !(extra.flags&0x4000000u) && !(extra.status&0x10400u)));
    const int knife_active=attack_active && extra.weapon_number==2u;
    if(!input->pickup_assist || input->mode_owns_examine || damage || push_active || pickup ||
       attack_active || (input->pad_press&0x200u))extra.pickup_generation=0;
    RecvxPlayerKnifeWork prepared_knife={0};uint32_t prepared_game=input->game_flags;
    RecvxPlayerPouchState prepared_pouch={0};
    int result;int injury_prefix=0;int source_basic=0;
    if(damage) {
        prepared_pouch=input->pouch?*input->pouch:prepared_pouch;
        prepared_game=input->game_flags;
        result=recvx_room_actor_graph_player_damage((RecvxRoomRuntimeView *)input->interaction_room,
            &staged,&extra,&object,&system,&prepared_game,resource,input,error,error_size);
        /* Damage can accept a voice then fail in a later pose/collision stage.
         * Preserve its source checkpoint through the common action receipt. */
        prefix->valid=1;prefix->actor=staged;prefix->work=extra;
        prefix->entity=object;prefix->system=system;
        prefix->entity.flags=extra.flags;prefix->entity.status_flags=extra.status;
        if(input->mutable_game_flags)*input->mutable_game_flags=prepared_game;
        /* The original controller writes flags/head/motion before requesting
         * voice or transZ. A failed service must retain that source prefix. */
        if(result) {
            *actor=staged;*work=extra;*entity=object;*system_flags=system;
            if(input->mutable_game_flags)*input->mutable_game_flags=prepared_game;
            return result;
        }
    } else if(push_active) {
        result=recvx_room_actor_graph_push((RecvxRoomRuntimeView*)input->interaction_room,
            &staged,&extra,&object,&front,&pushing,previous,resource,input,&system,1,error,error_size);
        prefix->valid=1;prefix->actor=staged;prefix->work=extra;
        prefix->entity=object;prefix->system=system;
    } else if (pickup) {
        if (!input->state_flags || !input->callback_flags)
            return fail(error,error_size,"pickup SYS state/callback owner required",RECVX_ROOM_REQUIRED);
        pickup_state = *input->state_flags; pickup_callback = *input->callback_flags;
        /* bhCPM0_action resets mtn_md before dispatching act_cro. */
        staged.motion_mode = 0;
        result = recvx_player_pickup_action(&staged, &extra, &pickup_state, &pickup_callback);
        if (result) return fail(error,error_size,"pickup action resource required",result);
    } else if(attack_active) {
        if(!input->knife || !input->mutable_game_flags || !input->interaction_room || !input->pouch)
            return fail(error,error_size,"weapon action state/game/room owners required",RECVX_ROOM_REQUIRED);
        prepared_knife=*input->knife;
        prepared_pouch=*input->pouch;
        result=recvx_room_actor_graph_player_firearm((RecvxRoomRuntimeView *)input->interaction_room,
            &staged,&extra,&prepared_knife,&system,&prepared_game,input->pad_on,input->pad_press,
            input->pad_dx,input->pad_ax,input->weapon_inventory,input->weapon_head_workspace,&prepared_pouch,&object.angles[1],
            error,error_size,resource,&interaction);
        /* The original attack caller may submit sound or write gameplay
         * before a later service/pose/collision refusal. Preserve this source
         * checkpoint, just like injury, instead of importing the old cadence. */
        prefix->valid=1;prefix->actor=staged;prefix->work=extra;
        prefix->entity=object;prefix->system=system;
        prefix->entity.flags=extra.flags;prefix->entity.status_flags=extra.status;
        *input->knife=prepared_knife;*input->mutable_game_flags=prepared_game;
        *input->pouch=prepared_pouch;
    } else {
        result=player_basic_source_step(resource,&staged,&extra,&object,&front,&pushing,
            previous,&interaction,&system,&source_basic,error,error_size);
        if(!result && !source_basic)result=basic_input_step(resource,&staged,&extra,input->hp,input->game_flags,
            input->pad_on,input->pad_old,input->pad_dx,input->pad_ax,&system,&object.angles[1],
            previous,object.position,error,error_size,&footstep_action,input->interaction_room,front.probe,&injury_prefix);
    }
    if(injury_prefix || source_basic) {
        prefix->valid=1;prefix->actor=staged;prefix->work=extra;
        prefix->entity=object;prefix->system=system;
        prefix->entity.flags=extra.flags;prefix->entity.status_flags=extra.status;
        if(source_basic) {
            prefix->source_basic=1;
            prefix->collision_valid=1;prefix->push_count=pushing;prefix->collision=front;
        }
    }
    if(result) {
        if(error && error_size && !error[0])snprintf(error,error_size,"player input action rejected: result=%d",result);
        if(attack_active) {
            *actor=staged;*work=extra;*entity=object;*system_flags=system;
            *input->knife=prepared_knife;*input->mutable_game_flags=prepared_game;
        }
        return result;
    }
    /* Controllers may consume directional Pad (act_wre/act_sta). Keep the
     * same accepted snapshot through modal processing and next bhSetPad's
     * pad_old capture; do not restore the pre-action input at frame commit. */
    /* Camera directions, temporary reload and run levels are local to the
     * player action. Keep the actual Pad for events, menus and saves. */
    const uint32_t local_buttons=input->shoulder.steer ? 0x57fu :
        (input->scope_look?0x6fu:0u) | ((input->pad_on^staged_pad.on)&0x510u);
    staged_pad.on=(interaction.pad_on&~local_buttons)|(staged_pad.on&local_buttons);
    /* Both views may name SYS st_flg. Carry the pad reset into the staged
     * interaction owner before it applies its own source state changes. */
    if (!pickup && input->state_flags == system_flags)
        pickup_state = system;
    const int quick_start=(extra.flags&0x4100000u)==0x4100000u && extra.turn_ticks==8;
    /* Source act_bak/ene_bak emits before the enclosing timed yaw update. */
    const int32_t action_angle=object.angles[1];
    int quick_end=0;
    if(!source_basic && (extra.flags&0x100000u)) {
        /* bhControlPlayer also consumes yrct for weapon target locking.
         * Only flg0x4000000 distinguishes the quick-turn footstep owner. */
        if(extra.turn_ticks<1 || extra.turn_ticks>8)
            return fail(error,error_size,"timed turn cursor invalid",RECVX_ROOM_REQUIRED);
        const uint32_t bits=((uint32_t)extra.turn_target_y-(uint32_t)object.angles[1])&65535u;
        const int32_t delta=bits>=32768u ? (int32_t)bits-65536 : (int32_t)bits;
        object.angles[1]=(int32_t)((uint32_t)object.angles[1]+(uint32_t)(delta/extra.turn_ticks));
        if(--extra.turn_ticks==0) {
            quick_end=(extra.flags&0x4000000u)!=0;
            object.angles[1]=extra.turn_target_y;extra.flags&=~0x4100000u;extra.status&=~0x800u;
            extra.stop_position[0]=object.position[0];extra.stop_position[2]=object.position[2];
        }
    }
    unsigned footstep_type=0, footstep_floor=0;
    int footstep_pending=0;
    int footstep_effect_pending=0;
    unsigned footstep_effect=0;
    float footstep_effect_position[3]={0};
    int32_t footstep_effect_angle=0;
    if (!source_basic && (quick_start || quick_end || (input->footstep && (footstep_action.mode[2]==3u || footstep_action.mode[2]==6u ||
        (footstep_action.mode[2]>=9u && footstep_action.mode[2]<=12u)) && footstep_action.mode[3]==1u))) {
        const int run=footstep_action.mode[2]==6u;
        const int frame=footstep_action.frame/65536;
        const unsigned right_frame=run ? 18u : footstep_action.mode[2]==12u ? 30u : 28u;
        const unsigned cadence_node=frame==(run?8:10) ? 17u : frame==(int)right_frame ? 21u : 0u;
        if(quick_end && cadence_node)
            return fail(error,error_size,"quick turn overlapping footstep batch required",RECVX_ROOM_REQUIRED);
        const unsigned node=(quick_start || quick_end) ? 17u : cadence_node;
        if(node) {
            if(!input->footstep)
                return fail(error,error_size,"quick turn footstep owner required",RECVX_ROOM_REQUIRED);
            if(extra.player_id!=0u || (extra.status&0x100000u))
                return fail(error,error_size,"footstep variant required",RECVX_ROOM_REQUIRED);
            if(!input->floor_records || resource->models[0].model.object_count<=node ||
                !resource->models[0].work)return RECVX_ROOM_BAD_ARGUMENT;
            int floor_sound;
            const float *foot=resource->models[0].work[node].matrix+12;
            result=recvx_player_floor_sound(input->floor_records->records[2],
                input->floor_records->counts[2],input->dynamic_floor_records ?
                input->dynamic_floor_records->records[2] : NULL,input->dynamic_floor_records ?
                input->dynamic_floor_records->counts[2] : 0,extra.status,staged.floor,
                foot[0],foot[2],&floor_sound);
            if(result)return result;
            footstep_type=(unsigned)(run || quick_start || quick_end);footstep_floor=(unsigned)floor_sound;footstep_pending=1;
            /* Sound uses node17 at both quick-turn boundaries, but the
             * enclosing bhControlPlayer emits the ending floor effect at21.
             * Consume the same pre-motion floor owner as the source action;
             * the later collision/floor refresh belongs to the next tick. */
            if(staged.flags2&8u) {
                const unsigned effect_node=quick_end ? 21u : node;
                if(!input->floor_state || !input->footstep_effect)
                    return fail(error,error_size,"footstep floor effect owner required",RECVX_ROOM_REQUIRED);
                if(resource->models[0].model.object_count<=effect_node ||
                   input->floor_state->foot_effect<0 || input->floor_state->foot_effect>255)
                    return fail(error,error_size,"footstep floor effect node/type malformed",RECVX_ROOM_BAD_ARGUMENT);
                footstep_effect_pending=1;
                footstep_effect=(unsigned)input->floor_state->foot_effect;
                memcpy(footstep_effect_position,resource->models[0].work[effect_node].matrix+12,
                    sizeof(footstep_effect_position));
                footstep_effect_angle=quick_start ? action_angle : object.angles[1];
            }
            extra.status|=0x200u;
        }
    }
    if (attack_active && input->shoulder.foot && (staged.mode[2]==65u || (knife_active && staged.mode[2]==69u))) {
        const unsigned node=input->shoulder.foot;
        if (!input->footstep || !input->floor_records || !resource->models[0].work ||
            node>=resource->models[0].model.object_count)
            return fail(error,error_size,"shoulder footstep owner required",RECVX_ROOM_REQUIRED);
        const float *foot=resource->models[0].work[node].matrix+12;
        int sound=0;
        result=recvx_player_floor_sound(input->floor_records->records[2],
            input->floor_records->counts[2],input->dynamic_floor_records ?
            input->dynamic_floor_records->records[2] : NULL,input->dynamic_floor_records ?
            input->dynamic_floor_records->counts[2] : 0,extra.status,staged.floor,foot[0],foot[2],&sound);
        if (result) return result;
        footstep_floor=(unsigned)sound;
        footstep_pending=1;
        extra.status|=0x200u;
    }
    /* Inspect the action actually executed, including retained locked-pad modes.
     * bhCPM2_act_wlk requests push before the enclosing post-action counter reset. */
    if(!source_basic && staged.mode[2]>=3 && staged.mode[2]<=5 && pushing>5 && !(extra.status&0x80u)) {
        result=recvx_room_actor_graph_push((RecvxRoomRuntimeView*)input->interaction_room,
            &staged,&extra,&object,&front,&pushing,previous,resource,input,&system,1,error,error_size);
        prefix->valid=1;prefix->actor=staged;prefix->work=extra;
        prefix->entity=object;prefix->system=system;
        if(result)return result;
    }
    if(staged.mode[2]!=3) pushing=0;
    RecvxPlayerResource prepared_resource=*resource;
    RecvxRoomObjectWork prepared_nodes[256];
    RecvxRoomObjectPose prepared_pose[256];
    if (!resource->models[0].work || !resource->models[0].pose ||
        !resource->models[0].model.object_count || resource->models[0].model.object_count>256u)
        return RECVX_ROOM_BAD_MODEL;
    memcpy(prepared_nodes,resource->models[0].work,
        resource->models[0].model.object_count*sizeof(*prepared_nodes));
    memcpy(prepared_pose,resource->models[0].pose,
        resource->models[0].model.object_count*sizeof(*prepared_pose));
    prepared_resource.models[0].work=prepared_nodes;
    prepared_resource.models[0].pose=prepared_pose;
    RecvxPlayerFloorState prepared_floor={0};
    if(input->floor_state)prepared_floor=*input->floor_state;
    if (input->pouch || extra.weapon_number == 1u) {
        if (!resource->models[0].work || resource->models[0].model.object_count <= 9u ||
            resource->models[0].model.object_count > 256u)
            return RECVX_ROOM_BAD_MODEL;
        memcpy(prepared_nodes, resource->models[0].work,
            resource->models[0].model.object_count * sizeof(*prepared_nodes));
        prepared_resource.models[0].work = prepared_nodes;
    }
    if(input->pouch) {
        if(!resource->model_count || resource->models[0].model.object_count<=11 ||
            resource->models[0].model.object_count>256 || !resource->models[0].work)
            return RECVX_ROOM_BAD_MODEL;
        if(!attack_active)prepared_pouch=*input->pouch;
        const unsigned indices[4]={4,5,7,11};uint32_t flags[4];
        for(unsigned i=0;i<4;++i)flags[i]=prepared_nodes[indices[i]].flags;
        if(input->interaction_room) {
            result=recvx_room_actor_graph_player_pouch((RecvxRoomRuntimeView *)input->interaction_room,
                &staged,&extra,&prepared_resource,interaction.pad_on,input->weapon_head_workspace,
                &prepared_pouch,error,error_size);
            if(result)return result;
        } else {
            result=recvx_player_pouch_inactive(input->weapon_flags,staged.mode[0],staged.mode[1],
                &prepared_pouch,flags);
            if(result)return fail(error,error_size,"PlyPchMain source room owner required",RECVX_ROOM_REQUIRED);
            for(unsigned i=0;i<4;++i)prepared_nodes[indices[i]].flags=flags[i];
        }
        prepared_resource.models[0].work=prepared_nodes;
    }
    /* Retire a previous paired weapon before installing the lighter's masks.
     * For a steady lighter PlyPchMain is inert, matching the source order. */
    if (extra.weapon_number == 1u) {
        prepared_nodes[7].flags |= 2u;
        prepared_nodes[8].flags |= 2u;
        prepared_nodes[9].flags |= 2u;
    }
    /* Footstep delivery belongs to the action tail, before motion/Head.
     * A public WAITING result must not replay accepted Head EXP/RNG writes. */
    if(footstep_pending) {
        if (footstep_effect_pending)
            result=input->footstep_effect(input->footstep_effect_context,
                footstep_type, footstep_floor, footstep_effect,
                footstep_effect_position, footstep_effect_angle);
        else
            result=input->footstep(input->footstep_context,footstep_type,footstep_floor);
        if (result == RECVX_PLAYER_WAITING && (input->shoulder.foot || input->manual_reload))
            return fail(error,error_size,"footstep wait after firearm prefix",RECVX_ROOM_REQUIRED);
        if (result == RECVX_PLAYER_WAITING) {
            fprintf(stderr, "Player footstep delivery waiting: type=%u floor=%u effect=%s "
                "publication=retained retry=next-source-tick\n",
                footstep_type, footstep_floor, footstep_effect_pending ? "combined" : "sound-only");
            return RECVX_PLAYER_WAITING;
        }
        if(result)return fail(error,error_size,"player footstep delivery required",RECVX_ROOM_REQUIRED);

    }
    const int32_t prior_push=pushing;
    result=motion_collision_floor_step(&prepared_resource,&staged,&extra,&object,&front,&pushing,
        input->walls,input->wall_count,input->dynamic_walls,input->dynamic_count,
        input->room_height,input->ground,input->ground_count,previous,input->radius,input->height,input->floor_records,input->dynamic_floor_records,
        input->floor_state ? &prepared_floor : NULL,&interaction,error,error_size);
    /* WallEx can leave the previous count untouched on a miss. Retire
     * stale contact on a stable walk only, never on act_run's 6 -> 3 tick. */
    if(!result && (input->push_walk || (input->shoulder.steer && !input->shoulder.aim)) &&
       actor->mode[2]==3u && staged.mode[2]==3u && prior_push>0 && pushing==prior_push)
        pushing=0;
    const int head_entered=input->interaction_room &&
        recvx_room_actor_graph_player_head_pending(input->interaction_room);
    if(head_entered) {
        memcpy(resource->models[0].pose,prepared_pose,resource->models[0].model.object_count*sizeof(*prepared_pose));
        memcpy(resource->models[0].work,prepared_nodes,resource->models[0].model.object_count*sizeof(*prepared_nodes));
        resource->shoulder_walk_pose=prepared_resource.shoulder_walk_pose;
        if(input->floor_state)*input->floor_state=prepared_floor;
        /* Interaction and pouch preceded Head; keep those accepted views too. */
        if(input->pouch)*input->pouch=prepared_pouch;
        *input->state_flags=pickup_state;*input->callback_flags=pickup_callback;
        *input->interaction_index=interaction_index;*input->interaction_item_id=interaction_item_id;
        if(input->interaction_message)*input->interaction_message=staged_message;
        if(input->interaction_pad)*input->interaction_pad=staged_pad;
    }
    if(head_entered || push_active || pushing>0) {
        prefix->valid=1;prefix->actor=staged;prefix->work=extra;prefix->entity=object;prefix->system=(input->state_flags==system_flags)?pickup_state:system;
        prefix->collision_valid=1;prefix->push_count=pushing;prefix->collision=front;
    }
    if(result) {
        if(error && error_size && !error[0])snprintf(error,error_size,"player motion/collision rejected: result=%d",result);
        return result;
    }
    float knife_tip[3]={0};
    /* player.c::KnfAtrTab and WpnTab[2].ef_yct, sampled after bhCalcModel. */
    static const int knife_contact_after[]={6,4,4,4};
    const int knife_frame=staged.frame/65536;
    if(knife_active && staged.mode[0]==1u && staged.mode[1]==1u &&
        staged.mode[2]==69u && staged.mode[3]==1u &&
        (size_t)extra.player_id<sizeof(knife_contact_after)/sizeof(knife_contact_after[0]) &&
        knife_frame>knife_contact_after[extra.player_id] && knife_frame<13) {
        if(prepared_resource.models[0].model.object_count<=9u)
            return fail(error,error_size,"knife contact hand nodes required",RECVX_ROOM_BAD_MODEL);
        const unsigned body_count=prepared_resource.models[0].model.object_count;
        const float *matrix=prepared_nodes[9].matrix, *grip=prepared_nodes[8].matrix+12;
        float appearance_wrist[16], appearance_grip[16];
        if(prepared_resource.appearance_data) {
            if(recvx_player_appearance_joint(&prepared_resource,prepared_nodes,body_count,9u,appearance_wrist) ||
               recvx_player_appearance_joint(&prepared_resource,prepared_nodes,body_count,8u,appearance_grip))
                return fail(error,error_size,"knife appearance contact joint required",RECVX_ROOM_BAD_MODEL);
            matrix=appearance_wrist;grip=appearance_grip+12;
        }
        const unsigned *bag=input->weapon_inventory;
        const float reach=bag && bag[0] && bag[0]<12u && RECVX_AXE_WORD(bag[bag[0]]) ? 1.45f : 1.0f;
        for(unsigned axis=0;axis<3u;++axis)
            knife_tip[axis]=reach*(2.7f*matrix[axis]-1.8f*matrix[8+axis])+matrix[12+axis];
        result=recvx_room_actor_graph_knife_contact((RecvxRoomRuntimeView *)input->interaction_room,
            &staged,knife_tip,grip,prepared_knife.angle_x,object.angles[1],
            knife_frame==knife_contact_after[extra.player_id]+1,
            input->state_flags==system_flags?pickup_state:system,input,error,error_size);
        /* The original controller may have emitted water, sound or damage
         * before a later rejection. Head already owns the same frame prefix. */
        prefix->actor=staged;
        if(result)return result;
    }
    if(input->interaction_room) {
        result=recvx_room_actor_graph_player_basic_pose_boundary(
            (RecvxRoomRuntimeView*)input->interaction_room,&prepared_resource,&object,&staged,
            prepared_pose,prepared_resource.models[0].model.object_count,1,error,error_size);
        prepared_floor.flags2=staged.flags2;
        if(input->floor_state)*input->floor_state=prepared_floor;
        prefix->valid=1;prefix->actor=staged;prefix->work=extra;prefix->entity=object;
        prefix->system=(input->state_flags==system_flags)?pickup_state:system;
        prefix->collision_valid=1;prefix->push_count=pushing;prefix->collision=front;
        if(result)return result;
    }
    memcpy(resource->models[0].pose,prepared_pose,
        resource->models[0].model.object_count*sizeof(*prepared_pose));
    memcpy(resource->models[0].work,prepared_nodes,
        resource->models[0].model.object_count*sizeof(*prepared_nodes));
    resource->shoulder_walk_pose=prepared_resource.shoulder_walk_pose;
    if(input->floor_state)*input->floor_state=prepared_floor;
    if(input->pouch) {
        *input->pouch=prepared_pouch;
    }
    *actor=staged;*work=extra;*entity=object;*probe=front;*push_count=pushing;*system_flags=system;
    if(damage && input->mutable_game_flags)*input->mutable_game_flags=prepared_game;
    if (attack_active) {
        *input->knife=prepared_knife;*input->mutable_game_flags=prepared_game;
    }
    if (pickup || input->interaction_room) {
        *input->state_flags = pickup_state;
        *input->callback_flags = pickup_callback;
    }
    if (input->interaction_room) {
        *input->interaction_index = interaction_index;
        *input->interaction_item_id = interaction_item_id;
        if(input->interaction_message)*input->interaction_message=staged_message;
        if(input->interaction_pad)*input->interaction_pad=staged_pad;
    }
    return RECVX_ROOM_OK;
}

int recvx_player_basic_frame(RecvxPlayerResource *resource, RecvxRoomActorState *actor,
    RecvxPlayerActionWork *work, RecvxRoomEntityState *entity,
    RecvxPlayerCollisionProbe *probe, int32_t *push_count, uint32_t *system_flags,
    const RecvxPlayerBasicFrameInput *input, char *error, size_t error_size)
{
    PlayerActionPrefix prefix={0};
    if(input && input->action_prefix_published)*input->action_prefix_published=0;
    const int result=player_basic_frame(resource,actor,work,entity,probe,push_count,
        system_flags,input,error,error_size,&prefix);
    if(prefix.source_basic)
        recvx_room_actor_graph_player_basic_frame_result((RecvxRoomRuntimeView*)input->interaction_room,
            result==RECVX_ROOM_OK);
    if(result!=RECVX_ROOM_OK && result!=RECVX_PLAYER_WAITING && prefix.valid) {
        *actor=prefix.actor;*work=prefix.work;*entity=prefix.entity;*system_flags=prefix.system;
        if(prefix.collision_valid) {*probe=prefix.collision;*push_count=prefix.push_count;}
        if(input->action_prefix_published)*input->action_prefix_published=1;
    }
    return result;
}

int recvx_player_room_change_state(RecvxRoomActorState *actor,
    RecvxPlayerActionWork *work, RecvxRoomEntityState *entity,
    unsigned char *head_workspace, size_t head_size)
{
    if (!actor || !work || !entity || !head_workspace || head_size < 124u ||
        work->weapon_type > 1u || work->damage_level > 2u)
        return RECVX_ROOM_BAD_ARGUMENT;
    for (unsigned axis = 0; axis < 3; ++axis)
        if (!isfinite(entity->position[axis])) return RECVX_ROOM_BAD_ARGUMENT;
    const unsigned motion = 42u + work->damage_level;
    if (!actor->motion_bank || motion >= actor->motion_bank->slot_count ||
        !actor->motion_bank->slots[motion].data) return RECVX_ROOM_REQUIRED;
    RecvxRoomActorState staged = *actor;
    RecvxPlayerActionWork extra = *work;
    RecvxRoomEntityState object = *entity;
    extra.flags = (extra.flags & 0x20119u) | 0x918u;
    extra.status &= 0x78280000u;
    object.flags = extra.flags;
    object.status_flags = extra.status;
    object.model_flags = 0x20u;
    memcpy(extra.stop_position, object.position, sizeof(extra.stop_position));
    extra.camera_target_x = object.position[0];
    extra.camera_target_z = object.position[2];
    extra.camera_target_valid = 1;
    memset(staged.mode, 0, sizeof(staged.mode));
    staged.mode[0] = 1;
    staged.frame = staged.frame_mode = staged.motion_mode = 0;
    staged.motion_number = motion;
    staged.motion_add = 65536;
    staged.motion_type = recvx_player_motion_remap_table();
    staged.interpolation_count = staged.interpolation_rate = 0;
    if (recvx_player_room_change_head(head_workspace, head_size))
        return RECVX_ROOM_BAD_ARGUMENT;
    *actor = staged; *work = extra; *entity = object;
    return RECVX_ROOM_OK;
}

#include "room_player_initial.inc"

int recvx_player_initial_state_published(RecvxRoomActorState *actor, RecvxPlayerActionWork *work,
    RecvxRoomEntityState *entity, const float *ground, size_t ground_count,
    int32_t hp, unsigned player_id, unsigned weapon, unsigned char *head_workspace,
    size_t head_size, uint32_t *attack_flags, RecvxPlayerInitialFloor floor,
    void *floor_context, char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!actor || !work || !entity || !ground || ground_count < 31u ||
        !head_workspace || head_size < 124u || !attack_flags || !floor || player_id > 3u || weapon > 29u)
        return fail(error, error_size, "player initialization owner invalid", RECVX_ROOM_BAD_ARGUMENT);
    /* Only represented fields enter this source subset. Resource pointers,
     * dimensions, shadow and character attachment are outside these slices. */
    source_initial_player_flags(actor, work, entity, weapon);
    source_initial_player_link_offset(entity);
    source_initial_player_mode(actor);
    source_initial_player_parent(entity);
    source_initial_player_frame(actor);
    source_initial_player_attack(attack_flags);
    source_initial_player_scale(actor);
    source_initial_player_weapon(work, weapon);
    source_initial_player_clips(actor);
    work->player_id = (uint8_t)player_id;
    work->weapon_number = (uint8_t)weapon;
    source_initial_player_head(head_workspace);
    /* Native action flags are independent of the source EXP1 head word. */
    work->expansion_flags = 1u;
    source_initial_player_floor_flag(work, entity);
    /* Source floor call and py-only snap on the caller's authoritative work.
     * A refusal retains flags/head/attack and any accepted floor prefix. */
    const int floor_result = floor(floor_context, actor, entity, ground, ground_count,
        error, error_size);
    if (floor_result) return floor_result;
    source_initial_player_damage(work, hp);
    int result = source_initial_player_motion(actor, work);
    if (result) return result;
    if (!actor->motion_bank || actor->motion_number >= actor->motion_bank->slot_count ||
        !actor->motion_bank->slots[actor->motion_number].data)
        return fail(error, error_size, "player initialization stand motion required", RECVX_ROOM_REQUIRED);
    /* Preserve the existing native placement bridge; the full source placement
     * and bhSetPlayer mode0 scheduling are not claimed by this subset. */
    memcpy(work->stop_position, entity->position, sizeof(work->stop_position));
    work->camera_target_x = entity->position[0]; work->camera_target_z = entity->position[2];
    work->camera_target_valid = 1;
    memset(work->stop_delta, 0, sizeof(work->stop_delta));
    return recvx_room_entity_matrix(entity, NULL, 0, error, error_size);
}

int recvx_player_initial_state(RecvxRoomActorState *actor, RecvxPlayerActionWork *work,
    RecvxRoomEntityState *entity, const float *ground, size_t ground_count,
    int32_t hp, unsigned player_id, unsigned weapon, unsigned char *head_workspace,
    size_t head_size, char *error, size_t error_size)
{
    if (!actor || !work || !entity || !head_workspace || head_size < 124u)
        return RECVX_ROOM_BAD_ARGUMENT;
    RecvxRoomActorState staged = *actor;
    RecvxPlayerActionWork extra = *work;
    RecvxRoomEntityState object = *entity;
    unsigned char head[124];
    uint32_t attack_flags = 0;
    memcpy(head, head_workspace, sizeof(head));
    const int result = recvx_player_initial_state_published(&staged, &extra, &object,
        ground, ground_count, hp, player_id, weapon, head, sizeof(head), &attack_flags,
        recvx_player_initial_floor_isolated, NULL, error, error_size);
    if (result) return result;
    *actor = staged; *work = extra; *entity = object;
    memcpy(head_workspace, head, sizeof(head));
    return RECVX_ROOM_OK;
}

int recvx_player_initial_body(RecvxPlayerResource *resource, RecvxRoomActorState *actor,
    RecvxPlayerActionWork *work, RecvxRoomEntityState *entity,
    const float *ground, size_t ground_count, int32_t hp, unsigned player_id,
    unsigned weapon, unsigned char *head_workspace, size_t head_size,
    char *error, size_t error_size)
{
    if(!resource || !actor || !work || !entity || !head_workspace || head_size<124)
        return RECVX_ROOM_BAD_ARGUMENT;
    if(!resource->model_count || resource->models[0].model.object_count<=11 ||
        !resource->models[0].work)return RECVX_ROOM_BAD_MODEL;
    RecvxRoomActorState staged=*actor;RecvxPlayerActionWork extra=*work;
    RecvxRoomEntityState object=*entity;unsigned char head[124];
    memcpy(head,head_workspace,sizeof(head));
    int result=recvx_player_initial_state(&staged,&extra,&object,ground,ground_count,
        hp,player_id,weapon,head,sizeof(head),error,error_size);
    if(result)return result;
    result=recvx_player_body_step(resource,&staged,staged.motion_add,object.matrix,error,error_size);
    if(result)return result;
    /* Source tail selects alternate Hokan angle order on both arm joints.
     * O_WORK flags are independent of Ninja geometry visibility evalflags. */
    resource->models[0].work[7].flags|=8u;
    resource->models[0].work[11].flags|=8u;
    *actor=staged;*work=extra;*entity=object;
    memcpy(head_workspace,head,sizeof(head));return RECVX_ROOM_OK;
}

int recvx_player_action_workspace_read(const unsigned char *data, size_t size,
    RecvxPlayerActionWork *work, RecvxPlayerCollisionProbe *probe)
{
    if(!data || size<0x7c || !work || !probe)return RECVX_ROOM_BAD_ARGUMENT;
    const uint32_t weapon=word(data),damage=word(data+0x14);
    if(weapon>1 || damage>2)return RECVX_ROOM_REQUIRED;
    RecvxPlayerActionWork staged=*work;RecvxPlayerCollisionProbe front=*probe;
    staged.weapon_type=(uint8_t)weapon;staged.damage_level=(uint8_t)damage;
    memcpy(&front.radius_current,data+0x1c,4);memcpy(&front.radius_target,data+0x20,4);
    memcpy(front.forward_position,data+0x24,12);
    memcpy(front.probe,data+0x30,12);memcpy(front.previous_probe,data+0x3c,12);
    memcpy(staged.stop_position,data+0x48,12);memcpy(staged.stop_delta,data+0x54,12);
    memcpy(&staged.camera_target_x,data+0x60,4);memcpy(&staged.camera_target_z,data+0x68,4);
    staged.camera_target_valid=1;
    if(!isfinite(staged.camera_target_x) || !isfinite(staged.camera_target_z))
        return RECVX_ROOM_BAD_ARGUMENT;
    staged.radius_padding=front.radius_target;
    for(unsigned i=0;i<3;++i)
        if(!isfinite(front.forward_position[i]) || !isfinite(front.probe[i]) || !isfinite(front.previous_probe[i]) ||
            !isfinite(staged.stop_position[i]) || !isfinite(staged.stop_delta[i]))return RECVX_ROOM_BAD_ARGUMENT;
    if(!isfinite(front.radius_current) || !isfinite(front.radius_target))return RECVX_ROOM_BAD_ARGUMENT;
    memcpy(front.stop_position,staged.stop_position,12);
    *work=staged;*probe=front;return RECVX_ROOM_OK;
}

int recvx_player_action_workspace_write(unsigned char *data, size_t size,
    const RecvxPlayerActionWork *work, const RecvxPlayerCollisionProbe *probe)
{
    if(!data || size<0x7c || !work || !probe || work->weapon_type>1 || work->damage_level>2)
        return RECVX_ROOM_BAD_ARGUMENT;
    for(unsigned i=0;i<3;++i)
        if(!isfinite(probe->forward_position[i]) || !isfinite(probe->probe[i]) || !isfinite(probe->previous_probe[i]) ||
            !isfinite(work->stop_position[i]) || !isfinite(work->stop_delta[i]))return RECVX_ROOM_BAD_ARGUMENT;
    if(!isfinite(probe->radius_current) || !isfinite(work->radius_padding))return RECVX_ROOM_BAD_ARGUMENT;
    if(work->camera_target_valid>1u || (work->camera_target_valid && (!isfinite(work->camera_target_x) ||
        !isfinite(work->camera_target_z))))return RECVX_ROOM_BAD_ARGUMENT;
    uint32_t weapon=work->weapon_type,damage=work->damage_level;
    memcpy(data,&weapon,4);memcpy(data+0x14,&damage,4);
    memcpy(data+0x1c,&probe->radius_current,4);memcpy(data+0x20,&work->radius_padding,4);
    memcpy(data+0x24,probe->forward_position,12);
    memcpy(data+0x30,probe->probe,12);memcpy(data+0x3c,probe->previous_probe,12);
    memcpy(data+0x48,work->stop_position,12);memcpy(data+0x54,work->stop_delta,12);
    if(work->camera_target_valid) {
        memcpy(data+0x60,&work->camera_target_x,4);memcpy(data+0x68,&work->camera_target_z,4);
    }
    return RECVX_ROOM_OK;
}
