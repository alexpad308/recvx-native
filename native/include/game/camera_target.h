#ifndef RECVX_GAME_CAMERA_TARGET_H
#define RECVX_GAME_CAMERA_TARGET_H

#ifdef __cplusplus
extern "C" {
#endif

enum {
    RECVX_GAME_CAMERA_TARGET_OK = 0,
    RECVX_GAME_CAMERA_TARGET_INVALID = 1,
    RECVX_GAME_CAMERA_TARGET_OVERFLOW = 2
};

/* Ordinary player follow: half-step X/Z toward caller-owned workspace target,
 * and use the caller's ground Y. Height, source gates, cut selection and pose
 * interpolation remain version-owned. Inputs may alias output; failure leaves
 * output unchanged. Unused current/workspace Y does not participate. */
int recvx_game_camera_target_step(const float current[3], const float workspace[3],
    float ground, float output[3]);

#ifdef __cplusplus
}
#endif
#endif
