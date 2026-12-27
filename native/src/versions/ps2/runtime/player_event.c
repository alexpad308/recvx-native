#include "versions/ps2/runtime/player_event.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

int recvx_player_event_model(RecvxPlayerResource *resource,
    const RecvxRoomActorState *actor, RecvxRoomEntityState *entity,
    char *error, size_t error_size)
{
    if (!resource || !actor || !entity || !resource->model_count ||
        resource->model_count > RECVX_PLAYER_MODELS) return RECVX_ROOM_BAD_ARGUMENT;
    if (actor->model_number != 0) return RECVX_ROOM_REQUIRED;
    RecvxPlayerModel *body = &resource->models[0];
    const uint32_t count = body->model.object_count;
    if (!count || count > 256 || !body->pose || !body->work) return RECVX_ROOM_BAD_MODEL;
    RecvxRoomEntityState staged = *entity;
    RecvxRoomObjectWork work[256];
    memcpy(work, body->work, count * sizeof(*work));
    int result = recvx_room_entity_matrix(&staged, NULL, 0, error, error_size);
    if (!result) result = recvx_room_calc_tree(body->pose, count, work, staged.matrix, error, error_size);
    if (result) return result;
    *entity = staged;
    memcpy(body->work, work, count * sizeof(*work));
    return RECVX_ROOM_OK;
}

int recvx_player_event_reset(RecvxRoomActorState *actor, RecvxRoomEntityState *entity,
    RecvxPlayerActionWork *work, const RecvxRoomMotionBank *bank,
    uint32_t *flags, uint32_t *status)
{
    if (!actor || !entity || !work || !bank || !flags || !status) return RECVX_ROOM_REQUIRED;
    RecvxRoomActorState staged = *actor;
    RecvxRoomEntityState object = *entity;
    RecvxPlayerActionWork extra = *work;
    staged.motion_add = 65536; staged.motion_bank = bank;
    staged.mode[0] = 1; staged.mode[1] = 0; staged.mode[2] = 0; staged.mode[3] = 0;
    const uint32_t next_flags = (*flags | 0x10u) & ~0x210000u;
    const uint32_t next_status = *status & ~0x10000u;
    object.flags = extra.flags = next_flags;
    object.status_flags = extra.status = next_status;
    *actor = staged; *entity = object; *work = extra;
    *flags = next_flags; *status = next_status;
    return RECVX_ROOM_OK;
}

/* Complete original bhStandPlayerMotion over the existing live owners. */
typedef struct PlayerStandContext {
    RecvxPlayerResource *resource;
    RecvxRoomActorState *actor;
    RecvxRoomEntityState *entity;
    RecvxPlayerActionWork *action;
    const RecvxRoomMotionBank *saved_bank;
    int32_t hp;
    uint32_t *flags,*status;
    unsigned char *workspace;
    char *error;
    size_t error_size;
} PlayerStandContext;
static uint32_t player_stand_word(const PlayerStandContext *ctx,size_t at) {
    uint32_t value;memcpy(&value,ctx->workspace+at,sizeof(value));return value;
}
static void player_stand_damage(PlayerStandContext *ctx,uint32_t value) {
    memcpy(ctx->workspace+20,&value,sizeof(value));
    ctx->action->damage_level=(uint8_t)value;
}
static void player_stand_position(PlayerStandContext *ctx,size_t at,unsigned axis) {
    memcpy(ctx->workspace+at,&ctx->entity->position[axis],sizeof(float));
    ctx->action->stop_position[axis]=ctx->entity->position[axis];
}
static void player_stand_views(PlayerStandContext *ctx) {
    ctx->entity->flags=ctx->action->flags=*ctx->flags;
    ctx->entity->status_flags=ctx->action->status=*ctx->status;
    ctx->action->weapon_type=(uint8_t)player_stand_word(ctx,0);
    ctx->action->damage_level=(uint8_t)player_stand_word(ctx,20);
}
static int player_stand_motion(PlayerStandContext *ctx) {
    player_stand_views(ctx);
    const RecvxRoomMotionBank *bank=ctx->actor->motion_bank;
    if(ctx->actor->motion_number>=bank->slot_count ||
       !bank->slots[ctx->actor->motion_number].data)return RECVX_ROOM_REQUIRED;
    RecvxPlayerModel *body=&ctx->resource->models[0];int loop=0;
    /* Literal mode0/add0 is part of the source caller, independent of the
     * actor's retained mtn_md/mtn_add. */
    return recvx_room_set_motion(ctx->actor,0,0,body->pose,body->model.object_count,
        body->work,&loop,ctx->error,ctx->error_size);
}
static int player_stand_model(PlayerStandContext *ctx) {
    RecvxPlayerModel *body=&ctx->resource->models[0];
    /* Stand owns reached root and O_WORK writes, including a later tree refusal.
     * Independent event_model callers retain their existing transaction. */
    const int result=recvx_room_entity_matrix(ctx->entity,NULL,0,ctx->error,ctx->error_size);
    if(result)return result;
    return recvx_room_calc_tree_ordered(body->pose,body->model.object_count,body->work,
        ctx->entity->matrix,ctx->error,ctx->error_size);
}
#include "player_stand_source.inc"

