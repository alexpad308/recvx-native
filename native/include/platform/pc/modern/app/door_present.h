#pragma once
#include "platform/pc/modern/renderer/d3d11/quad.h"
#include "versions/ps2/runtime/door_resource.h"

/* The PC owner caches one immutable texture generation. It owns no source
 * timing or audio state; acceptance is offscreen submission, not scanout. */
struct RecvxNativeDoorPresenter {
    recvx::QuadRenderer *renderer = nullptr;
    uint64_t generation = 0;
};
int recvx_native_door_present(void *context, const RecvxDoorResource *resource,
    const RecvxDoorFrame *frame);
int recvx_native_door_blackout(void *context);
