#ifndef RECVX_PS2_ACTOR_GRAPH_ROOM_API_H
#define RECVX_PS2_ACTOR_GRAPH_ROOM_API_H

#include "versions/ps2/runtime/room_resource.h"
#include "versions/ps2/runtime/player_health.h"
#include "versions/ps2/runtime/actor_graph_callbacks.h"
#include "versions/ps2/runtime/player_resource.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct RecvxActorGraphRoomOwner RecvxActorGraphRoomOwner;
typedef unsigned char *(*RecvxRoomActorAllocator)(int size, int alignment);
int recvx_room_actor_graph_egg_view(const RecvxRoomRuntimeView *room,unsigned slot,
    unsigned *ordinal,RecvxRoomActorState *actor,RecvxRoomEntityState *entity);
int recvx_room_actor_graph_egg_pose(const RecvxRoomRuntimeView *room,unsigned slot,
    const RecvxRoomObjectPose **pose,const RecvxRoomObjectWork **work);

/* Call-scoped projection of an original dynamic hat/scope, borrowing the
 * donor room geometry and copying its actual O_WORK, never a second pose. */
typedef struct RecvxActorAttachmentView {
    unsigned slot, record, ordinal, first, count;
    const RecvxRoomObjectPose *skin_pose; /* Borrowed through the current room draw. */
    RecvxRoomActorState actor;
    RecvxRoomEntityState entity;
    RecvxRoomObjectWork work[256];
    uint32_t flags[256];
} RecvxActorAttachmentView;
int recvx_room_actor_graph_attachment(const RecvxRoomRuntimeView *room,
    unsigned slot, RecvxActorAttachmentView *view);
/* Read-only FIFO iterator over actual ID1/304 modifier entries. Caller starts
 * queue_cursor at0; positive plane count advances it, zero is end, -1 refuses.
 * Never clears the queue or reruns a controller; frozen frames retain values. */
int recvx_room_actor_graph_shadow_volume(const RecvxRoomRuntimeView *room,
    unsigned *queue_cursor, float planes[RECVX_MODIFIER_MAX_PLANES][4]);
/* Main draw prepare only: original matrix writes once; retained values keyed
 * to the published room/view. pt10-off publishes an empty derived view.
 * Each accepted volume retains its original mdflg40 mirror visibility; final
 * reflection filters pure values without reading live work or writing mtx. */
int recvx_room_actor_graph_shadow_prepare(RecvxRoomRuntimeView *room,
    uint64_t generation, uint64_t view_serial, uint32_t part_flags, uint32_t game_flags);
int recvx_room_actor_graph_shadow_prepared_volume(const RecvxRoomRuntimeView *room,
    uint64_t generation, uint64_t view_serial, unsigned *cursor, float planes[RECVX_MODIFIER_MAX_PLANES][4],
    unsigned *mirror_visible);

/* Original Event2f allocation after source flag OR800. Full-pool drop is OK. */
int recvx_room_actor_graph_event_shadow(RecvxRoomRuntimeView *room,
    RecvxEffectInstancePool *effects, unsigned record, float x, float y, float z,
    char *error, size_t error_size);

/* Call-local field borrows of the actual shared SYS.ef request, not a copy or
 * effect allocation. No pointer may survive the equipment caller. */
typedef struct RecvxRoomEquipmentEffectFields {
    uint32_t *flags;
    uint16_t *id, *type, *model_version;
    int16_t *floor, *angle_x, *angle_y;
    float *position[3], *scale[3];
} RecvxRoomEquipmentEffectFields;
int recvx_room_actor_graph_equipment_effect_fields(const RecvxRoomRuntimeView *room,
    RecvxRoomEquipmentEffectFields *fields);

/* Compatible tagged pointer-free source type, defined by each C family.
 * Borrow only during a reached request; the shared pool must still belong to
 * the same source generation. No allocation, reset, copyback or retained borrow. */
struct EF_WORK;
struct EF_WORK *recvx_actor_effect_request_borrow(const RecvxEffectInstancePool *pool,
    uint64_t generation);

/* Check the actual shared source allocation identity at a reached producer;
 * this read performs no bind, allocation or scratch write. */
/* Selected work is an already mapped enemy pool slot. No model preflight. */
int recvx_room_actor_graph_event_sensya(RecvxRoomRuntimeView *room,
    RecvxEffectInstancePool *effects,unsigned slot,const float point[6],int *allocated);
int recvx_room_actor_graph_event_effect_pool(const RecvxRoomRuntimeView *room,
    const RecvxEffectInstancePool *effects);

/* Live startup fields, not a SYS_WORK copy. The source initializer writes each
 * referenced SYS pointer immediately; allocation failure retains that prefix. */
typedef struct RecvxPlayerStartupBindings {
    unsigned char **workspace[11];
    unsigned char **checkpoint, **cursor;
    const unsigned int *save_flags;
    const int *game_mode;
    const char *player_id;
    const unsigned int *saved_status;
    const short *saved_hp;
    const char *saved_weapon;
    size_t saved_count;
    unsigned int *callback_flags;
    unsigned char *(*allocate)(unsigned index, int size, int alignment);
} RecvxPlayerStartupBindings;

/* Full bhInitPlayer runs at Monitor case4 on its real destination graph player.
 * Later case4 enemy preparation preserves that player. No mode0/room-return claim. */
int recvx_room_actor_graph_initialize_player(RecvxActorGraphRoomOwner *owner,
    const RecvxPlayerStartupBindings *startup, char *error, size_t error_size);
int recvx_room_actor_graph_player_startup_view(const RecvxActorGraphRoomOwner *owner,
    int32_t *hp, unsigned int *status, char *weapon);

/* FinishRoom placement runs on the actual prepared graph player and live EXP0.
 * Existing native player scalars are the explicit cross-room import seam;
 * placement/probe/action consumers receive derived fields after source writes. */
typedef struct RecvxPlayerPlacementBindings {
    const RecvxRoomStateView *room;
    unsigned int *callback_flags;
    const char *player_id;
    const unsigned char *position;
    const int8_t *saved_floor;
    const float *saved_position;
    const int32_t *saved_angle;
    const unsigned int *saved_status;
    const char *saved_weapon;
    size_t saved_count;
    unsigned char *expansion, *head, *etc;
    size_t workspace_size, etc_size;
    int8_t *floor, *previous_floor;
    unsigned int *status;
    char *weapon;
    float *radius_current, *radius_target;
} RecvxPlayerPlacementBindings;
int recvx_room_actor_graph_place_player(RecvxActorGraphRoomOwner *owner,
    const RecvxPlayerPlacementBindings *binding, RecvxRoomPlayerPlacement *view,
    char *error, size_t error_size);



/* Preserve bhCheckMothEgg operands until the destination pool is attached. */
int recvx_room_actor_graph_prepare_moth_eggs(RecvxActorGraphRoomOwner *owner,
    uint64_t room_generation, uint32_t player_status, char *error, size_t error_size);

/* Original bhResetPlayer on the prepared destination after body READEND.
 * Source BH_PWORK/EXP0 remain authoritative; refusal retains the accepted prefix.
 * player_id selects the physical profile. story_player owns saved HP/status.
 * The subpack callback returns zero on acceptance, and borrows live SYS flags. */
int recvx_room_actor_graph_reset_player(RecvxActorGraphRoomOwner *owner,
    RecvxPlayerResource *resource, RecvxPlayerHairObject *hair, RecvxRoomActorState *actor,
    RecvxPlayerActionWork *action, RecvxRoomEntityState *entity, unsigned player_id,
    unsigned story_player, int game_mode, const unsigned int *saved_status, const short *saved_hp, size_t saved_count,
    int32_t *hp, unsigned int *status, int (*subpack)(void *), void *context,
    char *error, size_t error_size);

/* Same-room handoff between completed frames only. Ready is 1, a temporary
 * borrow is 0, and a broken owner is -1. Stage prepares independent bridges
 * without changing any live source state. Commit consumes the stage after
 * Monitor replaces the body and banks at their stable addresses. */
typedef struct RecvxPlayerGraphSwap RecvxPlayerGraphSwap;
int recvx_room_actor_graph_player_swap_ready(const RecvxRoomRuntimeView *room,
    const RecvxPlayerResource *current);
int recvx_room_actor_graph_player_swap_stage(const RecvxRoomRuntimeView *room,
    const RecvxPlayerResource *current, const RecvxPlayerResource *next,
    const RecvxRoomActorState *actor, unsigned profile, RecvxPlayerGraphSwap **stage);
