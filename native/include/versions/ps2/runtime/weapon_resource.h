#pragma once
#include "versions/ps2/runtime/room_resource.h"
#include "versions/ps2/runtime/model_textures.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef RecvxModelTexture RecvxWeaponTexture;

typedef struct RecvxWeaponHand
{
    RecvxMldBlockView model;
    /* Independent immutable bytes so a zero section can carry the hand forward. */
    unsigned char *model_data;
    /* Writable material stream; source/model/motion input stays immutable. */
    unsigned char *material_data;
    RecvxRoomObjectPose *pose;
    RecvxRoomObjectWork *work;
    /* Mutable source objP evalflags; one owner for Event and presentation. */
    RecvxRoomNodeFlags node_flags;
    RecvxRoomGeometry *geometry; /* One entry per model node, including empty nodes. */
    RecvxWeaponTexture *textures;
    uint32_t texture_count, texture_bytes;
    uint32_t model_offset, texture_offset;
} RecvxWeaponHand;

/* Immutable owned source bytes plus independent mutable CPU state. This is
 * a resource conversion, not bhSetWeapon/player installation or GPU upload.
 * Zero-sized source components remain absent: their caller must retain the
 * prior source component rather than treating absence as a reset request. */
typedef struct RecvxWeaponResource
{
    unsigned char *data;
    size_t size;
    RecvxWeaponHand hands[2];
    RecvxRoomMotionBank motion;
    uint32_t motion_offset, motion_bytes;
    unsigned char *shared_motion_data; /* When set, motion_offset addresses these bytes. */
    RecvxWeaponTexture scope_atlas;
} RecvxWeaponResource;

/* On failure *output is untouched. Must pass a null output slot; release an
 * existing resource only after a successful replacement has been installed. */
int recvx_weapon_resource_create(const unsigned char *data, size_t size,
    RecvxWeaponResource **output, char *error, size_t error_size);
/* Fill Steve's empty weapon components from the same disc. The Magnum and
 * MR7 take the original motion (and MR7 scope), while weapon 20 takes the
 * donor's right-hand model and textures. Consumes donor bytes on success. */
int recvx_weapon_resource_fill_steve(RecvxWeaponResource *resource,
    unsigned char *data, size_t size, unsigned weapon, char *error, size_t error_size);
void recvx_weapon_resource_destroy(RecvxWeaponResource *resource);

#ifdef __cplusplus
}
#endif
