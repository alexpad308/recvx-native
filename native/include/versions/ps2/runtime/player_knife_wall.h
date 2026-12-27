#pragma once
#include "versions/ps2/runtime/room_resource.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct RecvxPlayerKnifeWallHit {
    float point[3], length;
    uint8_t hit, effect_allowed;
} RecvxPlayerKnifeWallHit;

/* Pinned njCollisionCheckBC and its capsule/math dependencies, compiled with
 * explicit host types. Knife line radius is source0.01. No response side effects.
 * Degenerate/unsupported boxes preserve output; console math parity is open. */
int recvx_player_knife_box_capsule(const RecvxRoomCollisionRecord *wall,
    float room_height, const float tip[3], const float grip[3], int *overlap);

/* bhCheckL2Wall rectangular plane phase. The source capsule/box broad phase
 * is a separate required input, not replaced by segment bounds here.
 * CPU preparation only; no sound, effects, recoil or source publication.
 * Unsupported wall shapes and malformed inputs preserve output. */
int recvx_player_knife_wall_rectangle(const RecvxRoomCollisionRecord *wall,
    float room_height, const float tip[3], const float grip[3], int broad_phase,
    uint32_t system_flags, uint32_t camera_cut, RecvxPlayerKnifeWallHit *hit);

/* bhCheckL2Wall type4 diagonal-wall branch. Type5 remains excluded by the
 * source 0x400 knife query gate. CPU preparation only; publication is owned
 * by the outer knife transaction. */
int recvx_player_knife_wall_triangle(const RecvxRoomCollisionRecord *wall,
    float room_height, const float tip[3], const float grip[3],
    uint32_t system_flags, uint32_t camera_cut, RecvxPlayerKnifeWallHit *hit);

typedef struct RecvxPlayerKnifeWallRequest {
    RecvxPlayerKnifeWallHit contact;
    uint32_t index, attributes;
    uint8_t dynamic;
} RecvxPlayerKnifeWallRequest;
/* Source static-then-dynamic rectangular wall scan. Unsupported active shapes
 * reject the whole preparation, including an earlier accepted hit. No device,
 * effect, recoil or source state is committed. No-hit index is UINT32_MAX. */
int recvx_player_knife_wall_scan(const RecvxRoomCollisionRecord *walls, size_t count,
    const RecvxRoomCollisionRecord *dynamic_walls, size_t dynamic_count,
    float room_height, const float tip[3], const float grip[3],
    uint32_t system_flags, uint32_t camera_cut, RecvxPlayerKnifeWallRequest *request);

#ifdef __cplusplus
}
#endif