void recvx_room_actor_graph_player_swap_discard(RecvxPlayerGraphSwap *stage);
void recvx_room_actor_graph_player_swap_commit(RecvxPlayerGraphSwap *stage,
    const RecvxRoomActorState *actor, const RecvxPlayerActionWork *action);

/* PC process options: global handgun kills/head gore/random critical default on. INI startup
 * settings and host hotkeys do not alter saved PS2 work. */
void recvx_actor_set_random_headshots(int enabled);
void recvx_actor_set_handgun_kills(int all, unsigned enemies);
int recvx_actor_handgun_kills_all(void);
void recvx_actor_set_head_gore(int enabled);
int recvx_actor_head_gore_enabled(void);
void recvx_actor_set_hunter_decapitation(int enabled);
void recvx_actor_set_player_tests(int invincible, int lock_hp, int infinite_ammo, int infinite_healing);
int recvx_actor_infinite_healing(void);
int recvx_actor_hunter_decapitation_enabled(void);

/* Original 30 Hz player controller, independent of presentation rate. */
enum { RECVX_STEVE_CRAWL_TICKS = 300, RECVX_STEVE_SETTLE_TICKS = 25 };
#define RECVX_STEVE_TORSO_OFFSET 1.45f
#define RECVX_STEVE_TORSO_LIFT 0.61f
typedef struct RecvxSteveFinishView {
    unsigned kind, age, split_age, crawl_steps, grounded, lower_count;
    /* Synchronous render borrow. Captured packets retain only vertices. */
    float release[2][3];
    const float (*chain)[3];
    const RecvxRoomGeometryVertex (*relaxed)[43];
    const RecvxRoomObjectWork *lower_work;
    const RecvxRoomObjectPose *lower_pose;
    float origin[3];
    int yaw;
} RecvxSteveFinishView;
int recvx_room_steve_finish(const RecvxRoomRuntimeView *room, RecvxSteveFinishView *view);

/* PlyCapColTab joint 5 sphere, both the radius and local +Y offset are 9/10. */
#define RECVX_HUNTER_HEAD_RADIUS 0.9f
typedef struct RecvxHunterDecapitationView {
    float center[3], direction[2], roll, floor_y, head_basis[12];
    unsigned age, landed;
    /* A copy of the attacking claw, never a borrowed pointer. */
    unsigned hold;
    float hold_matrix[16];
} RecvxHunterDecapitationView;
int recvx_room_actor_graph_hunter_decapitation(const RecvxRoomRuntimeView *room,
    RecvxHunterDecapitationView *view);
typedef struct RecvxActorHeadGoreView {
    /* World plane: dot(normal, position - origin) <= 0 survives. Derived
     * every draw from original neck/head joints, including corpse animation. */
    float origin[3], normal[3], lateral[3];
    unsigned body, acid, age; /* 0 accessory, 1 zombie, 2 Cerberus */
} RecvxActorHeadGoreView;
typedef struct RecvxLegGoreView {
    RecvxActorHeadGoreView planes[2];
    RecvxLegCut legs[2];
    uint64_t generation;
    unsigned body, slot;
} RecvxLegGoreView;
int recvx_room_actor_graph_legs(const RecvxRoomRuntimeView *room, unsigned slot, RecvxLegGoreView *view);
unsigned recvx_room_actor_graph_leg_age(const RecvxRoomRuntimeView *room,unsigned slot,uint64_t generation,unsigned side);
/* Low byte is the stock equipment family, high byte bit 0 the
 * non-ammo variant. No new index into any PS2 item table. */
#define RECVX_AXE_TYPE 0x108u
#define RECVX_AXE_WORD(word) ((((word)>>16)&0x1ffu)==RECVX_AXE_TYPE)
/* Host capability fixed before room entry. Never changes existing inventory. */
void recvx_room_axe_assets(int available);
int recvx_room_axe_drop(const RecvxRoomRuntimeView *room,float position[3],int take);
int recvx_room_tyrant_claws(const RecvxRoomRuntimeView *room,unsigned slot,unsigned model,float matrices[3][16]);
int recvx_room_axe_detached(const RecvxRoomRuntimeView *room,unsigned slot);
unsigned recvx_room_spotter_damage(const RecvxRoomRuntimeView *room,unsigned slot,float position[3]);
unsigned recvx_room_actor_graph_drag(const RecvxRoomRuntimeView *room, const RecvxDragSegment **segments);
/* 0: original presentation; 1: severed; negative: invalid/stale owner. */
int recvx_room_actor_graph_head_gore(const RecvxRoomRuntimeView *room,
    unsigned slot, RecvxActorHeadGoreView *view);

/* Effect-only tags: slots 0..127 are enemies and 128 is the player.
 * Ordinary objects live for the room generation, with no enemy epoch. */
enum { RECVX_EFFECT_OBJECT_BASE = 129 };
int recvx_room_afterimage_object(void *context,unsigned index,unsigned node,
    unsigned *vertices,unsigned *flags);
typedef struct RecvxRoomAfterimageView {
    unsigned record, model, node, alpha, object_parent;
    float matrix[16];
    const float (*vertices)[8];
    unsigned vertex_count;
} RecvxRoomAfterimageView;
/* Current Effect-pass draw list, ordered like bhDrawEffect. */
unsigned recvx_room_actor_graph_afterimages(const RecvxRoomRuntimeView *room,
    RecvxRoomAfterimageView *views, unsigned capacity);

typedef struct RecvxRoomEffectModelView {
    unsigned record, model, node, texture_stream, linear;
    float matrix[16];
} RecvxRoomEffectModelView;
/* Reached model callbacks in ef_fnc order; UINT_MAX means the required draw owner is invalid. */
unsigned recvx_room_actor_graph_effect_models(const RecvxRoomRuntimeView *room, uint32_t game_flags,
    RecvxRoomEffectModelView *views, unsigned capacity);
/* Returns RECVX_ROOM_OK for a rigid node or a successfully captured skin group. */
int recvx_room_actor_afterimage_copy(void *context, const void *actor, unsigned model,
    unsigned node, const float origin[3], float (*vertices)[8], unsigned count,
    int *skinned, unsigned *mesh_node);

typedef struct RecvxRoomActorMorphNode {
    float position[3];
    int32_t angles[3];
    uint32_t eval_flags;
    const int *vlist;
    size_t vlist_size;
    const short *plist;
    size_t plist_size;
    const float *matrix;
} RecvxRoomActorMorphNode;
typedef struct RecvxRoomActorMorphView {
    unsigned model_ordinal, node_count;
    const RecvxRoomActorMorphNode *nodes;
    /* Borrowed during submit; null for rigid meshes. */
    const RecvxRoomSkinVertex *skinned_vertices;
    float skinned_origin[3];
} RecvxRoomActorMorphView;
typedef int (*RecvxRoomActorMorphSubmit)(void *context,
    const RecvxRoomActorMorphView *view);
/* Original Common33 control-point ordering and sampling, also used by Common32. */
void recvx_source_event_spline(const float points[4][3], int count, int total, float answer[3]);
/* bhSetPlayer initial floor caller uses the real prepared graph player.
 * Exports only source floor/history/py, including accepted failure prefixes;
 * it never snaps gpy or EXP0 probes. Room-return keeps its distinct path. */
int recvx_room_actor_graph_initial_player_floor(void *context, RecvxRoomActorState *actor,
    RecvxRoomEntityState *entity, const float *ground, size_t ground_count,
    char *error, size_t error_size);
/* Existing saved final-POS bridge synchronizes only the newly live py/floor
 * subset before body/camera/Event. Not a repeated placement or source dispatch. */
int recvx_room_actor_graph_restore_saved_player_floor(RecvxActorGraphRoomOwner *owner,
    const RecvxRoomPlayerPlacement *placement, char *error, size_t error_size);
/* Explicit isolated state API service: local native BH_PWORK, same original
 * floor/caller body, no production fallback or synthetic full actor graph. */
int recvx_player_initial_floor_isolated(void *context, RecvxRoomActorState *actor,
    RecvxRoomEntityState *entity, const float *ground, size_t ground_count,
    char *error, size_t error_size);
struct RecvxPlayerActionWork;
struct RecvxPlayerCollisionProbe;
struct RecvxPlayerFloorState;
struct RecvxPlayerKnifeWork;
struct RecvxPlayerPouchState;
struct RecvxPlayerBasicFrameInput;
struct RecvxPlayerResource;
/* FinishRoom allocation after SubPack/hair and before arm flags. The callback
 * reserves sizeof(native PP_WORK) on the actual room arena, never PS2 bytes.
 * Publishes exp2 once; continuous work borrows until checked room retirement. */
