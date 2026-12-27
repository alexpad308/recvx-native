#ifndef RECVX_DOOR_RESOURCE_H
#define RECVX_DOOR_RESOURCE_H
#include "versions/ps2/runtime/door_motion.h"
#include "versions/ps2/runtime/model_textures.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct RecvxDoorResource {
    unsigned char *data;
    size_t size;
    uint64_t generation;
    RecvxMldBlockView model;
    RecvxRoomObjectPose *pose;
    RecvxRoomObjectWork *work;
    RecvxRoomGeometry *geometry;
    float draw_scale[256][3]; /* Immutable authored leaf scale. */
    RecvxModelTexture *textures;
    uint32_t texture_count, sound_bank;
    /* Accepted model flags; per-frame procedures only borrow a scalar projection. */
    uint32_t eval_flags[256];
    uint32_t model_source[256];
    RecvxDoorParameters parameters;
} RecvxDoorResource;
int recvx_door_resource_create(const unsigned char *data,size_t size,uint32_t attributes,
    RecvxDoorResource **output,char *error,size_t error_size);
void recvx_door_resource_destroy(RecvxDoorResource *resource);
/* Admitted ordinary/gate/leaf model. Stages scalar state, flags and model tree
   together; root is supplied by the draw owner, not a camera approximation. */
int recvx_door_resource_tick(RecvxDoorResource *resource, RecvxDoorProcedures *state,
    const float root[16], char *error, size_t error_size);
typedef struct RecvxDoorFrame {
    RecvxDoorProcedures procedures;
    RecvxRoomObjectPose pose[256];
    RecvxRoomObjectWork work[256];
    /* Prepared flags consumed by this frame before the resource accepts commit. */
    uint32_t eval_flags[256];
    /* Prepared original model aliases; transforms remain those of each node. */
    uint32_t model_source[256];
    RecvxRoomCameraView camera;
    uint32_t entry_status;
    unsigned draw_model;
    RecvxDoorFadeDraw fade_draw;
    unsigned puru_sound_number, puru_vibration_number, puru_vibration_requests;
    uint32_t object_count;
} RecvxDoorFrame;
/* One source-speed1 pass, staged without changing resource/state/output on
   rejection. LightProc1 uses initial ambient offset0 and point rate1.
   The caller accepts presentation and ordered audio before committing it. */
int recvx_door_frame_prepare(const RecvxDoorResource *resource,
    const RecvxDoorProcedures *state, RecvxDoorFrame *output,
    char *error, size_t error_size);
void recvx_door_frame_commit(RecvxDoorResource *resource,
    RecvxDoorProcedures *state, const RecvxDoorFrame *frame);
/* Isolated bounded continuation to FadeProc1's closing edge. No presentation,
   audio, vibration or production state writes. Zero list means no authored cue
   (or that the closing edge has already been consumed). */
int recvx_door_skip_close_prepare(const RecvxDoorResource *resource,
    const RecvxDoorProcedures *state, uint32_t *list);
#ifdef __cplusplus
}
#endif
#endif
