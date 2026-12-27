#ifndef RECVX_BACKGROUND_H
#define RECVX_BACKGROUND_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct RecvxBackgroundInput {
    uint32_t stage, room, room_case, camera_number;
    uint32_t room_color, fog_color, event_flags[32];
    int event_camera;
} RecvxBackgroundInput;
/* Unchanged pinned bhChangeBackColor/Evt bodies behind a scalar host view. */
int recvx_background_select(const RecvxBackgroundInput *input, uint32_t *color);
typedef int (*RecvxBackgroundPublish)(void *context);
/* 0 done, 1 required, 2 malformed. Palette and fog are separate EOR services.
 * Successful decrement does not select color until the next eligible EOR. */
int recvx_background_eor(uint32_t tasks, uint32_t *game_flags, int32_t *count,
                         RecvxBackgroundPublish publish, void *context);
#ifdef __cplusplus
}
#endif
#endif
