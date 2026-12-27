#pragma once
#include "versions/ps2/runtime/player_resource.h"
#include "versions/ps2/runtime/effect_runtime.h"
#ifdef __cplusplus
extern "C" {
#endif

/* Common24/25/34 control0/service0: SetMotion(mode0), CalcModel, CalcLinkModel.
 * Direct linked models/effects use the shared room-model transaction. */
int recvx_player_event_motion(RecvxPlayerResource *resource,
    RecvxRoomActorState *actor, RecvxRoomEntityState *entity,
    const RecvxRoomActorState *proposed, RecvxRoomRuntimeView *room,
    RecvxEffectInstancePool *effects,
    char *error, size_t error_size);
/* Common47: current body model only, without motion or linked-child updates. */
int recvx_player_event_model(RecvxPlayerResource *resource,
    const RecvxRoomActorState *actor, RecvxRoomEntityState *entity,
    char *error, size_t error_size);
/* Complete bhStandPlayerMotion on live owners; accepted source writes survive
 * a later motion/model failure. EXP_WORK offsets0/20/72/80 are explicit bytes. */
int recvx_player_stand_live(RecvxPlayerResource *resource,
    RecvxRoomActorState *actor, RecvxRoomEntityState *entity,
    RecvxPlayerActionWork *work, const RecvxRoomMotionBank *saved_bank,
    int32_t hp, uint32_t *flags, uint32_t *status,
    unsigned char *workspace, size_t workspace_size, char *error, size_t error_size);
/* Independent Player52 entry shares live stand prefixes; source-bound Event
 * callers use the room owner bridge. No isolated stand staging remains. */
int recvx_player_event_stand(RecvxPlayerResource *resource,
    RecvxRoomActorState *actor, RecvxRoomEntityState *entity,
    RecvxPlayerActionWork *work, const RecvxRoomMotionBank *saved_bank,
    int32_t hp, uint32_t *flags, uint32_t *status,
    unsigned char *workspace, size_t workspace_size, char *error, size_t error_size);
/* Player128 scalar work reset; no motion sampling or matrix evaluation. */
int recvx_player_event_reset(RecvxRoomActorState *actor, RecvxRoomEntityState *entity,
    RecvxPlayerActionWork *work, const RecvxRoomMotionBank *bank,
    uint32_t *flags, uint32_t *status);
#ifdef __cplusplus
}
#endif
