#include "game/camera_target.h"
#include <math.h>
#include <string.h>

/* PS2 bhControlActiveCamera and DC US0x8c0f54ee..0x8c0f5550 agree on
 * ordinary target X/Z half-steps; DC literal0x8c0f5580 is0x3f000000. */
int recvx_game_camera_target_step(const float current[3], const float workspace[3],
    float ground, float output[3])
{
    if (!current || !workspace || !output || !isfinite(ground) ||
        !isfinite(current[0]) || !isfinite(current[2]) ||
        !isfinite(workspace[0]) || !isfinite(workspace[2]))
        return RECVX_GAME_CAMERA_TARGET_INVALID;
    const float staged[3] = {current[0] + 0.5f * (workspace[0] - current[0]),
        ground, current[2] + 0.5f * (workspace[2] - current[2])};
    if (!isfinite(staged[0]) || !isfinite(staged[2]))
        return RECVX_GAME_CAMERA_TARGET_OVERFLOW;
    memcpy(output, staged, sizeof(staged));
    return RECVX_GAME_CAMERA_TARGET_OK;
}
