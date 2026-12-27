#ifndef RECVX_EVENT_ROOM_MOTION_H
#define RECVX_EVENT_ROOM_MOTION_H
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct RecvxEventRoomMotionState {
    uint32_t motion, motion_mode, hokan_count;
    int32_t add, hokan_rate, frame, counter0, counter1, counter2;
    uint8_t mode[4];
} RecvxEventRoomMotionState;
/* Non-ID1 Common_controll selector24/34 control1/service1 scalar prefix.
 * Caller binds the room bank. Common34 retains its authored 16.16 start
 * frame; service1 leaves motion sampling, pose and model work unchanged. */
int recvx_event_room_motion_prepare(uint16_t actor_id, const uint8_t *instruction,
    size_t size, const RecvxEventRoomMotionState *state, RecvxEventRoomMotionState *output);
/* Common25/control0/service0/1 scalar preparation. The caller retains the clip,
 * binds the player bank and publishes the source prefix before service0 calls.
 * Service1 leaves motion/model/link evaluation to the ordinary player tick.
 * Unsupported control/services return1; malformed input returns-1. */
int recvx_event_player_motion_prepare(const uint8_t *instruction, size_t size,
    const RecvxEventRoomMotionState *state, RecvxEventRoomMotionState *output);
/* Common24/control0/service1 player scalar preparation. Common24 uses the
 * room motion table's rate and preserves the source player mtn_md bits; the
 * control-0 branch adds bit 3 as authored, and service1 performs no
 * model/link call. */
int recvx_event_player_common24_motion_prepare(const uint8_t *instruction,
    size_t size, const RecvxEventRoomMotionState *state,
    RecvxEventRoomMotionState *output);
/* Shared Common24/34 control0, service0/1 scalar prefix. Caller binds rmthp,
 * publishes the prefix before optional service0 motion/model/link calls.
 * Common34 consumes ten bytes and retains its authored initial frame. */
int recvx_event_player_common_motion_prepare(const uint8_t *instruction,
    size_t size, const RecvxEventRoomMotionState *state,
    RecvxEventRoomMotionState *output);
#ifdef __cplusplus
}
#endif
#endif
