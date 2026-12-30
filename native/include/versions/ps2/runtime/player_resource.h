#pragma once
#include "versions/ps2/runtime/room_resource.h"
#include "versions/ps2/runtime/model_textures.h"
#include "versions/ps2/runtime/player_collision.h"
#include "versions/ps2/runtime/player_control.h"
#include "versions/ps2/runtime/message_runtime.h"
#include "versions/ps2/runtime/weapon_fire.h"

#ifdef __cplusplus
extern "C" {
#endif

#define RECVX_PLAYER_MODELS 16u
#define RECVX_PLAYER_BODY_JOINTS 22u
#define RECVX_PLAYER_APPEARANCE_JOINTS 27u

/* bhControlPlayer lighter correction. Anchors come from the prior published
 * tree; pose is the current sampled frame. Failure preserves pose/work. */
int recvx_player_lighter_pose(unsigned player_id, const float body_anchor[16],
    const float arm_base[16], const float root[16], RecvxRoomObjectPose *pose,
    RecvxRoomObjectWork *work, uint32_t count, float target[3],
    char *error, size_t error_size);

typedef struct RecvxPlayerModel
{
    RecvxMldBlockView model;
    /* Installed body and model4 material/evalflags; immutable disk model stays pinned. */
    unsigned char *material_data;
    RecvxRoomNodeFlags node_flags;
    RecvxRoomObjectPose *pose;
    RecvxRoomObjectWork *work;
    RecvxRoomSkinView *skin;
    RecvxRoomSkinVertex *bind_vertices;
    uint32_t offset, size, skin_offset, skin_size;
    RecvxModelTexture *textures;
    uint32_t texture_offset, texture_bytes, texture_count;
} RecvxPlayerModel;

/* bhReadPlayerData CPU preparation only. Disk bytes remain immutable;
 * GPU textures, player installation and per-frame animation remain separate.
 * PS2 ML_WORK/MN_WORK pointers are never overlaid on the source bytes. */
typedef struct RecvxPlayerTextureList {
    uint32_t first, count; /* Identity only; never a PS2 NJS_TEXLIST overlay. */
} RecvxPlayerTextureList;
typedef struct RecvxPlayerResource
{
    unsigned char *data;
    size_t size;
    RecvxPlayerModel models[RECVX_PLAYER_MODELS];
    uint32_t model_count, skin_count, zero_count, node_count, vertex_count;
    uint32_t model_bytes, motion_offset, motion_bytes;
    uint32_t auxiliary_offset, auxiliary_bytes, texture_offset;
    uint32_t texture_count;
    size_t rgba_bytes;
    RecvxRoomMotionBank motion;
    unsigned char *egg_model_data; /* Original Claire archive bytes for slots 6/7. */
    unsigned char *appearance_data;
    /* One optional RDX. Only an overlay participates in gameplay. A SYSTEM
     * override can borrow the same slot exclusively for its cinematic double. */
    RecvxPlayerModel appearance;
    unsigned char *cinematic_data; /* Mutually exclusive with appearance_data. */
    RecvxRoomFaceHierarchy *cinematic_face; /* Detached rest tree, borrows RDX bytes. */
    uint8_t cinematic_story; /* Installed story profile + 1, zero keeps authored actors. */
    float appearance_bone_offsets[RECVX_PLAYER_APPEARANCE_JOINTS][3];
    int8_t appearance_source_nodes[RECVX_PLAYER_APPEARANCE_JOINTS];
    int8_t appearance_target_nodes[RECVX_PLAYER_BODY_JOINTS];
    uint8_t appearance_parents[RECVX_PLAYER_APPEARANCE_JOINTS];
    uint8_t appearance_skinned_hands; /* Bits 0/1: right/left hand in the body mesh. */
    uint8_t appearance_support_hand; /* Installed long-gun pose projection. */
    float head_position[3];
    /* Stable resource identities. Staged pose copies retain this canonical owner. */
    const struct RecvxPlayerResource *texture_owner;
    RecvxPlayerTextureList texture_lists[RECVX_PLAYER_MODELS];
    /* Last published legs include a walk overlay, not a source foot anchor. */
    uint8_t shoulder_walk_pose;
} RecvxPlayerResource;
const void *recvx_player_texture_list(const RecvxPlayerResource *resource,unsigned model);
int recvx_player_texture_view(const RecvxPlayerResource *resource,const void *list,
    unsigned *first,unsigned *count);

/* Requires an empty output slot. Failure preserves that slot. */
int recvx_player_resource_create(const unsigned char *data, size_t size,
    RecvxPlayerResource **output, char *error, size_t error_size);
void recvx_player_resource_destroy(RecvxPlayerResource *resource);
/* Move egg models and backing bytes, filling missing campaign tracks on male bodies. */
int recvx_player_resource_install_claire_eggs(RecvxPlayerResource *alternate,
    RecvxPlayerResource *original, unsigned profile);
/* Adopt this expanded RDX on success. The player resource owns the model,
 * texture pixels and backing bytes until its normal GPU-first retirement. */
int recvx_player_resource_install_appearance(RecvxPlayerResource *resource,
    unsigned char *data, size_t size, unsigned record, unsigned id, unsigned joints,
    char *error, size_t error_size);
/* Retire only the optional appearance model and its owned backing bytes. */
void recvx_player_resource_clear_appearance(RecvxPlayerResource *resource);
/* Derive a display pose from the already-sampled player work. */
int recvx_player_appearance_pose(const RecvxPlayerResource *resource,
    RecvxRoomObjectPose pose[RECVX_PLAYER_APPEARANCE_JOINTS],
    RecvxRoomObjectWork work[RECVX_PLAYER_APPEARANCE_JOINTS]);
/* Project a source joint through the current appearance onto caller storage.
 * The original sampled matrices may come from either source or render work.
 * Roots and unmapped joints retain the original matrix. */
int recvx_player_appearance_joint(const RecvxPlayerResource *resource,
    const RecvxRoomObjectWork *source_work, unsigned count, unsigned node, float matrix[16]);
/* Call-local borrow of one original auxiliary track; never cache across
 * player resource replacement/session retirement. No float* disk overlay. */
typedef struct RecvxPlayerTransZView {
    const unsigned char *data;
    size_t size;
} RecvxPlayerTransZView;
int recvx_player_trans_z_track(const RecvxPlayerResource *resource, unsigned track,
    RecvxPlayerTransZView *output, char *error, size_t error_size);
int recvx_player_trans_z_sample(RecvxPlayerTransZView track, unsigned frame,
    float *output, char *error, size_t error_size);
/* bhGetTransZ size-prefixed auxiliary stream, sampled as explicit LE float32.
 * Track/frame bounds and finite values are required; failure preserves output. */
int recvx_player_trans_z(const RecvxPlayerResource *resource, unsigned track,
    unsigned frame, float *output, char *error, size_t error_size);
/* Atomic body-model mode-0 pose/tree update. Skin and attachment processing
 * remain separate; this does not complete bhCalcModel or advance a clock. */
int recvx_player_body_pose(RecvxPlayerResource *resource,
    const RecvxRoomMotionWork *motion, uint32_t frame, const float base[16],
    char *error, size_t error_size);
int recvx_player_body_motion(RecvxPlayerResource *resource,
    RecvxRoomActorState *actor, const float base[16],
    char *error, size_t error_size);
/* Atomic motion clock/pose/tree publication; collision remains caller-owned. */
int recvx_player_body_step(RecvxPlayerResource *resource,
    RecvxRoomActorState *actor, int32_t add, const float base[16],
    char *error, size_t error_size);
/* Controller tail: sample once, apply source leg-anchor flags to the root,
 * then publish a matching tree. Collision remains owned by the caller. */
int recvx_player_body_control_step(RecvxPlayerResource *resource,
    RecvxRoomActorState *actor, RecvxRoomEntityState *entity, uint32_t flags,
    RecvxRoomRuntimeView *head_room,char *error, size_t error_size);
int recvx_player_body_skin(const RecvxPlayerResource *resource,
    const float entity_position[3], RecvxRoomSkinVertex *output, size_t capacity,
    char *error, size_t error_size);
int recvx_player_ponytail_base(const RecvxPlayerResource *resource,
    float output[16], char *error, size_t error_size);
/* Standalone API keeps its typed layout and atomic publication. */
typedef struct RecvxPlayerHairMotion {
    float position[3], previous_position[3], velocity[3];
    int16_t angles[3], previous_angles[3];
} RecvxPlayerHairMotion;
/* Production HAIR_WORK view of host-allocated EXP3; source offsets. */
typedef struct RecvxPlayerHairWork {
    float position[3], previous_position[3];
    int16_t angles[3], previous_angles[3];
    float velocity[3];
} RecvxPlayerHairWork;
int recvx_player_hair_motion(const RecvxPlayerResource *resource,
    const int32_t player_angles[3], const float anchor[16],
    RecvxPlayerHairMotion *state, char *error, size_t error_size);
/* Original 0x4000-byte EXP0 domains, including source-reset padding. */
typedef struct RecvxPlayerHairScratch {
    float history[128][3];
    unsigned char history_padding[4096u - 128u * 3u * sizeof(float)];
    float targets[4][3];
    unsigned char target_padding[4096u - 4u * 3u * sizeof(float)];
    float segments[4][3];
    unsigned char tail[8192u - 4u * 3u * sizeof(float)];
} RecvxPlayerHairScratch;
/* O_WRK fields; pv stays here, outside EXP. */
typedef struct RecvxPlayerHairChainControl {
    float filtered[3], speed, control_position[4][3];
    int16_t angles[4][2];
    uint8_t cursor;
} RecvxPlayerHairChainControl;
/* Standalone facade keeps its independent typed fields. */
typedef struct RecvxPlayerHairChain {
    float history[128][3], filtered[3], segments[4][3], speed;
    float targets[4][3], control_position[4][3];
    int16_t angles[4][2];
    uint8_t cursor;
} RecvxPlayerHairChain;
typedef struct RecvxPlayerHairObject {
    /* Reached original EXP0/EXP3 borrows; no embedded physics/scratch copy. */
    RecvxPlayerHairScratch *exp0;
    RecvxPlayerHairWork *exp3;
    uint64_t exp_room_generation; /* Zero is persistent SYS.pletcp storage. */
    /* O_WRK animation fields, distinct from HAIR_WORK physics above. */
    RecvxRoomActorState animation;
    RecvxPlayerHairChainControl chain;
    /* Source O_WRK.gpx/gpy/gpz, distinct from root and HAIR_WORK. */
    float global_position[3];
    uint32_t flags, status_flags, model_flags;
    /* Alpha operands alias chain.control_position (source O_WRK.pv). */
    uint8_t installed;
    float position[3], previous_position[3];
    int32_t angles[3], previous_angles[3];
    int8_t floor;
    uint16_t type, id;
    uint8_t model_index;
    int8_t draw_type;
    uint8_t hide[4];
    uint32_t link_node;
    float link_offset[3];
    uint8_t mode;
    /* Ordered bhCalcModel root; model4 pose/work is the actual node owner.
     * Model readiness is per installed hair object and is revoked on failure. */
    float matrix[16];
    uint8_t model_ready;
    /* Host-only projection, never read/written as a PS2 disk O_WRK.
     * Source op->lkwkp. Borrowed only within the current room lifetime;
     * NULL selects plp. Player rebind and room teardown retire this link. */
    const RecvxRoomRuntimeView *enemy_room;
    uint32_t enemy_slot;
    /* Captured by the link setter; never rebound from a reused pool slot. */
    RecvxRoomActorSourceIdentity enemy_identity;
    uint8_t enemy_identity_valid;
} RecvxPlayerHairObject;
typedef struct RecvxPlayerHairParent {
    const RecvxRoomObjectPose *pose;
    const RecvxRoomObjectWork *work;
    uint32_t count;
    const RecvxRoomEntityState *entity; /* NULL for the installed player. */
    const RecvxRoomActorState *actor;
    const RecvxRoomSkinView *skin; /* Same parent as work, borrowed for this draw. */
    const RecvxRoomSkinVertex *bind_vertices;
} RecvxPlayerHairParent;
/* Source object2 installation for Claire's ponytail and Wesker's glasses. */
int recvx_player_hair_install(const RecvxPlayerResource *resource,
    unsigned player_id, RecvxPlayerHairObject *object);
/* bhResetPlayer reuses the session object2 owner. A later model refusal
 * retains the original initialized prefix. */
int recvx_player_hair_reset_install(const RecvxPlayerResource *resource,
    unsigned player_id, RecvxPlayerHairObject *object);
/* Resolve the current source model/MASK hierarchy on every consumption. */
int recvx_player_hair_parent(const RecvxPlayerResource *resource,
    const RecvxPlayerHairObject *object, RecvxPlayerHairParent *output);
int recvx_player_hair_link_enemy(const RecvxPlayerResource *resource,
    RecvxPlayerHairObject *object, const RecvxRoomRuntimeView *room,
    unsigned slot, unsigned node, unsigned detach, const float offset[3]);
int recvx_player_hair_link(const RecvxPlayerResource *resource,
    RecvxPlayerHairObject *object, unsigned node, unsigned detach, const float offset[3]);
int recvx_player_hair_anchor(const RecvxPlayerResource *resource,
    const RecvxPlayerHairObject *object, float output[16], char *error, size_t error_size);
/* Synchronous bhActionWeapon borrow; no ownership transfer or scalar copy. */
typedef int (*RecvxWeaponActionEffect)(void *context, const RecvxEffectSpawn *request);
/* Synchronous reached enqueue; session fields remain authoritative. */
typedef int (*RecvxEquipmentEnqueue)(void *context, unsigned index, char *error, size_t error_size);
typedef struct RecvxEquipmentActionWork {
    uint32_t *flags;
    uint8_t *mode0;
    RecvxRoomObjectPose *pose;
    const RecvxRoomObjectWork *work;
    uint32_t count;
    int (*model)(void *context, const RecvxRoomRuntimeView *room, char *error, size_t error_size);
    void *context;
} RecvxEquipmentActionWork;
/* bhObjWpn borrows only its reached scalar/angle fields. */
typedef int (*RecvxEquipmentWeapon)(int link_node,unsigned type,
    int32_t *angle_x,int32_t *angle_y,int32_t *angle_z,
    uint8_t player_mode0,uint8_t player_mode1);
int recvx_player_equipment_weapon(int link_node,unsigned type,
    int32_t *angle_x,int32_t *angle_y,int32_t *angle_z,
    uint8_t player_mode0,uint8_t player_mode1);
/* Call-scoped original body supplied by the production caller. */
typedef int (*RecvxEquipmentAction)(RecvxEquipmentActionWork *work,
    const RecvxRoomRuntimeView *room, uint8_t player_mode0, uint8_t player_mode1,
    unsigned player_id, RecvxWeaponActionEffect effect, void *context,
    char *error, size_t error_size);
int recvx_player_equipment_action(RecvxEquipmentActionWork *work,
    const RecvxRoomRuntimeView *room, uint8_t player_mode0, uint8_t player_mode1,
    unsigned player_id, RecvxWeaponActionEffect effect, void *context,
    char *error, size_t error_size);
int recvx_player_hair_object_tick(RecvxPlayerResource *resource, const RecvxRoomRuntimeView *room,
    const int32_t player_angles[3], const float previous_root[16],
    uint32_t special_flags, uint32_t parent_flags, uint32_t parent_status, uint32_t *parent_flags2,
    unsigned sleep_tail, RecvxPlayerHairObject *object,
    uint8_t player_mode0, uint8_t player_mode1, unsigned player_id,
    RecvxWeaponActionEffect action_effect, void *action_context,
    unsigned char *player_etc, size_t player_etc_size,
    unsigned char *(*allocate)(int size, int alignment),
    char *error, size_t error_size);
/* Production controller -> reached enqueue -> wall/alpha suffix. */
int recvx_player_hair_object_tick_listed(RecvxPlayerResource *resource, const RecvxRoomRuntimeView *room,
    const int32_t player_angles[3], const float previous_root[16],
    uint32_t special_flags, uint32_t parent_flags, uint32_t parent_status, uint32_t *parent_flags2,
    unsigned sleep_tail, RecvxPlayerHairObject *object,
    uint8_t player_mode0, uint8_t player_mode1, unsigned player_id,
    RecvxWeaponActionEffect action_effect, void *action_context,
    unsigned char *player_etc, size_t player_etc_size,
    unsigned char *(*allocate)(int size, int alignment),
    RecvxEquipmentEnqueue enqueue, void *enqueue_context,
    char *error, size_t error_size);
/* Explicit Event motion service only; continuous hair controller does not sample. */
int recvx_player_hair_sample(RecvxPlayerResource *resource, RecvxPlayerHairObject *object,
    int32_t add, uint32_t mode, char *error, size_t error_size);
/* Entered model tail only; same installed model4 pose/work, no controller tick. */
int recvx_player_hair_model(RecvxPlayerResource *resource,
    RecvxPlayerHairObject *object, char *error, size_t error_size);
/* Read-only consumer of the already controlled model4 tree. */
int recvx_player_hair_model_skin(const RecvxPlayerResource *resource,
    const RecvxPlayerHairObject *object, const float entity_position[3],
    RecvxRoomSkinVertex *output, size_t capacity, char *error, size_t error_size);
/* Isolated NPC presentation. Borrow the projected head for one Game step. */
int recvx_player_hair_project(const RecvxPlayerHairParent *parent, const float previous_root[16],
    RecvxPlayerHairMotion *motion, RecvxPlayerHairChain *chain, char *error, size_t error_size);
int recvx_player_hair_chain(const RecvxPlayerResource *resource,
    const RecvxPlayerHairMotion *motion, const float anchor[16],
    int forced_down, RecvxPlayerHairChain *state, char *error, size_t error_size);
int recvx_player_hair_skin(const RecvxPlayerResource *resource,
    const RecvxPlayerHairChain *chain, const float anchor[16],
    const float entity_position[3], RecvxRoomSkinVertex *output, size_t capacity,
    char *error, size_t error_size);

/* Source EXP_WORK subset, owned independently from model/actor state. */
typedef struct RecvxPlayerActionWork {
    uint32_t flags, status, expansion_flags;
    uint8_t weapon_type, damage_level, player_id, weapon_number;
    float stop_position[3], stop_delta[3], radius_padding, speed;
    /* EXP_WORK plx/plz target owner; independent from entity.position. */
    float camera_target_x, camera_target_z;
    uint8_t camera_target_valid;
    /* Source plp->ayp and EXP_WORK.yrct, independent of current entity yaw. */
    int32_t turn_target_y, turn_ticks;
    /* Source DOOR_WORK request staged by bhCheckExmAtari type0.  These are
     * host-owned transaction fields; the serialized EXP_WORK bytes do not
     * contain a native pointer or door target. */
    uint8_t door_pending, door_stage, door_room, door_position, door_type;
    uint16_t door_attributes;
    /* Request only: room-generation source BH_PWORK owns active stairs. */
    uint8_t item_box_pending;
    uint32_t item_box_index;
    uint8_t stair_pending;
    uint32_t stair_index;
    /* Call-scoped bhCheckExmAtari request; SYS owns the active session. */
    uint8_t examine_pending;
    uint16_t examine_camera, examine_key;
    uint32_t examine_attributes;
    /* Local edge, never serialized into EXP_WORK or replayed into Pad. */
    uint64_t pickup_generation;
    uint32_t pickup_frame, pickup_record;
    uint16_t pickup_item;
    uint8_t pickup_target;
    int pickup_floor;
} RecvxPlayerActionWork;
/* bhCPM2_act_cro action phase. State/callback are independent SYS owners.
 * Caller must publish motion/model and collision before committing the tick. */
int recvx_player_pickup_action(RecvxRoomActorState *actor,
    RecvxPlayerActionWork *work, uint32_t *state_flags, uint32_t *callback_flags);
/* bhCheckExmAtari item branch. Unsupported matched interaction owners remain
 * REQUIRED; selection and player/SYS outputs publish atomically. */
int recvx_player_item_interaction(RecvxRoomActorState *actor,
    RecvxPlayerActionWork *work, const RecvxRoomEntityState *entity,
    const RecvxPlayerCollisionProbe *probe, const RecvxRoomRuntimeView *room,
    uint32_t pad_press, uint32_t *state_flags, uint32_t *callback_flags,
    uint32_t *interaction_index, uint16_t *item_id);
/* Basic action state/position phase only. Caller still owns injury transition,
 * footsteps/effects, motion publication and collision. Failure is atomic. */
int recvx_player_basic_action(const RecvxPlayerResource *resource,
    RecvxRoomActorState *actor, RecvxPlayerActionWork *work,
    uint32_t game_flags, const float position[3], int32_t angle_y,
    float output[3], char *error, size_t error_size);
/* Complete bhCheckPlayerKegaMotion; bank supplies actual old/new counts.
 * This standalone adapter is atomic on refusal; production uses source prefixes. */
int recvx_player_injury_motion(RecvxRoomActorState *actor, RecvxPlayerActionWork *work,
    int32_t hp, unsigned action, int *changed, char *error, size_t error_size);
/* Input/basic-action/injury transaction. Motion clock/pose and collision remain
 * separate; run/push/other action transitions require their complete services. */
int recvx_player_basic_input_step(const RecvxPlayerResource *resource,
    RecvxRoomActorState *actor, RecvxPlayerActionWork *work, int32_t hp,
    uint32_t game_flags, uint32_t pad_on, uint32_t pad_old,
    int32_t pad_dx, int32_t pad_ax, uint32_t *system_flags,
    int32_t *angle_y, const float position[3], float output[3],
    char *error, size_t error_size);
/* Motion -> dual collision -> entity matrix -> body tree, joint CPU publication.
 * Caller supplies action-updated actor/work/entity; does not complete player tick. */
int recvx_player_motion_collision_step(RecvxPlayerResource *resource,
    RecvxRoomActorState *actor, RecvxPlayerActionWork *work,
    RecvxRoomEntityState *entity, RecvxPlayerCollisionProbe *probe, int32_t *push_count,
    const RecvxRoomCollisionRecord *walls, size_t wall_count,
    const RecvxRoomCollisionRecord *dynamic_walls, size_t dynamic_count,
    float room_height, const float *ground, size_t ground_count,
    const float previous[3], float radius, float height, char *error, size_t error_size);
/* Actual session hand0 scalar/node fields, borrowed only at the reached
 * original player-action operand; no work copy and no pointer retained. */
typedef uint32_t *(*RecvxPlayerWeaponActionFlags)(void *context);
typedef uint8_t *(*RecvxPlayerWeaponActionMode)(void *context);
typedef uint32_t *(*RecvxPlayerWeaponActionNodeFlags)(void *context, unsigned node);

#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)
/* Plain shot evidence. The camera stages it with the current player tick. */
typedef struct RecvxShoulderTrace {
    unsigned weapon, hits;
    uint32_t frame;
    float eye[3], muzzle[3], focus[3], end[3], impact[3];
    float from[3], to[3], radius;
} RecvxShoulderTrace;
#endif

/* Optional 30 Hz host command. World-space center ray, no retained device,
 * actor or room borrows. Only the basic player slot can supply one. */
typedef struct RecvxShoulderCommand {
    int steer, aim;
    int32_t yaw, pitch;
    float step_x, step_z;
    uint32_t walk_frame,walk_clip;
    int32_t leg_yaw,bend;
    float walk_weight;
    unsigned foot;
    float origin[3], direction[3]; /* Final eye and normalized center ray. */
#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)
    RecvxShoulderTrace *trace; /* Borrowed during this basic frame only. */
    uint32_t frame;
#endif
} RecvxShoulderCommand;

typedef struct RecvxPlayerBasicFrameInput {
    RecvxShoulderCommand shoulder;
    int push_walk; /* WallEx contact on an ordinary local forward step. */
    int crossbow_triple;
    int classic_aim_memory;
    int pickup_assist;
    uint32_t gameplay_frame;
    int manual_reload; /* One accepted firearm invocation, independent of camera. */
    int scope_look; /* Mouse/right stick replaces directions for act_scp only. */
    RecvxPlayerWeaponActionFlags weapon_action_flags;
    RecvxPlayerWeaponActionMode weapon_action_mode;
    RecvxPlayerWeaponActionNodeFlags weapon_action_node_flags;
    void *weapon_action_context;
    unsigned *weapon_inventory; /* Original swork.pip borrowed during aiming. */
    uint8_t inventory_check_flags; /* Borrowed swork.flgchk for action ItemSort. */
    unsigned char *weapon_head_workspace; /* Original exp1, 124-byte owner. */
    struct RecvxPlayerKnifeWork *knife;
    uint32_t *mutable_game_flags;
    uint32_t *event_flags; /* Live SYS event flags; writes survive source refusal. */
    size_t event_flag_count;
    int (*weapon_sound)(void *context, unsigned number, unsigned alternate, const float position[3]);
    void *weapon_sound_context;
    int (*weapon_emit)(void *context,unsigned weapon,unsigned node,unsigned hand,
        int32_t angle,const float matrix[16],const float root[16],int casing);
    int (*weapon_emit_borrowed)(void *context,unsigned weapon,unsigned node,unsigned hand,
        int32_t angle,int casing,RecvxWeaponEmitterMatrix matrix,void *matrix_context,
        unsigned player_id,int32_t body_yaw);
    int (*weapon_effect)(void *context,const RecvxEffectSpawn *request,const float offset[3],int node);
    int (*retire_reload_casing)(void *context, unsigned slot);
    RecvxEffectInstancePool *effects; /* shared native effect owner for weapon hits */
    struct RecvxGunSparkPool *sparks;
    RecvxPlayerPouchState *pouch;
    uint32_t *point_flags, *scope_effect_flags;
    struct CAM_WORK *scope_camera;
    int (*scope_vibration)(void *context, unsigned attribute, unsigned pattern);
    int32_t pad_dy, pad_ay;
    int (*player_voice)(void *context, unsigned number);
    void *player_voice_context;
    uint32_t weapon_flags; /* Source WpnTab flags, independent of actor flags. */
    int32_t hp, pad_dx, pad_ax;
    uint32_t game_flags, game_mode, pad_on, pad_old;
    uint32_t effect_frame; /* Live SYS eor_ct for attack water-splash cadence. */
    int (*action_sound)(void *context,unsigned number,unsigned enabled);
    void *action_sound_context;
    float room_height, radius, height;
    const float *ground;
    size_t ground_count, wall_count, dynamic_count;
    const RecvxRoomCollisionRecord *walls, *dynamic_walls;
    const RecvxRoomCollisionView *floor_records, *dynamic_floor_records;
    RecvxPlayerFloorState *floor_state;
    int (*footstep)(void *context, unsigned type, unsigned floor);
    void *footstep_context;
    /* Combined source footstep transaction. Actor flags2 bit3 at action time
     * selects bhSetWaterSplash3 with the pre-motion floor_state.foot_effect.
     * Quick-turn start/end use foot nodes17/21 respectively; position and yaw
     * are effect coordinates, independent of the sound's floor sample.
     * Publish sound and both id11 effects or reject without changing the
     * effect owner. Deep-water status0x100000 uses separate services. */
    int (*footstep_effect)(void *context, unsigned type, unsigned floor,
        unsigned effect, const float position[3], int32_t angle_y);
    void *footstep_effect_context;
    uint32_t *state_flags, *callback_flags; /* Required for pickup action19. */
    const RecvxRoomRuntimeView *interaction_room;
    uint32_t pad_press, *interaction_index;
    uint16_t *interaction_item_id;
    RecvxMessageRuntime *interaction_message;
    RecvxMessageModalInput *interaction_pad;
    /* Optional call-local receipt: non-WAITING refusal published the accepted
     * action/injury/damage/firearm prefix; caller must project flags/SYS and stop that tick. */
    int *action_prefix_published;
    /* A bounded game mode may own examine instead of the room ATRs.
     * Movement, weapon Pad, floor contact and Head still use the live room. */
    int mode_owns_examine;
    unsigned held_fire_weapon; /* Live local aim and trigger, never a synthetic Pad press. */
} RecvxPlayerBasicFrameInput;
/* The frame staged all motion locally, but a device-owned footstep/effect
 * request is still retiring.  The caller must retain the published player
 * and effect owners and retry the same cadence on the next source tick. */
enum { RECVX_PLAYER_WAITING = 8 };
/* Supported CPU frame; non-WAITING refusal after source injury/firearm retains the
 * accepted action prefix. WAITING keeps the old tick for device cadence retry.
 * Ancillary player services and scheduling are caller-owned. */
int recvx_player_basic_frame(RecvxPlayerResource *resource, RecvxRoomActorState *actor,
    RecvxPlayerActionWork *work, RecvxRoomEntityState *entity,
    RecvxPlayerCollisionProbe *probe, int32_t *push_count, uint32_t *system_flags,
    const RecvxPlayerBasicFrameInput *input, char *error, size_t error_size);
/* EXP_WORK source size0x7c. Explicit fields only; unrelated bytes stay owned. */
int recvx_player_action_workspace_read(const unsigned char *data, size_t size,
    RecvxPlayerActionWork *work, RecvxPlayerCollisionProbe *probe);
int recvx_player_action_workspace_write(unsigned char *data, size_t size,
    const RecvxPlayerActionWork *work, const RecvxPlayerCollisionProbe *probe);
/* bhSetPlayer scalar/motion setup only; shadow/camera/attachments remain caller-owned.
 * EXP1 disk-sized workspace is updated narrowly, preserving unrelated bytes. */
int recvx_player_initial_state(RecvxRoomActorState *actor, RecvxPlayerActionWork *work,
    RecvxRoomEntityState *entity, const float *ground, size_t ground_count,
    int32_t hp, unsigned player_id, unsigned weapon, unsigned char *head_workspace,
    size_t head_size, char *error, size_t error_size);
typedef int (*RecvxPlayerInitialFloor)(void *context, RecvxRoomActorState *actor,
    RecvxRoomEntityState *entity, const float *ground, size_t ground_count,
    char *error, size_t error_size);
/* Production bhSetPlayer represented source prefixes. Refusal retains prior
 * actor/action/entity/head/attack writes; room caller prevents prefix replay.
 * First motion advance and ancillary services remain at the caller boundary. */
int recvx_player_initial_state_published(RecvxRoomActorState *actor, RecvxPlayerActionWork *work,
    RecvxRoomEntityState *entity, const float *ground, size_t ground_count,
    int32_t hp, unsigned player_id, unsigned weapon, unsigned char *head_workspace,
    size_t head_size, uint32_t *attack_flags, RecvxPlayerInitialFloor floor,
    void *floor_context, char *error, size_t error_size);
/* bhInitRoomChangePlayer EXP1 writes only. Preserves all other bytes;
 * malformed input is atomic. No actor/motion/shadow publication. */
int recvx_player_room_change_head(unsigned char *workspace, size_t size);
/* Room-change scalar subset: retains EXP0 weapon/damage and actor history.
 * Placement, floor, body pose and ancillary services remain caller-owned. */
int recvx_player_room_change_state(RecvxRoomActorState *actor,
    RecvxPlayerActionWork *work, RecvxRoomEntityState *entity,
    unsigned char *head_workspace, size_t head_size);
/* Initial scalar state plus the first source motion advance/body tree publication.
 * Does not execute bhSetPlayer ancillary services. */
int recvx_player_initial_body(RecvxPlayerResource *resource, RecvxRoomActorState *actor,
    RecvxPlayerActionWork *work, RecvxRoomEntityState *entity,
    const float *ground, size_t ground_count, int32_t hp, unsigned player_id,
    unsigned weapon, unsigned char *head_workspace, size_t head_size,
    char *error, size_t error_size);
#ifdef __cplusplus
}
#endif