int recvx_room_actor_graph_initialize_player_pouch(RecvxActorGraphRoomOwner *owner,
    uint64_t room_generation, RecvxRoomActorAllocator allocate,
    struct RecvxPlayerPouchState *view, char *error, size_t error_size);
/* Original PlyPchMain runs before motion sampling; PP_WORK stays in the room
 * source owner. The five-scalar pouch is a derived diagnostic publication. */
int recvx_room_actor_graph_player_pouch(RecvxRoomRuntimeView *room,
    const RecvxRoomActorState *actor,const struct RecvxPlayerActionWork *action,
    struct RecvxPlayerResource *resource,uint32_t pad_on,unsigned char *head,
    struct RecvxPlayerPouchState *view,char *error,size_t error_size);
int recvx_room_actor_graph_player_damage(RecvxRoomRuntimeView *room,
    RecvxRoomActorState *actor, struct RecvxPlayerActionWork *action,
    RecvxRoomEntityState *entity, uint32_t *state, uint32_t *game,
    const struct RecvxPlayerResource *resource, const struct RecvxPlayerBasicFrameInput *services,
    char *error,size_t error_size);
int recvx_room_actor_graph_cylinder_effect(RecvxRoomRuntimeView *room,
    const RecvxRoomCollisionRecord *wall, const float candidate[3],
    RecvxRoomActorState *actor, struct RecvxPlayerActionWork *action,
    const RecvxRoomEntityState *entity, uint32_t *state,
    struct RecvxEffectInstancePool *effects);
int recvx_room_actor_graph_clear_event_effects(RecvxRoomRuntimeView *room,
    struct RecvxEffectInstancePool *effects, RecvxActorExternalEffectClear clear, void *context);
int recvx_room_actor_graph_clear_casings(RecvxRoomRuntimeView *room,
    struct RecvxEffectInstancePool *effects);
/* Read live ordinary work dispatch type; immutable resource metadata is not a clock. */
int recvx_room_object_control_type(const RecvxRoomRuntimeView *room,unsigned index,unsigned *type);
/* Read-only current group for the adopted presenter; not stored-list admission. */
int recvx_room_object_draw_group(const RecvxRoomRuntimeView *room,unsigned index,unsigned *group);
struct RecvxActorGraphFrameInput;
struct RecvxItemBoxResume;
/* begin=1 consumes the selected interaction once; begin=0 runs original lids.
 * sound(prepare=1) returns0 ready/1 waiting/negative failure; prepare=0 submits.
 * Resource waiting precedes source writes; later refusal retains source prefix. */
int recvx_room_actor_graph_item_box(RecvxRoomRuntimeView *room,
    const struct RecvxActorGraphFrameInput *input,uint32_t *callbacks,
    unsigned sleep_count,int begin,unsigned record,
    int (*sound)(void *context,unsigned prepare),void *sound_context,char *error,size_t error_size);
/* Resumable continuation for the reached type-100 source loop.  Returns
 * RECVX_ROOM_ACTOR_WAITING (-1) while the same plain-data resume record holds
 * the object index/phase; it never converts a legitimate wait to success. */
enum { RECVX_ROOM_ACTOR_WAITING = -1 };
int recvx_room_actor_graph_item_box_resume(RecvxRoomRuntimeView *room,
    const struct RecvxActorGraphFrameInput *input,uint32_t *callbacks,
    unsigned sleep_count,struct RecvxItemBoxResume *resume,
    uint64_t invocation_serial,unsigned loop_now,unsigned loop_count,
    int (*sound)(void *context,unsigned prepare),void *sound_context,
    char *error,size_t error_size);
int recvx_room_actor_graph_boxes(RecvxRoomRuntimeView *room,
    const struct RecvxActorGraphFrameInput *input,uint32_t callback_flags,unsigned sleep_count,char *error,size_t error_size);
/* Indexed production windows preserve each controller's actual owner and
 * publish its accepted prefix before the next object can execute. */
int recvx_room_actor_graph_item_box_index_resume(RecvxRoomRuntimeView *room,
    const struct RecvxActorGraphFrameInput *input,uint32_t *callbacks,
    unsigned sleep_count,struct RecvxItemBoxResume *resume,
    uint64_t invocation_serial,unsigned loop_now,unsigned loop_count,
    int (*sound)(void *,unsigned),void *sound_context,unsigned index,char *error,size_t error_size);
int recvx_room_actor_graph_box_index(RecvxRoomRuntimeView *room,
    const struct RecvxActorGraphFrameInput *input,uint32_t callback_flags,unsigned sleep_count,
    unsigned index,char *error,size_t error_size);
int recvx_room_actor_graph_scalar_object_index(RecvxRoomRuntimeView *room,
    unsigned index,uint32_t special_flags,unsigned sleep_count,const uint32_t *thunder,char *error,size_t error_size);
int recvx_room_actor_graph_scalar_object_index_sys(RecvxRoomRuntimeView *room,
    unsigned index,uint32_t special_flags,unsigned sleep_count,const uint32_t *thunder,const uint32_t *room_flags,char *error,size_t error_size);
/* Reached type6 source prefix before the existing spotlight node/light service.
 * Backup stays on source O_WRK; accepted position/status are derived to room. */
/* Type9 borrows actual POS/live flags/RNG/fade at original read/write points. */
/* Live ordinary scalar/prefix caller, sharing the reached ActionWeapon service. */
int recvx_room_actor_graph_live_object_index(RecvxRoomRuntimeView *room,
    const struct RecvxActorGraphFrameInput *input,unsigned index,unsigned sleep_count,
    int prefix_only,char *error,size_t error_size);
int recvx_room_actor_graph_path_object_index(RecvxRoomRuntimeView *room,
    const struct RecvxActorGraphFrameInput *input,unsigned index,unsigned sleep_count,
    char *error,size_t error_size);
int recvx_room_actor_graph_object_prefix_index(RecvxRoomRuntimeView *room,
    unsigned index,uint32_t special_flags,unsigned sleep_count,char *error,size_t error_size);
/* Continuous item pulse on the room's actual source scalar work. External
 * changes are imported by field delta; the renderer consumes the derived view. */
/* One source item pass: own gate, backup, pulse/RNG, alpha, ordered model.
 * Source scalar/pv/root prefixes survive failure; no nested source entry. */
int recvx_room_actor_graph_items_ordered(RecvxRoomRuntimeView *room, uint32_t *random_state,
    char *error, size_t error_size);
int recvx_room_actor_graph_item_pulses(RecvxRoomRuntimeView *room,uint32_t *random_state,
    char *error,size_t error_size);
int recvx_room_actor_graph_dynamic_floors(const RecvxRoomRuntimeView *room,
    RecvxRoomCollisionRecord misc[64],RecvxRoomCollisionRecord floors[64],
    RecvxRoomCollisionView *view,char *error,size_t error_size);
int recvx_room_actor_graph_push(RecvxRoomRuntimeView *room,
    RecvxRoomActorState *actor,struct RecvxPlayerActionWork *action,
    RecvxRoomEntityState *entity,struct RecvxPlayerCollisionProbe *probe,int32_t *count,
    const float previous[3],struct RecvxPlayerResource *resource,
    const struct RecvxPlayerBasicFrameInput *services,uint32_t *state,int kind,
    char *error,size_t error_size);
/* Original ordinary action/rate/turn family; no second Pad or motion tick.
 * Accepted source writes survive any later frame refusal. */
int recvx_room_actor_graph_player_basic_action(RecvxRoomRuntimeView *room,
    RecvxRoomActorState *actor,struct RecvxPlayerActionWork *action,
    RecvxRoomEntityState *entity,struct RecvxPlayerCollisionProbe *probe,int32_t *count,
    const float previous[3],struct RecvxPlayerResource *resource,
    struct RecvxPlayerBasicFrameInput *services,uint32_t *state,
    char *error,size_t error_size);
/* Source texture identity is established before the first draw, not by a tick. */
int recvx_room_actor_graph_player_texture_bind(RecvxActorGraphRoomOwner *owner,
    const struct RecvxPlayerResource *resource,int reset);
int recvx_room_actor_graph_player_texture_unbind(RecvxActorGraphRoomOwner *owner,
    const struct RecvxPlayerResource *resource);
int recvx_room_actor_graph_player_texture_view(const RecvxActorGraphRoomOwner *owner,
    const struct RecvxPlayerResource *resource,unsigned model,unsigned *first,unsigned *count);
