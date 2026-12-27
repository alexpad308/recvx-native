#pragma once
#include "versions/ps2/runtime/player_resource.h"
#include "versions/ps2/runtime/weapon_resource.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Effect callback is shared with hair through player_resource.h. */

typedef int (*RecvxWeaponPublish)(void *context,
    const RecvxModelTexture *const *textures, unsigned count);

typedef struct RecvxPlayerStandState
{
    uint32_t flags, status_flags, mode;
    int32_t hp;
    uint32_t weapon_class, damage_level;
    uint16_t motion_number;
    int32_t frame;
    uint32_t interpolation_rate, interpolation_count;
    float x, z, saved_x, saved_z;
} RecvxPlayerStandState;
/* bhStandPlayerMotion field preparation only. Motion-bank rebinding,
 * bhSetMotion and bhCalcModel must succeed separately before room resume. */
int recvx_player_stand_state(RecvxPlayerStandState *state);

typedef struct RecvxPlayerWeaponObject
{
    uint32_t flags;
    /* Source equipment scalar owner; not a serialized PS2 O_WRK overlay.
     * Model O_WORK remains in hand->work. No presenter pose recomputation. */
    uint32_t status_flags;
    uint8_t mode0; /* bhActionWeapon counter; installed bhSetWeapon clears it. */
    /* Only motion fields and mode[3] are used. Root/action scalars stay in
     * this object; this is the sole hand clock, never room reserved storage. */
    RecvxRoomActorState motion;
    float position[3], previous_position[3];
    int32_t angles[3], previous_angles[3];
    float matrix[16];
    uint16_t id, type;
    int8_t floor;
    uint32_t link_node, model_number, model_flags, texture_first;
    uint8_t hide[4]; /* bhSetWeapon clears the source CUT hide bytes. */
    float link_offset[3];
    /* Source pv[0]/pv[1] alpha operands, separate from pointer layout. */
    int32_t alpha_first, alpha_count;
    float alpha_target, alpha_remaining;
    RecvxPlayerResource *player;
    RecvxWeaponHand *hand;
    const RecvxRoomRuntimeView *enemy_room; /* Borrowed until player rebind/install. */
    uint32_t enemy_slot;
    /* Captured at the link setter, never adopted lazily on a later tick. */
    RecvxRoomActorSourceIdentity enemy_identity;
    uint8_t enemy_identity_valid;
    const RecvxRoomRuntimeView *object_room;
    uint64_t object_room_generation;
    uint32_t object_parent;
} RecvxPlayerWeaponObject;

/* Owned installed weapon pair and motion table; player resources and the
 * source-authoritative player flags are borrowed for this session. */
typedef struct RecvxPlayerWeaponState
{
    RecvxWeaponResource *resource;
    RecvxPlayerWeaponObject hands[2];
    RecvxRoomMotionBank motion;
    unsigned char *motion_bytes[RECVX_ROOM_MOTION_SLOTS];
    uint32_t exp0_weapon_class;
    uint8_t installed_weapon;
    uint8_t initialized;
    /* Failed ordered prefixes cannot replay before replacement/destruction. */
    uint8_t control_failed;
} RecvxPlayerWeaponState;

/* Reached Event sampler only; no model/link/controller or hidden tick.
 * Successful sampling writes the installed pose; later model failure keeps it. */
int recvx_player_weapon_motion(RecvxPlayerWeaponState *state, unsigned index,
    int32_t add, uint32_t mode, char *error, size_t error_size);
void recvx_player_weapon_destroy(RecvxPlayerWeaponState *state);
/* Independent entry/stair model-only transaction: linked parent or own root,
 * shared source model service, publish both roots/O_WORK only after success.
 * Production continuous control retains immediate ordered writes separately. */
int recvx_player_weapon_pose(RecvxPlayerWeaponState *state,
    char *error, size_t error_size);
/* Production bhControlObjItm hands0/1 subset, after Effect and before object4.
 * Each reached scalar/controller/model write is immediate; no pair rollback.
 * Player flg/stflg/modes are borrowed from the current authoritative caller.
 * ActionWeapon uses the actual node2 pose and the shared type9 effect owner;
 * wall and complete player-action writer dependencies remain open. */
/* Reached Event Common47: model only, same immediate root/O_WORK service as
 * the continuous tail. No backup, controller, RNG, alpha or wall replay. */
int recvx_player_weapon_model(RecvxPlayerWeaponState *state, unsigned index,
    const RecvxRoomRuntimeView *room, char *error, size_t error_size);
int recvx_player_weapon_control(RecvxPlayerWeaponState *state,
    const RecvxRoomRuntimeView *room, uint32_t special_flags,
    uint32_t player_flags, uint32_t player_status,
    uint8_t player_mode0, uint8_t player_mode1, unsigned player_id, int32_t sleep_count,
    RecvxWeaponActionEffect action_effect, void *action_context, char *error, size_t error_size);
/* Shared production stored32 callback at each hand controller suffix. */
int recvx_player_weapon_control_listed(RecvxPlayerWeaponState *state,
    const RecvxRoomRuntimeView *room, uint32_t special_flags,
    uint32_t player_flags, uint32_t player_status,
    uint8_t player_mode0, uint8_t player_mode1, unsigned player_id, int32_t sleep_count,
    RecvxWeaponActionEffect action_effect, void *action_context,
    RecvxEquipmentEnqueue enqueue, void *enqueue_context, char *error, size_t error_size);
/* Bounded bhObjLinkSetPly caller: installed hands0/1, player link identity.
 * Nonzero detach clears only flags80; node/offset/identity are still stored.
 * Scalar publication only; pose evaluation remains in the source Game tick. */
int recvx_player_weapon_link(RecvxPlayerWeaponState *state, unsigned index,
    unsigned node, unsigned detach, const float offset[3]);
int recvx_player_weapon_link_enemy(RecvxPlayerWeaponState *state,
    const RecvxRoomRuntimeView *room, unsigned index, unsigned slot,
    unsigned node, unsigned detach, const float offset[3]);
/* Resolve live parent scalars for control and presentation without touching O_WORK. */
int recvx_player_weapon_parent_scalar(const RecvxPlayerWeaponObject *object,
    const RecvxRoomRuntimeView *room, uint32_t player_flags, uint32_t player_status,
    unsigned status, uint32_t *value);
/* Resolve the current source owner and local link offset without changing pose. */
int recvx_player_weapon_anchor(const RecvxPlayerWeaponObject *object,
    float matrix[16], uint32_t *parent_status);
/* A hand with both sections empty keeps its installed work and model, or
 * stays empty on cold load. A zero motion slot retains the installed slot.
 * Success transfers *resource and clears it; failure changes no caller state.
 * GPU callback must publish atomically and return zero on success. */
int recvx_player_weapon_install(RecvxPlayerWeaponState *state,
    RecvxPlayerResource *player, uint32_t *player_flags, int8_t floor,
    unsigned weapon, RecvxWeaponResource **resource, RecvxWeaponPublish publish,
    void *context, char *error, size_t error_size);

#ifdef __cplusplus
}
#endif
