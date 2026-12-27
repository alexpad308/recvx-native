#ifndef RECVX_EVENT_CAMERA_CLIP_H
#define RECVX_EVENT_CAMERA_CLIP_H
#include <stdint.h>
typedef struct RecvxEventCameraClip {
    float near_z, far_z, volume_x, volume_y; /* Original signed PS2 distances. */
    int ice;
} RecvxEventCameraClip;
/* 0 success, 2 malformed. Executes unchanged source table selectors. */
int recvx_event_camera_clip(unsigned stage, unsigned room, unsigned room_case,
                            unsigned camera, uint32_t tasks, int ice,
                            RecvxEventCameraClip *output);
/* bhChangeViewClipRM / bhChangeClipVolumeRM use ncut, not event camera ID.
 * Required prerequisite for static restoration; does not commit a camera. */
int recvx_room_camera_clip(unsigned stage, unsigned room, unsigned cut,
                           uint32_t camera_flags, int ice,
                           RecvxEventCameraClip *output);
/* Shared bhInitPlEyeCamera / ItemTaskCheck depth selection for live wpnr_no. */
RecvxEventCameraClip recvx_player_eye_clip(uint8_t weapon);
int recvx_inventory_camera_clip(unsigned stage, unsigned room, unsigned room_case,
                                unsigned camera, uint32_t tasks, uint32_t game_flags,
                                uint32_t player_status, unsigned weapon,
                                float game_near, float game_far,
                                RecvxEventCameraClip *output);
#endif
