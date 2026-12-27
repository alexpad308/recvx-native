#ifndef RECVX_GAME_CAMERA_GATE_H
#define RECVX_GAME_CAMERA_GATE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* Source bhCamCheck predicate: zero means the requested camera state is
 * reached, one means the event must keep waiting. */
int recvx_game_camera_gate_check(uint32_t special_flags,
                                 uint32_t state_flags,
                                 uint32_t camera_flags,
                                 unsigned camera_number,
                                 unsigned keyframe_number,
                                 unsigned expected_camera,
                                 unsigned expected_keyframe,
                                 unsigned require_keyframe);

#ifdef __cplusplus
}
#endif

#endif