int recvx_room_actor_graph_player_basic_pose_boundary(RecvxRoomRuntimeView *room,
    const struct RecvxPlayerResource *resource,const RecvxRoomEntityState *entity,
    RecvxRoomActorState *actor,RecvxRoomObjectPose *pose,unsigned count,
    int after_model,char *error,size_t error_size);
int recvx_room_actor_graph_player_head_pending(const RecvxRoomRuntimeView *room);
void recvx_room_actor_graph_player_head_result(RecvxRoomRuntimeView *room,int accepted);
void recvx_room_actor_graph_player_basic_frame_result(RecvxRoomRuntimeView *room,int accepted);
/* Original firearm entry/raise/hold/lower; caller retains motion/collision.
 * All target queries use this room's authoritative actor/capsule owner. */
int recvx_room_actor_graph_player_firearm(RecvxRoomRuntimeView *room,
    RecvxRoomActorState *actor, struct RecvxPlayerActionWork *action,
    struct RecvxPlayerKnifeWork *attack, uint32_t *system_flags, uint32_t *game_flags,
    uint32_t pad_on, uint32_t pad_press, int32_t pad_dx, int32_t pad_ax,
    unsigned *inventory, unsigned char *head_workspace, struct RecvxPlayerPouchState *pouch,
    int32_t *yaw, char *error, size_t error_size, const struct RecvxPlayerResource *resource,
    struct RecvxPlayerBasicFrameInput *services);

/* Opaque allocation keeps production callers independent from generated
 * actor_source_types.h, whose Ninja/work declarations may already be visible
 * through another source family in the same translation unit. */
RecvxActorGraphRoomOwner *recvx_room_actor_graph_create(void);
/* Prepare the same source pool later consumed by room attach. No room borrow. */
int recvx_room_actor_graph_prepare_enemy(RecvxActorGraphRoomOwner *owner);
/* Complete original startup effect initialization on the same destination
 * later consumed by player/enemy/RDT; checked partial writes refuse replay. */
int recvx_room_actor_graph_initialize_effect(RecvxActorGraphRoomOwner *owner,
    const RecvxActorEffectInitialization *initialization);
/* FinishRoom's active model0 root/tree on the prepared destination owner.
 * Direct root/O_WORK writes retain the source prefix on tree refusal. The
 * 0x1080 linked/preserved-base branches remain unsupported at this entry. */
int recvx_room_actor_graph_finish_model(RecvxActorGraphRoomOwner *owner,
    RecvxRoomEntityState *entity, const RecvxRoomEnemyModel *model,
    const RecvxRoomResourceView *resource, char *error, size_t error_size);
/* Validate the current source descriptor for a room model with no nodes. */
int recvx_room_actor_graph_empty_model(const RecvxRoomRuntimeView *room,
    unsigned record, unsigned ordinal, char *error, size_t error_size);
/* Actual request-time initialization, including an already prepared startup
 * owner. Projection returns nonzero on acceptance; refusal retains the source
 * prefix and blocks preparation/attachment until checked owner retirement. */
int recvx_room_actor_graph_initialize_room(RecvxActorGraphRoomOwner *owner,
    const RecvxActorRoomInitialization *initialization);
/* Source bhInitRoomChangeSystem counter reset on the single destination
 * owner, before or after source preparation. Fresh host storage binding does
 * not run bhInitEnemy; mflrp/metcp tables remain separate required producers. */
int recvx_room_actor_graph_reset_dynamic_collision(RecvxActorGraphRoomOwner *owner);
/* Source blood-layer cursor prefix; only during the active request initializer. */
int recvx_room_actor_graph_reset_blood_cursor(RecvxActorGraphRoomOwner *owner);
/* Derived native x64 work view; never the PS2 disk/save layout. */
int recvx_room_actor_graph_enemy_work(RecvxActorGraphRoomOwner *owner,
    unsigned char **work, unsigned *bytes, unsigned *slots);
/* Checked retirement: failure retains the owner and all outstanding borrows. */
int recvx_room_actor_graph_destroy(RecvxActorGraphRoomOwner *owner);
int recvx_room_actor_graph_attach_mode(RecvxRoomRuntimeView *room,
    RecvxActorGraphRoomOwner *owner, unsigned game_mode, unsigned hard_story,
    uint64_t room_generation, char *error, size_t error_size);
int recvx_room_actor_graph_attach(RecvxRoomRuntimeView *room,
    RecvxActorGraphRoomOwner *owner, uint64_t room_generation,
    char *error, size_t error_size);
int recvx_room_actor_graph_detach(RecvxRoomRuntimeView *room,
    RecvxActorGraphRoomOwner *owner);
/* Resolve the source-owned mutable material block, retaining the disk view
 * for actor families whose materials have not entered this source owner. */
int recvx_room_actor_graph_model_resource(const RecvxRoomRuntimeView *room,
    unsigned slot, unsigned ordinal, RecvxRoomResourceView *view);
/* Execute the original synchronous morph draw scope for one source actor.
 * The callback sees temporary geometry only during the call; all source
 * pointers and local positions are restored before this function returns. */
int recvx_room_actor_graph_morph_draw(RecvxRoomRuntimeView *room, unsigned slot,
    RecvxRoomActorMorphSubmit submit, void *context, char *error, size_t error_size);
int recvx_room_actor_graph_event_morph(RecvxRoomRuntimeView *room, unsigned kind,
    unsigned index, const unsigned char *instruction, size_t size, int cnt2, int cnt3,
    unsigned *source_result, char *error, size_t error_size);
int recvx_room_actor_graph_morph_active(const RecvxRoomRuntimeView *room, unsigned slot);
int recvx_room_actor_graph_validate(const RecvxRoomRuntimeView *room,
    const RecvxActorGraphRoomOwner *owner, char *error, size_t error_size);
int recvx_room_actor_graph_publish(RecvxRoomRuntimeView *room,
    RecvxRoomRuntimeView *candidate, RecvxActorGraphRoomOwner *owner,
    char *error, size_t error_size);
unsigned recvx_room_actor_graph_actor_count(const RecvxActorGraphRoomOwner *owner);
/* Retained bhControlEnemy en_obj FIFO. An end result is zero, refusal is -1. */
int recvx_room_actor_graph_enemy_object_slot(const RecvxRoomRuntimeView *room,
    unsigned index,unsigned *slot);
/* Source equipment parents: two reached reads, deliberately separate.
 * Scalar reads do not inspect ML_WORK; joint reads verify the live source
 * descriptor and actual O_WORK span, including advanced/cross-ordinal views.
 * No control, publication, ownership transfer or model evaluation occurs. */
/* Allocation-local observation only. Zero order means no confirmed death.
 * A zero weapon with positive order means no supported player attribution. */
typedef struct RecvxZombieDeath {
    uint64_t order;
    uint8_t weapon, volley;
} RecvxZombieDeath;
int recvx_room_actor_graph_departed_enemy(const RecvxRoomRuntimeView *room,
    unsigned record, RecvxRoomActorSourceIdentity identity);
int recvx_room_actor_graph_pickup_clear(const RecvxRoomRuntimeView *room,
    const float from[3], const float delta[3]);
int recvx_room_actor_graph_zombie_death(const RecvxRoomRuntimeView *room,
    RecvxRoomActorSourceIdentity identity, RecvxZombieDeath *out);

/* Same observation for either a zombie or a Cerberus. */
int recvx_room_actor_graph_enemy_death(const RecvxRoomRuntimeView *room,
    RecvxRoomActorSourceIdentity identity, RecvxZombieDeath *out);

/* Validate an enemy link allocation without requiring an active flag or model. */
int recvx_room_actor_graph_link_parent_valid(const RecvxRoomRuntimeView *room,
    RecvxRoomActorSourceIdentity identity, unsigned slot);
int recvx_room_actor_graph_parent_scalar(const RecvxRoomRuntimeView *room,
    RecvxRoomActorSourceIdentity identity, unsigned status, uint32_t *value);
/* Scalar root position query: no model, active flag or matrix borrow. */
struct RecvxEventObjectRoot;
int recvx_room_actor_graph_player_joint(const RecvxRoomRuntimeView *room,
    unsigned node, float matrix[16]);
int recvx_room_actor_graph_player_appearance_joint(const RecvxRoomRuntimeView *room,
    const struct RecvxPlayerResource *resource,unsigned node,float matrix[16]);
int recvx_room_actor_graph_player_joint_position(const RecvxRoomRuntimeView *room,
    unsigned node, float position[3]);
/* Reached Common7/11: source root/backup scalar borrow, no model/active gate.
 * Publication retains matrices and never refreshes backups or controllers. */
