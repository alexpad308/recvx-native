#pragma once
#include "platform/pc/modern/renderer/d3d11/quad.h"
#include "versions/ps2/runtime/monitor.h"
#include <vector>
#include <type_traits>
#include "versions/ps2/runtime/actor_graph_room_api.h"

// Blended zombie pieces must be clipped after the original strip has
// supplied its packet key. Retain only the plane and parent triangle mask.
struct RecvxHeadCutSegment { recvx::RoomVertex a,b; };
struct RecvxHeadClip {
    RecvxActorHeadGoreView plane{}, legs[2]{};
    // 0 intact, 1 neck, 2/3 lower leg. Survives deferred strip replay.
    std::vector<uint8_t> mask;
};
struct RecvxHeadClipContext {
    const RecvxHeadClip *clip;
    std::vector<RecvxHeadCutSegment> *segments;
    unsigned *triangles,*removed;
    std::vector<RecvxHeadCutSegment> *leg_edges=nullptr;
    std::vector<recvx::RoomVertex> *detached[2]{};
    unsigned *leg_removed=nullptr;
};
bool recvx_clip_head_triangle(void *opaque,uint32_t offset,const recvx::RoomVertex triangle[3],
    std::vector<recvx::RoomVertex> &output);

/* The caller has already transformed every decoded batch corner to world
 * space, sampled its fog and prepared its one material. Keep the uncompressed
 * decoded triangle order until this helper has recovered each source strip. */
struct RecvxNativeCnkMaterial {
    float color[4] = {1,1,1,1};
    int texture_slot = -1;
    const recvx::RoomFog *fog = nullptr;
    const recvx::RoomLighting *lighting = nullptr;
    const recvx::RoomScissor *scissor = nullptr;
    bool linear = true, depth_write = true, additive = false;
    bool alpha_depth_write = false, trusted = false;
    /* Actual njControl3D flag0x4000 disables textured primitive deferral.
     * The caller supplies its source control value; blend is not that owner. */
    uint32_t source_control_flags = 0;
    // ulDrawGeneralPurposeWater selects direct textured submission with ABE intact.
    bool direct_water = false;
    bool sorted_cards = false; // Optional Wii cutouts with graded edges.
    /* Raw bhPutModel draw_tp: 0/1/2/3 selects Ninja mode1/3/0/2.
     * gm80 preserves the Single/Double choice. Direct Easy map uses0. */
    int32_t source_draw_type = 0;
    bool filter_legacy_only = false;
    bool filter_capture_opaque = false;
    // bhDraw136 supplies constant Ninja strip attributes for the whole draw.
    int source_strip_flags = -1;
    // Easy light is camera-space authored. Retain its semantic owner so a
    // reflected invocation can derive the operand without controlling lights.
    bool camera_light = false;
    unsigned lighting_stage = 0;
    bool camera_half_light = false; // bhSetHalfLight, independent of auxiliary stage tint
};

/* A presentation filter sees one source triangle after source clip/key, with
 * its original batch-relative expanded triangle offset. It may append zero,
 * one or several complete triangles, retaining that packet's key/FIFO entry.
 * Clip fans retain the parent source triangle offset. Return false on refusal.
 * output starts empty for each call; no renderer/source state is advanced. */
using RecvxNativeCnkTriangleFilter = bool (*)(void *context,
    uint32_t original_triangle_offset, const recvx::RoomVertex triangle[3],
    std::vector<recvx::RoomVertex> &output);

/* Owning CPU output for one reached source packet or legacy batch. The
 * immediate sink must consume it before returning: texture_slot names the
 * caller's current scratch binding, not a retained texture lease. Holding a
 * command beyond this call requires an actual texture/address-mode lease. */
struct RecvxNativeCnkCommand {
    enum class Route { Legacy, Source };
    Route route = Route::Legacy;
    std::vector<recvx::RoomVertex> vertices;
    std::vector<uint16_t> indices;
    float projection[16] = {}, color[4] = {1,1,1,1};
    int texture_slot = -1;
    recvx::RoomFog fog{};
    recvx::RoomLighting lighting{};
    recvx::RoomScissor scissor{};
    bool has_fog = false, has_lighting = false, has_scissor = false;
    recvx::QuadRenderer::SourcePacket admission{};
    bool blend = false, linear = true, depth_write = true, additive = false;
    bool alpha_depth_write = false, trusted = false;
};

/* Called synchronously once at each reached emission; false retains earlier
 * source/device submissions. The sink must not retain command references. */
using RecvxNativeCnkCommandSink = bool (*)(void *context,
    const RecvxNativeCnkCommand &command);

/* Full and ordinary invocation IDs remain distinct authoritative fields. */
bool recvx_native_source_ot_identity(const RecvxMonitorDrawViewContext &view,
    recvx::QuadRenderer::SourceDrawScope &scope, uint64_t &draw_serial);

