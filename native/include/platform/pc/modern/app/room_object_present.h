#pragma once
#include "platform/pc/modern/renderer/d3d11/quad.h"
#include "versions/ps2/runtime/monitor.h"
#include <memory>
#include <cstring>
#include <vector>
#include "versions/ps2/runtime/actor_graph_room_api.h"
#include "versions/ps2/runtime/weapon_resource.h"

// Freeze the same local-player fade for body and separately submitted wearables.
void recvx_native_player_fade(recvx::RoomFog &material,const RecvxMonitorDrawViewContext &view,
    const RecvxRoomCameraView &camera,const recvx::QuadRenderer &renderer);

struct RecvxHeadCutSegment;
struct RecvxLegMaterial {
    std::vector<recvx::RoomVertex> vertices;
    recvx::TextureLease texture;
};
bool recvx_native_leg_present(recvx::QuadRenderer &renderer,const RecvxRoomCameraView &camera,
    const recvx::RoomFog &fog,const RecvxRoomFogState *fog_state,const RecvxLegGoreView &view,
    std::vector<RecvxHeadCutSegment> *seams,std::vector<RecvxLegMaterial> *pieces);
bool recvx_native_leg_cached(uint64_t room,const RecvxLegGoreView &view,unsigned side);
bool recvx_native_axe_preview(recvx::QuadRenderer &renderer,const RecvxItemDisplayCamera &camera,
    const float *projection,const recvx::RoomLighting &lighting,const recvx::RoomScissor &scissor);
bool recvx_native_axe(recvx::QuadRenderer &renderer,const RecvxRoomCameraView &camera,
    const recvx::RoomFog &fog,const RecvxRoomFogState *fog_state,const float *matrix,const float *ground);
bool recvx_native_spotter_smoke(recvx::QuadRenderer &renderer,const RecvxRoomCameraView &camera,
    const recvx::RoomFog &fog,const RecvxRoomFogState *fog_state,const float origin[3],unsigned age);
bool recvx_native_ground_remains(recvx::QuadRenderer &renderer,const RecvxRoomCameraView &camera,
    const recvx::RoomFog &fog,const RecvxRoomFogState *fog_state,const RecvxRoomRuntimeView *room);
void recvx_native_ground_retire(uint64_t room);
bool recvx_native_neck_present(recvx::QuadRenderer &renderer,const RecvxRoomCameraView &camera,
    const recvx::RoomFog &fog,const RecvxRoomFogState *fog_state,
    const std::vector<RecvxHeadCutSegment> &seam,const RecvxActorHeadGoreView &plane);

bool recvx_native_steve_hand_pose(const RecvxSteveFinishView &finish,
    const RecvxRoomEntityState &entity,const RecvxPlayerResource &resource,
    const RecvxWeaponHand &hand,unsigned index,RecvxRoomObjectWork *output);

/* Borrow source-owned pose/state; retain only derived GPU/geometry caches.
 * Main and directed route probes use this same submission path. */
struct RecvxNativeRoomObjectPresenter {
    uint64_t generation=0;
    std::vector<std::unique_ptr<RecvxRoomGeometry>> geometry;
    std::vector<unsigned char> material_bytes; /* Derived cache witness only. */
    unsigned draw_frames=0;
    int32_t previous_yaw=0;
    bool yaw_valid=false;
    uint32_t sampled_camera=UINT32_MAX, sampled_key=UINT32_MAX;
    bool sampled_event_camera=false, camera_sample_valid=false;
};

// Only PS2 Simple/SimpleMulti use SingleMain normal rejection.
// Easy/EasyMulti retain both sides, independently of the SYS auxiliary flag.
void recvx_native_room_single_faces(std::vector<recvx::RoomVertex> &triangles,
    std::vector<uint16_t> &indices,const float view[16],uint8_t strip_flags,bool simple);
// light.c bhSetHalfLight in single-light mode, projected to world normals.
bool recvx_native_half_single_lighting(const RecvxRoomCameraView &camera, recvx::RoomLighting &lighting);
// screen.c auxiliary Easy/Simple single light, projected to world normals.
bool recvx_native_auxiliary_lighting(unsigned stage, const RecvxRoomCameraView &camera,
    recvx::RoomLighting &lighting);
bool recvx_native_material_lighting(const RecvxMonitorLightFrame &frame,
    const RecvxRoomStateView &room, uint32_t ambient_material, unsigned ambient_slot,
    float intensity, recvx::RoomLighting &lighting, bool character_shadows = false);
/* njCnkCs uses DifAmb for every even low attribute, Ignore for odd.
 * UVH keeps its existing supported DifAmb profile; specular profiles differ. */
inline bool recvx_native_material_uses_lighting(unsigned primitive, unsigned flags)
{
    return primitive == 0x40u ? (flags & 1u) == 0u : (flags & 7u) == 2u;
}
bool recvx_native_room_object_present(recvx::QuadRenderer &renderer, RecvxNativeRoomObjectPresenter &owner,
    const RecvxRoomResourceView &room, const RecvxRoomCameraView &camera,
    const recvx::RoomFog &fog, unsigned index=4, bool item=false, unsigned stored_group=3, bool general_purpose_water=false);
/* One synchronous draw after the actor snapshot is closed. */
namespace recvx::story_cast { struct Look; }
struct RecvxCinematicHeadView {
    unsigned slot, id;
    const RecvxRoomObjectWork *work;
    const RecvxRoomEntityState *entity;
    float scale = 1.0f;
    recvx::story_cast::Look *npc = nullptr;
    const RecvxRoomObjectPose *pose = nullptr;
    unsigned record = UINT32_MAX;
};

/* Installed body/ponytail submission, shared by production and route probes. */
bool recvx_native_player_model_present(recvx::QuadRenderer &renderer,
    const RecvxRoomCameraView &camera, const recvx::RoomFog &fog,
    const RecvxRoomFogState *fog_state, unsigned model_index=0, bool stored=false, unsigned egg_slot=UINT32_MAX,
    const RecvxCinematicHeadView *cinematic_head=nullptr);

/* Derived CNK cache, retired on room generation changes. Source actors may
 * edit material bytes in their private MLD copies: compare the complete model
 * before reuse and invalidate only that model when its content changes.
 * checked_model is a call-local witness for one synchronous model walk. Start
 * it at null for every walk; no source material writer/cache insertion may
 * intervene. It must never survive a draw, model switch or room retirement. */
struct RecvxNativeRoomGeometryCache {
    struct Model {
        RecvxMldBlockView view{};
        std::vector<unsigned char> bytes;
        std::vector<std::unique_ptr<RecvxRoomGeometry>> nodes;
    };
    uint64_t generation=0;
    uint64_t hits=0, misses=0;
    std::vector<Model> models;
    const RecvxRoomGeometry *get(uint64_t current, const RecvxRoomResourceView &view,
        unsigned node, char *error, size_t error_size, Model *&checked_model);
    // Independent/preview callers retain strict per-call content validation.
    const RecvxRoomGeometry *get(uint64_t current, const RecvxRoomResourceView &view,
        unsigned node, char *error, size_t error_size) {
        Model *checked_model=nullptr;
        return get(current,view,node,error,error_size,checked_model);
    }
};
