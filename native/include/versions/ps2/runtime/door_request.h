#ifndef RECVX_DOOR_REQUEST_H
#define RECVX_DOOR_REQUEST_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Host scalar values, not a DOOR_WORK/SYS_WORK disk overlay. */
typedef struct RecvxDoorRequest {
    uint32_t attributes;
    uint8_t stage, room, position, type;
} RecvxDoorRequest;
typedef struct RecvxDoorRequestState {
    uint32_t special, player_status, callback, state, game, point;
    uint8_t demo_mode;
    RecvxDoorRequest request;
} RecvxDoorRequestState;
/* room.c::bhSetDoorDemo. No allocation, resources, tasks, clock or device.
 * Event bhSetDoorCall uses this immediate departure prefix. */
int recvx_door_request_apply(RecvxDoorRequestState *state, const RecvxDoorRequest *request);
/* hitchk.c::bhCheckExmAtari case0. Room scripts retain admission/lock ownership;
 * this interaction prefix does not start bhSetDoorDemo or disable Pad. */
int recvx_door_interaction_apply(RecvxDoorRequestState *state, const RecvxDoorRequest *request);
#ifdef __cplusplus
}
#endif
#endif