bool recvx_native_cnk_packet_present(recvx::QuadRenderer &renderer,
    const RecvxRoomGeometry &geometry, uint32_t batch_index,
    const recvx::RoomVertex *expanded_corners, uint32_t corner_count,
    const RecvxRoomCameraView &camera,
    const RecvxMonitorDrawViewContext &view,
    const RecvxNativeCnkMaterial &material,
    RecvxNativeCnkTriangleFilter filter = nullptr, void *filter_context = nullptr);

/* Pre-CNK owning input. World corners already include the one source skin /
 * morph evaluation, but have not been camera-clipped, lit or source-keyed.
 * Material pointers are rebound only inside synchronous pure submission. */
struct RecvxNativeCnkBatchSnapshot {
    using Batch = std::remove_reference_t<decltype(RecvxRoomGeometry::batches[0])>;
    Batch batch{};
    std::vector<RecvxRoomStrip> strips;
    std::vector<recvx::RoomVertex> corners;
    // 导入网格按原始三角形顺序封存。每次回放从这一份索引独立排序。
    std::vector<uint16_t> model_indices;
    RecvxNativeCnkMaterial material{};
    recvx::RoomFog fog{};
    recvx::RoomLighting lighting{};
    recvx::RoomScissor scissor{};
    recvx::TextureLease texture;
    bool has_fog=false,has_lighting=false,has_scissor=false;
    // Native legacy Single filter is view-dependent, not an escaped callback.
    bool legacy_single=false;
    bool derived_opaque=false;
    RecvxHeadClip head_clip;
};
struct RecvxNativeCnkIndexedBatch {
    static constexpr uint32_t max_card_indices=6144u;
    bool prepare(uint32_t vertex_count,const uint16_t *indices,uint32_t count);
    bool present(recvx::QuadRenderer &renderer,const std::vector<recvx::RoomVertex> &points,
        const RecvxRoomCameraView &camera,const RecvxMonitorDrawViewContext &view,
        const RecvxNativeCnkMaterial &material) const;
private:
    std::vector<uint16_t> source_vertices,local_indices;
};
struct RecvxNativeCnkModelSnapshot {
    uint64_t motion_identity=0;
    uint32_t model_flags=0;
    bool cnk=false;
    bool shadow_caster=false,has_anchor=false,has_posed_anchor=false;
    uint64_t shadow_group=0;
    uint64_t mirror_serial=0;
    uint32_t mirror_ordinal=0;
    float anchor[3]={},posed_anchor[3]={};
    std::vector<RecvxNativeCnkBatchSnapshot> batches;
};
// Capture rejects unowned callbacks; caller must materialize them or supply
// an owned representation. Neither successful nor failed capture draws GPU.
bool recvx_native_cnk_batch_capture(recvx::QuadRenderer &renderer,
    const RecvxRoomGeometry &geometry,uint32_t batch_index,
    const recvx::RoomVertex *corners,uint32_t count,
    const RecvxNativeCnkMaterial &material,bool legacy_single,
    RecvxNativeCnkBatchSnapshot &output);
// Both normal and reflected draws consume the same input. Camera fog / CNK
// clipping, sidedness, lighting and OT key are recalculated per invocation.
bool recvx_native_cnk_batch_submit(recvx::QuadRenderer &renderer,
    const RecvxNativeCnkBatchSnapshot &snapshot,const RecvxRoomCameraView &camera,
    const RecvxMonitorDrawViewContext &view);

// These scopes only record while the pre-tail callback owns capture. Outside
// that callback every existing presenter keeps its synchronous behavior.
class RecvxNativeCnkCaptureScope {
    void *previous=nullptr;
    bool failed=false;
    std::vector<RecvxNativeCnkModelSnapshot> &models;
    friend class RecvxNativeCnkModelScope;
    friend struct RecvxNativeCnkIndexedBatch;
public:
    explicit RecvxNativeCnkCaptureScope(std::vector<RecvxNativeCnkModelSnapshot> &output);
    ~RecvxNativeCnkCaptureScope();
    RecvxNativeCnkCaptureScope(const RecvxNativeCnkCaptureScope &)=delete;
    RecvxNativeCnkCaptureScope &operator=(const RecvxNativeCnkCaptureScope &)=delete;
    bool complete() const;
    static bool active();
    static bool record(recvx::QuadRenderer &,const RecvxRoomGeometry &,uint32_t,
        const recvx::RoomVertex *,uint32_t,const RecvxNativeCnkMaterial &,
        RecvxNativeCnkTriangleFilter,void *);
};
class RecvxNativeCnkModelScope {
    RecvxNativeCnkCaptureScope *owner=nullptr;
    bool finished=false;
public:
    RecvxNativeCnkModelScope(uint64_t motion_identity,uint32_t model_flags,bool cnk,
        bool shadow_caster=false,uint64_t shadow_group=0,
        const float *anchor=nullptr,const float *posed_anchor=nullptr);
    ~RecvxNativeCnkModelScope();
    RecvxNativeCnkModelScope(const RecvxNativeCnkModelScope &)=delete;
    RecvxNativeCnkModelScope &operator=(const RecvxNativeCnkModelScope &)=delete;
    bool finish();
};