int recvx_room_actor_graph_enemy_root(RecvxRoomRuntimeView *room, unsigned slot,
    struct RecvxEventObjectRoot *root);
int recvx_room_actor_graph_enemy_root_publish(RecvxRoomRuntimeView *room, unsigned slot);
int recvx_room_actor_graph_player_root(RecvxRoomRuntimeView *room, struct RecvxEventObjectRoot *root);
int recvx_room_actor_graph_player_root_publish(RecvxRoomRuntimeView *room,
    RecvxRoomActorState *actor, RecvxRoomEntityState *entity);
int recvx_room_actor_graph_player_position(const RecvxRoomRuntimeView *room, float position[3]);
/* Reached bhInitCamSet scalar borrow from the attached placement owner.
 * No active/model/expansion gate, no pointer survives the synchronous call. */
int recvx_room_actor_graph_player_ground_fields(RecvxRoomRuntimeView *room,
    const float *position[3], float *ground[3]);
/* Read the accepted source placement/common-tail gpx/gpy/gpz. No query,
 * model evaluation or root fallback; includes the legal ground-miss -1000.
 * Attached room/session identity is required; output survives rejection. */
int recvx_room_actor_graph_player_ground_position(const RecvxRoomRuntimeView *room,
    float position[3]);
int recvx_room_actor_graph_parent_position(const RecvxRoomRuntimeView *room,
    RecvxRoomActorSourceIdentity identity, float position[3]);
int recvx_room_actor_graph_parent_joint(const RecvxRoomRuntimeView *room,
    RecvxRoomActorSourceIdentity identity, unsigned node, float matrix[16]);

/* Call-local native presentation values from the authenticated source parent.
 * No model evaluation, resource ownership or pointer lifetime is transferred. */
typedef struct RecvxRoomActorParentPresentation {
    unsigned slot, id;
    float position[3], root_matrix[16];
} RecvxRoomActorParentPresentation;
int recvx_room_actor_graph_parent_presentation(const RecvxRoomRuntimeView *room,
    RecvxRoomActorSourceIdentity identity, RecvxRoomActorParentPresentation *view);

/* Exact source objP node position, not evaluated O_WORK/world translation. */
int recvx_room_actor_graph_parent_local_position(const RecvxRoomRuntimeView *room,
    RecvxRoomActorSourceIdentity identity, unsigned node, float position[3]);

/* Reached root angle (node UINT32_MAX) or actual source objP node angle. */
int recvx_room_actor_graph_parent_angle(const RecvxRoomRuntimeView *room,
    RecvxRoomActorSourceIdentity identity, unsigned node, unsigned axis, int32_t *angle);

/* Reached bhObjClpn mode1 read and reset-bit consumption on the same source
 * parent generation. Output retains the original flags2 for the reset gate. */
int recvx_room_actor_graph_hair_parent_flags2(const RecvxRoomRuntimeView *room,
    RecvxRoomActorSourceIdentity identity, uint32_t *flags2,
    char *error, size_t error_size);
/* Snapshot the current original mwalp table for a synchronous host service.
 * Caller storage is a derived view, never a writable gameplay owner. The room
 * generation is checked on every query; failure leaves records/count intact. */
int recvx_room_actor_graph_dynamic_walls(const RecvxRoomRuntimeView *room,
    RecvxRoomCollisionRecord *records, size_t capacity, size_t *count,
    char *error, size_t error_size);

/* Common50 writes the current owner's low type byte, then derives its view.
 * Player ownership follows the existing stair lifetime; kinds1/2/4 select
 * original enemy, object52 and effect work. Others stay with native owners. */
int recvx_room_actor_graph_event_type(RecvxRoomRuntimeView *room, unsigned kind,
    unsigned index, RecvxRoomActorState *player, RecvxEffectInstancePool *effects,
    const unsigned char *instruction, size_t size, char *error, size_t error_size);

/* bhEffModeSet for ACTOR/SOURCE_FIRE reservations writes the generation-
 * checked original O_WRK, then derives mode1 on the shared slot. No tick or
 * allocation occurs; hidden/inactive source work remains a valid target. */
/* FinishRoom table -> attached original effect owner, before InitEvent. */
int recvx_room_actor_graph_bind_table_effects(RecvxRoomRuntimeView *room,
    RecvxEffectInstancePool *effects,char *error,size_t error_size);
/* Borrow the original display status word for one Event instruction.
 * ACTOR/SOURCE_FIRE reservations keep source authority even when hidden or
 * inactive; the caller publishes only the derived status view after writing. */
int recvx_room_actor_graph_event_effect_status(RecvxRoomRuntimeView *room,
    RecvxEffectInstancePool *effects, unsigned record, uint32_t **status,
    char *error, size_t error_size);

/* One instruction only. Each axis is a distinct source scalar. */
int recvx_room_actor_graph_event_effect_scale(RecvxRoomRuntimeView *room,
    RecvxEffectInstancePool *effects,unsigned record,const float scale[3]);
int recvx_room_actor_graph_event_effect_offset(RecvxRoomRuntimeView *room,
    RecvxEffectInstancePool *effects,unsigned record,float *axis[3]);

/* Borrow only the original mode1 byte for one consumed Event instruction.
 * The complete source setter writes it, then publishes the derived pool byte. */
int recvx_room_actor_graph_event_effect_type_work(RecvxRoomRuntimeView *room,
    RecvxEffectInstancePool *effects,unsigned record,uint16_t **type);
int recvx_room_actor_graph_event_effect_mode_work(RecvxRoomRuntimeView *room,
    RecvxEffectInstancePool *effects, unsigned record, uint8_t **mode,
    char *error, size_t error_size);

/* Write through only fields changed by one event instruction. This preserves
 * source-only changes made by Common services during that same instruction. */
/* Common47 executes against original root/mlwP/O_WORK, then derives views.
 * No motion, child-link scan, or room-to-source model commit is performed. */
/* Preflight (publish=0) / accepted native transaction model fields (publish=1). */
int recvx_room_actor_graph_player_model_publish(RecvxRoomRuntimeView *room,
    const RecvxRoomObjectPose *pose, const RecvxRoomObjectWork *work, unsigned count,
    const RecvxRoomEntityState *entity, int publish, char *error, size_t error_size);
/* Refresh only native-owned flg; no scalar/model reimport or evaluation. */
/* Active source callback only; no nested enter or motion bridge rebuild. */
int recvx_room_actor_graph_player_stand_active(RecvxRoomRuntimeView *room,
    RecvxPlayerResource *resource, RecvxRoomActorState *actor,
    RecvxRoomEntityState *entity, struct RecvxPlayerActionWork *action,
    uint32_t *status, unsigned char *workspace, size_t workspace_size,
    char *error, size_t error_size);
/* Event-only, outside source entry. Bound player is authoritative; initial
 * unbound/native callers use the same live body until first source binding. */
int recvx_room_actor_graph_player_stand_event(RecvxRoomRuntimeView *room,
    RecvxPlayerResource *resource, RecvxRoomActorState *actor,
    RecvxRoomEntityState *entity, struct RecvxPlayerActionWork *action,
    const RecvxRoomMotionBank *saved_bank, int32_t hp, uint32_t *flags,
    uint32_t *status, unsigned char *workspace, size_t workspace_size,
    char *error, size_t error_size);
int recvx_room_actor_graph_player_motion_sample(RecvxRoomRuntimeView *room,
    RecvxRoomActorState *actor, RecvxRoomObjectPose *pose, unsigned count,
    char *error, size_t error_size);
/* Event borrows the current room's live EXP1 for the duration of the instruction. */
unsigned char *recvx_room_actor_graph_player_event_head(RecvxRoomRuntimeView *room,
    const unsigned char *expected);
int recvx_room_actor_graph_player_flags_publish(RecvxRoomRuntimeView *room, uint32_t flags);
int recvx_room_actor_graph_player_calc_model(RecvxRoomRuntimeView *room,
    RecvxRoomObjectPose *pose, unsigned count, RecvxRoomEntityState *entity,
    char *error, size_t error_size);
/* Reached Game draw prefix. Present consumes the completed model state. */
int recvx_room_actor_graph_draw_model(RecvxRoomRuntimeView *room,unsigned slot,
    unsigned state_flags,int enemy_object,char *error,size_t error_size);
int recvx_room_actor_graph_calc_model(RecvxRoomRuntimeView *room, unsigned slot,
    char *error, size_t error_size);
