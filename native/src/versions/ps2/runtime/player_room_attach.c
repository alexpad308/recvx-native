#include "versions/ps2/runtime/player_room_attach.h"
#include <stdlib.h>
#include <string.h>

/* EXP1 is a disk-sized byte owner. Never cast it to aligned host int/short. */
static void room_player_head_write(unsigned char *workspace, unsigned offset,
    unsigned width, uint32_t value)
{
    memcpy(workspace + offset, &value, width);
}

static void room_player_head_and(unsigned char *workspace, unsigned offset, uint32_t mask)
{
    uint32_t value;
    memcpy(&value, workspace + offset, sizeof(value));
    value &= mask;
    memcpy(workspace + offset, &value, sizeof(value));
}

#include "room_player_change.inc"

int recvx_player_room_change_head(unsigned char *workspace, size_t size)
{
    if (!workspace || size < 124u) return RECVX_ROOM_BAD_ARGUMENT;
    source_room_player_head(workspace);
    return RECVX_ROOM_OK;
}

int recvx_player_room_attach_published(RecvxPlayerResource *resource,
    RecvxRoomActorState *actor, RecvxPlayerActionWork *work,
    RecvxRoomEntityState *entity, unsigned char *head_workspace,
    size_t head_size, const RecvxRoomCollisionView *collision,
    RecvxPlayerCollisionProbe *probe, RecvxPlayerFloorState *floor_state,
    uint32_t *attack_flags, char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!resource || !actor || !work || !entity || !head_workspace || head_size < 124u ||
        !collision || !probe || !floor_state || !attack_flags)
        return RECVX_ROOM_BAD_ARGUMENT;
    source_room_player_flags(work, entity, attack_flags);
    source_room_player_mode(actor);
    source_room_player_head(head_workspace);
    /* Shadow/texture/radius services are outside this admitted source subset. */
    source_room_player_floor_flag(work, entity);
    const RecvxRoomCollisionView empty_dynamic = {0};
    floor_state->flags = work->flags;
    floor_state->status = work->status;
    floor_state->flags2 = actor->flags2;
    int result = recvx_player_floor_control(collision, &empty_dynamic,
        actor->floor, entity->position, entity->angles[1], 3.5f,
        probe->forward_position[0], probe->forward_position[2],
        probe->radius_current, floor_state);
    if (result) return result;
    work->status = floor_state->status;
    actor->flags2 = floor_state->flags2;
    entity->status_flags = floor_state->status;
    result = source_room_player_motion(actor, work, entity, probe);
    if (result) return result;
    /* The existing checked motion/tree service is still native/atomic within
     * that service; its refusal cannot rewind earlier source owner writes. */
    return recvx_player_body_step(resource, actor, actor->motion_add,
        entity->matrix, error, error_size);
}

int recvx_player_room_attach(RecvxPlayerResource *resource,
    RecvxRoomActorState *actor, RecvxPlayerActionWork *work,
    RecvxRoomEntityState *entity, unsigned char *head_workspace,
    size_t head_size, const RecvxRoomCollisionView *collision,
    const RecvxPlayerCollisionProbe *probe, RecvxPlayerFloorState *floor_state,
    char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!resource || !actor || !work || !entity || !head_workspace ||
        !collision || !probe || !floor_state ||
        head_size < 124u || !resource->model_count || resource->model_count > RECVX_PLAYER_MODELS)
        return RECVX_ROOM_BAD_ARGUMENT;
    RecvxPlayerModel *model = &resource->models[0];
    const uint32_t count = model->model.object_count;
    if (!count || count > 256u || !model->pose || !model->work)
        return RECVX_ROOM_BAD_MODEL;

    RecvxRoomActorState staged_actor = *actor;
    RecvxPlayerActionWork staged_work = *work;
    RecvxRoomEntityState staged_entity = *entity;
    RecvxPlayerFloorState staged_floor = *floor_state;
    unsigned char staged_head[124];
    memcpy(staged_head, head_workspace, sizeof(staged_head));
    RecvxRoomObjectPose *pose = (RecvxRoomObjectPose *)malloc(count * sizeof(*pose));
    RecvxRoomObjectWork *nodes = (RecvxRoomObjectWork *)malloc(count * sizeof(*nodes));
    if (!pose || !nodes) {
        free(pose); free(nodes);
        return RECVX_ROOM_REQUIRED;
    }
    memcpy(pose, model->pose, count * sizeof(*pose));
    memcpy(nodes, model->work, count * sizeof(*nodes));
    RecvxPlayerResource staged_resource = *resource;
    staged_resource.models[0] = *model;
    staged_resource.models[0].pose = pose;
    staged_resource.models[0].work = nodes;

    int result = recvx_player_room_change_state(&staged_actor, &staged_work,
        &staged_entity, staged_head, sizeof(staged_head));
    /* bhInitRoomChangePlayer calls bhCheckFloorP before bhSetMotion/bhCalcModel.
     * Its scalar owner retains unmatched index/sound/effect fields by source
     * contract; only a matching destination record replaces those values.
     * bhInitRoomChangeSystem already retired dynamic floor/misc producers. */
    if (!result) {
        const RecvxRoomCollisionView empty_dynamic = {0};
        staged_floor.flags = staged_work.flags;
        staged_floor.status = staged_work.status;
        staged_floor.flags2 = staged_actor.flags2;
        result = recvx_player_floor_control(collision, &empty_dynamic,
            staged_actor.floor, staged_entity.position, staged_entity.angles[1], 3.5f,
            probe->forward_position[0], probe->forward_position[2],
            probe->radius_current, &staged_floor);
        if (!result) {
            staged_work.status = staged_floor.status;
            staged_actor.flags2 = staged_floor.flags2;
            staged_entity.status_flags = staged_floor.status;
        }
    }
    if (!result)
        result = recvx_player_body_motion(&staged_resource, &staged_actor,
            staged_entity.matrix, error, error_size);
    if (result) {
        free(pose); free(nodes);
        return result;
    }
    memcpy(model->pose, pose, count * sizeof(*pose));
    memcpy(model->work, nodes, count * sizeof(*nodes));
    *actor = staged_actor;
    *work = staged_work;
    *entity = staged_entity;
    *floor_state = staged_floor;
    memcpy(head_workspace, staged_head, sizeof(staged_head));
    free(pose); free(nodes);
    return RECVX_ROOM_OK;
}
