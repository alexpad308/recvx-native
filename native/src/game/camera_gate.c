#include "game/camera_gate.h"

int recvx_game_camera_gate_check(uint32_t special_flags,
                                 uint32_t state_flags,
                                 uint32_t camera_flags,
                                 unsigned camera_number,
                                 unsigned keyframe_number,
                                 unsigned expected_camera,
                                 unsigned expected_keyframe,
                                 unsigned require_keyframe)
{
    if (!(special_flags & UINT32_C(0x40)) || !(state_flags & 1u) ||
        !(camera_flags & 2u) || camera_number != expected_camera)
        return 1;
    return require_keyframe && keyframe_number != expected_keyframe ? 1 : 0;
}
