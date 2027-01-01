#include "versions/ps2/runtime/actor_graph_room.h"
#include "versions/ps2/runtime/actor_morph.h"
#include "event_common_type.h"
#include "versions/ps2/runtime/player_resource.h"
#include "versions/ps2/runtime/player_event.h"
#include "versions/ps2/runtime/player_weapon.h"
#include "versions/ps2/runtime/player_knife.h"
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef _MSC_VER
#include <malloc.h>
#endif
#include <string.h>

#include "room_mask_init_actor_tail.inc"

static int require_owner(char *error, size_t size, const char *message);

/* Temporary typed nodes borrow the exact mutable stream consumed by drawing.
 * Never attach stack pointers to the actor or retain them across a weapon swap. */
void recvx_actor_player_material(unsigned part,unsigned color)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s || !s->player_resource || part>2u)
        recvx_actor_source_require("player.material.frame-owner");
    const RecvxMldBlockView *model;
    const RecvxRoomNodeFlags *flags;
    unsigned char *bytes;
    unsigned count;
    if(!part) {
        const RecvxPlayerModel *body=&s->player_resource->models[0];
        model=&body->model;flags=&body->node_flags;bytes=body->material_data;
        count=model->object_count;
        if(!s->player_resource->model_count || s->player.mlwP!=&s->player.mdl[0] ||
           !s->player.mlwP->objP || s->player.mlwP->obj_num!=count)
            recvx_actor_source_require("player.material.body-owner");
    } else {
        const RecvxPlayerWeaponState *weapons=s->material_weapons;
        if(!weapons || !weapons->initialized || !weapons->resource || weapons->control_failed ||
           weapons->hands[part-1u].hand!=&weapons->resource->hands[part-1u])
            recvx_actor_source_require("player.material.hand-owner");
        const RecvxWeaponHand *hand=weapons->hands[part-1u].hand;
        model=&hand->model;flags=&hand->node_flags;bytes=hand->material_data;
        count=1u;
    }
    RecvxMldBlockView block;
    if(!bytes || !count || count>64u || !flags->values || flags->count!=model->object_count ||
       recvx_effect_parse_mld(bytes,model->size,&block) || block.object_count!=model->object_count ||
       block.object_offset!=model->object_offset || count>block.object_count || block.size<16u)
        recvx_actor_source_require("player.material.stream-owner");
    NJS_CNK_OBJECT nodes[64]={0};
    NJS_CNK_MODEL models[64]={0};
    unsigned streams=0;
    for(unsigned i=0;i<count;++i) {
        RecvxMldObjectView object;
        if(recvx_effect_mld_object(&block,i,&object))
            recvx_actor_source_require("player.material.node");
        nodes[i].evalflags=flags->values[i];
        if(object.model_offset==UINT32_MAX || (nodes[i].evalflags&8u))continue;
        RecvxCnkModelView cnk;
        if(recvx_effect_mld_model(&block,&object,&cnk) || cnk.plist_offset>=block.size-16u)
            recvx_actor_source_require("player.material.plist");
        const size_t start=16u+(size_t)cnk.plist_offset;
        size_t cursor=start;
        for(;;) {
            RecvxCnkChunkView chunk;
            size_t next;
            if(recvx_effect_walk_cnk(bytes,block.size,cursor,&chunk,&next))
                recvx_actor_source_require("player.material.chunk");
            if(chunk.terminator) {cursor+=2u;break;}
            if(next<=cursor || next>block.size)
                recvx_actor_source_invalid("player.material.span");
            cursor=next;
        }
        models[i].plist=(short *)(bytes+start);
        models[i].plist_size=cursor-start;
        nodes[i].model=&models[i];
        ++streams;
    }
    npSetAllMatColor(nodes,(int)count,color);
    fprintf(stderr,"Player material applied: part=%u nodes=%u streams=%u color=0x%08x owner=installed-MLD\n",
        part,count,streams,color);
}

static int source_model_flags_publish(void *context, const ML_WORK *model, unsigned node);
static int bind_egg_models(RecvxActorGraphRoomOwner *owner);
static int egg_model_ordinal(const RecvxActorGraphRoomOwner *owner,const ML_WORK *model);
static int source_model_joint(void *context, const ML_WORK *model, unsigned node);

#include "player_work_bind.inc"
_Static_assert(sizeof(BH_PWORK) == 0x790, "startup uses native BH_PWORK, not PS2 0x580");
#include "player_startup.inc"

int recvx_room_actor_graph_initialize_player(RecvxActorGraphRoomOwner *owner,
    const RecvxPlayerStartupBindings *startup, char *error, size_t error_size)
{
    if (!owner || !startup ||
        (owner->effect_startup_attempted && !owner->effect_startup_initialized) ||
        owner->player_startup_attempted ||
        owner->player_startup_initialized || owner->source_initialized || owner->request_init_attempted ||
        owner->attached || owner->room_binding || owner->room_generation ||
        owner->source.entered || recvx_actor_source_active || owner->source.effect_pool ||
        owner->player_bound || owner->player_pouch_generation ||
        !startup->checkpoint || !startup->cursor || !startup->save_flags ||
        !startup->game_mode || !startup->player_id || !startup->saved_status ||
        !startup->saved_hp || !startup->saved_weapon || startup->saved_count < 4u ||
        !startup->callback_flags || !startup->allocate ||
        (unsigned char)*startup->player_id >= 4u)
        return require_owner(error, error_size, "player.startup: fresh graph and live SYS bindings required");
    for (unsigned i = 0; i < 11u; ++i)
        if (!startup->workspace[i] || *startup->workspace[i])
            return require_owner(error, error_size, "player.startup: fresh SYS workspace pointer required");
    owner->player_startup_attempted = 1;
    if (!source_bhInitPlayer(&owner->source.player, startup))
        return require_owner(error, error_size, "player.startup: original allocation prefix retained");
    BH_PWORK *live = &owner->source.player;
    live->hp = recvx_actor_player_health(live->hp,*startup->game_mode);
    if(live->hp>=0 && recvx_actor_player_full_hp())live->stflg &= ~(unsigned)RECVX_POISON_MASK;
    owner->player_expansion = (EXP_WORK *)owner->source.player.exp0;
    owner->player_head_workspace = owner->source.player.exp1;
    owner->player_etc_workspace = owner->source.player.exp3;
    owner->source.player_expansion = owner->player_expansion;
    owner->player_startup_initialized = 1;
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_player_startup_view(const RecvxActorGraphRoomOwner *owner,
    int32_t *hp, unsigned int *status, char *weapon)
{
    if (!owner || !owner->player_startup_initialized || !hp || !status || !weapon ||
        owner->source.player.wpnr_no < CHAR_MIN || owner->source.player.wpnr_no > CHAR_MAX)
        return RECVX_ROOM_REQUIRED;
    *hp = owner->source.player.hp;
    *status = owner->source.player.stflg;
    *weapon = (char)owner->source.player.wpnr_no;
    return RECVX_ROOM_OK;
}


/* Synchronous mode4 reset borrows the prepared source player, never a
 * second BH_PWORK or EXP0. Native body flags are the existing consumed view. */
typedef struct PlayerResetContext {
    RecvxActorGraphRoomOwner *owner;
    BH_PWORK *player;
    RecvxPlayerResource *resource;
    RecvxPlayerHairObject *hair;
    unsigned player_id;
    const unsigned int *saved_status;
    const short *saved_hp;
    int (*subpack)(void *);
    void *context;
    char *error;
    size_t error_size;
    unsigned egg_count;
} PlayerResetContext;

static int player_reset_attachment(PlayerResetContext *ctx)
{
    if (!ctx->hair)
        return require_owner(ctx->error,ctx->error_size,
            "player.reset.attachment: session object2 owner required");
    const int result=recvx_player_hair_reset_install(ctx->resource,ctx->player_id,ctx->hair);
    if(result)return require_owner(ctx->error,ctx->error_size,
        "player.reset.attachment: installed model4 owner required");
    return RECVX_ROOM_OK;
}
static int player_reset_spawn_egg(PlayerResetContext *ctx,const ETTY_WORK *egg)
{
    if (!egg || egg->id != 27u || egg->type > 2u)
        return RECVX_ROOM_BAD_ARGUMENT;
    if (!ctx->owner->room_entry_egg_generation || ctx->egg_count >= 3u)
        return require_owner(ctx->error,ctx->error_size,"moth.egg.entry-request-owner");
    ctx->owner->room_entry_eggs[ctx->egg_count++] = *egg;
    return RECVX_ROOM_OK;
}
static int player_reset_subpack(PlayerResetContext *ctx)
{
    /* A profile reset retires its prior egg requests, including when the
     * newly installed character has no eggs. */
    ctx->owner->room_entry_egg_count = ctx->egg_count;
    if (!ctx->subpack || ctx->subpack(ctx->context))
        return require_owner(ctx->error,ctx->error_size,
            "player.reset.subpack: live SYS capacity owner required");
    return RECVX_ROOM_OK;
}
static int player_reset_arm(PlayerResetContext *ctx,unsigned node)
{
    if (!ctx->resource->model_count || ctx->resource->model_count > RECVX_PLAYER_MODELS ||
        !ctx->resource->models[0].work || node >= ctx->resource->models[0].model.object_count)
        return require_owner(ctx->error,ctx->error_size,
            "player.reset.arm: installed body O_WORK required");
    ctx->resource->models[0].work[node].flags |= 8u;
    return RECVX_ROOM_OK;
}
#include "player_reset.inc"

int recvx_room_actor_graph_prepare_moth_eggs(RecvxActorGraphRoomOwner *owner,
    uint64_t room_generation, uint32_t player_status, char *error, size_t error_size)
{
    if (!owner || !room_generation || !owner->source_initialized || owner->attached ||
        owner->room_binding || owner->room_generation || owner->source.entered ||
        recvx_actor_source_active || owner->source.effect_pool || owner->room_entry_egg_generation ||
        (owner->request_init_attempted && !owner->request_init_initialized))
        return require_owner(error,error_size,"moth.egg.entry-request-owner");
    owner->room_entry_egg_generation = room_generation;
    owner->source.player.stflg = player_status;
    PlayerResetContext ctx = {0};
    ctx.owner = owner;
    ctx.player = &owner->source.player;
    ctx.error = error;
    ctx.error_size = error_size;
    const int result = source_bhCheckMothEgg(&ctx);
    owner->room_entry_egg_count = ctx.egg_count;
    return result;
}

int recvx_room_actor_graph_reset_player(RecvxActorGraphRoomOwner *owner,
    RecvxPlayerResource *resource, RecvxPlayerHairObject *hair, RecvxRoomActorState *actor,
    RecvxPlayerActionWork *action, RecvxRoomEntityState *entity, unsigned player_id,
    unsigned story_player, int game_mode, const unsigned int *saved_status, const short *saved_hp, size_t saved_count,
    int32_t *hp, unsigned int *status, int (*subpack)(void *), void *context,
    char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!owner || !resource || !actor || !action || !entity || !saved_status || !saved_hp ||
        saved_count < 4u || player_id >= 4u || story_player >= 4u || !hp || !status || !owner->source_initialized ||
        owner->attached || owner->room_binding || owner->player_bound ||
        owner->source.entered || recvx_actor_source_active || owner->source.effect_pool ||
        !owner->player_expansion || owner->source.player.exp0 != (unsigned char *)owner->player_expansion ||
        (owner->request_init_attempted && !owner->request_init_initialized))
        return require_owner(error,error_size,"player.reset: prepared source/workspace owner required");
    /* FinishRoom's native room-change adapters own this imported scalar prefix.
     * Reset overwrites hp/status later in source order; hair refusal keeps it. */
    owner->source.player.hp = *hp;
    owner->source.player.stflg = *status;
    /* The generated reset uses the physical profile to select both the body
     * and one saved slot. Project only those two reads onto the story slot.
     * The live SYS save arrays and the subpack caller retain story identity. */
    unsigned int profile_status[4] = {0};
    short profile_hp[4] = {0};
    profile_status[player_id] = saved_status[story_player];
    profile_hp[player_id] = (short)recvx_actor_player_health(saved_hp[story_player],game_mode);
    if(profile_hp[player_id]>=0 && recvx_actor_player_full_hp())
        profile_status[player_id] &= ~(unsigned)RECVX_POISON_MASK;
    PlayerResetContext ctx = {owner,&owner->source.player,resource,hair,player_id,
        profile_status,profile_hp,subpack,context,error,error_size,0};
    const int result = source_bhResetPlayer(&ctx);
    /* Publish source writes even when a later service/model read refuses. */
    *hp = ctx.player->hp; *status = ctx.player->stflg;
    action->status = entity->status_flags = ctx.player->stflg;
    action->player_id = (uint8_t)player_id;
    action->damage_level = (uint8_t)owner->player_expansion->dmlvl;
    owner->source.system.ply_id = (char)player_id;
    return result;
}

#include "room_finish_player_placement.inc"

int recvx_room_actor_graph_place_player(RecvxActorGraphRoomOwner *owner,
    const RecvxPlayerPlacementBindings *binding, RecvxRoomPlayerPlacement *view,
    char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!owner || !binding || !view || !binding->room || !binding->callback_flags ||
        !binding->player_id || !binding->position || !binding->saved_floor ||
        !binding->saved_position || !binding->saved_angle || !binding->saved_status ||
        !binding->saved_weapon || binding->saved_count < 4u ||
        (unsigned char)*binding->player_id >= 4u || !binding->floor ||
        !binding->previous_floor || !binding->status || !binding->weapon ||
        !binding->radius_current || !binding->radius_target ||
        !binding->expansion || !binding->head || !binding->etc ||
        binding->workspace_size < 124u || binding->etc_size < 32768u ||
        (uintptr_t)binding->expansion % _Alignof(EXP_WORK) ||
        !owner->source_initialized || owner->attached || owner->room_binding ||
        owner->source.entered || recvx_actor_source_active || owner->source.effect_pool ||
        (owner->player_startup_attempted && !owner->player_startup_initialized))
        return require_owner(error, error_size, "player.placement: prepared graph and live source bindings required");
    BH_PWORK *player = &owner->source.player;
    if ((owner->player_expansion && (unsigned char *)owner->player_expansion != binding->expansion) ||
        (player->exp0 && player->exp0 != binding->expansion) ||
        (owner->player_head_workspace && owner->player_head_workspace != binding->head) ||
        (player->exp1 && player->exp1 != binding->head) ||
        (owner->player_etc_workspace && owner->player_etc_workspace != binding->etc) ||
        (player->exp3 && player->exp3 != binding->etc))
        return require_owner(error, error_size, "player.placement: session workspace owner changed");
    if ((*binding->callback_flags & 0x800000u) != 0u) {
        for (unsigned axis = 0; axis < 3u; ++axis)
            if (!isfinite(binding->saved_position[axis]))
                return RECVX_ROOM_BAD_ARGUMENT;
        if (!isfinite(binding->saved_position[1] + 12.5f)) return RECVX_ROOM_BAD_ARGUMENT;
    } else if (!binding->room->position_count) {
        /* Initial bhInitPlayer or a live transfer before graph retirement.
         * The original no-POS branch leaves this player and EXP0 untouched. */
        if ((!owner->player_startup_initialized && !owner->player_position_retained) ||
            *binding->position != 0)
            return require_owner(error, error_size, "player.placement: persistent player position without POS required");
    } else {
        if (binding->room->position_count > RECVX_ROOM_RUNTIME_MAX_POSITIONS ||
            *binding->position >= binding->room->position_count) return RECVX_ROOM_BAD_ARGUMENT;
        const RecvxRoomPositionView *position = &binding->room->positions[*binding->position];
        if (!isfinite(position->x) || !isfinite(position->y) || !isfinite(position->z) ||
            !isfinite(position->y + 12.5f)) return RECVX_ROOM_BAD_MODEL;
    }
    /* Ordinary room replacement still imports these native scalar owners.
     * The source branch alone owns placement and its EXP0 writes from here. */
    player->flr_no = (char)*binding->floor;
    player->flr_nob = (char)*binding->previous_floor;
    player->stflg = *binding->status;
    player->wpnr_no = *binding->weapon;
    owner->player_expansion = (EXP_WORK *)binding->expansion;
    source_player_work_bind(player, owner->player_expansion, binding->head, binding->etc);
    owner->player_head_workspace = binding->head;
    owner->player_etc_workspace = binding->etc;
    owner->source.player_expansion = owner->player_expansion;
    const int placed = (*binding->callback_flags & 0x800000u) || binding->room->position_count;
    const int result = source_finish_player_placement(owner, binding);
    /* Publish the accepted source prefix even if the later floor service refused. */
    *binding->floor = (int8_t)player->flr_no;
    *binding->previous_floor = (int8_t)player->flr_nob;
    *binding->status = player->stflg;
    /* Both inputs are char and the source branch only reassigns saved char. */
    *binding->weapon = (char)player->wpnr_no;
    *binding->radius_current = owner->player_expansion->arn;
    *binding->radius_target = owner->player_expansion->arp;
    view->position[0] = player->px; view->position[1] = player->py; view->position[2] = player->pz;
    view->global_position[0] = player->gpx; view->global_position[1] = player->gpy; view->global_position[2] = player->gpz;
    memcpy(view->start_position, &owner->player_expansion->spx, sizeof(view->start_position));
    memcpy(view->exp_player_position, &owner->player_expansion->plx, sizeof(view->exp_player_position));
    memcpy(view->body_position, &owner->player_expansion->bpx, sizeof(view->body_position));
    memcpy(view->previous_body_position, &owner->player_expansion->bpxb, sizeof(view->previous_body_position));
    view->angle_y = player->ay;
    view->floor = (int8_t)player->flr_no; view->previous_floor = (int8_t)player->flr_nob;
    /* act_srt can request floor sound at frame zero, before the first
     * post-model ground pass. Only saved/POS placement wrote fresh XZ. */
    owner->source.player_basic_ground_position_valid = placed && result == RECVX_ROOM_OK;
    view->valid = (uint8_t)(result == RECVX_ROOM_OK);
    if (result && error && error_size)
        snprintf(error, error_size, "player.placement: source prefix retained; floor service result=%d", result);
    return result;
}

static int source_initial_player_floor_select(BH_PWORK *player,
    const float ground[31], RecvxActorSourceState *live)
{
    if (live) {
        if (player != &live->player) return RECVX_ACTOR_SOURCE_INVALID;
        return recvx_actor_source_player_floor(live, ground);
    }
    if (!isfinite(player->py)) return RECVX_ACTOR_SOURCE_INVALID;
    for (unsigned i = 0; i < 31u; ++i)
        if (!isfinite(ground[i])) return RECVX_ACTOR_SOURCE_INVALID;
    recvx_raw_bhSetFloorNum(player, ground);
    return RECVX_ACTOR_SOURCE_OK;
}

#include "room_initial_player_floor.inc"

static int project_initial_player_floor(BH_PWORK *player, RecvxActorSourceState *live,
    RecvxRoomActorState *actor, RecvxRoomEntityState *entity, const float ground[31],
    char *error, size_t error_size)
{
    /* Explicit remaining native scalar import. Source selection and py snap
     * now execute on the actual object; only the resulting view is projected. */
    player->flr_no = (char)actor->floor;
    player->flr_nob = (char)actor->previous_floor;
    player->py = entity->position[1];
    const int result = source_initial_player_floor(player, ground, live);
    actor->floor = (int8_t)player->flr_no;
    actor->previous_floor = (int8_t)player->flr_nob;
    entity->position[1] = player->py;
    if (result && error && error_size)
        snprintf(error, error_size, "player.initial-floor: source prefix retained; result=%d", result);
    return result == RECVX_ACTOR_SOURCE_INVALID ? RECVX_ROOM_BAD_ARGUMENT :
        result ? RECVX_ROOM_REQUIRED : RECVX_ROOM_OK;
}

static int initial_player_floor_owner(const RecvxActorGraphRoomOwner *owner,
    char *error, size_t error_size)
{
    if (!owner || !owner->source_initialized || owner->attached || owner->room_binding ||
        owner->source.entered || recvx_actor_source_active || owner->source.effect_pool ||
        !owner->player_expansion || owner->source.player_expansion != owner->player_expansion ||
        owner->source.player.exp0 != (unsigned char *)owner->player_expansion ||
        !owner->player_head_workspace || owner->source.player.exp1 != owner->player_head_workspace ||
        !owner->player_etc_workspace || owner->source.player.exp3 != owner->player_etc_workspace ||
        (owner->player_startup_attempted && !owner->player_startup_initialized))
        return require_owner(error, error_size, "player.initial-floor: prepared player owner required");
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_initial_player_floor(void *context, RecvxRoomActorState *actor,
    RecvxRoomEntityState *entity, const float *ground, size_t ground_count,
    char *error, size_t error_size)
{
    RecvxActorGraphRoomOwner *owner = context;
    if (!actor || !entity || !ground || ground_count < 31u) return RECVX_ROOM_BAD_ARGUMENT;
    const int required = initial_player_floor_owner(owner, error, error_size);
    if (required) return required;
    return project_initial_player_floor(&owner->source.player, &owner->source,
        actor, entity, ground, error, error_size);
}

int recvx_room_actor_graph_restore_saved_player_floor(RecvxActorGraphRoomOwner *owner,
    const RecvxRoomPlayerPlacement *placement, char *error, size_t error_size)
{
    const int required = initial_player_floor_owner(owner, error, error_size);
    if (required) return required;
    if (!placement || !placement->valid || !isfinite(placement->position[1]))
        return RECVX_ROOM_BAD_ARGUMENT;
    /* Existing saved final-POS bridge must cover the newly live floor owner.
     * Do not replay placement or overwrite its gpy/EXP0 probe history. */
    owner->source.player.py = placement->position[1];
    owner->source.player.flr_no = (char)placement->floor;
    owner->source.player.flr_nob = (char)placement->previous_floor;
    return RECVX_ROOM_OK;
}

int recvx_player_initial_floor_isolated(void *context, RecvxRoomActorState *actor,
    RecvxRoomEntityState *entity, const float *ground, size_t ground_count,
    char *error, size_t error_size)
{
    if (context || !actor || !entity || !ground || ground_count < 31u)
        return RECVX_ROOM_BAD_ARGUMENT;
    BH_PWORK fixture = {0};
    return project_initial_player_floor(&fixture, NULL, actor, entity,
        ground, error, error_size);
}

static int require_player_head(const RecvxActorGraphRoomOwner *owner,
    const unsigned char *head, char *error, size_t error_size)
{
    if (!owner || !head || owner->player_head_workspace != head ||
        owner->source.player.exp1 != head || !owner->player_etc_workspace ||
        owner->source.player.exp3 != owner->player_etc_workspace || !owner->player_expansion ||
        owner->source.player_expansion != owner->player_expansion ||
        owner->source.player.exp0 != (unsigned char *)owner->player_expansion)
        return require_owner(error, error_size, "player.head.workspace: EXP0/head source borrow changed");
    return RECVX_ROOM_OK;
}

static unsigned char *room_player_pouch_memory(RecvxActorGraphRoomOwner *owner,
    RecvxRoomActorAllocator allocate, int source_bytes, int source_alignment)
{
    _Static_assert(sizeof(PP_WORK) <= INT_MAX, "native pouch allocation fits source allocator");
    if (!owner || !allocate || source_bytes != 1712 || source_alignment != 32) return NULL;
    /* Use the real room arena at the source call site. PP_WORK carries native
     * pointers, so request its host extent instead of overlaying PS2 0x6b0. */
    unsigned char *memory = allocate((int)sizeof(PP_WORK), source_alignment);
    if (!memory || (uintptr_t)memory % _Alignof(PP_WORK)) return NULL;
    memset(memory, 0, sizeof(PP_WORK));
    owner->source.player_pouch_owner = (PP_WORK *)memory;
    owner->source.player_pouch_weapon = 0;
    return memory;
}

#include "room_player_pouch.inc"

int recvx_room_actor_graph_initialize_player_pouch(RecvxActorGraphRoomOwner *owner,
    uint64_t room_generation, RecvxRoomActorAllocator allocate,
    RecvxPlayerPouchState *view, char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!owner || !view || !allocate || !room_generation || !owner->source_initialized ||
        owner->attached || owner->room_binding || owner->source.entered ||
        recvx_actor_source_active || owner->player_pouch_generation ||
        owner->source.player_pouch_owner || owner->source.player.exp2)
        return require_owner(error, error_size, "player.pouch.initialize: fresh prepared destination owner required");
    source_PlyPchInit(owner, allocate);
    if (!owner->source.player_pouch_owner ||
        owner->source.player.exp2 != (unsigned char *)owner->source.player_pouch_owner)
        return require_owner(error, error_size, "player.pouch.initialize: native allocation refused");
    owner->player_pouch_generation = room_generation;
    *view = (RecvxPlayerPouchState){0};
    return RECVX_ROOM_OK;
}

static int player_pouch_ready(const RecvxActorGraphRoomOwner *owner)
{
    return owner && owner->attached && owner->room_generation &&
        owner->player_pouch_generation == owner->room_generation &&
        owner->source.player_pouch_owner &&
        owner->source.player.exp2 == (const unsigned char *)owner->source.player_pouch_owner;
}
static const RecvxRoomMotionBank *player_bank_projection(
    const RecvxActorGraphRoomOwner *owner, const MN_WORK *bank);

static int prepare_player_motion_owner(RecvxActorGraphRoomOwner *owner,
    const RecvxRoomActorState *actor, char *error, size_t error_size)
{
    if (!player_pouch_ready(owner))
        return require_owner(error, error_size, "player.pouch.room-generation: initialized source work required");
    if (!owner->player_bound || !owner->source.player.mnwP)
        return require_owner(error, error_size, "player.motion.source-owner: player is not bound");
    /* Enemy control can borrow its reaction bank or restore mnwPb after the
     * frame importer ran. Validate against the same authoritative pointer
     * used by stage_player_frame, rather than the last imported bank. Do not
     * rebuild bridges here: mnwPb and continuous source work still use them. */
    const RecvxRoomMotionBank *bank = player_bank_projection(owner, owner->source.player.mnwP);
    if (!bank || actor->motion_bank != bank || !bank->slot_count ||
        bank->slot_count > RECVX_ROOM_MOTION_SLOTS) {
        if (error && error_size)
            snprintf(error, error_size,
                "player.motion.source-owner: generation=%llu mode=%u/%u/%u/%u motion=%u slots=%u bank_matches=%u",
                (unsigned long long)owner->room_generation,
                actor->mode[0], actor->mode[1], actor->mode[2], actor->mode[3],
                (unsigned)actor->motion_number, bank ? (unsigned)bank->slot_count : 0u,
                (unsigned)(bank && actor->motion_bank == bank));
        return RECVX_ROOM_REQUIRED;
    }
    owner->source.player_motion_count = bank->slot_count;
    return RECVX_ROOM_OK;
}

static void copy_room_atr(const RecvxRoomCollisionRecord *record, ATR_WORK *out)
{
    if (!record || !out) return;
    out->flg = record->flags;
    out->type = record->type;
    out->id = record->id;
    out->flr_no = record->floor;
    out->attr = record->attributes;
    memcpy(&out->px, record->position, sizeof(record->position));
    memcpy(&out->w, record->extent, sizeof(record->extent));
    memcpy(&out->prm0, record->parameters, sizeof(record->parameters));
}

int recvx_room_actor_graph_clear_event_effects(RecvxRoomRuntimeView *room,
    RecvxEffectInstancePool *effects, RecvxActorExternalEffectClear clear, void *context)
{
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(owner && recvx_room_actor_graph_validate(room,owner,NULL,0))return RECVX_ROOM_REQUIRED;
    return recvx_actor_source_clear_event_effects(owner?&owner->source:NULL,effects,clear,context);
}

int recvx_room_actor_graph_clear_casings(RecvxRoomRuntimeView *room,
    RecvxEffectInstancePool *effects)
{
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!effects || recvx_room_actor_graph_validate(room,owner,NULL,0))return RECVX_ROOM_REQUIRED;
    RecvxActorSourceState *s=&owner->source;
    if(effects->actor_slot_owner!=s || effects->actor_slot_generation!=s->room_generation ||
       s->effect_pool!=effects)return RECVX_ROOM_REQUIRED;
    return recvx_actor_source_clear_casings(s)?RECVX_ROOM_REQUIRED:RECVX_ROOM_OK;
}

int recvx_room_actor_graph_cylinder_effect(RecvxRoomRuntimeView *room,
    const RecvxRoomCollisionRecord *wall,const float candidate[3],
    RecvxRoomActorState *actor,RecvxPlayerActionWork *action,
    const RecvxRoomEntityState *entity,uint32_t *state,RecvxEffectInstancePool *effects)
{
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!wall || !candidate || !actor || !action || !entity || !state || !effects ||
        recvx_room_actor_graph_validate(room,owner,NULL,0))return RECVX_ROOM_REQUIRED;
    const uintptr_t address=(uintptr_t)wall,base=(uintptr_t)room->collision.records[0];
    if(address<base || address-base>=(size_t)room->collision.counts[0]*sizeof(*wall) ||
        (address-base)%sizeof(*wall))return RECVX_ROOM_REQUIRED;
    const size_t index=(address-base)/sizeof(*wall);
    RecvxActorSourceState *s=&owner->source;BH_PWORK *p=&s->player;
    if(recvx_actor_source_effect_pool_bind(s,effects))return RECVX_ROOM_REQUIRED;
    copy_room_atr(wall,&owner->source_walls[index]);
    p->flg=action->flags;p->stflg=action->status;p->ay=entity->angles[1];
    memcpy(&p->px,entity->position,12);
    memcpy(&p->mode0,actor->mode,4);s->system.st_flg=*state;
    const int result=recvx_actor_source_cylinder_effect(s,&owner->source_walls[index],
        wall->position[0]-candidate[0],wall->position[2]-candidate[2]);
    /* Source writes precede effect allocation, including a full-pool result. */
    action->flags=p->flg;memcpy(actor->mode,&p->mode0,4);*state=s->system.st_flg;
    room->collision.records[0][index].attributes=owner->source_walls[index].attr;
    if(!(p->flg&6u) || p->mode0==2u)
        fprintf(stderr,"Player cylinder source: wall=%zu mode=%u/%u/%u/%u flags=0x%x attr=0x%x generation=%llu result=%d\n",
            index,p->mode0,p->mode1,p->mode2,p->mode3,p->flg,owner->source_walls[index].attr,
            (unsigned long long)owner->room_generation,result);
    return result?RECVX_ROOM_REQUIRED:RECVX_ROOM_OK;
}

int recvx_room_actor_graph_player_damage(RecvxRoomRuntimeView *room,
    RecvxRoomActorState *actor,RecvxPlayerActionWork *action,RecvxRoomEntityState *entity,
    uint32_t *state,uint32_t *game,const RecvxPlayerResource *resource,
    const RecvxPlayerBasicFrameInput *services,char *error,size_t error_size)
{
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!actor || !action || !entity || !state || !game || !resource || !services ||
        !services->weapon_head_workspace)
        return require_owner(error,error_size,"player.damage.adapter: input owner required");
    if(recvx_room_actor_graph_validate(room,owner,error,error_size) ||
        require_player_head(owner, services->weapon_head_workspace, error, error_size) ||
        prepare_player_motion_owner(owner,actor,error,error_size))return RECVX_ROOM_REQUIRED;
    RecvxActorSourceState *s=&owner->source;BH_PWORK *p=&s->player;
    p->flg=action->flags;p->stflg=action->status;p->ay=entity->angles[1];p->spd=action->speed;
    memcpy(&p->px,entity->position,12);memcpy(&p->mode0,actor->mode,4);
    p->mtn_no=actor->motion_number;p->frm_no=actor->frame;p->mtn_add=actor->motion_add;
    p->hokan_count=actor->interpolation_count;p->hokan_rate=actor->interpolation_rate;
    if(!services->point_flags)
        return require_owner(error,error_size,"player.damage.adapter: point flags owner required");
    s->system.st_flg=*state;s->system.gm_flg=*game;s->system.pt_flg=*services->point_flags;
    s->player_resource=resource;s->player_voice_request=services->player_voice;
    s->player_voice_context=services->player_voice_context;
    const int result=recvx_actor_source_player_damage(s);
    s->player_resource=NULL;
    action->flags=p->flg;action->status=p->stflg;action->speed=p->spd;
    action->radius_padding=s->player_expansion->arp;
    memcpy(actor->mode,&p->mode0,4);memcpy(entity->position,&p->px,12);
    actor->motion_number=p->mtn_no;actor->frame=p->frm_no;actor->motion_add=p->mtn_add;
    actor->interpolation_count=p->hokan_count;actor->interpolation_rate=p->hokan_rate;
    *state=s->system.st_flg;*game=s->system.gm_flg;
    *services->point_flags=s->system.pt_flg;
    if(result && error && error_size)snprintf(error,error_size,"%s",s->failure?s->failure:"player.damage.owner");
    return result?RECVX_ROOM_REQUIRED:RECVX_ROOM_OK;
}

int recvx_room_actor_graph_player_firearm(RecvxRoomRuntimeView *room,
    RecvxRoomActorState *actor, RecvxPlayerActionWork *action,
    RecvxPlayerKnifeWork *attack, uint32_t *system_flags, uint32_t *game_flags,
    uint32_t pad_on, uint32_t pad_press, int32_t pad_dx, int32_t pad_ax,
    unsigned *inventory, unsigned char *head_workspace, RecvxPlayerPouchState *pouch,
    int32_t *yaw, char *error, size_t error_size,const RecvxPlayerResource *resource,
    RecvxPlayerBasicFrameInput *services)
{
    RecvxActorGraphRoomOwner *owner=room ? room->actor_graph_owner : NULL;
    if (!actor || !action || !attack || !system_flags || !game_flags || !yaw || !head_workspace || !pouch)
        return require_owner(error,error_size,"player.firearm.adapter: input owner required");
    if (recvx_room_actor_graph_validate(room,owner,error,error_size) ||
        require_player_head(owner, head_workspace, error, error_size) ||
        prepare_player_motion_owner(owner,actor,error,error_size)) return RECVX_ROOM_REQUIRED;
    RecvxActorSourceState *s=&owner->source;
    BH_PWORK *p=&s->player;
    p->flg=action->flags; p->stflg=action->status; p->flg2=actor->flags2;
    p->mode0=actor->mode[0]; p->mode1=actor->mode[1];
    p->mode2=actor->mode[2]; p->mode3=actor->mode[3];
    p->mtn_no=actor->motion_number; p->frm_no=actor->frame; p->mtn_add=actor->motion_add;
    p->hokan_rate=actor->interpolation_rate; p->hokan_count=actor->interpolation_count;
    p->hokan_ctbak=attack->interpolation_backup;
    p->frm_mode=actor->frame_mode;
    p->at_flg=attack->attack_flags; p->wax=(short)attack->angle_x; p->waxp=(short)attack->target_x;
    p->wpnr_no=action->weapon_number; p->ay=*yaw; p->spd=action->speed;
    p->ayp=action->turn_target_y; s->player_expansion->yrct=action->turn_ticks;
    p->ct0=actor->counters[0];p->ct1=actor->counters[1];
    p->ct2=actor->counters[2];p->ct3=actor->counters[3];
    s->player_event_flags=services?services->event_flags:NULL;
    s->player_event_flag_count=services?services->event_flag_count:0;
    s->player_inventory=inventory;
    s->player_inventory_check_flags=services?services->inventory_check_flags:0;
    s->player_weapon_action_flags=services?services->weapon_action_flags:NULL;
    s->player_weapon_action_mode=services?services->weapon_action_mode:NULL;
    s->player_weapon_action_node_flags=services?services->weapon_action_node_flags:NULL;
    s->player_weapon_action_context=services?services->weapon_action_context:NULL;
    s->player_weapon_emit=services?services->weapon_emit:NULL;
    s->player_weapon_emit_borrowed=services?services->weapon_emit_borrowed:NULL;
    s->player_weapon_sound=services?services->weapon_sound:NULL;
    s->player_weapon_context=services?services->weapon_sound_context:NULL;
    s->player_weapon_effects=services?services->effects:NULL;
    s->player_weapon_sparks=services?services->sparks:NULL;
    s->player_weapon_effect=services?services->weapon_effect:NULL;
    s->player_retire_reload_casing=services?services->retire_reload_casing:NULL;
    s->system.pad_on=pad_on; s->system.pad_ps=pad_press;
    s->system.pad_dx=pad_dx; s->system.pad_ax=pad_ax;
    if (services) {
        s->system.pad_dy=services->pad_dy; s->system.pad_ay=services->pad_ay;
        s->system.gm_mode=services->game_mode;
        s->system.eor_ct=services->effect_frame;
        s->player_scope_camera=services->scope_camera;
        s->player_scope_points=services->point_flags;
        s->player_scope_vibration=services->scope_vibration;
        if (services->point_flags) s->system.pt_flg=*services->point_flags;
        if (services->scope_effect_flags) s->system.ef_flg=*services->scope_effect_flags;
    }
    s->system.st_flg=*system_flags; s->system.gm_flg=*game_flags;
    s->effect_camera.ncut=(int)room->camera.cut_index;
    s->player_resource=resource;
    s->shoulder_aim=services && services->shoulder.aim ? &services->shoulder : NULL;
    s->classic_auto_aim=services && services->classic_auto_aim && !s->shoulder_aim && !s->recorded_demo;
    if (s->shoulder_aim) {
        /* Cancel a previous weapon lock when switching while raised. The
         * independent quick-turn cursor is never admitted to this mode. */
        if ((p->flg&0x100000u) && !(p->flg&0x4000000u)) {
            p->flg&=~0x100000u;
            p->stflg&=~0x800u;
            s->player_expansion->yrct=0;
        }
        if (services->weapon_flags&0x800u) {
            PP_WORK *arms=recvx_actor_player_pouch_work(s);
            arms->arm_dr=arms->arm_dl=0;
        }
        s->system.pad_ps&=~0x80u;
        p->wax=p->waxp=(short)s->shoulder_aim->pitch;
    }
    s->crossbow_triple=services && services->crossbow_triple;
    const int result=recvx_actor_source_player_firearm(s,services && services->manual_reload,
        services ? services->held_fire_weapon : 0u);
    s->crossbow_triple=0;
    s->classic_auto_aim=0;
    s->shoulder_aim=NULL;
    s->player_resource=NULL;
    /* act_wre clears directional Pad on its final frame. Publish this source
     * write with the action: next bhSetPad must see the consumed Pad, or a
     * held backward input skips act_bak entry and retains the gun foot lock. */
    if (services) {
        services->pad_on=s->system.pad_on;
        if (services->point_flags) *services->point_flags=s->system.pt_flg;
        if (services->scope_effect_flags) *services->scope_effect_flags=s->system.ef_flg;
    }
    s->player_scope_camera=NULL;
    s->player_scope_points=NULL;
    s->player_scope_vibration=NULL;
    s->player_event_flags=NULL;s->player_event_flag_count=0;
    s->player_inventory=NULL;
    s->player_inventory_check_flags=0;
    s->player_weapon_action_flags=NULL;s->player_weapon_action_mode=NULL;
    s->player_weapon_action_node_flags=NULL;s->player_weapon_action_context=NULL;
    s->player_weapon_emit=NULL;s->player_weapon_emit_borrowed=NULL;
    s->player_weapon_sound=NULL;s->player_weapon_context=NULL;
    s->player_weapon_effects=NULL;s->player_weapon_sparks=NULL;
    s->player_weapon_effect=NULL;s->player_retire_reload_casing=NULL;
    /* Publish source writes before reporting a rejected service. Inventory,
     * effects and PP_WORK may already have advanced at that exact call site. */
    action->flags=p->flg; action->status=p->stflg; action->speed=p->spd;
    action->radius_padding=s->player_expansion->arp;
    action->turn_target_y=p->ayp; action->turn_ticks=s->player_expansion->yrct;
    memcpy(&action->expansion_flags,p->exp1,sizeof(action->expansion_flags));
    actor->flags2=p->flg2; memcpy(actor->mode,&p->mode0,4);
    actor->frame_mode=p->frm_mode;
    actor->motion_number=p->mtn_no; actor->frame=p->frm_no; actor->motion_add=p->mtn_add;
    actor->motion_mode=p->mtn_md; actor->interpolation_rate=p->hokan_rate; actor->interpolation_count=p->hokan_count;
    actor->counters[0]=p->ct0;actor->counters[1]=p->ct1;
    actor->counters[2]=p->ct2;actor->counters[3]=p->ct3;
    attack->attack_flags=p->at_flg; attack->angle_x=p->wax; attack->target_x=p->waxp;
    attack->interpolation_backup=p->hokan_ctbak;
    *system_flags=s->system.st_flg; *game_flags=s->system.gm_flg; *yaw=p->ay;
    for(unsigned i=0;i<room->enemy_pool_count;++i) {
        room->enemy_state[i].flags=s->actors[i].flg;
        room->enemy_state[i].status_flags=s->actors[i].stflg;
        memcpy(room->actor_state[i].damage,s->actors[i].dam,sizeof(room->actor_state[i].damage));
        room->actor_state[i].combo_flags=s->actors[i].comb_flg;
    }
    if (result) {
        fprintf(stderr,"Native boundary failure: boundary=player.firearm.source dependency=%s caller=%s stage=%u room=%u generation=%llu weapon=%d mode=%u/%u/%u/%u motion=%u frame=%d pad=0x%08x "
            "flag=0x%x flags=0x%x status=0x%08x type=%u result=%d reason=%s\n",
            s->failure?s->failure:"player.firearm.source-binding",
            p->mode2==69?"bhCPM2_act_atk":"bhCPM1_act_atk",
            (unsigned)(uint8_t)s->system.stg_no,(unsigned)(uint8_t)s->system.rom_no,(unsigned long long)s->room_generation,
            p->wpnr_no,p->mode0,p->mode1,p->mode2,p->mode3,p->mtn_no,p->frm_no,pad_on,
            pad_on&0x110u,pad_press&0x110u,(unsigned)p->at_flg,
            (unsigned)(services && services->shoulder.aim),result,
            s->failure?s->failure:"player.firearm.source-binding");
        if(error && error_size)snprintf(error,error_size,"%s",s->failure?s->failure:"player.firearm.source-binding");
        return result==RECVX_ACTOR_SOURCE_INVALID?RECVX_ROOM_BAD_MODEL:RECVX_ROOM_REQUIRED;
    }
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_player_pouch(RecvxRoomRuntimeView *room,
    const RecvxRoomActorState *actor,const RecvxPlayerActionWork *action,
    RecvxPlayerResource *resource,uint32_t pad_on,unsigned char *head,
    RecvxPlayerPouchState *view,char *error,size_t error_size)
{
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!actor || !action || !resource || !head || !view || !resource->model_count)
        return require_owner(error,error_size,"player.pouch.adapter: input owner required");
    if(recvx_room_actor_graph_validate(room,owner,error,error_size) ||
        require_player_head(owner, head, error, error_size) ||
       prepare_player_motion_owner(owner,actor,error,error_size))return RECVX_ROOM_REQUIRED;
    RecvxPlayerModel *body=&resource->models[0];
    if(!body->pose || !body->work || body->model.object_count!=owner->player_node_count) {
        if(error && error_size)snprintf(error,error_size,"player.pouch.adapter: body model owner changed");
        return RECVX_ROOM_BAD_MODEL;
    }
    RecvxActorSourceState *s=&owner->source;BH_PWORK *p=&s->player;
    memcpy(&p->mode0,actor->mode,4);p->wpnr_no=action->weapon_number;
    p->mtn_no=actor->motion_number;p->frm_no=actor->frame;p->mtn_md=actor->motion_mode;
    p->hokan_count=actor->interpolation_count;p->hokan_rate=actor->interpolation_rate;
    s->system.pad_on=pad_on;
    for(unsigned i=0;i<owner->player_node_count;++i) {
        memcpy(owner->player_nodes[i].ang,body->pose[i].angles,12);
        memcpy(owner->player_nodes[i].pos,body->pose[i].position,12);
        owner->player_model_work[i].flg=body->work[i].flags;
    }
    const int result=recvx_actor_source_player_pouch(s);
    for(unsigned i=0;i<owner->player_node_count;++i) {
        memcpy(body->pose[i].angles,owner->player_nodes[i].ang,12);
        body->work[i].flags=owner->player_model_work[i].flg;
    }
    const PP_WORK *pp=recvx_actor_player_pouch_work(s);
    *view=(RecvxPlayerPouchState){pp->mode,pp->arm_dl,pp->arm_dr,pp->arm_al,pp->arm_ar};
    if(result && error && error_size)snprintf(error,error_size,"%s",s->failure?s->failure:"player.firearm.pouch-pose");
    return result?(result==RECVX_ACTOR_SOURCE_INVALID?RECVX_ROOM_BAD_MODEL:RECVX_ROOM_REQUIRED):RECVX_ROOM_OK;
}

static int import_source_collision(RecvxActorGraphRoomOwner *owner,
    const RecvxRoomCollisionView *view)
{
    if (!owner || !view) return 0;
    for (unsigned group = 0; group < 3; ++group) {
        const uint32_t count = view->counts[group];
        if (count > 65536u || (count && !view->records[group])) return 0;
        ATR_WORK **target = group == 0 ? &owner->source_walls :
            group == 1 ? &owner->source_misc : &owner->source_floors;
        if (!count) continue;
        *target = (ATR_WORK *)calloc(count, sizeof(**target));
        if (!*target) return 0;
        for (uint32_t i = 0; i < count; ++i)
            copy_room_atr(&view->records[group][i], &(*target)[i]);
        if (group == 0) {
            owner->source.room.walp = *target;
            owner->source.room.wal_n = (int)count;
        } else if (group == 1) {
            owner->source.room.etcp = *target;
            owner->source.room.etc_n = (int)count;
        } else {
            owner->source.room.flrp = *target;
            owner->source.room.flr_n = (int)count;
        }
    }
    return 1;
}

static void release_source_collision(RecvxActorGraphRoomOwner *owner)
{
    if (!owner) return;
    /* Ground-query scratch borrows these records; retire before freeing them. */
    owner->source.system.htp = NULL;
    recvx_actor_source_retire_dansa(&owner->source);
    free(owner->source_walls); free(owner->source_misc); free(owner->source_floors);
    owner->source.route_arena_read = NULL;
    free(owner->source_routes.records);
    free(owner->source.room.rutp);
    owner->source_walls = owner->source_misc = owner->source_floors = NULL;
    owner->source_routes = (RecvxRoomRouteView){0};
}

/* bhSetRoom retains rutp inside the complete RDX allocation. The retail
 * bhCheckRoute loads six words even when the unsigned transition exceeds
 * rut_n. The adjacent transition matrix and selected camera words are
 * immutable for the lifetime of the same room binding.
 * lkno is also immutable when lkflg==0: the original camera only calls its
 * lock resolver for nonzero lkflg. Other lock/pointer aliases stay required. */
static int source_route_arena_read(void *context,unsigned char index,float fields[6])
{
    const RecvxActorGraphRoomOwner *owner=(const RecvxActorGraphRoomOwner *)context;
    const RecvxRoomRuntimeView *room=owner?owner->room_binding:NULL;
    const RecvxRoomResourceView *resource=room?room->resource:NULL;
    if(!owner || !room || !owner->attached || !owner->source.entered ||
       recvx_actor_source_active!=&owner->source || !owner->room_generation ||
       owner->source.room_generation!=owner->room_generation ||
       room->actor_graph_owner!=owner || room->actor_graph_generation!=owner->room_generation ||
       !resource || !resource->data || !fields ||
       owner->source.room.rut_n!=(int)owner->source_routes.count ||
       owner->source.room.ruttp!=owner->source_routes.transitions ||
       index<owner->source_routes.count ||
       resource->root_offset>resource->size || resource->size-resource->root_offset<48u)
        return 0;
    uint32_t route_offset,table_offset;
    memcpy(&route_offset,resource->data+resource->root_offset+40u,sizeof(route_offset));
    memcpy(&table_offset,resource->data+resource->root_offset+44u,sizeof(table_offset));
    if(resource->counts[10]!=owner->source_routes.count || table_offset>resource->size ||
       owner->source_routes.transitions!=resource->data+table_offset) return 0;
    const size_t read=(size_t)route_offset+(size_t)index*36u+8u;
    if(read>resource->size || resource->size-read<24u) return 0;
    const size_t count=owner->source_routes.count;
    const size_t bytes=owner->source_routes.transition_bytes;
    if(bytes!=count*count || bytes>resource->size-table_offset) return 0;
    if(read>=table_offset && read-table_offset<bytes) {
        /* The RDX offsets must describe consecutive arrays. Admit only a
         * complete six-word span within the bound, read-only byte matrix. */
        const size_t offset=read-table_offset;
        if(index!=UINT8_MAX || (size_t)route_offset+count*36u!=table_offset ||
           bytes-offset<24u || (read&3u) ||
           (resource->event_camera_count && (size_t)table_offset+bytes>resource->event_camera_offset))
            return 0;
        for(unsigned i=0;i<6u;++i) {
            uint32_t word;
            memcpy(&word,owner->source_routes.transitions+offset+4u*i,sizeof(word));
            /* EE scalar inputs have no IEEE NaNs. Preserve the sign when
             * mapping exponent 255 to finite range and flushing subnormals. */
            const uint32_t exponent=word&0x7f800000u;
            if(!exponent)word&=0x80000000u;
            else if(exponent==0x7f800000u)word=(word&0x80000000u)|0x7f7fffffu;
            memcpy(&fields[i],&word,sizeof(word));
        }
        return 1;
    }
    if(read<resource->event_camera_offset) return 0;
    const size_t relative=read-resource->event_camera_offset;
    const size_t camera=relative/0x808u,local=relative%0x808u;
    if(camera>=resource->event_camera_count || local<8u) return 0;
    const size_t key=(local-8u)/0x80u,field=(local-8u)%0x80u;
    /* Physical keyf[16] storage remains allocated beyond keyf_n. The
     * hide/light/fog prefix has no room/camera writer or relocation. */
    if(key>=16u || field<0x18u || field+24u>0x58u || (field&3u)) return 0;
    if(field+24u>0x54u) {
        /* This span reaches lkflg/lkno. Never read the immutable disk lkno
         * when bhGetEvtCamLockPosition may have changed the live value. */
        uint16_t lock_flags;
        const size_t key_base=read-field;
        memcpy(&lock_flags,resource->data+key_base+0x54u,sizeof(lock_flags));
        if(lock_flags) return 0;
    }
    memcpy(fields,resource->data+read,24u);
    return 1;
}

/* Some flat route maps use the spawn plane while all floor contacts use
 * a slightly raised ground plane. Keep both endpoints in the actor view.
 * Never broaden multilevel maps or change the immutable RDX records. */
static void align_flat_route_floor(RecvxActorSourceState *source)
{
    const float ground = source->room.grand[2];
    if (!(ground > 0.0f && ground <= 0.1f) || !source->room.flr_n) return;
    for (int i = 0; i < source->room.flr_n; ++i) {
        const ATR_WORK *floor = &source->room.flrp[i];
        if (floor->flr_no != 0 || floor->py != ground || floor->h != 0.0f) return;
    }
    for (int i = 0; i < source->room.rut_n; ++i) {
        const ATR_WORK *route = &source->room.rutp[i];
        if (route->type != 10u || route->flr_no != 0 || route->py != 0.0f || route->h != 0.0f) return;
    }
    for (int i = 0; i < source->room.rut_n; ++i)
        source->room.rutp[i].h = ground;
}

static int import_source_routes(RecvxActorGraphRoomOwner *owner,
    const RecvxRoomResourceView *resource)
{
    if (!owner || !resource || !resource->data) return 0;
    const uint32_t count = resource->counts[10];
    if (!count) return 1;
    RecvxRoomCollisionRecord *records = (RecvxRoomCollisionRecord *)calloc(
        count, sizeof(*records));
    if (!records) return 0;
    char error[96] = {0};
    if (recvx_room_bind_routes(resource, records, count, &owner->source_routes,
                               error, sizeof(error))) {
        free(records);
        owner->source_routes = (RecvxRoomRouteView){0};
        return 0;
    }
    owner->source.room.rut_n = (int)owner->source_routes.count;
    owner->source.room.ruttp = (unsigned char *)owner->source_routes.transitions;
    owner->source.room.rutp = (ATR_WORK *)calloc(count, sizeof(ATR_WORK));
    if (!owner->source.room.rutp) return 0;
    for (uint32_t i = 0; i < count; ++i)
        copy_room_atr(&owner->source_routes.records[i], &owner->source.room.rutp[i]);
    align_flat_route_floor(&owner->source);
    return 1;
}

static void project_source_actor(const BH_PWORK *source, RecvxRoomActorState *state,
    const RecvxRoomMotionBank *room_bank, uint32_t slot);
static int project_source_model_work(RecvxRoomRuntimeView *room,
    RecvxActorGraphRoomOwner *owner, unsigned slot,
    char *error, size_t error_size);

typedef struct RecvxRoomBridgeMotion {
    NJS_MDATA2_MOD *mdata;
    unsigned nbFrame;
} RecvxRoomBridgeMotion;

typedef struct RecvxRoomMotionBridgeSlot {
    RecvxRoomBridgeMotion motion;
    NJS_MDATA2_MOD *channels;
    unsigned char *payload;
    size_t payload_size;
    unsigned channel_count;
} RecvxRoomMotionBridgeSlot;

typedef struct RecvxRoomMotionBridge {
    MN_WORK bank[RECVX_ROOM_MOTION_SLOTS];
    RecvxRoomMotionBridgeSlot slots[RECVX_ROOM_MOTION_SLOTS];
} RecvxRoomMotionBridge;

static uint32_t bridge_word(const unsigned char *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 |
        (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void release_motion_bridge(RecvxRoomMotionBridge *bridge)
{
    if (!bridge) return;
    for (unsigned slot = 0; slot < RECVX_ROOM_MOTION_SLOTS; ++slot) {
        RecvxRoomMotionBridgeSlot *dst = &bridge->slots[slot];
        free(dst->channels);
        free(dst->payload);
    }
    free(bridge);
}

/* Native pointer header replaces the twelve-byte PS2 NJS_MOTION disk header.
 * It belongs to this bridge slot; immutable MTN bytes are never relocated. */
static int bridge_motion_attribute(const RecvxRoomMotionWork *raw,
    RecvxRoomMotionBridgeSlot *dst, unsigned char *dat_topP, unsigned short **attribute)
{
    const uint32_t offset = raw->attributes_offset;
    const size_t bytes = (size_t)raw->frame_count * 2u;
    if (offset > dst->payload_size || bytes > dst->payload_size - offset ||
        offset % 2u) return 0;
    *attribute = (unsigned short *)(dat_topP + offset);
    return 1;
}

static uint32_t bridge_motion_channel_offset(const RecvxRoomMotionWork *raw,
    unsigned object, unsigned channel)
{
    /* The import admission bounded the complete object table before any write. */
    return bridge_word(raw->data + 16u + raw->tracks_offset +
        (size_t)object * 8u + (size_t)channel * 4u);
}

static int bridge_motion_channel(const RecvxRoomMotionWork *raw,
    RecvxRoomMotionBridgeSlot *dst, unsigned char *dat_topP, unsigned object, unsigned channel, void **target)
{
    const uint32_t offset = bridge_motion_channel_offset(raw, object, channel);
    const size_t bytes = (size_t)raw->frame_count * (channel ? 6u : 12u);
    if (offset > dst->payload_size || bytes > dst->payload_size - offset ||
        offset % (channel ? 2u : 4u)) return 0;
    *target = dat_topP + offset;
    return 1;
}

#include "room_mnb_bridge.inc"

static int import_motion_bridge_slot(const RecvxRoomMotionWork *raw,
    MN_WORK *work, RecvxRoomMotionBridgeSlot *dst)
{
    if (!raw || !raw->data || raw->size < 16 || !raw->object_count || raw->object_count > 64u ||
        raw->frame_count > 32767u || !raw->frame_count) return 0;
    const unsigned char *payload = raw->data + 16;
    if (raw->tracks_offset > raw->size - 16u ||
        raw->object_count > (raw->size - 16u - raw->tracks_offset) / 8u) return 0;
    dst->channel_count = raw->object_count;
    dst->motion.nbFrame = raw->frame_count;
    dst->payload_size = raw->size - 16u;
    dst->payload = (unsigned char *)malloc(dst->payload_size);
    dst->channels = (NJS_MDATA2_MOD *)calloc(raw->object_count, sizeof(*dst->channels));
    if (!dst->payload || !dst->channels) return 0;
    /* Preserve original channel aliasing and all physically present bytes.
     * Do not fabricate a frame-zero tail or alter the source clip length. */
    memcpy(dst->payload, payload, dst->payload_size);
    return source_bhMnbBinRealizeBridge(raw, work, dst);
}

static RecvxRoomMotionBridge *create_motion_bridge(const RecvxRoomMotionBank *bank)
{
    RecvxRoomMotionBridge *bridge = (RecvxRoomMotionBridge *)calloc(1, sizeof(*bridge));
    if (!bridge) return NULL;
    if (!bank) return bridge;
    const unsigned count = bank->slot_count < RECVX_ROOM_MOTION_SLOTS ?
        bank->slot_count : RECVX_ROOM_MOTION_SLOTS;
    for (unsigned slot = 0; slot < count; ++slot) {
        if (!bank->slots[slot].data) continue;
        if (!import_motion_bridge_slot(&bank->slots[slot], &bridge->bank[slot],
                                       &bridge->slots[slot])) {
            release_motion_bridge(bridge);
            return NULL;
        }
    }
    return bridge;
}

static int bridge_motion_span(const RecvxRoomMotionBridge *bridge,
    const MN_WORK *motion, const unsigned char **data, size_t *size)
{
    if (!bridge) return 0;
    const uintptr_t address = (uintptr_t)motion, base = (uintptr_t)bridge->bank;
    if (address < base || address - base >= sizeof(bridge->bank) ||
        (address - base) % sizeof(MN_WORK)) return 0;
    const size_t slot = (address - base) / sizeof(MN_WORK);
    if (motion->md2P != bridge->slots[slot].channels ||
        bridge->slots[slot].motion.mdata != motion->md2P ||
        bridge->slots[slot].motion.nbFrame != motion->frm_num ||
        motion->obj_num != bridge->slots[slot].channel_count) return 0;
    *data = bridge->slots[slot].payload;
    *size = bridge->slots[slot].payload_size;
    return *data && *size;
}

static int staged_motion_span(void *context, const MN_WORK *motion,
    const unsigned char **data, size_t *size)
{
    const RecvxActorGraphRoomOwner *owner = context;
    if (!owner || owner->source.service_context != owner) return 0;
    if (bridge_motion_span(owner->source_motion_bridge, motion, data, size) ||
        bridge_motion_span(owner->player_motion_bridge, motion, data, size) ||
        bridge_motion_span(owner->player_previous_motion_bridge, motion, data, size) ||
        bridge_motion_span(owner->player_reset_motion_bridge, motion, data, size) ||
        bridge_motion_span(owner->egg_motion_bridge, motion, data, size)) return 1;
    for (unsigned i = 0; i < RECVX_ROOM_RUNTIME_MAX_ENEMIES; ++i)
        if (bridge_motion_span(owner->enemy_motion_bridges[i], motion, data, size)) return 1;
    return 0;
}

static int fail(char *error, size_t size, const char *message)
{
    if (error && size) snprintf(error, size, "%s", message);
    return RECVX_ROOM_BAD_MODEL;
}

static int require_owner(char *error, size_t size, const char *message)
{
    if (error && size) snprintf(error, size, "%s", message);
    return RECVX_ROOM_REQUIRED;
}

static void release_nodes(RecvxActorGraphRoomOwner *owner)
{
    for (unsigned i = 0; i < RECVX_ROOM_RUNTIME_MAX_ENEMIES; ++i) {
        for (unsigned model = 0; model < RECVX_ROOM_ENEMY_MAX_MODELS; ++model) {
            free(owner->material_data[i][model]);
            free(owner->materials[i][model]);
            owner->material_data[i][model] = NULL;
            owner->materials[i][model] = NULL;
            free(owner->model_nodes[i][model]);
            free(owner->model_works[i][model]);
            free(owner->model_poses[i][model]);
            owner->model_nodes[i][model] = NULL;
            owner->model_works[i][model] = NULL;
            owner->model_poses[i][model] = NULL;
            owner->model_node_counts[i][model] = 0;
            memset(&owner->model_blocks[i][model], 0, sizeof(owner->model_blocks[i][model]));
            owner->model_textures[i][model] = NULL;
        }
        owner->nodes[i] = NULL;
        owner->model_work[i] = NULL;
        owner->model_pose[i] = NULL;
        owner->node_counts[i] = 0;
        owner->model_slot_generation[i] = 0;
    }
    for (unsigned i = 0; i < RECVX_ROOM_RUNTIME_MAX_ENEMIES; ++i) {
        release_motion_bridge(owner->enemy_motion_bridges[i]);
        owner->enemy_motion_bridges[i] = NULL;
        owner->enemy_motion_banks[i] = NULL;
        owner->enemy_motions[i] = NULL;
    }
    release_motion_bridge(owner->player_motion_bridge);
    release_motion_bridge(owner->player_previous_motion_bridge);
    release_motion_bridge(owner->player_reset_motion_bridge);
    free(owner->player_reset_motion_snapshot);
    owner->player_reset_motion_bridge = NULL;
    owner->player_reset_motion = NULL;
    owner->player_reset_motion_bank = NULL;
    owner->player_reset_motion_snapshot = NULL;
    free(owner->player_motion_snapshot);
    free(owner->player_previous_motion_snapshot);
    owner->player_previous_motion_bridge = NULL;
    owner->player_previous_motion = NULL;
    owner->player_motion_bank = owner->player_previous_motion_bank = NULL;
    owner->player_motion_snapshot = owner->player_previous_motion_snapshot = NULL;
    memset(owner->egg_draw,0,sizeof(owner->egg_draw));
    memset(owner->giant_spider_baby_draw,0,sizeof(owner->giant_spider_baby_draw));
    release_motion_bridge(owner->egg_motion_bridge);owner->egg_motion_bridge=NULL;
    owner->source.egg_motion=NULL;owner->source.egg_motion_count=0;
    for(unsigned i=0;i<2u;++i) {
        free(owner->egg_nodes[i]);free(owner->egg_work[i]);
        owner->egg_nodes[i]=NULL;owner->egg_work[i]=NULL;
        memset(&owner->source.player.mdl[6u+i],0,sizeof(ML_WORK));
    }
    free(owner->player_nodes);
    free(owner->player_model_work);
    owner->player_motion_bridge = NULL;
    owner->player_motion = NULL;
    owner->player_nodes = NULL;
    owner->player_model_work = NULL;
    owner->player_node_count = 0;
    owner->player_texture_resource=NULL;
    owner->source.head_texture_resource=NULL;
    memset(owner->source.player.txp,0,sizeof(owner->source.player.txp));
    owner->source.player.mdl[0].texP=NULL;
    /* EXP0/head belong to the session arena; revoke borrows after retirement. */
    owner->source.player.exp3 = NULL;
    owner->player_etc_workspace = NULL;
    owner->source.player.exp0 = NULL;
    owner->source.player_expansion = NULL;
    owner->player_expansion = NULL;
    owner->source.player.exp1 = NULL;
    owner->player_head_workspace = NULL;
    _aligned_free(owner->morph_buffer);
    owner->morph_buffer = NULL;
    owner->morph_capacity = 0;
    owner->player_bound = 0;
    owner->player_stair_active=0;
    owner->player_reset_entry_bank=NULL;
}

/* This is native session work, not serialized room data. Verify every
 * source scalar before borrowing it instead of maintaining a second EXP0. */
#define PLAYER_EXP_FIELDS(X) \
    X(int,wpntp,0x00) X(int,yrct,0x04) X(int,kdn_fr,0x08) X(float,kdn_py,0x0c) \
    X(float,rtspd,0x10) X(int,dmlvl,0x14) X(int,dm_ct,0x18) X(float,arn,0x1c) X(float,arp,0x20) \
    X(float,fpx,0x24) X(float,fpy,0x28) X(float,fpz,0x2c) X(float,bpx,0x30) X(float,bpy,0x34) X(float,bpz,0x38) \
    X(float,bpxb,0x3c) X(float,bpyb,0x40) X(float,bpzb,0x44) X(float,spx,0x48) X(float,spy,0x4c) X(float,spz,0x50) \
    X(float,spxn,0x54) X(float,spyn,0x58) X(float,spzn,0x5c) X(float,plx,0x60) X(float,ply,0x64) X(float,plz,0x68) \
    X(float,nlxb,0x6c) X(float,nlyb,0x70) X(float,nlzb,0x74) X(int,scp_ct,0x78)
_Static_assert(sizeof(int) == 4 && sizeof(float) == 4, "source EXP_WORK scalar widths");
_Static_assert(sizeof(EXP_WORK) == 0x7c && _Alignof(EXP_WORK) == 4, "source EXP_WORK scalar extent/alignment");
#define ASSERT_PLAYER_EXP_FIELD(type, field, offset) \
    _Static_assert(offsetof(EXP_WORK, field) == offset && sizeof(((EXP_WORK *)0)->field) == 4, "source EXP_WORK " #field " layout"); \
    _Static_assert(_Generic(&((EXP_WORK *)0)->field, type *: 1, default: 0), "source EXP_WORK " #field " type");
PLAYER_EXP_FIELDS(ASSERT_PLAYER_EXP_FIELD)
#undef ASSERT_PLAYER_EXP_FIELD
#undef PLAYER_EXP_FIELDS

/* A Player128 object borrows the saved player's table, including across
 * a weapon rebuild at the same native address. Move only live aliases
 * before releasing the old bridge. Object and player poses are untouched. */
static void rebind_object_player_motion(RecvxActorGraphRoomOwner *owner,
    MN_WORK *replacement, const RecvxRoomMotionBank *bank)
{
    RecvxRoomRuntimeView *room = owner->room_binding;
    MN_WORK *old = owner->player_previous_motion;
    if (!old || !room || !owner->attached) return;
    for (unsigned i = 4; i < room->object_count && i < 128u; ++i) {
        O_WRK *work = &owner->source.objects[i];
        if (work->mnwP != old && work->mnwPb != old) continue;
        RecvxRoomActorState *view = room->object_motion_state && i < room->object_motion_capacity ?
            &room->object_motion_state[i] : NULL;
        if (work->mnwP == old) {
            work->mnwP = replacement;
            if (view && view->motion_bank == owner->player_previous_motion_bank)
                view->motion_bank = bank;
        }
        if (work->mnwPb == old) {
            work->mnwPb = replacement;
            if (view && view->previous_motion_bank == owner->player_previous_motion_bank)
                view->previous_motion_bank = bank;
        }
    }
}

static int refresh_player_motion(const RecvxRoomMotionBank *bank,
    const RecvxRoomMotionBank **identity, RecvxRoomMotionBank **snapshot,
    void **storage, MN_WORK **motion, RecvxActorGraphRoomOwner *saved_owner)
{
    if (!bank || bank->slot_count > RECVX_ROOM_MOTION_SLOTS) return 0;
    if (*storage && *identity == bank && *snapshot &&
        !memcmp(*snapshot, bank, sizeof(*bank))) return 1;
    RecvxRoomMotionBridge *candidate = create_motion_bridge(bank);
    RecvxRoomMotionBank *copy = malloc(sizeof(*bank));
    if (!candidate || !copy) {
        release_motion_bridge(candidate); free(copy); return 0;
    }
    memcpy(copy, bank, sizeof(*bank));
    if (saved_owner) rebind_object_player_motion(saved_owner, candidate->bank, bank);
    release_motion_bridge(*storage); free(*snapshot);
    *storage = candidate; *motion = candidate->bank;
    *snapshot = copy; *identity = bank;
    return 1;
}

static int player_reset_entry_matches(const RecvxActorGraphRoomOwner *owner,
    const RecvxRoomActorState *actor)
{
    return owner->player_reset_entry_bank &&
        actor->motion_bank==owner->player_reset_entry_bank &&
        actor->motion_number==owner->player_reset_entry_motion &&
        actor->frame==owner->player_reset_entry_frame &&
        actor->mode[0]==1u && !actor->mode[1] && !actor->mode[2] && !actor->mode[3];
}

int recvx_room_actor_graph_player_texture_bind(RecvxActorGraphRoomOwner *owner,
    const RecvxPlayerResource *resource,int reset)
{
    const RecvxPlayerResource *canonical=resource?resource->texture_owner:NULL;
    if(!owner || !canonical || canonical->texture_owner!=canonical ||
        !canonical->model_count || canonical->model_count>16u || (reset!=0 && reset!=1))return RECVX_ROOM_REQUIRED;
    BH_PWORK *p=&owner->source.player;
    if(owner->player_texture_resource && owner->player_texture_resource!=canonical)return RECVX_ROOM_REQUIRED;
    if(!owner->player_texture_resource) {
        owner->player_texture_resource=canonical;
        owner->source.head_texture_resource=canonical;
        for(unsigned i=0;i<16u;++i)p->txp[i]=(NJS_TEXLIST*)recvx_player_texture_list(canonical,i);
        p->mdl[0].texP=p->txp[0];
    }
    for(unsigned i=0;i<16u;++i)
        if(p->txp[i]!=(NJS_TEXLIST*)recvx_player_texture_list(canonical,i))return RECVX_ROOM_REQUIRED;
    /* Room source projection can revoke this derived borrow while the same
     * session texture owner survives. Rebind only that exact checked resource;
     * do not reset blink selection or a retained Game failure prefix. */
    if(owner->source.head_texture_resource && owner->source.head_texture_resource!=canonical)
        return RECVX_ROOM_REQUIRED;
    owner->source.head_texture_resource=canonical;
    if(reset)p->mdl[0].texP=p->txp[0];
    unsigned first,count;
    return recvx_player_texture_view(canonical,p->mdl[0].texP,&first,&count);
}

/* Only the checked post-GPU profile retirement revokes this borrow.
 * Partial failures before that point keep the original texture identity. */
int recvx_room_actor_graph_player_texture_unbind(RecvxActorGraphRoomOwner *owner,
    const RecvxPlayerResource *resource)
{
    if(!owner || !resource || owner->attached || owner->room_binding || owner->source.entered ||
        recvx_actor_source_active || (owner->player_texture_resource &&
        owner->player_texture_resource!=resource))return RECVX_ROOM_REQUIRED;
    owner->player_texture_resource=NULL;owner->source.head_texture_resource=NULL;
    memset(owner->source.player.txp,0,sizeof(owner->source.player.txp));
    owner->source.player.mdl[0].texP=NULL;
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_player_texture_view(const RecvxActorGraphRoomOwner *owner,
    const RecvxPlayerResource *resource,unsigned model,unsigned *first,unsigned *count)
{
    if(!owner || !resource || !owner->source_initialized || owner->source.entered ||
        owner->player_texture_resource!=resource || owner->source.head_texture_resource!=resource ||
        resource->texture_owner!=resource)return RECVX_ROOM_REQUIRED;
    const void *list=model?recvx_player_texture_list(resource,model):owner->source.player.mdl[0].texP;
    return recvx_player_texture_view(resource,list,first,count);
}

/* Convert only the already-authored preorder. No sequential-node guess or
 * second hierarchy owner: links borrow this exact native node allocation. */
static void publish_node_links(NJS_CNK_OBJECT *nodes, const RecvxRoomObjectPose *pose, unsigned count)
{
    for(unsigned i=0;i<count;++i) {
        nodes[i].child=pose[i].child==UINT32_MAX?NULL:&nodes[pose[i].child];
        nodes[i].sibling=pose[i].sibling==UINT32_MAX?NULL:&nodes[pose[i].sibling];
    }
}

static int validate_node_links(const NJS_CNK_OBJECT *nodes, const RecvxRoomObjectPose *pose,
    unsigned count, char *error, size_t error_size)
{
    unsigned pending[256], depth=0;
    if(!nodes || !pose || !count || count>256u)
        return require_owner(error,error_size,"model topology storage required");
    for(unsigned i=0;i<count;++i) {
        if(pose[i].sibling!=UINT32_MAX) {
            if(pose[i].sibling<=i || pose[i].sibling>=count || depth>=256u)
                return fail(error,error_size,"model topology sibling invalid");
            pending[depth++]=pose[i].sibling;
        }
        unsigned next=UINT32_MAX;
        if(pose[i].child!=UINT32_MAX)next=pose[i].child;
        else if(depth)next=pending[--depth];
        if(next!=(i+1u<count?i+1u:UINT32_MAX))
            return fail(error,error_size,"model topology preorder invalid");
    }
    if(depth)return fail(error,error_size,"model topology stack invalid");
    return RECVX_ROOM_OK;
}

static int bind_node_links(NJS_CNK_OBJECT *nodes, const RecvxRoomObjectPose *pose,
    unsigned count, char *error, size_t error_size)
{
    const int result=validate_node_links(nodes,pose,count,error,error_size);
    if(!result)publish_node_links(nodes,pose,count);
    return result;
}

static void publish_player_pose(RecvxActorGraphRoomOwner *owner, const RecvxRoomObjectPose *pose,
    const RecvxRoomObjectWork *work)
{
    for (uint32_t i = 0; i < owner->player_node_count; ++i) {
        memcpy(owner->player_nodes[i].pos, pose[i].position, 12);
        memcpy(owner->player_nodes[i].ang, pose[i].angles, 12);
        owner->player_model_work[i].flg = work[i].flags;
        memcpy(owner->player_model_work[i].mtx, work[i].matrix, 64);
    }
}

static int bind_player_source(RecvxActorGraphRoomOwner *owner,
    const RecvxActorGraphFrameInput *input, char *error, size_t error_size)
{
    if (!owner || owner->source.wall_response_pending || !input || !input->player_actor || !input->player_entity ||
        !input->player_pose || !input->player_work || !input->player_hp ||
        !input->player_status_flags || !input->player_attack_flags ||
        !input->player_push_count || !input->player_action || !input->player_collision ||
        !input->player_expansion_workspace || !input->player_head_workspace ||
        !input->player_etc_workspace || input->player_etc_workspace_size < 32768u ||
        input->player_workspace_size < 0x7cu || !input->player_node_count ||
        input->player_node_count > 256u)
        return require_owner(error, error_size, "actor graph complete player owner required");
    /* Original head consumers use int/short/float accesses. Validate native
     * alignment before borrowing; never copy into a second gameplay owner. */
    if ((uintptr_t)input->player_head_workspace % sizeof(uint32_t) ||
        (uintptr_t)input->player_expansion_workspace % _Alignof(EXP_WORK) ||
        (owner->player_expansion &&
            input->player_expansion_workspace != (unsigned char *)owner->player_expansion) ||
        (owner->player_etc_workspace && input->player_etc_workspace != owner->player_etc_workspace) ||
        (owner->player_head_workspace && require_player_head(owner,
            input->player_head_workspace, error, error_size)))
        return require_owner(error, error_size, "player.workspace: aligned stable EXP0/head owners required");
    if (!player_pouch_ready(owner))
        return require_owner(error, error_size, "player.pouch.room-generation: initialization receipt required");
    const RecvxRoomActorState *actor = input->player_actor;
    if(!player_reset_entry_matches(owner,actor))owner->player_reset_entry_bank=NULL;
    const RecvxPlayerActionWork *action = input->player_action;
    const RecvxRoomMotionBank *previous = actor->previous_motion_bank ?
        actor->previous_motion_bank : actor->motion_bank;
    if (*input->player_push_count < SHRT_MIN || *input->player_push_count > SHRT_MAX ||
        !isfinite(input->player_radius) || !isfinite(input->player_height) ||
        input->player_radius <= 1.0f || input->player_height <= 1.0f ||
        (actor->motion_type && actor->motion_type != recvx_player_motion_remap_table()) || action->player_id > 3u)
        return require_owner(error, error_size, "actor graph player scalar owner invalid");
    if(recvx_room_actor_graph_player_texture_bind(owner,input->player_resource,0))
        return require_owner(error,error_size,"player.head.texture-resource-owner");
    if (owner->player_bound && owner->player_node_count != input->player_node_count)
        return fail(error, error_size, "actor graph player source generation changed");
    /* No second importer may overwrite the adopted continuous state. Enemy
     * contact runs against this same original player until stair retirement. */
    if(owner->player_stair_active) {
        if(actor->motion_bank!=owner->player_motion_bank)
            return require_owner(error,error_size,"active stair motion generation changed");
        /* The common player pass and inventory own HP and poison changes
         * between projections. Keep the traversal, event flags and EXP0 live. */
        owner->source.player.hp=*input->player_hp;
        owner->source.player.stflg=(owner->source.player.stflg & ~(unsigned)RECVX_POISON_MASK) |
            (*input->player_status_flags & (unsigned)RECVX_POISON_MASK);
        return RECVX_ROOM_OK;
    }
    if (!owner->player_bound) {
        NJS_CNK_OBJECT *nodes = calloc(input->player_node_count, sizeof(*nodes));
        O_WORK *work = calloc(input->player_node_count, sizeof(*work));
        if (!nodes || !work) {
            free(nodes); free(work);
            return require_owner(error, error_size, "actor graph player model allocation failed");
        }
        owner->player_nodes = nodes; owner->player_model_work = work;
        owner->player_node_count = input->player_node_count;
        owner->player_bound = 1;
    }
    /* Preserve the original donor pointer through Enemy -> Player -> Enemy.
     * The reaction controller validates and restores the original bank. */
    MN_WORK *reaction_bank = NULL;
    if (actor->mode[0] >= 4u && actor->mode[0] <= 6u) {
        for (unsigned i=0; i<owner->source.system.ewk_n; ++i) {
            const BH_PWORK *donor=&owner->source.actors[i];
            if ((donor->id==12u || donor->id==13u || donor->id==14u || donor->id==17u || donor->id==15u || donor->id==22u || donor->id==23u) &&
                (donor->flg&1u) && owner->source.slot_generation[i] &&
                donor->mnwP && donor->mnwP==owner->source.player.mnwP &&
                actor->motion_bank==player_bank_projection(owner,donor->mnwP)) {
                reaction_bank=donor->mnwP;break;
            }
        }
    }
    /* Keep Common24's room table across Event -> Game. Its allocated
     * extent includes the zeroed tail beyond the last disk record. */
    const int room_script=actor->mode[0]==7u && actor->mode[1]==42u &&
        actor->mode[2]==8u && actor->mode[3]<=1u && !actor->counters[0] &&
        !actor->counters[1] && actor->counters[2]==6 && !actor->frame &&
        actor->motion_bank && owner->room_binding &&
        actor->motion_bank==owner->room_binding->motion.room_bank;
    if (room_script && (!owner->source_room_motion ||
        owner->source_room_motion!=owner->source.system.rmthp ||
        owner->source.room_motion_count!=actor->motion_bank->slot_count))
        return require_owner(error,error_size,"player.script-motion.room-owner");
    if ((!reaction_bank && !room_script && !refresh_player_motion(actor->motion_bank, &owner->player_motion_bank,
            &owner->player_motion_snapshot, &owner->player_motion_bridge, &owner->player_motion, NULL)) ||
        !refresh_player_motion(previous, &owner->player_previous_motion_bank,
            &owner->player_previous_motion_snapshot, &owner->player_previous_motion_bridge,
            &owner->player_previous_motion, owner))
        return require_owner(error, error_size, "actor graph player motion bridge required");
    if(bind_node_links(owner->player_nodes,input->player_pose,owner->player_node_count,error,error_size))
        return RECVX_ROOM_REQUIRED;
    publish_player_pose(owner, input->player_pose, input->player_work);
    BH_PWORK *player = &owner->source.player;
    /* Refresh only the fields still owned by the host player adapters.
     * Source-only damage vectors/joints and continuous work survive between
     * Enemy, Player and Effect tasks until this room owner is retired. */
    player->flg = action->flags;
    player->id = actor->id; player->type = actor->type;
    player->flr_no = actor->floor; player->flr_nob = actor->previous_floor;
    player->mdlver = actor->model_version;
    memcpy(&player->px, input->player_entity->position, 12);
    player->ax = input->player_entity->angles[0];
    player->ay = input->player_entity->angles[1];
    player->az = input->player_entity->angles[2];
    memcpy(&player->pxb, actor->previous_position, 12);
    player->axb = actor->previous_angles[0];
    player->ayb = actor->previous_angles[1];
    player->azb = actor->previous_angles[2];
    memcpy(&player->sx, actor->scale, 12);
    memcpy(&player->sxb, actor->previous_scale, 12);
    memcpy(player->clp_jno, actor->clip_nodes, 8);
    player->ct0 = actor->counters[0]; player->ct1 = actor->counters[1];
    player->ct2 = actor->counters[2]; player->ct3 = actor->counters[3];
    player->mode0 = actor->mode[0]; player->mode1 = actor->mode[1];
    player->mode2 = actor->mode[2]; player->mode3 = actor->mode[3];
    player->flg2 = actor->flags2; player->mdflg = input->player_entity->model_flags;
    player->stflg = *input->player_status_flags; player->hp = *input->player_hp;
    if(owner->source.hunter_decapitation.generation && (player->hp>=0 ||
       owner->source.hunter_decapitation.player!=(unsigned)action->player_id))
        memset(&owner->source.hunter_decapitation,0,sizeof(owner->source.hunter_decapitation));
    player->psh_ct = (short)*input->player_push_count;
    player->ar = input->player_radius; player->ah = input->player_height;
    /* player.c::bhSetPlayer uses the body dimensions minus one for contacts;
     * its aox/aoy/aoz offsets are initialized to zero. */
    player->car = player->ar - 1.0f; player->cah = player->ah - 1.0f;
    player->spd = action->speed; player->ayp = action->turn_target_y;
    player->wpnr_no = action->weapon_number; player->at_flg = *input->player_attack_flags;
    player->mdl_no=actor->model_number;
    player->mdl_n = 1; player->mdl[0].obj_num = owner->player_node_count;
    player->mdl[0].objP = owner->player_nodes; player->mdl[0].owP = owner->player_model_work;
    player->mlwP = &player->mdl[0]; player->mbp[0] = owner->player_nodes;
    player->mtx = (float (*)[16])player->mtxbuf;
    memcpy(player->mtx[0], input->player_entity->matrix, 64);
    player->mnwP = room_script ? owner->source_room_motion :
        reaction_bank ? reaction_bank : owner->player_motion;
    player->mnwPb = owner->player_previous_motion;
    player->mtn_no = actor->motion_number; player->frm_no = actor->frame;
    player->mtn_add = actor->motion_add; player->mtn_md = actor->motion_mode;
    player->mtn_tp = (unsigned char *)actor->motion_type;
    player->mtn_attr = actor->motion_attributes; player->frm_mode = actor->frame_mode;
    player->hokan_rate = actor->interpolation_rate; player->hokan_count = actor->interpolation_count;
    memcpy(player->dam, actor->damage, sizeof(player->dam));
    player->comb_timeout = actor->combo_timeout; player->comb_flg = actor->combo_flags;
    owner->player_expansion = (EXP_WORK *)input->player_expansion_workspace;
    source_player_work_bind(player, owner->player_expansion, input->player_head_workspace,
        input->player_etc_workspace);
    owner->player_head_workspace = input->player_head_workspace;
    owner->player_etc_workspace = input->player_etc_workspace;
    owner->source.player_expansion = owner->player_expansion;
    /* Remaining native action/collision writers update their explicit subset
     * on the live owner. Source-only dm_ct/kdn/rtspd/nl/scp fields survive. */
    if (recvx_player_action_workspace_write(input->player_expansion_workspace,
            input->player_workspace_size, action, input->player_collision))
        return require_owner(error, error_size, "actor graph player collision workspace invalid");
    owner->player_expansion->yrct = action->turn_ticks;
    if(bind_egg_models(owner))
        return require_owner(error,error_size,"moth.egg.player-model-bind");
    owner->source.system.plmthp = owner->player_previous_motion;
    owner->source.system.ply_id = action->player_id;
    owner->source.story_reaction_row = input->story_reaction_row;
    owner->source.player_motion_count=room_script ? RECVX_ROOM_MOTION_SLOTS :
        actor->motion_bank ? actor->motion_bank->slot_count : 0u;
    if(recvx_actor_source_player_capsule(&owner->source))
        return require_owner(error,error_size,owner->source.failure?
            owner->source.failure:"actor graph player capsule required");
    return RECVX_ROOM_OK;
}
/* The identity is the actual immutable PS2 TEXLIST header. Source code only
 * passes/compares it; decoding and GPU ownership stay in the existing room map. */
static int model_texture_identity(const RecvxMldBlockView *block, NJS_TEXLIST **texture)
{
    if (!block || !texture || !block->data || block->size < 16u) return 0;
    *texture = NULL;
    if (block->texture_offset == UINT32_MAX) return 1;
    if (block->texture_offset > block->size - 16u ||
        block->size - 16u - block->texture_offset < 8u) return 0;
    *texture = (NJS_TEXLIST *)(void *)(block->data + 16u + block->texture_offset);
    return 1;
}

static void bind_source_model(BH_PWORK *actor, unsigned ordinal,
    NJS_CNK_OBJECT *nodes, O_WORK *work, uint32_t count)
{
    if (!actor || ordinal >= RECVX_ROOM_ENEMY_MAX_MODELS) return;
    actor->mdl[ordinal].obj_num = count;
    actor->mdl[ordinal].objP = nodes;
    actor->mdl[ordinal].owP = work;
    actor->mbp[ordinal] = nodes;
}

/* Fixed RDX placements. Only standing EN01 records with paired EneSetCk
 * and DieCk are eligible. Hidden/dead records keep their own assignments.
 * Model is an identity check, never a request to replace a resource. */
static void assign_hard_zombies(RecvxActorGraphRoomOwner *owner)
{
    static const struct {
        unsigned short room;
        unsigned char record, model, role;
    } placements[] = {
        { 120, 3,  2, RECVX_ZOMBIE_STRONG},
        { 140, 0,  1, RECVX_ZOMBIE_AGILE},
        {1021, 2,  7, RECVX_ZOMBIE_STRONG},
        {1070, 1,  3, RECVX_ZOMBIE_AGILE},
        {1100, 4,  7, RECVX_ZOMBIE_STRONG},
        {1120, 3,  3, RECVX_ZOMBIE_AGILE},
        {2031, 2,  3, RECVX_ZOMBIE_STRONG},
        {3050, 4,  7, RECVX_ZOMBIE_AGILE},
        {3070, 1,  8, RECVX_ZOMBIE_STRONG},
        {3170, 1,  3, RECVX_ZOMBIE_AGILE},
        {3200, 0,  5, RECVX_ZOMBIE_STRONG},
        {4020, 4,  2, RECVX_ZOMBIE_AGILE},
        {6050, 1, 38, RECVX_ZOMBIE_STRONG},
        {6050, 2, 36, RECVX_ZOMBIE_AGILE},
        {7031, 0,  8, RECVX_ZOMBIE_AGILE},
        {7071, 4, 32, RECVX_ZOMBIE_STRONG},
        {7071, 5, 32, RECVX_ZOMBIE_AGILE},
        {7120, 2,  2, RECVX_ZOMBIE_AGILE},
        {7120, 4,  3, RECVX_ZOMBIE_STRONG},
        {7150, 1,  8, RECVX_ZOMBIE_AGILE},
        {7150, 2,  7, RECVX_ZOMBIE_STRONG},
        {7180, 0,  7, RECVX_ZOMBIE_AGILE},
        {7180, 1,  7, RECVX_ZOMBIE_STRONG},
        {7210, 0,  7, RECVX_ZOMBIE_STRONG},
        {7210, 1,  8, RECVX_ZOMBIE_AGILE},
        {7210, 2,  7, RECVX_ZOMBIE_STRONG},
        {8001, 0,  8, RECVX_ZOMBIE_STRONG},
        {8001, 2,  8, RECVX_ZOMBIE_AGILE},
        {9020, 0, 36, RECVX_ZOMBIE_STRONG},
        {9020, 1, 36, RECVX_ZOMBIE_STRONG},
        {9020, 2, 35, RECVX_ZOMBIE_AGILE},
        {9030, 4, 34, RECVX_ZOMBIE_AGILE},
        {9030, 5, 34, RECVX_ZOMBIE_STRONG},
        {9120, 0, 38, RECVX_ZOMBIE_STRONG},
        {9120, 1,  4, RECVX_ZOMBIE_AGILE},
        {9120, 2, 38, RECVX_ZOMBIE_AGILE},
        {9120, 3,  4, RECVX_ZOMBIE_STRONG},
        {9190, 1, 37, RECVX_ZOMBIE_STRONG},
        {9190, 4, 37, RECVX_ZOMBIE_AGILE},
        {9200, 0,  4, RECVX_ZOMBIE_STRONG},
        {9200, 1,  4, RECVX_ZOMBIE_AGILE},
        {9200, 3, 38, RECVX_ZOMBIE_AGILE},
        {9200, 4, 38, RECVX_ZOMBIE_STRONG},
        {9290, 2, 21, RECVX_ZOMBIE_STRONG},
        {9290, 3,  4, RECVX_ZOMBIE_AGILE},
        {9290, 4,  4, RECVX_ZOMBIE_AGILE},
        {9310, 0, 34, RECVX_ZOMBIE_AGILE},
        {9310, 1, 21, RECVX_ZOMBIE_STRONG},
    };
    RecvxActorSourceState *s=&owner->source;
    const RecvxRoomRuntimeView *room=owner->room_binding;
    if(!s->system.hard_story || !room || s->effect_room_case>9u)return;
    const unsigned stage=(unsigned char)s->system.stg_no;
    const unsigned number=(unsigned char)s->system.rom_no;
    if(stage>9u || number>99u)return;
    const unsigned key=stage*1000u+number*10u+s->effect_room_case;
    for(size_t i=0;i<sizeof(placements)/sizeof(placements[0]);++i) {
        const unsigned record=placements[i].record;
        if(placements[i].room!=key || record>=room->enemy_count ||
           !room->actor_source_valid[record])continue;
        const RecvxRoomEntityView *entry=&room->enemies[record];
        const RecvxRoomActorSourceIdentity id=room->actor_source_identity[record];
        if(entry->id!=1u || entry->type!=0u || entry->model_version!=placements[i].model ||
           id.slot>=128u || room->enemy_pool_slot[record]!=id.slot)continue;
        const RecvxActorSourceRef ref={id.room_generation,id.slot_generation,id.slot};
        const BH_PWORK *actor=recvx_actor_source_resolve(s,ref);
        RecvxZombieSourceExpansion *work=&s->zombie[id.slot];
        if(!actor || actor->id!=1u || (actor->flg&0x80u) ||
           work->owner_generation!=id.slot_generation || actor->exp0!=work->scalar.bytes)continue;
        work->hard_role=placements[i].role;
        fprintf(stderr,"Hard zombie: room=%04u record=%u model=%u slot=%u generation=%llu epoch=%llu role=%s\n",
            key,record,(unsigned)entry->model_version,(unsigned)id.slot,
            (unsigned long long)id.room_generation,(unsigned long long)id.slot_generation,
            work->hard_role==RECVX_ZOMBIE_STRONG ? "strong" : "agile");
    }
}

static int initialize_source_actors(RecvxActorGraphRoomOwner *owner,
    char *error, size_t error_size)
{
    if (!owner) return RECVX_ROOM_BAD_ARGUMENT;
    if (owner->actors_initialized) return RECVX_ROOM_OK;
    /* bhEne01_Init allocates linked body/parts and grows the source actor pool.
     * Scan the whole bounded pool rather than only the authored prefix so the
     * newly-created ID1 body receives its own exp0 before the first Move. */
    for (unsigned slot = 0; slot < 128u; ++slot) {
        BH_PWORK *actor = &owner->source.actors[slot];
        if (!(actor->flg & 1u) || (actor->id != 1u && actor->id != 4u) || owner->actor_init_done[slot]) continue;
        const RecvxActorSourceRef ref = {
            owner->source.room_generation,
            owner->source.slot_generation[slot],
            slot
        };
        if (!ref.slot_generation) {
            if (error && error_size) snprintf(error, error_size,
                "actor graph zombie slot generation is missing");
            return RECVX_ROOM_REQUIRED;
        }
        const int result = actor->id==1u ? recvx_actor_source_zombie_init(&owner->source, ref) :
            recvx_actor_source_cerberus_init(&owner->source, ref);
        if (result) {
            if (error && error_size) snprintf(error, error_size,
                "actor graph source initializer id=%u: %s",actor->id,
                owner->source.failure ? owner->source.failure : "required");
            return result == RECVX_ACTOR_SOURCE_INVALID ?
                RECVX_ROOM_BAD_MODEL : RECVX_ROOM_REQUIRED;
        }
        owner->actor_init_done[slot] = 1;
    }
    unsigned highest = 0;
    for (unsigned slot = 0; slot < 128u; ++slot)
        if (owner->source.actors[slot].flg & 1u) highest = slot + 1u;
    owner->source.system.ewk_n = highest;
    assign_hard_zombies(owner);
    owner->actors_initialized = 1;
    return RECVX_ROOM_OK;
}

RecvxActorGraphRoomOwner *recvx_room_actor_graph_create(void)
{
    return (RecvxActorGraphRoomOwner *)calloc(1, sizeof(RecvxActorGraphRoomOwner));
}

int recvx_room_actor_graph_initialize_effect(RecvxActorGraphRoomOwner *owner,
    const RecvxActorEffectInitialization *initialization)
{
    if (!owner || !initialization ||
        owner->effect_startup_attempted || owner->effect_startup_initialized ||
        owner->player_startup_attempted || owner->source_initialized ||
        owner->request_init_attempted || owner->attached || owner->room_binding ||
        owner->room_generation || owner->source.room_generation ||
        owner->source.entered || recvx_actor_source_active ||
        owner->source.effect_pool || owner->native_effects || owner->player_bound)
        return RECVX_ROOM_REQUIRED;
    owner->effect_startup_attempted = 1;
    if (recvx_actor_source_startup_effect(&owner->source, initialization))
        return RECVX_ROOM_REQUIRED;
    owner->effect_startup_initialized = 1;
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_prepare_enemy(RecvxActorGraphRoomOwner *owner)
{
    if (!owner || owner->attached || owner->room_binding || owner->source.effect_pool ||
        owner->source.entered || recvx_actor_source_active)
        return RECVX_ROOM_BAD_ARGUMENT;
    if (owner->player_startup_attempted && !owner->player_startup_initialized)
        return RECVX_ROOM_REQUIRED;
    if (owner->request_init_attempted && !owner->request_init_initialized)
        return RECVX_ROOM_REQUIRED;
    if ((owner->effect_startup_attempted && !owner->effect_startup_initialized) ||
        owner->startup_attach_attempted)
        return RECVX_ROOM_REQUIRED;
    if (owner->source_initialized) return RECVX_ROOM_OK;
    if (owner->effect_startup_initialized) {
        if (owner->enemy_startup_attempted) return RECVX_ROOM_REQUIRED;
        owner->enemy_startup_attempted = 1;
    }
    const int cleared = owner->effect_startup_initialized ?
        recvx_actor_source_startup_enemy(&owner->source) :
        (owner->player_startup_initialized ? recvx_actor_source_prepare_enemy(&owner->source) :
         recvx_actor_source_clear(&owner->source));
    if (cleared) return RECVX_ROOM_REQUIRED;
    owner->source_initialized = 1;
    return RECVX_ROOM_OK;
}

typedef struct FinishModelTreeBorrow {
    const RecvxRoomEnemyModel *model;
    const RecvxRoomResourceView *resource;
    RecvxRoomEntityState *entity;
    char *error;
    size_t error_size;
    int result;
} FinishModelTreeBorrow;

static int finish_model_tree(void *context, BH_PWORK *actor)
{
    FinishModelTreeBorrow *borrow = (FinishModelTreeBorrow *)context;
    if (!borrow || !actor || actor->mtx != (float (*)[16])borrow->entity->matrix ||
        !actor->mlwP || actor->mlwP->obj_num != borrow->model->object_count)
        return RECVX_ACTOR_SOURCE_REQUIRED;
    /* Preserve the old finite-root rejection even when every node keeps its
     * own matrix. Check after source root writes, without rolling them back. */
    for (unsigned i = 0; i < 16u; ++i)
        if (!isfinite(borrow->entity->matrix[i])) {
            borrow->result = RECVX_ROOM_BAD_MODEL;
            if (borrow->error && borrow->error_size)
                snprintf(borrow->error, borrow->error_size, "entity matrix nonfinite");
            return RECVX_ACTOR_SOURCE_REQUIRED;
        }
    const RecvxRoomEnemyModel *model = borrow->model;
    if (model->object_count) {
        borrow->result = recvx_room_calc_tree_ordered(model->pose, model->object_count,
            model->object_work, borrow->entity->matrix, borrow->error, borrow->error_size);
    } else {
        const RecvxRoomResourceView *resource = borrow->resource;
        if (model->pose || model->object_work || model->skin_size || model->skin ||
            model->offset > resource->size || model->size > resource->size - model->offset) {
            borrow->result = fail(borrow->error, borrow->error_size,
                "finish model: invalid empty MDL view");
            return RECVX_ACTOR_SOURCE_REQUIRED;
        }
        RecvxMldBlockView block = {0};
        block.data = resource->data + model->offset;
        block.size = model->size;
        borrow->result = recvx_room_calc_tree_empty(&block, borrow->entity->matrix,
            borrow->error, borrow->error_size);
    }
    return borrow->result ? RECVX_ACTOR_SOURCE_REQUIRED : RECVX_ACTOR_SOURCE_OK;
}

int recvx_room_actor_graph_finish_model(RecvxActorGraphRoomOwner *owner,
    RecvxRoomEntityState *entity, const RecvxRoomEnemyModel *model,
    const RecvxRoomResourceView *resource, char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!owner || !entity || !model || !resource || !resource->data ||
        !owner->source_initialized || owner->attached ||
        owner->room_binding || owner->native_effects || owner->source.effect_pool ||
        owner->source.entered || recvx_actor_source_active || owner->request_init_running ||
        (owner->request_init_attempted && !owner->request_init_initialized) ||
        (owner->player_startup_attempted && !owner->player_startup_initialized) ||
        (entity->flags & 0x1080u))
        return require_owner(error, error_size, "finish model: prepared ordinary root owner required");
    BH_PWORK actor = {0};
    ML_WORK source_model = {0};
    FinishModelTreeBorrow borrow = {model, resource, entity, error, error_size, 0};
    /* Read-only scalar projection for this call; the only writable gameplay
     * storage is the existing room matrix and O_WORK, later imported at attach. */
    actor.flg = entity->flags;
    actor.px = entity->position[0]; actor.py = entity->position[1]; actor.pz = entity->position[2];
    actor.ax = entity->angles[0]; actor.ay = entity->angles[1]; actor.az = entity->angles[2];
    actor.mtx = (float (*)[16])entity->matrix;
    actor.mlwP = &source_model;
    source_model.obj_num = model->object_count;
    const int result = recvx_actor_source_finish_model(&owner->source, &actor,
        finish_model_tree, &borrow);
    if (borrow.result) return borrow.result;
    if (result) return require_owner(error, error_size, "finish model: source root/tree owner refused");
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_initialize_room(RecvxActorGraphRoomOwner *owner,
    const RecvxActorRoomInitialization *initialization)
{
    if (!owner || !initialization || !initialization->game_flags ||
        !initialization->system || !initialization->camera || !initialization->project_room ||
        owner->attached || owner->room_binding ||
        owner->room_generation || owner->source.effect_pool || owner->native_effects ||
        owner->source.entered || recvx_actor_source_active)
        return RECVX_ROOM_BAD_ARGUMENT;
    if (owner->request_init_attempted || owner->startup_attach_attempted ||
        (owner->effect_startup_attempted && !owner->effect_startup_initialized) ||
        (owner->enemy_startup_attempted && !owner->source_initialized) ||
        (owner->player_startup_attempted && !owner->player_startup_initialized))
        return RECVX_ROOM_REQUIRED;
    /* bhInitReadRDT repeats bhInitEnemy even after startup preparation. Never
     * let prepare/attach treat a failed room prefix as initialized work. */
    owner->request_init_attempted = 1;
    owner->request_init_running = 1;
    const int initialized = recvx_actor_source_initialize_room(&owner->source,
        owner->player_startup_initialized, initialization);
    owner->request_init_running = 0;
    owner->source_initialized = 0;
    if (initialized) return RECVX_ROOM_REQUIRED;
    owner->source_initialized = 1;
    owner->request_init_initialized = 1;
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_reset_blood_cursor(RecvxActorGraphRoomOwner *owner)
{
    /* RoomChangeSystem writes this before bhInitCamera. A later rejection
     * retains this prefix even when bhInitEnemy never clears derived SYS. */
    if (!owner || !owner->request_init_running || !owner->request_init_attempted ||
        owner->request_init_initialized || owner->attached || owner->room_binding ||
        owner->room_generation || owner->source.entered || recvx_actor_source_active ||
        owner->source.effect_pool || owner->native_effects)
        return RECVX_ROOM_REQUIRED;
    owner->source.system.bl_ct = 0;
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_reset_dynamic_collision(RecvxActorGraphRoomOwner *owner)
{
    if (!owner || owner->source.entered || recvx_actor_source_active ||
        (owner->request_init_attempted && !owner->request_init_initialized && !owner->request_init_running))
        return RECVX_ROOM_REQUIRED;
    if (!owner->source_initialized) {
        /* A replacement needs SYS storage before source bhInitEnemy runs. Bind
         * the host allocation only; do not initialize enemy/effect work early. */
        if (owner->attached || owner->room_binding || owner->room_generation ||
            owner->source.room_generation || owner->source.effect_pool || owner->native_effects ||
            (owner->source.system.mwalp &&
             owner->source.system.mwalp != owner->source.dynamic_wall_storage))
            return RECVX_ROOM_REQUIRED;
        owner->source.system.mwalp = owner->source.dynamic_wall_storage;
    } else if (owner->source.system.mwalp != owner->source.dynamic_wall_storage) {
        return RECVX_ROOM_REQUIRED;
    }
    owner->source.system.htp = NULL;
    recvx_actor_source_retire_dansa(&owner->source);
    owner->source.system.mflr_n = 0;
    owner->source.system.metc_n = 0;
    owner->source.system.mwal_n = 0;
    owner->source.system.metcp=owner->source.box_misc_storage;
    owner->source.system.mflrp=owner->source.box_floor_storage;
    owner->source.box_prefix_failed=0;
    memset(owner->source.box_misc_storage,0,sizeof(owner->source.box_misc_storage));
    memset(owner->source.box_floor_storage,0,sizeof(owner->source.box_floor_storage));
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_enemy_work(RecvxActorGraphRoomOwner *owner,
    unsigned char **work, unsigned *bytes, unsigned *slots)
{
    _Static_assert(sizeof(owner->source.actors) <= UINT_MAX, "Native actor pool diagnostic size");
    if (!owner || !owner->source_initialized || !work || !bytes || !slots)
        return RECVX_ROOM_BAD_ARGUMENT;
    *work = (unsigned char *)owner->source.actors;
    *bytes = (unsigned)sizeof(owner->source.actors);
    *slots = (unsigned)(sizeof(owner->source.actors) / sizeof(owner->source.actors[0]));
    return RECVX_ROOM_OK;
}

static int release_source_effects(RecvxActorGraphRoomOwner *owner)
{
    const int result = recvx_actor_source_effect_pool_release(&owner->source);
    if (result) {
        const RecvxEffectInstancePool *pool = owner->source.effect_pool;
        fprintf(stderr,"Actor boundary=room.actor-retirement caller=release_source_effects "
            "room_generation=%llu source_generation=%llu pool_generation=%llu "
            "pool_present=%u owner_matches=%u entered=%u result=%d borrows=retained\n",
            (unsigned long long)owner->room_generation,
            (unsigned long long)owner->source.room_generation,
            (unsigned long long)(pool ? pool->actor_slot_generation : 0),
            (unsigned)(pool != NULL), (unsigned)(pool && pool->actor_slot_owner == &owner->source),
            (unsigned)owner->source.entered, result);
        return RECVX_ROOM_REQUIRED;
    }
    owner->native_effects = NULL;
    owner->modifier_view_generation=owner->modifier_view_serial=0;
    owner->modifier_view_ready=owner->modifier_volume_count=0;
    return RECVX_ROOM_OK;
}

static int staged_fire_allocate(void *context, EF_WORK *request, NJS_POINT3 *offset,
    unsigned char *parent_bytes, int node)
{
    RecvxActorGraphRoomOwner *owner = context;
    if (!owner || !owner->native_effects || !offset || !request || request->id != 352u ||
        request->type > 3u || node < 0) return -2;
    unsigned parent_slot = 0;
    for (; parent_slot < owner->source.system.ewk_n; ++parent_slot)
        if (parent_bytes == (unsigned char *)&owner->source.actors[parent_slot]) break;
    if (parent_slot >= owner->source.system.ewk_n) return -2;
    BH_PWORK *parent = &owner->source.actors[parent_slot];
    if (!parent->mlwP || !parent->mlwP->owP || (unsigned)node >= parent->mlwP->obj_num) return -2;
    RecvxEffectSpawn spawn={0};spawn.flags=request->flg;spawn.id=request->id;spawn.type=request->type;
    spawn.floor=request->flr_no;spawn.model_version=request->mdlver;
    memcpy(spawn.position,&request->px,sizeof(spawn.position));
    memcpy(spawn.scale,&request->sx,sizeof(spawn.scale));
    if(recvx_effect_validate_table(owner->native_effects,&spawn))return -2;
    if(recvx_actor_source_effect_pool_bind(&owner->source,owner->native_effects))return -2;
    const int source = recvx_raw_bhSetEffectTb(request, offset, parent_bytes, node);
    if(source<0)return source;
    RecvxEffectInstance *effect = &owner->native_effects->instances[source];
    effect->native_owner = RECVX_EFFECT_NATIVE_OWNER_SOURCE_FIRE;
    effect->flags = owner->source.effects[source].flg;
    effect->id=request->id;effect->type=request->type;
    effect->model_version=(uint8_t)request->mdlver;effect->floor=(int8_t)(uint8_t)request->flr_no;
    effect->link_kind = 2; effect->link_index = effect->enemy_slot = parent_slot;
    effect->link_node = (uint32_t)node;
    memcpy(effect->link_offset, offset, sizeof(effect->link_offset));
    return source;
}

int recvx_room_actor_graph_equipment_effect_fields(const RecvxRoomRuntimeView *room,
    RecvxRoomEquipmentEffectFields *fields)
{
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (!fields || recvx_room_actor_graph_validate(room, owner, NULL, 0))
        return RECVX_ROOM_REQUIRED;
    EF_WORK *request = &owner->source.system.ef;
    fields->flags = &request->flg;
    fields->id = &request->id; fields->type = &request->type;
    fields->model_version = &request->mdlver; fields->floor = &request->flr_no;
    fields->angle_x = &request->ax; fields->angle_y = &request->ay;
    fields->position[0] = &request->px; fields->position[1] = &request->py;
    fields->position[2] = &request->pz;
    fields->scale[0] = &request->sx; fields->scale[1] = &request->sy;
    fields->scale[2] = &request->sz;
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_event_effect_pool(const RecvxRoomRuntimeView *room,
    const RecvxEffectInstancePool *effects)
{
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(recvx_room_actor_graph_validate(room,owner,NULL,0) || !effects ||
        !room->effects_bound || room->effect_pool!=effects || owner->source.effect_pool!=effects ||
        effects->actor_slot_owner!=&owner->source || effects->actor_slot_generation!=owner->room_generation)
        return RECVX_ROOM_REQUIRED;
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_event_sensya(RecvxRoomRuntimeView *room,
    RecvxEffectInstancePool *effects,unsigned slot,const float point[6],int *allocated)
{
    if(!point || !allocated || !room || slot>=room->enemy_pool_count || slot>=128u)
        return RECVX_ROOM_BAD_ARGUMENT;
    RecvxActorGraphRoomOwner *owner=room->actor_graph_owner;
    if(!owner || !owner->attached || owner->room_binding!=room || !owner->room_generation ||
       room->actor_graph_generation!=owner->room_generation ||
       owner->source.room_generation!=owner->room_generation ||
       owner->effect_damage_failed || owner->motion_init_failed || owner->source.wall_response_pending ||
       !effects || !room->effects_bound || room->effect_pool!=effects ||
       owner->source.effect_pool!=effects || effects->actor_slot_owner!=&owner->source ||
       effects->actor_slot_generation!=owner->room_generation)return RECVX_ROOM_REQUIRED;
    unsigned record=0;
    while(record<room->enemy_count && record<128u && room->enemy_pool_slot[record]!=slot)++record;
    if(record>=room->enemy_count || record>=128u || !room->actor_source_valid[record] ||
       !recvx_room_actor_graph_link_parent_valid(room,room->actor_source_identity[record],slot))
        return RECVX_ROOM_REQUIRED;
    POINT p={point[0],point[1],point[2],point[3],point[4],point[5]};
    RecvxActorSourceRef parent={owner->room_generation,
        room->actor_source_identity[record].slot_generation,slot};
    const int result=recvx_actor_source_set_effect(&owner->source,120u,&p,parent,0,allocated);
    if(result)owner->effect_damage_failed=1;
    return result==RECVX_ACTOR_SOURCE_INVALID?RECVX_ROOM_BAD_ARGUMENT:
        result?RECVX_ROOM_REQUIRED:RECVX_ROOM_OK;
}

static int validate_actor_graph(const RecvxRoomRuntimeView *room,
    const RecvxActorGraphRoomOwner *owner,int allow_sensya,char *error,size_t error_size);
static int prepare_effect_damage_frame(RecvxRoomRuntimeView *room,
    RecvxActorGraphRoomOwner *owner,const RecvxActorGraphFrameInput *input,
    char *error,size_t error_size);
static int source_state_bind(const RecvxActorGraphFrameInput *input,
    RecvxActorGraphRoomOwner *owner);
static int publish_effect_damage_frame(RecvxRoomRuntimeView *room,
    RecvxActorGraphRoomOwner *owner,const RecvxActorGraphFrameInput *input,
    char *error,size_t error_size);

static int refresh_source_collision(const RecvxRoomRuntimeView *room,
    RecvxActorGraphRoomOwner *owner,char *error,size_t error_size)
{
    ATR_WORK *groups[3]={owner->source_walls,owner->source_misc,owner->source_floors};
    for(unsigned group=0;group<3;++group) {
        if(room->collision.counts[group]!=owner->collision_snapshot.counts[group] ||
            (room->collision.counts[group] && (!groups[group] || !room->collision.records[group])))
            return require_owner(error,error_size,"actor collision generation changed");
        for(unsigned i=0;i<room->collision.counts[group];++i)
            copy_room_atr(&room->collision.records[group][i],&groups[group][i]);
    }
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_shoulder_prepare(const RecvxRoomRuntimeView *room,
    char *error,size_t error_size)
{
    RecvxActorGraphRoomOwner *owner=room ? room->actor_graph_owner : NULL;
    if (recvx_room_actor_graph_validate(room,owner,error,error_size)) return RECVX_ROOM_REQUIRED;
    return refresh_source_collision(room,owner,error,error_size);
}

static void publish_room_wall_attributes(RecvxRoomRuntimeView *room,
    const RecvxActorGraphRoomOwner *owner)
{
    for(unsigned i=0;i<room->collision.counts[0];++i)
        room->collision.records[0][i].attributes=owner->source_walls[i].attr;
}

static int player_source_collision(RecvxRoomRuntimeView *room,RecvxActorGraphRoomOwner *owner)
{
    const int result=recvx_actor_source_push(&owner->source,0);
    /* WallEx sets 0x20000 even on static walls. Losing it on refresh lets
     * the same contact overwrite psh_idx and restart the release each frame.
     * Publish accepted writes even on refusal. Dynamic walls stay in SYS.mwalp. */
    publish_room_wall_attributes(room,owner);
    return result;
}

typedef struct LaserCollisionContext {
    RecvxActorGraphRoomOwner *owner;
    const RecvxPlayerResource *player;
} LaserCollisionContext;
static unsigned laser_u16(const unsigned char *p) { return p[0]|((unsigned)p[1]<<8); }
static float laser_float(const unsigned char *p) { float f;memcpy(&f,p,4);return f; }
/* bhCollisionCheckL2MDL's original sphere/triangle scan. Disk CNK offsets and
 * scratch are checked host views instead of PS2 pointer overlays/SYS.memp. */
static int laser_hit_model(const RecvxMldBlockView *block,unsigned node,
    const NJS_MATRIX *matrix,NJS_POINT3 *first,NJS_POINT3 *last)
{
    RecvxMldObjectView object;RecvxCnkModelView model;
    if(recvx_effect_mld_object(block,node,&object))return -2;
    if(!object.model_offset || object.model_offset==UINT32_MAX)return 0;
    if(recvx_effect_mld_model(block,&object,&model))return -2;
    NJS_POINT3 center={model.center_x,model.center_y,model.center_z};
    njCalcPoint(matrix,&center,&center);
    NJS_LINE line={first->x,first->y,first->z,last->x-first->x,last->y-first->y,last->z-first->z};
    if(!model.relative_data || !isfinite(model.radius) || model.radius<0 ||
       !isfinite(center.x)||!isfinite(center.y)||!isfinite(center.z))return -2;
    if(njDistanceP2L(&center,&line,NULL)>model.radius)return 0;
    const size_t v=0x10u+(size_t)model.vlist_offset,t=0x10u+(size_t)model.plist_offset;
    if(v>block->size || block->size-v<8 || t>block->size || block->size-t<6)return -2;
    const unsigned count=laser_u16(block->data+v+6),triangles=block->data[t+4];
    if(!count || count>8192u || (size_t)count*12u>block->size-v-8u ||
       (size_t)triangles*6u>block->size-t-6u)return -2;
    NJS_POINT3 *points=malloc((size_t)count*sizeof(*points));
    if(!points)return -2;
    for(unsigned i=0;i<count;++i) {
        const unsigned char *raw=block->data+v+8u+i*12u;
        points[i].x=laser_float(raw);points[i].y=laser_float(raw+4);points[i].z=laser_float(raw+8);
        if(!isfinite(points[i].x)||!isfinite(points[i].y)||!isfinite(points[i].z)) {free(points);return -2;}
        njCalcPoint(matrix,&points[i],&points[i]);
    }
    int hit=0;
    for(unsigned i=0;i<triangles;++i) {
        NJS_POINT3 area[3];
        for(unsigned j=0;j<3;++j) {
            const unsigned index=laser_u16(block->data+t+6u+(i*3u+j)*2u);
            if(index>=count) {free(points);return -2;}
            area[j]=points[index];
        }
        if(bhCollisionCheckL2PL(first,last,area,3))hit=1;
    }
    free(points);return hit;
}
static int laser_collision_player(void *context,NJS_POINT3 *first,NJS_POINT3 *last)
{
    const LaserCollisionContext *ctx=context;RecvxActorGraphRoomOwner *owner=ctx->owner;
    RecvxActorSourceState *s=&owner->source;int result=-1;
    const RecvxPlayerResource *player=ctx->player;
    if(!player || player->model_count<=3 || !s->player.mlwP || !s->player.mlwP->owP)return -2;
    const RecvxMldBlockView *model=&player->models[3].model;
    /* Source absent collision model intentionally skips its loop. */
    if(model->object_count) {
        if(model->object_count<s->player.mlwP->obj_num)return -2;
        for(unsigned i=0;i<s->player.mlwP->obj_num;++i) {
            int hit=laser_hit_model(model,i,&s->player.mlwP->owP[i].mtx,first,last);
            if(hit<0)return -2;
            if(hit)result=(int)i;
        }
    }
    const RecvxRoomRuntimeView *room=owner->room_binding;
    for(unsigned slot=0;slot<s->system.ewk_n;++slot) {
        BH_PWORK *actor=&s->actors[slot];
        if(!(actor->flg&1u) || !((actor->id>=41 && actor->id<=43)||(actor->id>=91 && actor->id<=93)))continue;
        unsigned record=0;
        for(;record<room->enemy_count;++record)if(room->enemy_pool_slot[record]==slot)break;
        if(record>=room->enemy_count || !room->actor_source_valid[record] ||
           !recvx_room_actor_graph_link_parent_valid(room,room->actor_source_identity[record],slot))
            return -2;
        const RecvxRoomEnemyContainer *models=&room->enemy_models[record];
        const RecvxRoomEnemyModel *hitmodel=&models->models[1];
        /* The source only scans this actor when mdl[1].objP is present. */
        const int has_hit_model=models->model_count>1u && hitmodel->object_count;
        if(has_hit_model!=(actor->mdl[1].objP!=NULL))return -2;
        if(!has_hit_model)continue;
        if(!actor->mlwP || !actor->mlwP->owP)return -2;
        RecvxMldBlockView block;
        if(!room->resource || !room->resource->data || hitmodel->offset>room->resource->size ||
           hitmodel->size>room->resource->size-hitmodel->offset ||
           recvx_effect_parse_mld(room->resource->data+hitmodel->offset,hitmodel->size,&block) ||
           block.object_count<actor->mlwP->obj_num)return -2;
        for(unsigned i=0;i<actor->mlwP->obj_num;++i) {
            const int hit=laser_hit_model(&block,i,&actor->mlwP->owP[i].mtx,first,last);
            if(hit<0)return -2;
            if(hit)result=(int)i;
        }
    }
    return result;
}

int recvx_room_actor_graph_event_shadow(RecvxRoomRuntimeView *room,
    RecvxEffectInstancePool *effects, unsigned record, float x, float y, float z,
    char *error, size_t error_size)
{
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!room || !owner || !owner->attached || owner->room_binding!=room ||
       !owner->room_generation || room->actor_graph_generation!=owner->room_generation ||
       owner->source.room_generation!=owner->room_generation || !effects ||
       owner->effect_damage_failed || owner->motion_init_failed || owner->source.wall_response_pending)
        return require_owner(error,error_size,"event.shadow.room-owner");
    if(record>=room->enemy_count || record>=RECVX_ROOM_RUNTIME_MAX_ENEMIES)
        return fail(error,error_size,"event.shadow.enemy-record");
    const unsigned slot=room->enemy_pool_slot[record];
    if(!room->actor_source_valid[record] ||
       !recvx_room_actor_graph_link_parent_valid(room,room->actor_source_identity[record],slot) ||
       (owner->native_effects && owner->native_effects!=effects) ||
       recvx_actor_source_effect_pool_bind(&owner->source,effects))
        return require_owner(error,error_size,"event.shadow.source-pool-or-parent");
    owner->native_effects=effects;
    const RecvxRoomActorSourceIdentity id=room->actor_source_identity[record];
    const RecvxActorSourceRef ref={id.room_generation,id.slot_generation,slot};
    const int result=recvx_actor_source_event_shadow(&owner->source,ref,x,y,z);
    if(result)return result==RECVX_ACTOR_SOURCE_INVALID?
        fail(error,error_size,owner->source.failure?owner->source.failure:"event.shadow.source-invalid"):
        require_owner(error,error_size,owner->source.failure?owner->source.failure:"event.shadow.source-required");
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_fire_tick(RecvxRoomRuntimeView *room,
    RecvxActorGraphRoomOwner *owner, RecvxEffectInstancePool *effects,
    uint32_t special_flags, uint32_t *effect_flags, uint32_t point_flags,
    const float camera_direction[3], uint32_t *random_state,
    const RecvxActorGraphFrameInput *damage_input,
    char *error, size_t error_size)
{
    if (validate_actor_graph(room, owner, 1, error, error_size) ||
        !effects || !effect_flags || !random_state || !camera_direction) return RECVX_ROOM_REQUIRED;
    if (!(special_flags & 8u) && !(*effect_flags & 1u)) return RECVX_ROOM_OK;
    if (owner->native_effects && owner->native_effects != effects)
        return require_owner(error, error_size, "linked fire native pool changed");
    if(recvx_actor_source_effect_pool_bind(&owner->source,effects))
        return require_owner(error,error_size,"effect.pool.room-binding");
    owner->native_effects=effects;
    /* ID134 is advanced by this shared Effect pass even when no damage or
     * laser is due. Rebind the call-scoped SYS borrows on every reached pass
     * so pad/SP/GM/fixed-camera writes target the current live Monitor owner,
     * rather than whatever actor pass happened to run previously. */
    if (damage_input) {
        if (damage_input->effects != effects || source_state_bind(damage_input, owner) != 1)
            return require_owner(error,error_size,"effect.current-frame-system-owner");
    }
    if(refresh_source_collision(room,owner,error,error_size))return RECVX_ROOM_REQUIRED;
    int laser_due=0, scripted_effect_due=0;
    int thermometer_due=0, hydraulic_due=0;
    int damage_due=0;
    int acid_splash_due=0;
    int player_effect_link_due=0;
    int sensya_due=0;
    int jet_due=0;
    int spray_due=0;
    int waterfall_due=0;
    int gas_due=0;
    int shadow_due=0;
    int mince_due=0;
    int bloodstain_due=0;
    int rap_due=0;
    int dust_due=0;
    int albinoid_effect_due=0, linear_fragments_due=0;
    for (unsigned i = 0; i < 512u; ++i) {
        const O_WRK *source = &owner->source.effects[i];
        if((source->flg&1u) && source->id==22u && !(source->stflg&0x1000000u))
            linear_fragments_due=1;
        if((source->flg&1u) && !(source->stflg&0x1000000u) &&
           (source->id==353u || source->id==354u || source->id==364u)) {
            albinoid_effect_due=1;
            if(source->lkwkp==(unsigned char *)&owner->source.player)
                player_effect_link_due=1;
        }
        if((source->flg&1u) && !(source->stflg&0x1000000u) &&
           (source->id==160u || source->id==161u || source->id==170u ||
            source->id==171u || source->id==215u || source->id==216u ||
            source->id==217u))dust_due=1;
        if((source->flg&1u) && !(source->stflg&0x1000000u) &&
           (source->id==147u || source->id==148u ||
            source->id==238u || source->id==239u ||
            source->id==135u || source->id==136u || source->id==143u || source->id==149u ||
            (source->id>=262u && source->id<=265u) || source->id==269u || (source->id>=273u && source->id<=276u)))scripted_effect_due=1;
        if((source->flg&1u) && source->id==301u && !(source->stflg&0x1000000u))bloodstain_due=1;
        if((source->flg&1u) && source->id==250u && !(source->stflg&0x1000000u))mince_due=1;
        if((source->flg&1u) && (source->id==1u || source->id==258u) && !(source->stflg&0x1000000u))shadow_due=1;
        if((source->flg&1u) && !(source->stflg&0x1000000u) &&
           (source->id==127u || source->id==128u)) {
            gas_due=1;
            if(source->id==127u && source->type==1u && source->mode1 && source->mode0)
                damage_due=1;
        }
        if((source->flg&1u) && (source->id==190u || source->id==191u) && !(source->stflg&0x1000000u))waterfall_due=1;
        if((source->flg&1u) && (source->id==202u || source->id==203u) && !(source->stflg&0x1000000u))jet_due=1;
        if((source->flg&1u) && (source->id==206u || source->id==207u) && !(source->stflg&0x1000000u))spray_due=1;
        if((source->flg&1u) && !(source->stflg&0x1000000u) &&
           (source->id==303u || source->id==305u || source->id==306u || source->id==307u || source->id==308u ||
            source->id==309u || source->id==310u || source->id==311u || source->id==312u || source->id==349u))rap_due=1;
        if((source->flg&1u) && source->id==120u && !(source->stflg&0x1000000u))sensya_due=1;
        if((source->flg&1u) && source->id==138u && source->mode1 && !(source->stflg&0x1000000u))hydraulic_due=1;
        if((source->flg&1u) && source->id==133u && !(source->stflg&0x1000000u))thermometer_due=1;
        if((source->flg&1u) && (source->id==261u || source->id==270u) && !(source->stflg&0x1000000u))laser_due=1;
        if((source->flg&1u) && source->id==351u && !(source->stflg&0x1000000u)) {
            acid_splash_due=1;
            if(source->flg&0x80u)player_effect_link_due=1;
        }
        if ((source->flg & 0x81u) == 0x81u && source->id == 252u &&
            !(source->stflg & 0x1000000u) && source->lkwkp == (unsigned char *)&owner->source.player)
            player_effect_link_due=1;
        if((source->flg&1u) && (source->id==13u || source->id==130u || source->id==18u || source->id==256u || source->id==260u ||
            (source->id==269u && !source->mode0) ||
            (source->id==263u && source->mode0==2u && source->type<=1u) ||
            (source->id==265u && source->type && source->mode0<=1u) ||
            source->id==350u || source->id==397u) && !(source->stflg&0x1000000u))damage_due=1;
        if((source->flg&1u) && source->id==16u && !(source->stflg&0x1000000u) &&
            source->ct0>=0 && source->ct0<INT_MAX && source->lkono>=0 &&
            source->ct0+1>=source->lkono)damage_due=1;
        if (!(source->flg & 1u) || source->id != 352u) continue;
        if (effects->instances[i].native_owner != RECVX_EFFECT_NATIVE_OWNER_SOURCE_FIRE ||
            effects->instances[i].id != 352u ||
            (unsigned char *)recvx_actor_source_resolve(&owner->source, owner->source.effect_parent[i]) != source->lkwkp)
            return require_owner(error, error_size, "linked fire instance/parent owner stale");
    }
    if(sensya_due && !damage_input)return require_owner(error,error_size,"effect.sensya120.live-game-owner");
    if(damage_due) {
        if(!damage_input || damage_input->effects!=effects ||
            damage_input->random_state!=random_state || damage_input->special_flags!=special_flags)
            return require_owner(error,error_size,"effect.damage.current-frame-owner");
        const int prepared=prepare_effect_damage_frame(room,owner,damage_input,error,error_size);
        if(prepared)return prepared;
    }
    /* Delayed splashes and attached fire may outlive their attack.
     * Import the current player pose for their original joint reads. */
    if(player_effect_link_due && !damage_due &&
       (!damage_input || bind_player_source(owner,damage_input,error,error_size)))
        return require_owner(error,error_size,"effect.player-link.frame-owner");
    LaserCollisionContext laser_context={owner,damage_input?damage_input->player_resource:NULL};
    if(laser_due) {
        if(!damage_input || bind_player_source(owner,damage_input,error,error_size))return RECVX_ROOM_REQUIRED;
        owner->source.system.sp_flg=special_flags;
        memcpy(owner->source.effect_camera.mtx,room->camera.view_matrix,sizeof(NJS_MATRIX));
        owner->source.laser_collision=laser_collision_player;
        owner->source.laser_collision_context=&laser_context;
    }
    /* E12 and projectile flashes write light 0. EN14 impacts write light
     * 1 even when a new child is reached later in this very effect pass.
     * Leave type zero until the original controller actually writes it. */
    LGT_WORK effect_lights[2]={0};
    const unsigned borrowed=room->light_count<2u?room->light_count:2u;
    for(unsigned i=0;i<borrowed;++i) {
        const RecvxRoomLightView *l=&room->lights[i];
        LGT_WORK *light=&effect_lights[i];
        light->flg=l->flags;
        if(i==1u) {
            light->lkno=l->link_number;light->mode=l->mode;
            light->lx=l->lx;light->ly=l->ly;light->lz=l->lz;
        }
        if(i==1u || l->type==13u) {
            light->lkono=l->link_object;light->vx=l->vx;light->vy=l->vy;light->vz=l->vz;light->ct0=l->ct0;
        }
    }
    owner->source.room.lgtp=borrowed?effect_lights:NULL;
    owner->source.effect_light_count=borrowed;
    if(!laser_due && (scripted_effect_due || damage_due))
        memcpy(owner->source.effect_camera.mtx,room->camera.view_matrix,sizeof(NJS_MATRIX));
    owner->source.player_weapon_sound=damage_due?damage_input->weapon_sound:NULL;
    owner->source.player_weapon_effect=damage_due?damage_input->weapon_effect:NULL;
    owner->source.player_weapon_context=damage_due?damage_input->weapon_context:NULL;
    owner->source.system.ef_flg = *effect_flags;
    owner->source.system.sp_flg = special_flags;
    owner->source.random_state = random_state;
    owner->source.effect_wind = damage_input ? damage_input->wind : NULL;
    owner->source.effect_palette_owner = room->effect_textures;
    const int result = recvx_actor_source_fire_tick(&owner->source, point_flags, camera_direction);
    *effect_flags = owner->source.system.ef_flg;
    owner->source.effect_palette_owner = NULL;
    /* RM0150 event 5 enables three jets and then the rising surface.
     * Read the table's actual slots, including dormant ones, after control. */
    if(damage_input && damage_input->stage==0u && damage_input->room_number==15u &&
       damage_input->room_case==0u && room->effect_count>=4u &&
       (result || damage_input->game_frame%30u==0u)) {
        const RecvxActorSourceState *gas=&owner->source;
        unsigned enabled=0,running=0,jets=0,sheets=0;
        const int surface=room->effects[3].slot;
        for(unsigned record=0;record<4u;++record) {
            const int slot=room->effects[record].slot;
            if((unsigned)slot>=512u)continue;
            const O_WRK *emitter=&gas->effects[slot];
            if(emitter->id!=127u)continue;
            if(emitter->mode1)enabled|=1u<<record;
            if(emitter->mode0 && (emitter->flg&1u) && !(emitter->stflg&0x1000000u))
                running|=1u<<record;
        }
        for(unsigned q=0;!result && q<gas->system.ef_trsn && q<512u;++q) {
            const O_WRK *child=gas->system.ef_trs[q];
            if(!child || child->id!=128u)continue;
            if(child->type)++sheets;else ++jets;
        }
        if(enabled || running || jets || sheets || (gas_due && result))
            fprintf(stderr,"Native gas source: room=0/15/0 generation=%llu game_frame=%u "
                "surface_slot=%d epoch=%llu enabled=0x%x running=0x%x ev2=%d height=%.3f "
                "queued_jets=%u queued_sheets=%u result=%d owner=bhEff127-128\n",
                (unsigned long long)owner->room_generation,damage_input->game_frame,surface,
                (unsigned long long)((unsigned)surface<512u ? gas->effect_epoch[surface] : 0u),
                enabled,running,gas->player_event_flags && gas->player_event_flag_count ?
                    !!(gas->player_event_flags[0]&0x20000000u) : -1,
                (double)gas->system.gas_py,jets,sheets,result);
    }
    if(damage_input && damage_input->stage==5u && damage_input->room_number==0u &&
       damage_input->game_frame%120u==0u) {
        unsigned emitters=0,visible_emitters=0,children=0,queued_children=0;
        for(unsigned slot=0;slot<512u;++slot) {
            const O_WRK *work=&owner->source.effects[slot];
            if(!(work->flg&1u))continue;
            if(work->id==202u) {
                ++emitters;if(!(work->stflg&0x1000000u))++visible_emitters;
            } else if(work->id==203u)++children;
        }
        for(unsigned q=0;q<owner->source.system.ef_trsn;++q)
            if(owner->source.system.ef_trs[q]->id==203u)++queued_children;
        fprintf(stderr,"Native aircraft mist source: generation=%llu frame=%u emitters=%u visible=%u children=%u queued=%u result=%d owner=original202-203\n",
            (unsigned long long)owner->room_generation,damage_input->game_frame,
            emitters,visible_emitters,children,queued_children,result);
    }
    owner->source.effect_wind = NULL; /* Includes a caught source-prefix refusal. */
    owner->source.laser_collision=NULL;owner->source.laser_collision_context=NULL;
    owner->source.player_weapon_sound=NULL;owner->source.player_weapon_effect=NULL;
    owner->source.player_weapon_context=NULL;owner->source.room.lgtp=NULL;
    owner->source.effect_light_count=0;
    for(unsigned i=0;i<borrowed;++i) {
        const LGT_WORK *light=&effect_lights[i];
        if(light->type!=101 && light->type!=13)continue;
        RecvxRoomLightView *l=&room->lights[i];
        l->flags=light->flg;l->type=light->type;l->aspect_speed=light->aspd;
        l->weapon_flash=(uint8_t)(light->type==101); /* Exclude only projectile flashes. */
        if(light->type==13) {l->vx=light->vx;l->vy=light->vy;l->vz=light->vz;}
        l->link_flags=light->lkflg;l->link_number=light->lkno;l->link_object=light->lkono;
        l->mode=(unsigned)light->mode;l->source=light->lsrc;
        l->r=light->r;l->g=light->g;l->b=light->b;l->near_range=light->nr;l->far_range=light->fr;
        l->px=light->px;l->py=light->py;l->pz=light->pz;l->lx=light->lx;l->ly=light->ly;l->lz=light->lz;l->ct0=light->ct0;
    }
    /* Effect29 restores its linked ATR attribute on retirement. Publish to
     * the existing room view before the next collision refresh imports it. */
    publish_room_wall_attributes(room,owner);
    if (result) {
        const int guarded_effect = scripted_effect_due || damage_due || acid_splash_due || laser_due || thermometer_due || hydraulic_due || sensya_due ||
            jet_due || spray_due || waterfall_due || gas_due || shadow_due || rap_due || mince_due || bloodstain_due || dust_due || albinoid_effect_due || linear_fragments_due;
        if(guarded_effect)owner->effect_damage_failed=1;
        if(guarded_effect && result==RECVX_ACTOR_SOURCE_INVALID)
            return fail(error,error_size,owner->source.failure?
                owner->source.failure:"effect.damage.source-invalid");
        return require_owner(error, error_size,
            owner->source.failure ? owner->source.failure : "linked fire source update required");
    }
    if(damage_due) {
        const int published=publish_effect_damage_frame(room,owner,damage_input,error,error_size);
        if(published) { owner->effect_damage_failed=1;return published; }
    }
    for (unsigned i = 0; i < 512u; ++i) {
        RecvxEffectInstance *effect = &effects->instances[i];
        if(effect->native_owner!=RECVX_EFFECT_NATIVE_OWNER_SOURCE_FIRE)continue;
        const O_WRK *source = &owner->source.effects[i];
        if (!(source->flg & 1u)) {
            memset(effect, 0, sizeof(*effect));
            continue;
        }
        effect->flags = source->flg; effect->status_flags = source->stflg;
        effect->mode = source->mode0; effect->mode1 = source->mode1;
        effect->texture_id = source->tex_id; effect->texture_animation = source->ani_ct;
        effect->blend_source = (uint8_t)source->bl_src; effect->blend_destination = (uint8_t)source->bl_dst;
        effect->color = source->tv[0].col;
        memcpy(effect->position, &source->mtx[0][12], sizeof(effect->position));
        memcpy(effect->scale, &source->sx, sizeof(effect->scale));
        memcpy(effect->base_scale, &source->sxb, sizeof(effect->base_scale));
        memcpy(effect->link_offset, &source->lox, sizeof(effect->link_offset));
        memcpy(effect->matrix, source->mtx[0], sizeof(effect->matrix));
        effect->angle[2] = source->az;
        effect->draw_enabled = 0;
        for (unsigned q = 0; q < owner->source.system.ef_trsn; ++q)
            if (owner->source.system.ef_trs[q] == source) effect->draw_enabled = 1;
        for (unsigned corner = 0; corner < 4; ++corner) {
            memcpy(effect->quad_position[corner], &source->tv[corner].x, sizeof(float) * 3u);
            effect->quad_uv[corner][0] = source->tv[corner].u;
            effect->quad_uv[corner][1] = source->tv[corner].v;
        }
    }
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_event_particle(RecvxRoomRuntimeView *room,unsigned weapon,
    const float position[3],const float direction[3],uint32_t color,
    char *error,size_t error_size)
{
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(recvx_room_actor_graph_validate(room,owner,error,error_size))return RECVX_ROOM_REQUIRED;
    const int result=recvx_actor_source_event_particle(&owner->source,weapon,position,direction,color);
    if(result==RECVX_ACTOR_SOURCE_INVALID)
        return fail(error,error_size,owner->source.failure?owner->source.failure:"event particle parameters invalid");
    if(result)return require_owner(error,error_size,owner->source.failure?owner->source.failure:"event particle source required");
    return RECVX_ROOM_OK;
}

static int event_blood_fits(const unsigned char *cursor, const unsigned char *end, size_t bytes)
{
    return cursor<=end && bytes<=(size_t)(end-cursor);
}
static uint16_t event_blood_read16(const unsigned char *cursor)
{
    return (uint16_t)((unsigned)cursor[0] | ((unsigned)cursor[1]<<8));
}
static short event_blood_angle(int degrees)
{
    /* Explicit native compatibility: truncate then retain the signed low halfword.
     * Signed byte magnitude bounds int32; nonzero target parity remains open. */
    const int32_t value=(int32_t)((float)(short)degrees*(65536.0f/360.0f));
    const uint16_t low=(uint16_t)value;
    return (short)(low<32768u?(int)low:(int)low-65536);
}
static int event_blood_actor(RecvxRoomRuntimeView *room, unsigned record, BH_PWORK **actor,
    char *error, size_t error_size)
{
    RecvxActorGraphRoomOwner *owner=room->actor_graph_owner;
    if(record>=room->enemy_count || record>=128u)
        return fail(error,error_size,"event.blood-set.enemy-record");
    const unsigned slot=room->enemy_pool_slot[record];
    if(!room->actor_source_valid[record] ||
       !recvx_room_actor_graph_link_parent_valid(room,room->actor_source_identity[record],slot))
        return require_owner(error,error_size,"event.blood-set.actor-generation");
    /* Allocation identity admits the original inactive-work scalar setter. */
    *actor=&owner->source.actors[slot];
    return RECVX_ROOM_OK;
}
static int event_blood_emit(RecvxRoomRuntimeView *room, BH_PWORK *actor, unsigned char type,
    NJS_POINT3 *offset, short angle, char *error, size_t error_size)
{
    RecvxActorGraphRoomOwner *owner=room->actor_graph_owner;
    const int result=recvx_actor_source_event_blood_set(&owner->source,actor,type,offset,angle);
    if(result==RECVX_ACTOR_SOURCE_INVALID)
        return fail(error,error_size,owner->source.failure?owner->source.failure:"event.blood-set.invalid");
    if(result)return require_owner(error,error_size,owner->source.failure?owner->source.failure:"event.blood-set.required");
    return RECVX_ROOM_OK;
}
#include "event_blood_set.inc"

int recvx_room_actor_graph_event_blood_set(RecvxRoomRuntimeView *room,
    const unsigned char **cursor, size_t available, char *error, size_t error_size)
{
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!cursor || !*cursor || !available)return RECVX_ROOM_BAD_ARGUMENT;
    if(error && error_size)*error=0;
    /* Scalar Event setters admit allocation identity, including inactive work.
     * The selected record is checked at the original cursor+4 lookup below. */
    if(!room || !owner || !owner->attached || owner->room_binding!=room ||
       !owner->room_generation || room->actor_graph_generation!=owner->room_generation ||
       owner->source.room_generation!=owner->room_generation)
        return require_owner(error,error_size,"event.blood-set.room-generation");
    if(owner->effect_damage_failed || owner->source.wall_response_pending)
        return require_owner(error,error_size,"event.blood-set.failed-prefix");
    const unsigned char *start=*cursor;
    if(*start!=0x4eu)return RECVX_ROOM_BAD_ARGUMENT;
    const int result=source_bhEffBloodSet(room,cursor,start+available,error,error_size);
    if(result)owner->effect_damage_failed=1;
    else fprintf(stderr,"Event blood set: record=%u slot=%u joint=%u type=%u consumed=%u generation=%llu owner=source-work\n",
        start[1],room->enemy_pool_slot[start[1]],start[2],start[10],(unsigned)(*cursor-start),
        (unsigned long long)owner->room_generation);
    return result;
}

int recvx_room_actor_graph_event_blood_pool(RecvxRoomRuntimeView *room,const unsigned char **cursor,char *error,size_t error_size)
{
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(recvx_room_actor_graph_validate(room,owner,error,error_size))return RECVX_ROOM_REQUIRED;
    const int result=recvx_actor_source_event_blood_pool(&owner->source,cursor);
    if(result==RECVX_ACTOR_SOURCE_INVALID)return fail(error,error_size,owner->source.failure?owner->source.failure:"event blood pool invalid");
    if(result)return require_owner(error,error_size,owner->source.failure?owner->source.failure:"event blood pool required");
    return RECVX_ROOM_OK;
}
int recvx_room_actor_graph_event_particle_ex(RecvxRoomRuntimeView *room,unsigned weapon,
    const float position[3],const float direction[3],uint32_t source_color,uint32_t destination_color,
    char *error,size_t error_size)
{
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(recvx_room_actor_graph_validate(room,owner,error,error_size))return RECVX_ROOM_REQUIRED;
    const int result=recvx_actor_source_event_particle_ex(&owner->source,weapon,position,direction,
        source_color,destination_color);
    if(result==RECVX_ACTOR_SOURCE_INVALID)
        return fail(error,error_size,"event Mk2 particle parameters invalid");
    if(result)return require_owner(error,error_size,owner->source.failure?owner->source.failure:"event Mk2 particle source required");
    return RECVX_ROOM_OK;
}

static void blood_sprite_command(RecvxEffect3DDraw *draw, const float position[3],
    float x, float y, uint32_t color, uint16_t id, uint16_t type, uint16_t texture)
{
    memset(draw, 0, sizeof(*draw));
    memcpy(draw->position, position, sizeof(draw->position));
    draw->scale[0] = x; draw->scale[1] = y; draw->scale[2] = 1;
    draw->color = color; draw->id = id; draw->type = type;
    draw->texture_stream = UINT32_MAX - 1u; draw->texture_slot = texture;
    draw->blend_source = 8; draw->blend_destination = 6; draw->draw_enabled = 1;
    for (unsigned corner = 0; corner < 4; ++corner) {
        draw->local_position[corner][0] = (corner & 1u) ? 1.0f : -1.0f;
        draw->local_position[corner][1] = (corner & 2u) ? -1.0f : 1.0f;
        draw->uv[corner][0] = (corner & 1u) ? 1.0f : 0.0f;
        draw->uv[corner][1] = (corner & 2u) ? 1.0f : 0.0f;
    }
}

const RecvxLinearFragmentDraw *recvx_room_linear_fragment_draw(
    const RecvxActorSourceState *state, unsigned slot)
{
    if (!state || slot >= 512u || !state->effect_epoch[slot]) return NULL;
    const O_WRK *effect = &state->effects[slot];
    const RecvxLinearFragmentDraw *work = &state->linear_fragments[slot];
    if (effect->id != 22u || effect->func != bhDraw022 || effect->flr_no != 1 ||
        work->epoch != state->effect_epoch[slot] ||
        work->count > sizeof(work->quads) / sizeof(work->quads[0])) return NULL;
    return work;
}

/* Alexia uses SYSTEM fire/sparks and a room-local liquid/fire atlas. */
static int alexia_texture(const RecvxActorGraphRoomOwner *owner,unsigned id,unsigned animation,
    uint32_t *stream,uint32_t *slot)
{
    if(id==80u || id==81u)return recvx_room_effect_texture_selector(owner->room_binding,id,animation,stream,slot);
    const RecvxEffectRuntimeManifest *manifest=owner->source.effect_pool?owner->source.effect_pool->manifest:NULL;
    if(!manifest || (id!=4u && id!=8u && id!=9u) || animation>=manifest->texture_slot_count)
        return RECVX_ROOM_REQUIRED;
    *stream=UINT32_MAX-1u;
    *slot=manifest->effect_texture_first[id]+animation;
    return *slot<manifest->effect_texture_first[id+1u] && *slot<manifest->texture_slot_count?
        RECVX_ROOM_OK:RECVX_ROOM_REQUIRED;
}

static int actor_effect_visible(const RecvxActorSourceState *s,const O_WRK *effect,unsigned queue)
{
    return (effect->flg&1u) && (!(effect->flg&0x1000000u) || (queue && effect->id==22u)) &&
        !(effect->stflg&0x1000000u) && (!(s->system.gm_flg&0x4000u) || !(effect->mdflg&0x40u));
}

static const RecvxSpotterWork *actor_spotter_fan(const RecvxActorSourceState *s,const O_WRK *effect)
{
    const unsigned slot=(unsigned)(effect-s->effects);
    if(slot>=512u)return NULL;
    const RecvxActorSourceRef parent_ref=s->effect_parent[slot];
    BH_PWORK *parent=recvx_actor_source_resolve((RecvxActorSourceState *)s,parent_ref);
    if(!parent || parent_ref.slot>=128u || parent->id!=11u || parent!=(BH_PWORK *)effect->lkwkp)return NULL;
    const RecvxSpotterWork *work=&s->spotter[parent_ref.slot];
    if(work->owner_generation!=parent_ref.slot_generation ||
       work->light.room_generation!=s->room_generation || work->light.slot!=slot ||
       work->light.slot_generation!=s->effect_epoch[slot] || work->draw_count!=18u)return NULL;
    return work;
}

const RecvxEffect3DDraw *recvx_room_spotter_fan(const RecvxActorGraphRoomOwner *owner,
    uint64_t generation,unsigned *cursor)
{
    if(!owner || !owner->attached || !cursor || !generation ||
       owner->room_generation!=generation || owner->source.room_generation!=generation)return NULL;
    const RecvxActorSourceState *s=&owner->source;
    if((unsigned)s->system.ef_fncn>sizeof(s->system.ef_fnc)/sizeof(s->system.ef_fnc[0]))return NULL;
    while(*cursor<(unsigned)s->system.ef_fncn) {
        const O_WRK *effect=s->system.ef_fnc[(*cursor)++];
        if(!effect || effect->id!=261u || !actor_effect_visible(s,effect,1u))continue;
        const RecvxSpotterWork *work=actor_spotter_fan(s,effect);
        if(work)return work->draws;
    }
    return NULL;
}

/* Keep the first rejected source command identifiable before the frame
 * consumer unwinds. Never resolve the command again or replay the queue. */
static unsigned actor_draw_refused(const RecvxActorSourceState *s,const O_WRK *effect,
    unsigned queue,unsigned entry,const char *reason)
{
    const uintptr_t address=(uintptr_t)effect,base=(uintptr_t)s->effects;
    if(address>=base && address-base<sizeof(s->effects) && !((address-base)%sizeof(*effect))) {
        const unsigned slot=(unsigned)((address-base)/sizeof(*effect));
        fprintf(stderr,"Native boundary failure: boundary=actor.effect.draw caller=bhDrawEffect "
            "reason=%s generation=%llu slot=%u resource_generation=%llu id=%u type=%u "
            "block=%u index=%u mode=%u/%u/%u/%u source=%d sample=%d flags=0x%08x blend=%d/%d\n",
            reason,(unsigned long long)s->room_generation,slot,(unsigned long long)s->effect_epoch[slot],
            (unsigned)effect->id,(unsigned)effect->type,queue,entry,(unsigned)effect->mode0,
            (unsigned)effect->mode1,(unsigned)effect->mode2,(unsigned)effect->mode3,
            (int)effect->tex_id,(int)effect->ani_ct,(unsigned)effect->stflg,(int)effect->bl_src,(int)effect->bl_dst);
    }
    return UINT_MAX;
}

unsigned recvx_room_actor_graph_blood_draws(const RecvxActorGraphRoomOwner *owner,
    RecvxEffect3DDraw *draws, unsigned capacity, RecvxActorEffectDrawPass pass, uint32_t part_flags)
{
    if (!owner || !owner->attached || (!draws && capacity)) return 0;
    const RecvxActorSourceState *s = &owner->source;
    unsigned count = 0;
    const int custom = pass == RECVX_ACTOR_EFFECT_DRAW_CUSTOM;
    const int albinoid_light = pass == RECVX_ACTOR_EFFECT_DRAW_ALBINOID_LIGHT;
    for (unsigned queue = custom ? 1u : 0u; queue < (albinoid_light ? 1u : 2u); ++queue) {
        const unsigned total = queue ? s->system.ef_fncn : s->system.ef_trsn;
        for (unsigned entry = 0; entry < total; ++entry) {
            const O_WRK *effect = queue ? s->system.ef_fnc[entry] : s->system.ef_trs[entry];
            if(!actor_effect_visible(s,effect,queue))continue;
            const int rap_blood=effect->id==309u || effect->id==311u;
            if((effect->id==353u)!=albinoid_light ||
               (effect->id==217u || effect->id==354u || rap_blood)!=custom ||
               (rap_blood && !(part_flags&0x10u)))continue;
            if(queue && effect->id==22u) {
                const unsigned slot=(unsigned)(effect-s->effects);
                const RecvxEffectRuntimeManifest *manifest=s->effect_pool?s->effect_pool->manifest:NULL;
                const RecvxLinearFragmentDraw *work=recvx_room_linear_fragment_draw(s,slot);
                if(!work || !manifest ||
                   manifest->effect_texture_first[9]+1u>=manifest->effect_texture_first[10] ||
                   manifest->effect_texture_first[9]+1u>=manifest->texture_slot_count)
                    return UINT_MAX;
                const uint16_t texture=(uint16_t)(manifest->effect_texture_first[9]+1u);
                for(unsigned i=0;i<work->count;++i) {
                    if(count<capacity) {
                        const RecvxLinearFragmentQuad *quad=&work->quads[i];
                        RecvxEffect3DDraw *draw=&draws[count];
                        blood_sprite_command(draw,quad->center,quad->scale[0],quad->scale[1],
                            quad->color,22u,effect->type,texture);
                        draw->blend_destination=10;
                        /* ID22's quad has the opposite local Y order to blood sprites. */
                        for(unsigned corner=0;corner<4u;++corner) {
                            draw->local_position[corner][1]=-draw->local_position[corner][1];
                            memcpy(draw->uv[corner],quad->uv[corner],sizeof(quad->uv[corner]));
                        }
                    }
                    ++count;
                }
                continue;
            }
            if(queue && rap_blood) {
                const unsigned slot=(unsigned)(effect-s->effects);
                const unsigned group=effect->id==309u?5u:4u;
                const RecvxEffectTextureOwner *atlas=owner->room_binding->effect_textures;
                RecvxActorTrailQuad *quads=((RecvxActorGraphRoomOwner *)owner)->rap_quads;
                unsigned quad_count=0;
                if(!atlas || atlas->first_slot || atlas->ef_ctb<=0 || atlas->ef_ctb>450 ||
                   atlas->ef_tn[group]<0 || atlas->ef_tn[group]>=atlas->ef_ctb ||
                   !atlas->slot_count[group] ||
                   s->rap_blood[slot].texture_group!=group ||
                   recvx_actor_source_rap_blood_quads((RecvxActorSourceState *)s,slot,
                       quads,RECVX_RAP_BLOOD_MAX_QUADS,&quad_count) ||
                   quad_count>RECVX_RAP_BLOOD_MAX_QUADS) {
                    fprintf(stderr,"Native boundary failure: boundary=rap-blood.draw-owner id=%u slot=%u generation=%llu\n",
                        effect->id,slot,(unsigned long long)s->room_generation);
                    return UINT_MAX;
                }
                const unsigned first=(unsigned)atlas->ef_tn[group];
                for(unsigned n=0;n<quad_count;++n) {
                    const unsigned local=quads[n].texture_slot;
                    if(local>=atlas->slot_count[group] || local>=(unsigned)atlas->ef_ctb-first ||
                       !quads[n].textured)return UINT_MAX;
                    if(count<capacity) {
                        RecvxEffect3DDraw *draw=&draws[count];
                        const NJS_POINT3 *center=&quads[n].billboard_center;
                        const float position[3]={center->x,center->y,center->z};
                        blood_sprite_command(draw,position,1.0f,1.0f,UINT32_MAX,
                            effect->id,effect->type,(uint16_t)(first+local));
                        draw->vertex_colors=1;
                        draw->source_filter=(uint8_t)(effect->id==309u);
                        const unsigned order[4]={0,2,1,3};
                        for(unsigned corner=0;corner<4u;++corner) {
                            const NJS_TEXTURE_VTX *v=&quads[n].vertices[order[corner]];
                            memcpy(draw->local_position[corner],&v->x,3u*sizeof(float));
                            draw->uv[corner][0]=v->u;draw->uv[corner][1]=v->v;
                            draw->corner_color[corner]=v->col;
                        }
                    }
                    ++count;
                }
                continue;
            }
            if(queue && effect->id==308u) {
                RecvxActorParticleLine lines[16];unsigned line_count=0;
                if(recvx_actor_source_particle_lines((RecvxActorSourceState *)s,
                        (unsigned)(effect-s->effects),lines,16u,&line_count) || line_count>16u)
                    return UINT_MAX;
                for(unsigned n=0;n<line_count;++n) {
                    if(count<capacity) {
                        RecvxEffect3DDraw *draw=&draws[count];memset(draw,0,sizeof(*draw));
                        draw->id=308;draw->draw_enabled=1;draw->line=1;
                        draw->world_space=1;draw->vertex_colors=1;
                        draw->blend_source=8;draw->blend_destination=6;
                        for(unsigned vertex=0;vertex<2u;++vertex) {
                            memcpy(draw->local_position[vertex],lines[n].position[vertex],3u*sizeof(float));
                            draw->corner_color[vertex]=lines[n].color[vertex];
                        }
                    }
                    ++count;
                }
                continue;
            }
            if(queue && effect->id==312u)continue; /* Solid CNK in the actor pass. */
            if(queue && effect->id==307u) {
                const unsigned slot=(unsigned)(effect-s->effects);
                const RecvxTyrantRapWork *payload=&s->tyrant_rap[slot];
                RecvxActorTrailQuad quads[128];unsigned quad_count=0;
                if(recvx_actor_source_trail_quads((RecvxActorSourceState *)s,slot,
                        quads,128u,&quad_count) || quad_count>128u)return UINT_MAX;
                /* Authored claw requests use the actual model texture list. */
                if(!payload->trail.eff_prm.texP)return UINT_MAX;
                uint32_t stream=0;
                const unsigned texture_slot=(unsigned)payload->trail.eff_prm.tex_id;
                const RecvxRoomRuntimeView *room=owner->room_binding;
                const BH_PWORK *actor=recvx_actor_source_resolve((RecvxActorSourceState *)s,
                    s->effect_texture_actor[slot]);
                if(!actor || payload->parent_slot!=s->effect_texture_actor[slot].slot ||
                   payload->parent_generation!=s->effect_texture_actor[slot].slot_generation ||
                   payload->trail_model>=16u ||
                   actor->mdl[payload->trail_model].texP!=payload->trail.eff_prm.texP ||
                   payload->trail.eff_prm.tex_id<0)return UINT_MAX;
                unsigned record=0;
                for(;record<room->enemy_count;++record)
                    if(room->enemy_pool_slot[record]==payload->parent_slot)break;
                if(record==room->enemy_count || recvx_room_enemy_texture_stream(room,record,
                        payload->trail_model,&stream,NULL,NULL,0) || texture_slot>UINT16_MAX)return UINT_MAX;
                for(unsigned n=0;n<quad_count;++n) {
                    if(count<capacity) {
                        RecvxEffect3DDraw *draw=&draws[count];memset(draw,0,sizeof(*draw));
                        draw->id=307;draw->draw_enabled=1;draw->world_space=1;draw->vertex_colors=1;
                        draw->blend_source=8;draw->blend_destination=10;
                        draw->texture_stream=stream;draw->texture_slot=(uint16_t)texture_slot;
                        draw->scale[0]=draw->scale[1]=draw->scale[2]=1.0f;
                        draw->color=UINT32_MAX;draw->fog_override=1;draw->fog_power=0;
                        /* Source strip S,D,S,D -> shared quad S,S,D,D. */
                        const unsigned order[4]={0,2,1,3};
                        for(unsigned vertex=0;vertex<4u;++vertex) {
                            const NJS_TEXTURE_VTX *v=&quads[n].vertices[order[vertex]];
                            memcpy(draw->local_position[vertex],&v->x,3u*sizeof(float));
                            draw->uv[vertex][0]=v->u;draw->uv[vertex][1]=v->v;
                            draw->corner_color[vertex]=v->col;
                        }
                    }
                    ++count;
                }
                continue;
            }
            if(queue && (effect->id==365u || effect->id==366u)) {
                const uintptr_t address=(uintptr_t)effect->exp0,begin=(uintptr_t)s->effects;
                if(address<begin || address-begin>=sizeof(s->effects) || (address-begin)%sizeof(O_WRK) ||
                   ((const O_WRK *)effect->exp0)->flg!=2u)return UINT_MAX;
                if(effect->id==365u) {
                    const EFFSUB365_WORK *work=(const EFFSUB365_WORK *)effect->exp0;
                    const unsigned slot=(unsigned)(effect-s->effects);
                    const RecvxActorSourceRef ref=s->effect_texture_actor[slot];
                    const unsigned model=s->effect_texture_model[slot];
                    const RecvxRoomRuntimeView *room=owner->room_binding;
                    unsigned record=0,stream;
                    while(record<room->enemy_count && room->enemy_pool_slot[record]!=ref.slot)++record;
                    if(work->dtbl.num!=40u || effect->tex_id!=8 || record>=room->enemy_count ||
                       ref.slot>=128u || !ref.slot_generation || ref.room_generation!=s->room_generation ||
                       ref.slot_generation!=owner->model_slot_generation[ref.slot] ||
                       ref.slot_generation!=s->slot_generation[ref.slot] || s->actors[ref.slot].id!=17u ||
                       model>=16u || effect->txp[0]!=s->actors[ref.slot].mdl[model].texP ||
                       recvx_room_enemy_texture_stream(room,record,model,&stream,NULL,NULL,0))return UINT_MAX;
                    for(unsigned n=0;n<40u;++n) {
                        if(count<capacity) {
                            blood_sprite_command(&draws[count],&work->vtx_pos[n].x,work->size[n],work->size[n],
                                effect->tv[0].col,365,effect->type,8);
                            draws[count].texture_stream=stream;
                            draws[count].blend_destination=10;
                        }
                        ++count;
                    }
                } else {
                    const EFFSUB366_WORK *work=(const EFFSUB366_WORK *)effect->exp0;
                    if(work->dtbl.num!=16u)return UINT_MAX;
                    for(unsigned n=0;n<16u;++n) {
                        if(count<capacity) {
                            RecvxEffect3DDraw *draw=&draws[count];memset(draw,0,sizeof(*draw));
                            draw->id=366;draw->type=effect->type;draw->draw_enabled=1;
                            draw->triangle=1;draw->world_space=1;draw->vertex_colors=1;
                            draw->blend_source=8;draw->blend_destination=(uint8_t)effect->bl_dst;
                            memcpy(draw->local_position[0],&work->vtx_pos[n],3*sizeof(float));
                            memcpy(draw->local_position[1],&work->vtx_pos[n],3*sizeof(float));
                            memcpy(draw->local_position[2],&work->vtx_pos2[n],3*sizeof(float));
                            draw->local_position[1][0]+=0.2f;draw->local_position[1][1]+=0.3f;
                            draw->local_position[1][2]+=0.2f;
                            draw->corner_color[0]=draw->corner_color[1]=effect->tv[0].col;
                            draw->corner_color[2]=effect->tv[1].col;
                        }
                        ++count;
                    }
                }
                continue;
            }
            /* ID262 batches flame sprites in its source function queue.
             * Read the original reserved list once, in append order. */
            const int burst=queue && effect->id==262u;
            const int single_fire=queue?(effect->id==149u || effect->id==263u || effect->id==269u || effect->id==273u || effect->id==274u || effect->id==275u):effect->id==265u;
            const unsigned batch=burst?(unsigned)effect->ct0:(unsigned)single_fire;
            if(burst) {
                const uintptr_t ptr=(uintptr_t)effect->exp0,start=(uintptr_t)s->effects;
                if(batch>300u || ptr<start || ptr-start>=sizeof(s->effects) ||
                   (ptr-start)%sizeof(O_WRK) || ((const O_WRK *)effect->exp0)->flg!=2u)
                    return UINT_MAX;
            }
            const O_WRK *manager=effect;
            for(unsigned member=0;member<batch;++member) {
                if(burst) {
                    uint32_t slot;
                    memcpy(&slot,manager->exp0+4u*(1u+member),sizeof(slot));
                    if(slot>=512u || s->effects[slot].id!=263u ||
                       s->effects[slot].exp1!=(const unsigned char *)manager ||
                       s->effect_effect_parent[slot].slot_generation!=s->effect_epoch[manager-s->effects])
                        return UINT_MAX;
                    effect=&s->effects[slot];
                }
                if(count<capacity) {
                    RecvxEffect3DDraw *draw=&draws[count];
                    uint32_t stream=0,texture=0;
                    if(effect->tex_id<0 || effect->ani_ct<0 ||
                       alexia_texture(owner,(unsigned)effect->tex_id,
                           (unsigned)effect->ani_ct,&stream,&texture))return actor_draw_refused(s,effect,queue,entry,"flame-texture");
                    blood_sprite_command(draw,&effect->px,effect->sx,effect->sy,effect->tv[0].col,
                        effect->id,effect->type,(uint16_t)texture);
                    draw->texture_stream=stream;
                    draw->blend_destination=(uint8_t)effect->bl_dst;
                    draw->angle_z=effect->az;
                    /* bhEff_E14_MucusDraw uses already transformed world
                     * coordinates. Keep the parent transform single-use. */
                    const int mucus=effect->id==273u;
                    if(mucus)memset(draw->position,0,sizeof(draw->position));
                    const int billboard=!mucus && (effect->flg&0x100000u)!=0;
                    if(!billboard) {
                        draw->world_space=1;draw->angle_z=0;
                        draw->scale[0]=draw->scale[1]=draw->scale[2]=1;
                    }
                    for(unsigned corner=0;corner<4u;++corner) {
                        const NJS_TEXTURE_VTX *v=&effect->tv[corner];
                        draw->uv[corner][0]=v->u;draw->uv[corner][1]=v->v;
                        if(billboard || mucus)memcpy(draw->local_position[corner],&v->x,3u*sizeof(float));
                        else {
                            const float *m=effect->mtx[0];
                            for(unsigned axis=0;axis<3u;++axis)
                                draw->local_position[corner][axis]=v->x*effect->sx*m[axis]+
                                    v->y*effect->sy*m[axis+4]+v->z*effect->sz*m[axis+8];
                        }
                    }
                }
                ++count;
            }
            if(burst || single_fire)continue;
            const int scripted_sprite=effect->id==147u || effect->id==148u || effect->id==239u;
            const int room_dust_sprite=effect->id==161u || effect->id==171u || effect->id==216u;
            const int launcher_trail=effect->id==132u;
            const int grenade_sprite=effect->id==130u || effect->id==131u || effect->id==18u || launcher_trail;
            if ((queue && effect->id==354u) || (!queue &&
                (scripted_sprite || room_dust_sprite || grenade_sprite || effect->id==369u || effect->id==353u || effect->id==303u || effect->id==305u || effect->id==306u || effect->id==128u || effect->id==191u || effect->id==203u || effect->id==207u || effect->id==296u || effect->id==396u || effect->id==399u || effect->id==19u || effect->id == 5u || effect->id == 257u || effect->id==267u || effect->id==256u || effect->id==250u || effect->id==301u || effect->id==355u || effect->id==362u || effect->id==363u ||
                effect->id==371u || effect->id==372u || effect->id==373u || effect->id==253u ||
                effect->id==252u || effect->id==259u || effect->id==350u || effect->id==351u || effect->id==397u || effect->id==225u))) {
                if (count < capacity) {
                    RecvxEffect3DDraw *draw = &draws[count];
                    blood_sprite_command(draw, &effect->mtx[0][12], effect->sx, effect->sy,
                        effect->tv[0].col, effect->id, effect->type,
                        (uint16_t)((effect->id==252u || effect->id==253u || effect->id==306u)?effect->tex_id:(effect->stflg&0x20u)?effect->tex_id+effect->ani_ct:effect->ani_ct));
                    if((effect->bl_src!=8u && effect->bl_src!=11u &&
                        !(launcher_trail && effect->bl_src==9u && effect->bl_dst==10u)) ||
                        (effect->bl_dst!=3u && effect->bl_dst!=6u && effect->bl_dst!=10u))return actor_draw_refused(s,effect,queue,entry,"sprite-blend");
                    draw->blend_source=(uint8_t)effect->bl_src;
                    draw->blend_destination=(uint8_t)effect->bl_dst;
                    /* bhEff018 can spawn many overlapping dark puffs. Halve only
                     * their destination attenuation, leaving ID19/1 smoke alone. */
                    if (effect->id == 19u && effect->type == 3u && effect->bl_src == 11u &&
                        effect->bl_dst == 3u && draw->color == 0x60ffffffu)
                        draw->color = 0x30ffffffu;
                    /* bhEff252 and all eight bhEff306 presets use SYSTEM 8. */
                    if((effect->id==252u || effect->id==306u) &&
                       ((effect->stflg&0x20u) || effect->tex_id!=8 || effect->ani_ct))
                        return actor_draw_refused(s,effect,queue,entry,"fire-texture");
                    if(effect->id==259u && (!(effect->stflg&0x20u) || effect->tex_id!=2 || effect->ani_ct))
                        return UINT_MAX;
                    if(effect->stflg&0x20u) {
                        /* These sprites borrow the source enemy texture list,
                         * not the generic system blood atlas. Child sprites
                         * inherit its generation-stamped owner at emission. */
                        const size_t slot=(size_t)(effect-s->effects);
                        const RecvxActorSourceRef texture_ref=s->effect_texture_actor[slot];
                        const BH_PWORK *actor=NULL;
                        const int zombie_acid=effect->id==350u || effect->id==351u;
                        const int hunter_blood=effect->id==259u;
                        const int nosferatu_poison=effect->id==397u;
                        const int albinoid_electric=effect->id==353u || effect->id==354u;
                        const int checked_atlas=zombie_acid || hunter_blood || nosferatu_poison || albinoid_electric || effect->id==369u;
                        const int retained_texture=checked_atlas || effect->id==256u || effect->id==250u;
                        if(retained_texture) {
                            /* Texture ownership survives death in the same slot.
                             * A splash may link to the player yet still use the emitter texture. */
                            if(texture_ref.room_generation==s->room_generation && texture_ref.slot<128u &&
                               texture_ref.slot_generation && texture_ref.slot_generation==s->slot_generation[texture_ref.slot] &&
                               owner->model_slot_generation[texture_ref.slot]==texture_ref.slot_generation &&
                               s->effect_texture_model[slot]<16u &&
                               (zombie_acid?s->actors[texture_ref.slot].id==1u:
                                effect->id==369u?(effect->tex_id>=0 && effect->tex_id==
                                    recvx_actor_smoke_texture(s->actors[texture_ref.slot].id,effect->type)):
                                hunter_blood?s->actors[texture_ref.slot].id==5u:
                                albinoid_electric?s->actors[texture_ref.slot].id==22u:
                                nosferatu_poison?(s->effect_texture_model[slot]==0u &&
                                    s->actors[texture_ref.slot].id==15u):effect->id==256u?
                                    ((s->effect_texture_model[slot]==1u && s->actors[texture_ref.slot].id==3u) ||
                                     (s->effect_texture_model[slot]==2u && (s->actors[texture_ref.slot].id==12u || s->actors[texture_ref.slot].id==14u)) ||
                                     (s->effect_texture_model[slot]==6u && s->actors[texture_ref.slot].id==23u)):
                                (s->actors[texture_ref.slot].id<31u ||
                                 (s->actors[texture_ref.slot].id==53u && s->effect_texture_model[slot]==0u))) &&
                               s->actors[texture_ref.slot].mdl[s->effect_texture_model[slot]].texP==effect->txp[0])
                                actor=&s->actors[texture_ref.slot];
                        } else actor=recvx_actor_source_resolve((RecvxActorSourceState *)s,texture_ref);
                        if(!actor || (!retained_texture && !actor->mlwP)) {
                            fprintf(stderr,"Native boundary failure: boundary=actor.effect.texture-owner effect=%u slot=%zu generation=%llu\n",
                                effect->id,slot,(unsigned long long)owner->room_generation);
                            return UINT_MAX;
                        }
                        unsigned record=0;
                        const RecvxRoomRuntimeView *room=owner->room_binding;
                        for(;record<room->enemy_count;++record)
                            if(room->enemy_pool_slot[record]==s->effect_texture_actor[slot].slot)break;
                        const unsigned ordinal=s->effect_texture_model[slot];
                        RecvxMldBlockView texture_model={0};
                        if(record>=room->enemy_count || ordinal>=16u ||
                            recvx_room_enemy_texture_stream(room,record,ordinal,
                                &draw->texture_stream,checked_atlas?&texture_model:NULL,NULL,0)) {
                            fprintf(stderr,"Native boundary failure: boundary=actor.effect.texture-stream effect=%u slot=%zu actor=%u model=%u generation=%llu\n",
                                effect->id,slot,s->effect_texture_actor[slot].slot,ordinal,
                                (unsigned long long)owner->room_generation);
                            return UINT_MAX;
                        }
                        if(checked_atlas) {
                            NJS_TEXLIST *list=NULL;
                            uint32_t texture_count=0;
                            if(!model_texture_identity(&texture_model,&list) || !list || list!=effect->txp[0])
                                return actor_draw_refused(s,effect,queue,entry,"atlas-owner");
                            memcpy(&texture_count,(const unsigned char *)list+4u,sizeof(texture_count));
                            if(effect->tex_id<0 || (unsigned)effect->tex_id>=texture_count || effect->ani_ct!=0)
                                return actor_draw_refused(s,effect,queue,entry,"atlas-index");
                        }
                    }
                    if(grenade_sprite) {
                        const RecvxEffectRuntimeManifest *manifest=s->effect_pool?s->effect_pool->manifest:NULL;
                        unsigned selector=effect->id==130u?3u:effect->id==131u?2u:18u;
                        unsigned animation=0;
                        if(launcher_trail) {
                            selector=effect->type==1u?10u:2u;
                            animation=effect->type==1u?2u:effect->type==2u?1u:0u;
                        }
                        if(effect->id==130u && effect->type>=4u) {
                            selector=10u;
                            animation=effect->type==4u?2u:0u;
                        }
                        if(!manifest || effect->tex_id!=(int)selector || effect->ani_ct!=(int)animation ||
                           manifest->effect_texture_first[selector]+animation>=manifest->texture_slot_count)
                            return UINT_MAX;
                        draw->texture_slot=(uint16_t)(manifest->effect_texture_first[selector]+animation);
                        draw->vertex_colors=1;
                        for(unsigned corner=0;corner<4;++corner)
                            draw->corner_color[corner]=effect->tv[corner].col;
                    }
                    if(scripted_sprite) {
                        const unsigned selector=effect->id==147u?80u:effect->id==148u?4u:2u;
                        if(effect->tex_id!=(int)selector || effect->ani_ct<0)return UINT_MAX;
                        if(selector==80u) {
                            uint32_t stream=0,local=0;
                            if(recvx_room_effect_texture_selector(owner->room_binding,selector,
                                   (unsigned)effect->ani_ct,&stream,&local) || local>UINT16_MAX)return UINT_MAX;
                            draw->texture_stream=stream;
                            draw->texture_slot=(uint16_t)local;
                        } else {
                            const RecvxEffectRuntimeManifest *manifest=s->effect_pool?s->effect_pool->manifest:NULL;
                            if(!manifest || manifest->effect_texture_first[selector]+(unsigned)effect->ani_ct>=
                               manifest->effect_texture_first[selector+1u] ||
                               manifest->effect_texture_first[selector+1u]>manifest->texture_slot_count)return UINT_MAX;
                        }
                    }
                    if(room_dust_sprite) {
                        const int texture=effect->id==216u?66:55;
                        uint32_t stream=0,local_slot=0;
                        if(effect->tex_id!=texture || effect->ani_ct<0 ||
                           recvx_room_effect_texture_selector(owner->room_binding,(uint32_t)texture,
                               (uint32_t)effect->ani_ct,&stream,&local_slot)) {
                            fprintf(stderr,"Native boundary failure: boundary=effect.dust.texture-owner id=%u texture=%d animation=%d generation=%llu\n",
                                (unsigned)effect->id,effect->tex_id,effect->ani_ct,
                                (unsigned long long)owner->room_generation);
                            return UINT_MAX;
                        }
                        draw->texture_stream=stream;draw->texture_slot=(uint16_t)local_slot;
                        draw->vertex_colors=1;
                        for(unsigned corner=0;corner<4;++corner)
                            draw->corner_color[corner]=effect->tv[corner].col;
                    }
                    if(effect->id==225u) {
                        uint32_t stream=0,local_slot=0;
                        if(effect->tex_id!=428 || effect->ani_ct!=0 ||
                           recvx_room_effect_texture_selector(owner->room_binding,428u,0u,&stream,&local_slot))
                            return UINT_MAX;
                        draw->texture_stream=stream;draw->texture_slot=(uint16_t)local_slot;
                    }
                    if(effect->id==128u) {
                        if(!effect->type) {
                            if(effect->tex_id!=2 || effect->ani_ct!=1)return UINT_MAX;
                            draw->texture_slot=1;
                        } else {
                            uint32_t stream=0,local_slot=0;
                            if(effect->tex_id!=43 || effect->ani_ct!=0 ||
                               recvx_room_effect_texture_selector(owner->room_binding,43u,0u,&stream,&local_slot))
                                return UINT_MAX;
                            draw->texture_stream=stream;draw->texture_slot=(uint16_t)local_slot;
                        }
                    }
                    if(effect->id==191u || effect->id==203u || effect->id==207u || effect->id==267u) {
                        const unsigned texture=effect->id==191u?429u:effect->id==203u?60u:effect->id==267u?81u:62u;
                        uint32_t stream=0,local_slot=0;
                        if(effect->tex_id!=(int)texture || effect->ani_ct!=0 ||
                           recvx_room_effect_texture_selector(owner->room_binding,texture,0u,&stream,&local_slot)) {
                            fprintf(stderr,"Native boundary failure: boundary=effect.table.sprite-texture "
                                "id=%u texture=%u generation=%llu\n",
                                (unsigned)effect->id,texture,(unsigned long long)owner->room_generation);
                            return UINT_MAX;
                        }
                        draw->texture_stream=stream;draw->texture_slot=(uint16_t)local_slot;
                    }
                    if(effect->id==303u)draw->color=effect->tvp?effect->tvp[0].col:0u;
                    draw->angle_z = effect->az;
                    const NJS_TEXTURE_VTX *quad=effect->id==303u?effect->tvp:effect->tv;
                    if(!quad)return UINT_MAX;
                    for (unsigned corner = 0; corner < 4; ++corner) {
                        memcpy(draw->local_position[corner], &quad[corner].x, sizeof(float) * 3);
                        draw->uv[corner][0] = quad[corner].u;
                        draw->uv[corner][1] = quad[corner].v;
                    }
                    if(effect->id==303u) {
                        /* RAP display order is TL/BL/TR/BR; the shared quad
                         * consumer uses TL/TR/BL/BR. Swap the derived middle
                         * vertices and matching UVs, never the source work. */
                        float position[3],uv[2];
                        memcpy(position,draw->local_position[1],sizeof(position));
                        memcpy(uv,draw->uv[1],sizeof(uv));
                        memcpy(draw->local_position[1],draw->local_position[2],sizeof(position));
                        memcpy(draw->uv[1],draw->uv[2],sizeof(uv));
                        memcpy(draw->local_position[2],position,sizeof(position));
                        memcpy(draw->uv[2],uv,sizeof(uv));
                    }
                    if(!(effect->flg&0x100000u)) {
                        /* bhEff_3DSpriteDraw only discards rotation for its
                         * billboard bit. Effect363 rotates in world space. */
                        draw->world_space=1;draw->angle_z=0;
                        const float *matrix=effect->mtx[0];
                        for(unsigned corner=0;corner<4;++corner) {
                            const float x=quad[corner].x*effect->sx;
                            const float y=quad[corner].y*effect->sy;
                            const float z=quad[corner].z*effect->sz;
                            for(unsigned axis=0;axis<3;++axis)
                                draw->local_position[corner][axis]=x*matrix[axis]+y*matrix[4+axis]+z*matrix[8+axis];
                        }
                        draw->scale[0]=draw->scale[1]=draw->scale[2]=1;
                    }
                }
                ++count;
                /* Keep the straight-alpha flow, then add a quarter-strength copy
                 * at the same depth. Both draws borrow the same SYSTEM texture. */
                if (effect->id == 18u && (effect->type == 10u || effect->type == 11u) &&
                    effect->bl_src == 8u && effect->bl_dst == 6u) {
                    if (count < capacity) {
                        RecvxEffect3DDraw *glow = &draws[count];
                        *glow = draws[count - 1u];
                        glow->blend_destination = 10;
                        glow->color = 0x40ffffffu;
                        glow->vertex_colors = 0;
                    }
                    ++count;
                }
            } else if (!queue && effect->id == 300u) {
                /* Source bhDrawTrsEffect3D uses this 16-vertex triangle strip
                 * in world axes, not a billboard. Seven consecutive quads
                 * retain all fourteen triangles and the authored UVs. */
                for (unsigned start=0;start<14;start+=2) {
                    if (count<capacity) {
                        RecvxEffect3DDraw *draw=&draws[count];
                        blood_sprite_command(draw,&effect->px,1,1,effect->tvp[start].col,
                            300,effect->type,(uint16_t)effect->ani_ct);
                        draw->world_space=1;
                        for (unsigned corner=0;corner<4;++corner) {
                            memcpy(draw->local_position[corner],&effect->tvp[start+corner].x,3*sizeof(float));
                            draw->uv[corner][0]=effect->tvp[start+corner].u;
                            draw->uv[corner][1]=effect->tvp[start+corner].v;
                        }
                    }
                    ++count;
                }
            } else if(queue && effect->id==261u) {
                const RecvxSpotterWork *work=actor_spotter_fan(s,effect);
                if(!work)return UINT_MAX;
                for(unsigned n=0;n<work->draw_count;++n) {
                    if(count<capacity)draws[count]=work->draws[n];
                    ++count;
                }
            } else if(queue && effect->id==270u) {
                const size_t slot=(size_t)(effect-s->effects);
                BH_PWORK *parent=recvx_actor_source_resolve((RecvxActorSourceState *)s,s->effect_parent[slot]);
                if(!parent || parent!=(BH_PWORK *)effect->lkwkp || s->effect_parent[slot].slot>=128u)return UINT_MAX;
                const RecvxAlfredSourceExpansion *work=&s->alfred[s->effect_parent[slot].slot];
                if(work->effect!=effect || work->effect_epoch!=s->effect_epoch[slot] || work->laser_draw_count>24u)return UINT_MAX;
                for(unsigned n=0;n<work->laser_draw_count;++n) {
                    if(count<capacity)draws[count]=work->laser_draws[n];
                    ++count;
                }
            } else if(queue && effect->id==260u) {
                const unsigned slot=(unsigned)(effect-s->effects);
                const RecvxActorSourceRef reservation=s->effect_effect_parent[slot];
                const RecvxActorSourceRef texture=s->effect_texture_actor[slot];
                if(reservation.room_generation!=s->room_generation || reservation.slot>=512u ||
                   !reservation.slot_generation || reservation.slot_generation!=s->effect_epoch[reservation.slot] ||
                   effect->exp0!=(const unsigned char *)&s->effects[reservation.slot] ||
                   s->effects[reservation.slot].flg!=2u || texture.room_generation!=s->room_generation ||
                   texture.slot>=128u || !texture.slot_generation ||
                   texture.slot_generation!=s->slot_generation[texture.slot] ||
                   texture.slot_generation!=owner->model_slot_generation[texture.slot] ||
                   s->actors[texture.slot].id!=6u || s->effect_texture_model[slot]!=1u ||
                   !effect->txp[0] || s->actors[texture.slot].mdl[1].texP!=effect->txp[0] ||
                   effect->tex_id<1 || effect->tex_id>4 || effect->bl_src!=8u || effect->bl_dst!=3u)
                    return UINT_MAX;
                const P_WRK *work=(const P_WRK *)effect->exp0;
                if(work->num!=32)return UINT_MAX;
                const RecvxRoomRuntimeView *room=owner->room_binding;
                unsigned record=0;
                while(record<room->enemy_count && room->enemy_pool_slot[record]!=texture.slot)++record;
                uint32_t stream=0, texture_count=0;
                RecvxMldBlockView texture_model={0};
                NJS_TEXLIST *list=NULL;
                if(recvx_room_enemy_texture_stream(room,record,1u,&stream,&texture_model,NULL,0) ||
                   !model_texture_identity(&texture_model,&list) || list!=effect->txp[0])return UINT_MAX;
                memcpy(&texture_count,(const unsigned char *)list+4u,sizeof(texture_count));
                if((unsigned)effect->tex_id>=texture_count)return UINT_MAX;
                for(int n=0;n<work->num;++n) {
                    if(count<capacity) {
                        RecvxEffect3DDraw *draw=&draws[count];
                        blood_sprite_command(draw,&work->pos[n].x,work->sx,work->sy,work->col,
                            260,effect->type,(uint16_t)effect->tex_id);
                        draw->texture_stream=stream;
                        draw->blend_destination=3;
                    }
                    ++count;
                }
            } else if(queue && (effect->id==254u || effect->id==217u || effect->id==143u || effect->id==264u)) {
                const uintptr_t p=(uintptr_t)effect->exp0,b=(uintptr_t)s->effects;
                if(p<b || p-b>=sizeof(s->effects) || (p-b)%sizeof(O_WRK))return actor_draw_refused(s,effect,queue,entry,"particle-storage");
                const O_WRK *reservation=(const O_WRK *)effect->exp0;
                const P_WRK *work=(const P_WRK *)effect->exp0;
                if(reservation->flg!=2u || work->num<0 || work->num>48 ||
                   ((effect->id==217u || effect->id==143u || effect->id==264u) && work->num!=16))return actor_draw_refused(s,effect,queue,entry,"particle-count");
                for(int n=0;n<work->num;++n) {
                    if(count<capacity) {
                        blood_sprite_command(&draws[count],&work->pos[n].x,work->sx,work->sx,
                            work->col,effect->id,effect->type,0);
                        if(effect->id==143u || effect->id==264u) {
                            uint32_t stream=0,texture=0;
                            if(effect->tex_id<0 || effect->tex_id>=4 ||
                               alexia_texture(owner,4u,(unsigned)effect->tex_id,
                                   &stream,&texture))return actor_draw_refused(s,effect,queue,entry,"particle-texture");
                            draws[count].scale[1]=work->sy;
                            draws[count].texture_stream=stream;draws[count].texture_slot=(uint16_t)texture;
                            draws[count].blend_destination=10;
                        } else draws[count].particle_polygon=1;
                    }
                    ++count;
                }
            } else if (queue && effect->id == 302u) {
                const E02_WORK *work = (const E02_WORK *)effect->exp0;
                if(recvx_actor_particle_draw_kind(effect->type)==2) {
                    RecvxActorParticleLine lines[96];unsigned line_count=0;
                    if(recvx_actor_source_particle_lines((RecvxActorSourceState *)s,
                            (unsigned)(effect-s->effects),lines,96,&line_count) || line_count>96)
                        return UINT_MAX;
                    for(unsigned n=0;n<line_count;++n) {
                        if(count<capacity) {
                            RecvxEffect3DDraw *draw=&draws[count];memset(draw,0,sizeof(*draw));
                            draw->id=302;draw->type=effect->type;draw->draw_enabled=1;
                            draw->line=1;draw->world_space=1;draw->vertex_colors=1;
                            draw->blend_source=8;draw->blend_destination=6;
                            for(unsigned vertex=0;vertex<2;++vertex) {
                                memcpy(draw->local_position[vertex],lines[n].position[vertex],3*sizeof(float));
                                draw->corner_color[vertex]=lines[n].color[vertex];
                            }
                        }
                        ++count;
                    }
                    continue;
                }
                for (int stage = work->stg_stt; stage < work->stg_stt + work->stg_num; ++stage)
                    for (unsigned vertex = 0; vertex < 16; ++vertex) {
                        if (count < capacity)
                            blood_sprite_command(&draws[count], &work->stg_buf[stage][vertex].x,
                                work->stg_scl[stage], work->stg_scl[stage],
                                (uint32_t)work->stg_col[stage], 302, effect->type,
                                (uint16_t)(work->stg_tim[stage] & 3));
                        ++count;
                    }
            }
        }
    }
    if(pass!=RECVX_ACTOR_EFFECT_DRAW_ORDINARY)return count;
    /* Publish the flash as a derived ID130/2 sprite, after the flow. This keeps
     * it in the same room OT and fog pass, with a resolved SYSTEM slot like
     * the other grenade sprites. Only the atlas and scale come from ID19/0. */
    for (unsigned slot = 0; slot < 512u; ++slot) {
        const RecvxFlameFlash *flash = &s->flame_flashes[slot];
        if (!flash->tick) continue;
        const UV_WORK *uv = recvx_actor_flame_flash_uv(flash->tick);
        const RecvxEffectRuntimeManifest *manifest = s->effect_pool ? s->effect_pool->manifest : NULL;
        if (!uv || !manifest || manifest->effect_texture_first[19] >= manifest->texture_slot_count ||
            !isfinite(flash->center[0]) || !isfinite(flash->center[1]) || !isfinite(flash->center[2]))
            return UINT_MAX;
        if (count < capacity) {
            RecvxEffect3DDraw *draw = &draws[count];
            const float size = 8.0f * 2.5f; /* bhEff019 scale and bhEff130 type-0 multiplier */
            blood_sprite_command(draw, flash->center, size * uv->xs, size * uv->ys,
                UINT32_MAX, 130u, 2u, manifest->effect_texture_first[19]);
            draw->blend_destination = 10;
            for (unsigned corner = 0; corner < 4u; ++corner) {
                draw->local_position[corner][1] = -draw->local_position[corner][1];
                draw->uv[corner][0] = uv->u + ((corner & 1u) ? uv->xs : 0.0f);
                draw->uv[corner][1] = uv->v + ((corner & 2u) ? uv->ys : 0.0f);
            }
        }
        ++count;
    }
    for(unsigned entry=0;entry<s->system.ef_poln;++entry) {
        const O_WRK *op=s->system.ef_pol[entry];
        if(!(op->flg&1u) || (op->flg&0x1000000u) || (op->stflg&0x1000000u) ||
           ((s->system.gm_flg&0x4000u) && (op->mdflg&0x40u)))continue;
        const RecvxEffectInstancePool *pool=s->effect_pool;
        if(op->id!=13u || !pool || !pool->manifest || !pool->graph)return UINT32_MAX;
        unsigned first=0,b=0;
        for(;b<pool->manifest->block_count;++b) {
            if(pool->manifest->blocks[b].effect_index==13u)break;
            first+=pool->manifest->blocks[b].object_count;
        }
        if(b==pool->manifest->block_count || op->mdlver>=pool->manifest->blocks[b].object_count ||
           first+op->mdlver>=pool->graph->object_count || op->tex_id<0 || op->ani_ct<0)
            return UINT32_MAX;
        /* bhDrawPolEffect rebases ef_tlist directly. Only sprite queues use ef_tn. */
        const unsigned texture_count=pool->manifest->texture_slot_count;
        const unsigned texture_base=(unsigned)op->tex_id;
        if(texture_base>=texture_count || (unsigned)op->ani_ct>=texture_count-texture_base)
            return UINT32_MAX;
        const unsigned start=count<capacity?count:capacity;
        float matrix[16];memcpy(matrix,op->mtx[0],sizeof(matrix));
        for(unsigned axis=0;axis<3;++axis)for(unsigned row=0;row<4;++row)
            matrix[axis*4+row]*=(&op->sx)[axis];
        const unsigned n=recvx_effect_polygon_draws(pool->manifest,pool->graph->nodes[first+op->mdlver].model,
            matrix,op->tex_id+op->ani_ct,draws?draws+start:NULL,capacity-start);
        if(n==UINT32_MAX)return n;
        for(unsigned i=0;i<n && i<capacity-start;++i) {
            draws[start+i].id=op->id;
            draws[start+i].type=op->type;
        }
        count+=n;
    }
    return count;
}

unsigned recvx_room_actor_graph_grenade_overlays(const RecvxActorGraphRoomOwner *owner,
    uint64_t generation,uint32_t game_flags,uint32_t *colors,unsigned capacity)
{
    if(!owner || !owner->attached) return 0;
    const RecvxActorSourceState *s=&owner->source;
    if(owner->room_generation!=generation || s->room_generation!=generation ||
       s->system.ef_ntx2dn>sizeof(s->system.ef_ntx2d)/sizeof(s->system.ef_ntx2d[0]))
        return UINT_MAX;
    unsigned count=0;
    for(unsigned i=0;i<s->system.ef_ntx2dn;++i) {
        const O_WRK *op=s->system.ef_ntx2d[i];
        const uintptr_t base=(uintptr_t)s->effects,address=(uintptr_t)op;
        if(address<base || address-base>=sizeof(s->effects) || (address-base)%sizeof(*op))
            return UINT_MAX;
        if(!(op->flg&1u) || ((op->flg|op->stflg)&0x1000000u) ||
           ((game_flags&0x4000u) && (op->mdflg&0x40u)))continue;
        if(op->id!=130u || op->type!=3u || op->pn!=4 || op->pvp!=op->pv ||
           op->pv[0].x!=0.0f || op->pv[0].y!=0.0f || op->pv[1].x!=640.0f || op->pv[1].y!=0.0f ||
           op->pv[2].x!=0.0f || op->pv[2].y!=480.0f || op->pv[3].x!=640.0f || op->pv[3].y!=480.0f)
            return UINT_MAX;
        for(unsigned corner=1;corner<4u;++corner)
            if(op->pv[corner].col!=op->pv[0].col)return UINT_MAX;
        if(colors && count<capacity)colors[count]=op->pv[0].col;
        ++count;
    }
    return count;
}

int recvx_room_actor_graph_destroy(RecvxActorGraphRoomOwner *owner)
{
    if (!owner) return RECVX_ROOM_OK;
    /* An attached graph still lends identities to its room view. Retire that
     * binding before freeing model/effect storage; refusal retains both. */
    if (owner->attached) {
        const int retired = recvx_room_actor_graph_detach(owner->room_binding, owner);
        if (retired) return retired;
    } else if (release_source_effects(owner)) {
        return RECVX_ROOM_REQUIRED;
    }
    release_source_collision(owner);
    release_nodes(owner);
    release_motion_bridge((RecvxRoomMotionBridge *)owner->source_motion_bridge);
    owner->source_room_motion = NULL;
    owner->source_motion_bridge = NULL;
    free(owner);
    return RECVX_ROOM_OK;
}

unsigned recvx_room_actor_graph_actor_count(const RecvxActorGraphRoomOwner *owner)
{
    return owner && owner->attached ? owner->source.system.ewk_n : 0;
}

int recvx_room_actor_graph_enemy_object_slot(const RecvxRoomRuntimeView *room,
    unsigned index,unsigned *slot)
{
    if(!room || !slot)return -1;
    const RecvxActorGraphRoomOwner *owner=room->actor_graph_owner;
    if(!owner)return 0;
    if(!owner->attached || owner->room_binding!=room || !owner->room_generation ||
       room->actor_graph_generation!=owner->room_generation ||
       owner->source.room_generation!=owner->room_generation ||
       owner->source.system.ewk_n>RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
       owner->source.system.en_objn>owner->source.system.ewk_n)return -1;
    if(index>=owner->source.system.en_objn)return 0;
    const uintptr_t base=(uintptr_t)owner->source.actors;
    const uintptr_t address=(uintptr_t)owner->source.system.en_obj[index];
    if(address<base || address-base>=sizeof(owner->source.actors) ||
       (address-base)%sizeof(BH_PWORK))return -1;
    const unsigned found=(unsigned)((address-base)/sizeof(BH_PWORK));
    if(found>=owner->source.system.ewk_n || !owner->source.slot_generation[found])return -1;
    *slot=found;
    return 1;
}

int recvx_room_actor_graph_search_near_enemy(const RecvxRoomRuntimeView *room,
    const RecvxActorGraphRoomOwner *owner,const float origin[3],int32_t angle_y,
    int32_t angle_range,float length)
{
    if(recvx_room_actor_graph_validate(room,owner,NULL,0))return RECVX_ACTOR_SOURCE_INVALID;
    return recvx_actor_source_search_near_enemy((RecvxActorSourceState *)&owner->source,
        origin,angle_y,angle_range,length);
}

int recvx_room_actor_graph_sound_collision(const RecvxRoomRuntimeView *room,
    RecvxActorGraphRoomOwner *owner,const float camera[3],const float position[3],int *attenuation)
{
    if(recvx_room_actor_graph_validate(room,owner,NULL,0))return RECVX_ACTOR_SOURCE_REQUIRED;
    RecvxActorSourceState *s=&owner->source;
    if(s->entered || recvx_actor_source_active || s->model_borrow_count)return RECVX_ACTOR_SOURCE_REQUIRED;
    if(room->state.flags&2u) {
        const unsigned count=room->collision.counts[0];
        if(count>65536u || count!=owner->collision_snapshot.counts[0] ||
           s->collision!=&owner->collision_snapshot || s->room.walp!=owner->source_walls ||
           s->room.wal_n<0 || (unsigned)s->room.wal_n!=count ||
           room->collision.records[0]!=owner->collision_snapshot.records[0] ||
           (count && (!owner->source_walls || !room->collision.records[0])))return RECVX_ACTOR_SOURCE_REQUIRED;
        for(unsigned i=0;i<count;++i)copy_room_atr(&room->collision.records[0][i],&owner->source_walls[i]);
    }
    return recvx_actor_source_sound_collision(s,room->state.flags,camera,position,attenuation);
}

static int active_model_view(const RecvxRoomEnemyModel *model,
    RecvxRoomObjectPose **pose, RecvxRoomObjectWork **work, unsigned *count,
    char *error, size_t error_size)
{
    if (!model || !model->object_count || model->object_count > 256u ||
        (!pose && !work) || !count || (pose && !model->pose) || (work && !model->object_work))
        return fail(error, error_size, "actor graph model pose/work is not bound");
    if (pose) *pose = model->pose;
    if (work) *work = model->object_work;
    *count = model->object_count;
    if (model->mask_control && model->mask_control->initialized) {
        RecvxRoomFaceHierarchy *face = model->face_hierarchy;
        if (!face || model->mask_control != face->control ||
            !face->count || face->count > 256u ||
            face->count != model->object_count + face->inserted_count)
            return require_owner(error, error_size, "actor graph active MASK hierarchy is stale");
        if (pose) *pose = RECVX_ROOM_FACE_POSE(face);
        if (work) *work = RECVX_ROOM_FACE_WORK(face);
        *count = face->count;
    }
    return RECVX_ROOM_OK;
}

static int copy_nodes(const RecvxRoomEnemyModel *model, NJS_CNK_OBJECT **output,
    uint32_t *count, char *error, size_t error_size)
{
    RecvxRoomObjectPose *pose;
    RecvxRoomObjectWork *work;
    unsigned active_count;
    if (!output || !count || active_model_view(model, &pose, &work,
            &active_count, error, error_size)) return RECVX_ROOM_REQUIRED;
    const RecvxRoomFaceHierarchy *face = model->mask_control && model->mask_control->initialized ?
        model->face_hierarchy : NULL;
    NJS_CNK_OBJECT *nodes = (NJS_CNK_OBJECT *)calloc(active_count, sizeof(*nodes));
    if (!nodes) return fail(error, error_size, "actor graph node allocation failed");
    const int topology=bind_node_links(nodes,pose,active_count,error,error_size);
    if(topology) { free(nodes);return topology; }
    for (uint32_t i = 0; i < active_count; ++i) {
        memcpy(nodes[i].pos, pose[i].position, sizeof(nodes[i].pos));
        memcpy(nodes[i].ang, pose[i].angles, sizeof(nodes[i].ang));
        nodes[i].evalflags = face ? face->eval_flags[i] : model->node_flags.values && i < model->node_flags.count ?
            model->node_flags.values[i] : 0;
        nodes[i].model = NULL;
    }
    *output = nodes;
    *count = active_count;
    return RECVX_ROOM_OK;
}

static int import_cerberus_materials(RecvxActorGraphRoomOwner *owner,
    const RecvxRoomRuntimeView *room, unsigned slot, unsigned ordinal, unsigned record)
{
    const RecvxRoomEnemyModel *model = &room->enemy_models[record].models[ordinal];
    const RecvxRoomResourceView *resource = room->resource;
    if (!resource || !resource->data || model->offset > resource->size ||
        model->size > resource->size-model->offset) return 0;
    unsigned char *data = malloc(model->size);
    NJS_CNK_MODEL *materials = calloc(model->object_count,sizeof(*materials));
    if (!data || !materials) { free(data); free(materials); return 0; }
    owner->material_data[slot][ordinal] = data;
    owner->materials[slot][ordinal] = materials;
    memcpy(data,resource->data+model->offset,model->size);
    RecvxMldBlockView block;
    if (recvx_effect_parse_mld(data,model->size,&block) || block.object_count!=model->object_count) return 0;
    for (unsigned node=0;node<block.object_count;++node) {
        RecvxMldObjectView object; RecvxCnkModelView cnk;
        if (recvx_effect_mld_object(&block,node,&object)) return 0;
        if (!object.model_offset || object.model_offset==UINT32_MAX) continue;
        if (recvx_effect_mld_model(&block,&object,&cnk)) return 0;
        const size_t start=0x10u+cnk.plist_offset;
        size_t cursor=start;
        for (;;) {
            RecvxCnkChunkView chunk;size_t next;
            if (recvx_effect_walk_cnk(data,model->size,cursor,&chunk,&next)) return 0;
            cursor=next;
            if (chunk.terminator) { cursor+=2u; break; }
        }
        if (start%2 || cursor<start || cursor>model->size) return 0;
        materials[node].plist=(short *)(data+start);
        materials[node].plist_size=cursor-start;
        owner->model_nodes[slot][ordinal][node].model=&materials[node];
    }
    return 1;
}

/* Bind the immutable CNK streams into the native source object view.  The
 * copied MLD remains a room-generation resource owner; only its validated
 * vertex/primitive pointers are borrowed by the original morph family. */
static int import_model_streams(RecvxActorGraphRoomOwner *owner,
    const RecvxRoomRuntimeView *room, unsigned slot, unsigned ordinal, unsigned record,
    char *error, size_t error_size)
{
    const RecvxRoomEnemyModel *model = &room->enemy_models[record].models[ordinal];
    const RecvxRoomResourceView *resource = room->resource;
    if (!resource || !resource->data || model->offset > resource->size ||
        model->size > resource->size - model->offset || model->size < 0x10u) return 1;
    if (!owner->material_data[slot][ordinal]) {
        owner->material_data[slot][ordinal] = (unsigned char *)malloc(model->size);
        owner->materials[slot][ordinal] = (NJS_CNK_MODEL *)calloc(model->object_count,
            sizeof(*owner->materials[slot][ordinal]));
        if (!owner->material_data[slot][ordinal] || !owner->materials[slot][ordinal])
            return 0;
        memcpy(owner->material_data[slot][ordinal], resource->data + model->offset, model->size);
    }
    RecvxMldBlockView block;
    if (recvx_effect_parse_mld(owner->material_data[slot][ordinal], model->size, &block) ||
        block.object_count != model->object_count) return 0;
    unsigned node;
    for (node = 0; node < block.object_count; ++node) {
        RecvxMldObjectView object;
        if (recvx_effect_mld_object(&block, node, &object)) goto invalid_stream;
        if (object.model_offset == UINT32_MAX) continue;
        NJS_CNK_MODEL *native = &owner->materials[slot][ordinal][node];
        owner->model_nodes[slot][ordinal][node].model = native;
        RecvxCnkModelView cnk;
        if (recvx_effect_mld_model(&block, &object, &cnk) ||
            cnk.vlist_offset == UINT32_MAX || cnk.vlist_offset >= model->size - 0x10u)
            goto invalid_stream;
        const size_t vstart = 0x10u + (size_t)cnk.vlist_offset;
        native->vlist = (int *)(owner->material_data[slot][ordinal] + vstart);
        native->vlist_size = model->size - vstart;
        /* An authored morph target can supply vertices without primitives. */
        if (cnk.plist_offset == UINT32_MAX) {
            native->plist = NULL;
            native->plist_size = 0;
            continue;
        }
        if (cnk.plist_offset >= model->size - 0x10u) goto invalid_stream;
        const size_t pstart = 0x10u + (size_t)cnk.plist_offset;
        size_t cursor = pstart;
        for (;;) {
            RecvxCnkChunkView chunk; size_t next;
            if (recvx_effect_walk_cnk(owner->material_data[slot][ordinal], model->size,
                                       cursor, &chunk, &next)) goto invalid_stream;
            cursor = next;
            if (chunk.terminator) { cursor += 2u; break; }
        }
        if (cursor < pstart || cursor > model->size) goto invalid_stream;
        native->plist = (short *)(owner->material_data[slot][ordinal] + pstart);
        native->plist_size = cursor - pstart;
    }
    return 1;

invalid_stream:
    if (error && error_size)
        snprintf(error, error_size, "boundary=actor.model.streams record=%u slot=%u id=%u model=%u node=%u",
            record, slot, (unsigned)room->enemies[record].id, ordinal, node);
    return 0;
}

int recvx_room_steve_finish(const RecvxRoomRuntimeView *room, RecvxSteveFinishView *view)
{
    const RecvxActorGraphRoomOwner *o=room?room->actor_graph_owner:NULL;
    if(!view || !o || !o->attached || o->room_binding!=room || !o->player_bound ||
       !o->room_generation || room->actor_graph_generation!=o->room_generation)return 0;
    const RecvxSteveFinish *f=&o->source.steve_finish;
    if(!f->kind || f->attacker.room_generation!=o->room_generation ||
       f->player!=(unsigned)o->source.system.ply_id || o->source.player.hp>=0)return 0;
    view->kind=f->kind;view->age=f->age;view->split_age=f->split_age;
    view->crawl_steps=f->crawl_steps;view->yaw=f->yaw;view->grounded=f->grounded;
    view->lower_count=f->lower_count;
    view->chain=f->chain_age?f->chain:NULL;
    view->relaxed=f->hands_ready?f->relaxed:NULL;
    memcpy(view->release,f->release,sizeof(view->release));
    view->lower_work=f->lower_work;view->lower_pose=f->lower_pose;
    memcpy(view->origin,f->origin,sizeof(view->origin));
    return 1;
}

int recvx_room_actor_graph_hunter_decapitation(const RecvxRoomRuntimeView *room,
    RecvxHunterDecapitationView *view)
{
    const RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!view || !recvx_actor_hunter_decapitation_enabled() || !owner ||
       !owner->attached || owner->room_binding!=room || !owner->player_bound ||
       !owner->room_generation || owner->room_generation!=room->actor_graph_generation)return 0;
    const RecvxActorSourceState *s=&owner->source;
    if(s->room_generation!=owner->room_generation ||
       s->hunter_decapitation.generation!=owner->room_generation ||
       s->hunter_decapitation.player>=4u || s->hunter_decapitation.player!=(unsigned)s->system.ply_id ||
       s->player.hp>=0)return 0;
    view->age=s->system.gfrm_ct-s->hunter_decapitation.frame;
    view->floor_y=s->hunter_decapitation.floor_y;
    memcpy(view->head_basis,s->hunter_decapitation.head_basis,sizeof(view->head_basis));
    memcpy(view->direction,s->hunter_decapitation.direction,sizeof(view->direction));
    view->hold=0;
    view->landed=s->hunter_decapitation.landed;
    view->roll=s->hunter_decapitation.roll;
    memcpy(view->center,s->hunter_decapitation.center,sizeof(view->center));
    if(s->hunter_decapitation.carry) {
        const BH_PWORK *hunter=recvx_actor_source_resolve((RecvxActorSourceState *)s,
            s->hunter_decapitation.hunter);
        if (hunter && hunter->id==5u && hunter->mlwP &&
            source_model_joint((void *)owner,hunter->mlwP,s->hunter_decapitation.hold_joint)) {
            memcpy(view->hold_matrix,hunter->mlwP->owP[s->hunter_decapitation.hold_joint].mtx,
                16u*sizeof(float));
            view->hold=1;
        } else if(s->hunter_decapitation.claw_valid) {
            memcpy(view->hold_matrix,s->hunter_decapitation.last_claw,sizeof(view->hold_matrix));
            view->hold=1;
        }
    }
    return 1;
}

unsigned recvx_room_actor_graph_leg_age(const RecvxRoomRuntimeView *room,unsigned slot,uint64_t generation,unsigned side)
{
    const RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!owner || !owner->attached || slot>=owner->source.system.ewk_n || side>1u ||
       owner->source.slot_generation[slot]!=generation || !(owner->source.actors[slot].flg&1u))return 64u;
    const RecvxLegCut *leg=&owner->source.wounds[slot].legs[side];
    return leg->active?leg->age:64u;
}

static int axe_assets_available;
void recvx_room_axe_assets(int available)
{
    axe_assets_available = available != 0;
}

int recvx_room_axe_drop(const RecvxRoomRuntimeView *room,float position[3],int take)
{
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!owner || !owner->attached || owner->room_generation!=room->actor_graph_generation)return 0;
    RecvxActorSourceState *s=&owner->source;
    if(!axe_assets_available || s->system.stg_no!=9 || s->system.rom_no!=28)return 0;
    for(unsigned slot=0;slot<128u && slot<s->system.ewk_n;++slot) {
        RecvxActorChildExpansion *w=&s->child_work[slot];
        if(s->actors[slot].id!=17u || !w->owner_generation || w->owner_generation!=s->slot_generation[slot] ||
           w->axe_dropped!=1u || !w->defeat_tick)continue;
        if(position)memcpy(position,&w->drop_position,3*sizeof(float));
        if(take)w->axe_dropped=2u;
        return 1;
    }
    return 0;
}

int recvx_room_tyrant_claws(const RecvxRoomRuntimeView *room,unsigned slot,unsigned model,float matrices[3][16])
{
    /* Read the current ef_fnc image without advancing it. Repeated mirror,
     * frozen and ordinary draws use the same arm transform. */
    const RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!owner || !owner->attached || !matrices || slot>=128u || model>=16u ||
       room->actor_graph_generation!=owner->room_generation)return -1;
    const RecvxActorSourceState *s=&owner->source;
    if(s->room_generation!=owner->room_generation || s->system.ef_fncn>512u)return -1;
    const ML_WORK *arm=&s->actors[slot].mdl[model];
    int mask=0;
    for(unsigned q=0;q<s->system.ef_fncn;++q) {
        const O_WRK *op=s->system.ef_fnc[q];
        if(!op || op->id!=312u || !actor_effect_visible(s,op,1u))continue;
        const unsigned n=(unsigned)(op-s->effects);
        if(n>=512u)return -1;
        const RecvxTyrantRapWork *w=&s->tyrant_rap[n];
        if(w->parent_slot!=slot)continue;
        if(!w->effect_epoch || w->effect_epoch!=s->effect_epoch[n] ||
           w->room_generation!=s->room_generation || w->parent_generation!=s->slot_generation[slot] ||
           w->claw_model!=model || w->claw_node<TY_OBJ_CLAW0 || w->claw_node>TY_OBJ_CLAW2 ||
           !arm->objP || w->claw_node>=arm->obj_num || &arm->objP[w->claw_node]!=w->claw.prm.object ||
           w->claw.prm.texP!=arm->texP || w->claw.mtxP!=&w->claw.mtx_buf || w->claw.mode!=1)
            return -1;
        const unsigned blade=w->claw_node-TY_OBJ_CLAW0;
        if(mask&(1<<blade))return -1;
        memcpy(matrices[blade],w->claw.mtx_buf,sizeof(w->claw.mtx_buf));
        mask|=1<<blade;
    }
    return mask;
}

int recvx_room_axe_detached(const RecvxRoomRuntimeView *room,unsigned slot)
{
    const RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!owner || !owner->attached || slot>=128u)return 0;
    const RecvxActorSourceState *s=&owner->source;
    const RecvxActorSourceRef parent=s->linked_parent[slot];
    if(s->actors[slot].id!=31u || parent.slot>=128u || !parent.slot_generation ||
       owner->room_generation!=room->actor_graph_generation || parent.room_generation!=owner->room_generation ||
       parent.slot_generation!=s->slot_generation[parent.slot])return 0;
    const RecvxActorChildExpansion *w=&s->child_work[parent.slot];
    return axe_assets_available && s->actors[parent.slot].id==17u && w->owner_generation==s->slot_generation[parent.slot] &&
        w->axe_dropped && w->defeat_tick;
}

unsigned recvx_room_spotter_damage(const RecvxRoomRuntimeView *room,unsigned slot,float position[3])
{
    const RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!owner || !owner->attached || slot>=128u || slot>=owner->source.system.ewk_n)return 0;
    const RecvxActorSourceState *s=&owner->source;
    const BH_PWORK *actor=&s->actors[slot];
    if(actor->id!=11u || !(actor->flg&1u) || (actor->stflg&0x1000000u) ||
       s->spotter[slot].owner_generation!=s->slot_generation[slot])return 0;
    if(position)memcpy(position,&actor->px,3u*sizeof(float));
    return s->spotter[slot].disabled_ticks;
}

unsigned recvx_room_actor_graph_drag(const RecvxRoomRuntimeView *room,const RecvxDragSegment **segments)
{
    const RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!segments || !owner || !owner->attached || !recvx_actor_head_gore_enabled())return 0;
    *segments=owner->source.drag;
    return owner->source.drag_count;
}

static int wound_plane(const float *base,const float *tip,float fraction,RecvxActorHeadGoreView *view)
{
    float length=0;
    for(unsigned axis=0;axis<3;++axis) {
        view->lateral[axis]=base[axis];
        view->normal[axis]=tip[12+axis]-base[12+axis];
        length+=view->normal[axis]*view->normal[axis];
    }
    if(!isfinite(length) || length<=0.000001f)return -RECVX_ROOM_REQUIRED;
    length=sqrtf(length);
    for(unsigned axis=0;axis<3;++axis) {
        view->origin[axis]=base[12+axis]+fraction*view->normal[axis];
        view->normal[axis]/=length;
        if(!isfinite(view->origin[axis]) || !isfinite(view->lateral[axis]))return -RECVX_ROOM_REQUIRED;
    }
    return 1;
}

int recvx_room_actor_graph_legs(const RecvxRoomRuntimeView *room,unsigned slot,RecvxLegGoreView *view)
{
    if(!recvx_actor_head_gore_enabled())return 0;
    const RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!view || !owner || slot>=owner->source.system.ewk_n)return -RECVX_ROOM_REQUIRED;
    const BH_PWORK *actor=&owner->source.actors[slot];
    if(!(actor->flg&1u) || actor->id!=1u)return 0;
    view->body=(actor->flg&0x80u)?0u:1u;
    if(!view->body) {
        const RecvxActorSourceRef parent=owner->source.linked_parent[slot];
        const BH_PWORK *body=recvx_actor_source_resolve((RecvxActorSourceState *)&owner->source,parent);
        if(!body || body->id!=1u || actor->lkwkp!=(const unsigned char *)body)return -RECVX_ROOM_REQUIRED;
        /* The linked upper-body controller only evaluates nodes 8 and up.
         * Its lower joint matrices are not a second leg pose. */
        actor=body;slot=parent.slot;
    }
    const RecvxEnemyWounds *wound=&owner->source.wounds[slot];
    if(!wound->legs[0].active && !wound->legs[1].active)return 0;
    view->slot=slot;
    view->generation=owner->source.slot_generation[slot];
    if(owner->source.zombie[slot].owner_generation!=view->generation ||
       actor->exp0!=owner->source.zombie[slot].scalar.bytes || !actor->mlwP || !actor->mlwP->owP || actor->mlwP->obj_num!=18u)return -RECVX_ROOM_REQUIRED;
    for(unsigned i=0;i<2;++i) {
        view->legs[i]=wound->legs[i];
        if(!view->legs[i].active)continue;
        const unsigned knee=i?6u:3u;
        if(wound_plane(actor->mlwP->owP[knee].mtx,actor->mlwP->owP[knee+1u].mtx,
            0.12f,&view->planes[i])<0)return -RECVX_ROOM_REQUIRED;
    }
    return 1;
}

int recvx_room_actor_graph_head_gore(const RecvxRoomRuntimeView *room,
    unsigned slot,RecvxActorHeadGoreView *view)
{
    if(!recvx_actor_head_gore_enabled())return 0;
    const RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!view || recvx_room_actor_graph_validate(room,owner,NULL,0) ||
        slot>=owner->source.system.ewk_n)return -RECVX_ROOM_REQUIRED;
    const BH_PWORK *actor=&owner->source.actors[slot];
    if(!(actor->flg&1u))return 0;
    if(actor->id==4u) {
        const RecvxEnemyWounds *wound=&owner->source.wounds[slot];
        if(!wound->dog_head || (actor->flg&0x80u))return 0;
        const RecvxCerberusSourceExpansion *dog=&owner->source.cerberus[slot];
        if(dog->owner_generation!=owner->source.slot_generation[slot] ||
           actor->exp0!=dog->scalar.bytes || !actor->mlwP || !actor->mlwP->owP ||
           actor->mlwP->obj_num!=19u)return -RECVX_ROOM_REQUIRED;
        view->body=2;view->acid=wound->acid_head;view->age=wound->head_age;
        return wound_plane(actor->mlwP->owP[4].mtx,actor->mlwP->owP[5].mtx,0.35f,view);
    }
    view->body=actor->id==1u && !(actor->flg&0x80u);
    if(actor->id==1u && (actor->flg&0x80u)) {
        const RecvxActorSourceRef parent=owner->source.linked_parent[slot];
        const BH_PWORK *body=recvx_actor_source_resolve((RecvxActorSourceState *)&owner->source,parent);
        if(!body || body->id!=1u || actor->lkwkp!=(const unsigned char *)body)
            return -RECVX_ROOM_REQUIRED;
        actor=body;slot=parent.slot;
    } else if(actor->id!=1u) {
        /* Original initializer binds hats (0x22) and scopes (0x25) to joint11.
         * Detached pieces retain their own original flight presentation. */
        if(!(actor->flg&0x80u) || actor->lkono!=11 ||
            (actor->id!=0x22u && actor->id!=0x25u))return 0;
        const RecvxActorSourceRef parent=owner->source.linked_parent[slot];
        actor=recvx_actor_source_resolve((RecvxActorSourceState *)&owner->source,parent);
        if(!actor || actor->id!=1u || owner->source.actors[slot].lkwkp!=(const unsigned char *)actor)
            return -RECVX_ROOM_REQUIRED;
        slot=parent.slot;
    }
    const RecvxZombieSourceExpansion *work=&owner->source.zombie[slot];
    if(!work->head_severed)return 0;
    if(work->owner_generation!=owner->source.slot_generation[slot] ||
        actor->exp0!=work->scalar.bytes || !actor->mlwP || !actor->mlwP->owP ||
        actor->mlwP->obj_num!=18u)return -RECVX_ROOM_REQUIRED;
    view->acid=owner->source.wounds[slot].acid_head;
    view->age=owner->source.wounds[slot].head_age;
    return wound_plane(actor->mlwP->owP[10].mtx,actor->mlwP->owP[11].mtx,0.35f,view);
}

int recvx_room_actor_graph_model_resource(const RecvxRoomRuntimeView *room,
    unsigned slot,unsigned ordinal,RecvxRoomResourceView *view)
{
    const RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if (!view || recvx_room_actor_graph_validate(room,owner,NULL,0) ||
        slot>=room->enemy_pool_count || ordinal>=RECVX_ROOM_ENEMY_MAX_MODELS) return RECVX_ROOM_REQUIRED;
    const unsigned char *data=owner->material_data[slot][ordinal];
    if (!data) return RECVX_ROOM_OK;
    for(unsigned record=0;record<room->enemy_count;++record) {
        if(room->enemy_pool_slot[record]!=slot) continue;
        if(ordinal>=room->enemy_models[record].model_count) return RECVX_ROOM_REQUIRED;
        return recvx_effect_parse_mld(data,room->enemy_models[record].models[ordinal].size,&view->model) ?
            RECVX_ROOM_BAD_MODEL:RECVX_ROOM_OK;
    }
    return RECVX_ROOM_REQUIRED;
}

/* Attachment allocates nodes, pose and O_WORK with model_node_counts entries.
 * Resolve each borrowed array independently: original callers can change the
 * geometry ordinal or temporarily advance both views (en01 skips eight nodes).
 * Address subtraction avoids unrelated-pointer ordering and end-address overflow. */
static int source_model_span(const void *base, const void *view, unsigned total,
    unsigned count, size_t stride, unsigned *first)
{
    const uintptr_t base_address = (uintptr_t)base;
    const uintptr_t view_address = (uintptr_t)view;
    if (!base || !view || !first || !stride || !total || total > 256u ||
        count > total || view_address < base_address)
        return 0;
    const uintptr_t distance = view_address - base_address;
    const uintptr_t offset = distance / stride;
    if (distance % stride || offset >= total || count > total - offset)
        return 0;
    *first = (unsigned)offset;
    return 1;
}

/* A linked child may borrow another actor descriptor, a copied ordinal,
 * or an advanced owP view. Verify the descriptor before reading its fields,
 * then admit only the requested joint against actual room allocations. */
static int source_model_descriptor_owned(const RecvxActorGraphRoomOwner *owner,
    const ML_WORK *model)
{
    if (!owner || owner->source.service_context != owner || !model) return 0;
    for (unsigned m = 0; m < 16u; ++m) {
        if (model == &owner->source.player.mdl[m]) return 1;
        for (unsigned i = 0; i < RECVX_ROOM_RUNTIME_MAX_ENEMIES; ++i)
            if (model == &owner->source.actors[i].mdl[m]) return 1;
    }
    const uintptr_t address = (uintptr_t)model;
    const uintptr_t begin = (uintptr_t)owner->object_models;
    const uintptr_t end = begin + sizeof(owner->object_models);
    if (address >= begin && address < end &&
        ((address - begin) % sizeof(owner->object_models[0])) == 0)
        return 1;
    return 0;
}

static int source_model_joint(void *context, const ML_WORK *model, unsigned node)
{
    const RecvxActorGraphRoomOwner *owner = (const RecvxActorGraphRoomOwner *)context;
    unsigned first;
    if (node >= 256u || !source_model_descriptor_owned(owner, model) ||
        !model->owP || node >= model->obj_num)
        return 0;
    const int egg=egg_model_ordinal(owner,model);
    if(egg>=0 && model->owP==owner->egg_work[egg])return 1;
    if (source_model_span(owner->player_model_work, model->owP,
        owner->player_node_count, node + 1u, sizeof(*model->owP), &first))
        return 1;
    for (unsigned i = 0; i < RECVX_ROOM_RUNTIME_MAX_ENEMIES; ++i)
        for (unsigned m = 0; m < RECVX_ROOM_ENEMY_MAX_MODELS; ++m)
            if (source_model_span(owner->model_works[i][m], model->owP,
                owner->model_node_counts[i][m], node + 1u, sizeof(*model->owP), &first))
                return 1;
    for (unsigned i = 4u; i < RECVX_ROOM_RUNTIME_MAX_OBJECTS; ++i)
        if (source_model_span(owner->object_models[i].owP, model->owP,
            owner->object_models[i].obj_num, node + 1u, sizeof(*model->owP), &first))
            return 1;
    return 0;
}

/* Shared ordinary source prefix borrows the same logical identity as Event
 * and the actual room model consumer. Never require a joint for status. */
static int source_object_change_alpha(void *context,unsigned index,int count,unsigned char alpha)
{
    RecvxActorGraphRoomOwner *owner=context;
    RecvxRoomRuntimeView *room=owner?owner->room_binding:NULL;
    if(!room || index<4u || index>=room->object_count || index>=128u ||
       recvx_room_actor_graph_validate(room,owner,NULL,0) ||
       owner->source.objects[index].mlwP!=&owner->object_models[index])return 0;
    return !recvx_room_change_object_alpha_entered(room,index,count,alpha,NULL,0);
}

#include "object_water_room.inc"

static int source_object_offset_uv(void *context,unsigned index,int16_t u,int16_t v)
{
    RecvxActorGraphRoomOwner *owner=context;
    RecvxRoomRuntimeView *room=owner?owner->room_binding:NULL;
    if(!room || index<4u || index>=room->object_count || index>=128u ||
       recvx_room_actor_graph_validate(room,owner,NULL,0) ||
       owner->source.objects[index].mlwP!=&owner->object_models[index])return 0;
    return !recvx_room_offset_object_uv_entered(room,index,u,v,NULL,0);
}

static int source_head_target_count(void *context,int kind)
{
    RecvxActorGraphRoomOwner *owner=context;
    const RecvxRoomRuntimeView *room=owner?owner->room_binding:NULL;
    if(!room || recvx_room_actor_graph_validate(room,owner,NULL,0))return -1;
    switch(kind) {
    case 2:return owner->source.system.ewk_n<=128u?(int)owner->source.system.ewk_n:-1;
    case 3:return room->object_count<=128u?(int)room->object_count:-1;
    case 4:return room->item_count<=128u?(int)room->item_count:-1;
    case 5:return room->effect_count<=256u?(int)room->effect_count:-1;
    case 6:return room->state.position_count<=RECVX_ROOM_RUNTIME_MAX_POSITIONS?(int)room->state.position_count:-1;
    default:return -1;
    }
}

static int source_head_target_position(void *context,int kind,int index,int node,NJS_POINT3 *position)
{
    RecvxActorGraphRoomOwner *owner=context;
    const RecvxRoomRuntimeView *room=owner?owner->room_binding:NULL;
    const int count=source_head_target_count(context,kind);
    if(!room || !position || index<0 || index>=count || node<0)return 0;
    const float *root=NULL,*matrix=NULL;
    if(kind==2) {
        /* The original index addresses ene, including runtime allocations. */
        if(owner->source.room_generation!=owner->room_generation ||
           !owner->source.slot_generation[index])return 0;
        const BH_PWORK *actor=&owner->source.actors[index];root=&actor->px;
        if(node) {
            if(!source_model_joint(owner,actor->mlwP,(unsigned)node))return 0;
            matrix=actor->mlwP->owP[node].mtx;
        }
    } else if(kind==3) {
        O_WRK *object=&owner->source.objects[index];root=&object->px;
        if(node) {
            const RecvxRoomEntityView *view=&room->objects[index];
            const ML_WORK *model=object->mlwP;
            /* Head reads reserved slots too; Common50 keeps its own >=4 gate. */
            if(!source_model_joint(owner,model,(unsigned)node) &&
                (model!=&owner->object_models[index] || !view->object_work ||
                 model->owP!=(O_WORK*)view->object_work ||
                 model->obj_num!=view->model_object_count || (unsigned)node>=model->obj_num))return 0;
            matrix=model->owP[node].mtx;
        }
    } else if(kind==4) {
        root=&owner->source.items[index].px;
        if(node) {
            const RecvxRoomEntityView *item=&room->items[index];
            if(!item->object_work || (unsigned)node>=item->model_object_count)return 0;
            matrix=item->object_work[node].matrix;
        }
    } else if(kind==5) {
        const int slot=room->effects[index].slot;
        RecvxEffectInstancePool *pool=owner->source.effect_pool;
        if(!room->effects_bound || !pool || slot<0 || slot>=512 ||
            pool!=room->effect_pool || pool->actor_slot_owner!=&owner->source ||
            pool->actor_slot_generation!=owner->room_generation)return 0;
        const RecvxEffectInstance *view=&pool->instances[slot];
        if(view->native_owner==RECVX_EFFECT_NATIVE_OWNER_ACTOR ||
            view->native_owner==RECVX_EFFECT_NATIVE_OWNER_SOURCE_FIRE) {
            const O_WRK *effect=&owner->source.effects[slot];
            if(effect->id!=view->id)return 0;
            root=&effect->px;
            /* No source ML_WORK->graph node bridge is installed for effects.
             * Do not substitute a parent/world matrix for an own model joint. */
            if(node)return 0;
        } else {
            root=view->position;
            if(node) {
                const RecvxEffectObjectGraph *graph=pool->graph;
                if(!graph || !pool->manifest || !view->model_root ||
                    graph->block_count>RECVX_EFFECT_RUNTIME_MAX_BLOCKS ||
                    graph->object_count>RECVX_EFFECT_RUNTIME_MAX_OBJECTS ||
                    pool->manifest->block_count>RECVX_EFFECT_RUNTIME_MAX_BLOCKS)return 0;
                unsigned block=0;
                while(block<graph->block_count && graph->roots[block]!=view->model_root)++block;
                if(block>=graph->block_count || block>=pool->manifest->block_count)return 0;
                const uintptr_t begin=(uintptr_t)graph->nodes,address=(uintptr_t)view->model_root;
                if(address<begin || (address-begin)%sizeof(graph->nodes[0]))return 0;
                const size_t first=(address-begin)/sizeof(graph->nodes[0]);
                const unsigned nodes=pool->manifest->blocks[block].object_count;
                if((unsigned)node>=nodes || first>=graph->object_count || nodes>graph->object_count-first)return 0;
                const RecvxEffectObjectWork *work=graph->nodes[first+(unsigned)node].work;
                if(!work)return 0;
                matrix=work->matrix;
            }
        }
    } else if(kind==6) {
        const RecvxRoomPositionView *p=&room->state.positions[index];
        position->x=p->x;position->y=p->y;position->z=p->z;return 1;
    } else return 0;
    if(matrix)root=matrix+12;
    memcpy(position,root,sizeof(*position));return 1;
}

static int source_object_path_position(void *context,int index,unsigned axis,float *value,int32_t *angle)
{
    RecvxActorGraphRoomOwner *owner=context;
    const RecvxRoomRuntimeView *room=owner?owner->room_binding:NULL;
    /* ROM_WORK.posp is immutable during control. The frame entry already
     * validated the graph; its failure locks may be set while a controller runs. */
    if(!room || !value || !angle || axis>3u || index<0 ||
       !owner->source.entered || recvx_actor_source_active!=&owner->source ||
       !owner->attached || !owner->room_generation || room->actor_graph_owner!=owner ||
       room->actor_graph_generation!=owner->room_generation ||
       owner->source.room_generation!=owner->room_generation ||
       room->state.position_count>RECVX_ROOM_RUNTIME_MAX_POSITIONS ||
       (unsigned)index>=room->state.position_count)return 0;
    const RecvxRoomPositionView *position=&room->state.positions[index];
    if(axis==3u)*angle=position->angle_y;
    else *value=axis==0u?position->x:axis==1u?position->y:position->z;
    return 1;
}

/* Native completion of bhObj009's terminal lookahead, not a POS extension.
 * The original reads ct0+1 after advancing to14, then wraps to7. With exactly
 * fifteen authored positions there is no POS15: use the real loop-entry
 * angle for that comparison, including its xn/RNG effect. A real POS15 wins.
 * Keep ct0/spd and the later wrap/flags/fade in the complete source body. */
static int source_object_path_next_angle(void *context,unsigned index,int32_t *angle)
{
    RecvxActorGraphRoomOwner *owner=context;
    const RecvxRoomRuntimeView *room=owner?owner->room_binding:NULL;
    if(!room || !angle || index<4u || index>=128u || index>=room->object_count ||
       owner->source.room_generation!=owner->room_generation ||
       owner->source.system.obwp!=owner->source.objects ||
       recvx_room_actor_graph_validate(room,owner,NULL,0))return 0;
    const O_WRK *object=&owner->source.objects[index];
    if(object->type!=9u || object->mode0!=1u || object->spd!=0.0f ||
       object->ct0<0 || object->ct0==INT_MAX)return 0;
    int next=object->ct0+1;
    const int terminal=object->ct0==14 && room->state.position_count==15u;
    if(terminal)next=7;
    float value=0;
    if(!source_object_path_position(context,next,3u,&value,angle))return 0;
    if(terminal)fprintf(stderr,"Object path terminal angle: object=%u segment=14 requested=15 sampled=7 positions=15 generation=%llu policy=authored-loop-entry\n",
        index,(unsigned long long)owner->room_generation);
    return 1;
}

typedef struct ObjectActionModelCall {
    RecvxActorGraphRoomOwner *owner;
    unsigned index;
} ObjectActionModelCall;

/* This is the original mid-ActionWeapon model call, not another controller
 * tick or an early tail. Publish its reached source root before tree reads. */
static int source_object_action_model(void *context,const RecvxRoomRuntimeView *room,
    char *error,size_t error_size)
{
    ObjectActionModelCall *call=context;
    RecvxActorGraphRoomOwner *owner=call->owner;
    RecvxRoomRuntimeView *live=owner->room_binding;
    const unsigned index=call->index;
    if(room!=live || recvx_room_actor_graph_validate(live,owner,error,error_size))
        return RECVX_ROOM_REQUIRED;
    O_WRK *object=&owner->source.objects[index];
    RecvxRoomEntityState *state=&live->object_state[index];
    state->flags=object->flg;state->status_flags=object->stflg;state->model_flags=object->mdflg;
    memcpy(state->position,&object->px,12);memcpy(state->angles,&object->ax,12);
    RecvxRoomObjectWork *parent=NULL;uint32_t parent_count=0;
    int result=RECVX_ROOM_OK;
    if((state->flags&0x80u) && state->link_parent_kind!=RECVX_ROOM_LINK_ENEMY)
        result=recvx_room_linked_parent_work(live,state,&parent,
        &parent_count,NULL,error,error_size);
    if(!result)result=recvx_room_calc_entity_model_ordered(live,index,0,parent,parent_count,
        error,error_size);
    memcpy(object->mtxbuf,state->matrix,64);
    owner->wire_projection[index]=*state;
    return result;
}

static int source_object_action_effect(void *context,const RecvxEffectSpawn *request)
{
    ObjectActionModelCall *call=context;
    RecvxActorSourceState *source=&call->owner->source;
    /* Reached only after node/model/SYS.ef writes, preserving their prefix. */
    if(recvx_actor_source_effect_pool_sync(source) || !source->equipment_action_effect)return -2;
    return source->equipment_action_effect(source->equipment_action_context,request);
}

static void bind_object_action(RecvxActorGraphRoomOwner *owner,const RecvxActorGraphFrameInput *input)
{
    owner->source.equipment_action=input?input->equipment_action:NULL;
    owner->source.equipment_weapon=input?input->equipment_weapon:NULL;
    owner->source.equipment_action_effect=input?input->equipment_action_effect:NULL;
    owner->source.equipment_action_context=input?input->equipment_action_context:NULL;
    owner->source.equipment_player_mode0=input?input->equipment_player_mode0:0;
    owner->source.equipment_player_mode1=input?input->equipment_player_mode1:0;
    owner->source.equipment_player_id=input?input->equipment_player_id:0u;
}

static int source_object_action(void *context,unsigned index)
{
    RecvxActorGraphRoomOwner *owner=context;
    RecvxRoomRuntimeView *room=owner?owner->room_binding:NULL;
    if(!room || index<4u || index>=room->object_count || index>=128u ||
       recvx_room_actor_graph_validate(room,owner,NULL,0) || !owner->source.entered ||
       !owner->source.equipment_action)return RECVX_ACTOR_SOURCE_REQUIRED;
    O_WRK *object=&owner->source.objects[index];
    RecvxRoomEntityView *entity=&room->objects[index];
    /* No model preflight: combined flag selectors/default modes may read no
     * node. A missing actual pose is refused only at the original node read. */
    const int bound=room->object_work_bound &&
        object->mlwP==&owner->object_models[index] &&
        owner->object_models[index].owP==(O_WORK *)entity->object_work &&
        owner->object_models[index].obj_num==entity->model_object_count;
    ObjectActionModelCall call={owner,index};
    RecvxEquipmentActionWork action={&object->flg,&object->mode0,
        bound?entity->pose:NULL,bound?entity->object_work:NULL,
        bound?entity->model_object_count:0u,source_object_action_model,&call};
    return owner->source.equipment_action(&action,room,owner->source.equipment_player_mode0,
        owner->source.equipment_player_mode1,owner->source.equipment_player_id,
        source_object_action_effect,&call,NULL,0);
}

static int source_object_parent(void *context,unsigned index,unsigned stage,
    uint32_t *value,float matrix[16])
{
    RecvxActorGraphRoomOwner *owner=(RecvxActorGraphRoomOwner *)context;
    RecvxRoomRuntimeView *room=owner?owner->room_binding:NULL;
    if(!room || stage>2u || (stage!=1u && !value) || index<4u || index>=room->object_count ||
       index>=128u || recvx_room_actor_graph_validate(room,owner,NULL,0))return 0;
    const RecvxRoomEntityState *state=&room->object_state[index];
    if(!(state->flags&0x80u))return 0;
    if(stage!=1u)
        return recvx_room_linked_parent_scalar(room,state,stage==0u,value)==RECVX_ROOM_OK;
    /* Stage1 borrows only the reached joint and child link operands.
     * Parent flags are consumed in stage2 after source CalcPoint writes. */
    if(!matrix || state->link_node>INT_MAX)return 0;
    if(state->link_parent_kind==RECVX_ROOM_LINK_ENEMY) {
        if(recvx_room_actor_graph_parent_joint(room,state->link_enemy_identity,
            state->link_node,matrix))return 0;
    } else {
        RecvxRoomObjectWork *work=NULL;uint32_t count=0;
        if(recvx_room_linked_parent_work(room,state,&work,&count,NULL,NULL,0) ||
           state->link_node>=count)return 0;
        memcpy(matrix,work[state->link_node].matrix,64);
    }
    O_WRK *object=&owner->source.objects[index];
    object->lkono=(int32_t)state->link_node;
    memcpy(&object->lox,state->link_offset,12);
    return 1;
}

/* Mode0 compares identity only: nonplayer allocation must retain its prefix
 * even when a later mode1 BH_PWORK/model read has no supported owner. */
static int source_clpn_parent_is_player(void *context,unsigned index)
{
    const RecvxActorGraphRoomOwner *owner=context;
    const RecvxRoomRuntimeView *room=owner?owner->room_binding:NULL;
    return room && index<room->object_count && index<128u &&
        room->object_state[index].link_valid &&
        room->object_state[index].link_parent_kind==RECVX_ROOM_LINK_PLAYER;
}

/* Clpn's raw parent is a BH_PWORK. Borrow only at its reached read. */
static BH_PWORK *source_clpn_parent(void *context,unsigned index)
{
    RecvxActorGraphRoomOwner *owner=context;RecvxRoomRuntimeView *room=owner?owner->room_binding:NULL;
    if(!room || index<4u || index>=room->object_count || index>=128u ||
       recvx_room_actor_graph_validate(room,owner,NULL,0))return NULL;
    const RecvxRoomEntityState *state=&room->object_state[index];
    if(!state->link_valid || !(state->flags&0x80u))return NULL;
    if(state->link_parent_kind==RECVX_ROOM_LINK_PLAYER) {
        const RecvxActorGraphFrameInput *input=owner->source.clpn_input;
        if(!input || !input->player_actor)return NULL;
        owner->source.player.flg2=input->player_actor->flags2;
        return &owner->source.player;
    }
    if(state->link_parent_kind==RECVX_ROOM_LINK_ENEMY &&
       recvx_room_actor_graph_link_parent_valid(room,state->link_enemy_identity,state->link_enemy_identity.slot))
        return &owner->source.actors[state->link_enemy_identity.slot];
    return NULL;
}

/* Current body arrays are the model owner; no capsule reentry, motion or
 * wholesale player import is allowed from an entered object controller. */
static NJS_MATRIX *source_clpn_player_joint(void *context,unsigned node)
{
    RecvxActorGraphRoomOwner *owner=context;
    const RecvxActorGraphFrameInput *input=owner?owner->source.clpn_input:NULL;
    if(!input || !input->player_work || node>=input->player_node_count)return NULL;
    return &input->player_work[node].matrix;
}

static int source_clpn_player_angle(void *context,unsigned node,unsigned axis,int *angle)
{
    RecvxActorGraphRoomOwner *owner=context;
    const RecvxActorGraphFrameInput *input=owner?owner->source.clpn_input:NULL;
    if(!input || !angle || axis>2u)return 0;
    if(node==UINT32_MAX) {
        if(!input->player_entity)return 0;
        *angle=input->player_entity->angles[axis];return 1;
    }
    if(!input->player_pose || node>=input->player_node_count)return 0;
    *angle=input->player_pose[node].angles[axis];return 1;
}

static int32_t *source_clpn_angle(void *context,unsigned index,unsigned node,unsigned axis)
{
    RecvxActorGraphRoomOwner *owner=context;RecvxRoomRuntimeView *room=owner?owner->room_binding:NULL;
    if(!room || index<4u || index>=room->object_count || index>=128u || axis>2u ||
       recvx_room_actor_graph_validate(room,owner,NULL,0))return NULL;
    RecvxRoomEntityView *entity=&room->objects[index];
    if(!entity->pose || node>=entity->model_object_count ||
       owner->source.objects[index].mlwP!=&owner->object_models[index] ||
       owner->object_models[index].owP!=(O_WORK *)entity->object_work)return NULL;
    return &entity->pose[node].angles[axis];
}

/* lkwkp can still name an inactive parent. Allocation identity, rather than
 * flg1 or model readiness, governs this scalar/joint admission. */
int recvx_room_actor_graph_link_parent_valid(const RecvxRoomRuntimeView *room,
    RecvxRoomActorSourceIdentity identity, unsigned slot)
{
    const RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    return owner && owner->attached && owner->room_binding==room &&
        identity.room_generation && identity.slot_generation &&
        identity.room_generation==room->actor_graph_generation &&
        identity.room_generation==owner->room_generation &&
        identity.room_generation==owner->source.room_generation &&
        slot<128u && slot<room->enemy_pool_count && identity.slot==slot &&
        identity.slot_generation==owner->source.slot_generation[slot];
}

int recvx_room_actor_graph_departed_enemy(const RecvxRoomRuntimeView *room,
    unsigned record, RecvxRoomActorSourceIdentity identity)
{
    if(!room || record>=room->enemy_count || record>=RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
       !room->actor_source_valid[record] ||
       !recvx_room_actor_graph_link_parent_valid(room,identity,room->enemy_pool_slot[record]) ||
       !recvx_room_actor_graph_link_parent_valid(room,room->actor_source_identity[record],identity.slot))
        return 0;
    const RecvxActorSourceState *s=&room->actor_graph_owner->source;
    const BH_PWORK *a=&s->actors[identity.slot];
    return (a->id==1u || a->id==4u) && !(a->flg&0x80u) && !(a->stflg&0x41000000u) &&
        ((a->flg&2u) || recvx_actor_terminal(s,a));
}

/* An optional extension must fail closed if the live wall set is unavailable. */
int recvx_room_actor_graph_pickup_clear(const RecvxRoomRuntimeView *room,
    const float from[3], const float delta[3])
{
    RecvxActorGraphRoomOwner *owner=room ? room->actor_graph_owner : NULL;
    return owner && owner->attached && owner->room_binding==room &&
        room->actor_graph_generation==owner->room_generation &&
        owner->source.room_generation==owner->room_generation &&
        recvx_actor_pickup_clear(&owner->source,from,delta);
}

int recvx_room_actor_graph_zombie_death(const RecvxRoomRuntimeView *room,
    RecvxRoomActorSourceIdentity identity, RecvxZombieDeath *out)
{
    if(!out || !recvx_room_actor_graph_link_parent_valid(room,identity,identity.slot))return 0;
    const RecvxActorSourceState *actors=&room->actor_graph_owner->source;
    const RecvxZombieSourceExpansion *fact=&actors->zombie[identity.slot];
    if(fact->owner_generation!=identity.slot_generation || actors->actors[identity.slot].id!=1u)
        return 0;
    *out=(RecvxZombieDeath){fact->death_order,fact->lethal_weapon,fact->lethal_volley};
    return 1;
}

int recvx_room_actor_graph_enemy_death(const RecvxRoomRuntimeView *room,
    RecvxRoomActorSourceIdentity identity, RecvxZombieDeath *out)
{
    if(!out || !recvx_room_actor_graph_link_parent_valid(room,identity,identity.slot))return 0;
    const RecvxActorSourceState *actors=&room->actor_graph_owner->source;
    if(actors->actors[identity.slot].id!=4u)
        return recvx_room_actor_graph_zombie_death(room,identity,out);
    const RecvxCerberusSourceExpansion *fact=&actors->cerberus[identity.slot];
    if(fact->owner_generation!=identity.slot_generation)return 0;
    *out=(RecvxZombieDeath){fact->death_order,fact->lethal_weapon,fact->lethal_volley};
    return 1;
}

int recvx_room_actor_graph_parent_scalar(const RecvxRoomRuntimeView *room,
    RecvxRoomActorSourceIdentity identity, unsigned status, uint32_t *value)
{
    if (!room || !value || status > 1u) return RECVX_ROOM_BAD_ARGUMENT;
    const RecvxActorGraphRoomOwner *owner = room->actor_graph_owner;
    if (!recvx_room_actor_graph_link_parent_valid(room,identity,identity.slot))
        return RECVX_ROOM_REQUIRED;
    const BH_PWORK *parent = &owner->source.actors[identity.slot];
    *value = status ? parent->stflg : parent->flg;
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_player_joint(const RecvxRoomRuntimeView *room,
    unsigned node, float matrix[16])
{
    if (!matrix) return RECVX_ROOM_BAD_ARGUMENT;
    const RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (recvx_room_actor_graph_validate(room, owner, NULL, 0) || !owner->player_bound)
        return RECVX_ROOM_REQUIRED;
    const BH_PWORK *player = &owner->source.player;
    if (!source_model_joint((void *)owner, player->mlwP, node)) return RECVX_ROOM_REQUIRED;
    memcpy(matrix, player->mlwP->owP[node].mtx, 16u * sizeof(float));
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_player_appearance_joint(const RecvxRoomRuntimeView *room,
    const RecvxPlayerResource *resource,unsigned node,float matrix[16])
{
    const RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!matrix || node>=256u)return RECVX_ROOM_BAD_ARGUMENT;
    if(recvx_room_actor_graph_validate(room,owner,NULL,0) || !owner->player_bound)
        return RECVX_ROOM_REQUIRED;
    const int result=recvx_actor_player_project_joint(&room->actor_graph_owner->source,resource,node,matrix);
    return !result?RECVX_ROOM_OK:result==RECVX_ACTOR_SOURCE_REQUIRED?RECVX_ROOM_REQUIRED:RECVX_ROOM_BAD_MODEL;
}

int recvx_room_actor_graph_player_joint_position(const RecvxRoomRuntimeView *room,
    unsigned node, float position[3])
{
    if (!position) return RECVX_ROOM_BAD_ARGUMENT;
    const RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (recvx_room_actor_graph_validate(room, owner, NULL, 0) || !owner->player_bound)
        return RECVX_ROOM_REQUIRED;
    const BH_PWORK *player = &owner->source.player;
    if (!source_model_joint((void *)owner, player->mlwP, node)) return RECVX_ROOM_REQUIRED;
    memcpy(position, &player->mlwP->owP[node].mtx[12], 3u * sizeof(float));
    return RECVX_ROOM_OK;
}

/* Common7/11 borrow the selected source allocation without a model or active gate.
 * The pointer bundle is call-local and is never cached by Event. */
int recvx_room_actor_graph_enemy_root(RecvxRoomRuntimeView *room, unsigned slot,
    RecvxEventObjectRoot *root)
{
    if (!root) return RECVX_ROOM_BAD_ARGUMENT;
    memset(root, 0, sizeof(*root));
    if (!room) return RECVX_ROOM_REQUIRED;
    if (room->enemy_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        room->enemy_pool_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        slot >= room->enemy_pool_count || slot >= RECVX_ROOM_RUNTIME_MAX_ENEMIES)
        return RECVX_ROOM_BAD_ARGUMENT;
    RecvxActorGraphRoomOwner *owner = room->actor_graph_owner;
    if (!owner || owner->effect_damage_failed || owner->motion_init_failed ||
        owner->source.wall_response_pending)
        return RECVX_ROOM_REQUIRED;
    unsigned record = 0;
    while (record < room->enemy_count && room->enemy_pool_slot[record] != slot) ++record;
    if (record == room->enemy_count || !room->actor_source_valid[record] ||
        !recvx_room_actor_graph_link_parent_valid(room, room->actor_source_identity[record], slot))
        return RECVX_ROOM_REQUIRED;
    BH_PWORK *actor = &owner->source.actors[slot];
    root->position = &actor->px; root->previous_position = &actor->pxb;
    root->angles = &actor->ax; root->previous_angles = &actor->axb;
    root->floor = (int8_t *)&actor->flr_no;
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_enemy_root_publish(RecvxRoomRuntimeView *room, unsigned slot)
{
    RecvxEventObjectRoot root;
    const int result = recvx_room_actor_graph_enemy_root(room, slot, &root);
    if (result) return result;
    RecvxRoomEntityState *entity = &room->enemy_state[slot];
    RecvxRoomActorState *actor = &room->actor_state[slot];
    memcpy(entity->position, root.position, sizeof(entity->position));
    memcpy(entity->angles, root.angles, sizeof(entity->angles));
    memcpy(actor->previous_position, root.previous_position, sizeof(actor->previous_position));
    memcpy(actor->previous_angles, root.previous_angles, sizeof(actor->previous_angles));
    actor->floor = *root.floor;
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_player_root(RecvxRoomRuntimeView *room, RecvxEventObjectRoot *root)
{
    if (!root) return RECVX_ROOM_BAD_ARGUMENT;
    memset(root, 0, sizeof(*root));
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (recvx_room_actor_graph_validate(room, owner, NULL, 0) || !owner->player_bound)
        return RECVX_ROOM_REQUIRED;
    BH_PWORK *player = &owner->source.player;
    root->position = &player->px; root->previous_position = &player->pxb;
    root->angles = &player->ax; root->previous_angles = &player->axb;
    root->floor = (int8_t *)&player->flr_no;
    root->previous_floor = (int8_t *)&player->flr_nob; root->type = &player->type;
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_player_root_publish(RecvxRoomRuntimeView *room,
    RecvxRoomActorState *actor, RecvxRoomEntityState *entity)
{
    RecvxEventObjectRoot root;
    const int result = recvx_room_actor_graph_player_root(room, &root);
    if (result) return result;
    if (!actor || !entity) return RECVX_ROOM_BAD_ARGUMENT;
    memcpy(entity->position, root.position, 12); memcpy(entity->angles, root.angles, 12);
    memcpy(actor->previous_position, root.previous_position, 12);
    memcpy(actor->previous_angles, root.previous_angles, 12);
    actor->floor = *root.floor; actor->previous_floor = *root.previous_floor;
    actor->type = *root.type;
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_player_position(const RecvxRoomRuntimeView *room, float position[3])
{
    if (!position) return RECVX_ROOM_BAD_ARGUMENT;
    const RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (recvx_room_actor_graph_validate(room, owner, NULL, 0) || !owner->player_bound)
        return RECVX_ROOM_REQUIRED;
    const BH_PWORK *player = &owner->source.player;
    position[0] = player->px; position[1] = player->py; position[2] = player->pz;
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_player_ground_fields(RecvxRoomRuntimeView *room,
    const float *position[3], float *ground[3])
{
    if (!position || !ground) return RECVX_ROOM_BAD_ARGUMENT;
    for (unsigned axis=0; axis<3; ++axis) { position[axis]=NULL; ground[axis]=NULL; }
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (!owner || !owner->attached || owner->room_binding != room ||
        !owner->room_generation || room->actor_graph_generation != owner->room_generation ||
        owner->source.room_generation != owner->room_generation || !room->player_placement.valid)
        return RECVX_ROOM_REQUIRED;
    position[0]=&owner->source.player.px; ground[0]=&owner->source.player.gpx;
    position[1]=&owner->source.player.py; ground[1]=&owner->source.player.gpy;
    position[2]=&owner->source.player.pz; ground[2]=&owner->source.player.gpz;
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_player_ground_position(const RecvxRoomRuntimeView *room,
    float position[3])
{
    if(!room || !position)return RECVX_ROOM_BAD_ARGUMENT;
    const RecvxActorGraphRoomOwner *owner=room->actor_graph_owner;
    if(recvx_room_actor_graph_validate(room,owner,NULL,0) || owner->room_binding!=room ||
       owner->source.room_generation!=owner->room_generation ||
       !room->player_placement.valid || !owner->player_expansion ||
       owner->source.player_expansion!=owner->player_expansion ||
       owner->source.player.exp0!=(unsigned char*)owner->player_expansion)
        return RECVX_ROOM_REQUIRED;
    /* Source placement already owns these fields before the first frame
     * importer binds a model. Do not substitute root/model Y at door reveal. */
    const BH_PWORK *player=&owner->source.player;
    const float ground[3]={player->gpx,player->gpy,player->gpz};
    for(unsigned i=0;i<3;++i)if(!isfinite(ground[i]))return RECVX_ROOM_BAD_MODEL;
    memcpy(position,ground,sizeof(ground));
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_parent_position(const RecvxRoomRuntimeView *room,
    RecvxRoomActorSourceIdentity identity, float position[3])
{
    if (!room || !position) return RECVX_ROOM_BAD_ARGUMENT;
    const RecvxActorGraphRoomOwner *owner = room->actor_graph_owner;
    if (!recvx_room_actor_graph_link_parent_valid(room, identity, identity.slot))
        return RECVX_ROOM_REQUIRED;
    const BH_PWORK *actor = &owner->source.actors[identity.slot];
    position[0] = actor->px; position[1] = actor->py; position[2] = actor->pz;
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_parent_joint(const RecvxRoomRuntimeView *room,
    RecvxRoomActorSourceIdentity identity, unsigned node, float matrix[16])
{
    if (!room || !matrix) return RECVX_ROOM_BAD_ARGUMENT;
    const RecvxActorGraphRoomOwner *owner = room->actor_graph_owner;
    if (!recvx_room_actor_graph_link_parent_valid(room,identity,identity.slot))
        return RECVX_ROOM_REQUIRED;
    const BH_PWORK *parent = &owner->source.actors[identity.slot];
    if (!source_model_joint((void *)owner, parent->mlwP, node))
        return RECVX_ROOM_REQUIRED;
    memcpy(matrix, parent->mlwP->owP[node].mtx, 16u * sizeof(float));
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_parent_presentation(const RecvxRoomRuntimeView *room,
    RecvxRoomActorSourceIdentity identity, RecvxRoomActorParentPresentation *view)
{
    if(!room || !view)return RECVX_ROOM_BAD_ARGUMENT;
    if(!recvx_room_actor_graph_link_parent_valid(room,identity,identity.slot))
        return RECVX_ROOM_REQUIRED;
    RecvxRoomActorParentPresentation staged={0};
    const int result=recvx_room_actor_graph_parent_joint(room,identity,0u,staged.root_matrix);
    if(result)return result;
    const BH_PWORK *parent=&room->actor_graph_owner->source.actors[identity.slot];
    staged.slot=identity.slot;staged.id=parent->id;
    staged.position[0]=parent->px;staged.position[1]=parent->py;staged.position[2]=parent->pz;
    *view=staged;return RECVX_ROOM_OK;
}

/* Geometry and O_WORK may come from different ordinals or advanced views.
 * Admit only this source object read against its own actual allocation. */
/* Animation-only channels never turn a donor or advanced model slice into
 * a full actor skeleton. Compare exact owning arrays, not just readable spans. */
static int source_motion_tail_model(void *context,const BH_PWORK *actor)
{
    const RecvxActorGraphRoomOwner *owner=context;
    if(!owner || owner->source.service_context!=owner || !actor)return 0;
    if(actor==&owner->source.player)
        return actor->mlwP==&actor->mdl[0] && actor->mlwP->objP==owner->player_nodes &&
            actor->mlwP->owP==owner->player_model_work &&
            actor->mlwP->obj_num==owner->player_node_count;
    for(unsigned i=0;i<RECVX_ROOM_RUNTIME_MAX_ENEMIES;++i)
        if(actor==&owner->source.actors[i])
            return actor->mlwP==&actor->mdl[0] && actor->mlwP->objP==owner->model_nodes[i][0] &&
                actor->mlwP->owP==owner->model_works[i][0] &&
                actor->mlwP->obj_num==owner->model_node_counts[i][0];
    return 0;
}

static int source_model_object(void *context, const ML_WORK *model, unsigned node)
{
    const RecvxActorGraphRoomOwner *owner = (const RecvxActorGraphRoomOwner *)context;
    unsigned first;
    if (node >= 256u || !source_model_descriptor_owned(owner, model) ||
        !model->objP || node >= model->obj_num)
        return 0;
    const int egg=egg_model_ordinal(owner,model);
    if(egg>=0 && model->objP==owner->egg_nodes[egg])return 1;
    if (source_model_span(owner->player_nodes, model->objP,
        owner->player_node_count, node + 1u, sizeof(*model->objP), &first))
        return 1;
    for (unsigned i = 0; i < RECVX_ROOM_RUNTIME_MAX_ENEMIES; ++i)
        for (unsigned m = 0; m < RECVX_ROOM_ENEMY_MAX_MODELS; ++m)
            if (source_model_span(owner->model_nodes[i][m], model->objP,
                owner->model_node_counts[i][m], node + 1u, sizeof(*model->objP), &first))
                return 1;
    return 0;
}

/* The original object has an ML_WORK with a live hierarchy, but the
 * native object descriptor borrows only owP. Read CNK from the same accepted
 * room MDL as the object presenter; never index the enemy descriptor array. */
int recvx_room_afterimage_object(void *context,unsigned index,unsigned node,
    unsigned *vertices,unsigned *flags)
{
    const RecvxActorGraphRoomOwner *owner=context;
    const RecvxRoomRuntimeView *room=owner?owner->room_binding:NULL;
    if(!room || !owner->attached || room->actor_graph_owner!=owner ||
       !owner->room_generation || owner->room_generation!=room->actor_graph_generation ||
       owner->source.room_generation!=owner->room_generation ||
       index<4u || index>=128u || index>=room->object_count || !vertices || !flags)
        return RECVX_ROOM_REQUIRED;
    const RecvxRoomEntityView *entity=&room->objects[index];
    const ML_WORK *model=&owner->object_models[index];
    RecvxMldBlockView block;
    RecvxMldObjectView object;
    int present=0;
    if(owner->source.objects[index].mlwP!=model || !model->owP ||
       model->owP!=(O_WORK *)entity->object_work || model->obj_num!=entity->model_object_count ||
       node>=model->obj_num || recvx_room_entity_model_view(room,0,index,&block,&present,NULL,0) ||
       !present || recvx_effect_mld_object(&block,node,&object))return RECVX_ROOM_REQUIRED;
    *flags=object.eval_flags;
    *vertices=0;
    if(!object.model_offset || object.model_offset==UINT32_MAX)return RECVX_ROOM_OK;
    RecvxCnkModelView mesh;
    if(recvx_effect_mld_model(&block,&object,&mesh) || !mesh.relative_data || block.size<24u ||
       mesh.vlist_offset>block.size-24u)return RECVX_ROOM_BAD_MODEL;
    uint32_t header;
    memcpy(&header,block.data+0x10u+mesh.vlist_offset+4u,sizeof(header));
    *vertices=header>>16;
    return *vertices?RECVX_ROOM_OK:RECVX_ROOM_BAD_MODEL;
}

int recvx_room_actor_afterimage_copy(void *context, const void *source_actor, unsigned ordinal,
    unsigned node,const float origin[3],float (*vertices)[8],unsigned count,
    int *skinned_copy,unsigned *mesh_node)
{
    *skinned_copy=0;
    const RecvxActorGraphRoomOwner *owner=context;
    const BH_PWORK *actor=source_actor;
    const RecvxRoomRuntimeView *room=owner?owner->room_binding:NULL;
    if(!room || !actor || ordinal>=RECVX_ROOM_ENEMY_MAX_MODELS ||
       room->enemy_count>RECVX_ROOM_RUNTIME_MAX_ENEMIES)
        return RECVX_ROOM_REQUIRED;
    const ML_WORK *source=&actor->mdl[ordinal];
    for(unsigned r=0;r<room->enemy_count;++r) {
        const unsigned slot=room->enemy_pool_slot[r];
        if(slot>=RECVX_ROOM_RUNTIME_MAX_ENEMIES || actor!=&owner->source.actors[slot])continue;
        if(ordinal>=room->enemy_models[r].model_count ||
           source->objP!=owner->model_nodes[slot][ordinal] ||
           source->owP!=owner->model_works[slot][ordinal] ||
           source->obj_num!=owner->model_node_counts[slot][ordinal] ||
           !source->obj_num || source->obj_num>256u || node>=source->obj_num)
            return RECVX_ROOM_REQUIRED;
        const RecvxRoomEnemyModel *model=&room->enemy_models[r].models[ordinal];
        const unsigned face=(actor->mdflg&0x100u)!=0;
        const RecvxRoomSkinVertex *bind=face?model->face_vertices:model->skin_vertices;
        const RecvxRoomSkinView *skin=model->skin;
        if(face && (!model->face_hierarchy || node>=model->face_hierarchy->count))
            return RECVX_ROOM_REQUIRED;
        const unsigned disk_node=face?model->face_hierarchy->source_nodes[node]:node;
        if(disk_node>=model->object_count)return RECVX_ROOM_REQUIRED;
        *mesh_node=disk_node;
        if(!skin)return model->skin_size?RECVX_ROOM_REQUIRED:RECVX_ROOM_OK;
        if(!bind || !count || skin->vertex_count>128u*8190u)return RECVX_ROOM_REQUIRED;
        for(unsigned g=0;g<128u;++g) {
            const RecvxRoomSkinGroup *group=&skin->groups[g];
            if(!group->vertex_count || group->owner_node!=disk_node)continue;
            if(group->vertex_count!=count || group->first_vertex>skin->vertex_count ||
               count>skin->vertex_count-group->first_vertex)
                return RECVX_ROOM_REQUIRED;
            RecvxRoomObjectPose pose[256]={0};
            RecvxRoomObjectWork work[256]={0};
            for(unsigned i=0;i<source->obj_num;++i) {
                memcpy(pose[i].angles,source->objP[i].ang,sizeof(pose[i].angles));
                memcpy(work[i].matrix,source->owP[i].mtx,sizeof(work[i].matrix));
            }
            RecvxRoomSkinVertex *skinned=malloc((size_t)skin->vertex_count*sizeof(*skinned));
            if(!skinned)return RECVX_ROOM_REQUIRED;
            const int result=recvx_room_skin_evaluate(skin,bind,pose,work,source->obj_num,
                (int)face,origin,skinned,skin->vertex_count,NULL,0);
            if(!result)for(unsigned i=0;i<count;++i) {
                const RecvxRoomSkinVertex *v=&skinned[group->first_vertex+i];
                memcpy(vertices[i],v->position,4u*sizeof(float));
                memcpy(vertices[i]+4,v->normal,4u*sizeof(float));
                for(unsigned axis=0;axis<3u;++axis)vertices[i][axis]+=origin[axis];
            }
            free(skinned);
            *skinned_copy=!result;
            return result;
        }
        /* The actor can have rigid accessories outside its SKIN groups. */
        return RECVX_ROOM_OK;
    }
    return RECVX_ROOM_REQUIRED;
}

unsigned recvx_room_actor_graph_afterimages(const RecvxRoomRuntimeView *room,
    RecvxRoomAfterimageView *views,unsigned capacity)
{
    const RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!owner)return 0;
    const RecvxActorSourceState *s=&owner->source;
    if(!s->afterimage_arena)return 0;
    if(!views || !owner->attached || owner->room_generation!=room->actor_graph_generation ||
       room->enemy_count>RECVX_ROOM_RUNTIME_MAX_ENEMIES || s->system.ef_fncn>512u)
        return UINT_MAX;
    unsigned count=0;
    const unsigned entries=s->system.ef_fncn+5u;
    for(unsigned n=0;n<entries;++n) {
        const O_WRK *effect=n<s->system.ef_fncn?s->system.ef_fnc[n]:
            s->afterimage_queue[entries-n];
        if(!effect)continue;
        const uintptr_t address=(uintptr_t)effect,base=(uintptr_t)s->effects;
        if(address<base || address-base>=sizeof(s->effects) ||
           (address-base)%sizeof(*effect))return UINT_MAX;
        if(effect->id!=136u || !(effect->flg&1u))continue;
        const unsigned slot=(unsigned)((address-base)/sizeof(*effect));
        if(!s->effect_epoch[slot] || effect->mode0!=1u)return UINT_MAX;
        const RecvxActorSourceRef actor=s->effect_parent[slot];
        if(count>=capacity || actor.room_generation!=s->room_generation ||
           effect->ct0<0 || effect->ct0>4 || effect->ct1<0 || effect->ct2<0)
            return UINT_MAX;
        const unsigned node=(unsigned)effect->ct2;
        const unsigned object_parent=actor.slot>=RECVX_EFFECT_OBJECT_BASE;
        unsigned record=0;
        if(object_parent) {
            record=actor.slot-RECVX_EFFECT_OBJECT_BASE;
            if(record<4u || record>=128u || record>=room->object_count || actor.slot_generation ||
               effect->lkwkp!=(const unsigned char *)&s->objects[record] ||
               effect->mdlver || effect->ct1 || node>=room->objects[record].model_object_count)
                return UINT_MAX;
        } else {
            if(actor.slot>=128u || !actor.slot_generation ||
               actor.slot_generation!=s->slot_generation[actor.slot] ||
               effect->lkwkp!=(const unsigned char *)&s->actors[actor.slot])return UINT_MAX;
            while(record<room->enemy_count && room->enemy_pool_slot[record]!=actor.slot)++record;
            if(record>=room->enemy_count || effect->mdlver>=room->enemy_models[record].model_count ||
               node>=room->enemy_models[record].models[effect->mdlver].object_count)return UINT_MAX;
        }
        RecvxRoomAfterimageView *view=&views[count++];
        view->object_parent=object_parent;
        view->record=record;view->model=effect->mdlver;view->node=node;
        view->alpha=(unsigned)(effect->ct0+1)*40u;
        memcpy(view->matrix,effect->mtx,sizeof(view->matrix));
        view->vertices=effect->ct1?(const float (*)[8])effect->exp0:NULL;
        view->vertex_count=(unsigned)effect->ct1;
    }
    return count;
}

unsigned recvx_room_actor_graph_effect_models(const RecvxRoomRuntimeView *room,uint32_t game_flags,
    RecvxRoomEffectModelView *views,unsigned capacity)
{
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!owner)return 0;
    RecvxActorSourceState *s=&owner->source;
    if(!views || !owner->attached || room->actor_graph_generation!=owner->room_generation ||
       room->enemy_count>RECVX_ROOM_RUNTIME_MAX_ENEMIES || s->system.ef_fncn>512u)return UINT_MAX;
    const uintptr_t base=(uintptr_t)s->effects;
    unsigned count=0;
    for(unsigned q=0;q<s->system.ef_fncn;++q) {
        O_WRK *effect=s->system.ef_fnc[q];
        const uintptr_t at=(uintptr_t)effect;
        if(at<base || at-base>=sizeof(s->effects) || (at-base)%sizeof(*effect))return UINT_MAX;
        if(effect->id!=364u || !(effect->flg&1u) ||
           ((effect->flg|effect->stflg)&0x1000000u) ||
           ((game_flags&0x4000u) && (effect->mdflg&0x40u)))continue;
        const unsigned slot=(unsigned)((at-base)/sizeof(*effect));
        const RecvxActorSourceRef ref=s->effect_texture_actor[slot];
        const unsigned model=s->effect_texture_model[slot],node=effect->mdlver;
        if(count>=capacity || effect->type>1u || effect->mode0!=1u || effect->ct0!=0 ||
           !(effect->flg&0x200000u) || effect->lkwkp || !(effect->stflg&0x20u) ||
           effect->flr_no!=(effect->type?0:1) || effect->tex_id || effect->ani_ct || node!=1u ||
           !s->effect_epoch[slot] || model<1u || model>6u || ref.slot>=128u ||
           ref.room_generation!=s->room_generation || !ref.slot_generation ||
           ref.slot_generation!=s->slot_generation[ref.slot] ||
           ref.slot_generation!=owner->model_slot_generation[ref.slot] ||
           (effect->type?s->actors[ref.slot].id!=22u:(s->actors[ref.slot].id!=17u || model!=5u)) ||
           effect->mlwP!=&s->actors[ref.slot].mdl[model] ||
           effect->mlwP->objP!=owner->model_nodes[ref.slot][model] ||
           !source_model_object(owner,effect->mlwP,node) ||
           !effect->mlwP->objP[node].model || !effect->txp[0] ||
           effect->txp[0]!=effect->mlwP->texP || !owner->material_data[ref.slot][model])
            return UINT_MAX;
        unsigned record=0,stream;
        while(record<room->enemy_count && room->enemy_pool_slot[record]!=ref.slot)++record;
        RecvxMldBlockView texture_model;
        NJS_TEXLIST *texture_list;
        if(record>=room->enemy_count || model>=room->enemy_models[record].model_count ||
           recvx_room_enemy_texture_stream(room,record,model,&stream,&texture_model,NULL,0) ||
           stream==UINT32_MAX || !model_texture_identity(&texture_model,&texture_list) ||
           texture_list!=effect->txp[0] || recvx_actor_source_effect364_matrix(s,slot))
            return UINT_MAX;
        RecvxRoomEffectModelView *view=&views[count++];
        view->record=record;view->model=model;view->node=node;view->texture_stream=stream;
        view->linear=(effect->flg&0x20000000u)==0;
        memcpy(view->matrix,effect->mtx,sizeof(view->matrix));
        const float scale[3]={effect->sx,effect->sy,effect->sz};
        for(unsigned axis=0;axis<3u;++axis)
            for(unsigned row=0;row<4u;++row)view->matrix[4u*axis+row]*=scale[axis];
        for(unsigned i=0;i<16u;++i)if(!isfinite(view->matrix[i]))return UINT_MAX;
    }
    return count;
}

/* Authenticate the exact parent descriptor, owning node array, typed model
 * and plist span. Advanced model views retain their owning ordinal offset. */
static int source_model_offset_uv(void *context,const BH_PWORK *parent,unsigned node,int16_t u,int16_t v)
{
    RecvxActorGraphRoomOwner *owner=context;
    const RecvxRoomRuntimeView *room=owner?owner->room_binding:NULL;
    if(!room || !parent || !owner->attached || room->actor_graph_owner!=owner ||
       room->actor_graph_generation!=owner->room_generation ||
       !source_model_object(owner,parent->mlwP,node))return RECVX_ROOM_REQUIRED;
    unsigned slot=0;
    while(slot<128u && parent!=&owner->source.actors[slot])++slot;
    if(slot==128u)return RECVX_ROOM_REQUIRED;
    const ML_WORK *model=parent->mlwP;
    unsigned ordinal=0,first=0;
    for(;ordinal<RECVX_ROOM_ENEMY_MAX_MODELS;++ordinal)
        if(source_model_span(owner->model_nodes[slot][ordinal],model->objP,
            owner->model_node_counts[slot][ordinal],node+1u,sizeof(*model->objP),&first))break;
    if(ordinal==RECVX_ROOM_ENEMY_MAX_MODELS || !owner->materials[slot][ordinal] ||
       !owner->material_data[slot][ordinal])return RECVX_ROOM_REQUIRED;
    unsigned record=0;
    while(record<room->enemy_count && record<128u && room->enemy_pool_slot[record]!=slot)++record;
    if(record>=room->enemy_count || record>=128u ||
       ordinal>=room->enemy_models[record].model_count)return RECVX_ROOM_REQUIRED;
    NJS_CNK_MODEL *cnk=&owner->materials[slot][ordinal][first+node];
    if(model->objP[node].model!=cnk || !cnk->plist)return RECVX_ROOM_REQUIRED;
    const uintptr_t at=(uintptr_t)cnk->plist,base=(uintptr_t)owner->material_data[slot][ordinal];
    const size_t size=room->enemy_models[record].models[ordinal].size;
    if(at<base || at-base>size || cnk->plist_size>size-(at-base))return RECVX_ROOM_BAD_ARGUMENT;
    return recvx_room_offset_plist_uv((unsigned char *)cnk->plist,cnk->plist_size,u,v,NULL,0);
}

/* Morph drawing can point mdl[0].objP at a different ordinal. Resolve
 * the original root and writable child against the room allocation. */
static NJS_CNK_MODEL *source_core53_material(void *context,unsigned slot,const NJS_CNK_OBJECT *root)
{
    RecvxActorGraphRoomOwner *owner=context;
    const RecvxRoomRuntimeView *room=owner?owner->room_binding:NULL;
    if(!room || !owner->attached || room->actor_graph_owner!=owner ||
       room->actor_graph_generation!=owner->room_generation ||
       slot>=room->enemy_pool_count || slot>=128u || !root ||
       !owner->model_slot_generation[slot] ||
       owner->model_slot_generation[slot]!=owner->source.slot_generation[slot])
        return NULL;
    for(unsigned ordinal=0;ordinal<3u;++ordinal) {
        if(root!=owner->model_nodes[slot][ordinal])continue;
        if(owner->model_node_counts[slot][ordinal]<2u || root->child!=root+1 ||
           !owner->materials[slot][ordinal] || !owner->material_data[slot][ordinal])
            return NULL;
        NJS_CNK_MODEL *model=&owner->materials[slot][ordinal][1];
        const uintptr_t base=(uintptr_t)owner->material_data[slot][ordinal];
        const uintptr_t plist=(uintptr_t)model->plist;
        const size_t size=owner->model_blocks[slot][ordinal].size;
        if(root->child->model!=model || plist<base || plist-base>size || (plist&1u) ||
           model->plist_size<sizeof(short) || (model->plist_size&1u) ||
           model->plist_size>size-(plist-base))
            return NULL;
        return model;
    }
    return NULL;
}

int recvx_room_actor_graph_parent_local_position(const RecvxRoomRuntimeView *room,
    RecvxRoomActorSourceIdentity identity, unsigned node, float position[3])
{
    if (!room || !position) return RECVX_ROOM_BAD_ARGUMENT;
    const RecvxActorGraphRoomOwner *owner = room->actor_graph_owner;
    if (!recvx_room_actor_graph_link_parent_valid(room,identity,identity.slot))
        return RECVX_ROOM_REQUIRED;
    const BH_PWORK *parent = &owner->source.actors[identity.slot];
    if (!source_model_object((void *)owner,parent->mlwP,node)) return RECVX_ROOM_REQUIRED;
    memcpy(position,parent->mlwP->objP[node].pos,3u * sizeof(float));
    return RECVX_ROOM_OK;
}

/* Geometry writers publish only the allocation they actually changed.
 * O_WORK and model/skin evaluation are not read by these source cases. */
static int publish_source_node(RecvxRoomRuntimeView *room, RecvxActorGraphRoomOwner *owner,
    const NJS_CNK_OBJECT *object, unsigned fields, char *error, size_t error_size)
{
    for (unsigned donor = 0; donor < RECVX_ROOM_RUNTIME_MAX_ENEMIES; ++donor)
        for (unsigned ordinal = 0; ordinal < RECVX_ROOM_ENEMY_MAX_MODELS; ++ordinal) {
            unsigned first;
            if (!source_model_span(owner->model_nodes[donor][ordinal], object,
                    owner->model_node_counts[donor][ordinal], 1u, sizeof(*object), &first)) continue;
            if (!owner->model_poses[donor][ordinal])
                return require_owner(error, error_size, "source node retained pose required");
            RecvxRoomObjectPose *retained = &owner->model_poses[donor][ordinal][first];
            if (fields & 1u) memcpy(retained->position, object->pos, 12);
            if (fields & 2u) memcpy(retained->angles, object->ang, 12);
            unsigned record = 0;
            for (; record < room->enemy_count; ++record)
                if (room->enemy_pool_slot[record] == donor) break;
            if (record == room->enemy_count || ordinal >= room->enemy_models[record].model_count)
                return require_owner(error, error_size, "source node projection record stale");
            const RecvxRoomEnemyModel *model = &room->enemy_models[record].models[ordinal];
            RecvxRoomObjectPose *pose;
            unsigned count;
            if (active_model_view(model, &pose, NULL, &count, error, error_size) || first >= count)
                return require_owner(error, error_size, "source node projection range stale");
            if (fields & 1u) memcpy(pose[first].position, object->pos, 12);
            if (fields & 2u) memcpy(pose[first].angles, object->ang, 12);
            return RECVX_ROOM_OK;
        }
    return require_owner(error, error_size, "source node geometry projection missing");
}

int recvx_room_actor_graph_parent_angle(const RecvxRoomRuntimeView *room,
    RecvxRoomActorSourceIdentity identity, unsigned node, unsigned axis, int32_t *angle)
{
    if(!room || !angle || axis>2u)return RECVX_ROOM_BAD_ARGUMENT;
    const RecvxActorGraphRoomOwner *owner=room->actor_graph_owner;
    if(!recvx_room_actor_graph_link_parent_valid(room,identity,identity.slot))
        return RECVX_ROOM_REQUIRED;
    const BH_PWORK *parent=&owner->source.actors[identity.slot];
    if(node==UINT32_MAX) {
        *angle=axis==0u?parent->ax:axis==1u?parent->ay:parent->az;
        return RECVX_ROOM_OK;
    }
    if(!source_model_object((void *)owner,parent->mlwP,node))return RECVX_ROOM_REQUIRED;
    *angle=parent->mlwP->objP[node].ang[axis];
    return RECVX_ROOM_OK;
}

/* Some original children write a parent/player O_WORK matrix. Confirm
 * the caller by address before reading its native pointer, then accept
 * its own inline matrix or an exact member of actual work allocations. */
static int source_model_matrix(void *context, const BH_PWORK *actor)
{
    const RecvxActorGraphRoomOwner *owner = (const RecvxActorGraphRoomOwner *)context;
    const void *matrix = NULL, *inline_matrix = NULL;
    unsigned first;
    if (!owner || owner->source.service_context != owner || !actor) return 0;
    if (actor == &owner->source.player) {
        matrix = owner->source.player.mtx;
        inline_matrix = owner->source.player.mtxbuf;
    }
    for (unsigned i = 0; i < RECVX_ROOM_RUNTIME_MAX_ENEMIES; ++i) {
        if (actor == &owner->source.actors[i]) {
            matrix = owner->source.actors[i].mtx;
            inline_matrix = owner->source.actors[i].mtxbuf;
        }
        if ((const void *)actor == (const void *)&owner->source.objects[i]) {
            matrix = owner->source.objects[i].mtx;
            inline_matrix = owner->source.objects[i].mtxbuf;
        }
        if ((const void *)actor == (const void *)&owner->source.items[i]) {
            matrix = owner->source.items[i].mtx;
            inline_matrix = owner->source.items[i].mtxbuf;
        }
    }
    if (!inline_matrix || !matrix) return 0;
    if (matrix == inline_matrix) return 1;
    if (owner->player_model_work && owner->player_node_count &&
        source_model_span(&owner->player_model_work[0].mtx, matrix,
            owner->player_node_count, 1u, sizeof(O_WORK), &first)) return 1;
    for (unsigned i = 0; i < RECVX_ROOM_RUNTIME_MAX_ENEMIES; ++i)
        for (unsigned m = 0; m < RECVX_ROOM_ENEMY_MAX_MODELS; ++m)
            if (owner->model_works[i][m] && owner->model_node_counts[i][m] &&
                source_model_span(&owner->model_works[i][m][0].mtx, matrix,
                    owner->model_node_counts[i][m], 1u, sizeof(O_WORK), &first)) return 1;
    return 0;
}

static int source_model_stage(const RecvxActorGraphRoomOwner *owner,
    const ML_WORK *model, unsigned *slot, unsigned *ordinal, unsigned *first, unsigned *count)
{
    if (!source_model_descriptor_owned(owner, model) ||
        !slot || !ordinal || !first || !count) return RECVX_ROOM_REQUIRED;
    if (!model->obj_num) {
        const RecvxRoomRuntimeView *room = owner->room_binding;
        if (!owner->attached || !room || room->actor_graph_owner != owner ||
            !owner->room_generation || room->actor_graph_generation != owner->room_generation ||
            owner->source.room_generation != owner->room_generation || model->objP || model->owP)
            return RECVX_ROOM_REQUIRED;
        /* A zeroed/unbound descriptor is not an empty model. Authenticate the
         * actual authored MDL, canonical texP and current slot allocation. */
        for (unsigned i = 0; i < RECVX_ROOM_RUNTIME_MAX_ENEMIES; ++i) {
            if (!owner->model_slot_generation[i] ||
                owner->model_slot_generation[i] != owner->source.slot_generation[i]) continue;
            for (unsigned m = 0; m < RECVX_ROOM_ENEMY_MAX_MODELS; ++m) {
                const RecvxMldBlockView *block = &owner->model_blocks[i][m];
                if (model != &owner->source.actors[i].mdl[m] || !block->data ||
                    block->object_count || block->object_offset != UINT32_MAX ||
                    model->datP != (const void *)block->data || model->texP != owner->model_textures[i][m] ||
                    owner->model_nodes[i][m] || owner->model_works[i][m] || owner->model_poses[i][m] ||
                    owner->model_node_counts[i][m]) continue;
                *slot = i; *ordinal = m; *first = *count = 0;
                return RECVX_ROOM_OK;
            }
        }
        return RECVX_ROOM_REQUIRED;
    }
    if (!model->objP || !model->owP) return RECVX_ROOM_REQUIRED;
    for (unsigned i = 0; i < RECVX_ROOM_RUNTIME_MAX_ENEMIES; ++i) {
        unsigned work_ordinal = UINT32_MAX, work_first;
        for (unsigned m = 0; m < RECVX_ROOM_ENEMY_MAX_MODELS; ++m)
            if (source_model_span(owner->model_works[i][m], model->owP,
                owner->model_node_counts[i][m], model->obj_num, sizeof(*model->owP), &work_first)) {
                work_ordinal = m;
                break;
            }
        if (work_ordinal == UINT32_MAX) continue;
        for (unsigned geometry_ordinal = 0; geometry_ordinal < RECVX_ROOM_ENEMY_MAX_MODELS;
             ++geometry_ordinal) {
            unsigned geometry_first;
            if (!source_model_span(owner->model_nodes[i][geometry_ordinal], model->objP,
                owner->model_node_counts[i][geometry_ordinal], model->obj_num,
                sizeof(*model->objP), &geometry_first)) continue;
            *slot = i; *ordinal = geometry_ordinal;
            *first = geometry_first;
            *count = model->obj_num;
            return RECVX_ROOM_OK;
        }
    }
    return RECVX_ROOM_REQUIRED;
}

static int shadow_volume_planes(const RecvxActorGraphRoomOwner *owner,
    const O_WRK *op,const float *matrix,float planes[RECVX_MODIFIER_MAX_PLANES][4])
{
        const RecvxEffectInstancePool *pool=owner->native_effects;
        /* Source 304 callers (ID19, ID29) use type 0/1 and mdlver 0/1; the mesh
         * stays efm[1].objP[mdlver], exactly as bhDrawMdfEffect indexes it. */
        const unsigned shadow_type_max=(op->id==1u || op->id==304u)?1u:0u;
        const int mdlver_ok=op->mdlver==0u ||
            (op->id==1u && op->type==0u && op->mdlver==1u) ||
            (op->id==304u && op->mdlver==1u);
        if(!pool || !pool->manifest || !pool->graph ||
           op->type>shadow_type_max || !mdlver_ok ||
            op->sx<=0 || op->sy<=0 || op->sz<=0 || (!matrix && (op->ax || op->az)))return -1;
        unsigned first=0;const RecvxEffectRuntimeModel *model=NULL;
        const RecvxEffectRuntimeManifest *m=pool->manifest;
        for(unsigned b=0;b<m->block_count;++b) {
            if(m->blocks[b].effect_index==1u) {
                /* bhDrawMdfEffect indexes efm[1].objP by mdlver. */
                if(op->mdlver>=m->blocks[b].object_count ||
                    first+op->mdlver>=pool->graph->object_count)return -1;
                model=pool->graph->nodes[first+op->mdlver].model;
                break;
            }
            first+=m->blocks[b].object_count;
        }
        if(!model || !model->triangle_count || model->triangle_count>RECVX_MODIFIER_MAX_PLANES ||
            !model->vertex_count || model->vertex_count>256u ||
            (unsigned)model->vertex_first+model->vertex_count>m->cnk_vertex_count ||
            (unsigned)model->triangle_first+model->triangle_count>m->cnk_triangle_count)return -1;
        if(matrix && (!isfinite(op->sx) || !isfinite(op->sy) || !isfinite(op->sz)))return -1;
        float center[3]={matrix?matrix[12]:op->px,matrix?matrix[13]:op->py,matrix?matrix[14]:op->pz};
        /* The long moth volume has its model origin on its top face.
         * Use the centroid of its convex mesh to orient the face planes. */
        if(op->mdlver)memset(center,0,sizeof(center));
        float vertices[256][3]={{0}};unsigned char valid[256]={0};
        const float angle=(float)op->ay*(6.283185307179586f/65536.0f);
        const float sn=sinf(angle),cs=cosf(angle);
        for(unsigned v=model->vertex_first;v<(unsigned)model->vertex_first+model->vertex_count;++v) {
            const RecvxEffectCnkVertex *p=&m->cnk_vertices[v];
            if(p->vertex_index>=256u)return -1;
            float *out=vertices[p->vertex_index];valid[p->vertex_index]=1;
            if(matrix) {
                const float x=p->x*op->sx,y=p->y*op->sy,z=p->z*op->sz;
                for(unsigned axis=0;axis<3u;++axis)
                    out[axis]=matrix[axis]*x+matrix[4u+axis]*y+matrix[8u+axis]*z+matrix[12u+axis];
            } else {
                out[0]=op->px+cs*p->x*op->sx+sn*p->z*op->sz;
                out[1]=op->py+p->y*op->sy;
                out[2]=op->pz-sn*p->x*op->sx+cs*p->z*op->sz;
            }
            if(op->mdlver)
                for(unsigned axis=0;axis<3u;++axis) center[axis]+=out[axis];
        }
        if(op->mdlver)
            for(unsigned axis=0;axis<3u;++axis) center[axis]/=(float)model->vertex_count;
        for(unsigned t=0;t<model->triangle_count;++t) {
            const RecvxEffectCnkTriangle *tri=&m->cnk_triangles[model->triangle_first+t];
            if(tri->v0>=256u || tri->v1>=256u || tri->v2>=256u ||
                !valid[tri->v0] || !valid[tri->v1] || !valid[tri->v2])return -1;
            const float *a=vertices[tri->v0],*b=vertices[tri->v1],*c=vertices[tri->v2];
            const float u[3]={b[0]-a[0],b[1]-a[1],b[2]-a[2]};
            const float v[3]={c[0]-a[0],c[1]-a[1],c[2]-a[2]};
            float *p=planes[t];p[0]=u[1]*v[2]-u[2]*v[1];p[1]=u[2]*v[0]-u[0]*v[2];p[2]=u[0]*v[1]-u[1]*v[0];
            const float length=sqrtf(p[0]*p[0]+p[1]*p[1]+p[2]*p[2]);
            if(!isfinite(length) || length<0.000001f)return -1;
            for(unsigned axis=0;axis<3;++axis)p[axis]/=length;
            p[3]=-p[0]*a[0]-p[1]*a[1]-p[2]*a[2];
            if(p[0]*center[0]+p[1]*center[1]+p[2]*center[2]+p[3]>0)
                for(unsigned axis=0;axis<4;++axis)p[axis]=-p[axis];
            if(matrix)for(unsigned axis=0;axis<4u;++axis)if(!isfinite(p[axis]))return -1;
        }
        return model->triangle_count;
}

int recvx_room_actor_graph_shadow_volume(const RecvxRoomRuntimeView *room,unsigned *queue_cursor,float planes[RECVX_MODIFIER_MAX_PLANES][4])
{
    const RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!planes || !queue_cursor || recvx_room_actor_graph_validate(room,owner,NULL,0))return -1;
    const RecvxActorSourceState *s=&owner->source;
    if(s->system.ef_mdfn>512u || *queue_cursor>s->system.ef_mdfn)return -1;
    for(unsigned q=*queue_cursor;q<s->system.ef_mdfn;++q) {
        *queue_cursor=q+1u;
        const O_WRK *op=s->system.ef_mdf[q];
        const uintptr_t at=(uintptr_t)op,base=(uintptr_t)s->effects;
        if(at<base || at-base>=sizeof(s->effects) || (at-base)%sizeof(*op))return -1;
        const unsigned slot=(unsigned)((at-base)/sizeof(*op));
        if(!(op->flg&1u))continue;
        if((op->id!=1u && op->id!=304u) || s->modifier_epoch[q]!=s->effect_epoch[slot])return -1;
        const BH_PWORK *parent=recvx_actor_source_resolve((RecvxActorSourceState *)s,s->effect_parent[slot]);
        if(!parent || (const unsigned char *)parent!=op->lkwkp)return -1;
        if(op->id==304u && parent->id!=19u && parent->id!=29u)return -1;
        if((op->flg&0x1000000u) || (op->stflg&0x1000000u) ||
            ((s->system.gm_flg&0x4000u) && (op->mdflg&0x40u)))continue;
        return shadow_volume_planes(owner,op,NULL,planes);
    }
    return 0;
}

int recvx_room_actor_graph_shadow_prepare(RecvxRoomRuntimeView *room,
    uint64_t generation,uint64_t view_serial,uint32_t part_flags,uint32_t game_flags)
{
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    /* Draw operand admission is local: unrelated enemy preflight cannot
     * erase an already reached modifier matrix prefix. */
    if(!owner || !owner->attached || owner->room_binding!=room || !generation || !view_serial ||
       owner->room_generation!=generation || room->actor_graph_generation!=generation ||
       owner->source.room_generation!=generation || owner->effect_damage_failed ||
       owner->motion_init_failed || owner->source.model_flags_prefix_failed ||
       owner->source.wall_response_pending)return RECVX_ROOM_REQUIRED;
    if(owner->modifier_view_generation==generation && owner->modifier_view_serial==view_serial)
        return owner->modifier_view_ready?RECVX_ROOM_OK:RECVX_ROOM_REQUIRED;
    owner->modifier_view_generation=generation;owner->modifier_view_serial=view_serial;
    owner->modifier_view_ready=0;owner->modifier_volume_count=0;
    RecvxActorSourceState *source=&owner->source;
    if(!(part_flags&0x10u)) { owner->modifier_view_ready=1;return RECVX_ROOM_OK; }
    unsigned rejected_queue=UINT32_MAX,rejected_slot=UINT32_MAX;
    const char *step="queue-count";
    if(source->system.ef_mdfn>512u)goto required;
    for(unsigned q=0;q<source->system.ef_mdfn;++q) {
        rejected_queue=q;rejected_slot=UINT32_MAX;step="queue-owner";
        O_WRK *op=source->system.ef_mdf[q];
        const uintptr_t at=(uintptr_t)op,base=(uintptr_t)source->effects;
        if(at<base || at-base>=sizeof(source->effects) || (at-base)%sizeof(*op))goto required;
        const unsigned slot=(unsigned)((at-base)/sizeof(*op));
        rejected_slot=slot;step="queue-epoch";
        if(!source->effect_epoch[slot] || source->modifier_epoch[q]!=source->effect_epoch[slot])goto required;
        /* Original visibility gate precedes every model/parent/matrix read. */
        if((op->flg&0x1000000u) || (op->stflg&0x1000000u) ||
           ((game_flags&0x4000u) && (op->mdflg&0x40u)))continue;
        step="source-model";
        if((op->id!=1u && op->id!=304u && op->id!=258u) || op->mlwP!=&source->system.efm[1])goto required;
        step="source-matrix";
        if(recvx_actor_source_modifier_matrix(source,slot))goto required;
        for(unsigned n=0;n<16u;++n)if(!isfinite((*op->mtx)[n]))goto required;
        const unsigned n=owner->modifier_volume_count;
        step="convex-geometry";
        const int count=shadow_volume_planes(owner,op,*op->mtx,owner->modifier_volumes[n].planes);
        if(count<=0)goto required;
        owner->modifier_volumes[n].count=(unsigned)count;
        owner->modifier_volumes[n].mirror_visible=(op->mdflg&0x40u)?0u:1u;
        owner->modifier_volume_count=n+1u;
    }
    owner->modifier_view_ready=1;return RECVX_ROOM_OK;
required:
    owner->effect_damage_failed=1;
    if(rejected_slot<512u) {
        const O_WRK *op=&source->effects[rejected_slot];
        fprintf(stderr,"Native modifier operand rejected: step=%s queue=%u slot=%u id=%u type=%u "
            "mdlver=%u scale=%.9g/%.9g/%.9g effect_epoch=%llu queue_epoch=%llu\n",
            step,rejected_queue,rejected_slot,(unsigned)op->id,(unsigned)op->type,(unsigned)op->mdlver,
            op->sx,op->sy,op->sz,(unsigned long long)source->effect_epoch[rejected_slot],
            (unsigned long long)source->modifier_epoch[rejected_queue]);
    }
    fprintf(stderr,"Native boundary failure: boundary=effect.modifier.prepare caller=bhDrawMdfEffect "
        "generation=%llu view_serial=%llu accepted_volumes=%u queue_count=%u "
        "reason=%s source_writes=retained replay=refused\n",
        (unsigned long long)generation,(unsigned long long)view_serial,
        owner->modifier_volume_count,source->system.ef_mdfn,
        source->failure?source->failure:"modifier matrix/geometry owner required");
    return RECVX_ROOM_REQUIRED;
}

int recvx_room_actor_graph_shadow_prepared_volume(const RecvxRoomRuntimeView *room,
    uint64_t generation,uint64_t view_serial,unsigned *cursor,float planes[RECVX_MODIFIER_MAX_PLANES][4],
    unsigned *mirror_visible)
{
    const RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!owner || !cursor || !planes || !mirror_visible || !owner->attached || owner->room_binding!=room ||
       !generation || owner->room_generation!=generation || room->actor_graph_generation!=generation ||
       owner->source.room_generation!=generation || !view_serial ||
       owner->modifier_view_generation!=generation || owner->modifier_view_serial!=view_serial ||
       !owner->modifier_view_ready || owner->modifier_volume_count>512u ||
       *cursor>owner->modifier_volume_count)return -1;
    if(*cursor==owner->modifier_volume_count)return 0;
    const unsigned n=(*cursor)++,count=owner->modifier_volumes[n].count;
    if(!count || count>RECVX_MODIFIER_MAX_PLANES || owner->modifier_volumes[n].mirror_visible>1u)return -1;
    memcpy(planes,owner->modifier_volumes[n].planes,count*sizeof(*planes));
    *mirror_visible=owner->modifier_volumes[n].mirror_visible;
    return (int)count;
}

static void project_source_entity(const BH_PWORK *source, RecvxRoomEntityState *state);

/* The authored ID24 record owns its state. The active two-node descriptor
 * stays with the current ID23 allocation as in bhEne23_Init/bhEne24. */
static int giant_spider_baby_model(const RecvxActorGraphRoomOwner *owner,
    unsigned slot, unsigned *donor, unsigned *ordinal)
{
    const RecvxActorSourceState *s=&owner->source;
    const BH_PWORK *baby=&s->actors[slot];
    if(baby->id!=24u || !baby->lkwkp)return 0;
    const RecvxActorSourceRef ref=s->linked_parent[slot];
    if(!ref.slot_generation || ref.room_generation!=owner->room_generation || ref.slot>=128u ||
       ref.slot_generation!=s->slot_generation[ref.slot] ||
       baby->lkwkp!=(const unsigned char *)&s->actors[ref.slot])return -1;
    const BH_PWORK *parent=&s->actors[ref.slot];
    if(parent->id==3u)return 0;
    if(parent->id!=23u || ref.slot_generation!=owner->model_slot_generation[ref.slot])return -1;
    unsigned first,count;
    if(source_model_stage(owner,baby->mlwP,donor,ordinal,&first,&count) ||
       *donor!=ref.slot || *ordinal<2u || *ordinal>5u || first || count!=2u ||
       baby->mlwP!=&parent->mdl[*ordinal])return -1;
    return 1;
}

int recvx_room_actor_graph_attachment(const RecvxRoomRuntimeView *room,
    unsigned slot, RecvxActorAttachmentView *view)
{
    const RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!view || recvx_room_actor_graph_validate(room,owner,NULL,0) ||
        slot>=owner->source.system.ewk_n)return -1;
    const RecvxActorSourceState *s=&owner->source;
    const BH_PWORK *actor=&s->actors[slot];
    if(!(actor->flg&1u) || (actor->flg&0x80000000u) || (actor->stflg&0x41000000u))return 0;
    if(actor->id==24u) {
        unsigned donor,ordinal;
        const int borrowed=giant_spider_baby_model(owner,slot,&donor,&ordinal);
        if(borrowed<=0)return borrowed;
        if(actor->mdflg&1u)return 0;
        unsigned record=0;
        while(record<room->enemy_count && room->enemy_pool_slot[record]!=donor)++record;
        if(record==room->enemy_count || ordinal>=room->enemy_models[record].model_count ||
           owner->giant_spider_baby_draw[slot].epoch!=s->slot_generation[slot] ||
           owner->giant_spider_baby_draw[slot].donor_epoch!=s->slot_generation[donor] ||
           owner->giant_spider_baby_draw[slot].donor!=donor ||
           owner->giant_spider_baby_draw[slot].ordinal!=ordinal)return -1;
        view->slot=slot;view->record=record;view->ordinal=ordinal;view->first=0;view->count=2;
        view->skin_pose=NULL;
        project_source_actor(actor,&view->actor,NULL,slot);
        project_source_entity(actor,&view->entity);
        memcpy(view->work,owner->giant_spider_baby_draw[slot].work,sizeof(owner->giant_spider_baby_draw[slot].work));
        memcpy(view->flags,owner->giant_spider_baby_draw[slot].flags,sizeof(owner->giant_spider_baby_draw[slot].flags));
        return 1;
    }
    const int bomb=actor->id==0x24u;
    if(actor->id!=18u && actor->id!=0x22u && actor->id!=0x23u && !bomb &&
       actor->id!=0x25u && actor->id!=31u && actor->id!=32u)return 0;
    /* The original draws neither hidden heads nor hidden fragments. The
     * current ID31 controller can have been registered by a different family. */
    if(actor->mdflg&1u)return 0;

    const RecvxActorSourceRef ref=s->linked_parent[slot];
    const BH_PWORK *parent=recvx_actor_source_resolve((RecvxActorSourceState *)s,ref);
    const int steve_arm=parent && parent->id==17u && (actor->id==31u || actor->id==32u);
    const int alexia=parent && parent->id==13u && (actor->id==31u || actor->id==18u);
    if(actor->id==18u && !alexia)return -1;
    if(alexia && (actor->type >= (actor->id==31u?6u:4u) ||
       recvx_actor_source_resolve((RecvxActorSourceState *)s,
          s->alexia_final.refs[actor->id==31u?24u:1u+actor->type])!=actor))return -1;
    if(actor->id==32u && !steve_arm)return 0;
    if(!parent || (!alexia && !steve_arm && parent->id!=1u && !(actor->id==31u && parent->id==2u)) ||
       !source_model_descriptor_owned(owner,actor->mlwP))return -1;
    /* bhEne01Bom_Init/Move own visibility, including retirement on blast.
     * bhCalcModel already wrote the linked work used by the hit capsules. */
    if(bomb && ((parent->mdlver!=40u && parent->mdlver!=41u) ||
       !(actor->flg&0x80u) || actor->lkono!=9 || actor->lkwkp!=(const unsigned char *)parent ||
       actor->mlwP!=&actor->mdl[0] ||
       actor->mlwP->owP!=parent->mdl[2].owP))return -1;
    const int worm=actor->id==0x23u;
    if(worm && actor->exp1!=(const unsigned char *)parent)return -1;
    if(actor->flg&0x80u) {
        const O_WRK *link=recvx_actor_source_link_parent((RecvxActorSourceState *)s,actor);
        if(!link)return -1;
        if(link->stflg&0x1000000u)return 0;
    } else if(!worm && actor->lkwkp!=(const unsigned char *)parent) {
        return -1;
    }
    unsigned donor,ordinal,first,count;
    if(source_model_stage(owner,actor->mlwP,&donor,&ordinal,&first,&count) ||
        donor!=ref.slot || count>256u || (steve_arm && (first || ordinal!=35u-actor->id)))return -1;
    unsigned record=0;
    while(record<room->enemy_count && room->enemy_pool_slot[record]!=donor)++record;
    if(record==room->enemy_count || ordinal>=room->enemy_models[record].model_count ||
       owner->model_slot_generation[donor]!=ref.slot_generation)return -1;
    if(bomb && (ordinal!=2u || first || !count || count!=owner->model_node_counts[donor][ordinal]))return -1;
    view->slot=slot;view->record=record;view->ordinal=ordinal;view->first=first;view->count=count;
    /* The worm borrows a full SKIN+MDL ordinal from its zombie parent. The
     * renderer evaluates the skin with this child's current work matrices. */
    view->skin_pose=NULL;
    if(alexia) {
        const unsigned expected=actor->id==31u?13u:actor->type?3u*actor->type-2u:10u;
        if(ordinal!=expected || first || count!=owner->model_node_counts[donor][ordinal] ||
           actor->mlwP!=&parent->mdl[ordinal])return -1;
        if(room->enemy_models[record].models[ordinal].skin) {
            if(!owner->model_poses[donor][ordinal])return -1;
            view->skin_pose=owner->model_poses[donor][ordinal];
        }
    }
    if(worm && room->enemy_models[record].models[ordinal].skin) {
        if(ordinal!=2u || first || count!=owner->model_node_counts[donor][ordinal] ||
           !owner->model_poses[donor][ordinal])return -1;
        view->skin_pose=owner->model_poses[donor][ordinal];
    }
    project_source_actor(actor,&view->actor,NULL,slot);
    project_source_entity(actor,&view->entity);
    for(unsigned n=0;n<count;++n) {
        memset(&view->work[n],0,sizeof(view->work[n]));
        view->work[n].flags=actor->mlwP->owP[n].flg;
        memcpy(view->work[n].matrix,actor->mlwP->owP[n].mtx,64);
        view->flags[n]=actor->mlwP->objP[n].evalflags;
    }
    return 1;
}

int recvx_room_actor_graph_egg_view(const RecvxRoomRuntimeView *room,unsigned slot,
    unsigned *ordinal,RecvxRoomActorState *actor,RecvxRoomEntityState *entity)
{
    const RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!owner || !ordinal || !actor || !entity || !owner->attached ||
       !owner->room_generation || owner->source.room_generation!=owner->room_generation ||
       room->actor_graph_generation!=owner->room_generation || slot>=owner->source.system.ewk_n || slot>=128u)return -1;
    const BH_PWORK *source=&owner->source.actors[slot];
    if(source->id!=27u || !(source->flg&1u) || (source->flg&0x80000000u) || (source->stflg&0x41000000u))return 0;
    if((source->flg&0x80u) && !recvx_actor_source_link_parent((RecvxActorSourceState *)&owner->source,source))return -1;
    if((source->flg&0x80u) && (owner->source.player.stflg&0x1000000u))return 0;
    const int index=egg_model_ordinal(owner,source->mlwP);if(index<0)return -1;
    *ordinal=6u+(unsigned)index;
    project_source_actor(source,actor,NULL,slot);project_source_entity(source,entity);
    return 1;
}

int recvx_room_actor_graph_egg_pose(const RecvxRoomRuntimeView *room,unsigned slot,
    const RecvxRoomObjectPose **pose,const RecvxRoomObjectWork **work)
{
    unsigned ordinal;RecvxRoomActorState actor;RecvxRoomEntityState entity;
    if(!pose || !work || recvx_room_actor_graph_egg_view(room,slot,&ordinal,&actor,&entity)!=1)return -1;
    const RecvxActorGraphRoomOwner *owner=room->actor_graph_owner;
    if(owner->egg_draw[slot].epoch!=owner->source.slot_generation[slot] ||
       owner->egg_draw[slot].ordinal!=ordinal)return -1;
    *pose=owner->egg_draw[slot].pose;*work=owner->egg_draw[slot].work;return 0;
}

/* Set/SetEX retain mlwP->obj_num while replacing the geometry ordinals.
 * Admit both node arrays and the renderer's current O_WORK against their own
 * attachment allocations before any source push/calc or event field writes. */
static int source_morph_span(const RecvxActorGraphRoomOwner *owner, unsigned slot,
    const BH_PWORK *actor, const NJS_CNK_OBJECT *a, const NJS_CNK_OBJECT *b,
    unsigned *geometry_ordinal)
{
    unsigned first, ordinal = UINT32_MAX;
    if (!owner || !actor || !geometry_ordinal || slot >= RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        actor != &owner->source.actors[slot] || actor->mdl_no >= RECVX_ROOM_ENEMY_MAX_MODELS ||
        actor->mlwP != &actor->mdl[actor->mdl_no])
        return 0;
    const ML_WORK *model = actor->mlwP;
    if (model->obj_num > 256u ||
        model->owP != owner->model_works[slot][actor->mdl_no] ||
        !source_model_span(owner->model_works[slot][actor->mdl_no], model->owP,
            owner->model_node_counts[slot][actor->mdl_no], model->obj_num,
            sizeof(*model->owP), &first))
        return 0;
    for (unsigned m = 0; m < RECVX_ROOM_ENEMY_MAX_MODELS; ++m)
        if (owner->model_nodes[slot][m] == a && owner->model_poses[slot][m] &&
            source_model_span(owner->model_nodes[slot][m], a,
                owner->model_node_counts[slot][m], model->obj_num, sizeof(*a), &first)) {
            ordinal = m;
            break;
        }
    if (ordinal == UINT32_MAX) return 0;
    /* The inactive draw branch never reads B. Set/SetEX require it below. */
    if (!b && !(actor->mdflg & 2u)) {
        *geometry_ordinal = ordinal;
        return 1;
    }
    for (unsigned m = 0; m < RECVX_ROOM_ENEMY_MAX_MODELS; ++m)
        if (source_model_span(owner->model_nodes[slot][m], b,
            owner->model_node_counts[slot][m], model->obj_num, sizeof(*b), &first)) {
            *geometry_ordinal = ordinal;
            return 1;
        }
    return 0;
}

/* bhSetEneMdl converts each variant before bhDrawEnemy morphs its
 * vertices. Stage those converted streams only for the borrowed draw. */
typedef struct RecvxMorphSkinStream {
    NJS_CNK_MODEL *mesh;
    int *original;
    size_t original_size, size, offset;
    const RecvxRoomSkinVertex *vertices;
    unsigned count;
} RecvxMorphSkinStream;

static int prepare_morph_skin_streams(const RecvxRoomEnemyContainer *container,
    const BH_PWORK *actor, unsigned first, unsigned second,
    RecvxMorphSkinStream streams[256], unsigned *stream_count, size_t *bytes)
{
    const RecvxRoomSkinView *skin = container->models[actor->mdl_no].skin;
    const unsigned ordinals[2] = {first, second};
    NJS_CNK_OBJECT *nodes[2] = {actor->obj_a, actor->obj_b};
    if (skin->node_count != actor->mlwP->obj_num) return 0;
    for (unsigned variant = 0; variant < 2u; ++variant) {
        if (variant == 1u && first == second) break;
        const RecvxRoomEnemyModel *model = &container->models[ordinals[variant]];
        const RecvxRoomSkinView *bind = model->skin;
        if (!bind || !model->skin_vertices || model->face_hierarchy ||
            bind->node_count != skin->node_count || bind->vertex_count != skin->vertex_count ||
            bind->size != skin->size || memcmp(bind->data, skin->data, skin->size))
            return 0;
        for (unsigned g = 0; g < 128u; ++g) {
            const RecvxRoomSkinGroup *group = &bind->groups[g];
            if (!group->vertex_count) continue;
            if (*stream_count >= 256u || group->owner_node >= bind->node_count ||
                group->vertex_count > 4096u || group->first_vertex > bind->vertex_count ||
                group->vertex_count > bind->vertex_count - group->first_vertex)
                return 0;
            NJS_CNK_MODEL *mesh = nodes[variant][group->owner_node].model;
            const size_t size = 64u + (size_t)group->vertex_count * 32u;
            if (!mesh || !mesh->vlist || mesh->vlist_size < size || *bytes > SIZE_MAX - size)
                return 0;
            for (unsigned i = 0; i < *stream_count; ++i)
                if (streams[i].mesh == mesh) return 0;
            streams[(*stream_count)++] = (RecvxMorphSkinStream){mesh, mesh->vlist,
                mesh->vlist_size, size, *bytes, model->skin_vertices + group->first_vertex,
                group->vertex_count};
            *bytes += size;
        }
    }
    return *stream_count != 0u;
}

typedef struct RecvxMorphDrawContext {
    RecvxActorGraphRoomOwner *owner;
    RecvxRoomActorMorphSubmit submit;
    void *context;
    unsigned slot;
    const RecvxRoomSkinView *skin;
    const RecvxRoomSkinVertex *bind_vertices;
} RecvxMorphDrawContext;

static int morph_submit_adapter(void *context, BH_PWORK *actor)
{
    RecvxMorphDrawContext *draw = (RecvxMorphDrawContext *)context;
    unsigned ordinal;
    if (!draw || !draw->owner || !draw->submit || !actor ||
        !source_morph_span(draw->owner, draw->slot, actor, actor->obj_a,
            (actor->mdflg & 2u) ? actor->obj_b : NULL, &ordinal) || !actor->mlwP->objP)
        return RECVX_ACTOR_SOURCE_REQUIRED;
    RecvxRoomActorMorphNode nodes[256];
    memset(nodes, 0, sizeof(nodes));
    for (unsigned i = 0; i < actor->mlwP->obj_num; ++i) {
        NJS_CNK_OBJECT *source = &actor->obj_a[i];
        NJS_CNK_MODEL *model = source->model;
        nodes[i].position[0] = source->pos[0]; nodes[i].position[1] = source->pos[1];
        nodes[i].position[2] = source->pos[2];
        nodes[i].angles[0] = source->ang[0]; nodes[i].angles[1] = source->ang[1];
        nodes[i].angles[2] = source->ang[2]; nodes[i].eval_flags = source->evalflags;
        if (model) {
            nodes[i].vlist = model->vlist; nodes[i].vlist_size = model->vlist_size;
            nodes[i].plist = model->plist; nodes[i].plist_size = model->plist_size;
        }
        nodes[i].matrix = draw->owner->model_works[draw->slot][actor->mdl_no][i].mtx;
    }
    RecvxRoomActorMorphView view = {0};
    view.model_ordinal = ordinal;
    view.node_count = actor->mlwP->obj_num;
    view.nodes = nodes;
    if (!draw->skin) return draw->submit(draw->context, &view);

    const RecvxRoomSkinView *skin = draw->skin;
    const size_t count = skin->vertex_count;
    RecvxRoomSkinVertex *vertices = malloc(2u * count * sizeof(*vertices));
    if (!vertices) return RECVX_ACTOR_SOURCE_REQUIRED;
    RecvxRoomSkinVertex *skinned = vertices + count;
    RecvxRoomObjectPose pose[256] = {0};
    for (unsigned i = 0; i < view.node_count; ++i)
        memcpy(pose[i].angles, nodes[i].angles, sizeof(pose[i].angles));
    memcpy(vertices, draw->bind_vertices, count * sizeof(*vertices));
    int result = RECVX_ACTOR_SOURCE_REQUIRED;
    for (unsigned g = 0; g < 128u; ++g) {
        const RecvxRoomSkinGroup *group = &skin->groups[g];
        if (!group->vertex_count) continue;
        if (group->owner_node >= view.node_count || group->first_vertex > count ||
            group->vertex_count > count - group->first_vertex)
            goto done;
        const RecvxRoomActorMorphNode *node = &nodes[group->owner_node];
        const unsigned char *stream = (const unsigned char *)node->vlist;
        if (!stream || node->vlist_size < 64u + (size_t)group->vertex_count * 32u ||
            stream[0] != 0x33u ||
            (unsigned)(stream[6] | (unsigned)stream[7] << 8) != group->vertex_count)
            goto done;
        for (unsigned i = 0; i < group->vertex_count; ++i) {
            RecvxRoomSkinVertex *vertex = &vertices[group->first_vertex + i];
            const unsigned char *lanes = stream + 64u + (size_t)i * 32u;
            memcpy(vertex->position, lanes, sizeof(vertex->position));
            memcpy(vertex->normal, lanes + sizeof(vertex->position), sizeof(vertex->normal));
        }
    }
    memcpy(view.skinned_origin, &actor->px, sizeof(view.skinned_origin));
    if (!recvx_room_skin_evaluate(skin, vertices, pose,
            (const RecvxRoomObjectWork *)actor->mlwP->owP, view.node_count, 0,
            view.skinned_origin, skinned, count, NULL, 0)) {
        view.skinned_vertices = skinned;
        result = draw->submit(draw->context, &view);
    }
done:
    free(vertices);
    return result;
}

int recvx_room_actor_graph_morph_draw(RecvxRoomRuntimeView *room, unsigned slot,
    RecvxRoomActorMorphSubmit submit, void *context, char *error, size_t error_size)
{
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (error && error_size) *error = 0;
    if (recvx_room_actor_graph_validate(room, owner, error, error_size) ||
        slot >= RECVX_ROOM_RUNTIME_MAX_ENEMIES || slot >= owner->source.system.ewk_n || !submit)
        return require_owner(error, error_size, "actor morph room owner is stale");
    BH_PWORK *actor = &owner->source.actors[slot];
    unsigned ordinal;
    if (!source_morph_span(owner, slot, actor, actor->obj_a,
        (actor->mdflg & 2u) ? actor->obj_b : NULL, &ordinal))
        return require_owner(error, error_size, "actor morph node/work allocation span required");
    size_t required = 0;
    int result = recvx_actor_morph_required(actor, &required);
    if (result) return result == RECVX_ACTOR_SOURCE_INVALID ?
        fail(error, error_size, "actor morph source is invalid") :
        require_owner(error, error_size, "actor morph source geometry is required");
    if (required > owner->morph_capacity) {
        unsigned char *buffer = (unsigned char *)_aligned_malloc(required + 64u, 16);
        if (!buffer) return require_owner(error, error_size, "actor morph scratch allocation failed");
        _aligned_free(owner->morph_buffer);
        owner->morph_buffer = buffer; owner->morph_capacity = required + 64u;
    }
    RecvxMorphDrawContext draw = { owner, submit, context, slot, NULL, NULL };
    RecvxActorMorphScratch scratch = {0};
    scratch.buffer = owner->morph_buffer; scratch.capacity = owner->morph_capacity;
    RecvxMorphSkinStream streams[256];
    unsigned stream_count = 0;
    unsigned char *skin_buffer = NULL;
    for (unsigned record = 0; record < room->enemy_count; ++record) {
        if (room->enemy_pool_slot[record] != slot) continue;
        const RecvxRoomEnemyContainer *container = &room->enemy_models[record];
        if (actor->mdl_no >= container->model_count || ordinal >= container->model_count)
            return require_owner(error, error_size, "actor morph skin model owner required");
        const RecvxRoomEnemyModel *active = &container->models[actor->mdl_no];
        if (!active->skin) break;

        unsigned second = 0;
        while (second < container->model_count && second < RECVX_ROOM_ENEMY_MAX_MODELS &&
               owner->model_nodes[slot][second] != actor->obj_b)
            ++second;
        size_t bytes = 0;
        if (second >= container->model_count || second >= RECVX_ROOM_ENEMY_MAX_MODELS ||
            !(actor->mdflg & 2u) || !active->skin_vertices || active->face_hierarchy ||
            !prepare_morph_skin_streams(container, actor, ordinal, second, streams,
                &stream_count, &bytes))
            return require_owner(error, error_size, "actor morph skin streams required");
        skin_buffer = malloc(bytes);
        if (!skin_buffer)
            return require_owner(error, error_size, "actor morph skin stream allocation failed");
        for (unsigned i = 0; i < stream_count; ++i) {
            const RecvxMorphSkinStream *stream = &streams[i];
            unsigned char *target = skin_buffer + stream->offset;
            memcpy(target, stream->original, 64u);
            for (unsigned v = 0; v < stream->count; ++v) {
                unsigned char *lanes = target + 64u + (size_t)v * 32u;
                memcpy(lanes, stream->vertices[v].position, 16u);
                memcpy(lanes + 16u, stream->vertices[v].normal, 16u);
            }
            stream->mesh->vlist = (int *)target;
            stream->mesh->vlist_size = stream->size;
        }
        draw.skin = active->skin;
        draw.bind_vertices = active->skin_vertices;
        break;
    }
    result = recvx_actor_morph_draw(actor, &scratch, morph_submit_adapter, &draw);
    for (unsigned i = 0; i < stream_count; ++i) {
        streams[i].mesh->vlist = streams[i].original;
        streams[i].mesh->vlist_size = streams[i].original_size;
    }
    free(skin_buffer);
    if (result) return require_owner(error, error_size, "actor morph source draw rejected");
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_event_morph(RecvxRoomRuntimeView *room, unsigned kind,
    unsigned index, const unsigned char *instruction, size_t size, int cnt2, int cnt3,
    unsigned *source_result, char *error, size_t error_size)
{
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (error && error_size) *error = 0;
    if (recvx_room_actor_graph_validate(room, owner, error, error_size) ||
        !instruction || !source_result || kind > 1u)
        return fail(error, error_size, "actor morph event owner or operand invalid");
    unsigned slot = index;
    if (kind == 1u) {
        if (index >= RECVX_ROOM_RUNTIME_MAX_ENEMIES || index >= room->enemy_count ||
            room->enemy_pool_slot[index] >= RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
            room->enemy_pool_slot[index] >= owner->source.system.ewk_n)
            return require_owner(error, error_size, "actor morph event enemy identity required");
        slot = room->enemy_pool_slot[index];
    } else if (index != 0u) {
        return require_owner(error, error_size, "actor morph event player identity required");
    }
    BH_PWORK *actor = &owner->source.actors[slot];
    if (kind == 0u) return require_owner(error, error_size,
        "actor morph player source family required");
    /* The leaf owns opcode width/malformed classification. Only read Set
     * operands once its whole instruction is present; reject before writes. */
    if (size && ((instruction[0] == 0x4fu && size >= 6u) ||
                 (instruction[0] == 0x84u && size >= 8u)) &&
        instruction[1] <= 1u && instruction[3] < RECVX_ROOM_ENEMY_MAX_MODELS &&
        instruction[4] < RECVX_ROOM_ENEMY_MAX_MODELS) {
        unsigned ordinal;
        if (!actor->mbp[instruction[4]] ||
            !source_morph_span(owner, slot, actor, actor->mbp[instruction[3]],
                actor->mbp[instruction[4]], &ordinal))
            return require_owner(error, error_size, "actor morph event node/work allocation span required");
    }
    const int result = recvx_actor_morph_event(actor, instruction, size, cnt2, cnt3, source_result);
    if (result == RECVX_ACTOR_SOURCE_INVALID)
        return fail(error, error_size, "actor morph event malformed");
    if (result == RECVX_ACTOR_SOURCE_REQUIRED)
        return require_owner(error, error_size, "actor morph event source required");
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_morph_active(const RecvxRoomRuntimeView *room, unsigned slot)
{
    const RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (recvx_room_actor_graph_validate(room, owner, NULL, 0) ||
        slot >= RECVX_ROOM_RUNTIME_MAX_ENEMIES || slot >= owner->source.system.ewk_n)
        return 0;
    const BH_PWORK *actor = &owner->source.actors[slot];
    return (actor->mdflg & 2u) != 0 && actor->obj_a && actor->obj_b;
}

static int egg_model_ordinal(const RecvxActorGraphRoomOwner *owner,const ML_WORK *model)
{
    const RecvxPlayerResource *r=owner?owner->player_texture_resource:NULL;
    if(!r || r!=owner->source.head_texture_resource)return -1;
    for(unsigned i=0;i<2u;++i) {
        const unsigned m=6u+i;
        if(m<r->model_count && model==&owner->source.player.mdl[m] && owner->egg_nodes[i] && owner->egg_work[i] &&
           model->objP==owner->egg_nodes[i] && model->owP==owner->egg_work[i] &&
           model->obj_num==r->models[m].model.object_count)return (int)i;
    }
    return -1;
}
static int prepare_egg_model(const RecvxPlayerModel *native, NJS_CNK_OBJECT **out_nodes, O_WORK **out_work)
{
    const unsigned count=native->model.object_count;
    RecvxMldBlockView block;
    if(!count || count>5u || !native->pose || !native->work ||
       recvx_effect_parse_mld(native->model.data,native->model.size,&block) ||
       block.object_count!=count)return RECVX_ROOM_REQUIRED;
    if((*out_nodes==NULL)!=(*out_work==NULL))return RECVX_ROOM_REQUIRED;
    if(!*out_nodes) {
        NJS_CNK_OBJECT *nodes=calloc(count,sizeof(NJS_CNK_OBJECT));
        O_WORK *work=calloc(count,sizeof(O_WORK));
        if(!nodes || !work) {free(nodes);free(work);return RECVX_ROOM_REQUIRED;}
        int result=bind_node_links(nodes,native->pose,count,NULL,0);
        for(unsigned n=0;!result && n<count;++n) {
            RecvxMldObjectView object;
            if(recvx_effect_mld_object(&block,n,&object)) {result=RECVX_ROOM_REQUIRED;break;}
            memcpy(nodes[n].pos,native->pose[n].position,12);
            memcpy(nodes[n].ang,native->pose[n].angles,12);
            /* Model4 alone owns a mutable node_flags sidecar. Egg models
             * retain the authored NJS evalflags from their actual MLD. */
            nodes[n].evalflags=object.eval_flags;
            work[n].flg=native->work[n].flags;
            memcpy(work[n].mtx,native->work[n].matrix,64);
        }
        if(result) {free(nodes);free(work);return RECVX_ROOM_REQUIRED;}
        /* Publish only the fully initialized pair. Rebinding never resets
         * motion-owned locals or the same source O_WORK on later frames. */
        *out_nodes=nodes;*out_work=work;
    }
    return RECVX_ROOM_OK;
}

static void publish_egg_model(RecvxActorGraphRoomOwner *owner, unsigned i)
{
    const unsigned m=6u+i;
    const RecvxPlayerModel *native=&owner->player_texture_resource->models[m];
    ML_WORK *model=&owner->source.player.mdl[m];
    model->obj_num=native->model.object_count;
    model->objP=owner->egg_nodes[i];model->owP=owner->egg_work[i];
    model->datP=(void*)native->model.data;model->texP=owner->source.player.txp[m];model->flg=native->model.status;
}

static int bind_egg_models(RecvxActorGraphRoomOwner *owner)
{
    const RecvxPlayerResource *r=owner->player_texture_resource;
    if(!r)return RECVX_ROOM_REQUIRED;
    if(r->model_count>7u && !owner->egg_motion_bridge) {
        RecvxRoomMotionBridge *bridge=create_motion_bridge(&r->motion);
        if(!bridge)return RECVX_ROOM_REQUIRED;
        owner->egg_motion_bridge=bridge;owner->source.egg_motion=bridge->bank;
        owner->source.egg_motion_count=r->motion.slot_count;
    }
    for(unsigned i=0;i<2u && 6u+i<r->model_count;++i) {
        if(prepare_egg_model(&r->models[6u+i],&owner->egg_nodes[i],&owner->egg_work[i]))
            return RECVX_ROOM_REQUIRED;
        publish_egg_model(owner,i);
    }
    return RECVX_ROOM_OK;
}
/* Same-room changes keep the session resource address, body links, graph
 * player, room-generation pouch and any live egg actors. Build both new
 * source MN_WORK views before Monitor publishes a single texture batch. */
struct RecvxPlayerGraphSwap {
    RecvxActorGraphRoomOwner *owner;
    unsigned profile, eye;
    float radius, height;
    RecvxRoomMotionBridge *motion[2], *egg_motion;
    RecvxRoomMotionBank *snapshot[2];
    NJS_CNK_OBJECT *egg_nodes[2];
    O_WORK *egg_work[2];
};

int recvx_room_actor_graph_player_swap_ready(const RecvxRoomRuntimeView *room,
    const RecvxPlayerResource *current)
{
    const RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!owner || !current || current->texture_owner!=current ||
       owner->room_binding!=room || owner->room_generation!=owner->source.room_generation ||
       recvx_room_actor_graph_validate(room,owner,NULL,0) || owner->source.head_frame_failed ||
       owner->source.player_basic_prefix_failed)return -1;
    const BH_PWORK *p=&owner->source.player;
    if(!owner->player_bound || owner->source.entered || recvx_actor_source_active ||
       owner->player_event_model_pose || owner->source.player_resource ||
       owner->source.head_frame_prefix || owner->player_stair_active || p->hp<=0 ||
       p->mdl_no || (p->flg&0x80u))return 0;
    if(!player_pouch_ready(owner) || owner->player_texture_resource!=current ||
       owner->source.head_texture_resource!=current || !owner->player_nodes ||
       !owner->player_model_work || !current->model_count ||
       owner->player_node_count!=RECVX_PLAYER_BODY_JOINTS ||
       current->models[0].model.object_count!=owner->player_node_count ||
       p->mlwP!=&p->mdl[0] || p->mdl[0].objP!=owner->player_nodes ||
       p->mdl[0].owP!=owner->player_model_work || p->mdl[0].obj_num!=owner->player_node_count ||
       !source_model_matrix((void *)owner,p))return -1;
    return 1;
}

void recvx_room_actor_graph_player_swap_discard(RecvxPlayerGraphSwap *stage)
{
    if(!stage)return;
    for(unsigned i=0;i<2u;++i) {
        release_motion_bridge(stage->motion[i]);
        free(stage->snapshot[i]);
        free(stage->egg_nodes[i]);
        free(stage->egg_work[i]);
    }
    release_motion_bridge(stage->egg_motion);
    free(stage);
}

static int stage_player_eggs(RecvxPlayerGraphSwap *stage, const RecvxPlayerResource *next)
{
    const RecvxActorGraphRoomOwner *owner=stage->owner;
    const RecvxPlayerResource *current=owner->player_texture_resource;
    if(next->model_count<=7u)
        return current->model_count<=7u && !owner->egg_motion_bridge;
    if(!owner->egg_motion_bridge) {
        if(current->model_count>7u || next->motion.slot_count>RECVX_ROOM_MOTION_SLOTS)return 0;
        stage->egg_motion=create_motion_bridge(&next->motion);
        if(!stage->egg_motion)return 0;
        for(unsigned i=0;i<2u;++i)
            if(prepare_egg_model(&next->models[6u+i],&stage->egg_nodes[i],&stage->egg_work[i]))
                return 0;
        return 1;
    }
    /* Already attached actors borrow the existing ML_WORK and MN_WORK.
     * Keep their local animation and matrices only for identical Claire
     * assets, regardless of which body container supplied them. */
    const RecvxRoomMotionBridge *bridge=owner->egg_motion_bridge;
    if(current->model_count<=7u || owner->source.egg_motion!=bridge->bank ||
       current->motion.slot_count<98u || next->motion.slot_count<98u)return 0;
    for(unsigned i=6u;i<=7u;++i) {
        const RecvxMldBlockView *a=&current->models[i].model, *b=&next->models[i].model;
        if(egg_model_ordinal(owner,&owner->source.player.mdl[i])!=(int)(i-6u) ||
           !a->data || !b->data || !a->size || a->size!=b->size ||
           a->object_count!=b->object_count || memcmp(a->data,b->data,a->size))return 0;
    }
    for(unsigned i=93u;i<=97u;++i) {
        const RecvxRoomMotionWork *a=&current->motion.slots[i], *b=&next->motion.slots[i];
        if(!a->data || !b->data || !a->size || a->size!=b->size ||
           memcmp(a->data,b->data,a->size))return 0;
    }
    return 1;
}

int recvx_room_actor_graph_player_swap_stage(const RecvxRoomRuntimeView *room,
    const RecvxPlayerResource *current, const RecvxPlayerResource *next,
    const RecvxRoomActorState *actor, unsigned profile, RecvxPlayerGraphSwap **stage)
{
    if(!stage || *stage || !next || next==current || next->texture_owner!=next ||
       !next->model_count || next->model_count>RECVX_PLAYER_MODELS ||
       !actor || !actor->motion_bank || actor->motion_bank!=actor->previous_motion_bank ||
       actor->motion_bank->slot_count>RECVX_ROOM_MOTION_SLOTS ||
       actor->motion_number>=actor->motion_bank->slot_count || actor->model_number ||
       (actor->motion_type && actor->motion_type!=recvx_player_motion_remap_table()) ||
       recvx_room_actor_graph_player_swap_ready(room,current)!=1)return RECVX_ROOM_REQUIRED;
    RecvxActorGraphRoomOwner *owner=room->actor_graph_owner;
    const RecvxPlayerModel *body=&next->models[0];
    const RecvxRoomMotionWork *clip=&actor->motion_bank->slots[actor->motion_number];
    if(!clip->data || clip->object_count!=owner->player_node_count || actor->frame<0 ||
       (unsigned)actor->frame/65536u>=clip->frame_count || !body->work ||
       body->model.object_count!=owner->player_node_count ||
       validate_node_links(owner->player_nodes,body->pose,owner->player_node_count,NULL,0))
        return RECVX_ROOM_REQUIRED;
    RecvxPlayerGraphSwap *candidate=calloc(1,sizeof(*candidate));
    if(!candidate)return RECVX_ROOM_REQUIRED;
    candidate->owner=owner;
    candidate->profile=profile;
    if(recvx_player_dimensions(profile,&candidate->radius,&candidate->height))goto refused;
    /* Keep the existing blink phase and texture-list selection. */
    candidate->eye=3u;
    for(unsigned i=0;i<3u;++i) {
        unsigned first,count;
        const void *old=recvx_player_texture_list(current,i);
        const void *list=recvx_player_texture_list(next,i);
        if(!old || old!=owner->source.player.txp[i] ||
           recvx_player_texture_view(next,list,&first,&count))goto refused;
        if(old==owner->source.player.mdl[0].texP)candidate->eye=i;
    }
    if(candidate->eye>=3u || !stage_player_eggs(candidate,next))goto refused;
    for(unsigned i=0;i<2u;++i) {
        candidate->motion[i]=create_motion_bridge(actor->motion_bank);
        candidate->snapshot[i]=malloc(sizeof(*candidate->snapshot[i]));
        if(!candidate->motion[i] || !candidate->snapshot[i])goto refused;
        memcpy(candidate->snapshot[i],actor->motion_bank,sizeof(*candidate->snapshot[i]));
    }
    *stage=candidate;
    return RECVX_ROOM_OK;
refused:
    recvx_room_actor_graph_player_swap_discard(candidate);
    return RECVX_ROOM_REQUIRED;
}

void recvx_room_actor_graph_player_swap_commit(RecvxPlayerGraphSwap *stage,
    const RecvxRoomActorState *actor, const RecvxPlayerActionWork *action)
{
    RecvxActorGraphRoomOwner *owner=stage->owner;
    const RecvxPlayerResource *resource=owner->player_texture_resource;
    const RecvxPlayerModel *body=&resource->models[0];
    BH_PWORK *p=&owner->source.player;
    publish_node_links(owner->player_nodes,body->pose,owner->player_node_count);
    publish_player_pose(owner,body->pose,body->work);
    for(unsigned i=0;i<16u;++i)p->txp[i]=(NJS_TEXLIST *)recvx_player_texture_list(resource,i);
    p->mdl[0].texP=p->txp[stage->eye];
    if(stage->egg_motion) {
        owner->egg_motion_bridge=stage->egg_motion;
        owner->source.egg_motion=stage->egg_motion->bank;
        owner->source.egg_motion_count=resource->motion.slot_count;
        for(unsigned i=0;i<2u;++i) {
            owner->egg_nodes[i]=stage->egg_nodes[i];
            owner->egg_work[i]=stage->egg_work[i];
        }
    }
    if(resource->model_count>7u)
        for(unsigned i=0;i<2u;++i)publish_egg_model(owner,i);
    /* Retire the event reset cache too. A restored plmthp may have the
     * same native bank address but the old body's copied motion payload. */
    p->mnwP=stage->motion[0]->bank;
    p->mnwPb=stage->motion[1]->bank;
    owner->source.system.plmthp=p->mnwPb;
    owner->source.player_motion_count=actor->motion_bank->slot_count;
    rebind_object_player_motion(owner, p->mnwPb, actor->previous_motion_bank);
    owner->source.player_previous_motion_count=actor->previous_motion_bank->slot_count;
    release_motion_bridge(owner->player_motion_bridge);
    release_motion_bridge(owner->player_previous_motion_bridge);
    release_motion_bridge(owner->player_reset_motion_bridge);
    free(owner->player_motion_snapshot);
    free(owner->player_previous_motion_snapshot);
    free(owner->player_reset_motion_snapshot);
    owner->player_motion_bridge=stage->motion[0];
    owner->player_previous_motion_bridge=stage->motion[1];
    owner->player_motion=p->mnwP;
    owner->player_previous_motion=p->mnwPb;
    owner->player_motion_bank=actor->motion_bank;
    owner->player_previous_motion_bank=actor->previous_motion_bank;
    owner->player_motion_snapshot=stage->snapshot[0];
    owner->player_previous_motion_snapshot=stage->snapshot[1];
    owner->player_reset_motion_bridge=NULL;
    owner->player_reset_motion=NULL;
    owner->player_reset_motion_bank=NULL;
    owner->player_reset_motion_snapshot=NULL;
    owner->player_reset_entry_bank=NULL;
    p->ar=stage->radius;p->ah=stage->height;
    p->car=p->ar-1.0f;p->cah=p->ah-1.0f;
    owner->source.system.ply_id=(char)stage->profile;
    p->flg=action->flags;p->wpnr_no=action->weapon_number;
    p->ct0=actor->counters[0];p->ct1=actor->counters[1];
    p->ct2=actor->counters[2];p->ct3=actor->counters[3];
    memcpy(&p->mode0,actor->mode,4);
    p->mtn_no=actor->motion_number;p->frm_no=actor->frame;
    p->mtn_add=actor->motion_add;p->mtn_md=actor->motion_mode;
    p->mtn_tp=(unsigned char *)actor->motion_type;
    p->mtn_attr=actor->motion_attributes;p->frm_mode=actor->frame_mode;
    p->hokan_rate=actor->interpolation_rate;p->hokan_count=actor->interpolation_count;
    free(stage);
}

static int egg_model_tree(RecvxActorGraphRoomOwner *owner,BH_PWORK *actor,int index)
{
    const RecvxPlayerModel *native=&owner->player_texture_resource->models[6u+(unsigned)index];
    const unsigned count=actor->mlwP->obj_num;
    RecvxRoomObjectPose pose[64];RecvxRoomTreeWorkBorrow work[64];
    for(unsigned n=0;n<count;++n) {
        pose[n]=native->pose[n];
        memcpy(pose[n].position,actor->mlwP->objP[n].pos,12);
        memcpy(pose[n].angles,actor->mlwP->objP[n].ang,12);
        work[n].flags=&actor->mlwP->owP[n].flg;work[n].matrix=actor->mlwP->owP[n].mtx;
        native->pose[n]=pose[n];
    }
    const int result=recvx_room_calc_tree_borrowed(pose,count,work,actor->mtx[0],NULL,0);
    for(unsigned n=0;n<count;++n) {
        native->work[n].flags=actor->mlwP->owP[n].flg;
        memcpy(native->work[n].matrix,actor->mlwP->owP[n].mtx,64);
    }
    return result?RECVX_ACTOR_SOURCE_REQUIRED:RECVX_ACTOR_SOURCE_OK;
}

static int source_model_service(void *context, BH_PWORK *actor)
{
    RecvxActorGraphRoomOwner *owner = (RecvxActorGraphRoomOwner *)context;
    ML_WORK *model;
    unsigned slot, ordinal, first, count;
    RecvxRoomObjectPose *pose = NULL;
    RecvxRoomTreeWorkBorrow borrowed[256];
    char error[160] = {0};
    if(owner && actor && actor->id==27u && owner->source.service_context==owner) {
        const int egg=egg_model_ordinal(owner,actor->mlwP);
        if(egg<0 || actor->mlwP->obj_num>5u)return RECVX_ACTOR_SOURCE_REQUIRED;
        return egg_model_tree(owner,actor,egg);
    }
    if (owner && actor==&owner->source.player && owner->source.service_context==owner) {
        if(!owner->player_bound || actor->mlwP!=&actor->mdl[0] ||
            actor->mlwP->objP!=owner->player_nodes ||
            actor->mlwP->owP!=owner->player_model_work ||
            actor->mlwP->obj_num!=owner->player_node_count ||
            !owner->player_node_count || owner->player_node_count>256u)
            return RECVX_ACTOR_SOURCE_REQUIRED;
        if(!owner->player_event_model_pose)return RECVX_ACTOR_SOURCE_REQUIRED;
        RecvxRoomObjectPose player_pose[256];
        for(unsigned i=0;i<owner->player_node_count;++i) {
            const NJS_CNK_OBJECT *node=&owner->player_nodes[i];
            player_pose[i]=owner->player_event_model_pose[i];
            memcpy(player_pose[i].position,node->pos,12);
            memcpy(player_pose[i].angles,node->ang,12);
            borrowed[i].flags=&owner->player_model_work[i].flg;
            borrowed[i].matrix=owner->player_model_work[i].mtx;
        }
        return recvx_room_calc_tree_borrowed(player_pose,owner->player_node_count,borrowed,
            actor->mtx[0],error,sizeof(error))?RECVX_ACTOR_SOURCE_REQUIRED:RECVX_ACTOR_SOURCE_OK;
    }
    if (!owner || owner->source.service_context != owner ||
        !actor || !(model = actor->mlwP) ||
        source_model_stage(owner, model, &slot, &ordinal, &first, &count) != RECVX_ROOM_OK)
        return RECVX_ACTOR_SOURCE_REQUIRED;
    if (!count) return recvx_room_calc_tree_empty(&owner->model_blocks[slot][ordinal],
        actor->mtx[0], error, sizeof(error)) ? RECVX_ACTOR_SOURCE_REQUIRED : RECVX_ACTOR_SOURCE_OK;
    if (!owner->model_poses[slot][ordinal] || count > 256u)
        return RECVX_ACTOR_SOURCE_REQUIRED;
    /* bhCalcModel has no active-bit gate; admission belongs to each caller. */
    pose = (RecvxRoomObjectPose *)malloc(count * sizeof(*pose));
    if (!pose) return RECVX_ACTOR_SOURCE_REQUIRED;
    for (unsigned i = 0; i < count; ++i) {
        pose[i] = owner->model_poses[slot][ordinal][first + i];
        /* bhSetMotion writes the source NJS object locals.  The room pose is
         * only a host projection, so sample those locals before CalcTree;
         * otherwise the source advances while the renderer keeps its bind
         * pose and every actor appears in A-POSE. */
        pose[i].position[0] = model->objP[i].pos[0];
        pose[i].position[1] = model->objP[i].pos[1];
        pose[i].position[2] = model->objP[i].pos[2];
        pose[i].angles[0] = model->objP[i].ang[0];
        pose[i].angles[1] = model->objP[i].ang[1];
        pose[i].angles[2] = model->objP[i].ang[2];
        if (pose[i].child != UINT32_MAX) {
            if (pose[i].child < first || pose[i].child >= first + count)
                pose[i].child = UINT32_MAX;
            else pose[i].child -= first;
        }
        if (pose[i].sibling != UINT32_MAX) {
            if (pose[i].sibling < first || pose[i].sibling >= first + count)
                pose[i].sibling = UINT32_MAX;
            else pose[i].sibling -= first;
        }
        borrowed[i].flags = &model->owP[i].flg;
        borrowed[i].matrix = model->owP[i].mtx;
    }
    /* The source motion service owns the authoritative local node pose for
     * this frame.  project_frame() publishes owner->model_pose into the room
     * model after the source frame returns, so keep the sampled locals there
     * as well as the calculated matrices.  Without this write-through the
     * renderer receives the old bind-pose locals even though the source actor
     * has already advanced its motion, producing an A-POSE actor.  Preserve
     * the owner graph links; only motion-owned position/angle fields are
     * copied before tree consumption: motion already owns these source
     * locals, including when a later matrix read/write refuses. */
    for (unsigned i = 0; i < count; ++i) {
        owner->model_poses[slot][ordinal][first + i].position[0] = pose[i].position[0];
        owner->model_poses[slot][ordinal][first + i].position[1] = pose[i].position[1];
        owner->model_poses[slot][ordinal][first + i].position[2] = pose[i].position[2];
        owner->model_poses[slot][ordinal][first + i].angles[0] = pose[i].angles[0];
        owner->model_poses[slot][ordinal][first + i].angles[1] = pose[i].angles[1];
        owner->model_poses[slot][ordinal][first + i].angles[2] = pose[i].angles[2];
    }
    /* The complete original loop writes the admitted source matrices directly.
     * A rejected suffix cannot erase the root or earlier O_WORK prefix. */
    const int result = recvx_room_calc_tree_borrowed(pose, count, borrowed,
        actor->mtx[0], error, sizeof(error));
    free(pose);
    return result ? RECVX_ACTOR_SOURCE_REQUIRED : RECVX_ACTOR_SOURCE_OK;
}

static int staged_link_service(void *context, BH_PWORK *actor)
{
    RecvxActorGraphRoomOwner *owner = (RecvxActorGraphRoomOwner *)context;
    if (!owner || owner->source.service_context != owner || !actor)
        return RECVX_ACTOR_SOURCE_INVALID;
    return recvx_actor_source_link_models(&owner->source, actor);
}

static int staged_mask_service(void *context, BH_PWORK *actor)
{
    RecvxActorGraphRoomOwner *owner = (RecvxActorGraphRoomOwner *)context;
    if (!owner || owner->source.service_context != owner || !owner->room_binding || !actor)
        return RECVX_ACTOR_SOURCE_REQUIRED;
    const uintptr_t base = (uintptr_t)owner->source.actors;
    const uintptr_t address = (uintptr_t)actor;
    if (address < base || (address - base) % sizeof(*actor) != 0)
        return RECVX_ACTOR_SOURCE_INVALID;
    const unsigned slot = (unsigned)((address - base) / sizeof(*actor));
    if (slot >= owner->source.system.ewk_n)
        return RECVX_ACTOR_SOURCE_REQUIRED;
    for (unsigned record = 0; record < owner->room_binding->enemy_count; ++record) {
        if (owner->room_binding->enemy_pool_slot[record] != slot) continue;
        RecvxRoomEnemyContainer *container = &owner->room_binding->enemy_models[record];
        if (actor->id <= 90u || !container->model_count ||
            actor->mdl_no >= container->model_count)
            return RECVX_ACTOR_SOURCE_REQUIRED;
        RecvxRoomEnemyModel *model = &container->models[actor->mdl_no];
        if (!container->mask_count) {
            char error[160] = {0};
            const int result = recvx_room_control_mask(&container->models[0], &actor->flg2,
                owner->mask_game_flags, owner->mask_last_loop, error, sizeof(error));
            if (result) {
                fprintf(stderr, "Native boundary failure: boundary=actor.mask.source-control caller=bhControlMask generation=%llu record=%u pool=%u id=%u mask=absent reason=%s partial_writes=retained\n",
                    (unsigned long long)owner->room_generation, record, slot, (unsigned)actor->id, error);
                return result == 1 ? RECVX_ACTOR_SOURCE_REQUIRED : RECVX_ACTOR_SOURCE_INVALID;
            }
            return RECVX_ACTOR_SOURCE_OK;
        }
        if (!model->face_hierarchy || !model->mask_control || !actor->mlwP ||
            actor->mlwP->objP != owner->nodes[slot] ||
            actor->mlwP->owP != owner->model_work[slot] ||
            actor->mlwP->obj_num != model->face_hierarchy->count ||
            actor->mlwP->obj_num != owner->node_counts[slot] ||
            actor->mlwP->obj_num < 15u)
            return RECVX_ACTOR_SOURCE_REQUIRED;
        char error[160] = {0};
        const int result = recvx_room_control_mask_display(model, &actor->flg2,
            owner->mask_game_flags, owner->mask_last_loop, &container->displayed_face,
            error, sizeof(error));
        if (result) {
            fprintf(stderr, "Native boundary failure: boundary=actor.mask.source-control caller=bhControlMask generation=%llu record=%u pool=%u id=%u mode=%u frame=%d flags=0x%x flags2=0x%x last_loop=%u reason=%s partial_writes=retained\n",
                (unsigned long long)owner->room_generation, record, slot, (unsigned)actor->id,
                model->mask_control->mode, model->mask_control->frame, model->mask_control->flags,
                actor->flg2, (unsigned)owner->mask_last_loop, error);
            return result == 1 ? /* MASK seam: 1 required, 2 malformed. */
                RECVX_ACTOR_SOURCE_REQUIRED : RECVX_ACTOR_SOURCE_INVALID;
        }
        /* bhControlMask precedes motion. Only its reserved facial nodes are
         * copied here; body channels remain owned by the source sampler. */
        const RecvxRoomFaceHierarchy *face = model->face_hierarchy;
        for (unsigned node = 6; node <= 14; ++node) {
            memcpy(actor->mlwP->objP[node].pos, RECVX_ROOM_FACE_POSE(face)[node].position, 12);
            memcpy(actor->mlwP->objP[node].ang, RECVX_ROOM_FACE_POSE(face)[node].angles, 12);
        }
        return RECVX_ACTOR_SOURCE_OK;
    }
    return RECVX_ACTOR_SOURCE_REQUIRED;
}

/* ETTY is a by-value scalar projection; no disk/source pointer alias.
 * Complete original setters initialize the actual source work only. Model
 * descriptors and accepted live room scalar prefixes are rebound afterwards. */
static void source_placement_init(O_WRK *work,const RecvxRoomEntityView *entity,
    unsigned index,int item)
{
    ETTY_WORK entry={0};
    entry.flg=entity->flags;entry.id=entity->id;entry.type=entity->type;
    entry.flr_no=entity->floor;entry.mdlver=entity->model_version;
    entry.wrk_no=entity->work_number;
    memcpy(&entry.prm1,&entity->parameter1,sizeof(entry.prm1));
    entry.px=entity->x;entry.py=entity->y;entry.pz=entity->z;
    entry.ax=entity->ax;entry.ay=entity->ay;entry.az=entity->az;entry.aspd=entity->speed;
    memcpy(entry.hide,entity->hide,sizeof(entry.hide));
    if(item)recvx_raw_bhSetItem(&entry,(int)index,NULL,work);
    else recvx_raw_bhSetObject(&entry,(int)index,NULL,work);
}

int recvx_room_actor_graph_attach(RecvxRoomRuntimeView *room,
    RecvxActorGraphRoomOwner *owner, uint64_t room_generation,
    char *error, size_t error_size)
{
    return recvx_room_actor_graph_attach_mode(room, owner, 0u, 0u, room_generation, error, error_size);
}

int recvx_room_actor_graph_attach_mode(RecvxRoomRuntimeView *room,
    RecvxActorGraphRoomOwner *owner, unsigned game_mode, unsigned hard_story,
    uint64_t room_generation, char *error, size_t error_size)
{
    if (game_mode > 3u || (hard_story && game_mode)) return RECVX_ROOM_BAD_ARGUMENT;
    RecvxActorSourceRef refs[RECVX_ROOM_RUNTIME_MAX_ENEMIES] = {0};
    NJS_CNK_OBJECT *nodes[RECVX_ROOM_RUNTIME_MAX_ENEMIES] = {0};
    uint32_t node_counts[RECVX_ROOM_RUNTIME_MAX_ENEMIES] = {0};
    unsigned active = 0;
    unsigned char texture_registered[RECVX_ROOM_RUNTIME_MAX_TEXTURES] = {0};
    if (error && error_size) *error = 0;
    if (!room || !owner || !room_generation || owner->attached ||
        owner->room_binding || owner->source.effect_pool || owner->source.entered ||
        recvx_actor_source_active || room->actor_graph_owner || room->enemy_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        room->enemy_pool_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES)
        return fail(error, error_size, "actor graph room attach owner/generation invalid");
    if (owner->startup_attach_attempted)
        return require_owner(error, error_size, "actor startup attach: retained prefix refuses replay");
    /* A FinishRoom reservation must survive attachment on the exact prepared
     * source owner. Independent graphs may omit it until player consumption. */
    if (owner->player_pouch_generation &&
        (owner->player_pouch_generation != room_generation || !owner->source_initialized ||
         !owner->source.player_pouch_owner ||
         owner->source.player.exp2 != (unsigned char *)owner->source.player_pouch_owner))
        return require_owner(error, error_size, "player.pouch.attach: prepared owner generation changed");
    if (owner->room_entry_egg_count > 3u ||
        (owner->room_entry_egg_count && !owner->room_entry_egg_generation) ||
        (owner->room_entry_egg_generation && owner->room_entry_egg_generation != room_generation))
        return require_owner(error,error_size,"moth.egg.entry-generation");
    if (owner->request_init_attempted && !owner->request_init_initialized)
        return require_owner(error, error_size, "room.init: failed prefix requires checked retirement");
    /* Startup may already have run bhInitEnemy on this exact source pool.
     * Do not replace it with a second allocation or repeat its initialization. */
    if (owner->player_startup_attempted && !owner->player_startup_initialized)
        return require_owner(error, error_size, "player.startup: failed prefix requires session retirement");
    if (owner->effect_startup_attempted && !owner->effect_startup_initialized)
        return require_owner(error, error_size, "effect.startup: failed prefix requires session retirement");
    if (!owner->source_initialized && !owner->player_startup_initialized &&
        !owner->effect_startup_attempted && !owner->enemy_startup_attempted)
        memset(owner, 0, sizeof(*owner));
    if (recvx_room_actor_graph_prepare_enemy(owner))
        return fail(error, error_size, "actor graph source state clear failed");
    if (owner->effect_startup_attempted) owner->startup_attach_attempted = 1;
    /* The source host normally owns its own generation counter.  Once attached
     * to a room, the room owner is the authority, so all source references are
     * stamped with the published room generation. */
    owner->source.room_generation = room_generation;
    /* bhInitRoomChangeSystem starts the temperature panel at 100. */
    owner->source.system.ond_tnm=0;
    owner->source.system.ond_ud=0;
    owner->source.system.ond_cx=0;
    owner->source.system.ond_n[0]=1;
    owner->source.system.ond_n[1]=owner->source.system.ond_n[2]=0;
    /* SYS lists start empty; a frozen first Game may legally retain them. */
    room->object_draw_list_generation=room_generation;
    memset(room->object_draw_list_count,0,sizeof(room->object_draw_list_count));
    RecvxRoomMotionBridge *motion_bridge = create_motion_bridge(room->motion.room_bank);
    if (!motion_bridge)
        return fail(error, error_size, "actor graph source motion bridge allocation failed");
    owner->source_motion_bridge = motion_bridge;
    owner->source_room_motion = motion_bridge->bank;
    owner->source.system.rmthp = owner->source_room_motion;
    owner->source.room_motion_count = room->motion.room_bank ? room->motion.room_bank->slot_count : 0u;
    owner->source.room.ene_n = (int)room->enemy_count;
    owner->source.room.obj_n = (int)room->object_count;
    if(room->object_count>128u) goto fail_stage;
    for(unsigned i=0;i<room->object_count;++i) {
        const RecvxRoomEntityState *state=&room->object_state[i];
        O_WRK *object=&owner->source.objects[i];
        if(i>=4u)source_placement_init(object,&room->objects[i],i,0);
        object->flg=state->flags;object->stflg=state->status_flags;object->mdflg=state->model_flags;
        if(i<4u) { /* Reserved room shadows remain outside session initializers. */
            object->id=room->objects[i].id;object->type=(unsigned char)room->objects[i].type;
            object->param=(unsigned char)(room->objects[i].type>>8);
            object->flr_no=room->objects[i].floor;object->idx_ct=(int)i;
        }
        memcpy(&object->aspd,&state->aspect_speed,sizeof(object->aspd));
        object->px=state->position[0];object->py=state->position[1];object->pz=state->position[2];
        object->ax=state->angles[0];object->ay=state->angles[1];object->az=state->angles[2];
        owner->wire_projection[i]=*state;
        memset(&owner->object_models[i], 0, sizeof(owner->object_models[i]));
        owner->object_models[i].obj_num = room->objects[i].model_object_count;
        owner->object_models[i].owP = (O_WORK *)room->objects[i].object_work;
        object->mlwP = &owner->object_models[i];
        object->mtx = (float (*)[16])object->mtxbuf;
    }
    owner->source.room.itm_n = (int)room->item_count;
    owner->item_scalars_bound=0;
    /* Accepted source item scalars, backup inputs, pv and inline root share
     * the existing room-lifetime owner. Model/material pointers stay typed. */
    if(room->item_count<=128u) {
        for(unsigned i=0;i<room->item_count;++i) {
            const RecvxRoomEntityState *state=&room->item_state[i];
            O_WRK *item=&owner->source.items[i];
            source_placement_init(item,&room->items[i],i,1);
            item->flg=state->flags;item->stflg=state->status_flags;
            item->mdflg=(state->model_flags&~0x80u)|(state->item_highlight_flags&0x80u);
            item->aspd=(int32_t)state->aspect_speed;
            item->ct0=state->item_light_counters[0];item->ct1=state->item_light_counters[1];
            item->ct2=state->item_light_counters[2];item->ayp=state->item_light_angle;
            memcpy(&item->px,state->position,12);
            item->ax=state->angles[0];item->ay=state->angles[1];item->az=state->angles[2];
            memcpy(&item->lox,state->link_offset,12);item->lkono=(int32_t)state->link_node;
            memcpy(item->mtxbuf,state->matrix,64);
            const int32_t alpha_range[2]={(int32_t)state->alpha_first,(int32_t)state->alpha_count};
            const float alpha_values[2]={state->alpha_target,state->alpha_frames};
            memcpy(&item->pv[0],alpha_range,sizeof(alpha_range));
            memcpy(&item->pv[1],alpha_values,sizeof(alpha_values));
            owner->item_wire_projection[i]=*state;
        }
        owner->item_scalars_bound=1;
    }
    owner->source.room.h = room->state.height;
    owner->fallback_random = 1u;
    owner->source.random_state = &owner->fallback_random;
    owner->source.system.gm_mode = game_mode;
    owner->source.system.hard_story = hard_story;
    memcpy(owner->source.room.grand, room->state.grand, sizeof(owner->source.room.grand));
    owner->collision_snapshot = room->collision;
    owner->room_binding = room;
    if (!import_source_collision(owner, &room->collision) ||
        (room->resource && !import_source_routes(owner, room->resource))) {
        if (error && error_size) snprintf(error, error_size,
            "actor graph source collision import failed");
        goto fail_stage;
    }
    owner->source.collision = &owner->collision_snapshot;
    for (unsigned i = 0; i < room->enemy_count; ++i) {
        const RecvxRoomEntityView *entity = &room->enemies[i];
        if (!(entity->flags & 1u)) continue;
        const unsigned slot = room->enemy_pool_slot[i];
        if (slot >= room->enemy_pool_count || slot != active)
            goto invalid_mapping;
        if (!room->enemy_models[i].model_count)
            goto required_model;
        if (room->enemy_models[i].model_count > RECVX_ROOM_ENEMY_MAX_MODELS)
            goto required_model;
        uint32_t model_flags[RECVX_ROOM_ENEMY_MAX_MODELS] = {0};
        for (unsigned ordinal = 0; ordinal < room->enemy_models[i].model_count; ++ordinal) {
            const RecvxRoomEnemyModel *room_model =
                &room->enemy_models[i].models[ordinal];
            NJS_CNK_OBJECT **model_nodes = &owner->model_nodes[slot][ordinal];
            uint32_t *model_count = &owner->model_node_counts[slot][ordinal];
            const RecvxRoomResourceView *resource = room->resource;
            RecvxMldBlockView *block = &owner->model_blocks[slot][ordinal];
            RecvxMldBlockView texture_block = {0};
            uint32_t texture_stream = UINT32_MAX;
            if (!resource || !resource->data || room_model->offset > resource->size ||
                room_model->size > resource->size - room_model->offset ||
                recvx_effect_parse_mld(resource->data + room_model->offset, room_model->size, block) ||
                block->object_count != room_model->object_count ||
                recvx_room_enemy_texture_owner(room, i, ordinal, &texture_stream,
                    &texture_block, error, error_size)) goto required_model;
            if (texture_stream != UINT32_MAX &&
                (texture_stream >= RECVX_ROOM_RUNTIME_MAX_TEXTURES ||
                 !model_texture_identity(&texture_block, &owner->model_textures[slot][ordinal])))
                goto required_model;
            model_flags[ordinal] = block->object_offset == UINT32_MAX ? 0u : block->status;
            model_flags[ordinal] &= ~0x200u;
            if (block->texture_offset != UINT32_MAX) {
                if (texture_stream == UINT32_MAX) goto required_model;
                if (!texture_registered[texture_stream]) model_flags[ordinal] |= 0x200u;
                texture_registered[texture_stream] = 1;
            }
            if (!block->object_count) {
                if (block->object_offset != UINT32_MAX || room_model->skin_size || room_model->skin ||
                    room_model->object_work || room_model->pose || room_model->mask_control ||
                    room_model->face_hierarchy) goto required_model;
                continue; /* Descriptor/texP bind below; no calloc(0), fake node or work. */
            }
            if (copy_nodes(room_model, model_nodes, model_count,
                           error, error_size)) goto fail_stage;
            if ((entity->id==4u || entity->id==9u) &&
                !import_cerberus_materials(owner,room,slot,ordinal,i)) {
                if(error && error_size) snprintf(error,error_size,"enemy mutable material owner required");
                goto fail_stage;
            }
            if (entity->id != 4u &&
                !import_model_streams(owner, room, slot, ordinal, i, error, error_size)) {
                if (error && error_size && !*error)
                    snprintf(error, error_size, "boundary=actor.model.streams record=%u slot=%u id=%u model=%u owner required",
                        i, slot, (unsigned)entity->id, ordinal);
                goto fail_stage;
            }
            RecvxRoomObjectWork *staged_work = (RecvxRoomObjectWork *)calloc(
                *model_count, sizeof(*staged_work));
            RecvxRoomObjectPose *staged_pose = (RecvxRoomObjectPose *)calloc(
                *model_count, sizeof(*staged_pose));
            if (!staged_work || !staged_pose) {
                free(staged_work); free(staged_pose);
                goto fail_stage;
            }
            const RecvxRoomFaceHierarchy *face = room_model->mask_control && room_model->mask_control->initialized ?
                room_model->face_hierarchy : NULL;
            memcpy(staged_pose, face ? RECVX_ROOM_FACE_POSE(face) : room_model->pose,
                   *model_count * sizeof(*staged_pose));
            for (uint32_t node = 0; node < *model_count; ++node) {
                const RecvxRoomObjectWork *work = face ? RECVX_ROOM_FACE_WORK(face) : room_model->object_work;
                staged_work[node].flags = work[node].flags;
                memcpy(staged_work[node].matrix, work[node].matrix,
                       sizeof(staged_work[node].matrix));
            }
            owner->model_works[slot][ordinal] = (O_WORK *)staged_work;
            owner->model_poses[slot][ordinal] = staged_pose;
        }
        nodes[slot] = owner->model_nodes[slot][0];
        node_counts[slot] = owner->model_node_counts[slot][0];
        owner->model_work[slot] = owner->model_works[slot][0];
        owner->model_pose[slot] = owner->model_poses[slot][0];
        ETTY_WORK entry = {0};
        entry.flg = entity->flags;
        entry.id = entity->id;
        entry.type = entity->type;
        entry.flr_no = entity->floor;
        entry.mdlver = entity->model_version;
        entry.px = entity->x; entry.py = entity->y; entry.pz = entity->z;
        entry.ax = entity->ax; entry.az = entity->az; entry.ay = entity->ay;
        if (recvx_actor_source_allocate(&owner->source, &entry, &refs[slot]))
            goto required_source;
        BH_PWORK *actor = recvx_actor_source_resolve(&owner->source, refs[slot]);
        if (!actor) goto required_source;
        /* bhSetEnemy reintroduces the face bit; import the actual FinishRoom
         * absent-MASK result before any source draw/control can consume it. */
        if (entity->id > 90u && !room->enemy_models[i].mask_count)
            actor->mdflg = (actor->mdflg & ~0x100u) | (room->enemy_state[slot].model_flags & 0x100u);
        /* bhInitMask's accepted tail belongs to the actual source actor.
         * Native room preparation precedes allocation of this BH_PWORK. */
        if (entity->id > 90u && room->enemy_models[i].mask_count) {
            const RecvxRoomMaskControl *mask = room->enemy_models[i].models[0].mask_control;
            if (!mask || !mask->initialized) goto required_model;
            source_bhInitMaskActorTail(actor);
        }
        actor->mdl_n = room->enemy_models[i].model_count;
        owner->model_slot_generation[slot] = refs[slot].slot_generation;
        for (unsigned ordinal = 0; ordinal < (unsigned)actor->mdl_n; ++ordinal) {
            const RecvxMldBlockView *block = &owner->model_blocks[slot][ordinal];
            NJS_TEXLIST *original_texture;
            if (!model_texture_identity(block, &original_texture)) goto required_model;
            bind_source_model(actor, ordinal, owner->model_nodes[slot][ordinal],
                owner->model_works[slot][ordinal], owner->model_node_counts[slot][ordinal]);
            ML_WORK *model = &actor->mdl[ordinal];
            model->datP = (void *)block->data;
            model->flg = model_flags[ordinal];
            actor->txp[ordinal] = original_texture; /* Source writes txp before aliasing texP. */
            model->texP = owner->model_textures[slot][ordinal];
        }
        actor->mlwP = actor->mdl;
        const RecvxRoomMotionBank *native_bank = room->motion.enemy_banks[i];
        /* Explicit per-record streams retain their identity even when a later
         * stream replaces the same enemy ID cache. */
        if (!native_bank) native_bank = room->motion.room_bank;
        owner->enemy_motion_banks[slot] = native_bank;
        if (native_bank == room->motion.room_bank) {
            owner->enemy_motions[slot] = owner->source_room_motion;
        } else {
            for (unsigned prior = 0; prior < slot; ++prior)
                if (owner->enemy_motion_banks[prior] == native_bank)
                    owner->enemy_motions[slot] = owner->enemy_motions[prior];
            if (!owner->enemy_motions[slot]) {
                RecvxRoomMotionBridge *bridge = create_motion_bridge(native_bank);
                if (!bridge) goto required_source;
                owner->enemy_motion_bridges[slot] = bridge;
                owner->enemy_motions[slot] = bridge->bank;
            }
        }
        actor->mnwP = owner->enemy_motions[slot];
        actor->mnwPb = actor->mnwP;
        actor->mbp[0] = nodes[slot];
        actor->mtx = (float (*)[16])actor->mtxbuf;
        /* FinishRoom already calculated this root before source allocation.
         * Controllers retaining flg1000 (including ID3) consume that result.
         * Import it once alongside the prepared O_WORK; source owns it next. */
        memcpy(actor->mtx[0], room->enemy_state[slot].matrix, sizeof(NJS_MATRIX));
        owner->source.motion_count[slot] = RECVX_ROOM_MOTION_SLOTS;
        owner->source.system.emtp[actor->id] = actor->mnwP;
        ++active;
    }
    if (active != room->enemy_pool_count) goto invalid_mapping;
    owner->source.system.ewk_n = active;
    owner->source.service_context = owner;
    owner->source.route_arena_read = source_route_arena_read;
    owner->source.motion_span = staged_motion_span;
    owner->source.model = source_model_service;
    owner->source.model_joint = source_model_joint;
    owner->source.object_parent = source_object_parent;
    owner->source.clpn_parent_is_player=source_clpn_parent_is_player;
    owner->source.clpn_parent=source_clpn_parent;owner->source.clpn_angle=source_clpn_angle;
    owner->source.clpn_player_joint=source_clpn_player_joint;
    owner->source.clpn_player_angle=source_clpn_player_angle;
    owner->source.object_action = source_object_action;
    owner->source.object_change_alpha = source_object_change_alpha;
    owner->source.object_offset_uv = source_object_offset_uv;
    owner->source.object_water_model = source_object_water_model;
    owner->source.object_water_publish = source_object_water_publish;
    owner->source.object_water_uv = source_object_water_uv;
    owner->source.object_path_position = source_object_path_position;
    owner->source.object_path_next_angle = source_object_path_next_angle;
    owner->source.model_object = source_model_object;
    owner->source.model_flags_publish = source_model_flags_publish;
    owner->source.model_offset_uv = source_model_offset_uv;
    owner->source.core53_material = source_core53_material;
    owner->source.head_target_count=source_head_target_count;
    owner->source.head_target_position=source_head_target_position;
    owner->source.motion_tail_model = source_motion_tail_model;
    owner->source.model_matrix = source_model_matrix;
    owner->source.effect_allocate = staged_fire_allocate;
    owner->source.links = staged_link_service;
    owner->source.mask = staged_mask_service;
    owner->source.original_model = 1;
    /* RM_0080 and the analogous rooms use the original ID0 barrel controller.
     * Register the generated source family at its common dispatch owner;
     * bhEne00 retains required semantics for any downstream explosion service
     * that is not yet attached. */
    owner->source.source_controllers[0] = bhEne00;
    owner->source.source_controllers[1] = bhEne01;
    owner->source.source_controllers[2] = bhEne02;
    owner->source.source_controllers[3] = bhEne03;
    owner->source.source_controllers[23] = bhEne23;
    owner->source.source_controllers[24] = bhEne24;
    owner->source.source_controllers[25] = bhEne25;
    owner->source.source_controllers[4] = bhEne04;
    owner->source.source_controllers[5] = bhEne05;
    owner->source.source_controllers[6] = bhEne06;
    owner->source.source_controllers[27] = bhEne27;
    owner->source.source_controllers[7] = bhEne07;
    owner->source.source_controllers[8] = bhEne08;
    owner->source.source_controllers[15] = bhEne15;
    owner->source.source_controllers[53] = bhEne53;
    owner->source.source_controllers[54] = bhEne54;
    owner->source.source_controllers[55] = bhEne55;
    owner->source.source_controllers[56] = bhEne56;
    owner->source.source_controllers[9] = bhEne09;
    owner->source.source_controllers[10] = bhEne10;
    owner->source.source_controllers[11] = bhEne11;
    owner->source.source_controllers[14] = bhEne14;
    owner->source.source_controllers[30] = bhEne30;
    owner->source.source_controllers[13] = bhEne13;
    owner->source.source_controllers[18] = bhEne18;
    owner->source.source_controllers[12] = bhEne12;
    owner->source.source_controllers[17] = bhEne17;
    owner->source.source_controllers[20] = bhEne20;
    owner->source.source_controllers[71] = bhEne71;
    owner->source.source_controllers[21] = bhEne21;
    owner->source.source_controllers[22] = bhEne22;
    owner->source.source_controllers[26] = bhEne26;
    owner->source.source_controllers[29] = bhEne29;
    owner->source.source_controllers[16] = bhEne16;
    owner->source.source_controllers[19] = bhEne19;
    for (unsigned id = 40; id <= 99; ++id)
        if (id <= 52 || (id >= 57 && id <= 70) || id >= 72)
            owner->source.source_controllers[id] = bhSubpl;
    for (unsigned i = 0; i < active; ++i) owner->source.system.en_obj[i] = &owner->source.actors[i];
    if (owner->source.system.ewk_n && !owner->source.system.en_obj[0]) goto required_source;
    /* The authored pool is dense here. bhCheckMothEgg ignores a full pool,
     * so the remaining requests have no slot once all 128 are occupied. */
    for (unsigned i = 0; i < owner->room_entry_egg_count && owner->source.system.ewk_n < 128u; ++i) {
        RecvxActorSourceRef ref;
        const ETTY_WORK *egg = &owner->room_entry_eggs[i];
        if (recvx_actor_source_allocate(&owner->source,egg,&ref)) {
            require_owner(error,error_size,"moth.egg.entry-allocation");
            goto required_source;
        }
        fprintf(stderr,"Native moth egg entry: generation=%llu slot=%u slot_generation=%llu type=%u caller=bhCheckMothEgg\n",
            (unsigned long long)ref.room_generation,ref.slot,(unsigned long long)ref.slot_generation,
            (unsigned)egg->type);
    }
    owner->room_entry_egg_count = 0; /* The source actor slots own these eggs now. */
    owner->room_generation = room_generation;
    owner->attached = 1;
    memcpy(owner->refs, refs, sizeof(refs));
    memcpy(owner->nodes, nodes, sizeof(nodes));
    memcpy(owner->node_counts, node_counts, sizeof(node_counts));
    room->actor_graph_owner = owner;
    room->actor_graph_generation = room_generation;
    for (unsigned i = 0; i < room->enemy_count; ++i) {
        const unsigned slot = room->enemy_pool_slot[i];
        if (slot >= active) continue;
        room->actor_source_identity[i] = (RecvxRoomActorSourceIdentity){
            room_generation, refs[slot].slot_generation, refs[slot].slot};
        room->actor_source_valid[i] = 1;
    }
    return RECVX_ROOM_OK;

invalid_mapping:
    if (error && error_size) snprintf(error, error_size, "actor graph room pool mapping is not source ordered");
    goto fail_stage;
required_model:
    if (error && error_size) snprintf(error, error_size, "actor graph enemy model owner is required");
    goto fail_stage;
required_source:
    if (error && error_size && !*error) snprintf(error, error_size, "actor graph source allocation is required");
fail_stage:
    if (owner->effect_startup_attempted) {
        /* Production source writes and owned backing survive failure. The
         * candidate view is disposable; only checked cold destroy retires work. */
        owner->room_binding = NULL;
        return RECVX_ROOM_REQUIRED;
    }
    release_source_collision(owner);
    release_nodes(owner);
    release_motion_bridge((RecvxRoomMotionBridge *)owner->source_motion_bridge);
    owner->source_room_motion = NULL;
    owner->source_motion_bridge = NULL;
    owner->room_binding = NULL;
    memset(&owner->source, 0, sizeof(owner->source));
    owner->item_scalars_bound=0;
    memset(owner->item_wire_projection,0,sizeof(owner->item_wire_projection));
    owner->player_startup_attempted = owner->player_startup_initialized = 0;
    owner->player_position_retained = 0;
    owner->effect_startup_attempted = owner->effect_startup_initialized = 0;
    owner->enemy_startup_attempted = 0;
    owner->startup_attach_attempted = 0;
    owner->player_pouch_generation = 0;
    owner->source_initialized = 0;
    owner->request_init_attempted = owner->request_init_initialized = owner->request_init_running = 0;
    return RECVX_ROOM_REQUIRED;
}

int recvx_room_actor_graph_detach(RecvxRoomRuntimeView *room,
    RecvxActorGraphRoomOwner *owner)
{
    if (!room || !owner || room->actor_graph_owner != owner || !owner->attached)
        return RECVX_ROOM_BAD_ARGUMENT;
    if(release_source_effects(owner))return RECVX_ROOM_REQUIRED;
    release_nodes(owner);
    release_source_collision(owner);
    release_motion_bridge((RecvxRoomMotionBridge *)owner->source_motion_bridge);
    owner->source_room_motion = NULL;
    owner->source_motion_bridge = NULL;
    memset(&owner->source, 0, sizeof(owner->source));
    owner->item_scalars_bound=0;
    memset(owner->item_wire_projection,0,sizeof(owner->item_wire_projection));
    owner->player_startup_attempted = owner->player_startup_initialized = 0;
    owner->player_position_retained = 0;
    owner->effect_startup_attempted = owner->effect_startup_initialized = 0;
    owner->enemy_startup_attempted = 0;
    owner->startup_attach_attempted = 0;
    owner->player_pouch_generation = 0;
    owner->room_entry_egg_generation = 0;
    owner->room_entry_egg_count = 0;
    owner->room_generation = 0;
    owner->attached = 0;
    owner->source_initialized = 0;
    owner->request_init_attempted = owner->request_init_initialized = owner->request_init_running = 0;
    owner->room_binding = NULL;
    owner->effect_damage_failed = 0;
    owner->motion_init_failed = 0;
    memset(owner->refs, 0, sizeof(owner->refs));
    memset(owner->node_counts, 0, sizeof(owner->node_counts));
    room->actor_graph_owner = NULL;
    room->actor_graph_generation = 0;
    memset(room->actor_source_valid, 0, sizeof(room->actor_source_valid));
    memset(room->actor_source_identity, 0, sizeof(room->actor_source_identity));
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_publish(RecvxRoomRuntimeView *room,
    RecvxRoomRuntimeView *candidate, RecvxActorGraphRoomOwner *owner,
    char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!room || !candidate || !owner || room == candidate ||
        room->actor_graph_owner || candidate->actor_graph_owner != owner ||
        !owner->attached || candidate->actor_graph_generation != owner->room_generation)
        return fail(error, error_size, "actor graph candidate publication invalid");
    room->actor_graph_owner = owner;
    room->actor_graph_generation = candidate->actor_graph_generation;
    memcpy(room->actor_source_identity, candidate->actor_source_identity,
           sizeof(room->actor_source_identity));
    memcpy(room->actor_source_valid, candidate->actor_source_valid,
           sizeof(room->actor_source_valid));
    owner->room_binding = room;
    return RECVX_ROOM_OK;
}

BH_PWORK *recvx_room_actor_graph_resolve(const RecvxRoomRuntimeView *room,
    const RecvxActorGraphRoomOwner *owner, RecvxRoomActorSourceIdentity identity)
{
    if (!room || !owner || room->actor_graph_owner != owner || !owner->attached ||
        identity.room_generation != owner->room_generation ||
        identity.room_generation != room->actor_graph_generation || identity.slot >= 128u)
        return NULL;
    RecvxActorSourceRef ref = {owner->source.room_generation, identity.slot_generation, identity.slot};
    return recvx_actor_source_resolve((RecvxActorSourceState *)&owner->source, ref);
}

int recvx_room_actor_graph_validate(const RecvxRoomRuntimeView *room,
    const RecvxActorGraphRoomOwner *owner, char *error, size_t error_size)
{
    return validate_actor_graph(room,owner,0,error,error_size);
}

static int validate_actor_graph(const RecvxRoomRuntimeView *room,
    const RecvxActorGraphRoomOwner *owner,int allow_sensya,char *error,size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!room || !owner || room->actor_graph_owner != owner || !owner->attached ||
        !owner->room_generation || room->actor_graph_generation != owner->room_generation)
        return fail(error, error_size, "actor graph room owner is detached or stale");
    if(owner->effect_damage_failed)
        return require_owner(error,error_size,"effect.damage.previous-partial-failure: retire room before retry");
    if(owner->motion_init_failed)
        return require_owner(error,error_size,"event.motion-init.previous-partial-failure: retire room before retry");
    if(owner->source.draw_model_prefix_failed)
        return require_owner(error,error_size,"enemy.draw.previous-model-prefix: retire room before retry");
    if(owner->source.nosferatu_prefix_failed)
        return require_owner(error,error_size,"nosferatu.previous-source-prefix: retire room before retry");
    if(owner->source.core53_prefix_failed)
        return require_owner(error,error_size,"core53.previous-source-prefix: retire room before retry");
    if(owner->source.zombie_worm_prefix_failed)
        return require_owner(error,error_size,"zombie.worm.previous-source-prefix: retire room before retry");
    if(owner->source.hunter_prefix_failed)
        return require_owner(error,error_size,"hunter.previous-source-prefix: retire room before retry");
    if(owner->source.moth_prefix_failed)
        return require_owner(error,error_size,"moth.previous-source-prefix: retire room before retry");
    if(owner->source.spider_prefix_failed)
        return require_owner(error,error_size,"spider.previous-source-prefix: retire room before retry");
    if(owner->source.model_flags_prefix_failed)
        return require_owner(error,error_size,"model.flags.previous-partial-failure: retire room before retry");
    if(owner->source.wall_response_pending)
        return require_owner(error,error_size,"wall.incomplete-source-prefix: retire room before retry");
    if (owner->source.system.ewk_n < room->enemy_pool_count)
        return fail(error, error_size, "actor graph/source pool count mismatch");
    for (unsigned i = 0; i < room->enemy_count; ++i) {
        if (!(room->enemies[i].flags & 1u)) continue;
        const unsigned slot = room->enemy_pool_slot[i];
        const int inactive_shadow=room->actor_source_valid[i] &&
            recvx_room_actor_graph_link_parent_valid(room,room->actor_source_identity[i],slot) &&
            owner->source.shadow_parent_generation[slot]==room->actor_source_identity[i].slot_generation;
        /* Original scans skip inactive spiders while their same room-owned
         * scalar/model allocation and unlinked acid texture can remain live. */
        const int inactive_spider=room->actor_source_valid[i] &&
            recvx_room_actor_graph_link_parent_valid(room,room->actor_source_identity[i],slot) &&
            owner->source.actors[slot].id==3u &&
            owner->source.spider[slot].owner_generation==room->actor_source_identity[i].slot_generation &&
            owner->source.actors[slot].exp0==owner->source.spider[slot].scalar.bytes;
        const int inactive_giant_spider=room->actor_source_valid[i] &&
            recvx_room_actor_graph_link_parent_valid(room,room->actor_source_identity[i],slot) &&
            owner->source.actors[slot].id==23u &&
            owner->source.giant_spiders[slot].owner_generation==room->actor_source_identity[i].slot_generation &&
            owner->source.actors[slot].exp0==owner->source.giant_spiders[slot].scalar.bytes;
        const int inactive_bat=room->actor_source_valid[i] &&
            recvx_room_actor_graph_link_parent_valid(room,room->actor_source_identity[i],slot) &&
            owner->source.actors[slot].id==7u &&
            owner->source.bat[slot].owner_generation==room->actor_source_identity[i].slot_generation &&
            owner->source.actors[slot].exp0==owner->source.bat[slot].scalar.bytes;
        int inactive_sensya=0;
        if(allow_sensya && recvx_room_actor_graph_link_parent_valid(room,room->actor_source_identity[i],slot) &&
           !(owner->source.actors[slot].flg&1u))
            for(unsigned e=0;e<512u;++e) {
                const O_WRK *effect=&owner->source.effects[e];
                const RecvxActorSourceRef ref=owner->source.effect_parent[e];
                if((effect->flg&1u) && effect->id==120u &&
                   effect->lkwkp==(const unsigned char *)&owner->source.actors[slot] &&
                   ref.room_generation==owner->room_generation && ref.slot==slot &&
                   ref.slot_generation==room->actor_source_identity[i].slot_generation) {
                    inactive_sensya=1;break;
                }
            }
        if (!room->actor_source_valid[i] || slot >= owner->source.system.ewk_n ||
            (!inactive_shadow && !inactive_spider && !inactive_giant_spider && !inactive_bat && !inactive_sensya && !recvx_room_actor_graph_resolve(room, owner, room->actor_source_identity[i])))
            return fail(error, error_size, "actor graph/source identity is stale");
    }
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_dynamic_walls(const RecvxRoomRuntimeView *room,
    RecvxRoomCollisionRecord *records, size_t capacity, size_t *count,
    char *error, size_t error_size)
{
    const RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (recvx_room_actor_graph_validate(room, owner, error, error_size))
        return RECVX_ROOM_REQUIRED;
    if (owner->source.system.mwalp != owner->source.dynamic_wall_storage)
        return fail(error, error_size, "source dynamic wall owner replaced");
    const int result = recvx_actor_source_dynamic_walls(&owner->source, records, capacity, count);
    if (result) return fail(error, error_size, "source dynamic wall table invalid");
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_enemy_hp(const RecvxRoomRuntimeView *room,unsigned slot,int32_t *hp)
{
    const RecvxActorGraphRoomOwner *owner=room ? room->actor_graph_owner : NULL;
    if(!hp || recvx_room_actor_graph_validate(room,owner,NULL,0) || slot>=room->enemy_pool_count)
        return RECVX_ROOM_REQUIRED;
    *hp=owner->source.actors[slot].hp;
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_motion_position_event(RecvxRoomRuntimeView *room,
    RecvxRoomActorState *player,RecvxRoomEntityState *entity,RecvxRoomObjectPose *pose,
    unsigned count,const unsigned char p[4],char *error,size_t error_size)
{
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!room || !p || !player || !entity || p[1]>=room->enemy_count)
        return fail(error,error_size,"event.motion-position.operand");
    if(recvx_room_actor_graph_validate(room,owner,error,error_size) ||
        !owner->player_bound || !room->actor_source_valid[p[1]])
        return require_owner(error,error_size,"event.motion-position.owner");
    const RecvxRoomActorSourceIdentity identity=room->actor_source_identity[p[1]];
    if(identity.slot!=room->enemy_pool_slot[p[1]])
        return require_owner(error,error_size,"event.motion-position.identity");
    const RecvxActorSourceRef ref={identity.room_generation,identity.slot_generation,identity.slot};
    if(!pose || count!=owner->player_node_count || owner->player_event_model_pose)
        return require_owner(error,error_size,"event.motion-position.model-borrow");
    owner->player_event_model_pose=pose;
    const int result=recvx_actor_source_motion_position_event(&owner->source,ref,p[1],p);
    owner->player_event_model_pose=NULL;
    /* Preserve the original root/EXP0 prefix even if model admission refuses. */
    const int published=recvx_room_actor_graph_player_root_publish(room,player,entity);
    if(result || published)return require_owner(error,error_size,owner->source.failure?
        owner->source.failure:"event.motion-position.source-model");
    if(!pose || count!=owner->player_node_count || !room->player_model_work ||
        room->player_model_work_count!=count)
        return require_owner(error,error_size,"event.motion-position.model-projection");
    memcpy(entity->matrix,owner->source.player.mtx[0],64);
    for(unsigned i=0;i<count;++i) {
        memcpy(pose[i].position,owner->player_nodes[i].pos,12);
        memcpy(pose[i].angles,owner->player_nodes[i].ang,12);
        room->player_model_work[i].flags=owner->player_model_work[i].flg;
        memcpy(room->player_model_work[i].matrix,owner->player_model_work[i].mtx,64);
    }
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_worm_sand_event(RecvxRoomRuntimeView *room,
    const unsigned char *p,size_t size,char *error,size_t error_size)
{
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!room || !p || size<12u)return fail(error,error_size,"event.worm-sand.operand");
    const unsigned record=p[1];
    if(record>=room->enemy_count || room->enemy_pool_slot[record]>=room->enemy_pool_count)
        return fail(error,error_size,"event.worm-sand.record-map");
    if(recvx_room_actor_graph_validate(room,owner,error,error_size) || !room->actor_source_valid[record])
        return require_owner(error,error_size,"event.worm-sand.owner");
    const RecvxRoomActorSourceIdentity identity=room->actor_source_identity[record];
    BH_PWORK *actor=recvx_room_actor_graph_resolve(room,owner,identity);
    if(!actor || identity.slot!=room->enemy_pool_slot[record])
        return require_owner(error,error_size,"event.worm-sand.identity");
    const RecvxActorSourceRef ref={identity.room_generation,identity.slot_generation,identity.slot};
    const int result=recvx_actor_source_worm_sand_event(&owner->source,ref,record,p);
    if(result)return result==RECVX_ACTOR_SOURCE_INVALID ?
        fail(error,error_size,owner->source.failure?owner->source.failure:"event.worm-sand.invalid") :
        require_owner(error,error_size,owner->source.failure?owner->source.failure:"event.worm-sand.required");
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_enemy_hp_event(RecvxRoomRuntimeView *room,
    const unsigned char *p,size_t size,char *error,size_t error_size)
{
    if(!room || !p || size<4u) return fail(error,error_size,"event.enemy-hp.operand");
    const unsigned record=p[0]==0x09 ? (unsigned)p[1]-11u : p[1];
    if(record>=room->enemy_count || room->enemy_pool_slot[record]>=room->enemy_pool_count)
        return fail(error,error_size,"event.enemy-hp.record-map");
    RecvxActorGraphRoomOwner *owner=room->actor_graph_owner;
    if(recvx_room_actor_graph_validate(room,owner,error,error_size) ||
        !room->actor_source_valid[record])
        return require_owner(error,error_size,"event.enemy-hp.owner");
    const RecvxRoomActorSourceIdentity identity=room->actor_source_identity[record];
    BH_PWORK *actor=recvx_room_actor_graph_resolve(room,owner,identity);
    if(!actor || identity.slot!=room->enemy_pool_slot[record])
        return require_owner(error,error_size,"event.enemy-hp.identity");
    const int32_t before=actor->hp;
    const RecvxActorSourceRef ref={identity.room_generation,identity.slot_generation,identity.slot};
    const int result=recvx_actor_source_enemy_hp_event(&owner->source,ref,record,p);
    if(result) {
        if(result==RECVX_ACTOR_SOURCE_INVALID) return fail(error,error_size,"event.enemy-hp.source-invalid");
        return require_owner(error,error_size,owner->source.failure?owner->source.failure:"event.enemy-hp.source-required");
    }
    if(p[0]!=0x09) fprintf(stderr,"Event enemy HP source: opcode=0x%02x record=%u slot=%u generation=%llu slot_generation=%llu hp=%d->%d owner=BH_PWORK\n",
        p[0],record,identity.slot,(unsigned long long)identity.room_generation,
        (unsigned long long)identity.slot_generation,before,actor->hp);
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_knife_contact(RecvxRoomRuntimeView *room,RecvxRoomActorState *actor,
    const float tip[3],const float grip[3],int angle_x,int angle_y,int swing_sound,
    uint32_t system_flags,const RecvxPlayerBasicFrameInput *services,char *error,size_t error_size)
{
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!actor || !services || !services->weapon_sound || !services->effects || !services->sparks ||
       recvx_room_actor_graph_validate(room,owner,error,error_size) ||
       refresh_source_collision(room,owner,error,error_size))
        return require_owner(error,error_size,"player.knife.contact-room-owner");
    RecvxActorSourceState *s=&owner->source;
    if(recvx_actor_source_effect_pool_bind(s,services->effects))
        return require_owner(error,error_size,"player.knife.effect-pool");
    s->system.st_flg=system_flags;
    s->effect_camera.ncut=(int)room->camera.cut_index;
    memcpy(&s->player.mode0,actor->mode,4);
    s->player_weapon_context=services->weapon_sound_context;
    s->player_weapon_sound=services->weapon_sound;
    s->player_weapon_effect=services->weapon_effect;
    s->player_weapon_effects=services->effects;
    s->player_weapon_sparks=services->sparks;
    const int result=recvx_actor_source_player_knife_contact(s,tip,grip,angle_x,angle_y,swing_sound);
    s->player_weapon_context=NULL;s->player_weapon_sound=NULL;s->player_weapon_effect=NULL;
    s->player_weapon_effects=NULL;s->player_weapon_sparks=NULL;
    memcpy(actor->mode,&s->player.mode0,4);
    for(unsigned slot=0;slot<room->enemy_pool_count;++slot) {
        const BH_PWORK *target=&s->actors[slot];
        room->enemy_state[slot].flags=target->flg;
        room->actor_state[slot].combo_flags=target->comb_flg;
        memcpy(room->actor_state[slot].damage,target->dam,sizeof(target->dam));
    }
    if(result) {
        const char *reason=s->failure?s->failure:"player.knife.contact-input";
        if(error && error_size)snprintf(error,error_size,"%s",reason);
        fprintf(stderr,"Native boundary failure: boundary=player.knife.contact caller=bhCheckKnifeAtari "
            "stage=%d room=%d generation=%llu motion=%u frame=%d result=%d reason=%s\n",
            s->system.stg_no,s->system.rom_no,(unsigned long long)owner->room_generation,
            actor->motion_number,actor->frame,result,reason);
        return result==RECVX_ACTOR_SOURCE_INVALID?RECVX_ROOM_BAD_MODEL:RECVX_ROOM_REQUIRED;
    }
    return RECVX_ROOM_OK;
}

static void project_source_entity(const BH_PWORK *source, RecvxRoomEntityState *state)
{
    if (!source || !state) return;
    state->flags = source->flg;
    state->status_flags = source->stflg;
    state->model_flags = source->mdflg;
    state->position[0] = source->px;
    state->position[1] = source->py;
    state->position[2] = source->pz;
    state->angles[0] = source->ax;
    state->angles[1] = source->ay;
    state->angles[2] = source->az;
    memcpy(state->matrix, source->mtx[0], sizeof(state->matrix));
}

static MN_WORK *event_source_bank(const RecvxActorGraphRoomOwner *owner,
    const RecvxRoomMotionBank *bank)
{
    if (!bank) return NULL;
    if (bank == owner->player_reset_motion_bank) return owner->player_reset_motion;
    if (bank == owner->room_binding->motion.room_bank) return owner->source_room_motion;
    for (unsigned slot = 0; slot < RECVX_ROOM_RUNTIME_MAX_ENEMIES; ++slot)
        if (bank == owner->enemy_motion_banks[slot]) return owner->enemy_motions[slot];
    return NULL;
}

/* This caller reads work fields even when inactive. Validate allocation
 * identity, without the unrelated active/model/all-room preflight. */
static BH_PWORK *subcontrol_parent_work(RecvxRoomRuntimeView *room, unsigned slot)
{
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (!owner || slot >= RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        slot >= owner->source.system.ewk_n) return NULL;
    const RecvxActorSourceRef ref = owner->refs[slot];
    const RecvxRoomActorSourceIdentity identity = {ref.room_generation, ref.slot_generation, ref.slot};
    if (!recvx_room_actor_graph_link_parent_valid(room, identity, slot)) return NULL;
    return &owner->source.actors[slot];
}

static MN_WORK *subcontrol_source_bank(RecvxRoomRuntimeView *room, const BH_PWORK *parent)
{
    RecvxActorGraphRoomOwner *owner = room->actor_graph_owner;
    if (parent->id >= 128u) return NULL;
    MN_WORK *motion = owner->source.system.emtp[parent->id];
    const RecvxRoomMotionBank *bank = room->motion.enemy_id_cache[parent->id];
    if (!motion || !bank || bank->slot_count > RECVX_ROOM_MOTION_SLOTS ||
        bank->loaded_count > bank->slot_count || event_source_bank(owner, bank) != motion)
        return NULL;
    return motion;
}

int recvx_room_actor_graph_subcontrol_parent(RecvxRoomRuntimeView *room,
    unsigned slot, int restore_bank, RecvxRoomSubControlFields *fields,
    char *error, size_t error_size)
{
    BH_PWORK *parent = subcontrol_parent_work(room, slot);
    if (!parent || !fields)
        return require_owner(error, error_size, restore_bank ?
            "SubCtr143 parent allocation required" : "SubCtr147 parent allocation required");
    if (restore_bank) {
        MN_WORK *motion = subcontrol_source_bank(room, parent);
        if (!motion) return require_owner(error, error_size, "SubCtr143 parent bank required");
        parent->mnwP = motion;
    }
    fields->type = &parent->type;
    fields->mode[0] = &parent->mode0; fields->mode[1] = &parent->mode1;
    fields->mode[2] = &parent->mode2; fields->mode[3] = &parent->mode3;
    if (!restore_bank) return RECVX_ROOM_OK;
    fields->id = &parent->id;
    fields->counter2 = &parent->ct2; fields->interpolation_rate = &parent->hokan_rate;
    fields->flags = &parent->flg; fields->status_flags = &parent->stflg;
    fields->motion_mode = &parent->mtn_md; fields->model_flags = &parent->mdflg;
    return RECVX_ROOM_OK;
}

static BH_PWORK *subcontrol_child_work(RecvxRoomRuntimeView *room, unsigned slot)
{
    BH_PWORK *parent = subcontrol_parent_work(room, slot);
    if (!parent || parent->id != 1u) return NULL;
    RecvxActorGraphRoomOwner *owner = room->actor_graph_owner;
    const RecvxActorSourceRef ref = owner->source.primary_child[slot];
    if (ref.slot >= 128u || !ref.slot_generation ||
        ref.room_generation != owner->source.room_generation ||
        ref.slot_generation != owner->source.slot_generation[ref.slot]) return NULL;
    BH_PWORK *child = &owner->source.actors[ref.slot];
    const RecvxActorSourceRef linked = owner->source.linked_parent[ref.slot];
    const RecvxActorSourceRef expected = owner->refs[slot];
    if (child->id != 1u || parent->exp1 != (unsigned char *)child ||
        linked.room_generation != expected.room_generation ||
        linked.slot_generation != expected.slot_generation || linked.slot != expected.slot)
        return NULL;
    /* Source writes do not test flg1. Allocation generations and aliases
     * authenticate inactive work without adding an active-state gate. */
    return child;
}

int recvx_room_actor_graph_subcontrol_child_mode(RecvxRoomRuntimeView *room,
    unsigned slot, uint8_t **mode, char *error, size_t error_size)
{
    BH_PWORK *child = subcontrol_child_work(room, slot);
    if (!child || !mode) return require_owner(error, error_size, "SubCtr143 child mode owner required");
    *mode = &child->mode0;
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_subcontrol_child_bank(RecvxRoomRuntimeView *room,
    unsigned slot, char *error, size_t error_size)
{
    BH_PWORK *child = subcontrol_child_work(room, slot);
    BH_PWORK *parent = subcontrol_parent_work(room, slot);
    if (!child || !parent) return require_owner(error, error_size, "SubCtr143 child bank owner required");
    MN_WORK *motion = subcontrol_source_bank(room, parent);
    if (!motion) return require_owner(error, error_size, "SubCtr143 child bank required");
    child->mnwP = motion;
    return RECVX_ROOM_OK;
}

void recvx_room_actor_graph_subcontrol_publish(RecvxRoomRuntimeView *room,
    unsigned slot, int restore_bank)
{
    BH_PWORK *parent = subcontrol_parent_work(room, slot);
    if (!parent) return;
    RecvxRoomActorState *view = &room->actor_state[slot];
    view->mode[0] = parent->mode0; view->mode[1] = parent->mode1;
    view->mode[2] = parent->mode2; view->mode[3] = parent->mode3;
    view->type = parent->type;
    if (!restore_bank) return;
    RecvxActorGraphRoomOwner *owner = room->actor_graph_owner;
    RecvxRoomEntityState *entity = &room->enemy_state[slot];
    /* Project the rest of 143's accepted prefix without model admission. */
    view->motion_bank = player_bank_projection(owner, parent->mnwP);
    view->counters[2] = parent->ct2;
    view->motion_mode = parent->mtn_md; view->interpolation_rate = parent->hokan_rate;
    entity->flags = parent->flg; entity->status_flags = parent->stflg; entity->model_flags = parent->mdflg;
    BH_PWORK *child = subcontrol_child_work(room, slot);
    if (child) {
        const RecvxActorSourceRef ref = owner->source.primary_child[slot];
        const RecvxRoomMotionBank *bank = player_bank_projection(owner, child->mnwP);
        project_source_actor(child, &room->exp1_state[slot], bank, ref.slot);
        room->exp1_state[slot].previous_motion_bank = player_bank_projection(owner, child->mnwPb);
        room->exp1_valid[slot] = 1u;
        if (ref.slot < room->enemy_pool_count) {
            room->actor_state[ref.slot].mode[0] = child->mode0;
            room->actor_state[ref.slot].motion_bank = bank;
        }
        /* Preserve the original release's full derived child view. Its
         * identity was checked above; no initialization or tick is repeated. */
    }
}

typedef struct EnemyMotionFlagsChild {
    RecvxActorGraphRoomOwner *owner;
    unsigned slot;
    BH_PWORK *parent, *child;
} EnemyMotionFlagsChild;

static int enemy_motion_flags_child(void *context, uint32_t **mode)
{
    EnemyMotionFlagsChild *read = context;
    const RecvxActorSourceRef ref = read->owner->source.primary_child[read->slot];
    BH_PWORK *child = recvx_actor_source_resolve(&read->owner->source, ref);
    if (!mode || !child || child->id != 1u ||
        read->parent->exp1 != (unsigned char *)child ||
        recvx_actor_source_resolve(&read->owner->source,
            read->owner->source.linked_parent[ref.slot]) != read->parent)
        return RECVX_ROOM_REQUIRED;
    read->child = child;
    *mode = &child->mtn_md;
    return RECVX_ROOM_OK;
}

static int player_motion_flags_child(void *context, uint32_t **mode)
{
    (void)context;
    (void)mode;
    /* Player EXP1 is the head workspace, not a BH_PWORK child allocation. */
    return RECVX_ROOM_REQUIRED;
}

int recvx_room_actor_graph_common_control(RecvxRoomRuntimeView *room,
    unsigned kind, unsigned index, RecvxRoomActorState *player,
    const RecvxEventTask *task, const unsigned char *instruction, size_t size,
    char *error, size_t error_size)
{
    if (!task || !instruction || size < 2u || instruction[0] != 0x69u || kind > 1u)
        return fail(error, error_size, "Common control instruction malformed");
    const unsigned selector = instruction[1];
    const unsigned width = selector == 140u ? 8u :
        selector == 132u || selector == 141u ? 6u :
        selector == 14u || selector == 21u ? 4u : 0u;
    if (!width || size != width)
        return fail(error, error_size, "Common control instruction width invalid");
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (recvx_room_actor_graph_validate(room, owner, error, error_size))
        return require_owner(error, error_size, "Common counter source owner required");
    BH_PWORK *actor = NULL;
    RecvxRoomActorState *view = NULL;
    if (!kind) {
        if (!player || !owner->player_bound)
            return require_owner(error, error_size, "Common counter player source required");
        actor = &owner->source.player; view = player;
    } else {
        if (index >= room->enemy_pool_count)
            return fail(error, error_size, "Common counter enemy slot invalid");
        unsigned record = 0;
        for (; record < room->enemy_count; ++record)
            if (room->enemy_pool_slot[record] == index) break;
        if (record == room->enemy_count || !room->actor_source_valid[record] ||
            room->actor_source_identity[record].slot != index)
            return require_owner(error, error_size, "Common counter enemy identity required");
        actor = recvx_room_actor_graph_resolve(room, owner, room->actor_source_identity[record]);
        if (!actor) return require_owner(error, error_size, "Common counter enemy source stale");
        view = &room->actor_state[index];
    }
    /* Player native control still owns modes/counters; enemy source is live.
     * Only the fields written by the selected original case are published. */
    RecvxRoomActorState value = *view;
    if (kind) {
        memcpy(value.mode, &actor->mode0, sizeof(value.mode));
        value.counters[0] = actor->ct0; value.counters[1] = actor->ct1;
        value.counters[2] = actor->ct2; value.counters[3] = actor->ct3;
    }
    const unsigned char *cursor = instruction + 1;
    if (instruction[1] == 14u) {
        source_EquipmentControlCommon14(&cursor, &value);
        actor->ct3 = value.counters[3]; view->counters[3] = actor->ct3;
    } else if (selector == 21u) {
        source_EquipmentControlCommon21(&cursor, &value);
        actor->ct1 = value.counters[1]; view->counters[1] = actor->ct1;
    } else {
        switch (selector) {
        case 132: source_EquipmentControlCommon132(&cursor, &value, &value.mode[0]); break;
        case 140: source_EquipmentControlCommon140(&cursor, &value, &value.mode[0], task); break;
        case 141: source_EquipmentControlCommon141(&cursor, &value, &value.mode[0]); break;
        }
        memcpy(&actor->mode0, value.mode, sizeof(value.mode));
        memcpy(view->mode, value.mode, sizeof(value.mode));
        if (selector != 132u) { actor->ct0 = value.counters[0]; view->counters[0] = actor->ct0; }
        if (selector != 140u) { actor->ct1 = value.counters[1]; view->counters[1] = actor->ct1; }
        actor->ct2 = value.counters[2]; view->counters[2] = actor->ct2;
    }
    return cursor == instruction + size ? RECVX_ROOM_OK :
        fail(error, error_size, "Common counter source cursor mismatch");
}

int recvx_room_actor_graph_player_common53(RecvxRoomRuntimeView *room,
    RecvxRoomActorState *player, const unsigned char *instruction, size_t size,
    char *error, size_t error_size)
{
    if (!instruction || size != 4u || instruction[0] != 0x69u || instruction[1] != 53u)
        return fail(error, error_size, "player Common53 malformed");
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (!player || recvx_room_actor_graph_validate(room, owner, error, error_size) || !owner->player_bound)
        return require_owner(error, error_size, "player Common53 source owner required");
    BH_PWORK *actor = &owner->source.player;
    /* Common24/25/34 and Player reset/stand still publish this scalar through
     * the native actor. Read that current owner before the source bit operations. */
    actor->mtn_md = player->motion_mode;
    const unsigned char *cursor = instruction + 1;
    const int result = source_ReachedCommon53(&cursor, &actor->mtn_md,
        actor->id == 1u, player_motion_flags_child, NULL);
    player->motion_mode = actor->mtn_md;
    if (result)
        return require_owner(error, error_size, "player Common53 reached EXP1 child owner required");
    return cursor == instruction + size ? RECVX_ROOM_OK :
        fail(error, error_size, "player Common53 source cursor mismatch");
}

int recvx_room_actor_graph_player_common40(RecvxRoomRuntimeView *room,
    RecvxRoomActorState *player, const unsigned char *instruction, size_t size,
    size_t *consumed, char *error, size_t error_size)
{
    if (consumed) *consumed = 2u;
    if (!instruction || size != 4u || instruction[0] != 0x69u || instruction[1] != 40u)
        return fail(error, error_size, "player Common40 malformed");
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (!player || recvx_room_actor_graph_validate(room, owner, error, error_size) || !owner->player_bound)
        return require_owner(error, error_size, "player Common40 scalar owner required");
    RecvxRoomActorState value = {0};
    const unsigned char *cursor = instruction + 1;
    if (source_EquipmentCommon40(&cursor, &value))
        return fail(error, error_size, "player Common40 frame decode rejected");
    BH_PWORK *actor = &owner->source.player;
    actor->frm_no = value.frame;
    player->frame = actor->frm_no;
    /* Player EXP1 is head workspace, not an evidenced BH_PWORK child. */
    if (actor->id == 1u)
        return require_owner(error, error_size, "player Common40 reached EXP1 frame owner required");
    if (consumed) *consumed = (size_t)(cursor - instruction);
    return cursor == instruction + size ? RECVX_ROOM_OK :
        fail(error, error_size, "player Common40 source cursor mismatch");
}

int recvx_room_actor_graph_common40(RecvxRoomRuntimeView *room, unsigned slot,
    const unsigned char *instruction, size_t size, size_t *consumed,
    char *error, size_t error_size)
{
    if (consumed) *consumed = 2u;
    if (!instruction || size != 4u || instruction[0] != 0x69u || instruction[1] != 40u)
        return fail(error, error_size, "Common40 instruction malformed");
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (!owner || slot >= room->enemy_pool_count)
        return require_owner(error, error_size, "Common40 source owner required");
    unsigned record = 0;
    for (; record < room->enemy_count; ++record)
        if (room->enemy_pool_slot[record] == slot) break;
    if (record == room->enemy_count || !room->actor_source_valid[record] ||
        !recvx_room_actor_graph_link_parent_valid(room, room->actor_source_identity[record], slot))
        return require_owner(error, error_size, "Common40 source identity is stale");
    BH_PWORK *parent = &owner->source.actors[slot];
    RecvxRoomActorState value = {0};
    const unsigned char *cursor = instruction + 1;
    if (source_EquipmentCommon40(&cursor, &value))
        return fail(error, error_size, "Common40 frame decode rejected");
    parent->frm_no = value.frame;
    room->actor_state[slot].frame = parent->frm_no;
    /* Original child dereference precedes its final cursor += 2. The reused
     * scalar decoder has no writes outside this call-local value. */
    if (parent->id == 1u) {
        EnemyMotionFlagsChild selected = {owner, slot, parent, NULL};
        uint32_t *unused_mode = NULL;
        if (enemy_motion_flags_child(&selected, &unused_mode))
            return require_owner(error, error_size, "Common40 reached child owner required");
        selected.child->frm_no = value.frame;
        room->actor_state[owner->source.primary_child[slot].slot].frame = value.frame;
        room->exp1_state[slot].frame = value.frame;
        room->exp1_valid[slot] = 1u;
    }
    if (consumed) *consumed = (size_t)(cursor - instruction);
    return cursor == instruction + size ? RECVX_ROOM_OK :
        fail(error, error_size, "Common40 source cursor mismatch");
}

int recvx_room_actor_graph_common53(RecvxRoomRuntimeView *room, unsigned slot,
    const unsigned char *instruction, size_t size, char *error, size_t error_size)
{
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!instruction || size!=4u || instruction[0]!=0x69u || instruction[1]!=53u)
        return fail(error,error_size,"Common53 instruction malformed");
    if(recvx_room_actor_graph_validate(room,owner,error,error_size) ||
        slot>=room->enemy_pool_count || slot>=RECVX_ROOM_RUNTIME_MAX_ENEMIES)
        return require_owner(error,error_size,"Common53 source owner stale");
    unsigned record=0;
    for(;record<room->enemy_count;++record)if(room->enemy_pool_slot[record]==slot)break;
    if(record==room->enemy_count || !room->actor_source_valid[record])
        return require_owner(error,error_size,"Common53 actor identity missing");
    BH_PWORK *parent=recvx_room_actor_graph_resolve(room,owner,room->actor_source_identity[record]);
    if(!parent)return require_owner(error,error_size,"Common53 actor identity stale");
    EnemyMotionFlagsChild selected = {owner, slot, parent, NULL};
    const unsigned char *cursor=instruction+1;
    const int result = source_ReachedCommon53(&cursor, &parent->mtn_md,
        parent->id == 1u, enemy_motion_flags_child, &selected);
    room->actor_state[slot].motion_mode=parent->mtn_md;
    if(selected.child) {
        room->exp1_state[slot].motion_mode=selected.child->mtn_md;
        room->exp1_valid[slot]=1u;
    }
    if (result) return require_owner(error, error_size, "Common53 reached child owner required");
    return cursor == instruction + size ? RECVX_ROOM_OK :
        fail(error, error_size, "Common53 source cursor mismatch");
}

typedef struct EnemyNodeAngleRead {
    RecvxActorGraphRoomOwner *owner;
    BH_PWORK *actor;
} EnemyNodeAngleRead;

static int enemy_node_angle_read(void *context, unsigned node, const int32_t **angles)
{
    EnemyNodeAngleRead *read = context;
    ML_WORK *model = &read->actor->mdl[0];
    if (!angles || !source_model_object(read->owner, model, node)) return -2;
    *angles = model->objP[node].ang;
    return 0;
}

static int source_node_read(RecvxActorGraphRoomOwner *owner, BH_PWORK *actor,
    RecvxEventTask *task, const unsigned char *instruction, size_t size,
    char *error, size_t error_size)
{
    if (instruction[1] == 48u) {
        const float root[3] = {actor->px, actor->py, actor->pz};
        const float *position = root;
        if (task->model_cno) {
            if (!source_model_object(owner, &actor->mdl[0], task->model_cno))
                return require_owner(error, error_size, "Common48 node geometry required");
            position = actor->mdl[0].objP[task->model_cno].pos;
        }
        memcpy(task->position_points[instruction[2]], position, 3u * sizeof(float));
        return RECVX_ROOM_OK;
    }
    /* Original root writes into ian precede optional node admission. The
     * existing generated leaf preserves low signed-half reads and wrapping. */
    const int32_t root[3] = {actor->ax, actor->ay, actor->az};
    const unsigned char *cursor = instruction + 1;
    EnemyNodeAngleRead read = {owner, actor};
    const int result = source_EquipmentCommon49(&cursor, root, task->model_cno,
        task->angle_points, enemy_node_angle_read, &read);
    if (result) return require_owner(error, error_size, "Common49 node geometry required after root prefix");
    return cursor == instruction + size ? RECVX_ROOM_OK :
        fail(error, error_size, "Common49 source cursor mismatch");
}

int recvx_room_actor_graph_node_read(RecvxRoomRuntimeView *room, unsigned slot,
    RecvxEventTask *task, const unsigned char *instruction, size_t size,
    char *error, size_t error_size)
{
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (!task || !instruction || size != 4u || instruction[0] != 0x69u ||
        (instruction[1] != 48u && instruction[1] != 49u) || instruction[2] >= 4u)
        return fail(error, error_size, "enemy node read malformed");
    if (!owner || slot >= room->enemy_pool_count)
        return require_owner(error, error_size, "enemy node read source owner required");
    unsigned record = 0;
    for (; record < room->enemy_count; ++record)
        if (room->enemy_pool_slot[record] == slot) break;
    if (record == room->enemy_count || !room->actor_source_valid[record] ||
        !recvx_room_actor_graph_link_parent_valid(room,
            room->actor_source_identity[record], slot) ||
        owner->effect_damage_failed || owner->source.wall_response_pending)
        return require_owner(error, error_size, "enemy node read identity is stale");
    BH_PWORK *actor = &owner->source.actors[slot];
    return source_node_read(owner, actor, task, instruction, size, error, error_size);
}

int recvx_room_actor_graph_player_work_flags_field(RecvxRoomRuntimeView *room,
    unsigned node, uint32_t **flags, uint32_t **projection)
{
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (recvx_room_actor_graph_validate(room, owner, NULL, 0) ||
        !room->player_model_work || node >= room->player_model_work_count)
        return -2;
    *flags = &room->player_model_work[node].flags;
    *projection = NULL;
    if (!owner->player_bound) return 0;
    const ML_WORK *model = &owner->source.player.mdl[0];
    if (model->owP != owner->player_model_work || node >= owner->player_node_count ||
        !source_model_joint(owner, model, node))
        return -2;
    if (owner->player_stair_active) {
        *projection = *flags;
        *flags = &owner->player_model_work[node].flg;
    } else {
        *projection = &owner->player_model_work[node].flg;
    }
    return 0;
}

void recvx_room_actor_graph_player_weapon_publish(RecvxRoomRuntimeView *room, uint8_t weapon)
{
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (owner && owner->attached && owner->room_binding == room &&
        owner->room_generation == room->actor_graph_generation)
        owner->source.player.wpnr_no = weapon;
}

int recvx_room_actor_graph_player_work_mask(RecvxRoomRuntimeView *room,
    const unsigned char *instruction, size_t size, size_t *consumed,
    char *error, size_t error_size)
{
    if (consumed) *consumed = 1u;
    if (!instruction || size != 4u || instruction[0] != 0x69u || instruction[1] != 42u)
        return fail(error, error_size, "player Common42 malformed");
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (recvx_room_actor_graph_validate(room, owner, error, error_size) || !owner->player_bound)
        return require_owner(error, error_size, "player Common42 source owner required");
    ML_WORK *model = &owner->source.player.mdl[0];
    if (!source_model_joint(owner, model, 0u))
        return require_owner(error, error_size, "player Common42 base work required");
    if (consumed) *consumed = 4u;
    const unsigned node = instruction[3];
    if (!source_model_joint(owner, model, node))
        return require_owner(error, error_size, "player Common42 node work required");
    const unsigned char *cursor = instruction + 1;
    source_Common42(&cursor, &model->owP[node].flg);
    unsigned first;
    if (!source_model_span(owner->player_model_work, &model->owP[node], owner->player_node_count,
            1u, sizeof(*model->owP), &first) || !room->player_model_work ||
        room->player_model_work_count != owner->player_node_count || first >= room->player_model_work_count)
        return require_owner(error, error_size, "player Common42 work projection required after source prefix");
    room->player_model_work[first].flags = model->owP[node].flg;
    return cursor == instruction + size ? RECVX_ROOM_OK :
        fail(error, error_size, "player Common42 source cursor mismatch");
}

int recvx_room_actor_graph_work_mask(RecvxRoomRuntimeView *room, unsigned slot,
    const unsigned char *instruction, size_t size, size_t *consumed,
    char *error, size_t error_size)
{
    if (consumed) *consumed = 1u;
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (!instruction || size != 4u || instruction[0] != 0x69u || instruction[1] != 42u)
        return fail(error, error_size, "Common42 instruction malformed");
    if (!owner || slot >= room->enemy_pool_count)
        return require_owner(error, error_size, "Common42 source owner required");
    unsigned record = 0;
    for (; record < room->enemy_count; ++record)
        if (room->enemy_pool_slot[record] == slot) break;
    if (record == room->enemy_count || !room->actor_source_valid[record] ||
        !recvx_room_actor_graph_link_parent_valid(room,
            room->actor_source_identity[record], slot) ||
        owner->effect_damage_failed || owner->source.wall_response_pending)
        return require_owner(error, error_size, "Common42 source identity is stale");
    ML_WORK *model = &owner->source.actors[slot].mdl[0];
    /* The source reads the base work before consuming selector and operands;
     * geometry is not read by this case. */
    if (!source_model_joint(owner, model, 0u))
        return require_owner(error, error_size, "Common42 base work required");
    if (consumed) *consumed = 4u;
    const unsigned node = instruction[3];
    if (!source_model_joint(owner, model, node))
        return require_owner(error, error_size, "Common42 node work required");
    const unsigned char *cursor = instruction + 1;
    source_Common42(&cursor, &model->owP[node].flg);
    /* Publish only this actual work allocation's flag; locals/matrices retain
     * their source values and no model or motion evaluation is performed. */
    for (unsigned donor = 0; donor < RECVX_ROOM_RUNTIME_MAX_ENEMIES; ++donor)
        for (unsigned ordinal = 0; ordinal < RECVX_ROOM_ENEMY_MAX_MODELS; ++ordinal) {
            unsigned first;
            if (!source_model_span(owner->model_works[donor][ordinal], &model->owP[node],
                    owner->model_node_counts[donor][ordinal], 1u, sizeof(O_WORK), &first)) continue;
            for (record = 0; record < room->enemy_count; ++record)
                if (room->enemy_pool_slot[record] == donor) break;
            if (record == room->enemy_count || ordinal >= room->enemy_models[record].model_count)
                return require_owner(error, error_size, "Common42 projection record is stale");
            RecvxRoomObjectWork *work; unsigned count;
            if (active_model_view(&room->enemy_models[record].models[ordinal],
                    NULL, &work, &count, error, error_size) || first >= count)
                return require_owner(error, error_size, "Common42 projection work is stale");
            work[first].flags = model->owP[node].flg;
            return cursor == instruction + size ? RECVX_ROOM_OK :
                fail(error, error_size, "Common42 source cursor mismatch");
        }
    return require_owner(error, error_size, "Common42 projection work missing");
}

int recvx_room_actor_graph_node_flags_field(RecvxRoomRuntimeView *room,
    RecvxRoomActorSourceIdentity identity, unsigned node, uint32_t **value,
    char *error, size_t error_size)
{
    if (!value) return fail(error, error_size, "enemy visibility flag output malformed");
    *value = NULL;
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (!recvx_room_actor_graph_link_parent_valid(room, identity, identity.slot))
        return require_owner(error, error_size, "enemy visibility source identity is stale");
    ML_WORK *model = owner->source.actors[identity.slot].mlwP;
    if (!source_model_object(owner, model, node))
        return require_owner(error, error_size, "enemy visibility source geometry required");
    *value = &model->objP[node].evalflags;
    return RECVX_ROOM_OK;
}

static int publish_source_node_flags(RecvxRoomRuntimeView *room,
    const RecvxActorGraphRoomOwner *owner, const NJS_CNK_OBJECT *object,
    char *error, size_t error_size)
{
    if(!room || !owner || room->actor_graph_owner!=owner || !owner->attached ||
        !owner->room_generation || owner->room_binding!=room ||
        room->actor_graph_generation!=owner->room_generation ||
        owner->source.room_generation!=owner->room_generation ||
        owner->source.model_flags_prefix_failed || !object)
        return require_owner(error,error_size,"source visibility geometry owner required");
    /* Source has already written this geometry. A later projection refusal
     * retains it; the host flags remain a derived render view. */
    for (unsigned donor = 0; donor < RECVX_ROOM_RUNTIME_MAX_ENEMIES; ++donor)
        for (unsigned ordinal = 0; ordinal < RECVX_ROOM_ENEMY_MAX_MODELS; ++ordinal) {
            unsigned first;
            if (!source_model_span(owner->model_nodes[donor][ordinal], object,
                    owner->model_node_counts[donor][ordinal], 1u, sizeof(*object), &first)) continue;
            unsigned record = 0;
            for (; record < room->enemy_count; ++record)
                if (room->enemy_pool_slot[record] == donor) break;
            if (record == room->enemy_count || ordinal >= room->enemy_models[record].model_count ||
                !owner->model_slot_generation[donor] ||
                owner->model_slot_generation[donor]!=owner->source.slot_generation[donor])
                return require_owner(error, error_size, "enemy visibility model record is stale");
            RecvxRoomEnemyModel *view = &room->enemy_models[record].models[ordinal];
            if (view->mask_control && view->mask_control->initialized) {
                RecvxRoomFaceHierarchy *face = view->face_hierarchy;
                if (!face || face->control != view->mask_control || first >= face->count ||
                    face->count != owner->model_node_counts[donor][ordinal])
                    return require_owner(error, error_size, "enemy visibility MASK view is stale");
                face->eval_flags[first] = object->evalflags;
            } else {
                if (!view->node_flags.values || first >= view->node_flags.count ||
                    view->node_flags.count != owner->model_node_counts[donor][ordinal])
                    return require_owner(error, error_size, "enemy visibility node view is stale");
                view->node_flags.values[first] = object->evalflags;
            }
            return RECVX_ROOM_OK;
        }
    return require_owner(error, error_size, "enemy visibility geometry projection missing");
}

static int source_model_flags_publish(void *context, const ML_WORK *model, unsigned node)
{
    const RecvxActorGraphRoomOwner *owner=context;
    return owner && source_model_object((void *)owner,model,node) &&
        publish_source_node_flags(owner->room_binding,owner,&model->objP[node],NULL,0)==RECVX_ROOM_OK;
}

int recvx_room_actor_graph_node_flags_publish(RecvxRoomRuntimeView *room,
    RecvxRoomActorSourceIdentity identity, unsigned node, const uint32_t *value,
    char *error, size_t error_size)
{
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!recvx_room_actor_graph_link_parent_valid(room,identity,identity.slot))
        return require_owner(error,error_size,"enemy visibility source identity is stale after write");
    const ML_WORK *model=owner->source.actors[identity.slot].mlwP;
    if(!source_model_object(owner,model,node) || value!=&model->objP[node].evalflags)
        return require_owner(error,error_size,"enemy visibility source borrow is stale after write");
    return publish_source_node_flags(room,owner,&model->objP[node],error,error_size);
}

static int source_node_write(const RecvxEventTask *task, const unsigned char *instruction,
    NJS_CNK_OBJECT *object, size_t *consumed)
{
    const unsigned selector = instruction[1];
    const unsigned char *cursor = instruction + 1;
    int source_result = 0;
    switch (selector) {
    case 8: source_EnemyNodeCommon8(&cursor, task, object->pos); break;
    case 9: source_EnemyNodeCommon9(&cursor, task, object->ang); break;
    case 17: source_EnemyNodeCommon17(&cursor, task, object->pos); break;
    case 18: source_EnemyNodeCommon18(&cursor, task, object->ang); break;
    case 36: source_EnemyNodeCommon36(&cursor, object->pos); break;
    case 19:
    case 22: {
        RecvxRoomObjectPose local = {0};
        memcpy(local.position, object->pos, sizeof(local.position));
        memcpy(local.angles, object->ang, sizeof(local.angles));
        source_result = selector == 19u ? source_EquipmentCommon19(&cursor, task, &local) :
            source_EquipmentCommon22(&cursor, task, &local);
        /* A rejected later axis keeps each earlier accepted source write. */
        memcpy(object->pos, local.position, sizeof(local.position));
        if (selector == 19u) memcpy(object->ang, local.angles, sizeof(local.angles));
        break;
    }
    }
    if (consumed) *consumed = (size_t)(cursor - instruction);
    return source_result;
}

int recvx_room_actor_graph_node_write(RecvxRoomRuntimeView *room, unsigned slot,
    const RecvxEventTask *task, const unsigned char *instruction, size_t size,
    size_t *consumed, char *error, size_t error_size)
{
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (!task || !instruction || size < 2u || instruction[0] != 0x69u)
        return fail(error, error_size, "enemy node instruction malformed");
    if (consumed) *consumed = 1u;
    const unsigned selector = instruction[1];
    if (selector == 22u && size < 3u)
        return fail(error, error_size, "enemy node axis operand missing");
    const unsigned width = selector == 8u ? 8u : selector == 9u ? 6u :
        (selector == 17u || selector == 18u || selector == 19u) ? 3u :
        selector == 22u ? (instruction[2] < 3u ? 6u : 3u) : selector == 36u ? 2u : 0u;
    if (!width || size != width)
        return fail(error, error_size, "enemy node instruction width invalid");
    if (!owner || slot >= room->enemy_pool_count)
        return require_owner(error, error_size, "enemy node source owner required");
    unsigned record = 0;
    for (; record < room->enemy_count; ++record)
        if (room->enemy_pool_slot[record] == slot) break;
    if (record == room->enemy_count || !room->actor_source_valid[record] ||
        !recvx_room_actor_graph_link_parent_valid(room,
            room->actor_source_identity[record], slot) ||
        owner->effect_damage_failed || owner->source.wall_response_pending)
        return require_owner(error, error_size, "enemy node source identity is stale");
    BH_PWORK *actor = &owner->source.actors[slot];
    ML_WORK *model = selector == 36u ? actor->mlwP : &actor->mdl[0];
    const unsigned node = selector == 36u ? 0u : task->model_cno;
    if (!source_model_object(owner, model, node))
        return require_owner(error, error_size, "enemy node source geometry required");
    NJS_CNK_OBJECT *object = &model->objP[node];
    size_t written = 1u;
    const int source_result = source_node_write(task, instruction, object, &written);
    if (consumed) *consumed = written;
    const unsigned fields = selector == 9u || selector == 18u ? 2u : selector == 19u ? 3u : 1u;
    if (publish_source_node(room, owner, object, fields, error, error_size))
        return RECVX_ROOM_REQUIRED;
    if (source_result) return fail(error, error_size, "enemy node delta rejected after source prefix");
    const size_t expected = selector == 22u && instruction[2] >= 3u ? 2u : size;
    return written == expected ? RECVX_ROOM_OK :
        fail(error, error_size, "enemy node source cursor mismatch");
}

int recvx_room_actor_graph_player_node_write(RecvxRoomRuntimeView *room,
    const RecvxEventTask *task, RecvxRoomObjectPose *pose, unsigned pose_count,
    const unsigned char *instruction, size_t size, size_t *consumed,
    char *error, size_t error_size)
{
    if (consumed) *consumed = 1u;
    if (!task || !instruction || size < 2u || instruction[0] != 0x69u)
        return fail(error, error_size, "player node instruction malformed");
    const unsigned selector = instruction[1];
    if (selector == 22u && size < 3u)
        return fail(error, error_size, "player node axis operand missing");
    const unsigned width = selector == 8u ? 8u : selector == 9u ? 6u :
        (selector == 17u || selector == 18u || selector == 19u) ? 3u :
        selector == 22u ? (instruction[2] < 3u ? 6u : 3u) : selector == 36u ? 2u : 0u;
    if (!width || size != width)
        return fail(error, error_size, "player node instruction width invalid");
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (recvx_room_actor_graph_validate(room, owner, error, error_size) || !owner->player_bound)
        return require_owner(error, error_size, "player node source owner required");
    BH_PWORK *actor = &owner->source.player;
    ML_WORK *model = selector == 36u ? actor->mlwP : &actor->mdl[0];
    const unsigned node = selector == 36u ? 0u : task->model_cno;
    if (!source_model_object(owner, model, node))
        return require_owner(error, error_size, "player node source geometry required");
    NJS_CNK_OBJECT *object = &model->objP[node];
    size_t written = 1u;
    const int result = source_node_write(task, instruction, object, &written);
    if (consumed) *consumed = written;
    unsigned first;
    if (!source_model_span(owner->player_nodes, object, owner->player_node_count,
            1u, sizeof(*object), &first) || !pose || pose_count != owner->player_node_count ||
        first >= pose_count)
        return require_owner(error, error_size, "player node pose projection required after source prefix");
    if (selector != 9u && selector != 18u) memcpy(pose[first].position, object->pos, 12);
    if (selector == 9u || selector == 18u || selector == 19u) memcpy(pose[first].angles, object->ang, 12);
    if (result) return fail(error, error_size, "player node delta rejected after source prefix");
    const size_t expected = selector == 22u && instruction[2] >= 3u ? 2u : size;
    return written == expected ? RECVX_ROOM_OK :
        fail(error, error_size, "player node source cursor mismatch");
}

int recvx_room_actor_graph_player_node_access(RecvxRoomRuntimeView *room,
    RecvxEventTask *task, RecvxRoomObjectPose *pose, unsigned pose_count,
    const unsigned char *instruction, size_t size, size_t *consumed,
    char *error, size_t error_size)
{
    if (consumed) *consumed = 4u;
    if (!task || !instruction || size < 4u || instruction[0] != 0x69u ||
        (instruction[1] != 38u && instruction[1] != 48u && instruction[1] != 49u) ||
        size != (instruction[1] == 38u ? 10u : 4u) ||
        (instruction[1] != 38u && instruction[2] >= 4u))
        return fail(error, error_size, "player node access malformed");
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (recvx_room_actor_graph_validate(room, owner, error, error_size) || !owner->player_bound)
        return require_owner(error, error_size, "player node access source owner required");
    BH_PWORK *actor = &owner->source.player;
    if (instruction[1] != 38u)
        return source_node_read(owner, actor, task, instruction, size, error, error_size);
    ML_WORK *model = actor->mlwP;
    const unsigned node = instruction[2];
    if (!source_model_object(owner, model, node))
        return require_owner(error, error_size, "player Common38 geometry required");
    const unsigned char *cursor = instruction + 1;
    source_Common38(&cursor, model->objP[node].pos);
    if (consumed) *consumed = (size_t)(cursor - instruction);
    unsigned first;
    if (!source_model_span(owner->player_nodes, &model->objP[node], owner->player_node_count,
            1u, sizeof(*model->objP), &first) || !pose || pose_count != owner->player_node_count ||
        first >= pose_count)
        return require_owner(error, error_size, "player Common38 pose required after source prefix");
    memcpy(pose[first].position, model->objP[node].pos, 12);
    return cursor == instruction + size ? RECVX_ROOM_OK :
        fail(error, error_size, "player Common38 source cursor mismatch");
}

int recvx_room_actor_graph_common38(RecvxRoomRuntimeView *room, unsigned slot,
    const unsigned char *instruction, size_t size, size_t *consumed,
    char *error, size_t error_size)
{
    if (consumed) *consumed = 4u;
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (!instruction || size != 10u || instruction[0] != 0x69u || instruction[1] != 38u)
        return fail(error, error_size, "Common38 instruction malformed");
    if (!owner || slot >= room->enemy_pool_count)
        return require_owner(error, error_size, "Common38 source owner required");
    unsigned record = 0;
    for (; record < room->enemy_count; ++record)
        if (room->enemy_pool_slot[record] == slot) break;
    if (record == room->enemy_count || !room->actor_source_valid[record] ||
        !recvx_room_actor_graph_link_parent_valid(room,
            room->actor_source_identity[record], slot) ||
        owner->effect_damage_failed || owner->source.wall_response_pending)
        return require_owner(error, error_size, "Common38 source identity is stale");
    BH_PWORK *actor = &owner->source.actors[slot];
    ML_WORK *model = actor->mlwP;
    const unsigned node = instruction[2];
    if (!source_model_object(owner, model, node))
        return require_owner(error, error_size, "Common38 source geometry required");
    const unsigned char *cursor = instruction + 1;
    source_Common38(&cursor, model->objP[node].pos);
    if (consumed) *consumed = (size_t)(cursor - instruction);
    /* Derive the allocation containing the actual geometry. No owP, model
     * ordinal selection, or active flag is read by the authored writer. */
    if (publish_source_node(room, owner, &model->objP[node], 1u, error, error_size))
        return RECVX_ROOM_REQUIRED;
    return cursor == instruction + size ? RECVX_ROOM_OK :
        fail(error, error_size, "Common38 source cursor mismatch");
}

typedef struct EnemyAngleWrite {
    RecvxActorGraphRoomOwner *owner;
    BH_PWORK *actor;
    unsigned node;
} EnemyAngleWrite;

static int enemy_angle_write_node(void *context, int **angles)
{
    EnemyAngleWrite *write = context;
    if (!angles || !source_model_object(write->owner, write->actor->mlwP, write->node)) return -2;
    *angles = write->actor->mlwP->objP[write->node].ang;
    return 0;
}

int recvx_room_actor_graph_enemy_angles(RecvxRoomRuntimeView *room, unsigned slot,
    const unsigned char signs[3], const unsigned char *instruction, size_t size,
    size_t *consumed, char *error, size_t error_size)
{
    if (consumed) *consumed = 2u;
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (!instruction || !signs || size != 6u || instruction[0] != 0x69u ||
        (instruction[1] != 15u && instruction[1] != 16u))
        return fail(error, error_size, "enemy Common15/16 malformed");
    if (!owner || slot >= room->enemy_pool_count)
        return require_owner(error, error_size, "enemy Common15/16 source owner required");
    unsigned record = 0;
    for (; record < room->enemy_count; ++record)
        if (room->enemy_pool_slot[record] == slot) break;
    if (record == room->enemy_count || !room->actor_source_valid[record] ||
        !recvx_room_actor_graph_link_parent_valid(room,
            room->actor_source_identity[record], slot) ||
        owner->effect_damage_failed || owner->source.wall_response_pending)
        return require_owner(error, error_size, "enemy Common15/16 identity is stale");
    BH_PWORK *actor = &owner->source.actors[slot];
    const unsigned node = instruction[1] == 15u ? 0u : 1u;
    EnemyAngleWrite write = {owner, actor, node};
    const unsigned char *cursor = instruction + 1;
    int result = 0;
    if (instruction[1] == 15u) {
        int *angles[3] = {&actor->ax, &actor->ay, &actor->az};
        int *previous[3] = {&actor->axb, &actor->ayb, &actor->azb};
        result = source_ReachedCommon15(&cursor, angles, previous, signs,
            enemy_angle_write_node, &write);
        room->enemy_state[slot].angles[0] = actor->ax;
        room->enemy_state[slot].angles[1] = actor->ay;
        room->enemy_state[slot].angles[2] = actor->az;
        room->actor_state[slot].previous_angles[0] = actor->axb;
        room->actor_state[slot].previous_angles[1] = actor->ayb;
        room->actor_state[slot].previous_angles[2] = actor->azb;
    } else {
        int *angles = NULL;
        result = enemy_angle_write_node(&write, &angles);
        if (!result) source_Common16(&cursor, angles);
    }
    if (consumed) *consumed = result && instruction[1] == 16u ? 2u : (size_t)(cursor - instruction);
    if (result)
        return require_owner(error, error_size, "enemy Common15/16 geometry required after source prefix");
    ML_WORK *model = actor->mlwP;
    if (publish_source_node(room, owner, &model->objP[node], 2u, error, error_size))
        return RECVX_ROOM_REQUIRED;
    return cursor == instruction + size ? RECVX_ROOM_OK :
        fail(error, error_size, "enemy Common15/16 source cursor mismatch");
}

typedef struct PlayerAngleWrite {
    RecvxActorGraphRoomOwner *owner;
    const RecvxRoomActorState *player;
    RecvxRoomObjectPose *pose;
    unsigned count, node;
} PlayerAngleWrite;

static int player_angle_write_node(void *context, int **angles)
{
    PlayerAngleWrite *write = context;
    RecvxActorGraphRoomOwner *owner = write->owner;
    const ML_WORK *model = owner->source.player.mlwP;
    if (!angles || !write->pose || write->player->model_number != 0 ||
        write->count != owner->player_node_count || write->node >= write->count ||
        model != &owner->source.player.mdl[0] || model->objP != owner->player_nodes ||
        !source_model_object(owner, model, write->node)) return -2;
    *angles = model->objP[write->node].ang;
    return 0;
}

int recvx_room_actor_graph_common_angles_reached(RecvxRoomRuntimeView *room, unsigned kind,
    unsigned index, RecvxRoomActorState *player, RecvxRoomEntityState *player_entity,
    RecvxRoomObjectPose *player_pose, unsigned player_count, const unsigned char signs[3],
    const unsigned char *instruction, size_t *consumed, char *error, size_t error_size)
{
    if (consumed) *consumed = 2u;
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (!instruction || !signs || instruction[0] != 0x69u ||
        (instruction[1] != 15u && instruction[1] != 16u))
        return fail(error, error_size, "Common15/16 instruction malformed");
    if (recvx_room_actor_graph_validate(room, owner, error, error_size))
        return require_owner(error, error_size, "Common15/16 source owner stale");
    if (kind == 1u)
        return recvx_room_actor_graph_enemy_angles(room, index, signs, instruction,
            6u, consumed, error, error_size);
    if (kind != 0u || !player || !player_entity || !owner->player_bound)
        return require_owner(error, error_size, "Common15/16 player scalar owner required");
    BH_PWORK *actor = &owner->source.player;
    const unsigned node = instruction[1] == 15u ? 0u : 1u;
    PlayerAngleWrite write = {owner, player, player_pose, player_count, node};
    const unsigned char *cursor = instruction + 1;
    int result;
    if (instruction[1] == 15u) {
        int *angles[3] = {&actor->ax, &actor->ay, &actor->az};
        int *previous[3] = {&actor->axb, &actor->ayb, &actor->azb};
        result = source_ReachedCommon15(&cursor, angles, previous, signs,
            player_angle_write_node, &write);
        player_entity->angles[0] = actor->ax; player_entity->angles[1] = actor->ay;
        player_entity->angles[2] = actor->az;
        player->previous_angles[0] = actor->axb; player->previous_angles[1] = actor->ayb;
        player->previous_angles[2] = actor->azb;
    } else {
        int *angles = NULL;
        result = player_angle_write_node(&write, &angles);
        if (!result) source_Common16(&cursor, angles);
    }
    if (consumed) *consumed = result && instruction[1] == 16u ? 2u : (size_t)(cursor - instruction);
    if (result)
        return require_owner(error, error_size, "Common15/16 player geometry required after source prefix");
    memcpy(player_pose[node].angles, actor->mlwP->objP[node].ang, 12);
    return cursor == instruction + 6 ? RECVX_ROOM_OK :
        fail(error, error_size, "Common15/16 source cursor mismatch");
}

int recvx_room_actor_graph_common_angles(RecvxRoomRuntimeView *room, unsigned kind,
    unsigned index, RecvxRoomActorState *player, RecvxRoomEntityState *player_entity,
    RecvxRoomObjectPose *player_pose, unsigned player_count, const unsigned char signs[3],
    const unsigned char *instruction, char *error, size_t error_size)
{
    return recvx_room_actor_graph_common_angles_reached(room, kind, index, player,
        player_entity, player_pose, player_count, signs, instruction, NULL, error, error_size);
}

/* Native player motion/stand transactions still own their sampling. Bridge only
 * their accepted model publication; never rebind the whole player or evaluate twice.
 * publish=0 authenticates the destination before the transaction can commit. */
int recvx_room_actor_graph_player_model_publish(RecvxRoomRuntimeView *room,
    const RecvxRoomObjectPose *pose, const RecvxRoomObjectWork *work, unsigned count,
    const RecvxRoomEntityState *entity, int publish, char *error, size_t error_size)
{
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (!room || !pose || !work || !entity) return RECVX_ROOM_BAD_ARGUMENT;
    if (!owner) return RECVX_ROOM_OK; /* Independent native caller before attach. */
    if (recvx_room_actor_graph_validate(room, owner, error, error_size))
        return RECVX_ROOM_REQUIRED;
    if (!owner->player_bound) return RECVX_ROOM_OK; /* First bind imports this model. */
    BH_PWORK *player = &owner->source.player;
    if (owner->player_event_model_pose || !count || count > 256u ||
        count != owner->player_node_count || player->mlwP != &player->mdl[0] ||
        player->mlwP->objP != owner->player_nodes ||
        player->mlwP->owP != owner->player_model_work || player->mlwP->obj_num != count ||
        !owner->player_nodes || !owner->player_model_work || !source_model_matrix(owner, player))
        return require_owner(error, error_size, "player.model.publication: source descriptor required");
    if (!publish) return RECVX_ROOM_OK;
    memcpy(player->mtx[0], entity->matrix, 64);
    publish_player_pose(owner, pose, work);
    return RECVX_ROOM_OK;
}

/* One bound source stand owner serves active callbacks and Event. The native
 * views borrow its scalar/model fields; reached writes publish on any result. */
static int player_stand_bound(RecvxRoomRuntimeView *room,
    RecvxActorGraphRoomOwner *owner, RecvxPlayerResource *resource,
    RecvxRoomActorState *actor, RecvxRoomEntityState *entity,
    RecvxPlayerActionWork *action, uint32_t *status,
    unsigned char *workspace, size_t workspace_size, char *error, size_t error_size)
{
    BH_PWORK *player = &owner->source.player;
    if (!workspace || workspace_size < 84u || workspace != player->exp0 ||
        workspace != (unsigned char *)owner->player_expansion || !resource->model_count)
        return require_owner(error, error_size, "player.stand.active-workspace-owner");
    const RecvxRoomMotionBank *current = player_bank_projection(owner, player->mnwP);
    const RecvxRoomMotionBank *previous = player_bank_projection(owner, player->mnwPb);
    if (!current || !previous || !player->mnwPb || player->mdl_no != 0u || owner->player_event_model_pose)
        return require_owner(error, error_size, "player.stand.existing-previous-bank");
    RecvxPlayerModel *body = &resource->models[0];
    const unsigned count = body->model.object_count;
    if (!body->pose || !body->work || !owner->player_nodes || !owner->player_model_work ||
        !count || count > 256u || count != owner->player_node_count ||
        player->mlwP != &player->mdl[0] || player->mlwP->objP != owner->player_nodes ||
        player->mlwP->owP != owner->player_model_work || player->mlwP->obj_num != count ||
        !source_model_matrix(owner, player))
        return require_owner(error, error_size, "player.stand.active-model-owner");
    /* Import only call-local views of the authoritative source, preserving
     * native-only actor fields and hierarchy topology. No controller ticks. */
    memcpy(actor->mode, &player->mode0, 4);
    actor->model_number = 0;
    actor->motion_bank = current; actor->previous_motion_bank = previous;
    actor->motion_number = player->mtn_no; actor->frame = player->frm_no;
    actor->motion_mode = player->mtn_md; actor->motion_add = player->mtn_add;
    actor->frame_mode = player->frm_mode; actor->motion_attributes = player->mtn_attr;
    actor->interpolation_rate = player->hokan_rate;
    actor->interpolation_count = player->hokan_count;
    project_source_entity(player, entity);
    action->flags = player->flg; action->status = *status = player->stflg;
    for (unsigned i = 0; i < count; ++i) {
        memcpy(body->pose[i].position, owner->player_nodes[i].pos, 12);
        memcpy(body->pose[i].angles, owner->player_nodes[i].ang, 12);
        body->work[i].flags = owner->player_model_work[i].flg;
        memcpy(body->work[i].matrix, owner->player_model_work[i].mtx, 64);
    }
    const int result = recvx_player_stand_live(resource, actor, entity, action,
        previous, player->hp, &player->flg, &player->stflg, workspace, workspace_size,
        error, error_size);
    /* The complete live body retains scalar/pose prefixes on late refusal.
     * Its bank assignment can only select the already owned mnwPb bridge. */
    memcpy(&player->mode0, actor->mode, 4);
    player->mtn_no = actor->motion_number; player->frm_no = actor->frame;
    player->hokan_rate = actor->interpolation_rate;
    player->hokan_count = actor->interpolation_count;
    player->frm_mode = actor->frame_mode; player->mtn_attr = actor->motion_attributes;
    if (actor->motion_bank == previous) {
        player->mnwP = player->mnwPb;
        owner->source.player_motion_count = previous->slot_count;
    }
    *status = player->stflg;
    const int published = recvx_room_actor_graph_player_model_publish(room, body->pose,
        body->work, count, entity, 1, result ? NULL : error, result ? 0u : error_size);
    return result ? result : published;
}

int recvx_room_actor_graph_player_stand_active(RecvxRoomRuntimeView *room,
    RecvxPlayerResource *resource, RecvxRoomActorState *actor,
    RecvxRoomEntityState *entity, RecvxPlayerActionWork *action,
    uint32_t *status, unsigned char *workspace, size_t workspace_size,
    char *error, size_t error_size)
{
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (!resource || !actor || !entity || !action || !status ||
        recvx_room_actor_graph_validate(room, owner, error, error_size) ||
        !owner->source.entered || recvx_actor_source_active != &owner->source ||
        !owner->player_bound)
        return require_owner(error, error_size, "player.stand.active-source-owner");
    return player_stand_bound(room,owner,resource,actor,entity,action,status,
        workspace,workspace_size,error,error_size);
}

/* Event runs between source controllers. Borrow existing player fields without
 * entering a controller or rebuilding the current/previous motion bridges. */
int recvx_room_actor_graph_player_stand_event(RecvxRoomRuntimeView *room,
    RecvxPlayerResource *resource, RecvxRoomActorState *actor,
    RecvxRoomEntityState *entity, RecvxPlayerActionWork *action,
    const RecvxRoomMotionBank *saved_bank, int32_t hp, uint32_t *flags,
    uint32_t *status, unsigned char *workspace, size_t workspace_size,
    char *error, size_t error_size)
{
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (!room || !resource || !actor || !entity || !action || !flags || !status ||
        recvx_actor_source_active || (owner && owner->source.entered))
        return require_owner(error,error_size,"player.stand.event-source-scope");
    if (owner && recvx_room_actor_graph_validate(room,owner,error,error_size))
        return RECVX_ROOM_REQUIRED;
    if (!owner || !owner->player_bound)
        return recvx_player_stand_live(resource,actor,entity,action,saved_bank,hp,
            flags,status,workspace,workspace_size,error,error_size);
    /* These scalars still accept Monitor/Event writes between source entries.
     * Import them once before stand; active callbacks already own source fields.
     * In particular, a preceding ordinary InitModel may have changed *status. */
    owner->source.player.flg=*flags;
    owner->source.player.stflg=*status;
    owner->source.player.hp=hp;
    const int result=player_stand_bound(room,owner,resource,actor,entity,action,status,
        workspace,workspace_size,error,error_size);
    *flags=owner->source.player.flg;
    *status=owner->source.player.stflg;
    return result;
}

int recvx_room_actor_graph_player_motion_sample(RecvxRoomRuntimeView *room,
    RecvxRoomActorState *actor, RecvxRoomObjectPose *pose, unsigned count,
    char *error, size_t error_size)
{
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (!actor || recvx_room_actor_graph_validate(room, owner, error, error_size) ||
        !owner->player_bound)
        return require_owner(error, error_size, "player.event-motion: source owner required");
    /* Resolve an existing bridge by identity. Rebuilding here could retire a
     * bank still borrowed by mnwPb or the continuous reaction controller. */
    const RecvxRoomMotionBank *bank = actor->motion_bank;
    const int room_bank = bank && bank == room->motion.room_bank;
    MN_WORK *motion = NULL;
    if (room_bank) motion = owner->source_room_motion;
    else if (bank && bank == owner->player_motion_bank) motion = owner->player_motion;
    else if (bank && bank == owner->player_previous_motion_bank) motion = owner->player_previous_motion;
    else if (bank && bank == owner->player_reset_motion_bank) motion = owner->player_reset_motion;
    else if (bank) {
        for (unsigned i = 0; i < RECVX_ROOM_RUNTIME_MAX_ENEMIES; ++i)
            if (bank == owner->enemy_motion_banks[i]) { motion = owner->enemy_motions[i]; break; }
    }
    if (!motion || bank->slot_count > RECVX_ROOM_MOTION_SLOTS)
        return require_owner(error, error_size, "player.event-motion: existing bank bridge required");
    BH_PWORK *player = &owner->source.player;
    player->mnwP = motion;
    /* bhSetRoomMtn zeroes all 512 entries before loading the disk records.
     * Common34 control0 can sample the retained motion number before mode7
     * selects its new clip. bhSetMotion returns normally for an empty entry. */
    owner->source.player_motion_count = room_bank ? RECVX_ROOM_MOTION_SLOTS : bank->slot_count;
    player->mtn_no = actor->motion_number; player->frm_no = actor->frame;
    player->frm_mode = actor->frame_mode; player->hokan_count = actor->interpolation_count;
    player->hokan_rate = actor->interpolation_rate; player->mtn_attr = actor->motion_attributes;
    const int result = recvx_actor_source_player_event_motion(&owner->source);
    /* Motion samplers can write earlier locals before a later source refusal.
     * Retain those writes without calculating root/tree or importing O_WORK. */
    actor->frame = player->frm_no; actor->frame_mode = player->frm_mode;
    actor->interpolation_count = player->hokan_count;
    actor->motion_attributes = player->mtn_attr;
    if (!pose || count != owner->player_node_count)
        return require_owner(error, error_size, "player.event-motion: pose projection required after source prefix");
    for (unsigned i = 0; i < count; ++i) {
        memcpy(pose[i].position, owner->player_nodes[i].pos, 12);
        memcpy(pose[i].angles, owner->player_nodes[i].ang, 12);
    }
    return result ? require_owner(error, error_size, owner->source.failure ?
        owner->source.failure : "player.event-motion: source sampler refused") : RECVX_ROOM_OK;
}

unsigned char *recvx_room_actor_graph_player_event_head(RecvxRoomRuntimeView *room,
    const unsigned char *expected)
{
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (!owner || !owner->attached || owner->room_binding != room ||
        !owner->room_generation || room->actor_graph_generation != owner->room_generation ||
        owner->source.room_generation != owner->room_generation || owner->source.entered ||
        !expected || ((uintptr_t)expected % sizeof(uint32_t)) ||
        owner->player_head_workspace != expected || owner->source.player.exp1 != expected)
        return NULL;
    return owner->source.player.exp1;
}

int recvx_room_actor_graph_player_flags_publish(RecvxRoomRuntimeView *room, uint32_t flags)
{
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (!owner) return RECVX_ROOM_OK;
    if (recvx_room_actor_graph_validate(room, owner, NULL, 0)) return RECVX_ROOM_REQUIRED;
    /* Initial entry imports the same native flags on its first complete bind. */
    if (owner->player_bound) owner->source.player.flg = flags;
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_player_calc_model(RecvxRoomRuntimeView *room,
    RecvxRoomObjectPose *pose, unsigned count, RecvxRoomEntityState *entity,
    char *error, size_t error_size)
{
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (!entity || recvx_room_actor_graph_validate(room, owner, error, error_size) ||
        !owner->player_bound || owner->player_event_model_pose)
        return require_owner(error, error_size, "Common47 player source owner required");
    /* Hierarchy admission belongs to the tree service, after source root writes. */
    owner->player_event_model_pose = pose && count == owner->player_node_count ? pose : NULL;
    const int result = recvx_actor_source_player_event_model(&owner->source);
    owner->player_event_model_pose = NULL;
    if (source_model_matrix(owner, &owner->source.player))
        memcpy(entity->matrix, owner->source.player.mtx[0], sizeof(entity->matrix));
    if (!pose || count != owner->player_node_count || !room->player_model_work ||
        room->player_model_work_count != count)
        return require_owner(error, error_size, "Common47 player model projection required");
    /* Publish accepted O_WORK even if the original tree rejected a later node. */
    for (unsigned i = 0; i < count; ++i) {
        memcpy(pose[i].position, owner->player_nodes[i].pos, 12);
        memcpy(pose[i].angles, owner->player_nodes[i].ang, 12);
        room->player_model_work[i].flags = owner->player_model_work[i].flg;
        memcpy(room->player_model_work[i].matrix, owner->player_model_work[i].mtx, 64);
    }
    if (result)
        return require_owner(error, error_size, owner->source.failure ?
            owner->source.failure : "Common47 player source model required");
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_draw_model(RecvxRoomRuntimeView *room,unsigned slot,
    unsigned state_flags,int enemy_object,char *error,size_t error_size)
{
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!owner || !owner->attached || room->actor_graph_generation!=owner->room_generation ||
       !owner->room_generation || owner->source.room_generation!=owner->room_generation ||
       slot>=owner->source.system.ewk_n || slot>=128u || owner->effect_damage_failed ||
       owner->motion_init_failed || owner->source.wall_response_pending)
        return require_owner(error,error_size,"enemy.draw.current-room-owner");
    int evaluated=0;
    const int result=recvx_actor_source_draw_model(&owner->source,slot,state_flags,enemy_object,&evaluated);
    if(slot<128u && source_model_matrix(owner,&owner->source.actors[slot]))
        memcpy(room->enemy_state[slot].matrix,owner->source.actors[slot].mtx[0],
            sizeof(room->enemy_state[slot].matrix));
    if(result) {
        if(evaluated)owner->source.draw_model_prefix_failed=1;
        return require_owner(error,error_size,owner->source.failure?
            owner->source.failure:"enemy.draw.source-model");
    }
    if(!evaluated)return RECVX_ROOM_OK;
    const BH_PWORK *actor=&owner->source.actors[slot];
    unsigned donor,baby_ordinal;
    const int borrowed=giant_spider_baby_model(owner,slot,&donor,&baby_ordinal);
    if(borrowed<0) {
        owner->source.draw_model_prefix_failed=1;
        return require_owner(error,error_size,"giant-spider.baby-draw-model");
    }
    if(borrowed) {
        for(unsigned node=0;node<2u;++node) {
            RecvxRoomObjectWork *work=&owner->giant_spider_baby_draw[slot].work[node];
            work->flags=actor->mlwP->owP[node].flg;
            memcpy(work->matrix,actor->mlwP->owP[node].mtx,sizeof(work->matrix));
            owner->giant_spider_baby_draw[slot].flags[node]=actor->mlwP->objP[node].evalflags;
        }
        owner->giant_spider_baby_draw[slot].donor=donor;
        owner->giant_spider_baby_draw[slot].ordinal=baby_ordinal;
        owner->giant_spider_baby_draw[slot].donor_epoch=owner->source.slot_generation[donor];
        owner->giant_spider_baby_draw[slot].epoch=owner->source.slot_generation[slot];
        return RECVX_ROOM_OK;
    }
    if(actor->id==27u) {
        const int egg=egg_model_ordinal(owner,owner->source.actors[slot].mlwP);
        if(egg<0)return RECVX_ROOM_REQUIRED;
        const unsigned ordinal=6u+(unsigned)egg;
        const RecvxPlayerModel *native=&owner->player_texture_resource->models[ordinal];
        if(native->model.object_count>5u)return RECVX_ROOM_REQUIRED;
        memcpy(owner->egg_draw[slot].pose,native->pose,native->model.object_count*sizeof(*native->pose));
        memcpy(owner->egg_draw[slot].work,native->work,native->model.object_count*sizeof(*native->work));
        owner->egg_draw[slot].ordinal=ordinal;owner->egg_draw[slot].epoch=owner->source.slot_generation[slot];
        return RECVX_ROOM_OK;
    }
    owner->source.draw_model_prefix_failed=1;
    const int projection=project_source_model_work(room,owner,slot,error,error_size);
    if(!projection)owner->source.draw_model_prefix_failed=0;
    return projection;
}

int recvx_room_actor_graph_calc_model(RecvxRoomRuntimeView *room, unsigned slot,
    char *error, size_t error_size)
{
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (!owner || slot >= room->enemy_pool_count)
        return require_owner(error, error_size, "Common47 source allocation required");
    unsigned record = 0;
    for (; record < room->enemy_count; ++record)
        if (room->enemy_pool_slot[record] == slot) break;
    if (record == room->enemy_count || !room->actor_source_valid[record] ||
        !recvx_room_actor_graph_link_parent_valid(room,
            room->actor_source_identity[record], slot))
        return require_owner(error, error_size, "Common47 source identity is stale");
    if (owner->effect_damage_failed || owner->source.wall_response_pending)
        return require_owner(error, error_size, "Common47 previous source failure requires retirement");
    const RecvxActorSourceRef ref = {room->actor_source_identity[record].room_generation,
        room->actor_source_identity[record].slot_generation, slot};
    const int result = recvx_actor_source_event_model(&owner->source, ref);
    BH_PWORK *actor = &owner->source.actors[slot];
    /* Even a late tree refusal retains the root accepted by the source. */
    if (source_model_matrix(owner, actor))
        memcpy(room->enemy_state[slot].matrix, actor->mtx[0],
            sizeof(room->enemy_state[slot].matrix));
    if (result)
        return require_owner(error, error_size, owner->source.failure ?
            owner->source.failure : "Common47 source model required");
    return project_source_model_work(room, owner, slot, error, error_size);
}

int recvx_room_actor_graph_event_model(RecvxRoomRuntimeView *room, unsigned slot,
    char *error, size_t error_size)
{
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (recvx_room_actor_graph_validate(room, owner, error, error_size) ||
        slot >= room->enemy_pool_count)
        return require_owner(error, error_size, "event model source owner is stale");
    for (unsigned record = 0; record < room->enemy_count; ++record) {
        if (room->enemy_pool_slot[record] != slot) continue;
        const unsigned ordinal = room->actor_state[slot].model_number;
        if (ordinal >= room->enemy_models[record].model_count)
            return require_owner(error, error_size, "event model index is stale");
        const RecvxRoomEnemyModel *model = &room->enemy_models[record].models[ordinal];
        RecvxRoomObjectPose *pose; RecvxRoomObjectWork *work; unsigned count;
        if (active_model_view(model, &pose, &work, &count, error, error_size) ||
            count != owner->model_node_counts[slot][ordinal] ||
            !owner->model_nodes[slot][ordinal] || !owner->model_poses[slot][ordinal] ||
            !owner->model_works[slot][ordinal])
            return require_owner(error, error_size, "event model tree binding is stale");
        /* Event's remaining bounded model adapters operate on the draw view.
         * Commit those writes before the next original bhSubpl/bhCalcModel;
         * otherwise project_frame resurrects the pre-event bind pose. */
        for (unsigned node = 0; node < count; ++node) {
            memcpy(owner->model_nodes[slot][ordinal][node].pos, pose[node].position, 12);
            memcpy(owner->model_nodes[slot][ordinal][node].ang, pose[node].angles, 12);
            owner->model_poses[slot][ordinal][node] = pose[node];
            owner->model_works[slot][ordinal][node].flg = work[node].flags;
            memcpy(owner->model_works[slot][ordinal][node].mtx, work[node].matrix, 64);
        }
        memcpy(owner->source.actors[slot].mtx[0], room->enemy_state[slot].matrix, 64);
        if (model->skin && model->skinned_vertices &&
            recvx_room_skin_evaluate(model->skin,
                model->mask_control && model->mask_control->initialized ?
                    model->face_vertices : model->skin_vertices,
                pose, work, count, model->mask_control && model->mask_control->initialized,
                room->enemy_state[slot].position, model->skinned_vertices,
                model->skin->vertex_count, error, error_size))
            return RECVX_ROOM_REQUIRED;
        if (model->skin && model->skinned_vertices)
            memcpy(room->enemy_models[record].models[ordinal].skinned_origin,
                room->enemy_state[slot].position, sizeof(model->skinned_origin));
        return RECVX_ROOM_OK;
    }
    return require_owner(error, error_size, "event model record is missing");
}

int recvx_room_actor_graph_hair_parent_flags2(const RecvxRoomRuntimeView *room,
    RecvxRoomActorSourceIdentity identity, uint32_t *flags2,
    char *error, size_t error_size)
{
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (!flags2 || !recvx_room_actor_graph_link_parent_valid(room,identity,identity.slot))
        return require_owner(error, error_size, "hair flags2 source parent is stale");
    BH_PWORK *parent = &owner->source.actors[identity.slot];
    *flags2 = parent->flg2;
    parent->flg2 &= ~2u;
    owner->room_binding->actor_state[identity.slot].flags2 = parent->flg2;
    return RECVX_ROOM_OK;
}

/* Called only after InitModelSet has borrowed and hidden this record.
 * The original Enemy pass skips hidden actors, including the next tick. */
void recvx_room_actor_graph_enemy_hidden(RecvxRoomRuntimeView *room,unsigned record)
{
    if(!room || record>=room->enemy_count || record>=RECVX_ROOM_RUNTIME_MAX_ENEMIES)return;
    RecvxActorGraphRoomOwner *owner=room->actor_graph_owner;
    const unsigned slot=room->enemy_pool_slot[record];
    if(!recvx_room_actor_graph_link_parent_valid(room,room->actor_source_identity[record],slot))return;
    BH_PWORK *work=&owner->source.actors[slot];
    if(work->id!=17u || !(work->stflg&0x1000000u))return;
    recvx_steve_end_pursuit(&owner->source,slot);
    room->enemy_state[slot].angles[0]=work->ax;
}

/* Only the original reached field is borrowed. No model evaluation or active
 * gate is needed to hide/show an allocated source work. All pointers are local
 * to the one Event call; its completion publishes just the accepted fields. */
int recvx_room_actor_graph_event_model_field(RecvxRoomRuntimeView *room,
    unsigned kind, unsigned index, unsigned field, uint32_t **value,
    uint32_t **view, uint32_t **witness, char *error, size_t error_size)
{
    if (!value || !view || !witness || kind > 3u || field > 1u ||
        (field && kind != 1u && kind != 2u))
        return fail(error, error_size, "event.model-set.field"), -1;
    *value = NULL; *view = NULL; *witness = NULL;
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    /* Ordinary player status still belongs to the existing player caller. */
    if (kind == 0u && owner && !owner->player_stair_active) return 0;
    if (!room || !owner || !owner->attached || owner->room_binding != room ||
        !owner->room_generation || room->actor_graph_generation != owner->room_generation ||
        owner->source.room_generation != owner->room_generation ||
        owner->effect_damage_failed || owner->motion_init_failed || owner->source.wall_response_pending)
        return require_owner(error, error_size, "event.model-set.room-owner"), -2;
    if (kind == 0u) {
        *value = &owner->source.player.stflg;
    } else if (kind == 1u) {
        if (index >= room->enemy_count || index >= RECVX_ROOM_RUNTIME_MAX_ENEMIES)
            return fail(error, error_size, "event.model-set.enemy-record"), -1;
        if (!room->actor_source_valid[index])
            return require_owner(error, error_size, "event.model-set.enemy-identity"), -2;
        const unsigned slot = room->enemy_pool_slot[index];
        if (!recvx_room_actor_graph_link_parent_valid(room, room->actor_source_identity[index], slot))
            return require_owner(error, error_size, "event.model-set.enemy-identity"), -2;
        BH_PWORK *work = &owner->source.actors[slot];
        *value = field ? &work->flg : &work->stflg;
        *view = field ? &room->enemy_state[slot].flags : &room->enemy_state[slot].status_flags;
    } else if (kind == 2u) {
        if (index >= room->object_count || index >= 128u)
            return fail(error, error_size, "event.model-set.object-record"), -1;
        if (owner->source.system.obwp != owner->source.objects)
            return require_owner(error, error_size, "event.model-set.object-owner"), -2;
        O_WRK *work = &owner->source.objects[index];
        if (index < 4u && work->id != 52u)
            return require_owner(error, error_size, "event.model-set.reserved-owner"), -2;
        *value = field ? &work->flg : &work->stflg;
        *view = field ? &room->object_state[index].flags : &room->object_state[index].status_flags;
        *witness = field ? &owner->wire_projection[index].flags : &owner->wire_projection[index].status_flags;
    } else {
        if (index >= room->item_count || index >= 128u)
            return fail(error, error_size, "event.model-set.item-record"), -1;
        if (!owner->item_scalars_bound || owner->source.system.itwp != owner->source.items)
            return require_owner(error, error_size, "event.model-set.item-owner"), -2;
        *value = &owner->source.items[index].stflg;
        *view = &room->item_state[index].status_flags;
        *witness = &owner->item_wire_projection[index].status_flags;
    }
    /* Acknowledge only a real external write. Repeated source writes must not
     * be replaced by an unchanged room projection from an earlier task. */
    if (*witness) {
        if (**view != **witness) **value = **view;
        **witness = **view;
    }
    return 0;
}

int recvx_room_actor_graph_event_render_set(RecvxRoomRuntimeView *room,
    const unsigned char *instruction, char *error, size_t error_size)
{
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!instruction || instruction[0]!=0xa5)
        return fail(error,error_size,"enemy render instruction malformed");
    if(recvx_room_actor_graph_validate(room,owner,error,error_size))
        return require_owner(error,error_size,"enemy render source owner stale");
    const unsigned record=instruction[1];
    if(record>=room->enemy_count || !room->actor_source_valid[record])
        return fail(error,error_size,"enemy render record invalid");
    const unsigned slot=room->enemy_pool_slot[record];
    BH_PWORK *work=recvx_room_actor_graph_resolve(room,owner,room->actor_source_identity[record]);
    if(!work || slot>=room->enemy_pool_count || room->actor_source_identity[record].slot!=slot)
        return require_owner(error,error_size,"enemy render identity stale");
    const unsigned char *cursor=instruction;
    source_bhEneRenderSet(&cursor,&work->mdflg);
    room->enemy_state[slot].model_flags=work->mdflg;
    fprintf(stderr,"Event enemy render: record=%u slot=%u id=%u value=%u model_flags=0x%08x generation=%llu owner=live-source\n",
        record,slot,work->id,instruction[2],work->mdflg,(unsigned long long)owner->room_generation);
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_event_shadow_switch(RecvxRoomRuntimeView *room,
    const unsigned char *instruction, uint32_t *player_status,
    char *error, size_t error_size)
{
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!instruction || instruction[0]!=0x7e || instruction[1]>2)
        return fail(error,error_size,"shadow-switch source instruction malformed");
    if(recvx_room_actor_graph_validate(room,owner,error,error_size))
        return require_owner(error,error_size,"shadow-switch source owner stale");
    const unsigned kind=instruction[1],index=instruction[2];
    uint32_t *status=NULL,*view=NULL;
    if(kind==0) {
        if(!player_status)return require_owner(error,error_size,"shadow-switch player storage required");
        status=owner->player_stair_active?&owner->source.player.stflg:player_status;
        view=player_status;
    } else if(kind==1) {
        if(index>=room->enemy_count)return fail(error,error_size,"shadow-switch enemy record invalid");
        const unsigned slot=room->enemy_pool_slot[index];
        if(slot>=room->enemy_pool_count || !room->actor_source_valid[index] ||
            room->actor_source_identity[index].slot!=slot)
            return require_owner(error,error_size,"shadow-switch enemy identity required");
        BH_PWORK *work=recvx_room_actor_graph_resolve(room,owner,room->actor_source_identity[index]);
        if(!work)return require_owner(error,error_size,"shadow-switch enemy identity stale");
        status=&work->stflg;view=&room->enemy_state[slot].status_flags;
    } else {
        if(index>=room->object_count || index>=128u)
            return fail(error,error_size,"shadow-switch object record invalid");
        O_WRK *work=&owner->source.objects[index];
        if(work->id!=52u)return require_owner(error,error_size,"shadow-switch source object required");
        status=&work->stflg;view=&room->object_state[index].status_flags;
    }
    const unsigned char *cursor=instruction;
    source_bhKageSwSet(&cursor,status);
    *view=*status;
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_event_object_aspect_speed(RecvxRoomRuntimeView *room,
    unsigned index, unsigned value)
{
    if (value > UINT8_MAX) return -1;
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (!owner || !owner->attached || owner->room_binding != room ||
        !owner->room_generation || room->actor_graph_generation != owner->room_generation ||
        owner->source.room_generation != owner->room_generation ||
        owner->source.system.obwp != owner->source.objects)
        return -2;
    if (index >= room->object_count ||
        index >= sizeof(owner->source.objects) / sizeof(owner->source.objects[0]))
        return -1;
    O_WRK *work = &owner->source.objects[index];
    if (index < 4u && work->id != 52u) return -2;
    work->aspd = (int32_t)value;
    room->object_state[index].aspect_speed = value;
    owner->wire_projection[index].aspect_speed = value;
    return 0;
}

/* Current ordinary controller identity. Resource type remains immutable;
 * source work owns live changes, motion.type is its existing derived view. */
int recvx_room_object_control_type(const RecvxRoomRuntimeView *room,unsigned index,unsigned *type)
{
    if(!room || !type || index<4u || index>=room->object_count ||
       room->object_count>RECVX_ROOM_RUNTIME_MAX_OBJECTS)return RECVX_ROOM_BAD_ARGUMENT;
    const RecvxActorGraphRoomOwner *owner=room->actor_graph_owner;
    if(owner) {
        if(recvx_room_actor_graph_validate(room,owner,NULL,0))return RECVX_ROOM_REQUIRED;
        *type=owner->source.objects[index].type;
    } else {
        if(!room->object_motion_state || index>=room->object_motion_capacity)return RECVX_ROOM_REQUIRED;
        *type=room->object_motion_state[index].type;
    }
    return RECVX_ROOM_OK;
}

int recvx_room_object_special_light(const RecvxRoomRuntimeView *room,unsigned index,
    RecvxRoomLightView *light)
{
    if(!room || !light || index<4u || index>=room->object_count ||
       room->object_count>RECVX_ROOM_RUNTIME_MAX_OBJECTS)return RECVX_ROOM_BAD_ARGUMENT;
    int32_t selector=0;
    const RecvxActorGraphRoomOwner *owner=room->actor_graph_owner;
    if(owner) {
        if(recvx_room_actor_graph_validate(room,owner,NULL,0))return RECVX_ROOM_REQUIRED;
        selector=owner->source.objects[index].aspd;
    } else memcpy(&selector,&room->object_state[index].aspect_speed,sizeof(selector));
    if(room->light_count>RECVX_ROOM_RUNTIME_MAX_LIGHTS || selector<0 ||
       (unsigned)selector>=room->light_count)return RECVX_ROOM_REQUIRED;
    *light=room->lights[selector];
    return RECVX_ROOM_OK;
}

/* Current adopted presentation grouping, not source enqueue provenance.
 * Count/freeze/three stored32 arrays remain a separate caller contract. */
int recvx_room_object_draw_group(const RecvxRoomRuntimeView *room,unsigned index,unsigned *group)
{
    unsigned type;
    if(!group)return RECVX_ROOM_BAD_ARGUMENT;
    const int result=recvx_room_object_control_type(room,index,&type);
    if(result)return result;
    const RecvxActorGraphRoomOwner *owner=room->actor_graph_owner;
    const unsigned id=owner?owner->source.objects[index].id:room->objects[index].id;
    const int special=owner?owner->source.objects[index].aspd!=0:
        room->object_state[index].aspect_speed!=0u;
    *group=id>=1000u?1u:(type==5u && special?2u:0u);
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_event_type(RecvxRoomRuntimeView *room, unsigned kind,
    unsigned index, RecvxRoomActorState *player, RecvxEffectInstancePool *effects,
    const unsigned char *instruction, size_t size, char *error, size_t error_size)
{
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!instruction || size<4 || instruction[0]!=0x69 || instruction[1]!=50)
        return fail(error,error_size,"Common50 instruction malformed");
    if(recvx_room_actor_graph_validate(room,owner,error,error_size))
        return require_owner(error,error_size,"Common50 source owner stale");
    uint16_t *type=NULL,*view=NULL;
    if(kind==0) {
        if(!player || !owner->player_bound)
            return require_owner(error,error_size,"Common50 player source work required");
        type=&owner->source.player.type;
        view=&player->type;
    } else if(kind==1) {
        if(index>=room->enemy_pool_count)return fail(error,error_size,"Common50 enemy index invalid");
        unsigned record=0;
        for(;record<room->enemy_count;++record)if(room->enemy_pool_slot[record]==index)break;
        if(record==room->enemy_count || !room->actor_source_valid[record])
            return require_owner(error,error_size,"Common50 enemy identity missing");
        BH_PWORK *work=recvx_room_actor_graph_resolve(room,owner,room->actor_source_identity[record]);
        if(!work || room->actor_source_identity[record].slot!=index)
            return require_owner(error,error_size,"Common50 enemy identity stale");
        type=&work->type;view=&room->actor_state[index].type;
    } else if(kind==2) {
        if(index>=room->object_count || index>=128u)return fail(error,error_size,"Common50 object index invalid");
        if((index<4u && owner->source.objects[index].id!=52u) || !room->object_motion_state ||
            index>=room->object_motion_capacity)
            return require_owner(error,error_size,"Common50 source object owner required");
        type=&owner->source.objects[index].type;view=&room->object_motion_state[index].type;
    } else if(kind==4) {
        if(index>=room->effect_count)return fail(error,error_size,"Common50 effect record invalid");
        const int slot=room->effects[index].slot;
        if(slot<0 || slot>=512)return fail(error,error_size,"Common50 effect slot invalid");
        RecvxEffectInstancePool *pool=owner->source.effect_pool;
        if(!pool || pool!=effects || pool->actor_slot_owner!=&owner->source ||
            pool->actor_slot_generation!=owner->room_generation)
            return require_owner(error,error_size,"Common50 source effect pool stale");
        RecvxEffectInstance *effect=&pool->instances[slot];
        O_WRK *work=&owner->source.effects[slot];
        if(!(work->flg&3u) || work->id!=effect->id ||
            (effect->native_owner!=RECVX_EFFECT_NATIVE_OWNER_ACTOR &&
             effect->native_owner!=RECVX_EFFECT_NATIVE_OWNER_SOURCE_FIRE))
            return require_owner(error,error_size,"Common50 source effect identity stale");
        type=&work->type;view=&effect->type;
    } else return require_owner(error,error_size,"Common50 source work kind required");
    const unsigned char *cursor=instruction+1;
    source_Common50(&cursor,type);
    *view=*type;
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_bind_table_effects(RecvxRoomRuntimeView *room,
    RecvxEffectInstancePool *effects,char *error,size_t error_size)
{
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(recvx_room_actor_graph_validate(room,owner,error,error_size) || !effects || !room->effects_bound ||
       room->effect_count>sizeof(room->effects)/sizeof(room->effects[0]))
        return require_owner(error,error_size,"effect.table.room-owner");
    for(unsigned i=0;i<room->effect_count;++i) {
        const RecvxRoomEffectRecord *record=&room->effects[i];
        /* FinishRoom created the table before the source actor graph existed.
         * Capture the original ene[] allocation once at attachment, including
         * dormant effects, so later wake/disable cannot silently rebind it. */
        if(record->slot<0 || (unsigned)record->slot>=RECVX_EFFECT_INSTANCE_CAPACITY)
            return require_owner(error,error_size,"effect.table.link-slot");
        RecvxEffectInstance *effect=&effects->instances[record->slot];
        if(effect->native_owner==RECVX_EFFECT_NATIVE_OWNER_NONE &&
           (effect->flags&0x80u) && effect->link_kind==2u) {
            const unsigned slot=effect->link_index;
            unsigned parent_record=0;
            while(parent_record<room->enemy_count && room->enemy_pool_slot[parent_record]!=slot)
                ++parent_record;
            if(parent_record==room->enemy_count || !room->actor_source_valid[parent_record] ||
               !recvx_room_actor_graph_link_parent_valid(room,room->actor_source_identity[parent_record],slot))
                return require_owner(error,error_size,"effect.table.enemy-parent-generation");
            const RecvxRoomActorSourceIdentity identity=room->actor_source_identity[parent_record];
            if((effect->link_room_generation || effect->link_slot_generation) &&
               (effect->link_room_generation!=identity.room_generation ||
                effect->link_slot_generation!=identity.slot_generation))
                return require_owner(error,error_size,"effect.table.enemy-parent-rebind");
            effect->link_room_generation=identity.room_generation;
            effect->link_slot_generation=identity.slot_generation;
            fprintf(stderr,"Room effect enemy parent bound: record=%u effect_slot=%d id=%u parent_slot=%u node=%u generation=%llu parent_epoch=%llu owner=source-allocation\n",
                i,record->slot,(unsigned)effect->id,slot,effect->link_node,
                (unsigned long long)identity.room_generation,(unsigned long long)identity.slot_generation);
        }
        /* Type-zero fire and liquid come from the table, without a manager.
         * The hand controller and attached flames use this same source pool. */
        const unsigned id=record->spawn.id;
        /* ID125/126 already belong to weapon_fire_source_host. Keep continuous
         * player breath separate from event-driven static and actor emitters. */
        const int scripted_sprite=id==147u || id==148u ||
            (id==238u && !record->spawn.type && (record->link_kind==0 || record->link_kind==2));
        if(scripted_sprite || id==135u || id==224u || id==143u || id==149u || id==276u ||
           ((id==263u || id==265u || id==273u) && !record->spawn.type)) {
            const int linked=(effect->flags&0x80u)!=0;
            RecvxActorSourceRef parent={0};
            if(linked && record->link_kind==2)
                parent=(RecvxActorSourceRef){effect->link_room_generation,
                    effect->link_slot_generation,effect->link_index};
            else if(linked && (id==135u || id==149u) && record->link_kind==3)
                parent=(RecvxActorSourceRef){owner->room_generation,0u,
                    RECVX_EFFECT_OBJECT_BASE+effect->link_index};
            /* bhSetEffectLink clears 0x80 when obwp[lkno] was inactive.
             * The table keeps its operand, the allocated flame has no parent. */
            const int dormant_object=!linked && id==149u && record->link_kind==3 &&
                record->link_index>=0 && (unsigned)record->link_index<room->object_count &&
                !(room->object_state[record->link_index].flags&1u);
            if((linked && (!parent.room_generation || record->link_index<0 ||
                   (unsigned)record->link_index!=effect->link_index || record->link_node<0 ||
                   (unsigned)record->link_node!=effect->link_node)) ||
               (!linked && !dormant_object && (record->link_kind || id==135u || id==224u || id==276u)) ||
               recvx_actor_source_adopt_table(&owner->source,effects,(unsigned)record->slot,
                   &record->spawn,record->link_node,parent,linked?record->link_offset:NULL)) {
                const char *boundary=scripted_sprite?"effect.table.scripted-sprite-transfer":
                    id==135u?"effect.table.source135-transfer":
                    id==224u?"effect.table.source224-transfer":id==273u?"effect.table.mucus-transfer":"effect.table.fire-transfer";
                owner->effect_damage_failed=1;
                fprintf(stderr,"Native boundary failure: boundary=%s caller=bhInitEvent "
                    "record=%u id=%u slot=%d link=%d/%d/%d generation=%llu\n",
                    boundary,i,id,record->slot,record->link_kind,record->link_index,record->link_node,
                    (unsigned long long)owner->room_generation);
                return require_owner(error,error_size,boundary);
            }
            owner->native_effects=effects;
            continue;
        }
        if(record->spawn.id==160u || record->spawn.id==170u || record->spawn.id==215u) {
            const int linked=(effect->flags&0x80u)!=0;
            const RecvxActorSourceRef parent=linked?(RecvxActorSourceRef){
                effect->link_room_generation,effect->link_slot_generation,effect->link_index}:
                (RecvxActorSourceRef){0};
            if((record->link_kind!=0 && record->link_kind!=2) ||
               recvx_actor_source_adopt_table(&owner->source,effects,(unsigned)record->slot,
                   &record->spawn,record->link_node,parent,linked?record->link_offset:NULL)) {
                owner->effect_damage_failed=1;
                fprintf(stderr,"Native boundary failure: boundary=effect.dust.table-transfer record=%u id=%u slot=%d node=%d generation=%llu\n",
                    i,(unsigned)record->spawn.id,record->slot,record->link_node,
                    (unsigned long long)owner->room_generation);
                return require_owner(error,error_size,"effect.dust.table-transfer");
            }
            owner->native_effects=effects;
            continue;
        }
        if(record->spawn.id==127u || record->spawn.id==190u || record->spawn.id==202u || record->spawn.id==206u) {
            if(record->link_kind || record->link_node<0 ||
               recvx_actor_source_adopt_table(&owner->source,effects,(unsigned)record->slot,
                   &record->spawn,record->link_node,(RecvxActorSourceRef){0},NULL)) {
                owner->effect_damage_failed=1;
                return require_owner(error,error_size,record->spawn.id==127u?
                    "effect.table.source127-transfer":record->spawn.id==190u?
                    "effect.table.source190-transfer":record->spawn.id==202u?
                        "effect.table.source202-transfer":"effect.table.source206-transfer");
            }
            owner->native_effects=effects;
            continue;
        }
        if(record->spawn.id==133u || record->spawn.id==137u || record->spawn.id==138u) {
            if(record->link_kind || record->link_node<0 ||
               recvx_actor_source_adopt_table(&owner->source,effects,(unsigned)record->slot,
                   &record->spawn,record->link_node,(RecvxActorSourceRef){0},NULL))
                return require_owner(error,error_size,record->spawn.id==133u?
                    "effect.table.source133-transfer":record->spawn.id==137u?
                        "effect.table.source137-transfer":"effect.table.source138-transfer");
            owner->native_effects=effects;
            continue;
        }
        if(record->spawn.id!=134u)continue;
        /* ID134 uses lkono as the crane object index even without a parent.
         * Linked table effects still require their own parent-generation seam. */
        if(record->link_kind || record->slot<0 || record->link_node<0 ||
           (unsigned)record->link_node>=room->object_count ||
           recvx_actor_source_adopt_table(&owner->source,effects,(unsigned)record->slot,
               &record->spawn,record->link_node,(RecvxActorSourceRef){0},NULL))
            return require_owner(error,error_size,"effect.table.source134-transfer");
        owner->native_effects=effects;
        fprintf(stderr,"Room source effect adopted: boundary=effect.table.source-owner record=%u slot=%d "
            "id=134 generation=%llu epoch=%llu flags=0x%08x node=%d\n",i,record->slot,
            (unsigned long long)owner->room_generation,
            (unsigned long long)owner->source.effect_epoch[record->slot],record->spawn.flags,record->link_node);
    }
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_event_effect_status(RecvxRoomRuntimeView *room,
    RecvxEffectInstancePool *effects, unsigned record, uint32_t **status,
    char *error, size_t error_size)
{
    if(!status)return RECVX_ROOM_BAD_ARGUMENT;
    *status=NULL;
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    /* This scalar write borrows only the effect owner. It does not consume
     * enemy work or require active actors/models. Lifetime faults are REQUIRED. */
    if(!room || !owner || !owner->attached || !owner->room_generation ||
       room->actor_graph_generation!=owner->room_generation ||
       owner->source.room_generation!=owner->room_generation ||
       owner->effect_damage_failed || owner->motion_init_failed ||
       owner->source.wall_response_pending)
        return require_owner(error,error_size,"effect display source room owner stale");
    if(room->effect_count>sizeof(room->effects)/sizeof(room->effects[0]) ||
       record>=room->effect_count)
        return RECVX_ROOM_BAD_ARGUMENT;
    const int32_t slot=room->effects[record].slot;
    if(slot<0 || slot>=RECVX_EFFECT_INSTANCE_CAPACITY)return RECVX_ROOM_BAD_ARGUMENT;
    if(!room->effects_bound || !effects || room->effect_pool!=effects ||
       owner->source.effect_pool!=effects || effects->actor_slot_owner!=&owner->source ||
       effects->actor_slot_generation!=owner->room_generation)
        return require_owner(error,error_size,"effect display source pool stale");
    const RecvxEffectInstance *view=&effects->instances[slot];
    O_WRK *work=&owner->source.effects[slot];
    if((view->native_owner!=RECVX_EFFECT_NATIVE_OWNER_ACTOR &&
        view->native_owner!=RECVX_EFFECT_NATIVE_OWNER_SOURCE_FIRE) ||
       work->id!=view->id || !owner->source.effect_epoch[slot])
        return require_owner(error,error_size,"effect display source slot owner stale");
    *status=&work->stflg;
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_event_effect_mode_work(RecvxRoomRuntimeView *room,
    RecvxEffectInstancePool *effects, unsigned record, uint8_t **mode,
    char *error, size_t error_size)
{
    if(!mode)return RECVX_ROOM_BAD_ARGUMENT;
    *mode=NULL;
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    /* The source setter consumes only this effect byte, not enemy models. */
    if(!room || !owner || !owner->attached || !owner->room_generation ||
       room->actor_graph_generation!=owner->room_generation ||
       owner->source.room_generation!=owner->room_generation ||
       owner->effect_damage_failed || owner->motion_init_failed ||
       owner->source.wall_response_pending)
        return require_owner(error,error_size,"effect mode source room owner stale");
    if(room->effect_count>sizeof(room->effects)/sizeof(room->effects[0]) ||
       record>=room->effect_count)
        return RECVX_ROOM_BAD_ARGUMENT;
    const int32_t slot=room->effects[record].slot;
    if(slot<0 || slot>=RECVX_EFFECT_INSTANCE_CAPACITY)
        return RECVX_ROOM_BAD_ARGUMENT;
    if(!room->effects_bound || !effects || room->effect_pool!=effects ||
       owner->source.effect_pool!=effects || effects->actor_slot_owner!=&owner->source ||
       effects->actor_slot_generation!=owner->room_generation)
        return require_owner(error,error_size,"effect mode source pool stale");
    const RecvxEffectInstance *view=&effects->instances[slot];
    O_WRK *work=&owner->source.effects[slot];
    if((view->native_owner!=RECVX_EFFECT_NATIVE_OWNER_ACTOR &&
        view->native_owner!=RECVX_EFFECT_NATIVE_OWNER_SOURCE_FIRE) ||
       work->id!=view->id || !owner->source.effect_epoch[slot])
        return require_owner(error,error_size,"effect mode source slot owner stale");
    /* Hidden/inactive source work remains a valid target. No pointer escapes. */
    *mode=&work->mode1;
    return RECVX_ROOM_OK;
}
/* Borrow scalar fields only for one original setter. Visibility and active
 * flags do not retire a reserved room effect. Do not treat fields as an array. */
int recvx_room_actor_graph_event_effect_offset(RecvxRoomRuntimeView *room,
    RecvxEffectInstancePool *effects,unsigned record,float *axis[3])
{
    if(!axis)return RECVX_ROOM_BAD_ARGUMENT;
    uint32_t *status=NULL;
    const int result=recvx_room_actor_graph_event_effect_status(room,effects,record,&status,NULL,0);
    if(result)return result;
    RecvxActorGraphRoomOwner *owner=room->actor_graph_owner;
    O_WRK *work=&owner->source.effects[room->effects[record].slot];
    if(work->id!=room->effects[record].spawn.id)return RECVX_ROOM_REQUIRED;
    axis[0]=&work->lox;axis[1]=&work->loy;axis[2]=&work->loz;
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_event_effect_scale(RecvxRoomRuntimeView *room,
    RecvxEffectInstancePool *effects,unsigned record,const float scale[3])
{
    uint32_t *status=NULL;
    if(!scale)return RECVX_ROOM_BAD_ARGUMENT;
    const int result=recvx_room_actor_graph_event_effect_status(room,effects,record,&status,NULL,0);
    if(result)return result;
    O_WRK *work=&room->actor_graph_owner->source.effects[room->effects[record].slot];
    if(work->id!=room->effects[record].spawn.id)return RECVX_ROOM_REQUIRED;
    work->sxb=work->sx=scale[0];
    work->syb=work->sy=scale[1];
    work->szb=work->sz=scale[2];
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_event_effect_type_work(RecvxRoomRuntimeView *room,
    RecvxEffectInstancePool *effects,unsigned record,uint16_t **type)
{
    if(!type)return RECVX_ROOM_BAD_ARGUMENT;
    *type=NULL;
    uint32_t *status;
    const int result=recvx_room_actor_graph_event_effect_status(room,effects,record,&status,NULL,0);
    if(result)return result;
    const int32_t slot=room->effects[record].slot;
    RecvxActorGraphRoomOwner *owner=room->actor_graph_owner;
    O_WRK *work=&owner->source.effects[slot];
    if(work->id!=room->effects[record].spawn.id || !(work->flg&1u))
        return RECVX_ROOM_REQUIRED;
    *type=&work->type;
    return RECVX_ROOM_OK;
}
#include "event_enemy_links.inc"

int recvx_room_actor_graph_event_object_player_link(RecvxRoomRuntimeView *room,
    const unsigned char **cursor, RecvxRoomEntityState *view, uint32_t flags,
    char *error, size_t error_size)
{
    RecvxActorGraphRoomOwner *o=room?room->actor_graph_owner:NULL;
    if(!cursor || !*cursor || !view || recvx_room_actor_graph_validate(room,o,error,error_size))
        return RECVX_ROOM_REQUIRED;
    const unsigned char *p=*cursor;
    if(p[0]!=0x6fu || p[1]>=room->object_count || p[1]>=128u)return RECVX_ROOM_BAD_ARGUMENT;
    if(p[1]<4u || o->effect_damage_failed || o->source.wall_response_pending)
        return require_owner(error,error_size,"event.object-player-link.owner");
    BH_PWORK *child=&o->source.player;
    child->flg=flags;
    const unsigned result=source_bhObjLinkSetObjPly(cursor,child,&o->source.objects[p[1]]);
    o->source.linked_object_generation[128]=o->source.room_generation;
    o->source.linked_object_index[128]=p[1];
    view->flags=child->flg;view->link_valid=1;
    view->link_parent_kind=RECVX_ROOM_LINK_OBJECT;view->link_parent_index=p[1];
    view->linked_enemy_slot=UINT32_MAX;
    memset(&view->link_enemy_identity,0,sizeof(view->link_enemy_identity));
    view->link_node=(uint32_t)child->lkono;
    memcpy(view->link_offset,&child->lox,12);
    if(result!=1u || *cursor!=p+12u) {
        o->effect_damage_failed=1;
        return require_owner(error,error_size,"event.object-player-link.source-cursor");
    }
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_event_object_enemy_link(RecvxRoomRuntimeView *room,
    const unsigned char **cursor, char *error, size_t error_size)
{
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!cursor || !*cursor || recvx_room_actor_graph_validate(room,owner,error,error_size))
        return RECVX_ROOM_REQUIRED;
    const unsigned char *p=*cursor;
    if(p[0]!=0x51u || p[1]>=room->object_count || p[1]>=128u ||
       p[2]>=room->enemy_count)return RECVX_ROOM_BAD_ARGUMENT;
    const unsigned slot=room->enemy_pool_slot[p[2]];
    if(slot>=room->enemy_pool_count || slot>=128u || !room->actor_source_valid[p[2]] ||
       !recvx_room_actor_graph_link_parent_valid(room,room->actor_source_identity[p[2]],slot) ||
       owner->effect_damage_failed || owner->source.wall_response_pending)
        return require_owner(error,error_size,"event.object-enemy-link.child-generation");
    /* Session hands/hair0..3 are not ordinary room objects. Do not borrow their
     * room shadows as parent work; their typed reverse link remains required. */
    if(p[1]<4u)return require_owner(error,error_size,"event.object-enemy-link.session-parent");
    BH_PWORK *child=&owner->source.actors[slot];
    O_WRK *parent=&owner->source.objects[p[1]];
    const unsigned result=source_bhObjLinkSetObjEne(cursor,child,parent);
    /* Witness is written with lkwkp; no early model/joint readiness demand. */
    owner->source.linked_parent[slot]=(RecvxActorSourceRef){0};
    owner->source.linked_object_generation[slot]=owner->source.room_generation;
    owner->source.linked_object_index[slot]=p[1];
    RecvxRoomEntityState *view=&room->enemy_state[slot];
    view->flags=child->flg;view->link_valid=1;
    view->link_parent_kind=RECVX_ROOM_LINK_OBJECT;view->link_parent_index=p[1];
    view->linked_enemy_slot=UINT32_MAX;
    memset(&view->link_enemy_identity,0,sizeof(view->link_enemy_identity));
    view->link_node=(uint32_t)child->lkono;view->link_offset[0]=child->lox;view->link_offset[1]=child->loy;view->link_offset[2]=child->loz;
    fprintf(stderr,"Event object-enemy link: object=%u record=%u slot=%u id=%u node=%u detach=%u offset=%.4f/%.4f/%.4f generation=%llu epoch=%llu owner=source-work consumer=deferred\n",
        p[1],p[2],slot,child->id,p[3],p[4],child->lox,child->loy,child->loz,
        (unsigned long long)owner->room_generation,(unsigned long long)owner->source.slot_generation[slot]);
    if(result!=1u || *cursor!=p+12u) {
        owner->effect_damage_failed=1;
        return require_owner(error,error_size,"event.object-enemy-link.source-cursor");
    }
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_event_enemy_enemy_link(RecvxRoomRuntimeView *room,
    const unsigned char **cursor, char *error, size_t error_size)
{
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!cursor || !*cursor || recvx_room_actor_graph_validate(room,owner,error,error_size))
        return RECVX_ROOM_REQUIRED;
    const unsigned char *p=*cursor;
    if(p[0]!=0x54u || p[1]>=room->enemy_count || p[2]>=room->enemy_count)
        return RECVX_ROOM_BAD_ARGUMENT;
    const unsigned parent_slot=room->enemy_pool_slot[p[1]];
    const unsigned child_slot=room->enemy_pool_slot[p[2]];
    if(parent_slot>=room->enemy_pool_count || parent_slot>=128u ||
       child_slot>=room->enemy_pool_count || child_slot>=128u ||
       !room->actor_source_valid[p[1]] || !room->actor_source_valid[p[2]] ||
       !recvx_room_actor_graph_link_parent_valid(room,room->actor_source_identity[p[1]],parent_slot) ||
       !recvx_room_actor_graph_link_parent_valid(room,room->actor_source_identity[p[2]],child_slot) ||
       owner->effect_damage_failed || owner->source.wall_response_pending)
        return require_owner(error,error_size,"event.enemy-enemy-link.allocation-generation");
    BH_PWORK *parent=&owner->source.actors[parent_slot];
    BH_PWORK *child=&owner->source.actors[child_slot];
    const unsigned result=source_bhObjLinkSetEneEne(cursor,child,parent);
    /* Keep the actual source pointer and generation witness together, including
     * detach. Inactive parents are valid allocations; consumers own pose gates. */
    const RecvxRoomActorSourceIdentity identity=room->actor_source_identity[p[1]];
    owner->source.linked_parent[child_slot]=(RecvxActorSourceRef){
        identity.room_generation,identity.slot_generation,parent_slot};
    owner->source.linked_object_generation[child_slot]=0;
    owner->source.linked_object_index[child_slot]=0;
    RecvxRoomEntityState *view=&room->enemy_state[child_slot];
    view->flags=child->flg;view->link_valid=1;
    view->link_parent_kind=RECVX_ROOM_LINK_ENEMY;view->link_parent_index=parent_slot;
    view->linked_enemy_slot=parent_slot;view->link_enemy_identity=identity;
    view->link_node=(uint32_t)child->lkono;
    view->link_offset[0]=child->lox;view->link_offset[1]=child->loy;view->link_offset[2]=child->loz;
    fprintf(stderr,"Event enemy-enemy link: parent_record=%u parent_slot=%u child_record=%u child_slot=%u id=%u node=%u detach=%u offset=%.4f/%.4f/%.4f generation=%llu parent_epoch=%llu child_epoch=%llu owner=source-work consumer=deferred\n",
        p[1],parent_slot,p[2],child_slot,child->id,p[3],p[4],child->lox,child->loy,child->loz,
        (unsigned long long)owner->room_generation,(unsigned long long)identity.slot_generation,
        (unsigned long long)owner->source.slot_generation[child_slot]);
    if(result!=1u || *cursor!=p+12u) {
        owner->effect_damage_failed=1;
        return require_owner(error,error_size,"event.enemy-enemy-link.source-cursor");
    }
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_event_changes(RecvxRoomRuntimeView *room,
    const RecvxRoomActorState *actors_before,
    const RecvxRoomEntityState *entities_before, unsigned count,
    char *error, size_t error_size)
{
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (!room || !actors_before || !entities_before || count != room->enemy_pool_count ||
        recvx_room_actor_graph_validate(room, owner, error, error_size))
        return require_owner(error, error_size, "event actor owner is stale");
    /* Validate bank identity before publishing any scalar changes. Host banks
     * are immutable resources, never MN_WORK pointers suitable for a cast. */
    for (unsigned slot = 0; slot < count; ++slot) {
        const RecvxRoomActorState *before = &actors_before[slot];
        const RecvxRoomActorState *after = &room->actor_state[slot];
        if ((before->motion_bank != after->motion_bank &&
                !event_source_bank(owner, after->motion_bank)) ||
            (before->previous_motion_bank != after->previous_motion_bank &&
                !event_source_bank(owner, after->previous_motion_bank)))
            return require_owner(error, error_size, "event actor motion bank owner missing");
    }
    for (unsigned slot = 0; slot < count; ++slot) {
        BH_PWORK *source = &owner->source.actors[slot];
        const RecvxRoomActorState *before = &actors_before[slot];
        const RecvxRoomActorState *after = &room->actor_state[slot];
        const RecvxRoomEntityState *eb = &entities_before[slot];
        const RecvxRoomEntityState *ea = &room->enemy_state[slot];
        if (before->motion_bank != after->motion_bank)
            source->mnwP = event_source_bank(owner, after->motion_bank);
        if (before->previous_motion_bank != after->previous_motion_bank)
            source->mnwPb = event_source_bank(owner, after->previous_motion_bank);
#define ACTOR_FIELD(native, host) if (before->host != after->host) source->native = after->host
#define ENTITY_FIELD(native, host) if (eb->host != ea->host) source->native = ea->host
        ENTITY_FIELD(flg, flags); ENTITY_FIELD(stflg, status_flags); ENTITY_FIELD(mdflg, model_flags);
        ENTITY_FIELD(px, position[0]); ENTITY_FIELD(py, position[1]); ENTITY_FIELD(pz, position[2]);
        ENTITY_FIELD(ax, angles[0]); ENTITY_FIELD(ay, angles[1]); ENTITY_FIELD(az, angles[2]);
        ACTOR_FIELD(type, type);
        ACTOR_FIELD(mode0, mode[0]); ACTOR_FIELD(mode1, mode[1]); ACTOR_FIELD(mode2, mode[2]); ACTOR_FIELD(mode3, mode[3]);
        ACTOR_FIELD(flr_no, floor); ACTOR_FIELD(flr_nob, previous_floor); ACTOR_FIELD(flg2, flags2);
        ACTOR_FIELD(mdl_no, model_number); ACTOR_FIELD(mtn_no, motion_number); ACTOR_FIELD(mtn_md, motion_mode);
        ACTOR_FIELD(mtn_attr, motion_attributes); ACTOR_FIELD(frm_mode, frame_mode); ACTOR_FIELD(frm_no, frame);
        ACTOR_FIELD(mtn_add, motion_add); ACTOR_FIELD(hokan_rate, interpolation_rate); ACTOR_FIELD(hokan_count, interpolation_count);
        ACTOR_FIELD(ct0, counters[0]); ACTOR_FIELD(ct1, counters[1]); ACTOR_FIELD(ct2, counters[2]); ACTOR_FIELD(ct3, counters[3]);
        ACTOR_FIELD(comb_timeout, combo_timeout); ACTOR_FIELD(comb_flg, combo_flags);
        for (unsigned i = 0; i < 64; ++i) if (before->damage[i] != after->damage[i]) source->dam[i] = after->damage[i];
        if (eb->status_flags != ea->status_flags)
            fprintf(stderr, "Actor graph event status: slot=%u id=%u status=0x%08x->0x%08x source=0x%08x mode=%u/%u/%u/%u\n",
                slot, source->id, eb->status_flags, ea->status_flags, source->stflg,
                source->mode0, source->mode1, source->mode2, source->mode3);
#undef ENTITY_FIELD
#undef ACTOR_FIELD
    }
    return RECVX_ROOM_OK;
}

RecvxRoomLightView *recvx_actor_tyrant_spark_light(void *context)
{
    RecvxActorGraphRoomOwner *owner=context;
    RecvxRoomRuntimeView *room=owner?owner->room_binding:NULL;
    if(!room || room->actor_graph_owner!=owner || !owner->attached ||
       !owner->room_generation || room->actor_graph_generation!=owner->room_generation ||
       room->light_count<=2u || room->light_count>RECVX_ROOM_RUNTIME_MAX_LIGHTS)return NULL;
    return &room->lights[2]; /* Same reached room light, including failure prefix. */
}

static int source_state_bind(const RecvxActorGraphFrameInput *input,
    RecvxActorGraphRoomOwner *owner)
{
    if (!input || !owner || owner->source.wall_response_pending) return 0;
    owner->source.system.sp_flg = input->special_flags;
    owner->source.thunder_owner = input->thunder_owner;
    if (owner->native_effects && owner->native_effects != input->effects) return 0;
    if(input->effects && recvx_actor_source_effect_pool_bind(&owner->source,input->effects))return 0;
    owner->native_effects = input->effects;
    owner->source.system.gm_mode = input->game_mode;
    owner->source.modern_controls = input->modern_controls != 0;
    owner->source.system.hard_story = input->hard_story;
    owner->source.system.gm_flg = input->game_flags;
    owner->source.system.st_flg = input->state_flags;
    owner->source.system.gfrm_ct = input->game_frame;
    owner->source.object_water_allocate = input->object_water_allocate;
    owner->source.clpn_allocate=input->object_water_allocate;
    owner->source.clpn_player_etc=input->player_etc_workspace;
    owner->source.clpn_player_etc_size=input->player_etc_workspace_size;
    owner->source.system.pad_on = input->pad_on;
    owner->source.system.pad_ps = input->pad_press;
    owner->source.system.pad_old = input->pad_old;
    owner->source.player_event_flags = input->event_flags;
    owner->source.player_event_flag_count = input->event_flag_count;
    owner->source.system_sound = input->system_sound;
    owner->source.system_sound_context = input->system_sound_context;
    /* bhEff134 writes SYS.sp_flg/gm_flg directly on PS2. Keep those live
     * owners authoritative while the source facade mirrors the reached
     * prefix; an internal copy would lose fixed-camera admission and leave
     * the player input gate stuck after the first confirmation. */
    owner->source.ufo_borrow.sp_flags = input->special_flags_owner;
    owner->source.ufo_borrow.gm_flags = input->game_flags_owner;
    owner->source.ufo_borrow.state_flags = input->state_flags_owner;
    owner->source.ufo_borrow.point_flags = input->player_death_point_flags;
    owner->source.ufo_borrow.room_background = owner->room_binding ? &owner->room_binding->state.background_color : NULL;
    owner->source.ufo_borrow.background_count = input->ufo_background_count_owner;
    owner->source.ufo_borrow.callback_flags = input->callback_flags_owner;
    owner->source.ufo_borrow.monitor_camera = input->monitor_camera_owner;
    owner->source.ufo_borrow.monitor_cut = input->monitor_cut;
    owner->source.ufo_borrow.fixed_camera = input->ufo_fixed_camera_owner;
    owner->source.ufo_borrow.fade_color = input->ufo_fade_color_owner;
    owner->source.ufo_borrow.fade = input->ufo_fade;
    owner->source.ufo_borrow.stand = input->ufo_stand;
    owner->source.ufo_borrow.stop_sound = input->ufo_stop_sound;
    owner->source.ufo_borrow.context = input->ufo_context;
    owner->source.system.rm_flg = input->room_flags;
    if(input->callback_flags_owner)owner->source.system.cb_flg=*input->callback_flags_owner;
    owner->source.system.stg_no = (char)input->stage;
    owner->source.system.rom_no = (char)input->room_number;
    owner->source.effect_room_case = input->room_case;
    owner->mask_game_flags = input->game_flags;
    owner->mask_last_loop = input->last_loop ? 1u : 0u;
    owner->source.random_state = input->random_state ? input->random_state : &owner->fallback_random;
    memcpy(&owner->source.effect_camera.vx, input->camera_direction, sizeof(input->camera_direction));
    /* source_state_bind() receives only the graph owner.  The bound room is
     * the single camera owner for this source family; do not reference a
     * caller-local room that is out of scope here. */
    owner->source.effect_camera.ncut = owner->room_binding ?
        (int)owner->room_binding->camera.cut_index : 0;
    owner->source.enemy_sound_check = input->enemy_sound_check;
    owner->source.stop_scanner = input->stop_scanner;
    owner->source.enemy_sound_request = input->enemy_sound_request;
    owner->source.enemy_sound_basic = input->enemy_sound_basic;
    owner->source.worm_camera_offset = input->worm_camera_offset;
    if(owner->room_binding) {
        memcpy(owner->source.effect_camera.mtx,owner->room_binding->camera.view_matrix,sizeof(NJS_MATRIX));
        memcpy(owner->source.tyrant_camera_position,&owner->room_binding->camera.px,3u*sizeof(float));
    }
    owner->source.enemy_sound_context = input->enemy_sound_context;
    owner->source.player_voice_request = input->player_voice_request;
    owner->source.player_voice_context = input->player_voice_context;
    owner->source.explosion_sound_light = input->explosion_sound_light;
    owner->source.explosion_sound_light_context = input->explosion_sound_light_context;
    owner->source.explosion_visual = input->explosion_visual;
    owner->source.explosion_visual_context = input->explosion_visual_context;
    owner->source.vibration_request = input->vibration_request;
    owner->source.vibration_context = input->vibration_context;
    owner->source.player_footstep=input->player_footstep;
    owner->source.player_footstep_context=input->player_footstep_context;
    owner->source.player_action_sound=input->player_action_sound;
    owner->source.player_action_sound_context=input->player_action_sound_context;
    if (!owner->source.player_voice_request)
        fprintf(stderr, "Actor graph source bind: player voice callback missing input=%p context=%p\n",
            (void *)input, input->player_voice_context);
    return 1;
}

typedef struct PlayerFrameProjection {
    RecvxRoomActorState actor;
    RecvxRoomEntityState entity;
    RecvxPlayerActionWork action;
    RecvxPlayerCollisionProbe collision;
    RecvxRoomObjectPose pose[256];
    RecvxRoomObjectWork work[256];
} PlayerFrameProjection;

static const RecvxRoomMotionBank *player_bank_projection(
    const RecvxActorGraphRoomOwner *owner, const MN_WORK *bank)
{
    if(bank && bank==owner->source.egg_motion && owner->player_texture_resource)
        return &owner->player_texture_resource->motion;
    if (bank && bank == owner->source_room_motion)
        return owner->room_binding->motion.room_bank;
    if (bank == owner->player_motion) return owner->player_motion_bank;
    if (bank == owner->player_previous_motion) return owner->player_previous_motion_bank;
    if (bank && bank == owner->player_reset_motion) return owner->player_reset_motion_bank;
    /* bhEne01_PlyDG00/01 deliberately borrow the grabbing enemy's MN_WORK
     * for the player's reaction clips. The source pointer is authoritative;
     * resolve it back to the immutable room bank before publishing the host
     * actor projection. */
    for (unsigned slot = 0; slot < RECVX_ROOM_RUNTIME_MAX_ENEMIES; ++slot)
        if (bank == owner->enemy_motions[slot] && owner->enemy_motion_banks[slot])
            return owner->enemy_motion_banks[slot];
    return NULL;
}

/* Use the current source parent O_WORK, including a platform updated before
 * this player pass. The logical view is derived; it never owns a raw pointer. */
static int player_source_root(const RecvxActorGraphRoomOwner *owner,
    RecvxRoomEntityState *entity,char *error,size_t error_size)
{
    RecvxRoomObjectWork work={0};
    if(!(entity->flags&0x80u))return recvx_room_entity_matrix(entity,NULL,0,error,error_size);
    const BH_PWORK *player=&owner->source.player;
    const O_WRK *parent=recvx_actor_source_link_parent((RecvxActorSourceState *)&owner->source,player);
    if(!parent || player->lkono<0 ||
       !source_model_joint((void *)owner,parent->mlwP,(unsigned)player->lkono))
        return require_owner(error,error_size,"player.model.source-parent-generation");
    memcpy(work.matrix,parent->mlwP->owP[player->lkono].mtx,64);
    RecvxRoomEntityState staged=*entity;staged.link_node=0;
    const int result=recvx_room_entity_matrix(&staged,&work,1,error,error_size);
    if(!result)memcpy(entity->matrix,staged.matrix,64);
    return result;
}

static int stage_player_frame(const RecvxActorGraphRoomOwner *owner,
    const RecvxActorGraphFrameInput *input, PlayerFrameProjection *out,
    char *error, size_t error_size)
{
    const BH_PWORK *player = &owner->source.player;
    if (!owner->player_expansion ||
        player->exp0 != (unsigned char *)owner->player_expansion ||
        owner->source.player_expansion != owner->player_expansion ||
        input->player_expansion_workspace != (unsigned char *)owner->player_expansion ||
        !owner->player_head_workspace || player->exp1 != owner->player_head_workspace ||
        input->player_head_workspace != owner->player_head_workspace ||
        !owner->player_etc_workspace || player->exp3 != owner->player_etc_workspace ||
        input->player_etc_workspace != owner->player_etc_workspace ||
        player->mlwP != &player->mdl[0] ||
        player->mlwP->owP != owner->player_model_work ||
        player->mlwP->objP != owner->player_nodes ||
        player->mlwP->obj_num != input->player_node_count ||
        (player->mtn_tp && player->mtn_tp != recvx_player_motion_remap_table()) ||
        player->wpnr_no < 0 || player->wpnr_no > 29)
        return require_owner(error, error_size, "actor graph player projection owner changed");
    out->actor = *input->player_actor; out->entity = *input->player_entity;
    out->action = *input->player_action; out->collision = *input->player_collision;
    const RecvxRoomMotionBank *bank = player_bank_projection(owner, player->mnwP);
    const RecvxRoomMotionBank *previous = player_bank_projection(owner, player->mnwPb);
    /* PlyDG00 and Nosferatu StandupPlayer restore mnwP before the
     * next player action selects a base-bank clip. The reaction number
     * still describes the pose produced by the previous motion bank. */
    const int nosferatu_standup = input->player_actor->mode[0] == 5u &&
        owner->source.system.emtp[15] &&
        input->player_actor->motion_bank == player_bank_projection(owner, owner->source.system.emtp[15]) &&
        (player->mtn_no == 16u || player->mtn_no == 17u ||
         player->mtn_no == 23u || player->mtn_no == 24u);
    const int action_entry = player->mode0 == 1u && !player->mode1 &&
        !player->mode2 && !player->mode3 && (player->flg & 8u) &&
        (input->player_actor->mode[0] == 4u || nosferatu_standup);
    /* En01/04/09 can release a grab into bhCPM0_damage, which selects
     * the front/back clip on entry. En19/29 PlyDmgRtn clears the hit
     * lock and returns to action without setting the grab release bit.
     * Neither path changes the last sampled donor pose in Enemy. */
    const int damage_entry = input->player_actor->mode[0] == 4u &&
        player->mode0 == 2u && player->mode1 <= 1u && player->mode2 == 1u && !player->mode3 &&
        !(player->flg & 0x10000u) && (player->flg & 0xcu) == 0xcu;
    const int hit_return = input->player_actor->mode[0] == 5u &&
        player->mode0 == 1u && !player->mode1 && !player->mode2 && !player->mode3 &&
        (input->player_action->flags & 0x10004u) == 0x10004u && !(player->flg & 0x10004u);
    const int player_entry = (damage_entry || hit_return) &&
        input->player_control_active && recvx_player_control_gate(input->special_flags, player->stflg) &&
        owner->room_binding && !owner->room_binding->event_camera_active &&
        owner->room_binding->player_placement.valid && player->hp >= 0 && !(player->stflg & 0x10000u) &&
        player->mnwP == owner->player_previous_motion &&
        bank && bank == input->player_actor->previous_motion_bank &&
        player->frm_no == input->player_actor->frame;
    const int reaction_return = (action_entry || player_entry) && player->mnwP == player->mnwPb &&
        input->player_actor->motion_bank != bank &&
        player->mtn_no == input->player_actor->motion_number &&
        input->player_actor->motion_bank &&
        player->mtn_no < input->player_actor->motion_bank->slot_count &&
        input->player_actor->motion_bank->slots[player->mtn_no].data;
    /* Enemy precedes Player in Game. A successful event128 changes mnwP
     * but deliberately retains mtn_no/frm_no and the accepted pose. Do not
     * validate that old room clip against plmthp before the action entry runs.
     * Require the exact reset receipt; real samplers retain their own guards. */
    const int reset_entry=player_reset_entry_matches(owner,input->player_actor) &&
        bank==owner->player_reset_entry_bank &&
        player->mtn_no==owner->player_reset_entry_motion &&
        player->frm_no==owner->player_reset_entry_frame &&
        player->mode0==1u && !player->mode1 && !player->mode2 && !player->mode3;
    const int script_entry=player->mode0==7u && player->mode2==8u &&
        (!player->mode3 || recvx_actor_script_empty_stand(&owner->source,player->mtn_no));
    if (!bank || !previous || (!reaction_return && !script_entry && !reset_entry &&
        (player->mtn_no >= bank->slot_count || !bank->slots[player->mtn_no].data))) {
        if (error && error_size)
            snprintf(error, error_size,
                "actor graph player output motion required (bank=%p prev=%p mtn=%u slots=%u)",
                (void *)bank, (void *)previous, (unsigned)player->mtn_no,
                bank ? (unsigned)bank->slot_count : 0u);
        return RECVX_ROOM_REQUIRED;
    }
    project_source_actor(player, &out->actor, bank, input->player_actor->pool_slot);
    out->actor.previous_motion_bank = previous;
    out->actor.motion_type = player->mtn_tp;
    out->actor.previous_floor = player->flr_nob;
    out->actor.model_version = player->mdlver;
    memcpy(out->actor.previous_position, &player->pxb, 12);
    out->actor.previous_angles[0] = player->axb;
    out->actor.previous_angles[1] = player->ayb;
    out->actor.previous_angles[2] = player->azb;
    memcpy(out->actor.scale, &player->sx, 12);
    memcpy(out->actor.previous_scale, &player->sxb, 12);
    memcpy(out->actor.damage, player->dam, sizeof(player->dam));
    out->actor.combo_timeout = player->comb_timeout; out->actor.combo_flags = player->comb_flg;
    project_source_entity(player, &out->entity);
    out->action.flags = player->flg; out->action.status = player->stflg;
    out->action.speed = player->spd; out->action.turn_target_y = player->ayp;
    out->action.turn_ticks = owner->player_expansion->yrct;
    out->action.weapon_number = (uint8_t)player->wpnr_no;
    /* Head/face work owns exp1 flags; it is independent of BH_PWORK::flg
     * and of the native action expansion_flags owner. */
    if (recvx_player_action_workspace_read(input->player_expansion_workspace,
            input->player_workspace_size, &out->action, &out->collision))
        return require_owner(error, error_size, "actor graph player output workspace invalid");
    memcpy(out->pose, input->player_pose, input->player_node_count * sizeof(*out->pose));
    for (unsigned i = 0; i < input->player_node_count; ++i) {
        memcpy(out->pose[i].position, owner->player_nodes[i].pos, 12);
        memcpy(out->pose[i].angles, owner->player_nodes[i].ang, 12);
        out->work[i].flags = owner->player_model_work[i].flg;
        memcpy(out->work[i].matrix, owner->player_model_work[i].mtx, 64);
    }
    /* bhCheckPlayer can displace the player during enemy control. Scripted
     * player motion also changes locals without necessarily moving the root.
     * Publish a matching tree in both cases. */
    /* The selected normal-death caller still needs prior accepted node2.
     * Preserve any model explicitly produced by Enemy, but do not invent an
     * intermediate model for scalar displacement before the player slot. */
    const int death_slot=input->player_control_active && (input->special_flags&1u) &&
        !(player->stflg&0x1000000u) && (player->mode0==3u ||
            (player->hp<0 && !(player->stflg&0x40000u)));
    if (!death_slot && ((player->flg&0x80u) || player->mode0==7u || memcmp(out->entity.position, input->player_entity->position, 12) ||
        memcmp(out->entity.angles, input->player_entity->angles, 12))) {
        if (player_source_root(owner,&out->entity,error,error_size) ||
            recvx_room_calc_tree(out->pose, input->player_node_count, out->work,
                out->entity.matrix, error, error_size)) return RECVX_ROOM_REQUIRED;
    }
    for (unsigned i = 0; i < 3; ++i)
        if (!isfinite(out->entity.position[i]))
            return require_owner(error, error_size, "actor graph player output position invalid");
    return RECVX_ROOM_OK;
}

/* Same bhControlPlayer arm target as the basic pass. The old anchors
 * remain valid until this frame publishes its solved joints and tree. */
static int stage_player_lighter(const RecvxActorGraphFrameInput *input,
    PlayerFrameProjection *staged,char *error,size_t error_size)
{
    if(staged->action.weapon_number!=1u)return RECVX_ROOM_OK;
    if(input->player_node_count<=9u)return RECVX_ROOM_BAD_MODEL;
    float target[3];
    return recvx_player_lighter_pose(staged->action.player_id,input->player_work[4].matrix,
        input->player_work[6].matrix,staged->entity.matrix,staged->pose,staged->work,
        input->player_node_count,target,error,error_size);
}

/* A later source ground read consumes this same accepted model result.
 * Retaining values performs no second tree calculation or motion sampling. */
static void retain_player_model_frame(RecvxActorGraphRoomOwner *owner,
    const RecvxActorGraphFrameInput *input,const PlayerFrameProjection *staged)
{
    memcpy(owner->source.player.mtx[0],staged->entity.matrix,64);
    for(unsigned i=0;i<input->player_node_count;++i) {
        owner->player_model_work[i].flg=staged->work[i].flags;
        memcpy(owner->player_model_work[i].mtx,staged->work[i].matrix,64);
    }
}

static void commit_player_frame(RecvxActorGraphRoomOwner *owner,
    const RecvxActorGraphFrameInput *input, const PlayerFrameProjection *staged)
{
    *input->player_actor = staged->actor; *input->player_entity = staged->entity;
    *input->player_action = staged->action; *input->player_collision = staged->collision;
    *input->player_hp = owner->source.player.hp;
    *input->player_status_flags = owner->source.player.stflg;
    *input->player_attack_flags = owner->source.player.at_flg;
    *input->player_push_count = owner->source.player.psh_ct;
    memcpy(input->player_pose, staged->pose, input->player_node_count * sizeof(*staged->pose));
    memcpy(input->player_work, staged->work, input->player_node_count * sizeof(*staged->work));
    retain_player_model_frame(owner,input,staged);
}

static int prepare_effect_damage_frame(RecvxRoomRuntimeView *room,
    RecvxActorGraphRoomOwner *owner,const RecvxActorGraphFrameInput *input,
    char *error,size_t error_size)
{
    if(!input->state_flags_owner || *input->state_flags_owner!=input->state_flags)
        return require_owner(error,error_size,"effect.damage.system-state-owner");
    if(bind_player_source(owner,input,error,error_size) || !source_state_bind(input,owner))
        return require_owner(error,error_size,"effect.damage.player-frame-owner");
    /* Active stairs already own player work and bypass the host importer. */
    if(recvx_actor_source_player_capsule(&owner->source))
        return require_owner(error,error_size,owner->source.failure?
            owner->source.failure:"effect.damage.player-capsule");
    return refresh_source_collision(room,owner,error,error_size);
}

static int publish_effect_damage_frame(RecvxRoomRuntimeView *room,
    RecvxActorGraphRoomOwner *owner,const RecvxActorGraphFrameInput *input,
    char *error,size_t error_size)
{
    PlayerFrameProjection staged;
    if(stage_player_frame(owner,input,&staged,error,error_size) ||
        recvx_room_actor_graph_project_frame(room,owner,error,error_size))return RECVX_ROOM_REQUIRED;
    commit_player_frame(owner,input,&staged);
    /* bhCheckBombAtari only sets SYS st_flg bit4; other system owners survive. */
    *input->state_flags_owner |= owner->source.system.st_flg&4u;
    if(owner->source.player.mode0!=1u)owner->player_stair_active=0;
    return RECVX_ROOM_OK;
}

/* The event reset is a scalar handoff, not a player tick or pose sample.
 * In particular the retained stair clip may not exist in the restored bank
 * until the next original controller selects its entry animation. */
int recvx_room_actor_graph_player_event_reset(RecvxRoomRuntimeView *room,
    const RecvxActorGraphFrameInput *input, const RecvxRoomMotionBank *bank,
    uint32_t *flags, char *error, size_t error_size)
{
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!input || !bank || !flags ||
        recvx_room_actor_graph_validate(room,owner,error,error_size) ||
        bind_player_source(owner,input,error,error_size))
        return require_owner(error,error_size,"player.event-reset.scalar-owner");
    /* Original case128 accepts these two scalars before assigning mnwP.
     * A saved-bank portability refusal must retain that same source prefix.
     * Admission/bind above remains strict; no controller or sampler runs here. */
    {
        BH_PWORK *player=&owner->source.player;
        player->mtn_add=65536;
        input->player_actor->motion_add=player->mtn_add;
        player->flg=*flags|0x10u;
        *flags=input->player_entity->flags=input->player_action->flags=player->flg;
    }
    /* Resolve without rebuilding a bridge still borrowed by mnwPb. */
    MN_WORK *motion=NULL;
    if(bank==owner->player_motion_bank)motion=owner->player_motion;
    else if(bank==owner->player_previous_motion_bank)motion=owner->player_previous_motion;
    else motion=event_source_bank(owner,bank);
    if(!motion) {
        /* Room-authored motion can replace both transient actor banks.
         * The saved plmthp resource still belongs to Monitor's installed player.
         * Adapt it without retiring either bridge borrowed by live source work. */
        if(owner->player_reset_motion &&
            (owner->source.player.mnwP==owner->player_reset_motion ||
             owner->source.player.mnwPb==owner->player_reset_motion ||
             owner->source.system.plmthp==owner->player_reset_motion))
            return require_owner(error,error_size,"player.event-reset.saved-bank-borrowed");
        if(!refresh_player_motion(bank,&owner->player_reset_motion_bank,
                &owner->player_reset_motion_snapshot,&owner->player_reset_motion_bridge,
                &owner->player_reset_motion, NULL))
            return require_owner(error,error_size,"player.event-reset.saved-bank-owner");
        motion=owner->player_reset_motion;
    }
    const int result=recvx_player_event_reset(input->player_actor,input->player_entity,
        input->player_action,bank,flags,input->player_status_flags);
    if(result)return result;
    BH_PWORK *player=&owner->source.player;
    player->mtn_add=input->player_actor->motion_add;player->mnwP=motion;
    memcpy(&player->mode0,input->player_actor->mode,4);
    player->flg=*flags;player->stflg=*input->player_status_flags;
    owner->source.player_motion_count=bank->slot_count;
    owner->player_reset_entry_bank=bank;
    owner->player_reset_entry_motion=input->player_actor->motion_number;
    owner->player_reset_entry_frame=input->player_actor->frame;
    /* Retire the native traversal gate only after the original reset fields
     * have reached the same source owner. Genuine duplicate begin stays strict.
     * Do not release ATR occupancy/kdnp here: original case128 does neither. */
    owner->player_stair_active=0;
    return RECVX_ROOM_OK;
}

static int publish_player_source_prefix(RecvxActorGraphRoomOwner *owner,
    const RecvxActorGraphFrameInput *input,int death_points);

int recvx_room_actor_graph_player_stair(RecvxRoomRuntimeView *room,
    const RecvxActorGraphFrameInput *input,int begin,unsigned index,unsigned down,
    RecvxPlayerFloorState *floor,char *error,size_t error_size)
{
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!input || !floor || !input->state_flags_owner || !input->game_flags_owner ||
        recvx_room_actor_graph_validate(room,owner,error,error_size) ||
        bind_player_source(owner,input,error,error_size) || !source_state_bind(input,owner))
        return require_owner(error,error_size,"player stair room/frame owner required");
    if(begin && owner->player_stair_active)
        return require_owner(error,error_size,"player stair already occupied");
    RecvxRoomCollisionRecord box_misc[64],box_floors[64];RecvxRoomCollisionView box_floor_view;
    if(recvx_room_actor_graph_dynamic_floors(room,box_misc,box_floors,&box_floor_view,error,error_size))
        return RECVX_ROOM_REQUIRED;
    if(refresh_source_collision(room,owner,error,error_size))return RECVX_ROOM_REQUIRED;
    owner->source.player_weapon_effect=input->weapon_effect;
    owner->source.player_weapon_context=input->weapon_context;
    const int result=recvx_actor_source_player_stair(&owner->source,begin,index,down);
    owner->source.player_weapon_effect=NULL;owner->source.player_weapon_context=NULL;
    if(result) {
        fprintf(stderr,"Native boundary failure: boundary=player.stair.source dependency=player-stair-family caller=%s stage=%u room=%u generation=%llu record=%u begin=%d mode=%u/%u/%u/%u reason=%s\n",
            begin==2?"bhKaidanPlayerMotion":begin?"bhCheckExmAtari":"bhControlPlayer",
            input->stage,input->room_number,(unsigned long long)owner->room_generation,index,begin,
            owner->source.player.mode0,owner->source.player.mode1,owner->source.player.mode2,
            owner->source.player.mode3,owner->source.failure?owner->source.failure:"owner required");
        if(error && error_size)snprintf(error,error_size,"player stair source: %s",
            owner->source.failure?owner->source.failure:"owner required");
        return result==RECVX_ACTOR_SOURCE_INVALID?RECVX_ROOM_BAD_MODEL:RECVX_ROOM_REQUIRED;
    }
    BH_PWORK *p=&owner->source.player;
    /* The source stair controller can reach Dansa status0x20000 on its
     * landing frame before the projected mode is retired. Every continuous
     * traversal uses the original common collision tail on this same work;
     * the detached host pair cannot consume the live Dansa pointer owner. */
    if(!begin && player_source_collision(room,owner))
        return require_owner(error,error_size,owner->source.failure?
            owner->source.failure:"player traversal source collision required");
    PlayerFrameProjection staged;
    if(stage_player_frame(owner,input,&staged,error,error_size))return RECVX_ROOM_REQUIRED;
    RecvxPlayerFloorState next_floor=*floor;
    if(!begin) {
        RecvxPlayerCollisionState collision={p->flg,p->stflg,p->psh_ct,p->flr_no};
        staged.collision.radius_target=owner->player_expansion->arp;
        staged.collision.mode0=p->mode0;
        staged.action.flags=collision.flags;staged.action.status=collision.status;
        memcpy(staged.action.stop_position,staged.collision.stop_position,12);
        if(collision.flags&0x200000u) {
            staged.action.camera_target_x=staged.action.stop_position[0];
            staged.action.camera_target_z=staged.action.stop_position[2];
            staged.action.camera_target_valid=1;
        }
        next_floor.flags=collision.flags;next_floor.status=collision.status;next_floor.flags2=p->flg2;
        const int status=recvx_player_floor_control(&room->collision,&box_floor_view,p->flr_no,
            staged.entity.position,p->ay,input->player_radius,
            staged.collision.forward_position[0],staged.collision.forward_position[2],
            staged.collision.radius_current,&next_floor);
        if(status) {
            if(error && error_size)snprintf(error,error_size,"player traversal floor status=%d flags=0x%x status=0x%x floor=%d xyz=%.4f/%.4f/%.4f",status,p->flg,p->stflg,p->flr_no,p->px,p->py,p->pz);
            return status;
        }
        staged.action.status=next_floor.status;staged.actor.flags2=next_floor.flags2;
        staged.entity.flags=collision.flags;staged.entity.status_flags=next_floor.status;
        for(unsigned i=0;i<input->player_node_count;++i) {
            memcpy(owner->player_nodes[i].pos,staged.pose[i].position,12);
            memcpy(owner->player_nodes[i].ang,staged.pose[i].angles,12);
        }
        /* Floor and collision are accepted before Head. Publish their same
         * owner prefix even if a later target/model consumer refuses. */
        if(recvx_player_action_workspace_write(input->player_expansion_workspace,
            input->player_workspace_size,&staged.action,&staged.collision))return RECVX_ROOM_REQUIRED;
        p->flg=staged.action.flags;p->stflg=next_floor.status;p->flg2=staged.actor.flags2;
        p->psh_ct=(short)collision.push_count;memcpy(&p->px,staged.entity.position,12);
        const int head_result=recvx_actor_source_player_head(&owner->source);
        const int head_projection=publish_player_source_prefix(owner,input,0);
        *floor=next_floor;
        for(unsigned i=0;i<input->player_node_count;++i) {
            memcpy(staged.pose[i].angles,owner->player_nodes[i].ang,12);
            memcpy(input->player_pose[i].angles,owner->player_nodes[i].ang,12);
        }
        if(head_result || head_projection)return require_owner(error,error_size,
            owner->source.failure?owner->source.failure:head_projection?"player.stair.head-projection":"player.stair.head");
        if(player_source_root(owner,&staged.entity,error,error_size) ||
            recvx_room_calc_tree(staged.pose,input->player_node_count,staged.work,
                staged.entity.matrix,error,error_size))return RECVX_ROOM_REQUIRED;
        if(stage_player_lighter(input,&staged,error,error_size))return RECVX_ROOM_REQUIRED;
        if(recvx_player_action_workspace_write(input->player_expansion_workspace,
            input->player_workspace_size,&staged.action,&staged.collision))return RECVX_ROOM_REQUIRED;
        /* Services consume the original owner and publish derived views. */
        p->flg=staged.action.flags;p->stflg=staged.action.status;p->flg2=staged.actor.flags2;
        p->psh_ct=(short)collision.push_count;memcpy(&p->px,staged.entity.position,12);
        memcpy(p->mtx[0],staged.entity.matrix,64);
        for(unsigned i=0;i<input->player_node_count;++i) {
            memcpy(owner->player_nodes[i].pos,staged.pose[i].position,12);
            memcpy(owner->player_nodes[i].ang,staged.pose[i].angles,12);
            memcpy(owner->player_model_work[i].mtx,staged.work[i].matrix,64);
        }
    }
    if(!begin) {
        /* Common bhControlPlayer retirement follows floor/Head/model. Entry
         * calls only establish traversal and must not run this tail. */
        const int tail=recvx_actor_source_player_basic_pose(&owner->source,1);
        staged.actor.flags2=p->flg2;next_floor.flags2=p->flg2;
        const int projection=publish_player_source_prefix(owner,input,0);
        *floor=next_floor;
        if(tail || projection)return require_owner(error,error_size,owner->source.failure?
            owner->source.failure:projection?"player.stair.retirement-projection":"player.stair.retirement");
    }
    owner->player_stair_active=p->mode0==1 && !p->mode1 && (p->mode2>=14 && p->mode2<=17);
    /* Continuous traversal just ran the complete common ground/capsule
     * tail. Entry calls retain their existing capsule-only publication. */
    if(begin && recvx_actor_source_player_capsule(&owner->source))
        return require_owner(error,error_size,owner->source.failure?
            owner->source.failure:"player stair capsule publication required");
    for(unsigned i=0;i<room->collision.counts[1];++i)
        room->collision.records[1][i].attributes=owner->source_misc[i].attr;
    staged.action.stair_pending=0;
    commit_player_frame(owner,input,&staged);*floor=next_floor;
    owner->source.wall_frame_prefix=0;
    fprintf(stderr,"Player source stair: begin=%d active=%u mode=%u/%u/%u/%u motion=%u frame=%d floor=%d position=%.5f,%.5f,%.5f generation=%llu\n",
        begin,owner->player_stair_active,p->mode0,p->mode1,p->mode2,p->mode3,p->mtn_no,p->frm_no,
        p->flr_no,p->px,p->py,p->pz,(unsigned long long)owner->room_generation);
    return RECVX_ROOM_OK;
}

/* bhControlPlayer reaches floor after contact/wall, before head/model.
 * Borrow the existing Monitor floor/index only as derived publications;
 * BH_PWORK and live callback flags retain every accepted source write. */
static int player_script_floor(RecvxRoomRuntimeView *room,
    RecvxActorGraphRoomOwner *owner,const RecvxActorGraphFrameInput *input,
    char *error,size_t error_size)
{
    if(!input->player_floor || !input->player_floor_index_owner || !input->callback_flags_owner)
        return require_owner(error,error_size,"player.script-floor.owner");
    RecvxRoomCollisionRecord misc[64],floors[64];RecvxRoomCollisionView dynamic;
    if(recvx_room_actor_graph_dynamic_floors(room,misc,floors,&dynamic,error,error_size))
        return RECVX_ROOM_REQUIRED;
    /* Wall/contact can have changed the source records in this same pass. */
    const ATR_WORK *groups[3]={NULL,owner->source_misc,owner->source_floors};
    for(unsigned g=1;g<3;++g)for(unsigned i=0;i<room->collision.counts[g];++i) {
        const ATR_WORK *source=&groups[g][i];
        RecvxRoomCollisionRecord *target=&room->collision.records[g][i];
        target->flags=source->flg;target->type=source->type;target->id=source->id;target->floor=source->flr_no;
        target->attributes=source->attr;memcpy(target->parameters,&source->prm0,4);
        memcpy(target->position,&source->px,12);memcpy(target->extent,&source->w,12);
    }
    BH_PWORK *p=&owner->source.player;
    const EXP_WORK *e=owner->player_expansion;
    RecvxPlayerFloorState next=*input->player_floor;
    next.flags=p->flg;next.status=p->stflg;next.flags2=p->flg2;
    next.sound=p->flr_snd;next.foot_effect=p->footeff;
    next.callback_flags=*input->callback_flags_owner;
    memcpy(&next.floor_index,input->player_floor_index_owner,sizeof(next.floor_index));
    owner->source.wall_frame_prefix=1;
    const int result=recvx_player_floor_control_prefix(&room->collision,&dynamic,p->flr_no,
        &p->px,p->ay,p->ar,e->fpx,e->fpz,e->arn,&next);
    /* RM9280 SCD1 EVT+0x348 checks callback bit 22 for floor 2 before
     * starting the escape. Keep physical floor and sound, even while
     * crawling through the exit. Leave other floor records alone. */
    const RecvxSteveFinish *finish=&owner->source.steve_finish;
    if(!result && next.floor_index==2 && finish->kind==2u && p->hp<0 &&
       finish->attacker.room_generation==owner->room_generation &&
       finish->player==(unsigned)owner->source.system.ply_id)
        next.callback_flags&=~0x200u;
    /* Publish even on refusal: the shared source body has no rollback. */
    p->stflg=next.status;p->flg2=next.flags2;p->flr_snd=next.sound;p->footeff=next.foot_effect;
    *input->callback_flags_owner=(*input->callback_flags_owner&~0x08000200u)|
        (next.callback_flags&0x08000200u);
    owner->source.system.cb_flg=*input->callback_flags_owner;
    *input->player_floor_index_owner=(uint32_t)next.floor_index;
    *input->player_floor=next;
    if(result && error && error_size)snprintf(error,error_size,
        "player.script-floor.source result=%d floor=%d",result,p->flr_no);
    return result;
}

/* A completed wall/floor call can precede a later actor/service/projection refusal.
 * Keep its accepted source prefix until the whole room frame is published. */
static int finish_wall_frame(RecvxActorGraphRoomOwner *owner,int result)
{
    if(result && owner->source.wall_frame_prefix)
        owner->source.wall_response_pending=1;
    if(!result)owner->source.wall_frame_prefix=0;
    return result;
}

/* Scalar publication has no sampler or model evaluation. It is also used
 * on refusal, where the original controller has already accepted a prefix. */
static int publish_player_source_prefix(RecvxActorGraphRoomOwner *owner,
    const RecvxActorGraphFrameInput *input,int death_points)
{
    const BH_PWORK *p=&owner->source.player;
    RecvxRoomActorState *a=input->player_actor;
    RecvxPlayerActionWork *w=input->player_action;
    memcpy(a->mode,&p->mode0,4);a->flags2=p->flg2;
    a->floor=p->flr_no;a->previous_floor=p->flr_nob;
    a->motion_bank=player_bank_projection(owner,p->mnwP);
    a->previous_motion_bank=player_bank_projection(owner,p->mnwPb);
    a->motion_number=p->mtn_no;a->frame=p->frm_no;a->motion_add=p->mtn_add;
    a->motion_mode=p->mtn_md;a->frame_mode=p->frm_mode;a->motion_attributes=p->mtn_attr;
    a->motion_type=p->mtn_tp;a->interpolation_rate=p->hokan_rate;a->interpolation_count=p->hokan_count;
    a->counters[0]=p->ct0;a->counters[1]=p->ct1;a->counters[2]=p->ct2;a->counters[3]=p->ct3;
    memcpy(a->previous_position,&p->pxb,12);
    a->previous_angles[0]=p->axb;a->previous_angles[1]=p->ayb;a->previous_angles[2]=p->azb;
    project_source_entity(p,input->player_entity);
    w->flags=p->flg;w->status=p->stflg;w->speed=p->spd;
    w->turn_target_y=p->ayp;w->turn_ticks=owner->player_expansion->yrct;
    const int projection=recvx_player_action_workspace_read(input->player_expansion_workspace,
        input->player_workspace_size,w,input->player_collision);
    *input->player_hp=p->hp;*input->player_status_flags=p->stflg;
    *input->player_attack_flags=p->at_flg;*input->player_push_count=p->psh_ct;
    if(input->player_floor)input->player_floor->flags2=p->flg2;
    *input->state_flags_owner=owner->source.system.st_flg;
    *input->game_flags_owner=owner->source.system.gm_flg;
    if(death_points && input->player_death_point_flags)*input->player_death_point_flags=owner->source.system.pt_flg;
    /* WallEx may mutate ATR before a later source refusal. Publish those
     * same records, including group0, without re-running either query. */
    RecvxRoomRuntimeView *room=owner->room_binding;
    const ATR_WORK *groups[3]={owner->source_walls,owner->source_misc,owner->source_floors};
    for(unsigned g=0;g<3;++g)for(unsigned i=0;i<room->collision.counts[g];++i) {
        const ATR_WORK *src=&groups[g][i];
        RecvxRoomCollisionRecord *dst=&room->collision.records[g][i];
        dst->flags=src->flg;dst->type=src->type;dst->id=src->id;dst->floor=src->flr_no;
        dst->attributes=src->attr;memcpy(dst->parameters,&src->prm0,4);
        memcpy(dst->position,&src->px,12);memcpy(dst->extent,&src->w,12);
    }
    for(unsigned i=0;i<input->player_node_count;++i) {
        memcpy(input->player_pose[i].position,owner->player_nodes[i].pos,12);
        memcpy(input->player_pose[i].angles,owner->player_nodes[i].ang,12);
        input->player_work[i].flags=owner->player_model_work[i].flg;
        memcpy(input->player_work[i].matrix,owner->player_model_work[i].mtx,64);
    }
    return projection;
}

/* Seven points in room space, advanced only by the player's death tick.
 * The drawing paths (including retained and reflected frames) only read. */
static void steve_settle_chain(RecvxSteveFinish *f,const RecvxRoomObjectWork *work,int yaw)
{
    if(!f->age || f->chain_age==f->age)return;
    const float angle=(float)yaw*0.0000958738f;
    const float sn=sinf(angle),cs=cosf(angle);
    const float *hip=work[2].matrix+12;
    const float floor_y=f->origin[1]+0.22f;
    const float scale=f->kind==2u?1.0f:0.75f;
    const float step=0.43f*scale;
    const float t=fminf(1.0f,(float)f->age/24.0f);
    const float travel=f->kind==2u?RECVX_STEVE_TORSO_OFFSET*t*t*(3.0f-2.0f*t):0.0f;
    const float fall=fminf(1.0f,fmaxf(0.0f,((float)f->age-24.0f)/14.0f));
    const float load=sinf((float)f->crawl_steps*0.19634954f);
    const float lift=RECVX_STEVE_TORSO_LIFT*fall*fall*(3.0f-2.0f*fall)+0.12f*load*load;
    const float anchor[3]={hip[0]-sn*travel,hip[1]+(f->kind==1u?1.1f:lift),hip[2]-cs*travel};
    if(!f->chain_age) {
        for(unsigned i=0;i<7u;++i) {
            float *pos=f->chain[i];
            pos[0]=anchor[0]-sn*0.06f*(float)i;
            pos[1]=anchor[1]-step*(float)i;
            pos[2]=anchor[2]-cs*0.06f*(float)i;
            memcpy(f->previous_chain[i],pos,3u*sizeof(float));
        }
    }
    f->chain_age=f->age;
    /* Rest the free end on the floor. A short pull can move the near
     * end, but never drag the entire mesh around the room or respawn it. */
    if(f->kind==2u && f->grounded && !f->chain_released) {
        if(f->age==f->grounded)memcpy(f->chain_contact,anchor,sizeof(anchor));
        const float dx=anchor[0]-f->chain_contact[0],dz=anchor[2]-f->chain_contact[2];
        if(f->split_age || dx*dx+dz*dz>=1.44f || f->age>=f->grounded+60u)
            f->chain_released=1u;
    } else if(f->kind==1u && f->age>13u)f->chain_released=1u;
    const int pinned=!f->chain_released;
    for(unsigned i=0;i<7u;++i) {
        float *pos=f->chain[i],*prev=f->previous_chain[i];
        const float drag=pos[1]<=floor_y+0.001f?0.49f:0.97f;
        const float slide=(f->age<=9u?0.015f:0.0f)*(0.4f+0.1f*(float)i);
        for(unsigned k=0;k<3u;++k) {
            const float old=pos[k];
            pos[k]+=(old-prev[k])*drag;
            prev[k]=old;
        }
        pos[0]-=sn*slide;
        pos[1]-=0.119f;
        pos[2]-=cs*slide;
    }
    for(unsigned pass=0;pass<6u;++pass) {
        if(pinned)memcpy(f->chain[0],anchor,sizeof(anchor));
        for(unsigned i=1;i<7u;++i) {
            float *a=f->chain[i-1u],*b=f->chain[i];
            const float dx=b[0]-a[0],dy=b[1]-a[1],dz=b[2]-a[2];
            const float distance=sqrtf(dx*dx+dy*dy+dz*dz);
            if(distance<0.0001f)continue;
            const float ratio=(distance-step)/distance;
            const float share=(i==1u && pinned)?0.0f:0.5f;
            for(unsigned k=0;k<3u;++k) {
                const float shift=(b[k]-a[k])*ratio;
                a[k]+=share*shift;
                b[k]-=(1.0f-share)*shift;
            }
        }
        for(unsigned i=0;i<7u;++i)
            f->chain[i][1]=fmaxf(floor_y,f->chain[i][1]);
    }
}

static int player_selected_frame(RecvxRoomRuntimeView *room,
    const RecvxActorGraphFrameInput *input,int non_action,char *error,size_t error_size)
{
    RecvxActorGraphRoomOwner *o=room?room->actor_graph_owner:NULL;
    if(!input || !input->state_flags_owner || !input->game_flags_owner ||
       !input->player_death_point_flags || !input->player_death_task_flags ||
       !input->player_death_gameover_modes || !input->player_death_fade_alpha ||
       !input->player_death_fade_red || !input->player_death_fade_green ||
       !input->player_death_fade_blue || !input->player_resource ||
       recvx_room_actor_graph_validate(room,o,error,error_size) ||
       bind_player_source(o,input,error,error_size) || !source_state_bind(input,o) ||
       refresh_source_collision(room,o,error,error_size))
        return require_owner(error,error_size,"player.normal-death.frame-owner");
    RecvxActorSourceState *s=&o->source;BH_PWORK *p=&s->player;
    const RecvxRoomMotionBank *previous=player_bank_projection(o,p->mnwPb);
    if(!previous)return require_owner(error,error_size,"player.normal-death.previous-bank");
    /* Periodic damage immediately precedes this selected player dispatch;
     * an active stair intentionally bypasses the general host importer. */
    p->hp=*input->player_hp;p->stflg=*input->player_status_flags;
    s->player_previous_motion_count=previous->slot_count;
    s->system.pt_flg=*input->player_death_point_flags;
    s->death_borrow.task_flags=input->player_death_task_flags;
    s->death_borrow.gameover_modes=input->player_death_gameover_modes;
    s->death_borrow.fade_alpha=input->player_death_fade_alpha;
    s->death_borrow.fade_red=input->player_death_fade_red;
    s->death_borrow.fade_green=input->player_death_fade_green;
    s->death_borrow.fade_blue=input->player_death_fade_blue;
    s->player_resource=input->player_resource;
    s->player_weapon_effect=input->weapon_effect;s->player_weapon_context=input->weapon_context;
    int result=non_action ? recvx_actor_source_player_non_action(s) : recvx_actor_source_player_death(s);
    if(p->mode0==3u)o->player_stair_active=0;
    s->player_resource=NULL;s->player_weapon_effect=NULL;s->player_weapon_context=NULL;
    memset(&s->death_borrow,0,sizeof(s->death_borrow));
    int projection=publish_player_source_prefix(o,input,1);
    if(result || projection) {
        if(error && error_size)snprintf(error,error_size,"player.normal-death.source: %s",
            s->failure?s->failure:projection?"workspace projection required":"owner required");
        return finish_wall_frame(o,RECVX_ROOM_REQUIRED);
    }
    result=player_script_floor(room,o,input,error,error_size);
    if(!result)result=recvx_actor_source_player_script_tail(s,0);
    projection=publish_player_source_prefix(o,input,1);
    if(result || projection)return finish_wall_frame(o,require_owner(error,error_size,
        s->failure?s->failure:projection?"player.normal-death.workspace":"player.normal-death.floor"));
    /* Scalar/pose prefix is already published. Evaluate the same live model
     * once here; a later node refusal retains all accepted matrix writes. */
    result=player_source_root(o,input->player_entity,error,error_size);
    if(!result && p->wpnr_no==1) {
        /* Reuse the previous body and arm anchors. The IK service evaluates
         * the tree itself and commits only after the complete solve. */
        float target[3];
        if(input->player_node_count<=9u || input->player_node_count!=o->player_node_count ||
           p->mlwP->obj_num!=input->player_node_count)
            return finish_wall_frame(o,require_owner(error,error_size,"player.lighter.model-owner"));
        result=recvx_player_lighter_pose(input->player_action->player_id,
            input->player_work[4].matrix,input->player_work[6].matrix,
            input->player_entity->matrix,input->player_pose,input->player_work,
            input->player_node_count,target,error,error_size);
        if(!result)for(unsigned i=7u;i<=9u;++i)
            memcpy(o->player_nodes[i].ang,input->player_pose[i].angles,12);
    } else if(!result)result=recvx_room_calc_tree(input->player_pose,input->player_node_count,
        input->player_work,input->player_entity->matrix,error,error_size);
    memcpy(p->mtx[0],input->player_entity->matrix,64);
    for(unsigned i=0;i<input->player_node_count;++i) {
        o->player_model_work[i].flg=input->player_work[i].flags;
        memcpy(o->player_model_work[i].mtx,input->player_work[i].matrix,64);
    }
    if(result)return finish_wall_frame(o,result);
    /* Capture the last sampled death frame (the motion counter has
     * wrapped), never the first knee contact. Motion 26 is a fallback. */
    RecvxSteveFinish *finish=&s->steve_finish;
    if(!non_action && finish->kind && p->hp<0 &&
       finish->attacker.room_generation==o->room_generation &&
       finish->player==(unsigned)s->system.ply_id &&
       input->player_node_count>=22u && input->player_node_count<=RECVX_PLAYER_APPEARANCE_JOINTS) {
        steve_settle_chain(finish,input->player_work,p->ay);
        if(finish->kind==2u && !finish->lower_count &&
           (finish->grounded || (p->mode3==1u && p->mtn_no==25u && p->frm_no==0 && finish->age>1u))) {
            finish->lower_count=(unsigned)input->player_node_count;
            for(unsigned i=0;i<finish->lower_count;++i) {
                finish->lower_pose[i]=input->player_pose[i];
                finish->lower_work[i]=input->player_work[i];
                for(unsigned axis=0;axis<3u;++axis)
                    finish->lower_work[i].matrix[12u+axis]+=finish->origin[axis]-input->player_entity->position[axis];
            }
        }
    }
    result=recvx_actor_source_player_script_tail(s,1);
    projection=publish_player_source_prefix(o,input,1);
    if(result || projection)return finish_wall_frame(o,require_owner(error,error_size,
        s->failure?s->failure:projection?"player.normal-death.workspace":"player.normal-death.ground"));
    return finish_wall_frame(o,RECVX_ROOM_OK);
}

int recvx_room_actor_graph_player_death(RecvxRoomRuntimeView *room,
    const RecvxActorGraphFrameInput *input,char *error,size_t error_size)
{return player_selected_frame(room,input,0,error,error_size);}

int recvx_room_actor_graph_player_non_action(RecvxRoomRuntimeView *room,
    const RecvxActorGraphFrameInput *input,char *error,size_t error_size)
{return player_selected_frame(room,input,1,error,error_size);}

/* A delta witness acknowledges accepted external writes immediately, even
 * when a sleeping object never reaches its later controller/publication.
 * Source-only writes remain authoritative when the view has not changed.
 * Do not acknowledge aspect/link/model data that this import never reads. */
static void import_object_scalars(O_WRK *work,const RecvxRoomEntityState *view,
    RecvxRoomEntityState *witness)
{
    if(view->flags!=witness->flags)work->flg=view->flags;
    witness->flags=view->flags;
    if(view->status_flags!=witness->status_flags)work->stflg=view->status_flags;
    witness->status_flags=view->status_flags;
    if(view->model_flags!=witness->model_flags)work->mdflg=view->model_flags;
    witness->model_flags=view->model_flags;
    if(memcmp(view->position,witness->position,12))memcpy(&work->px,view->position,12);
    memcpy(witness->position,view->position,12);
    if(memcmp(view->angles,witness->angles,12))memcpy(&work->ax,view->angles,12);
    memcpy(witness->angles,view->angles,12);
}

/* event.c Player_controll 128 writes bhCetask->work. Event_init keeps
 * that selection across task reuse. This is not Sub_controll's emtp lookup. */
int recvx_room_actor_graph_player_reset_object(RecvxRoomRuntimeView *room,
    unsigned index, const RecvxRoomMotionBank *bank, char *error, size_t error_size)
{
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (recvx_room_actor_graph_validate(room, owner, error, error_size))
        return RECVX_ROOM_REQUIRED;
    if (index >= room->object_count || index >= 128u)
        return fail(error, error_size, "event.player128.object.index");
    if (index < 4u || owner->room_binding != room ||
        owner->source.room_generation != owner->room_generation ||
        owner->source.system.obwp != owner->source.objects ||
        !room->object_motion_state || index >= room->object_motion_capacity)
        return require_owner(error, error_size, "event.player128.object.owner");
    O_WRK *work = &owner->source.objects[index];
    RecvxRoomActorState *motion = &room->object_motion_state[index];
    if (work->idx_ct != (int)index || work->id != room->objects[index].id ||
        motion->pool_slot != index || motion->id != work->id)
        return require_owner(error, error_size, "event.player128.object.identity");

    RecvxRoomEntityState *view = &room->object_state[index];
    RecvxRoomEntityState *witness = &owner->wire_projection[index];
    import_object_scalars(work, view, witness);
    work->mtn_add = 65536;
    motion->motion_add = work->mtn_add;
    work->flg |= 0x10u;
    witness->flags = view->flags = work->flg;

    /* The scalar prefix survives a missing or stale saved bank. */
    if (!bank || bank != owner->player_previous_motion_bank ||
        !owner->player_previous_motion || owner->source.system.plmthp != owner->player_previous_motion ||
        !owner->player_previous_motion_snapshot ||
        memcmp(owner->player_previous_motion_snapshot, bank, sizeof(*bank)))
        return require_owner(error, error_size, "event.player128.object.saved-bank");
    work->mnwP = owner->source.system.plmthp;
    motion->motion_bank = bank;
    work->mode0 = 1;
    work->mode1 = 0;
    work->mode2 = 0;
    work->mode3 = 0;
    memcpy(motion->mode, &work->mode0, 4);
    work->stflg &= ~0x10000u;
    witness->status_flags = view->status_flags = work->stflg;
    work->flg &= ~0x210000u;
    witness->flags = view->flags = work->flg;
    return RECVX_ROOM_OK;
}

/* Sub_controll 128 can inherit a static object from scd0. On PS2,
 * SYS.emtp + 4*id then lands in the unused SYS.txb shorts for some IDs
 * (802 -> 0x1be58). main.c clears SYS, and txb has no subsequent writer.
 * Resolve only a full word in that zero region. Never index past emtp on
 * the host or interpret a texture handle as an MN_WORK pointer. */
int recvx_room_actor_graph_subcontrol_object(RecvxRoomRuntimeView *room,
    unsigned index, char *error, size_t error_size)
{
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (recvx_room_actor_graph_validate(room, owner, error, error_size) ||
        index < 4u || index >= room->object_count || index >= 128u ||
        !room->object_motion_state || index >= room->object_motion_capacity)
        return require_owner(error, error_size, "event.sub128.object.owner");
    O_WRK *work = &owner->source.objects[index];
    RecvxRoomActorState *motion = &room->object_motion_state[index];
    const uint32_t offset = 0x1b1d0u + 4u * work->id;
    if (work->idx_ct != (int)index || work->id != room->objects[index].id ||
        motion->pool_slot != index || motion->id != work->id ||
        work->mlwP != &owner->object_models[index] || work->type != 0u ||
        offset < 0x1bdf0u || offset + 4u > 0x1bff0u)
        return require_owner(error, error_size, "event.sub128.object.bank");

    RecvxRoomEntityState *view = &room->object_state[index];
    RecvxRoomEntityState *witness = &owner->wire_projection[index];
    import_object_scalars(work, view, witness);
    work->mnwP = NULL;
    work->mode0 = 1;
    work->mode2 = 0;
    *(unsigned char *)&work->ct2 = 0; /* PS2 and MSVC x64 are little endian. */
    work->stflg &= ~0x10000u;
    work->flg &= ~0x200000u;
    motion->motion_bank = NULL;
    motion->mode[0] = work->mode0;
    motion->mode[2] = work->mode2;
    motion->counters[2] = work->ct2;
    witness->status_flags = view->status_flags = work->stflg;
    witness->flags = view->flags = work->flg;
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_event_object_position(RecvxRoomRuntimeView *room,
    unsigned index, float **position)
{
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!position)return RECVX_ROOM_BAD_ARGUMENT;
    *position=NULL;
    if(recvx_room_actor_graph_validate(room,owner,NULL,0))return RECVX_ROOM_REQUIRED;
    if(index>=room->object_count || index>=128u)return RECVX_ROOM_BAD_ARGUMENT;
    if(index<4u)return RECVX_ROOM_REQUIRED;
    O_WRK *work=&owner->source.objects[index];
    import_object_scalars(work,&room->object_state[index],&owner->wire_projection[index]);
    *position=&work->px;
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_event_object_position_publish(RecvxRoomRuntimeView *room,
    unsigned index, unsigned axis)
{
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(recvx_room_actor_graph_validate(room,owner,NULL,0))return RECVX_ROOM_REQUIRED;
    if(index>=room->object_count || index>=128u || axis>=3u)return RECVX_ROOM_BAD_ARGUMENT;
    if(index<4u)return RECVX_ROOM_REQUIRED;
    const float value=(&owner->source.objects[index].px)[axis];
    room->object_state[index].position[axis]=value;
    owner->wire_projection[index].position[axis]=value;
    return RECVX_ROOM_OK;
}

/* Source failures may contain formatted addresses. Export only fixed
 * categories, and keep the original local diagnostic unchanged. */
static const char *actor_frame_reason(const char *failure)
{
    static const struct { const char *prefix, *category; } categories[] = {
        {"zombie Move", "zombie.move-owner"},
        {"zombie controller", "zombie.controller"},
        {"zombie damage", "zombie.damage"},
        {"zombie motion", "zombie.motion"},
        {"zombie push", "zombie.push"},
        {"zombie stair", "zombie.stair"},
        {"zombie tracker", "zombie.tracker"},
        {"zombie steering", "zombie.steering"},
        {"zombie.acid.", "zombie.acid"},
        {"zombie ", "zombie.other"},
        {"actor.route.", "actor.route"},
        {"actor.motion.", "actor.motion"},
        {"enemy.scan.", "enemy.scan"},
        {"enemy.seplay.", "enemy.seplay"},
        {"enemy.sound.", "enemy.sound"},
        {"enemy.wall", "enemy.wall"},
        {"wall.", "wall.collision"},
        {"effect.", "effect.control"},
        {"blood.", "blood.effect"},
        {"player.", "player.control"}
    };
    if (failure) {
        for (size_t i = 0; i < sizeof(categories) / sizeof(categories[0]); ++i)
            if (!strncmp(failure, categories[i].prefix, strlen(categories[i].prefix)))
                return categories[i].category;
    }
    return "unclassified";
}

int recvx_room_actor_graph_frame(RecvxRoomRuntimeView *room,
    RecvxActorGraphRoomOwner *owner, const RecvxActorGraphFrameInput *input,
    int *player_script_executed, char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!room || !owner || !input ||
        recvx_room_actor_graph_validate(room, owner, error, error_size))
        return RECVX_ROOM_REQUIRED;
    if(!input->state_flags_owner || !input->game_flags_owner ||
        !input->player_death_point_flags || *input->state_flags_owner!=input->state_flags ||
        *input->game_flags_owner!=input->game_flags)
        return require_owner(error,error_size,"actor.frame.system-flags-owner");
    if (bind_player_source(owner, input, error, error_size) != RECVX_ROOM_OK)
        return RECVX_ROOM_REQUIRED;
    if (!source_state_bind(input, owner))
        return require_owner(error, error_size, "actor graph source frame input required");
    /* Import only externally changed scalar fields, including a crane target
     * first selected later in this source scan. Source-owned values survive. */
    for(unsigned i=0;i<room->object_count;++i) {
        O_WRK *object=&owner->source.objects[i];
        import_object_scalars(object,&room->object_state[i],&owner->wire_projection[i]);
    }
    /* Host event writes reach the same source ATR records before control.
     * Source writes are projected back after a successful frame below. */
    ATR_WORK *collision_groups[3]={owner->source_walls,owner->source_misc,owner->source_floors};
    if(refresh_source_collision(room,owner,error,error_size))return RECVX_ROOM_REQUIRED;
    /* Original actor writes and random draws are one accepted prefix.
     * Borrow the bound SYS stream directly, including on later refusal. */
    int result = initialize_source_actors(owner, error, error_size);
    if (result == RECVX_ROOM_OK) {
        /* Enemy gun impacts share the existing player/native effect pool.
         * Borrow only for this scan, after initializer calls have completed. */
        owner->source.player_weapon_effects=input->effects;
        owner->source.player_weapon_sparks=input->sparks;
        owner->source.player_weapon_effect=input->weapon_effect;
        owner->source.player_weapon_context=input->weapon_context;
        owner->source.death_borrow.task_flags=input->player_death_task_flags;
        const uint32_t point_flags=*input->player_death_point_flags;
        owner->source.system.pt_flg=point_flags;
        /* Borrow light 2 during the original Enemy pass. Publish accepted
         * room writes even if a later source service refuses. */
        LGT_WORK light={0};
        RecvxRoomLightView *view=room->light_count>2u &&
            room->light_count<=RECVX_ROOM_RUNTIME_MAX_LIGHTS?&room->lights[2]:NULL;
        int albinoid_room=0;
        for(unsigned i=0;view && i<owner->source.system.ewk_n && i<128u;++i)
            if((owner->source.actors[i].id==22u || owner->source.actors[i].id==17u) &&
               (owner->source.actors[i].flg&1u)) {
                albinoid_room=1;
                break;
            }
#define ALBINOID_LIGHT_FIELDS(F) \
        F(flg, flags) F(type, type) F(aspd, aspect_speed) F(lkflg, link_flags) \
        F(lkno, link_number) F(lkono, link_object) F(lsrc, source) \
        F(px, px) F(py, py) F(pz, pz) F(lx, lx) F(ly, ly) F(lz, lz) \
        F(r, r) F(g, g) F(b, b) F(nr, near_range) F(fr, far_range) \
        F(mode, mode) F(ct0, ct0) F(ct1, ct1)
        if(albinoid_room) {
#define IMPORT_LIGHT(work_field,view_field) light.work_field=view->view_field;
            ALBINOID_LIGHT_FIELDS(IMPORT_LIGHT)
#undef IMPORT_LIGHT
            owner->source.adult_albinoid_room_light=&light;
        }
        owner->source.player_resource=input->player_resource;
        owner->source.material_weapons=input->material_weapons;
        result = recvx_actor_source_frame(&owner->source);
        owner->source.material_weapons=NULL;
        owner->source.player_resource=NULL;
        owner->source.adult_albinoid_room_light=NULL;
        if(albinoid_room) {
#define PUBLISH_LIGHT(work_field,view_field) view->view_field=light.work_field;
            ALBINOID_LIGHT_FIELDS(PUBLISH_LIGHT)
#undef PUBLISH_LIGHT
        }
#undef ALBINOID_LIGHT_FIELDS
        /* Encounter completion can end the scope in this scan. Publish
         * only the bits changed by the source before any later refusal. */
        const uint32_t game_delta=(owner->source.system.gm_flg^input->game_flags)&0x808c0u;
        const uint32_t state_delta=(owner->source.system.st_flg^input->state_flags)&0x800000u;
        const uint32_t point_delta=(owner->source.system.pt_flg^point_flags)&1u;
        *input->game_flags_owner=(*input->game_flags_owner&~game_delta)|(owner->source.system.gm_flg&game_delta);
        *input->state_flags_owner=(*input->state_flags_owner&~state_delta)|(owner->source.system.st_flg&state_delta);
        *input->player_death_point_flags=(*input->player_death_point_flags&~point_delta)|
            (owner->source.system.pt_flg&point_delta);
        owner->source.death_borrow.task_flags=NULL;
        owner->source.player_weapon_effects=NULL;
        owner->source.player_weapon_sparks=NULL;
        owner->source.player_weapon_effect=NULL;
        owner->source.player_weapon_context=NULL;
        if (result && error && error_size) {
            const int slot=owner->source.dispatch_slot;
            if (slot >= 0 && slot < 128) {
                const BH_PWORK *failed = &owner->source.actors[slot];
                fprintf(stderr, "Native boundary failure: boundary=actor.source.frame caller=bhControlEnemy "
                    "reason=%s room=%u/%u/%u frame=%u generation=%llu slot=%d resource_generation=%llu "
                    "id=%u type=%u mode=%u/%u/%u/%u motion=%u sample=%d floor=%d result=%d\n",
                    actor_frame_reason(owner->source.failure), input->stage, input->room_number,
                    input->room_case, input->game_frame, (unsigned long long)owner->room_generation,
                    slot, (unsigned long long)owner->source.slot_generation[slot],
                    (unsigned)failed->id, (unsigned)failed->type, (unsigned)failed->mode0,
                    (unsigned)failed->mode1, (unsigned)failed->mode2, (unsigned)failed->mode3,
                    (unsigned)failed->mtn_no, (int)failed->frm_no, (int)failed->flr_no, result);
            }
            if(slot>=0 && slot<128 && owner->source.actors[slot].id==4u) {
                const BH_PWORK *dog=&owner->source.actors[slot];
                fprintf(stderr,"Native boundary failure: boundary=actor.en04 caller=bhControlEnemy "
                    "room=%u/%u/%u tick=%u generation=%llu slot=%d owner=%llu mode=%u/%u/%u/%u "
                    "motion=%u frame=%d floor=%d player_floor=%d stair=%d hp=%d reason=%s\n",
                    input->stage,input->room_number,input->room_case,input->game_frame,
                    (unsigned long long)owner->room_generation,slot,
                    (unsigned long long)owner->source.slot_generation[slot],
                    dog->mode0,dog->mode1,dog->mode2,dog->mode3,(unsigned)dog->mtn_no,
                    (int)dog->frm_no,(int)dog->flr_no,(int)owner->source.player.flr_no,
                    dog->kdnp?(int)dog->kdnidx:-1,(int)dog->hp,
                    owner->source.failure ? owner->source.failure : "required");
            }
            if(slot>=0 && slot<128) snprintf(error,error_size,
                "actor graph source frame: slot=%d id=%u mode=%u/%u/%u/%u: %s",slot,
                owner->source.actors[slot].id,owner->source.actors[slot].mode0,
                owner->source.actors[slot].mode1,owner->source.actors[slot].mode2,
                owner->source.actors[slot].mode3,owner->source.failure ? owner->source.failure : "required");
            else snprintf(error,error_size,"actor graph source frame: %s",
                owner->source.failure ? owner->source.failure : "required");
        }
    }
    /* ID7 and ID11 write the source room flags read by the event task. */
    if(input->room_flags_owner)*input->room_flags_owner=owner->source.system.rm_flg;
    /* WallEx publishes only SYS bit4; retain it on every later refusal. */
    *input->state_flags_owner |= owner->source.system.st_flg&4u;
    if (result) return finish_wall_frame(owner,
        result == RECVX_ACTOR_SOURCE_INVALID ? RECVX_ROOM_BAD_MODEL : RECVX_ROOM_REQUIRED);
    const int script_frame=input->player_control_active && owner->source.player.mode0==7u && (input->special_flags&1u) &&
        !(owner->source.player.stflg&0x1000000u);
    if(script_frame) {
        result=recvx_actor_source_player_script_motion(&owner->source);
        *input->state_flags_owner |= owner->source.system.st_flg&4u;
        if(result) {
            fprintf(stderr,"Native boundary failure: boundary=player.script-motion.source caller=bhCPM0_event stage=%u room=%u generation=%llu mode=%u/%u/%u/%u motion=%u frame=%d reason=%s partial_writes=retained\n",
                input->stage,input->room_number,(unsigned long long)owner->room_generation,
                owner->source.player.mode0,owner->source.player.mode1,
                owner->source.player.mode2,owner->source.player.mode3,
                owner->source.player.mtn_no,owner->source.player.frm_no,
                owner->source.failure?owner->source.failure:"owner required");
            if(error && error_size)snprintf(error,error_size,
                "player.script-motion.source mode=%u/%u/%u/%u: %s",
                owner->source.player.mode0,owner->source.player.mode1,
                owner->source.player.mode2,owner->source.player.mode3,
                owner->source.failure?owner->source.failure:"owner required");
            return finish_wall_frame(owner,
                result==RECVX_ACTOR_SOURCE_INVALID?RECVX_ROOM_BAD_MODEL:RECVX_ROOM_REQUIRED);
        }
        result=player_script_floor(room,owner,input,error,error_size);
        if(result)return finish_wall_frame(owner,result);
        result=recvx_actor_source_player_script_tail(&owner->source,0);
        const int projection=publish_player_source_prefix(owner,input,0);
        if(result || projection)return finish_wall_frame(owner,require_owner(error,error_size,
            owner->source.failure?owner->source.failure:projection?"player.script-head.projection":"player.script-floor-effect.source"));
    }
    PlayerFrameProjection staged;
    result = stage_player_frame(owner, input, &staged, error, error_size);
    if (result) return finish_wall_frame(owner,result);
    if(script_frame) {
        result=stage_player_lighter(input,&staged,error,error_size);
        if(result)return finish_wall_frame(owner,result);
        if(staged.action.weapon_number==1u)
            for(unsigned i=7u;i<=9u;++i)
                memcpy(owner->player_nodes[i].ang,staged.pose[i].angles,12);
        retain_player_model_frame(owner,input,&staged);
        result=recvx_actor_source_player_script_tail(&owner->source,1);
        const int projection=publish_player_source_prefix(owner,input,0);
        if(result || projection)return finish_wall_frame(owner,require_owner(error,error_size,
            owner->source.failure?owner->source.failure:projection?"player.script-ground.projection":"player.script-ground.source"));
        /* Scalar projection after retirement precedes the final model-value
         * commit; do not restore the pre-tail flag view from staged. */
        staged.actor.flags2=owner->source.player.flg2;
    }
    result = recvx_room_actor_graph_project_frame(room, owner, error, error_size);
    if (result) return finish_wall_frame(owner,result);
    for(unsigned i=0;i<room->object_count;++i) if(owner->source.objects[i].id==52u || owner->source.ufo_object_owned[i]) {
        const O_WRK *object=&owner->source.objects[i];
        RecvxRoomEntityState *state=&room->object_state[i];
        state->flags=object->flg;state->status_flags=object->stflg;state->model_flags=object->mdflg;
        memcpy(state->position,&object->px,12);
        state->angles[0]=object->ax;state->angles[1]=object->ay;state->angles[2]=object->az;
        const RecvxRoomObjectWork *linked_work=NULL;
        unsigned linked_count=0;
        if(owner->source.ufo_object_owned[i] && (object->flg&0x80u)) {
            const RecvxActorSourceRef ref=owner->source.ufo_object_parent[i];
            const BH_PWORK *parent=recvx_actor_source_resolve(&owner->source,ref);
            if(!owner->source.ufo_object_owned[i] || !parent || parent->id!=56u ||
               object->lkwkp!=(const unsigned char *)parent || object->lkono<0 ||
               !source_model_joint(owner,parent->mlwP,(unsigned)object->lkono) ||
               ref.slot>=room->enemy_pool_count || object->lkono>=(int)owner->node_counts[ref.slot])
                return finish_wall_frame(owner,require_owner(error,error_size,"crane.object-link-generation"));
            state->link_valid=1;state->linked_enemy_slot=ref.slot;
            state->link_parent_kind=RECVX_ROOM_LINK_ENEMY;state->link_parent_index=ref.slot;
            state->link_enemy_identity=(RecvxRoomActorSourceIdentity){
                ref.room_generation,ref.slot_generation,ref.slot};
            state->link_node=(unsigned)object->lkono;
            memcpy(state->link_offset,&object->lox,12);
            for(unsigned record=0;record<room->enemy_count;++record) {
                if(room->enemy_pool_slot[record]!=ref.slot)continue;
                const unsigned ordinal=room->actor_state[ref.slot].model_number;
                RecvxRoomObjectPose *published_pose;
                RecvxRoomObjectWork *published_work;
                if(ordinal>=room->enemy_models[record].model_count ||
                   active_model_view(&room->enemy_models[record].models[ordinal],
                       &published_pose,&published_work,&linked_count,error,error_size))
                    return finish_wall_frame(owner,RECVX_ROOM_REQUIRED);
                linked_work=published_work;
                break;
            }
        } else if(owner->source.ufo_object_owned[i])state->link_valid=0;
        if(recvx_room_entity_matrix(state,linked_work,linked_count,error,error_size))
            return finish_wall_frame(owner,RECVX_ROOM_REQUIRED);
        owner->wire_projection[i]=*state;
    }
    for(unsigned group=0;group<3;++group) for(unsigned i=0;i<room->collision.counts[group];++i) {
        const ATR_WORK *source=&collision_groups[group][i];
        RecvxRoomCollisionRecord *target=&room->collision.records[group][i];
        target->flags=source->flg;target->type=source->type;target->id=source->id;target->floor=source->flr_no;
        target->attributes=source->attr;memcpy(target->parameters,&source->prm0,4);
        memcpy(target->position,&source->px,12);memcpy(target->extent,&source->w,12);
    }
    commit_player_frame(owner, input, &staged);
    /* Report the actual mode-7 dispatch after both ground and pose commit.
     * The controller can change mode, so the final mode is not a receipt. */
    if (player_script_executed) *player_script_executed = script_frame;
    return finish_wall_frame(owner,RECVX_ROOM_OK);
}

static int stage_source_actor_parent(const RecvxRoomRuntimeView *room,
    const RecvxActorGraphRoomOwner *owner, unsigned slot,
    RecvxRoomActorState *actor_out, RecvxRoomEntityState *entity_out,
    char *error, size_t error_size)
{
    if (!room || !owner || slot >= room->enemy_pool_count ||
        slot >= owner->source.system.ewk_n)
        return require_owner(error, error_size, "actor graph source slot is stale");
    const BH_PWORK *source = &owner->source.actors[slot];
    if (!actor_out || !entity_out)
        return fail(error, error_size, "actor graph frame staging outputs missing");
    const RecvxRoomMotionBank *bank = player_bank_projection(owner, source->mnwP);
    const RecvxRoomMotionBank *previous = player_bank_projection(owner, source->mnwPb);
    /* Attach also owns an empty room bridge when no native motion resource
     * exists; its NULL projection is valid for actors that never animate. */
    if ((source->mnwP && !bank && source->mnwP != owner->source_room_motion) ||
        (source->mnwPb && !previous && source->mnwPb != owner->source_room_motion))
        return require_owner(error, error_size, "actor graph source motion bank is stale");
    project_source_actor(source, actor_out, bank, slot);
    actor_out->previous_motion_bank = previous;
    project_source_entity(source, entity_out);
    actor_out->model_number = source->mdl_no < RECVX_ROOM_ENEMY_MAX_MODELS ?
        source->mdl_no : actor_out->model_version;
    /* The final larvae and ants switch work models without updating mdl_no.
     * Draw the joint chain that the source animated for this same tick. */
    if (source->id==30u) {
        if (source->mlwP==&source->mdl[0]) actor_out->model_number=0u;
        else if (source->mdl_n>=2 && source->mlwP==&source->mdl[1]) actor_out->model_number=1u;
        else return require_owner(error,error_size,"alexia.final.baby-model.selection");
    } else if (source->id==10u || source->id==71u) {
        unsigned ordinal=0;
        while (ordinal<RECVX_ROOM_ENEMY_MAX_MODELS && source->mlwP!=&source->mdl[ordinal])
            ++ordinal;
        if (ordinal==RECVX_ROOM_ENEMY_MAX_MODELS)
            return require_owner(error,error_size,"ant.source-model.selection");
        actor_out->model_number=ordinal;
    }
    actor_out->mask_context = room->actor_state[slot].mask_context;
    memcpy(actor_out->damage, source->dam, sizeof(actor_out->damage));
    actor_out->combo_timeout = source->comb_timeout;
    actor_out->combo_flags = source->comb_flg;
    return RECVX_ROOM_OK;
}

static int stage_source_actor_child(const RecvxActorGraphRoomOwner *owner, unsigned slot,
    RecvxRoomActorState *exp1_out, uint8_t *exp1_valid_out,
    char *error, size_t error_size)
{
    const BH_PWORK *source = &owner->source.actors[slot];
    *exp1_valid_out = 0;
    if (source->exp1 && source->id==7u) {
        /* ID7 exp1 is eight-byte shared flock state, not a child BH_PWORK. */
        int valid=0;
        for(unsigned i=0;i<owner->source.bat_flock_count;++i)
            if(source->exp1==owner->source.bat_flocks[i])valid=1;
        if(!valid)return require_owner(error,error_size,"actor graph bat flock identity is stale");
    } else if (source->exp1 && source->id==1u) {
        /* Only the zombie primary child has this derived actor view. Other
         * exp1 fields may be shared data or a reverse parent alias. */
        const RecvxActorSourceRef child_ref = owner->source.primary_child[slot];
        BH_PWORK *child = recvx_actor_source_resolve((RecvxActorSourceState *)&owner->source, child_ref);
        if (!child || child->id != 1u || source->exp1 != (unsigned char *)child ||
            recvx_actor_source_resolve((RecvxActorSourceState *)&owner->source,
                owner->source.linked_parent[child_ref.slot]) != source ||
            child->lkwkp != (unsigned char *)source)
            return require_owner(error, error_size,
                "actor graph source child identity is stale");
        const RecvxRoomMotionBank *child_bank = player_bank_projection(owner, child->mnwP);
        const RecvxRoomMotionBank *child_previous = player_bank_projection(owner, child->mnwPb);
        if ((child->mnwP && !child_bank && child->mnwP != owner->source_room_motion) ||
            (child->mnwPb && !child_previous && child->mnwPb != owner->source_room_motion))
            return require_owner(error, error_size, "actor graph child motion bank is stale");
        project_source_actor(child, exp1_out, child_bank, child_ref.slot);
        exp1_out->previous_motion_bank = child_previous;
        *exp1_valid_out = 1;
    }
    return RECVX_ROOM_OK;
}

static int stage_source_actor_scalars(const RecvxRoomRuntimeView *room,
    const RecvxActorGraphRoomOwner *owner, unsigned slot,
    RecvxRoomActorState *actor_out, RecvxRoomEntityState *entity_out,
    RecvxRoomActorState *exp1_out, uint8_t *exp1_valid_out,
    char *error, size_t error_size)
{
    if (!exp1_out || !exp1_valid_out)
        return fail(error, error_size, "actor graph frame staging outputs missing");
    const int result = stage_source_actor_parent(room, owner, slot, actor_out,
        entity_out, error, error_size);
    if (result) return result;
    return stage_source_actor_child(owner, slot, exp1_out, exp1_valid_out,
        error, error_size);
}

int recvx_room_actor_graph_empty_model(const RecvxRoomRuntimeView *room,
    unsigned record, unsigned ordinal, char *error, size_t error_size)
{
    const RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (!owner || record >= room->enemy_count || ordinal >= RECVX_ROOM_ENEMY_MAX_MODELS ||
        ordinal >= room->enemy_models[record].model_count)
        return require_owner(error, error_size, "actor graph empty model record is stale");
    const unsigned slot = room->enemy_pool_slot[record];
    const RecvxRoomEnemyModel *model = &room->enemy_models[record].models[ordinal];
    unsigned donor, source_ordinal, first, count;
    if (slot >= room->enemy_pool_count || slot >= RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        model->object_count || model->pose || model->object_work || model->skin_size ||
        model->skin || model->face_hierarchy || model->mask_control ||
        model->node_flags.values || model->node_flags.count ||
        source_model_stage(owner, owner->source.actors[slot].mlwP, &donor, &source_ordinal,
            &first, &count) || donor != slot || source_ordinal != ordinal || first || count)
        return require_owner(error, error_size, "actor graph empty model owner is stale");
    return RECVX_ROOM_OK;
}

static int stage_source_actor_slot(const RecvxRoomRuntimeView *room,
    const RecvxActorGraphRoomOwner *owner, unsigned slot,
    RecvxRoomActorState *actor_out, RecvxRoomEntityState *entity_out,
    RecvxRoomActorState *exp1_out, uint8_t *exp1_valid_out,
    char *error, size_t error_size)
{
    const int result = stage_source_actor_scalars(room, owner, slot, actor_out, entity_out,
        exp1_out, exp1_valid_out, error, error_size);
    if (result) return result;
    for (unsigned record = 0; record < room->enemy_count; ++record) {
        if (room->enemy_pool_slot[record] != slot) continue;
        if (actor_out->model_number >= room->enemy_models[record].model_count)
            return fail(error, error_size, "actor graph source model index is stale");
        const RecvxRoomEnemyModel *model =
            &room->enemy_models[record].models[actor_out->model_number];
        if (!model->object_count) {
            if (owner->node_counts[slot] || owner->nodes[slot] ||
                owner->model_work[slot] || owner->model_pose[slot])
                return require_owner(error, error_size, "actor graph empty model work is stale");
            unsigned donor,ordinal;
            const int borrowed=giant_spider_baby_model(owner,slot,&donor,&ordinal);
            if(borrowed<0)return require_owner(error,error_size,"giant-spider.baby-frame-model");
            if(borrowed)return RECVX_ROOM_OK;
            return recvx_room_actor_graph_empty_model(room, record, actor_out->model_number,
                error, error_size);
        }
        RecvxRoomObjectPose *pose;
        RecvxRoomObjectWork *work;
        unsigned count;
        const unsigned ordinal=actor_out->model_number;
        if (active_model_view(model, &pose, &work, &count, error, error_size) ||
            count != owner->model_node_counts[slot][ordinal] || !owner->model_works[slot][ordinal] ||
            !owner->model_poses[slot][ordinal] || !owner->model_nodes[slot][ordinal])
            return require_owner(error, error_size, "actor graph room model work is not bound");
        const RecvxRoomFaceHierarchy *face=model->mask_control && model->mask_control->initialized?
            model->face_hierarchy:NULL;
        if(!owner->model_slot_generation[slot] ||
            owner->model_slot_generation[slot]!=owner->source.slot_generation[slot] ||
            (face && face->count!=count) ||
            (!face && (!model->node_flags.values || model->node_flags.count!=count)))
            return require_owner(error,error_size,"actor graph source visibility view is stale");
        return RECVX_ROOM_OK;
    }
    return fail(error, error_size, "actor graph source model pool mapping is stale");
}

int recvx_room_actor_graph_project_frame(RecvxRoomRuntimeView *room,
    const RecvxActorGraphRoomOwner *owner, char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!room || !owner || room->actor_graph_owner != owner || !owner->attached ||
        room->actor_graph_generation != owner->room_generation)
        return fail(error, error_size, "actor graph frame owner is detached or stale");
    RecvxRoomObjectWork *model_work[RECVX_ROOM_RUNTIME_MAX_ENEMIES] = {0};
    struct Projection {
        RecvxRoomActorState actors[RECVX_ROOM_RUNTIME_MAX_ENEMIES];
        RecvxRoomEntityState entities[RECVX_ROOM_RUNTIME_MAX_ENEMIES];
        RecvxRoomActorState exp1[RECVX_ROOM_RUNTIME_MAX_ENEMIES];
        uint8_t valid[RECVX_ROOM_RUNTIME_MAX_ENEMIES];
    } *projection=malloc(sizeof(*projection));
    if(!projection)return require_owner(error,error_size,"actor frame projection allocation failed");
    RecvxRoomActorState *staged_actors=projection->actors,*staged_exp1=projection->exp1;
    RecvxRoomEntityState *staged_entities=projection->entities;
    uint8_t *staged_exp1_valid=projection->valid;
    memcpy(staged_actors, room->actor_state, sizeof(projection->actors));
    memcpy(staged_entities, room->enemy_state, sizeof(projection->entities));
    memcpy(staged_exp1, room->exp1_state, sizeof(projection->exp1));
    memcpy(staged_exp1_valid, room->exp1_valid, sizeof(projection->valid));
    for (unsigned slot = 0; slot < room->enemy_pool_count; ++slot) {
        if (stage_source_actor_slot(room, owner, slot, &staged_actors[slot],
            &staged_entities[slot], &staged_exp1[slot], &staged_exp1_valid[slot],
            error, error_size)) {
            for (unsigned i = 0; i < slot; ++i) free(model_work[i]);
            free(projection);return RECVX_ROOM_REQUIRED;
        }
        const unsigned ordinal=staged_actors[slot].model_number;
        const unsigned count=owner->model_node_counts[slot][ordinal];
        if (!count) continue;
        const O_WORK *source_work=owner->model_works[slot][ordinal];
        model_work[slot] = (RecvxRoomObjectWork *)malloc(count * sizeof(*model_work[slot]));
        if (!model_work[slot]) {
            for (unsigned i = 0; i <= slot; ++i) free(model_work[i]);
            free(projection);return require_owner(error, error_size, "actor graph frame staging allocation failed");
        }
        for (unsigned node = 0; node < count; ++node) {
            model_work[slot][node].flags = source_work[node].flg;
            /* Native alignment slots have no gameplay owner. Do not publish
             * uninitialized malloc bytes alongside an otherwise stable pose. */
            memset(model_work[slot][node].reserved, 0, sizeof(model_work[slot][node].reserved));
            memcpy(model_work[slot][node].matrix, source_work[node].mtx, 64);
        }
    }
    for (unsigned slot = 0; slot < room->enemy_pool_count; ++slot) {
        for (unsigned record = 0; record < room->enemy_count; ++record) {
            if (room->enemy_pool_slot[record] != slot) continue;
            const unsigned ordinal=staged_actors[slot].model_number;
            RecvxRoomEnemyModel *model = &room->enemy_models[record].models[ordinal];
            RecvxRoomFaceHierarchy *face = model->mask_control && model->mask_control->initialized ?
                model->face_hierarchy : NULL;
            const unsigned count = face ? face->count : model->object_count;
            if (!count) break; /* Scalar/root state is still published below. */
            RecvxRoomObjectWork *published_work = face ? RECVX_ROOM_FACE_WORK(face) : model->object_work;
            RecvxRoomObjectPose *published_pose = face ? RECVX_ROOM_FACE_POSE(face) : model->pose;
            uint32_t *published_flags=face?face->eval_flags:model->node_flags.values;
            for(unsigned node=0;node<count;++node)
                published_flags[node]=owner->model_nodes[slot][ordinal][node].evalflags;
            memcpy(published_work, model_work[slot], count * sizeof(*published_work));
            if (owner->model_poses[slot][ordinal]) {
                memcpy(published_pose, owner->model_poses[slot][ordinal], count * sizeof(*published_pose));
                if (model->skin && model->skin_vertices && model->skinned_vertices &&
                    model->skin->vertex_count) {
                    const size_t bytes = (size_t)model->skin->vertex_count *
                        sizeof(*model->skinned_vertices);
                    RecvxRoomSkinVertex *staged_skin = (RecvxRoomSkinVertex *)malloc(bytes);
                    if (!staged_skin || recvx_room_skin_evaluate(model->skin,
                            face ? model->face_vertices : model->skin_vertices, published_pose, published_work,
                            count, face ? 1 : 0, staged_entities[slot].position,
                            staged_skin, model->skin->vertex_count, error, error_size)) {
                        free(staged_skin);
                        for (unsigned i = slot; i < room->enemy_pool_count; ++i) free(model_work[i]);
                        free(projection);return require_owner(error, error_size,
                            "actor graph source skin publication failed");
                    }
                    memcpy(model->skinned_vertices, staged_skin, bytes);
                    memcpy(model->skinned_origin, staged_entities[slot].position,
                        sizeof(model->skinned_origin));
                    free(staged_skin);
                }
            }
            break;
        }
        free(model_work[slot]);
    }
    memcpy(room->actor_state, staged_actors, sizeof(projection->actors));
    memcpy(room->enemy_state, staged_entities, sizeof(projection->entities));
    memcpy(room->exp1_state, staged_exp1, sizeof(projection->exp1));
    memcpy(room->exp1_valid, staged_exp1_valid, sizeof(projection->valid));
    free(projection);return RECVX_ROOM_OK;
}

static void project_source_actor(const BH_PWORK *source, RecvxRoomActorState *state,
    const RecvxRoomMotionBank *room_bank, uint32_t slot)
{
    memset(state, 0, sizeof(*state));
    state->id = source->id;
    state->type = source->type;
    state->model_version = source->mdlver;
    state->draw_type = source->draw_tp;
    state->mode[0] = source->mode0;
    state->mode[1] = source->mode1;
    state->mode[2] = source->mode2;
    state->mode[3] = source->mode3;
    state->floor = source->flr_no;
    memcpy(state->clip_nodes,source->clp_jno,sizeof(state->clip_nodes));
    memcpy(state->previous_position, &source->pxb, sizeof(state->previous_position));
    state->previous_angles[0] = source->axb;
    state->previous_angles[1] = source->ayb;
    state->previous_angles[2] = source->azb;
    state->flags2 = source->flg2;
    state->pool_slot = slot;
    state->motion_number = source->mtn_no;
    state->motion_attributes = source->mtn_attr;
    state->motion_mode = source->mtn_md;
    state->frame_mode = source->frm_mode;
    state->frame = source->frm_no;
    state->motion_add = source->mtn_add;
    state->interpolation_rate = source->hokan_rate;
    state->interpolation_count = source->hokan_count;
    state->motion_bank = room_bank;
    state->previous_motion_bank = room_bank;
    state->counters[0] = source->ct0;
    state->counters[1] = source->ct1;
    state->counters[2] = source->ct2;
    state->counters[3] = source->ct3;
}

/* Model-producing Common24/25/34 services publish the evaluated source tree,
 * locals and skin together. Scalar-only Event writes retain that skin's
 * captured origin until the next model evaluation. No controller is rerun. */
static int project_source_model_work(RecvxRoomRuntimeView *room,
    RecvxActorGraphRoomOwner *owner, unsigned slot,
    char *error, size_t error_size)
{
    if (!room || !owner || slot >= owner->source.system.ewk_n || slot >= 128u)
        return require_owner(error, error_size, "source model projection slot is stale");
    const BH_PWORK *actor = &owner->source.actors[slot];
    unsigned record;
    if (source_model_matrix(owner, actor))
        memcpy(room->enemy_state[slot].matrix, actor->mtx[0],
            sizeof(room->enemy_state[slot].matrix));
    unsigned donor, geometry, first, source_count;
    if (source_model_stage(owner, actor->mlwP, &donor, &geometry, &first, &source_count))
        return require_owner(error, error_size, "Common47 evaluated model view is stale");
    /* The source root has been published; an authenticated texture-only tree
     * has no geometry/O_WORK/skin writes to project. */
    if (!source_count) return RECVX_ROOM_OK;
    for (record = 0; record < room->enemy_count; ++record)
        if (room->enemy_pool_slot[record] == donor) break;
    if (record == room->enemy_count ||
        room->enemy_models[record].model_count > RECVX_ROOM_ENEMY_MAX_MODELS)
        return require_owner(error, error_size, "Common47 model donor is stale");
    for (unsigned ordinal = 0; ordinal < room->enemy_models[record].model_count; ++ordinal) {
        unsigned offset;
        const int geometry_view = ordinal == geometry;
        const int work_view = source_model_span(owner->model_works[donor][ordinal],
            actor->mlwP->owP, owner->model_node_counts[donor][ordinal], source_count,
            sizeof(O_WORK), &offset);
        if (!geometry_view && !work_view) continue;
        RecvxRoomEnemyModel *model = &room->enemy_models[record].models[ordinal];
        RecvxRoomObjectPose *pose;
        RecvxRoomObjectWork *work;
        unsigned count;
        if (active_model_view(model, &pose, &work, &count, error, error_size) ||
            count != owner->model_node_counts[donor][ordinal] ||
            !owner->model_poses[donor][ordinal] || !owner->model_works[donor][ordinal])
            return require_owner(error, error_size, "Common47 model projection is stale");
        for (unsigned node = 0; node < count; ++node) {
            if (geometry_view) {
                pose[node] = owner->model_poses[donor][ordinal][node];
                const int flags_result=publish_source_node_flags(room,owner,
                    &owner->model_nodes[donor][ordinal][node],error,error_size);
                if(flags_result)return flags_result;
            }
            if (work_view) {
                work[node].flags = owner->model_works[donor][ordinal][node].flg;
                memset(work[node].reserved, 0, sizeof(work[node].reserved));
                memcpy(work[node].matrix, owner->model_works[donor][ordinal][node].mtx,
                    sizeof(work[node].matrix));
            }
        }
        if (model->skin && model->skinned_vertices) {
            const BH_PWORK *source = &owner->source.actors[donor];
            const float origin[3] = {source->px, source->py, source->pz};
            const int face = model->mask_control && model->mask_control->initialized;
            if (recvx_room_skin_evaluate(model->skin,
                    face ? model->face_vertices : model->skin_vertices,
                    pose, work, count, face, origin, model->skinned_vertices,
                    model->skin->vertex_count, error, error_size))
                return RECVX_ROOM_REQUIRED;
            memcpy(model->skinned_origin, origin, sizeof(model->skinned_origin));
        }
    }
    return RECVX_ROOM_OK;
}

static int source_interpolate(RecvxActorGraphRoomOwner *owner, BH_PWORK *actor,
    RecvxRoomEntityState *entity, unsigned node, const float value[3], int angle, int only_axis,
    NJS_CNK_OBJECT **written_node, char *error, size_t error_size)
{
    for (unsigned axis = 0; axis < 3; ++axis)
        if ((only_axis < 0 || axis == (unsigned)only_axis) &&
            (!isfinite(value[axis]) || (angle && ((double)value[axis] < -2147483648.0 ||
            (double)value[axis] >= 2147483648.0))))
            return fail(error, error_size, "actor interpolation scalar invalid");
    NJS_CNK_OBJECT *source_node = NULL;
    if (node) {
        if (!source_model_object(owner, &actor->mdl[0], node))
            return require_owner(error, error_size, "actor interpolation node geometry required");
        source_node = &actor->mdl[0].objP[node];
    }
    for (unsigned axis = 0; axis < 3; ++axis) {
        if (only_axis >= 0 && axis != (unsigned)only_axis) continue;
        if (angle) {
            const int32_t converted = (int32_t)value[axis];
            if (node) {
                source_node->ang[axis] = converted;
            } else {
                int *target[3] = {&actor->ax, &actor->ay, &actor->az};
                *target[axis] = converted;
                entity->angles[axis] = converted;
            }
        } else if (node) {
            source_node->pos[axis] = value[axis];
        } else {
            float *target[3] = {&actor->px, &actor->py, &actor->pz};
            *target[axis] = value[axis];
            entity->position[axis] = value[axis];
        }
    }
    *written_node = source_node;
    return RECVX_ROOM_OK;
}

static int actor_graph_interpolate(RecvxRoomRuntimeView *room,
    unsigned slot, unsigned node, const float value[3], int angle, int only_axis,
    char *error, size_t error_size)
{
    if (!room || !value || slot >= room->enemy_pool_count)
        return fail(error, error_size, "actor interpolation slot invalid");
    RecvxActorGraphRoomOwner *owner = room->actor_graph_owner;
    if (recvx_room_actor_graph_validate(room, owner, error, error_size))
        return RECVX_ROOM_REQUIRED;
    unsigned record = 0;
    for (; record < room->enemy_count; ++record)
        if (room->enemy_pool_slot[record] == slot) break;
    if (record == room->enemy_count || !room->actor_source_valid[record])
        return require_owner(error, error_size, "actor interpolation identity missing");
    BH_PWORK *actor = recvx_room_actor_graph_resolve(room, owner,
        room->actor_source_identity[record]);
    if (!actor) return require_owner(error, error_size, "actor interpolation identity stale");
    NJS_CNK_OBJECT *source_node = NULL;
    const int result = source_interpolate(owner, actor, &room->enemy_state[slot],
        node, value, angle, only_axis, &source_node, error, error_size);
    if (result) return result;
    return node ? publish_source_node(room, owner, source_node, angle ? 2u : 1u, error, error_size) :
        RECVX_ROOM_OK;
}

static int player_interpolate(RecvxRoomRuntimeView *room,
    RecvxRoomEntityState *entity, RecvxRoomObjectPose *pose, unsigned count,
    unsigned node, const float value[3], int angle, int only_axis, char *error, size_t error_size)
{
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    if (!value || !entity) return fail(error, error_size, "player interpolation scalar owner invalid");
    if (recvx_room_actor_graph_validate(room, owner, error, error_size) || !owner->player_bound)
        return require_owner(error, error_size, "player interpolation source owner required");
    NJS_CNK_OBJECT *source_node = NULL;
    const int result = source_interpolate(owner, &owner->source.player, entity,
        node, value, angle, only_axis, &source_node, error, error_size);
    if (result || !node) return result;
    unsigned first;
    if (!source_model_span(owner->player_nodes, source_node, owner->player_node_count,
            1u, sizeof(*source_node), &first) || !pose || count != owner->player_node_count || first >= count)
        return require_owner(error, error_size, "player interpolation pose required after source prefix");
    if (angle) memcpy(pose[first].angles, source_node->ang, 12);
    else memcpy(pose[first].position, source_node->pos, 12);
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_player_interpolate(RecvxRoomRuntimeView *room,
    RecvxRoomEntityState *entity, RecvxRoomObjectPose *pose, unsigned count,
    unsigned node, const float value[3], int angle, char *error, size_t error_size)
{
    return player_interpolate(room, entity, pose, count, node, value, angle, -1, error, error_size);
}

int recvx_room_actor_graph_player_interpolate_angle_axis(RecvxRoomRuntimeView *room,
    RecvxRoomEntityState *entity, RecvxRoomObjectPose *pose, unsigned count,
    unsigned node, unsigned axis, float value, char *error, size_t error_size)
{
    if (axis >= 3u) return fail(error, error_size, "player interpolation axis invalid");
    float values[3] = {0.0f, 0.0f, 0.0f};
    values[axis] = value;
    return player_interpolate(room, entity, pose, count, node, values, 1, (int)axis, error, error_size);
}

int recvx_room_actor_graph_interpolate(RecvxRoomRuntimeView *room,
    unsigned slot, unsigned node, const float value[3], int angle,
    char *error, size_t error_size)
{
    return actor_graph_interpolate(room, slot, node, value, angle, -1, error, error_size);
}

int recvx_room_actor_graph_interpolate_angle_axis(RecvxRoomRuntimeView *room,
    unsigned slot, unsigned node, unsigned axis, float value,
    char *error, size_t error_size)
{
    if (axis >= 3u) return fail(error, error_size, "actor interpolation axis invalid");
    float values[3] = {0.0f, 0.0f, 0.0f};
    values[axis] = value;
    return actor_graph_interpolate(room, slot, node, values, 1, (int)axis, error, error_size);
}


/* B1 borrows live source storage only for this call. Node0 selects ordinary
 * O_WRK.ay; nonzero nodes select enemy base mdl[0], independent of mlwP. */
typedef struct EventObjDposCall {
    RecvxActorGraphRoomOwner *owner;
    int (*session_angle)(void *, unsigned, int32_t **);
    void *context;
    RecvxRoomRuntimeView *room;
} EventObjDposCall;

static int event_obj_dpos_select(EventObjDposCall *call, unsigned index,
    unsigned node, int **angle, char *error, size_t error_size)
{
    if (!node && index < 3u) {
        /* Session hands/hair own these roots; room shadows are not aliases. */
        if (!call->session_angle) return -2;
        const int result = call->session_angle(call->context, index, angle);
        return result ? result : *angle ? 0 : -2;
    }
    RecvxActorGraphRoomOwner *owner = call->owner;
    RecvxRoomRuntimeView *room = call->room;
    /* B1 reads an allocated work even when hidden/inactive. Validate its
     * room/slot identity here without the full actor active-state preflight. */
    if (!room || !owner || room->actor_graph_owner != owner || !owner->attached ||
        owner->room_binding != room || !owner->room_generation ||
        room->actor_graph_generation != owner->room_generation ||
        owner->source.room_generation != owner->room_generation ||
        owner->effect_damage_failed || owner->motion_init_failed ||
        owner->source.wall_response_pending)
        return require_owner(error, error_size, "event.obj-dpos.room-owner"), -2;
    if (node) {
        if (index >= room->enemy_count || index >= RECVX_ROOM_RUNTIME_MAX_ENEMIES)
            return fail(error, error_size, "event.obj-dpos.enemy-record"), -1;
        if (!room->actor_source_valid[index])
            return require_owner(error, error_size, "event.obj-dpos.enemy-identity"), -2;
        const RecvxRoomActorSourceIdentity identity = room->actor_source_identity[index];
        const unsigned slot = room->enemy_pool_slot[index];
        if (slot >= room->enemy_pool_count || slot >= RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
            identity.slot != slot ||
            !recvx_room_actor_graph_link_parent_valid(room, identity, slot))
            return require_owner(error, error_size, "event.obj-dpos.enemy-identity"), -2;
        ML_WORK *model = &owner->source.actors[slot].mdl[0];
        if (!source_model_object(owner, model, node))
            return require_owner(error, error_size, "event.obj-dpos.base-model-node"), -2;
        *angle = &model->objP[node].ang[0];
    } else {
        if (index >= room->object_count || index >= 128u)
            return fail(error, error_size, "event.obj-dpos.object-index"), -1;
        if (owner->source.system.obwp != owner->source.objects ||
            owner->source.room_generation != owner->room_generation)
            return require_owner(error, error_size, "event.obj-dpos.object-owner"), -2;
        O_WRK *object = &owner->source.objects[index];
        if (index < 4u && object->id != 52u)
            return require_owner(error, error_size, "event.obj-dpos.reserved-owner"), -2;
        RecvxRoomEntityState *state = &room->object_state[index];
        RecvxRoomEntityState *witness = &owner->wire_projection[index];
        /* Import only a real external Y writer; unchanged derived values must
         * never overwrite an earlier task's accepted source angle. */
        if (state->angles[1] != witness->angles[1]) object->ay = state->angles[1];
        witness->angles[1] = state->angles[1];
        *angle = &object->ay;
    }
    return 0;
}

#include "event_obj_dpos.inc"

int recvx_room_actor_graph_obj_dpos(RecvxRoomRuntimeView *room,
    const unsigned char **cursor, size_t size,
    int (*session_angle)(void *, unsigned, int32_t **), void *context,
    char *error, size_t error_size)
{
    if (!cursor || !*cursor || size < 6u || (*cursor)[0] != 0xb1u)
        return fail(error, error_size, "event.obj-dpos.operand"), -1;
    const unsigned char *p = *cursor;
    RecvxActorGraphRoomOwner *owner = room ? room->actor_graph_owner : NULL;
    /* Session-only roots need no unrelated room graph. Other branches retain
     * their own source admission after the original six-byte consumption. */
    EventObjDposCall call = {owner, session_angle, context, room};
    int *written = NULL;
    const int result = source_bhObjDposCk(&call, cursor, &written, error, error_size);
    if (written) {
        if (p[5]) {
            const unsigned slot = room->enemy_pool_slot[p[1]];
            const NJS_CNK_OBJECT *object = &owner->source.actors[slot].mdl[0].objP[p[5]];
            if (publish_source_node(room, owner, object, 2u, error, error_size)) return -2;
        } else if (p[1] >= 3u) {
            /* B1 writes no matrix. The original object/model caller evaluates
             * it later; this view and delta receipt consume the same O_WRK. */
            room->object_state[p[1]].angles[1] = *written;
            owner->wire_projection[p[1]].angles[1] = *written;
        }
    }
    if (*cursor != p + 6u || result > 1)
        return fail(error, error_size, "event.obj-dpos.source-cursor"), -1;
    return result;
}

static BH_PWORK *event_motion_init_parent(RecvxActorGraphRoomOwner *owner, unsigned record)
{
    const RecvxRoomRuntimeView *room=owner->room_binding;
    if(!room || record>=room->enemy_count || !room->actor_source_valid[record])return NULL;
    const RecvxRoomActorSourceIdentity id=room->actor_source_identity[record];
    if(id.slot!=room->enemy_pool_slot[record] || id.slot>=room->enemy_pool_count)return NULL;
    return recvx_room_actor_graph_resolve(room,owner,id);
}

static BH_PWORK *event_motion_init_child(RecvxActorGraphRoomOwner *owner, BH_PWORK *parent)
{
    unsigned slot=0;
    while(slot<128u && parent!=&owner->source.actors[slot])++slot;
    if(slot==128u)return NULL;
    const RecvxActorSourceRef ref=owner->source.primary_child[slot];
    BH_PWORK *child=recvx_actor_source_resolve(&owner->source,ref);
    if(!child || child->id!=1u || parent->exp1!=(unsigned char *)child ||
       recvx_actor_source_resolve(&owner->source,owner->source.linked_parent[ref.slot])!=parent ||
       child->lkwkp!=(unsigned char *)parent)return NULL;
    return child;
}

#include "event_motion_init.inc"

int recvx_room_actor_graph_motion_init(RecvxRoomRuntimeView *room,
    const unsigned char **cursor, size_t size, char *error, size_t error_size)
{
    if(!cursor || !*cursor || size<2u)return fail(error,error_size,"event.motion-init.operand");
    const unsigned char *p=*cursor;
    if(p[0]!=0x2du && p[0]!=0x30u)return fail(error,error_size,"event.motion-init.opcode");
    const unsigned width=p[0]==0x30u?4u:2u;
    if(size<width)return fail(error,error_size,"event.motion-init.truncated");
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(recvx_room_actor_graph_validate(room,owner,error,error_size) || owner->room_binding!=room) {
        *cursor=p+width; /* Original operands precede parent resolution. */
        return RECVX_ROOM_REQUIRED;
    }
    BH_PWORK *parent=NULL;
    const unsigned result=p[0]==0x30u?source_bhInitMotionPauseEx(owner,cursor,&parent):
        source_bhInitMotionPause(owner,cursor,&parent);
    if(parent) {
        const unsigned slot=room->enemy_pool_slot[p[1]];
        RecvxRoomActorState *view=&room->actor_state[slot];
        view->mode[0]=parent->mode0;view->mode[3]=parent->mode3;
        if(p[0]==0x30u) {
            view->frame=parent->frm_no;view->motion_number=parent->mtn_no;
            view->motion_bank=player_bank_projection(owner,parent->mnwP);
        }
        BH_PWORK *child=parent->id==1u?event_motion_init_child(owner,parent):NULL;
        if(child) {
            const unsigned child_slot=owner->source.primary_child[slot].slot;
            RecvxRoomActorState *child_view=&room->actor_state[child_slot];
            child_view->mode[0]=child->mode0;child_view->mode[3]=child->mode3;
            if(p[0]==0x30u) {child_view->frame=child->frm_no;child_view->motion_number=child->mtn_no;}
            if(room->exp1_valid[slot]) {
                room->exp1_state[slot].mode[0]=child->mode0;
                room->exp1_state[slot].mode[3]=child->mode3;
                if(p[0]==0x30u) {
                    room->exp1_state[slot].frame=child->frm_no;
                    room->exp1_state[slot].motion_number=child->mtn_no;
                }
            }
        }
    }
    if(result!=1u || *cursor!=p+width ||
       (p[0]==0x30u && parent && parent->mnwP!=owner->source_room_motion)) {
        owner->motion_init_failed=1;
        const int bad_record=p[1]>=room->enemy_count;
        fprintf(stderr,"Native boundary failure: boundary=event.motion-init.source-owner caller=%s "
            "record=%u room_generation=%llu opcode=0x%02x consumed=%zu partial_writes=retained replay=refused\n",
            p[0]==0x30u?"bhInitMotionPauseEx":"bhInitMotionPause",(unsigned)p[1],
            (unsigned long long)owner->room_generation,(unsigned)p[0],(size_t)(*cursor-p));
        return bad_record?fail(error,error_size,"event.motion-init.record"):
            require_owner(error,error_size,"event.motion-init.parent-child-or-bank-owner");
    }
    fprintf(stderr,"Event motion initialization source: opcode=0x%02x record=%u slot=%u id=%u "
        "mode=%u/%u motion=%u frame=%d room_generation=%llu slot_generation=%llu owner=BH_PWORK sample=deferred\n",
        (unsigned)p[0],(unsigned)p[1],room->enemy_pool_slot[p[1]],(unsigned)parent->id,
        (unsigned)parent->mode0,(unsigned)parent->mode3,parent->mtn_no,parent->frm_no,
        (unsigned long long)owner->room_generation,
        (unsigned long long)room->actor_source_identity[p[1]].slot_generation);
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_spotter_light(RecvxRoomRuntimeView *room,
    unsigned slot,unsigned selector,char *error,size_t error_size)
{
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(slot>=128u || recvx_room_actor_graph_validate(room,owner,error,error_size))
        return RECVX_ROOM_REQUIRED;
    const int result=recvx_actor_source_spotter_light_event(&owner->source,owner->refs[slot],selector);
    if(result)return require_owner(error,error_size,owner->source.failure?
        owner->source.failure:"event.spotter.searchlight-owner");
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_motion_pause(RecvxRoomRuntimeView *room,
    unsigned slot,unsigned selector,char *error,size_t error_size)
{
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(selector>1u || slot>=128u || recvx_room_actor_graph_validate(room,owner,error,error_size))
        return RECVX_ROOM_REQUIRED;
    BH_PWORK *parent=recvx_actor_source_resolve(&owner->source,owner->refs[slot]);
    if(!parent)return require_owner(error,error_size,"event.motion-pause.parent-owner");
    const RecvxActorSourceRef child_ref=owner->source.primary_child[slot];
    BH_PWORK *child=parent->id==1u ?
        recvx_actor_source_resolve(&owner->source,child_ref) : NULL;
    const int result=recvx_actor_source_motion_pause(&owner->source,owner->refs[slot],selector);
    /* Publish precisely the two source scalar writes, without replacing
     * sampled frames, banks or other state owned by continuous control. */
    room->actor_state[slot].mode[3]=parent->mode3;
    if(child) {
        room->actor_state[child_ref.slot].mode[3]=child->mode3;
        if(room->exp1_valid[slot])room->exp1_state[slot].mode[3]=child->mode3;
    }
    if(result)return require_owner(error,error_size,"event.motion-pause.source");
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_common(RecvxRoomRuntimeView *room,
    RecvxActorGraphRoomOwner *owner, RecvxRoomActorSourceIdentity identity,
    const unsigned char *instruction, size_t instruction_size,
    uint32_t task_motion_mode, int32_t task_interpolation_rate,
    RecvxRoomActorState *parent_state, RecvxRoomActorState *child_state,
    size_t *consumed, char *error, size_t error_size)
{
    BH_PWORK *parent;
    int result;
    if (consumed) *consumed = 1u;
    if (error && error_size) *error = 0;
    if (!room || !owner || !owner->attached || room->actor_graph_owner != owner ||
        identity.room_generation != owner->room_generation ||
        identity.room_generation != room->actor_graph_generation ||
        !instruction || instruction_size < 8 || !parent_state || !child_state ||
        instruction[0] != 0x69 ||
        (instruction[1]==34u ? instruction_size<10u :
        ((instruction[1]!=24u && instruction[1]!=25u) || (instruction[1]==25u && instruction[3]!=1u) || instruction[6]>7u)))
        return fail(error, error_size, "actor graph Common24/25/34 owner or identity invalid");
    if ((instruction[1] == 24u || instruction[1] == 34u) &&
        (instruction[2] >= 26u || instruction[3] > 3u || instruction[6] > 7u))
        return require_owner(error, error_size, "actor graph Common24/34 selector unsupported");
    parent = recvx_room_actor_graph_resolve(room, owner, identity);
    if (!parent || parent->id >= 128u)
        return require_owner(error, error_size, "actor graph Common parent allocation/id required");
    MN_WORK *expected_motion = instruction[1] != 25u ? owner->source_room_motion :
        owner->source.system.emtp[parent->id];
    /* All admitted cases overwrite mnwP before their selected service.
     * The replaced bank is never dereferenced by this source caller. */
    /* Motion/model/link services validate the actual reached descriptor.
     * Common scalar writes do not read the default mdl[0] geometry/work. */
    /* Original child operands validate generation after their scalar prefix. */
    result = recvx_actor_source_common(&owner->source, owner->refs[identity.slot],
        instruction, instruction_size, task_motion_mode, task_interpolation_rate, consumed);
    /* Publish accepted parent scalars even if a later child/service refused.
     * This pure projection borrows no child, model, or additional source call. */
    const int projection = stage_source_actor_parent(room, owner, identity.slot,
        parent_state, &room->enemy_state[identity.slot], error, error_size);
    if (!projection) room->actor_state[identity.slot] = *parent_state;
    /* The same pure child projection keeps already accepted child writes on
     * later service failure. Missing/stale child owners never publish a view. */
    uint8_t published_child_valid = 0;
    const int child_projection = stage_source_actor_child(owner, identity.slot,
        child_state, &published_child_valid, error, error_size);
    if (!child_projection) {
        room->exp1_valid[identity.slot] = published_child_valid;
        if (published_child_valid) room->exp1_state[identity.slot] = *child_state;
    }
    if (result) {
        if (instruction[1] == 34u && result == RECVX_ACTOR_SOURCE_INVALID)
            return fail(error, error_size, "actor graph Common34 source service invalid");
        return require_owner(error, error_size, result == RECVX_ACTOR_SOURCE_REQUIRED ?
            "actor graph Common24/25/34 source service required" :
            "actor graph Common24/25/34 source service invalid");
    }
    if (projection) return projection;
    if (child_projection) return child_projection;
    if (parent->mnwP != expected_motion)
        return require_owner(error, error_size,
            "actor graph Common24/25/34 selected motion bank did not publish");
    if (instruction[6] == 1u) {
        RecvxRoomEntityState entity;
        uint8_t child_valid;
        return stage_source_actor_scalars(room, owner, identity.slot, parent_state,
            &entity, child_state, &child_valid, error, error_size);
    }
    /* Model-producing services publish the source O_WORK tree back to the
     * renderer projection.  Service1 is deliberately scalar-only; services
     * 2/4/6 only select motion or linked-model work and retain their own
     * source-owned publication path. */
    if ((instruction[6] == 0u || instruction[6] == 3u ||
         instruction[6] == 5u || instruction[6] == 7u) &&
        project_source_model_work(room, owner, identity.slot, error, error_size))
        return RECVX_ROOM_REQUIRED;
    RecvxRoomEntityState entity;
    uint8_t child_valid;
    return stage_source_actor_scalars(room, owner, identity.slot, parent_state,
        &entity, child_state, &child_valid, error, error_size);
}


/* Standalone controller adapters publish only a successful root. Borrow the
 * current source joint by value, preserving their existing atomic matrix API. */
static int object_standalone_root(RecvxRoomRuntimeView *room,
    RecvxRoomEntityState *state,char *error,size_t error_size)
{
    RecvxRoomObjectWork parent={0};
    RecvxRoomObjectWork *work=NULL;uint32_t count=0;
    if((state->flags&0x80u) && state->link_parent_kind==RECVX_ROOM_LINK_ENEMY) {
        const uint32_t slot=state->link_parent_index==0u &&
            state->linked_enemy_slot!=UINT32_MAX?state->linked_enemy_slot:state->link_parent_index;
        if(!state->link_valid || state->link_enemy_identity.slot!=slot ||
            recvx_room_actor_graph_parent_joint(room,state->link_enemy_identity,
                state->link_node,parent.matrix))
            return require_owner(error,error_size,"object.standalone.source-parent-joint");
        RecvxRoomEntityState staged=*state;
        staged.link_node=0u;
        const int result=recvx_room_entity_matrix(&staged,&parent,1u,error,error_size);
        if(!result)memcpy(state->matrix,staged.matrix,sizeof(state->matrix));
        return result;
    }
    if((state->flags&0x80u) && recvx_room_linked_parent_work(room,state,&work,
        &count,NULL,error,error_size))return RECVX_ROOM_REQUIRED;
    return recvx_room_entity_matrix(state,work,count,error,error_size);
}

typedef struct ItemBoxSoundCall { int (*call)(void *,unsigned); void *context; } ItemBoxSoundCall;
static int item_box_sound_call(void *context,BH_PWORK *player)
{
    ItemBoxSoundCall *sound=context;(void)player;
    return sound->call?sound->call(sound->context,0):RECVX_ACTOR_SOURCE_REQUIRED;
}
int recvx_room_actor_graph_item_box(RecvxRoomRuntimeView *room,
    const RecvxActorGraphFrameInput *input,uint32_t *callbacks,
    unsigned sleep_count,int begin,unsigned record,
    int (*sound)(void *,unsigned),void *sound_context,char *error,size_t error_size)
{
    RecvxActorGraphRoomOwner *o=room?room->actor_graph_owner:NULL;
    if(!room || !input || !callbacks || !input->state_flags_owner ||
       recvx_room_actor_graph_validate(room,o,error,error_size))return RECVX_ROOM_REQUIRED;
    uint8_t participating[128]={0};int active=begin;
    for(unsigned i=0;i<room->object_count;++i)if(o->source.objects[i].type==100u) {
        participating[i]=1;active=1;
    }
    if(!active)return RECVX_ROOM_OK;
    if(bind_player_source(o,input,error,error_size) || !source_state_bind(input,o))return RECVX_ROOM_REQUIRED;
    for(unsigned i=0;i<room->collision.counts[1];++i)
        copy_room_atr(&room->collision.records[1][i],&o->source_misc[i]);
    for(unsigned i=0;i<room->object_count;++i) {
        O_WRK *b=&o->source.objects[i];
        import_object_scalars(b,&room->object_state[i],&o->wire_projection[i]);
    }
    if(begin && record<room->collision.counts[1]) {
        const unsigned target=room->collision.records[1][record].parameters[0];
        if(target<room->item_count && target<128u) {
            const uint32_t flags=room->item_state[target].flags;
            if(flags!=o->item_wire_projection[target].flags)o->source.items[target].flg=flags;
            o->item_wire_projection[target].flags=flags;
        }
    }
    /* Acquire the concrete bank before the source's first partial write.
     * WAITING leaves the original mode0 pending while old MIDI borrows drain. */
    const unsigned scheduled_count=(*callbacks&0x40000000u)?
        (room->object_count<4u?room->object_count:4u):room->object_count;
    if(!begin && (input->special_flags&4u))for(unsigned i=0;i<scheduled_count;++i) {
        const O_WRK *b=&o->source.objects[i];
        if(b->type!=100u || b->mode0 || !(b->flg&1u) ||
           ((b->stflg&0x1000000u) && !sleep_count))continue;
        const int prepared=sound?sound(sound_context,1):-1;
        if(prepared==1)return RECVX_ROOM_OK;
        if(prepared)return require_owner(error,error_size,"object.item-box.sound-resource");
    }
    ItemBoxSoundCall call={sound,sound_context};
    o->source.item_box_sound=item_box_sound_call;o->source.item_box_sound_context=&call;
    o->source.system.cb_flg=*callbacks;o->source.box_sleep_count=sleep_count;
    bind_object_action(o,input);
    const int result=recvx_actor_source_item_box(&o->source,begin,record);
    bind_object_action(o,NULL);
    o->source.item_box_sound=NULL;o->source.item_box_sound_context=NULL;o->source.box_sleep_count=0;
    /* Source writes survive a later device/projection refusal. */
    *callbacks=o->source.system.cb_flg;*input->state_flags_owner=o->source.system.st_flg;
    input->player_action->flags=o->source.player.flg;
    input->player_action->status=o->source.player.stflg;
    *input->player_status_flags=o->source.player.stflg;
    memcpy(input->player_actor->mode,&o->source.player.mode0,4);
    input->player_entity->flags=o->source.player.flg;
    input->player_entity->status_flags=o->source.player.stflg;
    for(unsigned i=0;i<room->object_count;++i) {
        const O_WRK *b=&o->source.objects[i];
        if(b->type!=100u && !participating[i])continue;
        RecvxRoomEntityState *r=&room->object_state[i];
        if(room->object_motion_state && i<room->object_motion_capacity)
            room->object_motion_state[i].type=b->type;
        r->flags=b->flg;r->status_flags=b->stflg;r->model_flags=b->mdflg;
        memcpy(r->position,&b->px,12);
        r->angles[0]=b->ax;r->angles[1]=b->ay;r->angles[2]=b->az;
        if(object_standalone_root(room,r,error,error_size))return RECVX_ROOM_REQUIRED;
        o->wire_projection[i]=*r;
    }
    if(result)return require_owner(error,error_size,o->source.failure?o->source.failure:"object.item-box.source");
    if(begin)input->player_action->item_box_pending=0;
    return RECVX_ROOM_OK;
}

static int room_item_box_resume_range(RecvxRoomRuntimeView *room,
    const RecvxActorGraphFrameInput *input,uint32_t *callbacks,
    unsigned sleep_count,struct RecvxItemBoxResume *resume,
    uint64_t invocation_serial,unsigned loop_now,unsigned loop_count,
    int (*sound)(void *,unsigned),void *sound_context,char *error,size_t error_size,
    unsigned first,unsigned limit,int indexed)
{
    RecvxActorGraphRoomOwner *o=room?room->actor_graph_owner:NULL;
    if(!room || !input || !callbacks || !resume || !input->state_flags_owner || first>limit || limit>room->object_count ||
       recvx_room_actor_graph_validate(room,o,error,error_size))return RECVX_ROOM_REQUIRED;
    uint8_t participating[128]={0};unsigned active=resume->active;
    for(unsigned i=first;i<limit;++i)if(o->source.objects[i].type==100u) {
        participating[i]=1;active=1u;
    }
    if(!active)return RECVX_ROOM_OK;
    if(bind_player_source(o,input,error,error_size) || !source_state_bind(input,o))return RECVX_ROOM_REQUIRED;
    if(!resume->active)for(unsigned i=0;i<room->collision.counts[1];++i)
        copy_room_atr(&room->collision.records[1][i],&o->source_misc[i]);
    if(!resume->active)for(unsigned i=first;i<limit;++i) {
        O_WRK *b=&o->source.objects[i];
        import_object_scalars(b,&room->object_state[i],&o->wire_projection[i]);
    }
    ItemBoxSoundCall call={sound,sound_context};
    o->source.item_box_sound=item_box_sound_call;o->source.item_box_sound_context=&call;
    o->source.system.cb_flg=*callbacks;o->source.box_sleep_count=sleep_count;
    bind_object_action(o,input);
    const int result=indexed ? recvx_actor_source_item_box_index_resume(&o->source,resume,
        invocation_serial,loop_now,loop_count,first) :
        recvx_actor_source_item_box_resume(&o->source,resume,invocation_serial,loop_now,loop_count);
    bind_object_action(o,NULL);
    o->source.item_box_sound=NULL;o->source.item_box_sound_context=NULL;o->source.box_sleep_count=0;
    *callbacks=o->source.system.cb_flg;*input->state_flags_owner=o->source.system.st_flg;
    input->player_action->flags=o->source.player.flg;input->player_action->status=o->source.player.stflg;
    *input->player_status_flags=o->source.player.stflg;
    memcpy(input->player_actor->mode,&o->source.player.mode0,4);
    input->player_entity->flags=o->source.player.flg;input->player_entity->status_flags=o->source.player.stflg;
    for(unsigned i=first;i<limit;++i) {
        if(result && i>resume->object_index)break;
        const O_WRK *b=&o->source.objects[i];
        if(b->type!=100u && !participating[i])continue;
        RecvxRoomEntityState *r=&room->object_state[i];
        if(room->object_motion_state && i<room->object_motion_capacity)
            room->object_motion_state[i].type=b->type;
        r->flags=b->flg;r->status_flags=b->stflg;r->model_flags=b->mdflg;
        memcpy(r->position,&b->px,12);
        r->angles[0]=b->ax;r->angles[1]=b->ay;r->angles[2]=b->az;
        /* Indexed Game callers have not reached alpha/model yet (including
         * WAITING). Publish scalar prefixes only; standalone APIs retain root. */
        if(!indexed) {
            if(object_standalone_root(room,r,error,error_size))return RECVX_ROOM_REQUIRED;
        }
        o->wire_projection[i]=*r;
    }
    if(result==RECVX_ITEM_BOX_SOURCE_WAITING)return RECVX_ROOM_ACTOR_WAITING;
    if(result)return require_owner(error,error_size,o->source.failure?o->source.failure:"object.item-box.resume");
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_item_box_resume(RecvxRoomRuntimeView *room,
    const RecvxActorGraphFrameInput *input,uint32_t *callbacks,
    unsigned sleep_count,struct RecvxItemBoxResume *resume,
    uint64_t invocation_serial,unsigned loop_now,unsigned loop_count,
    int (*sound)(void *,unsigned),void *sound_context,char *error,size_t error_size)
{
    return room_item_box_resume_range(room,input,callbacks,sleep_count,resume,
        invocation_serial,loop_now,loop_count,sound,sound_context,error,error_size,
        0u,room?room->object_count:0u,0);
}

int recvx_room_actor_graph_item_box_index_resume(RecvxRoomRuntimeView *room,
    const RecvxActorGraphFrameInput *input,uint32_t *callbacks,
    unsigned sleep_count,struct RecvxItemBoxResume *resume,
    uint64_t invocation_serial,unsigned loop_now,unsigned loop_count,
    int (*sound)(void *,unsigned),void *sound_context,unsigned index,char *error,size_t error_size)
{
    if(!room || index<4u || index>=room->object_count)return RECVX_ROOM_BAD_ARGUMENT;
    return room_item_box_resume_range(room,input,callbacks,sleep_count,resume,
        invocation_serial,loop_now,loop_count,sound,sound_context,error,error_size,index,index+1u,1);
}

/* This receipt tracks only external field deltas. Original item scalar,
 * backup and pv writes live in source.items. The room owns model root/work;
 * source mtxbuf is a derived receipt and never writes that owner back. */
_Static_assert(sizeof(int32_t)==4u && sizeof(float)==4u, "source item word widths");
_Static_assert(sizeof(((O_WRK*)0)->pv[0])>=8u, "source item pv operand extent");
static void item_source_import(O_WRK *item, const RecvxRoomEntityState *state,
    const RecvxRoomEntityState *before)
{
    if(state->flags!=before->flags)item->flg=state->flags;
    if(state->status_flags!=before->status_flags)item->stflg=state->status_flags;
    if(state->aspect_speed!=before->aspect_speed)item->aspd=(int32_t)state->aspect_speed;
    if((state->model_flags&~0x80u)!=(before->model_flags&~0x80u))
        item->mdflg=(item->mdflg&0x80u)|(state->model_flags&~0x80u);
    if((state->item_highlight_flags&0x80u)!=(before->item_highlight_flags&0x80u))
        item->mdflg=(item->mdflg&~0x80u)|(state->item_highlight_flags&0x80u);
    if(state->item_light_counters[0]!=before->item_light_counters[0])item->ct0=state->item_light_counters[0];
    if(state->item_light_counters[1]!=before->item_light_counters[1])item->ct1=state->item_light_counters[1];
    if(state->item_light_counters[2]!=before->item_light_counters[2])item->ct2=state->item_light_counters[2];
    if(state->item_light_angle!=before->item_light_angle)item->ayp=state->item_light_angle;
    if(memcmp(state->position,before->position,12))memcpy(&item->px,state->position,12);
    if(memcmp(state->angles,before->angles,12))memcpy(&item->ax,state->angles,12);
    if(memcmp(state->link_offset,before->link_offset,12))memcpy(&item->lox,state->link_offset,12);
    if(state->link_node!=before->link_node)item->lkono=(int32_t)state->link_node;
    if(state->alpha_first!=before->alpha_first) {
        const int32_t value=(int32_t)state->alpha_first;memcpy(&item->pv[0],&value,4);
    }
    if(state->alpha_count!=before->alpha_count) {
        const int32_t value=(int32_t)state->alpha_count;
        memcpy((unsigned char*)&item->pv[0]+4,&value,4);
    }
    if(memcmp(&state->alpha_target,&before->alpha_target,4))memcpy(&item->pv[1],&state->alpha_target,4);
    if(memcmp(&state->alpha_frames,&before->alpha_frames,4))
        memcpy((unsigned char*)&item->pv[1]+4,&state->alpha_frames,4);
}

static void item_source_publish(const O_WRK *item, RecvxRoomEntityState *state)
{
    state->flags=item->flg;state->status_flags=item->stflg;
    state->model_flags=(state->model_flags&0x80u)|(item->mdflg&~0x80u);
    state->item_highlight_flags=(state->item_highlight_flags&~0x80u)|(item->mdflg&0x80u);
    state->item_light_counters[0]=item->ct0;state->item_light_counters[1]=item->ct1;
    state->item_light_counters[2]=item->ct2;state->item_light_angle=item->ayp;
    memcpy(state->position,&item->px,12);memcpy(state->angles,&item->ax,12);
    memcpy(state->link_offset,&item->lox,12);state->link_node=(uint32_t)item->lkono;
    memcpy(&state->alpha_frames,(const unsigned char*)&item->pv[1]+4,4);
}

typedef struct RoomItemService {
    RecvxActorGraphRoomOwner *owner;
    RecvxRoomRuntimeView *room;
    char *error;
    size_t error_size;
    int result;
} RoomItemService;

static int item_source_service(void *context,unsigned index,O_WRK *item,unsigned stage)
{
    RoomItemService *call=(RoomItemService*)context;
    if(!call || index>=call->room->item_count ||
       item!=&call->owner->source.items[index] ||
       recvx_actor_source_active!=&call->owner->source || !call->owner->source.entered)
        return RECVX_ROOM_REQUIRED;
    RecvxRoomEntityState *state=&call->room->item_state[index];
    item_source_publish(item,state);
    int result;
    if(!stage) {
        RecvxRoomEnteredAlphaOperands alpha;
        alpha.flags=item->flg;
        memcpy(&alpha.first,&item->pv[0],4);
        memcpy(&alpha.count,(const unsigned char*)&item->pv[0]+4,4);
        memcpy(&alpha.target,&item->pv[1],4);
        memcpy(&alpha.remaining,(const unsigned char*)&item->pv[1]+4,4);
        result=recvx_room_control_alpha_entered(call->room,index,1,&alpha,
            call->error,call->error_size);
        item->flg=alpha.flags;
        memcpy((unsigned char*)&item->pv[1]+4,&alpha.remaining,4);
    } else if(stage==1u) {
        RecvxRoomObjectWork *parent=NULL;uint32_t parent_count=0;
        result=RECVX_ROOM_OK;
        /* No item link-position/status prefix exists; bhCalcModel still reads
         * its own linked model branch at this reached source call. */
        if((state->flags&0x80u) && state->link_parent_kind!=RECVX_ROOM_LINK_ENEMY)
            result=recvx_room_linked_parent_work(call->room,state,&parent,
                &parent_count,NULL,call->error,call->error_size);
        if(!result)result=recvx_room_calc_entity_model_ordered(call->room,index,1,
            parent,parent_count,call->error,call->error_size);
        /* The room root remains authoritative on failure; mtxbuf is only
         * a read-only receipt, never admitted to generic source services. */
        memcpy(item->mtxbuf,state->matrix,64);
    } else return RECVX_ROOM_BAD_ARGUMENT;
    item_source_publish(item,state);
    call->owner->item_wire_projection[index]=*state;
    call->result=result;
    return result;
}

int recvx_room_actor_graph_items_ordered(RecvxRoomRuntimeView *room,uint32_t *seed,
    char *error,size_t error_size)
{
    if(!room || !seed || room->item_count>RECVX_ROOM_RUNTIME_MAX_ITEMS)
        return RECVX_ROOM_BAD_ARGUMENT;
    if(!room->item_count)return RECVX_ROOM_OK;
    RecvxActorGraphRoomOwner *owner=room->actor_graph_owner;
    if(recvx_room_actor_graph_validate(room,owner,error,error_size))return RECVX_ROOM_REQUIRED;
    if(owner->source.entered || recvx_actor_source_active || owner->source.item_service)
        return require_owner(error,error_size,"object.item-loop.source-already-entered");
    if(room->item_count>128u || !owner->item_scalars_bound ||
       owner->source.room.itm_n!=(int)room->item_count ||
       owner->source.system.itwp!=owner->source.items)
        return require_owner(error,error_size,"object.item-loop.source-scalar-owner");
    if(owner->source.item_pulse_prefix_failed)
        return require_owner(error,error_size,"object.item-loop.retained-prefix-requires-retirement");
    for(unsigned i=0;i<room->item_count;++i)
        item_source_import(&owner->source.items[i],&room->item_state[i],&owner->item_wire_projection[i]);
    RoomItemService call={owner,room,error,error_size,0};
    uint32_t *previous_random=owner->source.random_state;
    owner->source.random_state=seed;
    owner->source.item_service=item_source_service;owner->source.item_service_context=&call;
    const int result=recvx_actor_source_items_ordered(&owner->source);
    owner->source.item_service=NULL;owner->source.item_service_context=NULL;
    owner->source.random_state=previous_random;
    for(unsigned i=0;i<room->item_count;++i) {
        item_source_publish(&owner->source.items[i],&room->item_state[i]);
        owner->item_wire_projection[i]=room->item_state[i];
    }
    if(result) {
        if(call.result)return call.result;
        if(result==RECVX_ACTOR_SOURCE_INVALID)
            return fail(error,error_size,owner->source.failure?
                owner->source.failure:"object.item-loop.invalid");
        return require_owner(error,error_size,owner->source.failure?
            owner->source.failure:"object.item-loop.source");
    }
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_item_pulses(RecvxRoomRuntimeView *room,uint32_t *seed,
    char *error,size_t error_size)
{
    if(!room || !seed || room->item_count>RECVX_ROOM_RUNTIME_MAX_ITEMS)
        return RECVX_ROOM_BAD_ARGUMENT;
    if(!room->item_count)return RECVX_ROOM_OK;
    RecvxActorGraphRoomOwner *owner=room->actor_graph_owner;
    if(recvx_room_actor_graph_validate(room,owner,error,error_size))return RECVX_ROOM_REQUIRED;
    if(owner->source.entered || recvx_actor_source_active)
        return require_owner(error,error_size,"object.item-pulse.source-already-entered");
    if(room->item_count>128u || !owner->item_scalars_bound ||
       owner->source.room.itm_n!=(int)room->item_count ||
       owner->source.system.itwp!=owner->source.items)
        return require_owner(error,error_size,"object.item-pulse.source-scalar-owner");
    if(owner->source.item_pulse_prefix_failed)
        return require_owner(error,error_size,"object.item-pulse.retained-prefix-requires-retirement");
    for(unsigned i=0;i<room->item_count;++i) {
        O_WRK *item=&owner->source.items[i];
        const RecvxRoomEntityState *state=&room->item_state[i];
        const RecvxRoomEntityState *before=&owner->item_wire_projection[i];
        item_source_import(item,state,before);
        if(state->flags!=before->flags)item->flg=state->flags;
        if(state->status_flags!=before->status_flags)item->stflg=state->status_flags;
        if(state->aspect_speed!=before->aspect_speed)item->aspd=(int32_t)state->aspect_speed;
        if((state->model_flags&~0x80u)!=(before->model_flags&~0x80u))
            item->mdflg=(item->mdflg&0x80u)|(state->model_flags&~0x80u);
        if((state->item_highlight_flags&0x80u)!=(before->item_highlight_flags&0x80u))
            item->mdflg=(item->mdflg&~0x80u)|(state->item_highlight_flags&0x80u);
        if(state->item_light_counters[0]!=before->item_light_counters[0])item->ct0=state->item_light_counters[0];
        if(state->item_light_counters[1]!=before->item_light_counters[1])item->ct1=state->item_light_counters[1];
        if(state->item_light_counters[2]!=before->item_light_counters[2])item->ct2=state->item_light_counters[2];
        if(state->item_light_angle!=before->item_light_angle)item->ayp=state->item_light_angle;
    }
    uint32_t *previous_random=owner->source.random_state;
    owner->source.random_state=seed;
    const int result=recvx_actor_source_item_pulses(&owner->source);
    owner->source.random_state=previous_random;
    /* Publish the reached source prefix even on late refusal. Non-highlight
     * model flags and the room's other model/alpha/link owners are untouched. */
    for(unsigned i=0;i<room->item_count;++i) {
        const O_WRK *item=&owner->source.items[i];
        RecvxRoomEntityState *state=&room->item_state[i];
        state->item_highlight_flags=(state->item_highlight_flags&~0x80u)|(item->mdflg&0x80u);
        state->item_light_counters[0]=item->ct0;state->item_light_counters[1]=item->ct1;
        state->item_light_counters[2]=item->ct2;state->item_light_angle=item->ayp;
        owner->item_wire_projection[i]=*state;
    }
    if(result) {
        const char *reason=owner->source.failure?owner->source.failure:"object.item-pulse.source";
        if(result==RECVX_ACTOR_SOURCE_INVALID)return fail(error,error_size,reason);
        return require_owner(error,error_size,reason);
    }
    return RECVX_ROOM_OK;
}

/* Box work and its collision arrays remain on the room source owner. */
int recvx_room_actor_graph_dynamic_floors(const RecvxRoomRuntimeView *room,
    RecvxRoomCollisionRecord misc[64],RecvxRoomCollisionRecord floors[64],
    RecvxRoomCollisionView *view,char *error,size_t error_size)
{
    const RecvxActorGraphRoomOwner *o=room?room->actor_graph_owner:NULL;
    if(!view || !misc || !floors || recvx_room_actor_graph_validate(room,o,error,error_size))return RECVX_ROOM_REQUIRED;
    const RecvxActorSourceState *s=&o->source;
    if(s->system.metc_n>64u || s->system.mflr_n>64u ||
       (s->system.metc_n && s->system.metcp!=s->box_misc_storage) ||
       (s->system.mflr_n && s->system.mflrp!=s->box_floor_storage))return RECVX_ROOM_REQUIRED;
    memset(view,0,sizeof(*view));
    for(unsigned g=1;g<3;++g) {
        unsigned n=g==1?s->system.metc_n:s->system.mflr_n;
        const ATR_WORK *a=g==1?s->system.metcp:s->system.mflrp;
        RecvxRoomCollisionRecord *r=g==1?misc:floors;
        view->records[g]=r;view->counts[g]=n;
        for(unsigned i=0;i<n;++i) {
            memset(&r[i],0,sizeof(r[i]));
            r[i].flags=a[i].flg;r[i].type=a[i].type;r[i].id=a[i].id;r[i].floor=a[i].flr_no;
            r[i].attributes=a[i].attr;memcpy(r[i].parameters,&a[i].prm0,4);
            memcpy(r[i].position,&a[i].px,12);memcpy(r[i].extent,&a[i].w,12);
        }
    }
    return RECVX_ROOM_OK;
}

static int room_boxes_range(RecvxRoomRuntimeView *room,
    const RecvxActorGraphFrameInput *input,uint32_t callback_flags,unsigned sleep_count,char *error,size_t error_size,
    unsigned first,unsigned limit,int indexed)
{
    if(callback_flags&0x40000000u)return RECVX_ROOM_OK;
    if(!room || !input || first>limit || limit>room->object_count ||
       room->object_count>RECVX_ROOM_RUNTIME_MAX_OBJECTS)return RECVX_ROOM_BAD_ARGUMENT;
    unsigned boxes=0;
    for(unsigned i=first;i<limit;++i)
    {
        unsigned type=0;
        if(recvx_room_object_control_type(room,i,&type))return RECVX_ROOM_REQUIRED;
        if(type==1u || type==8u || type==12u)++boxes;
    }
    if(!boxes)return RECVX_ROOM_OK;
    RecvxActorGraphRoomOwner *o=room->actor_graph_owner;
    if(recvx_room_actor_graph_validate(room,o,error,error_size) ||
       bind_player_source(o,input,error,error_size) || !source_state_bind(input,o) ||
       refresh_source_collision(room,o,error,error_size))return RECVX_ROOM_REQUIRED;
    for(unsigned i=first;i<limit;++i) {
        O_WRK *b=&o->source.objects[i];
        if(b->type!=1u && b->type!=8u && b->type!=12u)continue;
        import_object_scalars(b,&room->object_state[i],&o->wire_projection[i]);
    }
    o->source.box_sleep_count=sleep_count;
    bind_object_action(o,input);
    const int result=indexed ? recvx_actor_source_box_index(&o->source,first) :
        recvx_actor_source_boxes(&o->source);
    bind_object_action(o,NULL);
    o->source.box_sleep_count=0;
    /* Preserve original writes even when a later box refuses. */
    for(unsigned i=first;i<limit;++i) {
        const O_WRK *b=&o->source.objects[i];if(b->type!=1u && b->type!=8u && b->type!=12u)continue;
        RecvxRoomEntityState *r=&room->object_state[i];
        /* The indexed object pass can restart a release after the player tick.
         * Sample repeated 7 -> 6 transitions at the basic frame log cadence. */
        if(indexed && b->type==1u && o->source.player.mode2==18u &&
           o->source.player.mode3==6u && input->player_actor->mode[3]!=6u &&
           (input->player_actor->mode[3]!=7u || input->game_frame%120u==0u)) {
            fprintf(stderr,"Player push release: caller=bhObj001 room=%u/%u/%u generation=%llu frame=%u "
                "record=%u id=%u mode3=%u->6 psh_idx=%d wal_n=%d ct0=%d xz=%.4f,%.4f\n",
                input->stage,input->room_number,input->room_case,(unsigned long long)o->room_generation,
                input->game_frame,i,(unsigned)b->id,(unsigned)input->player_actor->mode[3],
                (int)o->source.player.psh_idx,o->source.room.wal_n,b->ct0,b->px,b->pz);
        }
        if(room->object_motion_state && i<room->object_motion_capacity)
            room->object_motion_state[i].type=b->type;
        r->flags=b->flg;r->status_flags=b->stflg;r->model_flags=b->mdflg;
        memcpy(r->position,&b->px,12);memcpy(r->angles,&b->ax,12);
        /* Indexed Game callers have not reached alpha/model yet (including
         * WAITING). Publish scalar prefixes only; standalone APIs retain root. */
        if(!indexed) {
            if(object_standalone_root(room,r,error,error_size))return RECVX_ROOM_REQUIRED;
        }
        o->wire_projection[i]=*r;
    }
    input->player_actor->mode[3]=o->source.player.mode3;
    if(result)return require_owner(error,error_size,o->source.failure?o->source.failure:"object.box.source");
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_boxes(RecvxRoomRuntimeView *room,
    const RecvxActorGraphFrameInput *input,uint32_t callback_flags,unsigned sleep_count,char *error,size_t error_size)
{
    return room_boxes_range(room,input,callback_flags,sleep_count,error,error_size,
        room && room->object_count<4u?room->object_count:4u,room?room->object_count:4u,0);
}

int recvx_room_actor_graph_box_index(RecvxRoomRuntimeView *room,
    const RecvxActorGraphFrameInput *input,uint32_t callback_flags,unsigned sleep_count,
    unsigned index,char *error,size_t error_size)
{
    if(!room || index<4u || index>=room->object_count)return RECVX_ROOM_BAD_ARGUMENT;
    return room_boxes_range(room,input,callback_flags,sleep_count,error,error_size,index,index+1u,1);
}

static int room_scalar_object_index(RecvxRoomRuntimeView *room,
    unsigned index,uint32_t special_flags,unsigned sleep_count,char *error,size_t error_size,
    int prefix_only,const uint32_t *thunder,const uint32_t *room_flags,
    const RecvxActorGraphFrameInput *input)
{
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!room || index<4u || index>=room->object_count || index>=128u ||
       recvx_room_actor_graph_validate(room,owner,error,error_size))return RECVX_ROOM_REQUIRED;
    O_WRK *work=&owner->source.objects[index];
    RecvxRoomEntityState *state=&room->object_state[index];
    RecvxRoomEntityState *before=&owner->wire_projection[index];
    import_object_scalars(work,state,before);
    if(state->aspect_speed!=before->aspect_speed)work->aspd=(int32_t)state->aspect_speed;
    before->aspect_speed=state->aspect_speed;
    /* Event link setter stores the actual source node separately from pose.
     * Read this scalar only for the handler which consumes it. */
    if(work->id==1210u) {
        memcpy(&work->lkono,&state->link_node,sizeof(work->lkono));
    }
    owner->source.system.sp_flg=special_flags;owner->source.box_sleep_count=sleep_count;
    if(!prefix_only) {
        owner->source.thunder_owner=thunder;
        owner->source.object_room_flags_owner=room_flags;
    }
    memset(owner->source.clpn_parent_written,0,sizeof(owner->source.clpn_parent_written));
    /* Only the active rotating controller's player-reading modes borrow the
     * player. Initial py0, mode0 setup, completed mode4 and sleeping work do not. */
    const int rotating=!prefix_only && (special_flags&4u) && work->id<1200u &&
        work->type==7u && (work->flg&1u) &&
        (!(work->stflg&0x1000000u) || sleep_count) &&
        work->py>=1.0f && work->mode0>=1u && work->mode0<=3u;
    if(rotating && (!input || !input->state_flags_owner || !input->game_flags_owner ||
       bind_player_source(owner,input,error,error_size)))
        return require_owner(error,error_size,"object.rotating-push.live-player-owner");
    owner->source.object_player_bound=rotating;
    owner->source.clpn_player_written=0;owner->source.clpn_input=input;
    bind_object_action(owner,input);
    const int result=prefix_only ? recvx_actor_source_object_prefix_index(&owner->source,index) :
        recvx_actor_source_scalar_object_index(&owner->source,index);
    bind_object_action(owner,NULL);
    owner->source.clpn_input=NULL;
    /* Retain the original flg2 clear even when a later model/EXP read fails. */
    if(input && owner->source.clpn_player_written)
        input->player_actor->flags2=owner->source.player.flg2;
    for(unsigned slot=0;slot<room->enemy_pool_count && slot<128u;++slot)
        if(owner->source.clpn_parent_written[slot])
            room->actor_state[slot].flags2=owner->source.actors[slot].flg2;
    owner->source.box_sleep_count=0;
    if(!prefix_only)owner->source.object_room_flags_owner=NULL;
    /* Even a later refusal retains original backup/controller prefixes. */
    state->flags=work->flg;state->status_flags=work->stflg;state->model_flags=work->mdflg;
    memcpy(state->position,&work->px,12);memcpy(state->angles,&work->ax,12);
    /* Backup remains in the authoritative source work, not a second scalar view. */
    owner->wire_projection[index]=*state;
    if(rotating && publish_player_source_prefix(owner,input,0)) {
        owner->source.box_prefix_failed=1;
        return require_owner(error,error_size,"object.rotating-push.player-publication");
    }
    if(result)return require_owner(error,error_size,owner->source.failure?
        owner->source.failure:"object.scalar.source");
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_scalar_object_index(RecvxRoomRuntimeView *room,
    unsigned index,uint32_t special_flags,unsigned sleep_count,const uint32_t *thunder,char *error,size_t error_size)
{
    return room_scalar_object_index(room,index,special_flags,sleep_count,error,error_size,0,thunder,NULL,NULL);
}

int recvx_room_actor_graph_scalar_object_index_sys(RecvxRoomRuntimeView *room,
    unsigned index,uint32_t special_flags,unsigned sleep_count,const uint32_t *thunder,const uint32_t *room_flags,char *error,size_t error_size)
{
    return room_scalar_object_index(room,index,special_flags,sleep_count,error,error_size,0,thunder,room_flags,NULL);
}

int recvx_room_actor_graph_live_object_index(RecvxRoomRuntimeView *room,
    const RecvxActorGraphFrameInput *input,unsigned index,unsigned sleep_count,
    int prefix_only,char *error,size_t error_size)
{
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!input || (prefix_only!=0 && prefix_only!=1) ||
       recvx_room_actor_graph_validate(room,owner,error,error_size))return RECVX_ROOM_REQUIRED;
    if(!source_state_bind(input,owner))return RECVX_ROOM_REQUIRED;
    return room_scalar_object_index(room,index,input->special_flags,sleep_count,
        error,error_size,prefix_only,input->thunder_owner,input->room_flags_owner,input);
}

int recvx_room_actor_graph_path_object_index(RecvxRoomRuntimeView *room,
    const RecvxActorGraphFrameInput *input,unsigned index,unsigned sleep_count,
    char *error,size_t error_size)
{
    RecvxActorGraphRoomOwner *owner=room?room->actor_graph_owner:NULL;
    if(!input || recvx_room_actor_graph_validate(room,owner,error,error_size) ||
       !source_state_bind(input,owner))return RECVX_ROOM_REQUIRED;
    /* RNG must never fall back to an isolated seed for this real caller. */
    owner->source.random_state=input->random_state;
    owner->source.object_path_room_flags=input->room_flags_owner;
    const int result=room_scalar_object_index(room,index,input->special_flags,sleep_count,
        error,error_size,0,input->thunder_owner,input->room_flags_owner,input);
    owner->source.object_path_room_flags=NULL;
    return result;
}

int recvx_room_actor_graph_object_prefix_index(RecvxRoomRuntimeView *room,
    unsigned index,uint32_t special_flags,unsigned sleep_count,char *error,size_t error_size)
{
    return room_scalar_object_index(room,index,special_flags,sleep_count,error,error_size,1,NULL,NULL,NULL);
}

int recvx_room_actor_graph_player_basic_action(RecvxRoomRuntimeView *room,
    RecvxRoomActorState *actor,RecvxPlayerActionWork *action,
    RecvxRoomEntityState *entity,RecvxPlayerCollisionProbe *probe,int32_t *count,
    const float previous[3],RecvxPlayerResource *resource,
    RecvxPlayerBasicFrameInput *services,uint32_t *state,
    char *error,size_t error_size)
{
    RecvxActorGraphRoomOwner *o=room?room->actor_graph_owner:NULL;
    if(!actor || !action || !entity || !probe || !count || !previous || !services || !state ||
       !resource || !resource->model_count || !services->floor_state || !services->effects ||
       recvx_room_actor_graph_validate(room,o,error,error_size) ||
       require_player_head(o,services->weapon_head_workspace,error,error_size) ||
       prepare_player_motion_owner(o,actor,error,error_size) ||
       refresh_source_collision(room,o,error,error_size) ||
       *count<SHRT_MIN || *count>SHRT_MAX || action->weapon_type>1u || action->damage_level>2u)
        return RECVX_ROOM_REQUIRED;
    RecvxActorSourceState *s=&o->source;BH_PWORK *p=&s->player;
    if(s->player_basic_prefix_failed)
        return require_owner(error,error_size,"player.basic-action.incomplete-frame-prefix");
    if(!s->random_state || s->random_state==&o->fallback_random ||
       actor->mode[0]!=1u || actor->mode[1]!=0u || actor->frame<0 ||
       !(actor->mode[2]<=6u || (actor->mode[2]>=9u && actor->mode[2]<=13u)))
        return require_owner(error,error_size,"player.basic-action.live-input-owner");
    const RecvxPlayerModel *body=&resource->models[0];
    if(!body->work || !body->pose || body->model.object_count!=o->player_node_count ||
       !o->player_node_count || !o->player_model_work || !o->player_nodes ||
       p->mlwP!=&p->mdl[0] || p->mlwP->owP!=o->player_model_work)
        return require_owner(error,error_size,"player.basic-action.accepted-model-owner");
    if(recvx_actor_source_effect_pool_bind(s,services->effects))
        return require_owner(error,error_size,"player.basic-action.effect-pool");
    if(recvx_player_action_workspace_write((unsigned char*)s->player_expansion,
        sizeof(EXP_WORK),action,probe))return RECVX_ROOM_REQUIRED;
    for(unsigned i=0;i<o->player_node_count;++i) {
        memcpy(o->player_model_work[i].mtx,body->work[i].matrix,64);
        o->player_model_work[i].flg=body->work[i].flags;
        memcpy(o->player_nodes[i].pos,body->pose[i].position,12);
        memcpy(o->player_nodes[i].ang,body->pose[i].angles,12);
    }
    p->flg=action->flags;p->stflg=action->status;p->flg2=actor->flags2;
    memcpy(&p->mode0,actor->mode,4);p->psh_ct=(short)*count;
    p->mtn_no=actor->motion_number;p->frm_no=actor->frame;p->mtn_add=actor->motion_add;p->mtn_md=actor->motion_mode;
    p->hokan_rate=actor->interpolation_rate;p->hokan_count=actor->interpolation_count;
    p->ct0=actor->counters[0];p->ct1=actor->counters[1];p->ct2=actor->counters[2];p->ct3=actor->counters[3];
    memcpy(&p->px,entity->position,12);memcpy(&p->pxb,previous,12);
    memcpy(&p->ax,entity->angles,12);p->ayp=action->turn_target_y;p->spd=action->speed;
    p->wpnr_no=action->weapon_number;p->hp=services->hp;p->flr_no=actor->floor;
    p->ar=services->radius;p->ah=services->height;
    p->footeff=services->floor_state->foot_effect;p->flr_snd=services->floor_state->sound;
    /* Ground XZ remains the actual previous post-model source publication. */
    s->player_expansion->yrct=action->turn_ticks;
    s->system.pad_on=services->pad_on;s->system.pad_old=services->pad_old;s->system.pad_ps=services->pad_press;
    s->system.pad_dx=services->pad_dx;s->system.pad_ax=services->pad_ax;
    s->system.st_flg=*state;s->system.gm_flg=services->game_flags;s->system.ply_id=action->player_id;
    s->player_resource=resource;
    s->player_footstep=services->footstep;s->player_footstep_context=services->footstep_context;
    s->player_weapon_effect=services->weapon_effect;s->player_weapon_context=services->weapon_sound_context;
    s->player_action_sound=services->action_sound;s->player_action_sound_context=services->action_sound_context;
    const int result=recvx_actor_source_player_basic_action(s);
    services->pad_on=s->system.pad_on;
    s->player_resource=NULL;s->player_footstep=NULL;s->player_footstep_context=NULL;
    s->player_weapon_effect=NULL;s->player_weapon_context=NULL;
    s->player_action_sound=NULL;s->player_action_sound_context=NULL;
    /* The raw controller may already have accepted sound/RNG/effects. Publish
     * scalar and workspace prefixes before returning a later refusal. */
    action->flags=p->flg;action->status=p->stflg;action->speed=p->spd;
    action->turn_target_y=p->ayp;action->turn_ticks=s->player_expansion->yrct;
    memcpy(&action->expansion_flags,p->exp1,sizeof(action->expansion_flags));
    memcpy(actor->mode,&p->mode0,4);actor->flags2=p->flg2;
    actor->motion_number=p->mtn_no;actor->frame=p->frm_no;actor->motion_add=p->mtn_add;actor->motion_mode=p->mtn_md;
    actor->interpolation_rate=p->hokan_rate;actor->interpolation_count=p->hokan_count;
    actor->counters[0]=p->ct0;actor->counters[1]=p->ct1;actor->counters[2]=p->ct2;actor->counters[3]=p->ct3;
    memcpy(entity->position,&p->px,12);memcpy(entity->angles,&p->ax,12);
    entity->flags=p->flg;entity->status_flags=p->stflg;
    *count=p->psh_ct;*state=s->system.st_flg;
    services->floor_state->sound=p->flr_snd;services->floor_state->foot_effect=p->footeff;
    const int projected=recvx_player_action_workspace_read((unsigned char*)s->player_expansion,
        sizeof(EXP_WORK),action,probe);
    if(result)return require_owner(error,error_size,s->failure?s->failure:"player.basic-action.source");
    if(projected)return require_owner(error,error_size,"player.basic-action.output-workspace");
    o->player_reset_entry_bank=NULL;
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_player_basic_pose_boundary(RecvxRoomRuntimeView *room,
    const RecvxPlayerResource *resource,const RecvxRoomEntityState *entity,
    RecvxRoomActorState *actor,RecvxRoomObjectPose *pose,unsigned count,
    int after_model,char *error,size_t error_size)
{
    RecvxActorGraphRoomOwner *o=room?room->actor_graph_owner:NULL;
    if(!resource || !resource->model_count || !entity || !actor || !pose ||
       (after_model!=0 && after_model!=1) || recvx_room_actor_graph_validate(room,o,error,error_size))
        return RECVX_ROOM_REQUIRED;
    RecvxActorSourceState *s=&o->source;BH_PWORK *p=&s->player;
    const RecvxPlayerModel *body=&resource->models[0];
    if(!body->work || count!=o->player_node_count || body->model.object_count!=count ||
       !o->player_model_work || !o->player_nodes ||
       recvx_room_actor_graph_player_texture_bind(o,resource,0) ||
       !p->exp1 || p->exp1!=o->player_head_workspace || p->mlwP!=&p->mdl[0] ||
       p->mlwP->owP!=o->player_model_work)
        return require_owner(error,error_size,"player.basic.pose-publication-owner");
    for(unsigned i=0;i<count;++i) {
        memcpy(o->player_model_work[i].mtx,body->work[i].matrix,64);
        if(!after_model) {
            memcpy(o->player_nodes[i].pos,pose[i].position,12);
            memcpy(o->player_nodes[i].ang,pose[i].angles,12);
        }
    }
    memcpy(&p->px,entity->position,12);memcpy(&p->ax,entity->angles,12);
    memcpy(&p->mode0,actor->mode,4);p->mdl_no=actor->model_number;
    p->stflg=entity->status_flags;p->flg2=actor->flags2;
    const int result=recvx_actor_source_player_basic_pose(s,after_model);
    if(after_model) {
        /* Retirement is an accepted source prefix, including on a later
         * ground read refusal. Publish before collision can be imported again. */
        actor->flags2=p->flg2;
        for(unsigned i=0;i<room->collision.counts[1];++i)
            room->collision.records[1][i].attributes=o->source_misc[i].attr;
    }
    if(!after_model)for(unsigned i=0;i<count;++i)
        memcpy(pose[i].angles,o->player_nodes[i].ang,12);
    if(result)return require_owner(error,error_size,s->failure?s->failure:"player.basic.pose-publication");
    return RECVX_ROOM_OK;
}

int recvx_room_actor_graph_player_head_pending(const RecvxRoomRuntimeView *room)
{
    const RecvxActorGraphRoomOwner *o=room?room->actor_graph_owner:NULL;
    return o && (o->source.head_frame_prefix || o->source.head_frame_failed);
}

void recvx_room_actor_graph_player_head_result(RecvxRoomRuntimeView *room,int accepted)
{
    RecvxActorGraphRoomOwner *o=room?room->actor_graph_owner:NULL;
    if(!o || !o->source.head_frame_prefix)return;
    /* Basic, scripted, damage and stair Head all publish EXP1 in Game. */
    if(accepted==1 && !o->source.head_frame_failed && !o->source.entered &&
       o->room_generation && room->actor_graph_generation==o->room_generation &&
       o->source.room_generation==o->room_generation) {
        o->source.player_basic_head_position_valid=1;
        o->source.head_frame_prefix=0;
    } else if(!accepted)o->source.head_frame_failed=1;
}

void recvx_room_actor_graph_player_basic_frame_result(RecvxRoomRuntimeView *room,int accepted)
{
    RecvxActorGraphRoomOwner *o=room?room->actor_graph_owner:NULL;
    if(accepted==1 && o && o->room_generation && o->source.room_generation==o->room_generation &&
       !o->source.entered)o->source.player_basic_prefix_failed=0;
}

int recvx_room_actor_graph_push(RecvxRoomRuntimeView *room,
    RecvxRoomActorState *actor,RecvxPlayerActionWork *action,
    RecvxRoomEntityState *entity,RecvxPlayerCollisionProbe *probe,int32_t *count,
    const float previous[3],RecvxPlayerResource *resource,
    const RecvxPlayerBasicFrameInput *services,uint32_t *state,int kind,
    char *error,size_t error_size)
{
    RecvxActorGraphRoomOwner *o=room?room->actor_graph_owner:NULL;
    if(!actor || !action || !entity || !probe || !count || !previous || !services || !state || !resource ||
       recvx_room_actor_graph_validate(room,o,error,error_size) ||
       require_player_head(o,services->weapon_head_workspace,error,error_size) ||
       prepare_player_motion_owner(o,actor,error,error_size) ||
       refresh_source_collision(room,o,error,error_size) ||
       *count<SHRT_MIN || *count>SHRT_MAX || action->weapon_type>1u || action->damage_level>2u)
        return RECVX_ROOM_REQUIRED;
    RecvxActorSourceState *s=&o->source;BH_PWORK *p=&s->player;
    if(recvx_player_action_workspace_write((unsigned char*)s->player_expansion,sizeof(EXP_WORK),action,probe))return RECVX_ROOM_REQUIRED;
    p->flg=action->flags;p->stflg=action->status;p->flg2=actor->flags2;
    memcpy(&p->mode0,actor->mode,4);p->psh_ct=(short)*count;
    p->mtn_no=actor->motion_number;p->frm_no=actor->frame;p->mtn_add=actor->motion_add;p->mtn_md=actor->motion_mode;
    p->hokan_rate=actor->interpolation_rate;p->hokan_count=actor->interpolation_count;
    p->ay=entity->angles[1];p->ayp=action->turn_target_y;p->spd=action->speed;
    memcpy(&p->px,entity->position,12);memcpy(&p->pxb,previous,12);
    p->flr_no=actor->floor;p->ar=services->radius;p->ah=services->height;
    /* rtspd is source-owned and updated by the original basic-rate prefix. */
    s->system.pad_on=services->pad_on;s->system.pad_old=services->pad_old;
    s->system.pad_dx=services->pad_dx;s->system.pad_ax=services->pad_ax;
    s->system.st_flg=*state;s->system.gm_flg=services->game_flags;
    s->system.ply_id=action->player_id;s->player_resource=resource;
    s->player_action_sound=services->action_sound;s->player_action_sound_context=services->action_sound_context;
    const int result=kind ? recvx_actor_source_push(s,kind) : player_source_collision(room,o);
    s->player_resource=NULL;s->player_action_sound=NULL;s->player_action_sound_context=NULL;
    actor->motion_bank=player_bank_projection(o,p->mnwP);
    actor->previous_motion_bank=player_bank_projection(o,p->mnwPb);
    s->player_motion_count=actor->motion_bank?actor->motion_bank->slot_count:0u;
    action->flags=p->flg;action->status=p->stflg;action->speed=p->spd;
    action->turn_target_y=p->ayp;action->radius_padding=s->player_expansion->arp;
    memcpy(actor->mode,&p->mode0,4);actor->flags2=p->flg2;
    actor->motion_number=p->mtn_no;actor->frame=p->frm_no;actor->motion_add=p->mtn_add;actor->motion_mode=p->mtn_md;
    actor->interpolation_rate=p->hokan_rate;actor->interpolation_count=p->hokan_count;
    memcpy(entity->position,&p->px,12);entity->angles[1]=p->ay;*count=p->psh_ct;*state=s->system.st_flg;
    if(recvx_player_action_workspace_read((unsigned char*)s->player_expansion,sizeof(EXP_WORK),action,probe))return RECVX_ROOM_REQUIRED;
    if(!actor->motion_bank || !actor->previous_motion_bank) {
        s->box_prefix_failed=1;
        return require_owner(error,error_size,"player.push.motion-publication-owner");
    }
    if(result)return require_owner(error,error_size,s->failure?s->failure:"player.push.source");
    s->wall_frame_prefix=0;
    return RECVX_ROOM_OK;
}
