#ifndef RECVX_PS2_ACTOR_GRAPH_ROOM_H
#define RECVX_PS2_ACTOR_GRAPH_ROOM_H

#include "versions/ps2/runtime/actor_graph.h"
#include "versions/ps2/runtime/room_resource.h"
#include "versions/ps2/runtime/actor_graph_room_api.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Production room owner for the original PS2 actor graph.  This object owns
 * source pool state and host node copies. Monitor calls the source graph
 * through the single room frame boundary; there is no second enemy loop. */
struct RecvxActorGraphRoomOwner {
    RecvxActorSourceState source;
    /* Transient draw scratch, reused for each RAP queue entry. */
    RecvxActorTrailQuad rap_quads[RECVX_RAP_BLOOD_MAX_QUADS];
    uint64_t room_generation;
    /* Complete PlyPchInit accepted for this destination; not an actor slot ID. */
    uint64_t player_pouch_generation;
    /* bhCheckMothEgg runs before the native graph imports the authored pool.
     * Replay its allocation operands at attach, after those room enemies. */
    uint64_t room_entry_egg_generation;
    unsigned room_entry_egg_count;
    ETTY_WORK room_entry_eggs[3];
    uint8_t attached;
    uint8_t effect_damage_failed; /* Partial original writes require room retirement. */
    uint8_t motion_init_failed; /* InitMotionPause accepted prefix requires room retirement. */
    uint8_t source_initialized; /* Original bhInitEnemy completed before room import. */
    uint8_t player_startup_attempted, player_startup_initialized;
    uint8_t player_position_retained; /* Live no-POS door transfer into this graph only. */
    /* Sticky startup prefixes until checked cold/room owner retirement. */
    uint8_t effect_startup_attempted, effect_startup_initialized;
    uint8_t enemy_startup_attempted;
    uint8_t startup_attach_attempted;
    uint8_t request_init_attempted, request_init_initialized;
    /* Synchronous system callback may reset this same destination's counters.
     * This is never completion or permission to prepare/attach/replay. */
    uint8_t request_init_running;
    RecvxActorSourceRef refs[RECVX_ROOM_RUNTIME_MAX_ENEMIES];
    NJS_CNK_OBJECT *nodes[RECVX_ROOM_RUNTIME_MAX_ENEMIES];
    O_WORK *model_work[RECVX_ROOM_RUNTIME_MAX_ENEMIES];
    RecvxRoomObjectPose *model_pose[RECVX_ROOM_RUNTIME_MAX_ENEMIES];
    uint32_t node_counts[RECVX_ROOM_RUNTIME_MAX_ENEMIES];
    /* Source BH_PWORK::mdl[] views.  model_work/model_pose above are the
     * model-0 projection (the expanded MASK tree when initialized); these arrays retain every authored model
     * ordinal needed by bhEne01_Init and linked child setup. */
    NJS_CNK_OBJECT *model_nodes[RECVX_ROOM_RUNTIME_MAX_ENEMIES][RECVX_ROOM_ENEMY_MAX_MODELS];
    O_WORK *model_works[RECVX_ROOM_RUNTIME_MAX_ENEMIES][RECVX_ROOM_ENEMY_MAX_MODELS];
    RecvxRoomObjectPose *model_poses[RECVX_ROOM_RUNTIME_MAX_ENEMIES][RECVX_ROOM_ENEMY_MAX_MODELS];
    uint32_t model_node_counts[RECVX_ROOM_RUNTIME_MAX_ENEMIES][RECVX_ROOM_ENEMY_MAX_MODELS];
    /* Immutable MDL/texture identity receipts, retired with the room graph.
     * texP is opaque: never dereference PS2 TEXLIST bytes as a native struct. */
    RecvxMldBlockView model_blocks[RECVX_ROOM_RUNTIME_MAX_ENEMIES][RECVX_ROOM_ENEMY_MAX_MODELS];
    NJS_TEXLIST *model_textures[RECVX_ROOM_RUNTIME_MAX_ENEMIES][RECVX_ROOM_ENEMY_MAX_MODELS];
    uint64_t model_slot_generation[RECVX_ROOM_RUNTIME_MAX_ENEMIES];
    /* Object controllers (including RM4020 type8) borrow the room-owned
     * object O_WORK arena through these checked ML_WORK descriptors. */
    ML_WORK object_models[RECVX_ROOM_RUNTIME_MAX_OBJECTS];
    /* ID4 owns writable CNK material streams; renderer borrows the same MLD. */
    unsigned char *material_data[RECVX_ROOM_RUNTIME_MAX_ENEMIES][RECVX_ROOM_ENEMY_MAX_MODELS];
    NJS_CNK_MODEL *materials[RECVX_ROOM_RUNTIME_MAX_ENEMIES][RECVX_ROOM_ENEMY_MAX_MODELS];
    RecvxRoomEntityState wire_projection[128];
    /* Delta receipt only; ct0..2/ayp/mdflg80 live in source.items. */
    RecvxRoomEntityState item_wire_projection[128];
    uint8_t item_scalars_bound;
    /* Native source ABI bridge.  The room parser owns immutable motion data;
     * this table supplies generated-family MN_WORK records backed by native
     * channel/attribute copies.  It is never serialized or exposed as a room
     * bank. */
    MN_WORK *source_room_motion;
    void *source_motion_bridge;
    void *enemy_motion_bridges[RECVX_ROOM_RUNTIME_MAX_ENEMIES];
    const RecvxRoomMotionBank *enemy_motion_banks[RECVX_ROOM_RUNTIME_MAX_ENEMIES];
    MN_WORK *enemy_motions[RECVX_ROOM_RUNTIME_MAX_ENEMIES];
    /* The source collision borrow must outlive a candidate room view.  Keep a
     * value copy so graph preflight can run against a shallow runtime clone,
     * then publish the owner onto the long-lived Monitor runtime. */
    RecvxRoomCollisionView collision_snapshot;
    ATR_WORK *source_walls;
    ATR_WORK *source_misc;
    ATR_WORK *source_floors;
    RecvxRoomRouteView source_routes;
    uint32_t fallback_random;
    RecvxRoomRuntimeView *room_binding;
    RecvxEffectInstancePool *native_effects;
    /* Derived pre-Event modifier geometry for one accepted main draw view.
     * No source pointer survives; freeze/extra Present only read these planes. */
    uint64_t modifier_view_generation, modifier_view_serial;
    unsigned modifier_volume_count, modifier_view_ready;
    struct { float planes[RECVX_MODIFIER_MAX_PLANES][4]; unsigned count, mirror_visible; } modifier_volumes[512];
    uint32_t mask_game_flags;
    uint8_t mask_last_loop;
    /* Player source bridge.  These are room-lifetime copies of the native
     * player model/motion views and checked session EXP_WORK borrow. */
    MN_WORK *player_motion;
    void *player_motion_bridge;
    MN_WORK *player_previous_motion;
    void *player_previous_motion_bridge;
    const RecvxRoomMotionBank *player_motion_bank, *player_previous_motion_bank;
    RecvxRoomMotionBank *player_motion_snapshot, *player_previous_motion_snapshot;
    /* Player_controll128 can restore plmthp after both transient banks have
     * become room clips. This bridge owns only that saved-bank resource view. */
    MN_WORK *player_reset_motion;
    void *player_reset_motion_bridge;
    const RecvxRoomMotionBank *player_reset_motion_bank;
    RecvxRoomMotionBank *player_reset_motion_snapshot;
    void *egg_motion_bridge;
    NJS_CNK_OBJECT *egg_nodes[2]; /* Player model6/7 source locals, room lifetime. */
    O_WORK *egg_work[2];
    struct { uint64_t epoch; unsigned ordinal; RecvxRoomObjectPose pose[5];
        RecvxRoomObjectWork work[5]; } egg_draw[128]; /* Pure last accepted draw values. */
    struct {
        uint64_t epoch, donor_epoch;
        unsigned donor, ordinal;
        RecvxRoomObjectWork work[2];
        uint32_t flags[2];
    } giant_spider_baby_draw[128]; /* Per-actor derived draw values for shared ML_WORK. */
    NJS_CNK_OBJECT *player_nodes;
    O_WORK *player_model_work;
    uint32_t player_node_count;
    const RecvxPlayerResource *player_texture_resource; /* Source texP borrows; GPU retires first. */
    const RecvxRoomObjectPose *player_event_model_pose; /* Synchronous Event model borrow only. */
    /* Borrowed native session EXP0. Every scalar offset/type is asserted by
     * the room adapter; this is not a disk or pointer-bearing PS2 overlay. */
    EXP_WORK *player_expansion;
    /* Borrowed session head workspace. Source consumers write the same bytes
     * as Monitor/Event; checked room retirement revokes without freeing it. */
    unsigned char *player_head_workspace;
    unsigned char *player_etc_workspace; /* Borrowed opaque SYS.pletcp, not HAIR_WORK. */
    uint8_t player_bound;
    uint8_t player_stair_active;
    /* Exact scalar handoff from Player_controll128 until action selects a clip.
     * This receipt never authorizes sampling the retained old clip in plmthp. */
    const RecvxRoomMotionBank *player_reset_entry_bank;
    uint32_t player_reset_entry_motion;
    int32_t player_reset_entry_frame;
    uint8_t actor_init_done[128];
    uint8_t actors_initialized;
    unsigned char *morph_buffer;
    size_t morph_capacity;
};

