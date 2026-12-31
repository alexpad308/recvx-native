#pragma once
#include "platform/pc/modern/renderer/d3d11/quad.h"
#include "versions/ps2/runtime/monitor.h"
#include "versions/ps2/runtime/crane_draw_host.h"
#include "platform/pc/modern/app/cnk_packet_present.h"
#include <array>
#include <vector>

/* GPU cache entries hold immutable device resources as well as source identity.
 * Room retirement drops both scratch bindings and leases before CPU/source release.
 * This owner never advances source effects or consumes the shared RNG. */
struct RecvxNativeRoomEffectPresenter {
    struct Texture {
        uint32_t stream, slot;
        recvx::TextureLease lease;
    };
    recvx::QuadRenderer *renderer = nullptr;
    /* Stable session binding; derived frame retirement must preserve it. */
    int (*capture_models)(void *,const RecvxMonitorDrawViewContext &,unsigned,
        std::vector<RecvxNativeCnkModelSnapshot> &)=nullptr;
    void *capture_context=nullptr;
#ifndef RECVX_DISTRIBUTION
    bool trace_effect_geometry=false;
    uint64_t trace_view=0, trace_generation=0;
    unsigned trace_mask=0;
#endif
    uint64_t generation = 0;
    unsigned texture_count = 0;
    std::array<Texture, recvx::QuadRenderer::room_effect_texture_capacity> textures{};
    std::vector<recvx::RoomVertex> vertices;
    std::vector<uint16_t> indices;
    std::vector<recvx::LineVertex> lines;
    unsigned submitted_batches = 0;
    // Derived intro and RM5500 art is visible only to the 2D sprite submitters.
    // The resident stream and all model/3D leases retain the original pixels.
    struct Plate { uint64_t generation; Texture texture; recvx::TextureLease desk; };
    std::vector<Plate> plates;
    uint64_t sprite_generation = 0;
    std::array<Texture, recvx::QuadRenderer::effect_texture_capacity> sprites{};
    std::array<bool, recvx::QuadRenderer::effect_texture_capacity> sprite_valid{};
    struct FrameCommand3D {
        RecvxEffect3DDraw draw{};
        uint64_t token=0;
        unsigned family=0, queue=0, source_slot=0;
    };
    struct FrameCommand2D {
        RecvxEffect2DDraw draw{};
        uint64_t token=0;
        unsigned queue=0, source_slot=0;
    };
    struct FrameCommandCrane {
        RecvxCraneDrawPacket draw{};
        uint64_t token=0;
        unsigned queue=0,source_slot=0;
    };
    enum class FrameState { Empty, Building, Published, Presenting, Consumed, Discarded, Failed };
    struct FrameBundle {
        RecvxMonitorDrawViewContext view{};
        recvx::SceneProjectionSample sample{};
        std::vector<Texture> leases;
        std::vector<FrameCommand3D> draws3d;
        std::vector<FrameCommand2D> draws2d;
        std::vector<FrameCommandCrane> draws_crane;
        FrameState state=FrameState::Empty;
        unsigned model_capture_phase=0,model_present_phase=0;
        std::vector<RecvxNativeCnkModelSnapshot> models[2];
        unsigned present_phase=0;
    } frame,mirror;
    bool mirror_building=false,mirror_presenting=false;
    struct FullHeatFrame {
        RecvxMonitorDrawViewContext view{};
        RecvxMonitorFullHeatSnapshot snapshot{};
        recvx::SourceCaptureLease capture;
        FrameState state=FrameState::Empty;
        bool heat_started=false,heat_completed=false;
    } full_heat;
};
/* Shared publication/retirement gate for initial entry and every Title reopen. */
int recvx_native_room_effect_textures(void *context,uint64_t generation,
    uint32_t stream,const RecvxModelTexture *textures,unsigned count);
bool recvx_native_room_effect_retire(RecvxNativeRoomEffectPresenter &owner,
    uint64_t generation);
bool recvx_native_screen_cut_present(recvx::QuadRenderer &renderer,
    const RecvxRoomResourceView &room,const RecvxRoomCameraView &camera);
bool recvx_native_screen_surface_present(recvx::QuadRenderer &renderer,
    const RecvxEffectInstance &surface,const RecvxRoomCameraView &camera,bool depth_write);
bool recvx_native_screen_heat_present(recvx::QuadRenderer &renderer,
    const RecvxScreenEffects &state, float depth_a, float depth_b);
/* Full snapshot admission happens before clear/capture. A consumed identity
 * returns Deferred; every admitted exit must finish, including failures. */
int recvx_native_full_heat_scene(RecvxNativeRoomEffectPresenter &owner,
    const RecvxMonitorDrawViewContext &view, RecvxMonitorFullHeatSnapshot &snapshot);
bool recvx_native_full_heat_finish_present(RecvxNativeRoomEffectPresenter &owner, bool accepted);
bool recvx_native_screen_heat_present(RecvxNativeRoomEffectPresenter &owner,
    const RecvxMonitorFullHeatSnapshot &snapshot, const recvx::SceneProjectionSample &sample);
bool recvx_native_room_effect_present(RecvxNativeRoomEffectPresenter &owner,
    uint64_t generation, const RecvxEffect3DDraw *draws, unsigned count,
    const RecvxRoomCameraView &camera);
bool recvx_native_room_effect_2d_present(RecvxNativeRoomEffectPresenter &owner,
    uint64_t generation, const RecvxEffect2DDraw *draws, unsigned count);
/* Source phase callbacks hold only derived commands and immutable leases.
 * Scene returns 1 ready, 0 discarded/not ready, -1 retained failure. On 1,
 * every exit must call finish_present; 3D and 2D may each submit only once. */
bool recvx_native_room_effect_frame_bind(RecvxNativeRoomEffectPresenter &owner);
int recvx_native_room_effect_frame_scene(RecvxNativeRoomEffectPresenter &owner,
    RecvxMonitorDrawViewContext &view, recvx::SceneProjectionSample &sample);
bool recvx_native_room_effect_frame_present3d(RecvxNativeRoomEffectPresenter &owner);
bool recvx_native_room_effect_frame_present2d(RecvxNativeRoomEffectPresenter &owner);
bool recvx_native_room_effect_frame_finish_present(RecvxNativeRoomEffectPresenter &owner,
    bool accepted);

/* Frozen whole-model submission; no source/controller/skin work is repeated. */
bool recvx_native_room_model_frame_present(RecvxNativeRoomEffectPresenter &owner,unsigned phase);
bool recvx_native_room_mirror_frame_present(RecvxNativeRoomEffectPresenter &owner);