/* Publish the bounded event model adapter's writes into the source-owned tree. */
int recvx_room_actor_graph_event_model(RecvxRoomRuntimeView *room, unsigned slot,
    char *error, size_t error_size);
struct RecvxEventTask;
/* Common48/49 read original root or mdl[0] locals into task points. */
int recvx_room_actor_graph_node_read(RecvxRoomRuntimeView *room, unsigned slot,
    struct RecvxEventTask *task, const unsigned char *instruction, size_t size,
    char *error, size_t error_size);
/* Event0x3b borrows actual mlwP flags; complete source writes, then publishes. */
int recvx_room_actor_graph_node_flags_field(RecvxRoomRuntimeView *room,
    RecvxRoomActorSourceIdentity identity, unsigned node, uint32_t **value,
    char *error, size_t error_size);
int recvx_room_actor_graph_node_flags_publish(RecvxRoomRuntimeView *room,
    RecvxRoomActorSourceIdentity identity, unsigned node, const uint32_t *value,
    char *error, size_t error_size);
/* Common42 borrows mdl[0].owP only and changes its node motion-mask bit. */
int recvx_room_actor_graph_player_work_flags_field(RecvxRoomRuntimeView *room,
    unsigned node, uint32_t **flags, uint32_t **projection);
void recvx_room_actor_graph_player_weapon_publish(RecvxRoomRuntimeView *room, uint8_t weapon);
int recvx_room_actor_graph_player_work_mask(RecvxRoomRuntimeView *room,
    const unsigned char *instruction, size_t size, size_t *consumed,
    char *error, size_t error_size);
int recvx_room_actor_graph_work_mask(RecvxRoomRuntimeView *room, unsigned slot,
    const unsigned char *instruction, size_t size, size_t *consumed,
    char *error, size_t error_size);
/* Original node-only Common8/9/17/18/19/22 use mdl[0]; Common36 uses mlwP.
 * Writes source locals and derives the matching pose, retaining matrices.
 * consumed includes opcode and preserves the accepted cursor on refusal. */
/* Player uses the same original node leaf; source owns writes, pose is derived. */
int recvx_room_actor_graph_player_node_access(RecvxRoomRuntimeView *room,
    struct RecvxEventTask *task, RecvxRoomObjectPose *pose, unsigned pose_count,
    const unsigned char *instruction, size_t size, size_t *consumed,
    char *error, size_t error_size);
int recvx_room_actor_graph_player_node_write(RecvxRoomRuntimeView *room,
    const struct RecvxEventTask *task, RecvxRoomObjectPose *pose, unsigned pose_count,
    const unsigned char *instruction, size_t size, size_t *consumed,
    char *error, size_t error_size);
/* Complete bhObjDposCk: returns source predicate 0/1, malformed -1,
 * required -2. Six-byte cursor/source writes survive a reached refusal. */
int recvx_room_actor_graph_obj_dpos(RecvxRoomRuntimeView *room,
    const unsigned char **cursor, size_t size,
    int (*session_angle)(void *, unsigned, int32_t **), void *context,
    char *error, size_t error_size);
int recvx_room_actor_graph_node_write(RecvxRoomRuntimeView *room, unsigned slot,
    const struct RecvxEventTask *task, const unsigned char *instruction, size_t size,
    size_t *consumed, char *error, size_t error_size);
/* Common38 addresses mlwP->objP even for node0; writes local position only.
 * Source nodes own the write; pose views are derived without CalcModel. */
int recvx_room_actor_graph_common38(RecvxRoomRuntimeView *room, unsigned slot,
    const unsigned char *instruction, size_t size, size_t *consumed,
    char *error, size_t error_size);
/* Common15 writes world/previous/root angles; Common16 writes node1 only.
 * Both borrow mlwP and retain matrices until the source evaluation caller. */
/* Enemy Common15 retains root-X/backup before reached geometry admission. */
int recvx_room_actor_graph_enemy_angles(RecvxRoomRuntimeView *room, unsigned slot,
    const unsigned char signs[3], const unsigned char *instruction, size_t size,
    size_t *consumed, char *error, size_t error_size);
/* Reached form reports the opcode/selector and any accepted operand prefix. */
int recvx_room_actor_graph_common_angles_reached(RecvxRoomRuntimeView *room, unsigned kind,
    unsigned index, RecvxRoomActorState *player, RecvxRoomEntityState *player_entity,
    RecvxRoomObjectPose *player_pose, unsigned player_count, const unsigned char signs[3],
    const unsigned char *instruction, size_t *consumed, char *error, size_t error_size);
int recvx_room_actor_graph_common_angles(RecvxRoomRuntimeView *room, unsigned kind,
    unsigned index, RecvxRoomActorState *player, RecvxRoomEntityState *player_entity,
    RecvxRoomObjectPose *player_pose, unsigned player_count, const unsigned char signs[3],
    const unsigned char *instruction, char *error, size_t error_size);
/* Complete original opcode0x51 writes same source enemy link; model checks
 * remain at actual consumption. Caller supplies a complete12-byte instruction. */
/* Complete original0x6f; source player link survives until detach/room retirement. */
int recvx_room_actor_graph_event_object_player_link(RecvxRoomRuntimeView *room,
    const unsigned char **cursor, RecvxRoomEntityState *view, uint32_t flags,
    char *error, size_t error_size);
int recvx_room_actor_graph_event_object_enemy_link(RecvxRoomRuntimeView *room,
    const unsigned char **cursor, char *error, size_t error_size);
/* Complete original opcode0x54 links two current source enemy allocations.
 * Caller supplies a complete12-byte instruction; detach retains parent identity. */
int recvx_room_actor_graph_event_enemy_enemy_link(RecvxRoomRuntimeView *room,
    const unsigned char **cursor, char *error, size_t error_size);
int recvx_room_actor_graph_event_changes(RecvxRoomRuntimeView *room,
    const RecvxRoomActorState *actors_before,
    const RecvxRoomEntityState *entities_before, unsigned count,
    char *error, size_t error_size);

/* Source bhSearchNearEnemyB over the attached actor graph.  The origin is
 * the player's EXP1+12 probe, while the owner supplies authored watr capsules
 * and room/dynamic wall records. Returns 0/1 for a completed query,
 * -1 for invalid ownership/data, or -2 for a missing source dependency. */
int recvx_room_actor_graph_search_near_enemy(const RecvxRoomRuntimeView *room,
    const RecvxActorGraphRoomOwner *owner, const float origin[3], int32_t angle_y,
    int32_t angle_range, float length);



/* Full original non-N sound occlusion over the current attached static and
 * SYS dynamic ATR owners. Result status is separate from0/-28 attenuation. */
int recvx_room_actor_graph_sound_collision(const RecvxRoomRuntimeView *room,
    RecvxActorGraphRoomOwner *owner,const float camera[3],const float position[3],int *attenuation);

/* Enter original post-model knife contact with live room and player owners. */
int recvx_room_actor_graph_knife_contact(RecvxRoomRuntimeView *room,RecvxRoomActorState *actor,
    const float tip[3],const float grip[3],int angle_x,int angle_y,int swing_sound,
    uint32_t system_flags,const struct RecvxPlayerBasicFrameInput *services,
    char *error,size_t error_size);
/* Read-only combat diagnostics; never exposes generated source pointers. */
int recvx_room_actor_graph_enemy_hp(const RecvxRoomRuntimeView *room,
    unsigned slot, int32_t *hp);

/* Event record -> original wrk_no -> generation-checked BH_PWORK. */
int recvx_room_actor_graph_motion_position_event(RecvxRoomRuntimeView *,RecvxRoomActorState *,RecvxRoomEntityState *,RecvxRoomObjectPose *,unsigned,const unsigned char [4],char *,size_t);
int recvx_room_actor_graph_worm_sand_event(RecvxRoomRuntimeView *room,
    const unsigned char *operand,size_t size,char *error,size_t error_size);
int recvx_room_actor_graph_enemy_hp_event(RecvxRoomRuntimeView *room,
    const unsigned char *instruction, size_t size, char *error, size_t error_size);

/* Per-frame source scheduler boundary.  Monitor supplies the source system
 * scalars that are normally global in the PS2 build; the graph remains the
 * sole scheduler and room publication happens only after source success. */
