#pragma once
#include "versions/ps2/runtime/player_resource.h"
#ifdef __cplusplus
extern "C" {
#endif
/* BH_PWORK attack controls, independent of EXP_WORK/model/SYS flags. */
typedef struct RecvxPlayerKnifeWork {
    uint32_t attack_flags;
    int32_t angle_x, target_x;
    uint32_t interpolation_backup;
} RecvxPlayerKnifeWork;
/* bhFixPosition route selects the last processed node, not the sentinel.
 * Previous published node matrices are anchors; failure preserves position. */
int recvx_player_fix_position(const RecvxRoomObjectPose *pose, unsigned count,
    const RecvxRoomObjectWork *previous, const RecvxRoomEntityState *entity,
    unsigned right_leg, float output[3]);
#ifdef __cplusplus
}
#endif
