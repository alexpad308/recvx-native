#pragma once
#include "versions/ps2/runtime/room_resource.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Source geometry uses finite signed height offsets, including enemy joints
 * below their root. Player body/probe admission remains nonnegative.
 * bhCheckWallEx type0/1 geometry, without push-object side effects.
 * Push-active status/attributes remain REQUIRED. Other types require their
 * own source response. Output and hit remain unchanged on failure. */
int recvx_player_wall_rectangle(const RecvxRoomCollisionRecord *wall,
    uint32_t flags, uint32_t status, int8_t floor, float room_height,
    const float previous[3], const float candidate[3], float radius,
    float height, float output[3], int *hit);
/* Geometry-only type2/3 cylinder. Attr0x40 effects need the pair callback below. */
int recvx_player_wall_cylinder(const RecvxRoomCollisionRecord *wall,
    uint32_t flags, uint32_t status, int8_t floor, float room_height,
    const float candidate[3], float radius, float height, float output[3], int *hit);
int recvx_player_wall_height_crossing(const RecvxRoomCollisionRecord *wall,
    uint32_t flags, int8_t floor, float room_height, const float previous[3],
    const float candidate[3], float radius, float height, float output[3], int *hit);
/* bhCheckBox corner mask; signed dimensions are preserved for triangle edges. */
int recvx_player_collision_box(const RecvxRoomCollisionRecord *box, float room_height,
    const float candidate[3], float radius, float height, uint32_t corner_mask,
    float output[3], int *hit);
/* Geometry predicate only: no wall gates, response or actor side effects. */
int recvx_player_collision_triangle_contains(const RecvxRoomCollisionRecord *wall,
    float room_height, const float candidate[3], float radius, float height, int *hit);
/* Type4/5 ordered diagonal/edge response; hit is the source branch count (0..2). */
int recvx_player_wall_triangle(const RecvxRoomCollisionRecord *wall,
    uint32_t flags, uint32_t status, int8_t floor, float room_height,
    const float candidate[3], float radius, float height, float output[3], int *hit);
typedef struct RecvxPlayerCollisionState {
    uint32_t flags, status;
    int32_t push_count;
    int8_t floor;
    int (*cylinder_effect)(void *context, const RecvxRoomCollisionRecord *wall,
        const float candidate[3], uint32_t *flags);
    void *effect_context;
} RecvxPlayerCollisionState;
/* Ordered static+dynamic walls; unresolved push/step-limit services return REQUIRED.
 * Ground table uses floor+2. Scalar outputs publish together; an attached
 * original cylinder callback retains its earlier source side effects on failure. */
int recvx_player_collision_step(const RecvxRoomCollisionRecord *walls, size_t wall_count,
    const RecvxRoomCollisionRecord *dynamic_walls, size_t dynamic_count,
    float room_height, const float *ground, size_t ground_count,
    const RecvxPlayerCollisionState *state, const float previous[3],
    const float candidate[3], float radius, float height,
    RecvxPlayerCollisionState *output_state, float output[3], int *hit);
/* Same source wall response with a signed animated-joint height. Missing
 * push/step-limit services and invalid owners still reject before publication. */
int recvx_actor_collision_step(const RecvxRoomCollisionRecord *walls, size_t wall_count,
    const RecvxRoomCollisionRecord *dynamic_walls, size_t dynamic_count,
    float room_height, const float *ground, size_t ground_count,
    const RecvxPlayerCollisionState *state, const float previous[3],
    const float candidate[3], float radius, float height,
    RecvxPlayerCollisionState *output_state, float output[3], int *hit);
typedef struct RecvxPlayerCollisionProbe {
    float radius_current, radius_target;
    float previous_probe[3], probe[3], stop_position[3], forward_position[3];
    uint8_t mode0;
} RecvxPlayerCollisionProbe;
/* bhControlPlayer forward probe then body wall phase. Geometry outputs are
 * staged; original cylinder callback writes are not rolled back. */
int recvx_player_collision_pair(const RecvxRoomCollisionRecord *walls, size_t wall_count,
    const RecvxRoomCollisionRecord *dynamic_walls, size_t dynamic_count,
    float room_height, const float *ground, size_t ground_count,
    RecvxPlayerCollisionState *state, RecvxPlayerCollisionProbe *probe,
    const float previous[3], const float candidate[3], int32_t angle_y,
    float radius, float height, float output[3], char *error, size_t error_size);
/* bhCheckFloorSound ordered material selection; inclusive xz edges. */
int recvx_player_floor_sound(const RecvxRoomCollisionRecord *floors, size_t count,
    const RecvxRoomCollisionRecord *dynamic_floors, size_t dynamic_count,
    uint32_t status, int8_t floor, float x, float z, int *sound);
/* bhCheckDansaAtari: first matching static/dynamic misc index, SIZE_MAX if absent. */
int recvx_player_step_region(const RecvxRoomCollisionRecord *misc, size_t count,
    const RecvxRoomCollisionRecord *dynamic_misc, size_t dynamic_count,
    int8_t floor, float x, float z, size_t *index);
/* bhCheckFloorP trailing five-point step flag scan, without other floor effects. */
int recvx_player_step_status(const RecvxRoomCollisionRecord *misc, size_t count,
    const RecvxRoomCollisionRecord *dynamic_misc, size_t dynamic_count,
    int8_t floor, float x, float z, float radius, uint32_t *status);
typedef struct RecvxPlayerFloorState {
    uint32_t flags, status, flags2, callback_flags;
    int32_t floor_index, sound, foot_effect;
} RecvxPlayerFloorState;
int recvx_player_floor_control(const RecvxRoomCollisionView *static_records,
    const RecvxRoomCollisionView *dynamic_records, int8_t floor,
    const float position[3], int32_t angle_y, float radius,
    float forward_x, float forward_z, float radius_current, RecvxPlayerFloorState *state);
/* Source continuous callers retain writes reached before a later refusal.
 * Same generated body; the ordinary public API above remains atomic. */
int recvx_player_floor_control_prefix(const RecvxRoomCollisionView *static_records,
    const RecvxRoomCollisionView *dynamic_records, int8_t floor,
    const float position[3], int32_t angle_y, float radius,
    float forward_x, float forward_z, float radius_current, RecvxPlayerFloorState *state);
#ifdef __cplusplus
}
#endif