typedef struct RecvxActorGraphFrameInput {
    int (*weapon_sound)(void *,unsigned,unsigned,const float[3]);
    int (*weapon_effect)(void *,const struct RecvxEffectSpawn *,const float[3],int);
    void *weapon_context;
    RecvxEquipmentAction equipment_action;
    RecvxEquipmentWeapon equipment_weapon;
    RecvxWeaponActionEffect equipment_action_effect;
    void *equipment_action_context;
    uint8_t equipment_player_mode0, equipment_player_mode1;
    unsigned equipment_player_id;
    /* 1-based story row for authored three-character grab tables only.
     * Zero means no fallback was supplied (including standalone callers). */
    unsigned story_reaction_row;
    uint32_t special_flags;
    uint32_t *special_flags_owner; /* Live SYS for source UFO/effect writes. */
    uint32_t game_mode;
    uint32_t hard_story;
    uint32_t game_flags;
    uint32_t *game_flags_owner; /* Live SYS for source UFO/effect writes. */
    uint32_t game_frame;
    unsigned char *(*object_water_allocate)(int bytes,int alignment);
    uint32_t state_flags;
    uint32_t *state_flags_owner; /* Required for source actor/Effect frame SYS bit4 publication. */
    /* Normal death borrows actual SYS fields only for its source call. */
    unsigned player_control_active; /* Existing inventory/modal player slot admission. */
    uint8_t modern_controls; /* Selected modern shoulder control profile. */
    uint8_t run_push; /* Local forward pass borrowed by this type 7 call only. */
    uint32_t *player_death_task_flags, *player_death_point_flags;
    uint8_t *player_death_gameover_modes;
    float *player_death_fade_alpha, *player_death_fade_red;
    float *player_death_fade_green, *player_death_fade_blue;
    uint32_t pad_on;
    uint32_t pad_press; /* Current source Pad edges, including enemy struggle. */
    uint32_t pad_old; /* Source previous held mask, used by scripted backwalk entry. */
    uint32_t room_flags;
    uint32_t *room_flags_owner, *callback_flags_owner; /* Live SYS for ID7 authored writes. */
    uint32_t stage;
    uint32_t room_number, room_case;
    uint32_t last_loop;
    uint32_t *random_state;
    const uint32_t *thunder_owner;
    unsigned int *event_flags; /* Live SYS span, read at original flag operands. */
    size_t event_flag_count;
    int (*system_sound)(void *context, int parameter, int number);
    void *system_sound_context;
    struct CAM_WORK *monitor_camera_owner;
    int (*monitor_cut)(void *context,unsigned cut);
    unsigned short *ufo_fixed_camera_owner;
    int *ufo_background_count_owner;
    unsigned *ufo_fade_color_owner;
    int (*ufo_fade)(void *context, unsigned color, float frames);
    int (*ufo_stand)(void *context);
    int (*ufo_stop_sound)(void *context);
    void *ufo_context;
    float camera_direction[3];
    const RecvxWindState *wind; /* Same live SYS wind consumed by weather/sparks. */
    float *worm_camera_offset;
    int (*enemy_sound_basic)(void *,unsigned,const float *,int,int,int);
    RecvxEffectInstancePool *effects;
    struct RecvxGunSparkPool *sparks; /* Shared retained impact workspace; call-scoped borrow. */
    /* Scalar/model views publish after projection preflight. EXP0/head/EXP3
     * borrow native session work and retain source writes on later refusal;
     * these are never disk records or pointer-bearing PS2 layout overlays. */
    RecvxRoomActorState *player_actor;
    RecvxRoomEntityState *player_entity;
    RecvxRoomObjectPose *player_pose;
    RecvxRoomObjectWork *player_work;
    uint32_t player_node_count;
    const struct RecvxPlayerWeaponState *material_weapons; /* Enemy scan only. */
    const struct RecvxPlayerResource *player_resource; /* Call-scoped laser hit model3. */
    int32_t *player_hp;
    uint32_t *player_status_flags;
    uint32_t *player_attack_flags;
    int32_t *player_push_count;
    struct RecvxPlayerActionWork *player_action;
    struct RecvxPlayerCollisionProbe *player_collision;
    struct RecvxPlayerFloorState *player_floor; /* Existing Monitor derived view. */
    uint32_t *player_floor_index_owner; /* Live Event projection of SYS.flr_idx. */
    unsigned char *player_expansion_workspace, *player_head_workspace;
    size_t player_workspace_size;
    unsigned char *player_etc_workspace; /* Opaque SYS.pletcp; hair layout not adopted. */
    size_t player_etc_workspace_size;
    float player_radius, player_height;
    RecvxActorEnemySoundCheck enemy_sound_check;
    int (*stop_scanner)(void *context, unsigned enemy_number);
    RecvxActorEnemySoundRequest enemy_sound_request;
    void *enemy_sound_context;
    RecvxActorPlayerVoiceRequest player_voice_request;
    void *player_voice_context;
    RecvxActorExplosionSoundLight explosion_sound_light;
    void *explosion_sound_light_context;
    RecvxActorExplosionVisual explosion_visual;
    void *explosion_visual_context;
    RecvxActorVibrationRequest vibration_request;
    void *vibration_context;
    int (*player_footstep)(void *context, unsigned type, unsigned floor);
    void *player_footstep_context;
    int (*player_action_sound)(void *,unsigned,unsigned);
    void *player_action_sound_context;
} RecvxActorGraphFrameInput;

/* Player_controll 128 resets the adopted scalar owner before handing control
 * back to an interaction or scripted stair. Pose/EXP/ATR data stay untouched. */
int recvx_room_actor_graph_player_event_reset(RecvxRoomRuntimeView *room,
    const RecvxActorGraphFrameInput *input, const RecvxRoomMotionBank *bank,
    uint32_t *flags, char *error, size_t error_size);

/* begin=0 tick; 1 interaction; 2 event entry. During traversal original
 * BH_PWORK/EXP_WORK own state; host fields are derived publications only. */
int recvx_room_actor_graph_player_stair(RecvxRoomRuntimeView *room,
    const RecvxActorGraphFrameInput *input, int begin, unsigned index, unsigned down,
    struct RecvxPlayerFloorState *floor, char *error, size_t error_size);

/* Selected mode3: original negative-HP entry, death and single shared tail.
 * Accepted scalar/model/SYS prefixes survive refusal; never dispatch twice. */
int recvx_room_actor_graph_player_death(RecvxRoomRuntimeView *room,
    const RecvxActorGraphFrameInput *input, char *error, size_t error_size);
/* Enemy-owned mode4..6 uses the same original motion/collision/floor tail. */
int recvx_room_actor_graph_player_non_action(RecvxRoomRuntimeView *room,
    const RecvxActorGraphFrameInput *input, char *error, size_t error_size);

/* Original effect controllers at the existing Effect task boundary. A due
 * effect16 requires current player/system inputs; other effects do not import
 * the player again. Failed partial source damage cannot be retried in-room. */
int recvx_room_actor_graph_fire_tick(RecvxRoomRuntimeView *room,
    RecvxActorGraphRoomOwner *owner, RecvxEffectInstancePool *effects,
    uint32_t special_flags, uint32_t *effect_flags, uint32_t point_flags,
    const float camera_direction[3], uint32_t *random_state,
    const RecvxActorGraphFrameInput *damage_input,
    char *error, size_t error_size);

/* After a successful enemy hide with the same validated record. */
void recvx_room_actor_graph_enemy_hidden(RecvxRoomRuntimeView *room,unsigned record);

/* bhInitModelSet reached-field borrow: field0 stflg, field1 enemy flg.
 * Returns0, malformed -1, required -2; caller publishes accepted view/witness
 * after the complete source call, including failure. Player value NULL means
 * its ordinary existing status owner; no pointer survives the Event call. */
int recvx_room_actor_graph_event_model_field(RecvxRoomRuntimeView *room,
    unsigned kind, unsigned index, unsigned field, uint32_t **value,
    uint32_t **view, uint32_t **witness, char *error, size_t error_size);

/* bhKageSwSet borrows adopted player/enemy/wire stflg and publishes its view.
 * Other objects/items retain their existing room-owned scalar storage. */
int recvx_room_actor_graph_event_shadow_switch(RecvxRoomRuntimeView *room,
    const unsigned char *instruction, uint32_t *player_status,
    char *error, size_t error_size);

/* bhEneRenderSet writes the current generation's original enemy work. */
int recvx_room_actor_graph_event_render_set(RecvxRoomRuntimeView *room,
    const unsigned char *instruction, char *error, size_t error_size);

/* bhCyodanSet reuses the room's original particle302 work pool and lifetime. */
int recvx_room_actor_graph_event_particle(RecvxRoomRuntimeView *room, unsigned weapon,
    const float position[3], const float direction[3], uint32_t color,
    char *error, size_t error_size);