/* ID22 uses the function queue, but its cached quads belong to the ordinary world pass. */
const RecvxLinearFragmentDraw *recvx_room_linear_fragment_draw(
    const RecvxActorSourceState *state, unsigned slot);

/* Project the source actor and its model tree to the room-owned draw state.
 * The caller must have already passed graph identity validation. */
int recvx_room_actor_graph_project_frame(RecvxRoomRuntimeView *room,
    const RecvxActorGraphRoomOwner *owner, char *error, size_t error_size);

/* Stage a graph from the already parsed/bound room projection.  Only source
 * pool identity, model node ownership, collision and room scalar inputs are
 * published; motion, MASK and controller services remain REQUIRED until their
 * native owners are attached.  On failure the room view is unchanged. */
int recvx_room_actor_graph_attach(RecvxRoomRuntimeView *room,
    RecvxActorGraphRoomOwner *owner, uint64_t room_generation,
    char *error, size_t error_size);

/* Retire the graph and invalidate every room identity.  The room projection is
 * left intact so callers can discard it through their existing room owner. */
int recvx_room_actor_graph_detach(RecvxRoomRuntimeView *room,
    RecvxActorGraphRoomOwner *owner);

/* Resolve an identity only when both room generation and source slot
 * generation still match. */
BH_PWORK *recvx_room_actor_graph_resolve(const RecvxRoomRuntimeView *room,
    const RecvxActorGraphRoomOwner *owner, RecvxRoomActorSourceIdentity identity);

int recvx_room_actor_graph_shoulder_prepare(const RecvxRoomRuntimeView *room,
    char *error,size_t error_size);

/* Cheap lifecycle/preflight contract used by room loading and tests. */
int recvx_room_actor_graph_validate(const RecvxRoomRuntimeView *room,
    const RecvxActorGraphRoomOwner *owner, char *error, size_t error_size);

/* Publish an already attached candidate owner onto the live room view.  The
 * candidate is only a shallow runtime clone; all resource/model allocations
 * remain room-owned and are not copied. */
int recvx_room_actor_graph_publish(RecvxRoomRuntimeView *room,
    RecvxRoomRuntimeView *candidate, RecvxActorGraphRoomOwner *owner,
    char *error, size_t error_size);

#ifdef __cplusplus
}
#endif

#endif
