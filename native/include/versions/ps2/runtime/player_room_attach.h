#pragma once
#include "versions/ps2/runtime/player_resource.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Production room-return subset on live owners. Source flags/attack, EXP1,
 * floor, probe and motion preparation retain earlier writes on later refusal.
 * Caller must own a generation/replay gate before placement and retire it with
 * the room. Ancillary shadow/texture/MothEgg/pouch/full initializer are excluded. */
int recvx_player_room_attach_published(RecvxPlayerResource *resource,
    RecvxRoomActorState *actor, RecvxPlayerActionWork *work,
    RecvxRoomEntityState *entity, unsigned char *head_workspace,
    size_t head_size, const RecvxRoomCollisionView *collision,
    RecvxPlayerCollisionProbe *probe, RecvxPlayerFloorState *floor_state,
    uint32_t *attack_flags, char *error, size_t error_size);

/* Atomic room-change player publication. Placement and weapon selection are
 * caller-owned; this seam owns EXP1 reset, stand-motion selection and the
 * destination floor scan and first body pose/tree publication. Floor callbacks
 * are passed through floor_state; caller publishes only its source-owned bits.
 * No partial actor/resource/floor publication on
 * malformed state or missing motion data. */
int recvx_player_room_attach(RecvxPlayerResource *resource,
    RecvxRoomActorState *actor, RecvxPlayerActionWork *work,
    RecvxRoomEntityState *entity, unsigned char *head_workspace,
    size_t head_size, const RecvxRoomCollisionView *collision,
    const RecvxPlayerCollisionProbe *probe, RecvxPlayerFloorState *floor_state,
    char *error, size_t error_size);

#ifdef __cplusplus
}
#endif