/* bhCyodanSetEx: two authored colors, same source particle302 owner. */
/* Complete bhEffBloodSet; cursor is returned even after a source refusal. */
int recvx_room_actor_graph_event_blood_set(RecvxRoomRuntimeView *room,
    const unsigned char **cursor, size_t available, char *error, size_t error_size);
int recvx_room_actor_graph_event_blood_pool(RecvxRoomRuntimeView *room, const unsigned char **cursor, char *error, size_t error_size);
int recvx_room_actor_graph_event_particle_ex(RecvxRoomRuntimeView *room, unsigned weapon,
    const float position[3], const float direction[3], uint32_t source_color, uint32_t destination_color,
    char *error, size_t error_size);

/* Source blood5/particle302 queues. Texture slots are relative to their
 * system texture group (5 and 4 respectively); monitor resolves the registry.
 * Returns the required command count even when capacity is smaller;
 * UINT_MAX rejects invalid source work. Cemetery debris uses the later
 * custom phase, after ordinary transparent and 2D effects. */
typedef enum RecvxActorEffectDrawPass {
    RECVX_ACTOR_EFFECT_DRAW_ORDINARY,
    RECVX_ACTOR_EFFECT_DRAW_CUSTOM,
    RECVX_ACTOR_EFFECT_DRAW_ALBINOID_LIGHT
} RecvxActorEffectDrawPass;
/* Borrow the same validated E11 cone as the ordinary effect pass.
 * Cursor starts at zero. Lifetime ends at the next actor update. */
const RecvxEffect3DDraw *recvx_room_spotter_fan(const RecvxActorGraphRoomOwner *owner,
    uint64_t generation, unsigned *cursor);
unsigned recvx_room_actor_graph_blood_draws(const RecvxActorGraphRoomOwner *owner,
    RecvxEffect3DDraw *draws, unsigned capacity, RecvxActorEffectDrawPass pass, uint32_t part_flags);

unsigned recvx_room_actor_graph_grenade_overlays(const RecvxActorGraphRoomOwner *owner,
    uint64_t generation,uint32_t game_flags,uint32_t *colors,unsigned capacity);

/* Optional Game receipt, valid only on success. InitEvent has no camera tail. */
int recvx_room_actor_graph_frame(RecvxRoomRuntimeView *room,
    RecvxActorGraphRoomOwner *owner, const RecvxActorGraphFrameInput *input,
    int *player_script_executed, char *error, size_t error_size);


/* Execute Common24/34 controls0..3 and Common25 control1 for a source actor.
 * Original child operands require the initialized child owner at their read.
 * Current Event task motion fields supply Common25 control1 reads; returned
 * parent/child projections never initialize or replace source owners.
 * Common24/34 select the room bank; Common25 selects the enemy bank.
 * Common34 failures retain prior source writes; projections never write back. */
int recvx_room_actor_graph_common(RecvxRoomRuntimeView *room,
    RecvxActorGraphRoomOwner *owner, RecvxRoomActorSourceIdentity identity,
    const unsigned char *instruction, size_t instruction_size,
    uint32_t task_motion_mode, int32_t task_interpolation_rate,
    RecvxRoomActorState *parent_state, RecvxRoomActorState *child_state,
    size_t *consumed, char *error, size_t error_size);

/* SubCtr143's ID1 branch restores the live primary child's mode0 and enemy
 * bank. Preflight parent/child generations and native bank before any write. */
/* Complete InitMotionPause/Ex. Consumes cursor before allocation lookup;
 * Ex changes parent bank only. Missing child keeps parent writes and locks
 * this room owner until retirement. No motion/model service is implied. */
int recvx_room_actor_graph_motion_init(RecvxRoomRuntimeView *room,
    const unsigned char **cursor, size_t size, char *error, size_t error_size);
int recvx_room_actor_graph_spotter_light(RecvxRoomRuntimeView *room,
    unsigned slot,unsigned selector,char *error,size_t error_size);
int recvx_room_actor_graph_motion_pause(RecvxRoomRuntimeView *room,
    unsigned slot,unsigned selector,char *error,size_t error_size);
/* Call-local SubCtr143/147 field borrows. Source work stays authoritative;
 * no pointer survives the instruction and task ABI is never cast. */
typedef struct RecvxRoomSubControlFields {
    uint16_t *id, *type;
    uint8_t *mode[4];
    int32_t *counter2, *interpolation_rate;
    uint32_t *flags, *status_flags, *motion_mode, *model_flags;
} RecvxRoomSubControlFields;
int recvx_room_actor_graph_player_reset_object(RecvxRoomRuntimeView *room,
    unsigned index, const RecvxRoomMotionBank *bank, char *error, size_t error_size);
int recvx_room_actor_graph_subcontrol_object(RecvxRoomRuntimeView *room,
    unsigned index, char *error, size_t error_size);
int recvx_room_actor_graph_subcontrol_parent(RecvxRoomRuntimeView *room,
    unsigned slot, int restore_bank, RecvxRoomSubControlFields *fields,
    char *error, size_t error_size);
int recvx_room_actor_graph_subcontrol_child_mode(RecvxRoomRuntimeView *room,
    unsigned slot, uint8_t **mode, char *error, size_t error_size);
int recvx_room_actor_graph_subcontrol_child_bank(RecvxRoomRuntimeView *room,
    unsigned slot, char *error, size_t error_size);
void recvx_room_actor_graph_subcontrol_publish(RecvxRoomRuntimeView *room,
    unsigned slot, int restore_bank);

/* Event result domain: zero accepted, -1 malformed, -2 missing owner. */
int recvx_room_actor_graph_event_object_aspect_speed(RecvxRoomRuntimeView *room,
    unsigned index, unsigned value);

/* Call-local ordinary object4+ position borrow; acknowledges prior Event
 * scalar writes before reading source O_WRK. No model/matrix evaluation.
 * Publish only the axis actually written, including a rejected prefix. */
int recvx_room_actor_graph_event_object_position(RecvxRoomRuntimeView *room,
    unsigned index, float **position);
int recvx_room_actor_graph_event_object_position_publish(RecvxRoomRuntimeView *room,
    unsigned index, unsigned axis);

/* Common40 writes Q16 frame only, parent before the reached ID1 child. */
/* Original scalar Common14/21/132/140/141; no control tick or model service. */
int recvx_room_actor_graph_common_control(RecvxRoomRuntimeView *room,
    unsigned kind, unsigned index, RecvxRoomActorState *player,
    const struct RecvxEventTask *task, const unsigned char *instruction, size_t size,
    char *error, size_t error_size);
int recvx_room_actor_graph_player_common53(RecvxRoomRuntimeView *room,
    RecvxRoomActorState *player, const unsigned char *instruction, size_t size,
    char *error, size_t error_size);
int recvx_room_actor_graph_player_common40(RecvxRoomRuntimeView *room,
    RecvxRoomActorState *player, const unsigned char *instruction, size_t size,
    size_t *consumed, char *error, size_t error_size);
int recvx_room_actor_graph_common40(RecvxRoomRuntimeView *room, unsigned slot,
    const unsigned char *instruction, size_t size, size_t *consumed,
    char *error, size_t error_size);

/* Common53 changes the original parent's and ID1 primary child's mtn_md.
 * It neither evaluates motion/models nor initializes a missing child. */
int recvx_room_actor_graph_common53(RecvxRoomRuntimeView *room, unsigned slot,
    const unsigned char *instruction, size_t size, char *error, size_t error_size);

/* Common30/31 commit the selected root/node scalar to the authoritative
 * source actor and its room projection. Model matrices stay with CalcModel. */
int recvx_room_actor_graph_player_interpolate_angle_axis(RecvxRoomRuntimeView *room,
    RecvxRoomEntityState *entity, RecvxRoomObjectPose *pose, unsigned count,
    unsigned node, unsigned axis, float value, char *error, size_t error_size);
int recvx_room_actor_graph_player_interpolate(RecvxRoomRuntimeView *room,
    RecvxRoomEntityState *entity, RecvxRoomObjectPose *pose, unsigned count,
    unsigned node, const float value[3], int angle, char *error, size_t error_size);
int recvx_room_actor_graph_interpolate(RecvxRoomRuntimeView *room,
    unsigned slot, unsigned node, const float value[3], int angle,
    char *error, size_t error_size);

/* Common28 converts/writes x, then y, then z after the position prefix. */
int recvx_room_actor_graph_interpolate_angle_axis(RecvxRoomRuntimeView *room,
    unsigned slot, unsigned node, unsigned axis, float value,
    char *error, size_t error_size);

#ifdef __cplusplus
}
#endif

#endif