int recvx_player_stand_live(RecvxPlayerResource *resource,
    RecvxRoomActorState *actor,RecvxRoomEntityState *entity,
    RecvxPlayerActionWork *action,const RecvxRoomMotionBank *saved_bank,
    int32_t hp,uint32_t *flags,uint32_t *status,unsigned char *workspace,
    size_t workspace_size,char *error,size_t error_size)
{
    if(error && error_size)*error=0;
    if(!resource || !actor || !entity || !action || !saved_bank || !flags || !status ||
       !workspace || workspace_size<84u || !resource->model_count ||
       resource->model_count>RECVX_PLAYER_MODELS)return RECVX_ROOM_BAD_ARGUMENT;
    if(actor->model_number!=0)return RECVX_ROOM_REQUIRED;
    RecvxPlayerModel *body=&resource->models[0];
    if(!body->model.object_count || body->model.object_count>256u || !body->pose || !body->work ||
       saved_bank->slot_count>RECVX_ROOM_MOTION_SLOTS)return RECVX_ROOM_BAD_MODEL;
    uint32_t weapon_class;memcpy(&weapon_class,workspace,sizeof(weapon_class));
    if(weapon_class>=2u || !isfinite(entity->position[0]) || !isfinite(entity->position[2]))
        return RECVX_ROOM_BAD_ARGUMENT;
    PlayerStandContext ctx={resource,actor,entity,action,saved_bank,hp,flags,status,
        workspace,error,error_size};
    const int result=player_stand_source(&ctx);
    player_stand_views(&ctx); /* Derived views retain all accepted source writes. */
    if(result && error && error_size && !*error)
        snprintf(error,error_size,"bhStandPlayerMotion motion/model owner required; partial writes retained");
    return result;
}

int recvx_player_event_stand(RecvxPlayerResource *resource,
    RecvxRoomActorState *actor, RecvxRoomEntityState *entity,
    RecvxPlayerActionWork *extra, const RecvxRoomMotionBank *saved_bank,
    int32_t hp, uint32_t *flags, uint32_t *status,
    unsigned char *workspace, size_t workspace_size, char *error, size_t error_size)
{
    /* Independent native entry shares the same reached-prefix stand owner. */
    return recvx_player_stand_live(resource,actor,entity,extra,saved_bank,hp,
        flags,status,workspace,workspace_size,error,error_size);
}

int recvx_player_event_motion(RecvxPlayerResource *resource,
    RecvxRoomActorState *actor, RecvxRoomEntityState *entity,
    const RecvxRoomActorState *proposed, RecvxRoomRuntimeView *room,
    RecvxEffectInstancePool *effects,
    char *error, size_t error_size)
{
    if (!resource || !actor || !entity || !proposed || !room || !effects ||
        !resource->model_count || resource->model_count > RECVX_PLAYER_MODELS)
        return RECVX_ROOM_BAD_ARGUMENT;
    if (proposed->model_number != 0) return RECVX_ROOM_REQUIRED;
    if (room->enemy_pool_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        room->object_count > RECVX_ROOM_RUNTIME_MAX_OBJECTS ||
        room->item_count > RECVX_ROOM_RUNTIME_MAX_ITEMS) return RECVX_ROOM_BAD_ARGUMENT;
    RecvxPlayerModel *body = &resource->models[0];
    const uint32_t count = body->model.object_count;
    if (!count || count > 256 || !body->pose || !body->work)
        return RECVX_ROOM_BAD_MODEL;
    /* Player and room roots share the same direct-child scan and transaction.
     * Borrow the authoritative body hierarchy; no second link-state owner. */
    return recvx_room_player_motion_model_links(room, actor, entity, proposed,
        body->pose, body->work, count, effects, error, error_size);
}

