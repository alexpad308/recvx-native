#pragma once
#include "platform/pc/modern/app/door_present.h"
#include "platform/pc/modern/app/typewriter_present.h"
#include "platform/pc/modern/app/room_effect_present.h"
#include "versions/ps2/runtime/title_state.h"

// Retire the concrete PS2 session before reusing the same PC renderer at Title.
bool recvx_native_ps2_title_restart(RecvxDisc *disc, RecvxTitleUpload upload,
    RecvxTitleRelease release, void *context, recvx::QuadRenderer &renderer,
    RecvxNativeDoorPresenter &door, RecvxNativeTypewriterPresenter &typewriter,
    RecvxNativeRoomEffectPresenter &effects);
