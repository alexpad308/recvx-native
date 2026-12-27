#include "platform/pc/modern/app/ps2_title_restart.h"
#include "platform/pc/modern/app/model_texture_backend.h"
#include "versions/ps2/runtime/monitor.h"
#include "versions/ps2/runtime/title_state_host.h"
#include "versions/ps2/runtime/card_query.h"
#include "versions/ps2/runtime/save_store.h"
#ifdef RECVX_MOVIE_DECODER
#include "versions/ps2/content/movie_runtime.h"
#endif

bool recvx_native_ps2_title_restart(RecvxDisc *disc, RecvxTitleUpload upload,
    RecvxTitleRelease release, void *context, recvx::QuadRenderer &renderer,
    RecvxNativeDoorPresenter &door, RecvxNativeTypewriterPresenter &typewriter,
    RecvxNativeRoomEffectPresenter &effects)
{
    if (!disc || !upload || !release || door.renderer!=&renderer || typewriter.renderer!=&renderer ||
        effects.renderer!=&renderer)
        return false;
#ifdef RECVX_MOVIE_DECODER
    recvx_movie_runtime_bind_present(nullptr,nullptr);
#endif
    recvx_title_vibration_stop();
    recvx_title_state_close();
    if (!recvx_native_typewriter_present(&typewriter,nullptr,nullptr) ||
        recvx_native_door_present(&door,nullptr,nullptr)) return false;
    for (unsigned slot=0; slot<recvx::QuadRenderer::texture_slots; ++slot)
        if (!renderer.release_texture(slot)) return false;
    const bool opened=recvx_title_state_open(disc,upload,release,context) &&
        recvx_monitor_bind_door_present(recvx_native_door_present,&door) &&
        recvx_monitor_bind_room_model_textures(recvx_native_room_effect_textures,&effects) &&
        recvx_native_room_effect_frame_bind(effects) &&
        recvx_monitor_bind_model_textures(recvx_native_model_textures,&renderer) &&
        recvx_monitor_bind_palette(recvx_native_palette,&renderer) &&
        recvx_monitor_bind_room_restore(recvx_native_room_restore,&renderer);
    if (!opened) recvx_title_state_close();
    if (!opened) return false;
    // A first save may have created the directory since the initial Title scan.
    if (!recvx_card_mount_native_default()) {
        recvx_title_state_close();return false;
    }
    return true;
}
