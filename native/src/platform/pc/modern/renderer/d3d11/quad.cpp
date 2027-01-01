#include "platform/pc/modern/renderer/d3d11/quad.h"
#include "platform/pc/modern/renderer/d3d11/postprocess_pass.h"
#include "platform/pc/modern/renderer/backend_device.h"
#include "platform/pc/modern/renderer/native_temporal.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3d11.h>
#include <d3d11_1.h>
#include <d3d11sdklayers.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include <chrono>
#include <algorithm>
#include <array>
#include <map>
#include <filesystem>
#include <string>
#include <new>
#include <condition_variable>
#include <deque>
#include <fstream>
#include <mutex>
#include <thread>
#include "host/disc/hash.h"
#include "platform/pc/modern/client_paths.h"
#include "recvx_fsr_shader.h"
#ifdef RECVX_XESS
#include <xess/xess_d3d11.h>
#endif
#ifdef RECVX_NGX
#include <nvsdk_ngx.h>
#include <nvsdk_ngx_helpers.h>
#endif

using Microsoft::WRL::ComPtr;
namespace recvx
{
static bool repeat_dimensions_supported(uint32_t width, uint32_t height, uint8_t address_mode)
{
    if (address_mode != RECVX_TEXTURE_ADDRESS_REPEAT) return true;
    return (width & (width - 1u)) == 0 && (height & (height - 1u)) == 0;
}

// Samples retain this identity, never the renderer or its GPU resources. An
// old sample keeps its token alive, so a replacement Impl cannot reuse it.
struct SceneProjectionOwner {};
struct SceneProjectionTransform {
    float x=1, y=1, zoom=1, shift=0, shift_y=0, depth_scale=1;
    bool framed=false;
};
struct SceneProjectionData {
    std::shared_ptr<const SceneProjectionOwner> owner;
    uint64_t epoch=0, revision=0, frame=0;
    QuadRenderer::SceneProjectionKey key{};
    ID3D11Device *device=nullptr;
    ID3D11Texture2D *scene=nullptr, *depth=nullptr, *composition=nullptr, *composition_depth=nullptr;
    ID3D11RenderTargetView *scene_rtv=nullptr;
    ID3D11DepthStencilView *scene_dsv=nullptr, *composition_dsv=nullptr;
    unsigned logical_width=0, logical_height=0, scene_width=0, scene_height=0;
    unsigned output_width=0, output_height=0;
    TemporalAA temporal=TemporalAA::Off;
    SceneProjectionTransform transform{};
    float jitter[2]={}, jitter_ndc[2]={}, effect_scale[2]={}, effect_shift[2]={};
};
struct SourceCaptureData {
    enum class State { Allocated, Captured, Clearing, Cleared, Failed };
    std::shared_ptr<const SceneProjectionOwner> owner;
    std::shared_ptr<const SceneProjectionData> sample;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11RenderTargetView> rtv;
    ComPtr<ID3D11ShaderResourceView> srv;
    uint64_t generation=0, view_serial=0, full_draw_serial=0;
    unsigned width=0, height=0, rows=0;
    State state=State::Allocated;
    unsigned heat_strips=0;
    bool heat_complete=false;
};
static SceneProjectionTransform scene_projection_transform(float x,float y,
    QuadRenderer::WorldFraming framing)
{
    SceneProjectionTransform transform;transform.x=x;transform.y=y;
    const float strength=x<1.0f?(std::min)(1.0f,(1.0f/x-1.0f)*3.0f):0.0f;
    transform.framed=strength!=0.0f && (framing.zoom!=1.0f || framing.shift_x!=0.0f ||
        framing.shift_y!=0.0f || framing.depth_scale!=1.0f);
    if(transform.framed) {
        transform.zoom=1.0f+(framing.zoom-1.0f)*strength;
        transform.shift=framing.shift_x*strength;
        transform.shift_y=framing.shift_y*strength;
        transform.depth_scale=1.0f+(framing.depth_scale-1.0f)*strength;
    }
    return transform;
}
static void scene_projection_apply(const SceneProjectionTransform &transform,
    const float source[16],float output[16])
{
    const float x=transform.x,y=transform.y;
    if(!transform.framed) {
        for(unsigned row=0;row<4;++row) {
            output[row*4]=source[row*4]*x;output[row*4+1]=source[row*4+1]*y;
            output[row*4+2]=source[row*4+2];output[row*4+3]=source[row*4+3];
        }
        return;
    }
    const float zoom=transform.zoom,shift=transform.shift;
    for(unsigned row=0;row<4;++row) {
        // Preserve source*x*zoom order; precombining x*zoom changes rounding.
        output[row*4]=source[row*4]*x*zoom+source[row*4+3]*shift;
        output[row*4+1]=source[row*4+1]*y*zoom+source[row*4+3]*transform.shift_y;
        // Reverse Z. Scaling clip Z keeps the far plane (Z=0) fixed.
        output[row*4+2]=source[row*4+2]*transform.depth_scale;output[row*4+3]=source[row*4+3];
    }
}
static void scene_frame_jitter(uint64_t frame,bool temporal,float jitter[2])
{
    auto halton=[](unsigned index,unsigned base) {
        float value=0,fraction=1;while(index) {fraction/=float(base);value+=fraction*float(index%base);index/=base;}return value;
    };
    const unsigned phase=unsigned(frame%32)+1;
    jitter[0]=temporal?halton(phase,2)-0.5f:0;jitter[1]=temporal?halton(phase,3)-0.5f:0;
}
static void scene_jitter_ndc(bool temporal,const float jitter[2],unsigned width,unsigned height,float ndc[2])
{
    ndc[0]=temporal?2*jitter[0]/float(width):0;
    ndc[1]=temporal?-2*jitter[1]/float(height):0;
}
static bool scene_projection_clip(const SceneProjectionTransform &transform,const float ndc[2],
    float scale[2],float shift[2])
{
    const float identity[16]={1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    float display[16];scene_projection_apply(transform,identity,display);
    const float prepared_scale[2]={display[0],display[5]};
    const float prepared_shift[2]={display[12]+ndc[0],display[13]+ndc[1]};
    for(unsigned axis=0;axis<2u;++axis)
        if(!std::isfinite(prepared_scale[axis]) || prepared_scale[axis]<=0.0f ||
           !std::isfinite(prepared_shift[axis]))return false;
    std::copy_n(prepared_scale,2,scale);std::copy_n(prepared_shift,2,shift);return true;
}
static bool same_grade(const PostProcessOptions &a,const PostProcessOptions &b)
{
    if(a.enabled!=b.enabled || a.movies!=b.movies || a.movie_focus!=b.movie_focus || a.lut_path!=b.lut_path)return false;
    for(const auto &parameter:post_parameters)
        if(a.*(parameter.member)!=b.*(parameter.member))return false;
    return true;
}
static bool scene_graphics_options_equal(const GraphicsOptions &a,const GraphicsOptions &b)
{
    if(a.character_shadows!=b.character_shadows || a.texture_filter!=b.texture_filter ||
       a.anisotropy!=b.anisotropy || a.backend!=b.backend ||
       a.internal_width!=b.internal_width || a.internal_height!=b.internal_height ||
       a.internal_scale!=b.internal_scale || a.msaa_samples!=b.msaa_samples ||
       a.fxaa!=b.fxaa || a.temporal!=b.temporal || a.fsr1!=b.fsr1 ||
       a.xess_quality!=b.xess_quality || a.fsr_quality!=b.fsr_quality || a.dlss_quality!=b.dlss_quality ||
       !same_grade(a.post,b.post))return false;
    return true;
}

// 同一视图的尺寸、寻址和原版索引一起构造、借用与销毁，避免多组数组错位。
struct ResidentTexture {
    ComPtr<ID3D11ShaderResourceView> view;
    uint32_t width = 0, height = 0;
    uint8_t address_mode = RECVX_TEXTURE_ADDRESS_CLAMP;
    uint32_t global_index = UINT32_MAX;
};
struct ResidentTextureBatch {
    ComPtr<ID3D11Device> device;
    std::vector<ResidentTexture> entries;
};
static bool resident_texture_view_valid(const ResidentTextureBatch &resident,
    ID3D11Device *device, unsigned local)
{
    if (!device || resident.device.Get() != device || resident.entries.size() > 256u ||
        local >= resident.entries.size()) return false;
    const auto &entry = resident.entries[local];
    return entry.view && entry.width && entry.height && entry.width <= 4096u && entry.height <= 4096u &&
        entry.address_mode <= RECVX_TEXTURE_ADDRESS_REPEAT &&
        repeat_dimensions_supported(entry.width, entry.height, entry.address_mode);
}
bool make_rotated_quad(float center_x, float center_y, float width, float height,
                       float angle_degrees, float u0, float v0, float u1, float v1,
                       const float color[4], RotatedQuad &result)
{
    if (!color || width <= 0 || height <= 0 || !std::isfinite(center_x) ||
        !std::isfinite(center_y) || !std::isfinite(width) || !std::isfinite(height) ||
        !std::isfinite(angle_degrees) || !std::isfinite(u0) || !std::isfinite(v0) ||
        !std::isfinite(u1) || !std::isfinite(v1))
        return false;
    const float radians = angle_degrees * 3.14159265358979323846f / 180.0f;
    const float cosine = std::cos(radians), sine = std::sin(radians);
    const float half_width = width * 0.5f, half_height = height * 0.5f;
    const float corners[4][2] = {{-half_width, -half_height}, {half_width, -half_height},
                                 {half_width, half_height}, {-half_width, half_height}};
    const float texture[4][2] = {{u0, v0}, {u1, v0}, {u1, v1}, {u0, v1}};
    for (unsigned i = 0; i < 4; ++i) {
        result.position[i][0] = center_x + corners[i][0] * cosine - corners[i][1] * sine;
        result.position[i][1] = center_y + corners[i][0] * sine + corners[i][1] * cosine;
        result.uv[i][0] = texture[i][0];
        result.uv[i][1] = texture[i][1];
    }
    for (unsigned i = 0; i < 4; ++i) {
        if (!std::isfinite(color[i]) || color[i] < 0 || color[i] > 1)
            return false;
        result.color[i] = color[i];
    }
    return true;
}

bool make_anchored_quad(float x, float y, float width, float height,
                        float pivot_x, float pivot_y, float angle_degrees,
                        float u0, float v0, float u1, float v1,
                        const float color[4], RotatedQuad &result)
{
    if (!std::isfinite(pivot_x) || !std::isfinite(pivot_y))
        return false;
    const float radians = angle_degrees * 3.14159265358979323846f / 180.0f;
    const float offset_x = width * 0.5f - pivot_x;
    const float offset_y = height * 0.5f - pivot_y;
    return make_rotated_quad(x + offset_x * std::cos(radians) - offset_y * std::sin(radians),
                             y + offset_x * std::sin(radians) + offset_y * std::cos(radians),
                             width, height, angle_degrees, u0, v0, u1, v1, color, result);
}

#include "hd_textures.inc"

struct QuadRenderer::Impl
{
    BackendDevice backend; // Must outlive every API resource and loaded implementation.
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11DeviceContext1> context1;
    ComPtr<ID3D11InfoQueue> messages;
    ComPtr<IDXGISwapChain> swapchain;
    // Native D3D11 keeps logical backbuffer 0 stable across flip Presents.
    // The view owns its resource until resize or swapchain retirement.
    ComPtr<ID3D11RenderTargetView> swapchain_target;
    // D3D11On12 rotates physical images. Retain views per swapchain image,
    // never an acquisition across Present.
    struct WrappedTarget {
        ComPtr<ID3D11Resource> resource;
        ComPtr<ID3D11RenderTargetView> view;
    };
    std::array<WrappedTarget, DXGI_MAX_SWAP_CHAIN_BUFFERS> wrapped_targets;
    void release_swapchain_targets() {
        swapchain_target.Reset();
        for (auto &target : wrapped_targets) {
            target.view.Reset();
            target.resource.Reset();
        }
    }
    const bool *debug_fps = nullptr;
    bool fps_active = false, fps_ready = false;
    unsigned fps_frames = 0;
    PresentStamp present_stamp{};
    double fps_value = 0;
    std::chrono::steady_clock::time_point fps_start;
    HostOverlay host_overlay = nullptr;
    void *host_overlay_context = nullptr;
    bool host_overlay_pass = false;
    bool use_warp=false, use_debug_layer=false, removal_reported=false;
    GraphicsOptions options;
    HdTextures hd;
    enum class ColorBounds : uint8_t { Unchecked, CasterGroup, Batch };
    struct DrawState {
        std::array<float,16> projection; std::array<float,4> color;
        RoomFog fog{}; RoomLighting lighting{}; RoomScissor scissor{};
        bool has_fog=false,has_lighting=false,has_scissor=false;
        bool blend=false,linear=false,depth_write=false,additive=false,alpha_depth_write=false,trusted=false;
        TextureAlphaRange alpha_range=TextureAlphaRange::Byte128;
        SourceBlend source_blend=SourceBlend::Existing;
        int texture_slot=-1; ShadowRole role=ShadowRole::Occluder; uint64_t motion_id=0; unsigned shadow_group=0;
        ComPtr<ID3D11ShaderResourceView> texture;
        uint8_t texture_address_mode=RECVX_TEXTURE_ADDRESS_CLAMP;
        UINT vertex_offset=0,index_offset=0;
        std::array<unsigned,4> constant_records{};
        bool source_ot_color_owned=false, fixed_motion=false;
        ColorBounds color_bounds=ColorBounds::Unchecked;
        unsigned motion_ordinal=0;
    };
    // Frame offsets remain valid across vector growth. Source OT geometry can
    // outlive shadow replay and therefore keeps its own independent snapshot.
    struct PackedDraw : DrawState {
        uint32_t vertex_count=0,index_count=0;
    };
    using ShadowDraw = PackedDraw;
    struct SourceDraw {
        PackedDraw draw;
        SourceInvocation invocation{};
        bool source_2d=false,source_3d=false,custom_2d=false;
        Source2DDomain source_2d_domain=Source2DDomain::OrdinaryUI;
        int32_t next=-1,replay=-1;
        unsigned pane=0;
        bool blast=false;
        float eye_x=0,eye_z=0;
    };
    struct SourceOT {
        bool active=false,failed=false,replaying=false;
        bool has_pane=false,has_blast=false;
        uint64_t generation=0,view_serial=0,draw_serial=0,frame=0;
        SourceDrawScope scope=SourceDrawScope::OrdinaryMain;
        // Temporary borrow of the exact immutable FullMain2D command being
        // replayed. External callers cannot supply a replacement projection.
        const float *replay_2d_projection=nullptr;
        bool replay_custom_2d=false;
        SourceDrawScope replay_scope=SourceDrawScope::OrdinaryMain;
        Source2DDomain replay_2d_domain=Source2DDomain::OrdinaryUI;
        uint32_t source_bytes=0;
        std::shared_ptr<const SceneProjectionData> sample;
        ComPtr<ID3D11RenderTargetView> target;
        ComPtr<ID3D11DepthStencilView> depth;
        unsigned width=0,height=0;
        // One coverage list followed by the original 4096 depth buckets.
        std::array<int32_t,4097> heads{},tails{};
        std::vector<SourceDraw> draws;
        std::vector<RoomVertex> gpu_vertices;
        std::vector<uint16_t> gpu_indices;
        UINT vertex_offset=0,index_offset=0;
        bool geometry_uploaded=false;
    } source_ot;
    struct SourceScene {
        struct Entry { SourceInvocation identity{}; bool closed=false; };
        std::shared_ptr<const SceneProjectionData> sample;
        uint64_t generation=0,view_serial=0,frame=0,mirror_serial=0;
        SourceDrawScope main_scope=SourceDrawScope::OrdinaryMain;
        uint64_t main_serial=0;
        uint32_t next_model=1;
        size_t current=0;
        bool main_flushed=false,final_started=false,final_flushed=false,failed=false;
        std::vector<Entry> invocations;
    } source_scene;
    // Kept across successful flush and explicit discard in the same committed
    // frame. Retirement releases metadata but cannot authorize main replay.
    uint64_t source_scene_last_frame=0,source_mirror_serial=0;
    const SourcePacket *source_packet_pending=nullptr;
    bool fixed_motion=false;
    unsigned fixed_motion_ordinal=0;
    std::vector<ShadowDraw> shadow_draws;
    std::vector<RoomVertex> shadow_gpu_vertices;
    std::vector<uint16_t> shadow_gpu_indices;
    // Pack only the 512-byte records reached by depth/color replay.
    // Each 64KiB page is mapped once, then bound by 256-byte aligned ranges.
    std::vector<ComPtr<ID3D11Buffer>> shadow_constant_pages;
    std::vector<std::array<float,128>> shadow_constant_data;
    bool shadow_constant_stream=false;
    std::array<unsigned,4> shadow_constant_records{};
    unsigned shadow_constant_maps=0,shadow_constant_binds=0,shadow_constant_reuses=0;
    bool shadow_replaying=false,shadow_constants_valid=false;
    // 只在同一段连续回放内复用绑定。深度阶段不发布颜色状态。
    enum class ModifierBinding { Unknown, Disabled, Main, Mirror };
    struct ReplayBindings {
        ModifierBinding modifier = ModifierBinding::Unknown;
        bool valid=false, temporal=false, receives_shadow=false, uses_hd=false;
        ID3D11BlendState *blend=nullptr;
        ID3D11DepthStencilState *depth=nullptr;
        ID3D11ShaderResourceView *texture=nullptr;
        ID3D11SamplerState *sampler=nullptr;
        bool split_valid[2]={};
        bool shadow_bound=false;
        unsigned constant_record=UINT_MAX;
    } replay_bindings;
    UINT shadow_vertex_offset=0,shadow_index_offset=0;
    unsigned shadow_active_groups=0;
    size_t shadow_draw_count=0;
    bool shadow_queue_failed=false;
    size_t shadow_bounded_checks=0, shadow_scalar_checks=0, shadow_reused_vertices=0;
#ifndef RECVX_DISTRIBUTION
    size_t shadow_batch_reused_vertices=0;
#endif
    unsigned shadow_timing_samples=0; double shadow_prepare_ms=0,shadow_depth_ms=0,shadow_replay_ms=0;
    RoomLighting shadow_lights{}; ShadowRole shadow_role=ShadowRole::Occluder;
    bool shadow_collecting=false,shadow_receiving=false,shadow_depth_pass=false;
    float shadow_matrix[16]={}; int shadow_target=-2;
    int shadow_stable_target=-2;
    float shadow_direction[3]={}; float shadow_yaw=0; float shadow_region[4]={};
    float shadow_player[3]={},shadow_lighter[3]={}; bool shadow_has_player=false,shadow_has_lighter=false;
    float shadow_center[3]={}; bool shadow_direction_valid=false,shadow_center_valid=false;
    ShadowDebugInfo shadow_debug{};
    bool shadow_debug_frame_valid=false;
    unsigned shadow_debug_miss_frames=0;
    uint64_t shadow_debug_generation=0;
    unsigned shadow_warmup_frames=0;
    std::chrono::steady_clock::time_point shadow_direction_time{};
    static constexpr unsigned shadow_capacity=3;
    ComPtr<ID3D11Texture2D> shadow_map[shadow_capacity];
    ComPtr<ID3D11DepthStencilView> shadow_dsv[shadow_capacity];
    ComPtr<ID3D11ShaderResourceView> shadow_srv[shadow_capacity];
    ComPtr<ID3D11Buffer> shadow_constants, modifier_constants, modifier_buffer;
    ComPtr<ID3D11ShaderResourceView> modifier_srv;
    std::vector<ModifierVolume> modifier_volumes,mirror_modifier_volumes,modifier_uploaded_volumes;
    // Cache only successful GPU writes, independently of transient bindings.
    std::array<float,4> modifier_uploaded{};
    bool modifier_uploaded_valid=false,modifier_volumes_uploaded_valid=false;
    unsigned modifier_frame_maps=0,modifier_frame_reuses=0;
    ComPtr<ID3D11VertexShader> shadow_vs;
    ComPtr<ID3D11PixelShader> shadow_ps;
    ComPtr<ID3D11InputLayout> shadow_layout;
    ComPtr<ID3D11SamplerState> shadow_sampler;
    ComPtr<ID3D11RasterizerState> shadow_raster;
    ComPtr<ID3D11DepthStencilState> shadow_depth;
    uint64_t shadow_group_id=0;
    struct ShadowGroupState {
        uint64_t id=0; float matrix[16]={}; float region[4]={}; float direction[3]={};
        float center[3]={}; float weight=0; float strength=0, visibility=0; int target=-2; bool valid=false;
        uint64_t stable_source=UINT64_MAX, pending_source=UINT64_MAX;
        std::chrono::steady_clock::time_point direction_time{}, switch_time{};
        float yaw=0; bool direction_valid=false;
        float anchor[3]={}; bool has_anchor=false;
        float posed_anchor[3]={}; bool has_posed_anchor=false;
        float previous_anchor[3]={}; bool anchor_valid=false;
        float light_position[3]={}, light_rgb[3]={};
        uint32_t source_record=UINT32_MAX, source_type=0; bool source_event=false;
    };
    ShadowGroupState shadow_groups[shadow_capacity]; unsigned shadow_group_count=0,shadow_pass_group=0;
    // 仅在本帧收集时累计，不能随投影方向一起写入跨帧历史。
    struct CasterBounds {
        float low[3]={INFINITY,INFINITY,INFINITY};
        float high[3]={-INFINITY,-INFINITY,-INFINITY};
        unsigned vertices=0;
    } caster_bounds[shadow_capacity];
    // Values only: never retain actor/resource pointers across frames.
    std::map<uint64_t,ShadowGroupState> shadow_history;
    PostProcessPass postprocess;
    ComPtr<ID3D11SamplerState> world_sampler;
    std::unique_ptr<NativeTemporal> native_temporal;
    unsigned render_width=0, render_height=0, scene_width=0, scene_height=0, output_width=0, output_height=0;
    bool scene_finished=false, scene_drawn=false, history_valid=false, history_reset=true;
    bool hd_movie_canvas=false;
    uint64_t generation=0, camera_identity=0, frame_number=0, motion_id=0;
    float jitter[2]={}, previous_jitter[2]={};
    std::shared_ptr<const SceneProjectionOwner> projection_owner=std::make_shared<const SceneProjectionOwner>();
    std::shared_ptr<const SceneProjectionData> scene_projection;
    uint64_t projection_epoch=0, projection_revision=0;
    bool projection_ready=false;
    std::chrono::steady_clock::time_point temporal_time;
    struct MotionFrame {
        std::vector<std::array<float,3>> positions;
        std::vector<uint16_t> indices;
        std::array<float,16> matrix;
        uint64_t frame=0;
        int texture=-1;
    };
    std::map<std::pair<uint64_t,unsigned>,MotionFrame> motion_frames;
    std::map<uint64_t,unsigned> motion_ordinals;
    uint64_t room_model_generation = 0;
    std::map<unsigned,std::shared_ptr<ResidentTextureBatch>> room_models;

    ComPtr<ID3D11Buffer> motion_vertices;
    UINT motion_capacity=0;
    ComPtr<ID3D11VertexShader> post_vs;
    ComPtr<ID3D11PixelShader> copy_ps, fxaa_ps, taa_ps, mask_ps, easu_ps, rcas_ps;
    ComPtr<ID3D11Buffer> post_constants;
    ComPtr<ID3D11Texture2D> scene, resolved, composition, filtered, readback_color;
    ComPtr<ID3D11Texture2D> motion, history, history_depth, vendor_velocity, vendor_color, vendor_output, vendor_mask, vendor_depth;
    ComPtr<ID3D11RenderTargetView> vendor_velocity_rtv, vendor_color_rtv, vendor_mask_rtv;
    ComPtr<ID3D11ShaderResourceView> vendor_velocity_srv, vendor_color_srv, vendor_output_srv, vendor_mask_srv;
#ifdef RECVX_XESS
    HMODULE xess_runtime=nullptr,xess_backend=nullptr;
#endif
    ComPtr<ID3D11RenderTargetView> scene_rtv, composition_rtv, filtered_rtv, previous_rtv, readback_rtv, motion_rtv;
    ComPtr<ID3D11ShaderResourceView> resolved_srv, composition_srv, filtered_srv, motion_srv, depth_srv, history_srv, history_depth_srv;
    ComPtr<ID3D11DepthStencilView> scene_dsv, composition_dsv;
    // UI is composed in submission order at the window's physical density.
    // Keep this separate from scene AA/history and from acquired swapchain images.
    ComPtr<ID3D11Texture2D> ui_color, ui_depth;
    ComPtr<ID3D11RenderTargetView> ui_rtv;
    ComPtr<ID3D11ShaderResourceView> ui_srv;
    ComPtr<ID3D11DepthStencilView> ui_dsv;
    unsigned ui_width=0, ui_height=0;
    ComPtr<ID3D11Texture2D> composition_depth;
#ifdef RECVX_NGX
    NVSDK_NGX_Parameter *ngx_parameters=nullptr;
    NVSDK_NGX_Handle *ngx_feature=nullptr;
    bool ngx_initialized=false;
#endif
#ifdef RECVX_XESS
    xess_context_handle_t xess=nullptr;
#endif
    ~Impl() {
        if(context) context->ClearState();
        if(context) context->Flush();
        backend.wait_idle();
        release_swapchain_targets();
        native_temporal.reset();
#ifdef RECVX_XESS
        if(xess)xessDestroyContext(xess);
        if(xess_backend)FreeLibrary(xess_backend);
        if(xess_runtime)FreeLibrary(xess_runtime);
#endif
#ifdef RECVX_NGX
        if(ngx_feature) NVSDK_NGX_D3D11_ReleaseFeature(ngx_feature);
        if(ngx_parameters) NVSDK_NGX_D3D11_DestroyParameters(ngx_parameters);
        if(ngx_initialized) NVSDK_NGX_D3D11_Shutdown1(device.Get());
#endif
    }
    ComPtr<ID3D11Texture2D> source_target, source_depth, source_full;
    ComPtr<ID3D11RenderTargetView> source_rtv, source_full_rtv;
    ComPtr<ID3D11DepthStencilView> source_dsv;
    ComPtr<ID3D11RenderTargetView> source_saved_rtv;
    ComPtr<ID3D11DepthStencilView> source_saved_dsv;
    uint64_t source_generation=0;
    unsigned source_saved_width=0,source_saved_height=0;
    bool source_active=false,source_valid=false;
    bool source_failed=false; // Retain a refused allocation/submission prefix until target retirement.
    bool source_full_valid=false;
    uint64_t source_full_frame=0;
    // Keep the same capture even if an external handle is moved or dropped;
    // only explicit common retirement may release a failed prefix.
    std::shared_ptr<SourceCaptureData> source_capture;
    uint64_t source_capture_serial=0;
    ComPtr<ID3D11Texture2D> photo_target, photo_read;
    ComPtr<ID3D11RenderTargetView> photo_rtv;
    bool photo_pending=false;
    ComPtr<ID3D11Texture2D> output, staging, previous, zbuffer;
    ComPtr<ID3D11RenderTargetView> rtv;
    ComPtr<ID3D11ShaderResourceView> srv;
    ComPtr<ID3D11ShaderResourceView> slots[QuadRenderer::texture_slots], previous_srv;
    uint32_t texture_width[QuadRenderer::texture_slots] = {}, texture_height[QuadRenderer::texture_slots] = {};
    uint8_t texture_address_mode[QuadRenderer::texture_slots] = {};
    uint32_t texture_source_global_index[QuadRenderer::texture_slots] = {};
    // Only a full shared-range bind proves a suffix has null views and UINT32_MAX indices.
    // Start conservatively: global indices are zero-initialized on a new device.
    unsigned object_texture_prefix=room_object_shared_texture_capacity;
    static_assert(render_small_texture_slot>=room_object_shared_texture_slot+room_object_shared_texture_capacity &&
                  render_full_texture_slot>=room_object_shared_texture_slot+room_object_shared_texture_capacity);
    void note_object_texture_write(unsigned slot) noexcept {
        if(slot>=room_object_shared_texture_slot &&
           slot<room_object_shared_texture_slot+room_object_shared_texture_capacity)
            object_texture_prefix=(std::max)(object_texture_prefix,slot-room_object_shared_texture_slot+1u);
    }
    uint32_t source_current_texture_global_index = UINT32_MAX;
    // 普通纹理用独占副本逐字节比较。内存只在准备阶段分配，换槽或退休时直接释放。
    struct PixelCopy {
        std::unique_ptr<uint8_t[]> bytes;
        size_t size = 0;

        bool matches(const uint8_t *rgba, size_t length) const noexcept {
            return bytes && size == length && std::memcmp(bytes.get(), rgba, length) == 0;
        }
        void assign(const uint8_t *rgba, size_t length) {
            bytes.reset(new uint8_t[length]);
            std::memcpy(bytes.get(), rgba, length);
            size = length;
        }
    };
    PixelCopy texture_pixels[QuadRenderer::texture_slots];

    void discard_texture_pixels(unsigned slot) noexcept {
        texture_pixels[slot] = PixelCopy{};
    }
    void bind_borrowed_view(unsigned slot, const ResidentTexture &entry) {
        note_object_texture_write(slot);
        slots[slot] = entry.view;
        texture_width[slot] = entry.width;
        texture_height[slot] = entry.height;
        texture_address_mode[slot] = entry.address_mode;
        texture_source_global_index[slot] = entry.global_index;
        discard_texture_pixels(slot);
        if (selected == slot) srv = entry.view;
    }
    uint32_t palette[1024] = {};
    uint8_t palette_known[1024] = {};
    unsigned selected = 0;
    ComPtr<ID3D11DepthStencilView> dsv;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11VertexShader> rotated_vs;
    ComPtr<ID3D11VertexShader> room_vs, room_plain_vs;
    ComPtr<ID3D11VertexShader> line_vs;
    ComPtr<ID3D11PixelShader> line_ps;
    ComPtr<ID3D11InputLayout> line_layout;
    ComPtr<ID3D11Buffer> line_vertices;
    ComPtr<ID3D11PixelShader> ps, title_ps, solid_ps, message_ps, room_ps, room_color_ps, room_plain_ps, room_plain_color_ps;
    ComPtr<ID3D11PixelShader> hd_room_ps[2][2];
    ComPtr<ID3D11InputLayout> room_layout;
    ComPtr<ID3D11InputLayout> rotated_layout;
    ComPtr<ID3D11Buffer> rotated_vertices;
    UINT rotated_cursor = 0;
    ComPtr<ID3D11Buffer> room_vertices, room_indices, room_constants, world_constants;
    float room_payload[128]{};
    bool room_payload_valid=false;
    // Two independent alpha passes alternate b0. Retain the last complete
    // payload for each one, only within a single OT replay.
    ComPtr<ID3D11Buffer> split_constants[2];
    float split_payload[2][128]={};
    UINT room_vertex_capacity = 0, room_index_capacity = 0;
    // Per-strip DISCARD must not rename a whole packed frame for a small upload.
    ComPtr<ID3D11Buffer> strip_vertices, strip_indices;
    UINT strip_vertex_capacity=0, strip_index_capacity=0;
#ifndef RECVX_DISTRIBUTION
    RoomUploadCounts room_uploads{};
#endif
    ComPtr<ID3D11Buffer> constants;
    float quad_payload[24]{};
    bool quad_payload_valid = false;
    void upload_quad_constants(const float (&payload)[24]) {
        // The DEFAULT buffer survives pipeline changes. Both writers still
        // rebind it on every draw, including after an overlay or ClearState.
        if (quad_payload_valid && !std::memcmp(quad_payload, payload, sizeof(payload))) return;
        context->UpdateSubresource(constants.Get(), 0, nullptr, payload, 0, 0);
        std::memcpy(quad_payload, payload, sizeof(payload));
        quad_payload_valid = true;
    }
    ComPtr<ID3D11SamplerState> point, linear;
    ComPtr<ID3D11SamplerState> point_repeat, linear_repeat, world_sampler_repeat;
    ComPtr<ID3D11BlendState> opaque, alpha, additive, destination_attenuate;
    ComPtr<ID3D11RasterizerState> raster, raster_scissor;
    ComPtr<ID3D11DepthStencilState> depth, depth_write, depth_read;
    uint32_t width = 0, height = 0;
    int display_x=0,display_y=0;
    bool trusted_room_submission = false;
    WorldFraming world_framing{};
    WorldVisibility world_visibility{};
    void bind_world_constants() {
        context->VSSetConstantBuffers(3,1,world_constants.GetAddressOf());
        context->PSSetConstantBuffers(3,1,world_constants.GetAddressOf());
    }
    ComPtr<ID3D11Texture2D> meter_target, meter_read;
    ComPtr<ID3D11RenderTargetView> meter_rtv;
    uint64_t pending_room=0,pending_serial=0,measured_room=0,measured_serial=0;
    float measured_light=0;
    bool pending_beam=false;
    void view_scale(float &x,float &y) const {
        const float relative=(float(output_width)/float(output_height))/(float(width)/float(height));
        x=relative>1?1/relative:1;y=relative<1?relative:1;
    }
    void invalidate_scene_projection(bool targets=false) {
        room_payload_valid=false;
        // Counter exhaustion retires the identity as well as every old receipt.
        if(projection_revision==UINT64_MAX || (targets && projection_epoch==UINT64_MAX)) {
            projection_owner=std::make_shared<const SceneProjectionOwner>();
            projection_revision=projection_epoch=0;scene_projection.reset();
        }
        ++projection_revision;
        if(targets) {++projection_epoch;projection_ready=false;scene_projection.reset();}
    }
    // 回放期间由封存的包持有纹理引用，临时槽可以继续指向后来的资源。
    // 正常返回、设备拒绝和异常退栈均恢复调用方的校验与运动状态。
    const PackedDraw *replay_draw = nullptr;
    struct ReplayScope {
        Impl &owner;
        const PackedDraw *previous;
        bool trusted, fixed;
        unsigned ordinal;

        ReplayScope(Impl &renderer, const PackedDraw &draw) noexcept
            : owner(renderer), previous(renderer.replay_draw), trusted(renderer.trusted_room_submission),
              fixed(renderer.fixed_motion), ordinal(renderer.fixed_motion_ordinal)
        {
            owner.replay_draw = &draw;
            owner.trusted_room_submission = draw.trusted || owner.shadow_depth_pass;
            owner.fixed_motion = draw.fixed_motion;
            owner.fixed_motion_ordinal = draw.motion_ordinal;
            owner.motion_id = draw.motion_id;
            owner.shadow_role = draw.role;
        }
        ~ReplayScope() {
            owner.replay_draw = previous;
            owner.trusted_room_submission = trusted;
            owner.fixed_motion = fixed;
            owner.fixed_motion_ordinal = ordinal;
            if (owner.source_ot.replaying) {
                owner.source_ot.replay_2d_projection = nullptr;
                owner.source_ot.replay_scope = SourceDrawScope::OrdinaryMain;
                owner.source_ot.replay_custom_2d = false;
                owner.source_ot.replay_2d_domain = Source2DDomain::OrdinaryUI;
            }
        }
    };

    bool projection_pass_available() const {
        return !source_active && !shadow_collecting && !shadow_replaying && !shadow_depth_pass &&
            !shadow_constant_stream && !trusted_room_submission && !host_overlay_pass;
    }
    bool projection_targets_current(unsigned &scene_w,unsigned &scene_h,unsigned &output_w,unsigned &output_h) const {
        if(!projection_ready || !device || !context || !rtv || !scene || !zbuffer || !composition || !composition_depth ||
           !scene_rtv || !scene_dsv || !composition_dsv || !width || !height ||
           !scene_width || !scene_height || !output_width || !output_height ||
           FAILED(device->GetDeviceRemovedReason()))return false;
        D3D11_TEXTURE2D_DESC scene_color_desc={},scene_depth_desc={},output_color_desc={},output_depth_desc={};
        scene->GetDesc(&scene_color_desc);zbuffer->GetDesc(&scene_depth_desc);
        composition->GetDesc(&output_color_desc);composition_depth->GetDesc(&output_depth_desc);
        if(scene_color_desc.Width!=scene_width || scene_color_desc.Height!=scene_height ||
           scene_depth_desc.Width!=scene_color_desc.Width || scene_depth_desc.Height!=scene_color_desc.Height ||
           scene_color_desc.SampleDesc.Count!=options.msaa_samples ||
           scene_depth_desc.SampleDesc.Count!=scene_color_desc.SampleDesc.Count ||
           output_color_desc.Width!=output_width || output_color_desc.Height!=output_height ||
           output_depth_desc.Width!=output_color_desc.Width || output_depth_desc.Height!=output_color_desc.Height)return false;
        scene_w=scene_color_desc.Width;scene_h=scene_color_desc.Height;
        output_w=output_color_desc.Width;output_h=output_color_desc.Height;return true;
    }
    bool projection_sample_current(const SceneProjectionData &sample) const {
        unsigned scene_w=0,scene_h=0,output_w=0,output_h=0;
        if(sample.owner!=projection_owner || sample.epoch!=projection_epoch || sample.device!=device.Get() ||
           sample.scene!=scene.Get() || sample.depth!=zbuffer.Get() || sample.composition!=composition.Get() ||
           sample.composition_depth!=composition_depth.Get() || sample.scene_rtv!=scene_rtv.Get() ||
           sample.scene_dsv!=scene_dsv.Get() || sample.composition_dsv!=composition_dsv.Get() ||
           sample.logical_width!=width || sample.logical_height!=height || sample.temporal!=options.temporal ||
           !sample.frame || !std::isfinite(sample.key.framing.zoom) || sample.key.framing.zoom<=0.0f ||
           !std::isfinite(sample.key.framing.shift_x) || !std::isfinite(sample.key.framing.shift_y) ||
           !std::isfinite(sample.key.framing.depth_scale) || sample.key.framing.depth_scale<=0.0f ||
           !projection_targets_current(scene_w,scene_h,output_w,output_h) ||
           sample.scene_width!=scene_w || sample.scene_height!=scene_h ||
           sample.output_width!=output_w || sample.output_height!=output_h)return false;
        float x=1,y=1;view_scale(x,y);
        const auto transform=scene_projection_transform(x,y,sample.key.framing);
        if(transform.x!=sample.transform.x || transform.y!=sample.transform.y || transform.zoom!=sample.transform.zoom ||
           transform.shift!=sample.transform.shift || transform.shift_y!=sample.transform.shift_y ||
           transform.depth_scale!=sample.transform.depth_scale || transform.framed!=sample.transform.framed)return false;
        float expected_jitter[2],ndc[2],scale[2],shift[2];
        scene_frame_jitter(sample.frame,sample.temporal!=TemporalAA::Off,expected_jitter);
        scene_jitter_ndc(sample.temporal!=TemporalAA::Off,expected_jitter,scene_w,scene_h,ndc);
        if(!scene_projection_clip(transform,ndc,scale,shift))return false;
        for(unsigned axis=0;axis<2u;++axis)
            if(sample.jitter[axis]!=expected_jitter[axis] || sample.jitter_ndc[axis]!=ndc[axis] ||
               sample.effect_scale[axis]!=scale[axis] || sample.effect_shift[axis]!=shift[axis])return false;
        return true;
    }
    bool source_invocation_known(const SourceInvocation &identity) const {
        for(const auto &entry:source_scene.invocations)
            if(entry.identity.scope==identity.scope && entry.identity.serial==identity.serial &&
               entry.identity.model_ordinal==identity.model_ordinal)return true;
        return false;
    }
    bool source_ot_current() const {
        return source_scene.sample==source_ot.sample && !source_scene.failed &&
            source_scene.generation==source_ot.generation && source_scene.view_serial==source_ot.view_serial &&
            source_scene.frame==source_ot.frame && source_scene.current<source_scene.invocations.size() &&
            source_scene.invocations[source_scene.current].identity.scope==source_ot.scope &&
            source_scene.invocations[source_scene.current].identity.serial==source_ot.draw_serial &&
            source_ot.active && !source_ot.failed && source_ot.sample &&
            source_ot.sample==scene_projection && source_ot.generation==generation &&
            source_ot.frame==frame_number && !scene_finished && !source_active &&
            source_ot.target.Get()==rtv.Get() && source_ot.depth.Get()==dsv.Get() &&
            source_ot.width==render_width && source_ot.height==render_height &&
            projection_sample_current(*source_ot.sample);
    }
    static bool lift_grille_mask(uint32_t global_index)
    {
        // Binary lift masks shared by fixed landings and animated gates.
        // The registry stores the palette group above the TIM2 identity.
        switch(global_index & 0x03ffffffu) {
        case 15315u: case 16213u: case 17108u: case 17210u:
        case 17204u: case 17208u:
            return true;
        default:
            return false;
        }
    }

    bool hold_source_draw(const RoomVertex *vertices,uint32_t vertex_count,
        const uint16_t *indices,uint32_t index_count,const float *projection,const float color[4],
        int texture_slot,bool blend,bool draw_linear,const RoomFog *fog,const RoomLighting *lighting,
        bool draw_depth_write,TextureAlphaRange alpha_range,bool draw_additive,
        const RoomScissor *scissor,bool source_2d,bool source_3d,SourceBlend source_blend)
    {
        auto &ot=source_ot;const auto &packet=*source_packet_pending;
        // draw_source_packet owns the synchronous admission and validated
        // target. No callbacks or target changes occur before this copy.
        if(!packet.deferred || packet.bucket>=4096u ||
           !packet.source_bytes || ot.draws.size()>=8192u ||
           packet.source_bytes>1835008u-ot.source_bytes) {
            ot.failed=true;return invalid("renderer.source-ot.accept: identity or source budget refused");
        }
        SourceDraw candidate;auto &draw=candidate.draw;
        candidate.invocation={packet.scope,packet.draw_serial,packet.model_ordinal};
        try {
            // Keep one OT-owned copy across shadow retirement. Byte offsets
            // survive vector growth, including tags from reflected models.
            if(ot.gpu_vertices.size()+vertex_count>UINT_MAX/sizeof(RoomVertex) ||
               ot.gpu_indices.size()+index_count>UINT_MAX/sizeof(uint16_t)) {
                ot.failed=true;return invalid("renderer.source-ot.geometry: offset overflow");
            }
            draw.vertex_offset=static_cast<UINT>(ot.gpu_vertices.size()*sizeof(RoomVertex));
            draw.index_offset=static_cast<UINT>(ot.gpu_indices.size()*sizeof(uint16_t));
            draw.vertex_count=vertex_count;draw.index_count=index_count;
            std::copy_n(projection,16,draw.projection.begin());
            std::copy_n(color,4,draw.color.begin());
            draw.has_fog=fog!=nullptr;if(fog)draw.fog=*fog;
            draw.has_lighting=lighting!=nullptr;if(lighting)draw.lighting=*lighting;
            draw.has_scissor=scissor!=nullptr;if(scissor)draw.scissor=*scissor;
            draw.texture_slot=texture_slot;
            if(texture_slot>=0) {
                draw.texture=slots[texture_slot];
                // Ps2DrawOTagSub publishes fixed CLAMP for deferred tags;
                // immediate Ps2TexLoad retains the surface address contract.
                draw.texture_address_mode=RECVX_TEXTURE_ADDRESS_CLAMP;
            }
            draw.blend=blend;draw.linear=draw_linear;draw.depth_write=draw_depth_write;
            draw.alpha_range=alpha_range;draw.additive=draw_additive;draw.source_blend=source_blend;
            // Ps2DrawOTag selects Ps2ZbuffOff once for every deferred tag:
            // alpha>=128 writes Z; alpha-fail retains framebuffer-only color.
            // The separate shadow depth record keeps its own caller policy.
            draw.alpha_depth_write=true;
            draw.trusted=trusted_room_submission;draw.motion_id=motion_id;draw.role=shadow_role;
            candidate.source_2d=source_2d;candidate.source_3d=source_3d;
            candidate.custom_2d=packet.custom_2d;
            if(packet.scope==SourceDrawScope::OrdinaryMain || packet.scope==SourceDrawScope::FullMain) {
                if(packet.blast && source_3d && vertex_count==4u && index_count==6u) {
                    candidate.blast=true;
                    candidate.eye_x=packet.eye_x;
                    candidate.eye_z=packet.eye_z;
                } else if(!source_2d && !source_3d && !scissor && !draw_additive && index_count &&
                          texture_slot>=0 && alpha_range==TextureAlphaRange::Byte128) {
                    const unsigned id=texture_source_global_index[texture_slot]&0x03ffffffu;
                    if(id==18055u || id==26932u)candidate.pane=id;
                }
            }
            candidate.source_2d_domain=packet.source_2d_domain;
            draw.fixed_motion=index_count!=0u && !source_2d && options.temporal!=TemporalAA::Off;
            if(draw.fixed_motion) {
                draw.motion_ordinal=motion_ordinals[motion_id];
                if(draw.motion_ordinal==UINT_MAX) {
                    ot.failed=true;return invalid("renderer.source-ot.accept: motion ordinal exhausted");
                }
            }
            // Publish FIFO links only after both appends succeed. On refusal
            // discard owns any unlinked tail as well as the accepted prefix.
            if(vertex_count)ot.gpu_vertices.insert(ot.gpu_vertices.end(),vertices,vertices+vertex_count);
            if(index_count)ot.gpu_indices.insert(ot.gpu_indices.end(),indices,indices+index_count);
            ot.draws.push_back(std::move(candidate));
        } catch(const std::bad_alloc &) {
            ot.failed=true;return invalid("renderer.source-ot.accept: command allocation refused");
        }
        const auto index=static_cast<int32_t>(ot.draws.size()-1u);
        if(ot.draws.back().pane)ot.has_pane=true;
        if(ot.draws.back().blast)ot.has_blast=true;
        // A single strip depth cannot order an entire grille against a
        // close blast. Resolve its bars and holes before translucent color
        // using the normal GS alpha test and the captured texture binding.
        const bool coverage=!source_2d && !source_3d && !scissor && !draw_additive && index_count &&
            (packet.scope==SourceDrawScope::OrdinaryMain || packet.scope==SourceDrawScope::FullMain) &&
            alpha_range==TextureAlphaRange::Byte128 && texture_slot>=0 &&
            lift_grille_mask(texture_source_global_index[texture_slot]) &&
            std::all_of(vertices,vertices+vertex_count,[](const RoomVertex &v){return v.tint[3]>=1.0f;});
        const unsigned list=coverage?0u:packet.bucket+1u;
        if(ot.tails[list]>=0)ot.draws[ot.tails[list]].next=index;
        else ot.heads[list]=index;
        ot.tails[list]=index;ot.source_bytes+=packet.source_bytes;
        if(ot.draws.back().draw.fixed_motion)++motion_ordinals[motion_id];
        return true;
    }
    // The aquarium and the three hangar windows are each one plane. A strip
    // mean can fall on either side of the same blast across adjacent panels.
    // Only permute these tags within their original OT positions. Preserve
    // the per-layer FIFO, leases, shadow records and all other draw slots.
    static void order_pane_blasts(SourceOT &ot)
    {
        const auto vertex=[&](const PackedDraw &draw) {
            return ot.gpu_vertices.data()+draw.vertex_offset/sizeof(RoomVertex);
        };
        unsigned pane=0;
        float plane=0;
        for(const auto &tag:ot.draws) {
            if(!tag.pane)continue;
            if(pane && pane!=tag.pane)return;
            const auto *v=vertex(tag.draw);
            for(unsigned i=0;i<tag.draw.vertex_count;++i) {
                const float axis=tag.pane==18055u?v[i].z:v[i].x;
                if(!std::isfinite(axis) || (pane && std::abs(axis-plane)>0.01f))return;
                if(!pane) {pane=tag.pane;plane=axis;}
            }
        }
        if(!pane)return;
        std::vector<int32_t> positions;
        std::array<std::vector<int32_t>,3> layers;
        for(int32_t head:ot.heads)for(int32_t i=head;i>=0;i=ot.draws[i].next) {
            const auto &tag=ot.draws[i];
            if(!tag.pane && !tag.blast)continue;
            unsigned layer=1;
            if(tag.blast) {
                const auto *v=vertex(tag.draw);
                const float eye=pane==18055u?tag.eye_z:tag.eye_x;
                float center=0;
                for(unsigned j=0;j<4u;++j)center+=0.25f*(pane==18055u?v[j].z:v[j].x);
                if(!std::isfinite(eye) || !std::isfinite(center) ||
                   std::abs(eye-plane)<0.01f || std::abs(center-plane)<0.01f)continue;
                layer=((eye>plane)==(center>plane))?2u:0u;
            }
            positions.push_back(i);
            layers[layer].push_back(i);
        }
        // Remap replay indices only. The FIFO links still refer to the
        // original positions and remain intact on every failure path.
        size_t ordinal=0;
        for(const auto &layer:layers)for(int32_t i:layer)ot.draws[positions[ordinal++]].replay=i;
    }

    bool projection_sample_pending(const SceneProjectionData &sample) const {
        return projection_pass_available() && frame_number!=UINT64_MAX && projection_revision<UINT64_MAX-1 &&
            sample.frame==frame_number+1 &&
            sample.revision==projection_revision && projection_sample_current(sample);
    }
    void current_scene_jitter(float ndc[2]) const {
        if(!source_active && !scene_finished && scene_projection) {
            std::copy_n(scene_projection->jitter_ndc,2,ndc);return;
        }
        scene_jitter_ndc(options.temporal!=TemporalAA::Off && !source_active && !scene_finished,
            jitter,scene_width,scene_height,ndc);
    }
    void ui_scale(float &x,float &y) const {
        const float relative=(float(render_width)/float(render_height))/(float(width)/float(height));
        x=relative>1?1/relative:1;y=relative<1?relative:1;
    }
    void ui_mapping(float data[24],bool fill=false) const {
        float x=1,y=1;if(!fill)ui_scale(x,y);
        data[0]*=x;data[2]*=x;data[1]*=y;data[3]*=y;
        data[20]=float(render_width)*x/float(width);
        data[21]=float(render_height)*y/float(height);
        data[22]=float(render_width)*(1-x)*0.5f;
        data[23]=float(render_height)*(1-y)*0.5f;
    }
    char error[512] = {};
    bool check(HRESULT hr, const char *operation, const char *boundary="renderer.hresult")
    {
        if (SUCCEEDED(hr))
            return true;
        // Operation text stays local. Report only a fixed boundary and HRESULT.
        std::fprintf(stderr,"Native boundary detail: boundary=%s code=0x%08lx\n",
            boundary,static_cast<unsigned long>(hr));
        // Present may report removal before the bridge exposes the native reason.
        if (device && (hr==DXGI_ERROR_DEVICE_REMOVED || hr==DXGI_ERROR_DEVICE_RESET ||
                       hr==DXGI_ERROR_DEVICE_HUNG || hr==DXGI_ERROR_DRIVER_INTERNAL_ERROR)) {
            removal_reported=true;
            const HRESULT reason11=device->GetDeviceRemovedReason();
            auto *native=backend.native_device12();
            char reason12[16]="n/a";
            if (native) snprintf(reason12,sizeof(reason12),"0x%08lx",
                static_cast<unsigned long>(native->GetDeviceRemovedReason()));
            std::fprintf(stderr,"Native boundary detail: boundary=renderer.device-removed code=0x%08lx error=0x%08lx status=%s\n",
                static_cast<unsigned long>(hr),static_cast<unsigned long>(reason11),reason12);
            snprintf(error,sizeof(error),"%s failed: HRESULT 0x%08lx reason11=0x%08lx reason12=%s",
                operation,static_cast<unsigned long>(hr),static_cast<unsigned long>(reason11),reason12);
            return false;
        }
        snprintf(error, sizeof(error), "%s failed: HRESULT 0x%08lx", operation,
                 static_cast<unsigned long>(hr));
        return false;
    }
    bool invalid(const char *message)
    {
        if(shadow_collecting || shadow_replaying) {
            std::fprintf(stderr,"Native boundary detail: boundary=renderer.shadow.validation reason=%s "
                "count=%u flag=%u\n",shadow_collecting?"collect":shadow_depth_pass?"depth":"color",
                shadow_group_count,unsigned(shadow_constant_stream));
        }
        snprintf(error, sizeof(error), "%s", message);
        return false;
    }
    // 调用方先按各自的槽位上限验证像素。只有纹理与视图均创建成功后才发布。
    bool upload_rgba(const TexturePixels &image, ComPtr<ID3D11ShaderResourceView> &view,
                     const char *upload_error, const char *view_error)
    {
        D3D11_TEXTURE2D_DESC desc = {};
        desc.Width = image.width;
        desc.Height = image.height;
        desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.Usage = D3D11_USAGE_IMMUTABLE;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA pixels = {image.rgba, image.width * 4u, 0};
        ComPtr<ID3D11Texture2D> resource;
        if(!check(device->CreateTexture2D(&desc, &pixels, &resource), upload_error) ||
           !check(device->CreateShaderResourceView(resource.Get(), nullptr, &view), view_error))return false;
        hd.identify(image,view.Get());
        return true;
    }

    bool write_constants(ID3D11Buffer *buffer,const void *data,size_t bytes)
    {
        D3D11_MAPPED_SUBRESOURCE mapped={};
        if(!check(context->Map(buffer,0,D3D11_MAP_WRITE_DISCARD,0,&mapped),"Room constants map","renderer.room.constants-map"))return false;
        std::memcpy(mapped.pData,data,bytes);
        context->Unmap(buffer,0);
        return true;
    }
    bool bind_modifier_constants(const float (&data)[4],const std::vector<ModifierVolume> &volumes)
    {
        if(!modifier_constants || !modifier_buffer || !modifier_srv)
            return invalid("Modifier resources unavailable");
        if(data[0]>0 && (!modifier_volumes_uploaded_valid ||
            modifier_uploaded_volumes.size()!=volumes.size() ||
            std::memcmp(modifier_uploaded_volumes.data(),volumes.data(),
                volumes.size()*sizeof(ModifierVolume)))) {
            ID3D11ShaderResourceView *empty=nullptr;context->PSSetShaderResources(5,1,&empty);
            if(!write_constants(modifier_buffer.Get(),volumes.data(),
                volumes.size()*sizeof(ModifierVolume)))return false;
            // 写入后旧副本已经失效，只有同步完成才能再次跳过上传。
            modifier_volumes_uploaded_valid = false;
            modifier_uploaded_volumes.assign(volumes.begin(), volumes.end());
            modifier_volumes_uploaded_valid = true;
            ++modifier_frame_maps;
        }
        if(!modifier_uploaded_valid || std::memcmp(modifier_uploaded.data(),data,sizeof(data))) {
            if(!write_constants(modifier_constants.Get(),data,sizeof(data)))return false;
            std::copy_n(data,4,modifier_uploaded.begin());modifier_uploaded_valid=true;
            ++modifier_frame_maps;
        } else ++modifier_frame_reuses;
        // 跨回放或切换体积来源时，其他绘制可能已清空绑定，必须重新提交。
        context->PSSetConstantBuffers(2,1,modifier_constants.GetAddressOf());
        ID3D11ShaderResourceView *modifier_view=data[0]>0?modifier_srv.Get():nullptr;
        context->PSSetShaderResources(5,1,&modifier_view);
        return true;
    }
    bool upload_room_constants(const float (&data)[128])
    {
        // Triangles and lines share this buffer. Cache its bytes, never its binding.
        if(room_payload_valid && !removal_reported && !std::memcmp(room_payload,data,sizeof(data))) {
#ifndef RECVX_DISTRIBUTION
            ++room_uploads.b0_reuses;
#endif
            return true;
        }
        room_payload_valid=false;
        if(!write_constants(room_constants.Get(),data,sizeof(data)))return false;
        std::memcpy(room_payload,data,sizeof(data));
        room_payload_valid=true;
#ifndef RECVX_DISTRIBUTION
        ++room_uploads.b0_maps;
#endif
        return true;
    }
    bool bind_room_constants(const float (&data)[128],unsigned variant=1)
    {
        if(shadow_constant_stream) {
            const unsigned record=shadow_constant_records[variant];
            if(record>=shadow_constant_data.size()) {
                std::fprintf(stderr,"Native boundary failure: boundary=renderer.shadow.constant-record "
                    "type=%u index=%u count=%zu\n",variant,record,shadow_constant_data.size());
                return invalid("Shadow constant record unavailable for pass");
            }
            // 同一轮回放的分页上传已封存。仅 b0 仍指向同一条记录时免去两次绑定。
            if(replay_bindings.constant_record==record) {
                ++shadow_constant_reuses;
                return true;
            }
            auto *buffer=shadow_constant_pages[record/128].Get();
            const UINT first=(record%128)*32,count=32;
            context1->VSSetConstantBuffers1(0,1,&buffer,&first,&count);
            context1->PSSetConstantBuffers1(0,1,&buffer,&first,&count);
            replay_bindings.constant_record=record;
            ++shadow_constant_binds;
            return true;
        }
        if(source_ot.replaying && (variant==2 || variant==3)) {
            const unsigned pass=variant-2;
            auto &buffer=split_constants[pass];
            if(!replay_bindings.split_valid[pass] || std::memcmp(split_payload[pass],data,sizeof(data))) {
                if(!write_constants(buffer.Get(),data,sizeof(data)))return false;
                std::memcpy(split_payload[pass],data,sizeof(data));
                replay_bindings.split_valid[pass]=true;
            }
            context->VSSetConstantBuffers(0,1,buffer.GetAddressOf());
            context->PSSetConstantBuffers(0,1,buffer.GetAddressOf());
            return true;
        }
        if(!upload_room_constants(data))return false;
        context->VSSetConstantBuffers(0,1,room_constants.GetAddressOf());
        context->PSSetConstantBuffers(0,1,room_constants.GetAddressOf());
        return true;
    }
    static void room_material_constants(const WorldVisibility &visibility,float *c,const float *projection,const float *color,
        int texture,TextureAlphaRange alpha,const RoomFog *fog,const RoomLighting *lighting)
    {
        std::copy_n(projection,16,c);std::copy_n(color,4,c+16);
        c[20]=texture>=0?1.0f:0.0f;c[21]=fog && fog->enabled?1.0f:0.0f;
        c[22]=lighting?(lighting->easy_multi_dif_spe2_amb?2.0f:1.0f):0.0f;
        c[23]=alpha==TextureAlphaRange::Byte128?255.0f/128.0f:1.0f;
        if(fog) {
            c[24]=((fog->color>>16)&255u)/255.0f;c[25]=((fog->color>>8)&255u)/255.0f;
            c[26]=(fog->color&255u)/255.0f;
            // Fog alpha is unused by the GS RGB mix. Carry the authored
            // far distance for the gradual transition beyond saturation.
            c[27]=fog->far_z<0 ? -fog->far_z : 0;
        }
        // The lamp housing opts out of lighting but shares the player's fade.
        if(fog && fog->shoulder_fade>0.0f) {
            c[75]=fog->shoulder_fade;
            std::copy_n(fog->wrists[0],4,c+108);
            std::copy_n(fog->wrists[1],4,c+112);
            std::copy_n(fog->shoulder_eye,4,c+116);
            std::copy_n(fog->shoulder_chest,4,c+120);
            std::copy_n(fog->shoulder_neck,4,c+124);
        }
        if(fog && !fog->material_override) {
            c[103]=visibility.fog_reduction;
            // Keep the player's back and weapon out of their own beam.
            const bool held=texture>=int(player_texture_slot) && texture<int(inventory_texture_slot);
            const bool sprite=texture>=int(room_effect_texture_slot) &&
                texture<int(room_effect_texture_slot+room_effect_texture_capacity);
            // direction.w was unused. Keep the existing material page stride.
            const bool actor=held || (texture>=int(actor_texture_slot) && texture<int(movie_texture_slot));
            if(visibility.enhanced && !sprite) {
                c[67]=actor?1.0f:0.56f;
                c[71]=visibility.pixel_lamp?1.0f:0.0f;
            }
            if(visibility.beam>0 && !held && !sprite) {
                std::copy_n(visibility.eye,3,c+100);
                std::copy_n(visibility.forward,3,c+104);
                c[107]=visibility.beam;
            }
        }
        if(!lighting)return;
        std::copy_n(lighting->ambient,3,c+28);c[31]=static_cast<float>(lighting->count);
        std::copy_n(lighting->direction,3,c+64);std::copy_n(lighting->directional_rgb,3,c+68);
        if(lighting->has_item_light) {
            std::copy_n(lighting->item_direction,3,c+72);std::copy_n(lighting->item_rgb,3,c+76);
        }
        for(unsigned i=0;i<lighting->count;++i) {
            const auto &p=lighting->points[i];std::copy_n(p.position,3,c+32+4*i);
            c[35+4*i]=p.squared_ranges?p.near_squared:p.near_range*p.near_range;
            std::copy_n(p.rgb,3,c+48+4*i);
            c[51+4*i]=p.squared_ranges?p.far_squared:p.far_range*p.far_range;
        }
    }
    bool ensure_shadow_resources()
    {
        // 每组的纹理、深度视图和采样视图一起发布。重试从首个未完成组继续。
        unsigned first_missing = 0;
        while (first_missing < shadow_capacity && shadow_map[first_missing] &&
               shadow_dsv[first_missing] && shadow_srv[first_missing]) ++first_missing;
        if (first_missing == shadow_capacity) return true;
        if (!device) return invalid("renderer.character-shadow.resources: device unavailable");
        D3D11_TEXTURE2D_DESC d = {};
        d.Width = d.Height = 512;
        d.MipLevels = d.ArraySize = d.SampleDesc.Count = 1;
        d.Format = DXGI_FORMAT_R32_TYPELESS;
        d.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
        D3D11_DEPTH_STENCIL_VIEW_DESC dv = {};
        dv.Format = DXGI_FORMAT_D32_FLOAT;
        dv.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
        D3D11_SHADER_RESOURCE_VIEW_DESC sv = {};
        sv.Format = DXGI_FORMAT_R32_FLOAT;
        sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        sv.Texture2D.MipLevels = 1;
        for (unsigned i = first_missing; i < shadow_capacity; ++i) {
            ComPtr<ID3D11Texture2D> map;
            ComPtr<ID3D11DepthStencilView> shadow_depth_view;
            ComPtr<ID3D11ShaderResourceView> sample;
            if (!check(device->CreateTexture2D(&d, nullptr, &map), "Shadow depth allocation","renderer.shadow.depth-allocation") ||
                !check(device->CreateDepthStencilView(map.Get(), &dv, &shadow_depth_view), "Shadow depth view","renderer.shadow.depth-view") ||
                !check(device->CreateShaderResourceView(map.Get(), &sv, &sample), "Shadow sample view","renderer.shadow.sample-view"))
                return false;
            shadow_map[i] = std::move(map);
            shadow_dsv[i] = std::move(shadow_depth_view);
            shadow_srv[i] = std::move(sample);
        }
        return true;
    }
};

QuadRenderer::QuadRenderer() : impl(std::make_unique<Impl>())
{
}
QuadRenderer::~QuadRenderer() = default;
bool QuadRenderer::display_adjust(int x,int y)
{
    if(x< -10 || x>10 || y< -10 || y>10)return impl->invalid("Invalid display adjustment");
    impl->display_x=x;impl->display_y=y;return true;
}
const char *QuadRenderer::error() const
{
    return impl->error;
}

bool QuadRenderer::initialize(bool warp, bool debug)
{
    auto &r = *impl;
    if (r.device)
        return r.invalid("Renderer already initialized");
    r.invalidate_scene_projection(true);
    r.use_warp=warp;
    r.use_debug_layer=debug;
    if (!r.backend.create(r.options.backend,warp,debug,r.device.GetAddressOf(),r.context.GetAddressOf()))
        return r.invalid(r.backend.error().c_str());
    D3D11_FEATURE_DATA_D3D11_OPTIONS options11={};
    if(SUCCEEDED(r.device->CheckFeatureSupport(D3D11_FEATURE_D3D11_OPTIONS,&options11,sizeof(options11))) &&
        options11.ConstantBufferOffsetting)r.context.As(&r.context1);
    // DXVK exposes its own diagnostics in d3d11.log/dxgi.log, not ID3D11InfoQueue.
    if (debug && r.options.backend!=RenderBackend::Vulkan && !r.check(r.device.As(&r.messages), "ID3D11InfoQueue"))
        return false;
    const char *shader = R"(
cbuffer Params : register(b0) { float4 rect; float4 uv; float4 tint; float4 title; float4 screenRect; float4 renderSize; };
struct Vertex { float4 pos: SV_Position; float2 uv: TEXCOORD0; };
Vertex vertex(uint id: SV_VertexID) {
    const float2 corners[6] = {float2(0,0),float2(1,0),float2(0,1),
                               float2(0,1),float2(1,0),float2(1,1)};
    float2 c = corners[id]; Vertex v;
    v.pos = float4(lerp(rect.xy,rect.zw,c),title.x,1);
    v.uv = lerp(uv.xy,uv.zw,c); return v;
}
Texture2D source: register(t0); SamplerState sampleState: register(s0);
float4 pixel(Vertex v): SV_Target {
    float4 color = source.Sample(sampleState,v.uv)*tint;
    if (title.y == -2.0)
        color.a *= smoothstep(0.0, screenRect.x, title.w - abs(v.pos.x - title.z));
    if (title.y == -1.0) color.a = saturate(color.a * (255.0 / 128.0));
    return color;
}
Texture2D previous: register(t1);
float4 solidPixel(Vertex v): SV_Target {
    int4 c = int4(tint);
    int4 dst = int4(round(previous.Load(int3(int2(v.pos.xy),0))*255));
    c.rgb = (((c.rgb-dst.rgb)*c.a)>>7)+dst.rgb;
    return float4(clamp(c,0,255))/255.0;
}
int4 messageTexel(int2 p,int2 size) {
    return int4(round(source.Load(int3(clamp(p,int2(0,0),size-1),0))*255));
}
float4 messagePixel(Vertex v): SV_Target {
    uint width,height; source.GetDimensions(width,height);
    int2 size=int2(width,height);
    // Original ST is normalized by ITOF12((u*16)+bias), i.e. /256,
    // regardless of texture dimensions. GS samples at integer screen points.
    // Reconstruct from the submitted screen rectangle. Interpolator/derivative
    // rounding can move an exact 1/16-texel boundary down on hardware GPUs.
    // Multiply before dividing so integral boundary numerators stay exact.
    precise float2 origin=(uv.xy*float2(width,height)-0.5)*16;
    precise float2 span=(uv.zw-uv.xy)*float2(width,height)*16;
    precise float2 numerator=(floor((v.pos.xy-renderSize.zw)/renderSize.xy)-screenRect.xy)*span;
    precise float2 fixedPosition=origin+numerator/(screenRect.zw-screenRect.xy);
    int2 fixedUV=int2(floor(fixedPosition));
    int2 p=fixedUV>>4, weight=fixedUV&15;
    int4 top=(messageTexel(p,size)*(16-weight.x)+messageTexel(p+int2(1,0),size)*weight.x)>>4;
    int4 bottom=(messageTexel(p+int2(0,1),size)*(16-weight.x)+messageTexel(p+1,size)*weight.x)>>4;
    int4 c=(((top*(16-weight.y)+bottom*weight.y)>>4)*int4(tint))>>7;
    if(c.a==0) discard; // Ps2AddPrim GREATER0 / KEEP
    int4 dst=int4(round(previous.Load(int3(int2(v.pos.xy),0))*255));
    c.rgb=(((c.rgb-dst.rgb)*c.a)>>7)+dst.rgb;
    return float4(clamp(c,0,255))/255.0;
}
int4 texel(int2 p, int2 size) {
    int4 c = int4(round(source.Load(int3(clamp(p,int2(0,0),size-1),0))*255));
    c.a = int((uint(c.a)*128u+127u)/255u); // inverse of the decoder's normalized GS alpha
    return c;
}
float4 titlePixel(Vertex v): SV_Target {
    uint width,height; source.GetDimensions(width,height);
    // Unit mapping only: undo D3D half-pixel sample position, then GS bilinear
    // half-texel offset. Integer texel origins produce exact 8/16 weights.
    int phase = int(title.y);
    int2 p = int2((v.pos.xy-renderSize.zw)/renderSize.xy) + int2(title.zw) - 1;
    int2 size = int2(width,height);
    int4 sampled;
    if(phase==8 || phase==9) {
        sampled=int4(round(source.Sample(sampleState,v.uv)*255));
        sampled.a=int((uint(sampled.a)*128u+127u)/255u);
    } else {
        int4 top = (texel(p,size)+texel(p+int2(1,0),size)) >> 1;
        int4 bottom = (texel(p+int2(0,1),size)+texel(p+int2(1,1),size)) >> 1;
        sampled=(top+bottom)>>1;
    }
    int4 c = (sampled*int4(tint)) >> 7;
    if((phase==8 || phase==9) && c.a==0)discard;
    if (phase==1 && c.a==0) discard; // immediate: GREATER 0 / KEEP
    if (phase==2 && c.a<128) discard; // OT: alpha pass writes depth
    if (phase==3 && c.a>=128) discard; // OT: FB_ONLY does not write depth
    if (phase!=1 && phase!=9) {
        int4 dst = int4(round(previous.Load(int3(int2(v.pos.xy),0))*255));
        c.rgb = (((c.rgb-dst.rgb)*c.a)>>7)+dst.rgb;
    }
    // GS framebuffer alpha is source alpha, not the usual Porter-Duff result.
    return float4(clamp(c,0,255))/255.0;
}
)";
    const char *room_shader = R"(
cbuffer RoomParams : register(b0) { row_major float4x4 view_projection; float4 color; float4 mode; float4 fog; float4 ambient; float4 light_position[4]; float4 light_color[4]; float4 direction; float4 directional_color; float4 item_direction; float4 item_color; row_major float4x4 previous_projection; float4 temporal; float4 eye_reduction; float4 forward_beam; float4 wrist0; float4 wrist1; float4 shoulder_eye; float4 shoulder_chest; float4 shoulder_neck; };
cbuffer ShadowParams : register(b1) {
    row_major float4x4 shadow_projection[3];
    float4 shadow_options[3]; float4 shadow_region[3]; float4 shadow_direction[3];
};
struct WorldLamp { float4 center_range; float4 axis_length; float4 radiance; float4 bounds; };
cbuffer WorldLights : register(b3) { float4 sky_count; WorldLamp lamps[8]; };
float3 localRadiance(WorldLamp lamp, float3 p, float3 n) {
    float3 ray=p-lamp.center_range.xyz;
    float axial=dot(ray,lamp.axis_length.xyz);
    float span=lamp.axis_length.w;
    float3 delta=ray;
    if(lamp.center_range.w>=0)delta-=lamp.axis_length.xyz*clamp(axial,-span,span);
    float invLength=rsqrt(max(dot(delta,delta),0.0001));
    float distanceToLamp=max(0,1.0/invLength-lamp.radiance.w);
    float attenuation=saturate(1-distanceToLamp*abs(lamp.center_range.w));
    // Soft wrap for packets without normals. Bounded reach for rectangular
    // walls, even when a character straddles a lighting cell.
    float2 margin=min(p.xz-lamp.bounds.xy,lamp.bounds.zw-p.xz);
    float visibility=saturate(min(margin.x,margin.y)+0.5);
    if(lamp.center_range.w<0)
        visibility*=smoothstep(span,lerp(span,1.0,0.62),axial*invLength);
    float diffuse=saturate(0.38-0.75*dot(n,delta)*invLength);
    return lamp.radiance.rgb*(diffuse*visibility*attenuation*attenuation*(3-2*attenuation));
}
cbuffer ModifierParams : register(b2) { float4 modifier_options; };
Buffer<float4> modifier_volume : register(t5);
Texture2D<float> shadowTexture0: register(t1); Texture2D<float> shadowTexture1: register(t2); Texture2D<float> shadowTexture2: register(t3);
SamplerComparisonState shadowSampler0: register(s1); SamplerComparisonState shadowSampler1: register(s2); SamplerComparisonState shadowSampler2: register(s3);
Texture2D roomTexture: register(t0); SamplerState roomSampler: register(s0);
#if RECVX_HD_COLOR
Texture2D hdColor: register(t6);
#endif
struct RoomVertex { float3 position: POSITION; float3 normal: NORMAL; float2 uv: TEXCOORD0; float fog_power: COLOR0; float4 tint: COLOR2; float3 previous_position: POSITION1; };
struct RoomPixel { float4 position: SV_Position; float3 normal: NORMAL; float2 uv: TEXCOORD0; float fog_power: COLOR0; float3 lighting: COLOR1; float4 tint: COLOR2; float4 current_clip: TEXCOORD1; float4 previous_clip: TEXCOORD2; noperspective float gs_alpha: TEXCOORD3; float4 shadow_clip0: TEXCOORD4; float4 shadow_clip1: TEXCOORD5; float4 shadow_clip2: TEXCOORD6; float3 world_position: TEXCOORD7; float3 indirect: TEXCOORD8; };
RoomPixel roomVertex(RoomVertex input) {
    RoomPixel output;
    output.position = mul(float4(input.position, 1.0), view_projection);
    output.world_position=input.position;
    output.current_clip=output.position;
    output.previous_clip=mul(float4(input.previous_position,1),previous_projection);
    output.position.xy+=temporal.xy*output.position.w;
    #if RECVX_SHADOW_RECEIVER
    output.shadow_clip0=mul(float4(input.position,1),shadow_projection[0]);
    output.shadow_clip1=mul(float4(input.position,1),shadow_projection[1]);
    output.shadow_clip2=mul(float4(input.position,1),shadow_projection[2]);
    #else
    output.shadow_clip0=output.shadow_clip1=output.shadow_clip2=0;
    #endif
    output.normal = input.normal;
    output.uv = input.uv;
    output.fog_power = input.fog_power;
    if(mode.y>0 && eye_reduction.w>0) {
        // Stretch the depth ramp, including the part past the old far plane.
        // Keep the published PS2 weight for near curves and disabled corners.
        float distanceRatio=fog.w>1.0 ? max(1.0,output.position.w/max(1.0,fog.w)) : 1.0;
        float residual=saturate((1.0-eye_reduction.w)*distanceRatio);
        output.fog_power=255.0-(255.0-input.fog_power)*residual;
    }
    output.tint = input.tint;
    // vu1SetAlphaRatio -> VU0_CALC_COLOR -> Ps2AddPrim3DEx vftoi0:
    // quantize the vertex alpha before raster interpolation, as on GS.
    output.gs_alpha = floor(128.0 * color.a * input.tint.a);
    float3 accumulated = ambient.rgb + max(0, dot(input.normal, direction.xyz)) * directional_color.rgb +
        max(0, dot(input.normal, item_direction.xyz)) * item_color.rgb;

    for (int i = 0; i < (int)ambient.w; ++i) {
        float3 delta = light_position[i].xyz - input.position;
        float distance2 = dot(delta, delta);
        if (distance2 > 0 && distance2 <= light_color[i].w) {
            float weight = max(0, dot(input.normal, delta) * rsqrt(distance2));
            if (distance2 > light_position[i].w) weight *= light_position[i].w / distance2;
            accumulated += weight * light_color[i].rgb;

        }
    }

    output.indirect=0;
    if(direction.w>0) {
        output.indirect=sky_count.rgb*saturate(0.56+0.44*input.normal.y);
        // Low keeps ordinary lights per vertex. Resolve the primary cone
        // per pixel even on Low, where a coarse wall could miss it entirely.
        [loop] for(int j=(int)directional_color.w;j<(int)sky_count.w;++j)
            output.indirect+=localRadiance(lamps[j],input.position,input.normal);
    }
    // EasyMulti uses unit diffuse and specular materials. DifSpe2Amb
    // adds the per-channel excess before interpolation (GS scales 128 and 31).
    if (mode.z == 2.0)
        output.lighting = saturate(accumulated) + saturate(accumulated - 1.0) * (31.0 / 128.0);
    else
        output.lighting = mode.z != 0 ? saturate(accumulated) * color.rgb : color.rgb;
    return output;
}
float compareShadow(float2 uv, float depth, int index) {
    return index==0 ? shadowTexture0.SampleCmpLevelZero(shadowSampler0,uv,depth) :
        (index==1 ? shadowTexture1.SampleCmpLevelZero(shadowSampler1,uv,depth) :
         shadowTexture2.SampleCmpLevelZero(shadowSampler2,uv,depth));
}
float sampleShadow(RoomPixel input, float4 clip, float4 region, float3 direction, int index) {
    float occluded=0;
    float3 p=clip.xyz/max(clip.w,0.000001);
    float2 uv=p.xy*float2(0.5,-0.5)+0.5;
    // Derivatives precede the receiver/texture bounds branches. Four bilinear
    // comparisons cover a bounded footprint without extra render passes or
    // temporal noise; the texel floor softens magnified silhouette stair steps.
    float2 filter_step=clamp(abs(ddx(uv))+abs(ddy(uv)),
        shadow_options[index].yy*1.5,shadow_options[index].yy*4)*0.5;
    float normal2=dot(input.normal,input.normal);
    // Normalize the slope test without an rsqrt, and reject distant lower
    // floors/raised furniture before sampling. Stairs and ramps remain actual
    // geometry receivers; only the silhouette's local footprint is bounded.
    float3 receiver_offset=input.world_position-region.xyz;
    float range2=dot(receiver_offset.xz,receiver_offset.xz);
    float light_facing=dot(input.normal,-direction);
    bool ground_receiver=input.normal.y>0 &&
        input.normal.y*input.normal.y>=0.25*normal2 &&
        receiver_offset.y<=region.w*0.15;
    // The caster depth map contains no balcony or floor geometry. Fade
    // vertical receivers just below the caster's lowest vertex so the
    // silhouette cannot continue down the wall on the storey below.
    // Ground and stair treads keep their independent projection range.
    float wall_fade=1.0-smoothstep(0.01,0.06,-receiver_offset.y/region.w);
    bool wall_receiver=abs(input.normal.y)<0.35*sqrt(normal2) && light_facing>0.15 &&
        receiver_offset.y<=region.w*0.90 && wall_fade>0.0;
    [branch] if(shadow_options[index].x!=0 && (ground_receiver || wall_receiver) &&
        light_facing>0.05 && range2<region.w*region.w &&
        receiver_offset.y>=-region.w && clip.w>0) {
        [branch] if(all(uv>0) && all(uv<1) && p.z>0 && p.z<1) {
            // Cleared/border depth one means no caster. Compare depth first,
            // then average coverage, preserving foreground/background edges.
            float filtered=(compareShadow(uv+filter_step*float2(-1,-1),p.z-0.0012,index)+
                compareShadow(uv+filter_step*float2(1,-1),p.z-0.0012,index)+
                compareShadow(uv+filter_step*float2(-1,1),p.z-0.0012,index)+
                compareShadow(uv+filter_step*float2(1,1),p.z-0.0012,index))*0.25;
            occluded=1-filtered;
            float edge=saturate((1-range2/(region.w*region.w))*12);
            occluded*=edge*(wall_receiver ? wall_fade : 1.0);
        }
    }
    return occluded;
}
float shadowOcclusion(RoomPixel input) {
    float occlusion=0;
    [unroll] for(int i=0;i<3;i++)
        if(shadow_options[i].x!=0)
            occlusion += sampleShadow(input,i==0?input.shadow_clip0:(i==1?input.shadow_clip1:input.shadow_clip2),shadow_region[i],shadow_direction[i].xyz,i)*shadow_direction[i].w;
    return saturate(occlusion);
}
// Share shading, but keep discard in each entry and one helper return: FXC's
// inliner reports X4000 for the nested multi-return/discard form.
)"
R"(float4 roomSurface(RoomPixel input) {
    float4 result;
    #if RECVX_SHADOW_RECEIVER
    float occlusion=shadowOcclusion(input);
    #else
    float occlusion=0;
    #endif
    // Keep silhouette darkness fixed like the authored oval shadow.  Do not
    // subtract whichever room light happened to be selected; that made the
    // projected color vary with green/bright fixtures and multiple lights.
    float3 shaded=input.lighting;
    if(occlusion>0)shaded *= 1-0.45*occlusion;
    bool modifier_inside=false;
    [loop] for(int v=0;v<(int)modifier_options.x;++v) {
        const int plane_capacity=(int)modifier_options.y;
        const int base=v*(plane_capacity+1);
        bool inside=true;
        const int count=(int)modifier_volume[base+plane_capacity].x;
        [loop] for(int p=0;p<count;++p) {
            if(dot(float4(input.world_position,1),modifier_volume[base+p])>0.0001) {
                inside=false;break;
            }
        }
        // Union of closed volumes: retain the existing3/16 native darkening
        // once per receiver, including overlap. This is not fullGS emulation.
        if(inside) {modifier_inside=true;break;}
    }
    if(modifier_inside)shaded*=0.8125;
    float3 bounce=0;
    [branch] if(direction.w>0) {
        bounce=input.indirect;
        [branch] if(directional_color.w>0)bounce+=localRadiance(lamps[0],input.world_position,input.normal);
        bounce=direction.w*(bounce/(1.0+bounce))*(1-0.45*occlusion)*(modifier_inside?0.8125:1.0);
    }
    // Chest-mounted LEDBeam3 fit. Illuminate texture detail
    // before fog, without changing alpha, depth, or the source light slots.
    float beam=0;
    if(forward_beam.w>0 && mode.y>=0) {
        float3 ray=input.world_position-eye_reduction.xyz;
        float depth=dot(ray,forward_beam.xyz);
        // Fit to the first 45 polar samples. Chord length avoids acos.
        float polar=81.17*sqrt(max(0,2-2*depth*rsqrt(max(0.001,dot(ray,ray)))));
        float profile=exp2(-polar*(0.0389553+0.00295968*polar));
        // World-space cone. Its center can move off screen as the player
        // turns independently of the camera. Do not mask it in clip space.
        beam=forward_beam.w*profile*smoothstep(0.0,0.85,depth)*(1-smoothstep(48.0,162.0,depth));
    }
    if (mode.x != 0) {
        float4 texel = roomTexture.Sample(roomSampler, input.uv);
#if RECVX_HD_COLOR
        texel.rgb = hdColor.Sample(roomSampler, input.uv).rgb;
#endif
        if (mode.y == -2 || mode.y == -3) {
            // H packets retain full integer vertex RGB. Actual GS MODULATE
            // divides by128, clamps the modulated byte, then applies F/256.
            // TCC0 takes raw vertex A; captured framebuffer alpha is ignored.
            // D3D bilinear interpolation is still a presentation adaptation,
            // not the GS fixed-point sampler/rounding implementation.
            float3 sampled_byte = trunc(texel.rgb * 255.0 + 0.05);
            float3 modulated_byte = min(trunc(sampled_byte * input.tint.rgb), 255.0);
            float3 lit = trunc(lerp(fog.rgb * 255.0, modulated_byte,
                input.fog_power / 256.0)) / 255.0;
            result = float4(lit, color.a * input.tint.a);
        } else {
        // The content caller supplies the uploaded texture's alpha range.
        if (temporal.w != 0 && mode.w > 1) {
            // Mixed-alpha characters use a GS byte-domain alpha test.
            // Recover rasterized integer RGBAQ alpha independently of tint's
            // perspective interpolator. Even constant tint.a=1 can arrive
            // just below one; flooring texture128*tint.a would turn opaque
            // texels into alpha127 and leave speckled holes in character Z.
            float gs_alpha = round(texel.a * 255.0) * round(input.gs_alpha) / 128.0;
            texel.a = saturate(floor(gs_alpha) / 128.0);
        } else texel.a = saturate(texel.a * mode.w) * color.a * input.tint.a;
        float3 lit = texel.rgb * shaded * input.tint.rgb;
        lit+=bounce*texel.rgb*(1-saturate(lit));
        if(beam>0)lit+=beam*float3(1.0,0.955,0.86)*(texel.rgb*0.82+0.04)*(1-saturate(lit));
        if (mode.y < 0) lit += fog.rgb;
        else if (mode.y > 0) {
            float fog_rate = saturate(input.fog_power / 255.0);
            lit = lerp(fog.rgb, lit, fog_rate);
        }
        result=float4(lit,texel.a);
        }
    } else {
        // Untextured CNK stores colour in tint, often with white shading.
        // Keep the original tinted fog and leave black vertices black.
        float fog_rate=mode.y!=0?saturate(input.fog_power/255.0):1.0;
        float3 lit=(mode.y!=0?lerp(fog.rgb,shaded,fog_rate):shaded)*input.tint.rgb;
        float3 extra=bounce+beam*float3(0.44,0.42,0.38);
        lit+=extra*saturate(2*input.tint.rgb)*(1-saturate(shaded*input.tint.rgb))*fog_rate;
        result=float4(lit,color.a*input.tint.a);
    }
    return result;
}
// Match shadow_elements exactly; unused RoomVertex semantics remain in the VS input signature.
struct ShadowVertex { float3 position: POSITION; float2 uv: TEXCOORD0; float4 tint: COLOR2; };
struct ShadowPixel { float4 position: SV_Position; float2 uv: TEXCOORD0; float alpha: COLOR0; };
ShadowPixel shadowVertex(ShadowVertex input) {
    ShadowPixel output;output.position=mul(float4(input.position,1),shadow_projection[0]);
    output.uv=input.uv;output.alpha=color.a*input.tint.a;return output;
}
void shadowPixel(ShadowPixel input) {
    float alpha=input.alpha;
    if(mode.x!=0)alpha*=roomTexture.Sample(roomSampler,input.uv).a*mode.w;
    clip(alpha-0.5);
}
// Identical coverage for both alpha passes and for color and velocity.
// Do not change the caster, GS alpha classification or the depth of survivors.
bool shoulderOccluded(RoomPixel input) {
    float depth=max(0.001,input.current_clip.w);
    float2 screen=input.current_clip.xy/depth;
    screen.x*=1.32;
    // Every layer on a ray must use the same screen mask. In particular,
    // a hair card must not uncover an eye or a face behind a clipped scalp.
    bool posed=shoulder_neck.w>0.0;
    float reference=posed ? max(0.0,shoulder_chest.w) : depth;
    float closeDepth=1.0-smoothstep(12.0,16.0,reference);
    float nearEye=1.0-smoothstep(3.25,6.0,reference);
    float central=1.0-smoothstep(0.22,1.1,length(screen));
    float coverage=max(max(nearEye,central*closeDepth),shoulder_eye.w)*saturate(item_direction.w);

    // A double-sided card, eyelid or mouth can face the eye even on the
    // far side. Reject that half of the head and torso independently of the
    // mesh partition, strip order and authored normals. Keep outlying arms.
    float3 ray=input.world_position-shoulder_eye.xyz;
    float ray2=max(dot(ray,ray),0.0001);
    float core=0.0;
    float farSide=0.0;
    if(posed) {
        float3 spine=shoulder_neck.xyz-shoulder_chest.xyz;
        float along=clamp(dot(input.world_position-shoulder_chest.xyz,spine)*shoulder_neck.w,-1.5,1.8);
        float3 offset=input.world_position-(shoulder_chest.xyz+along*spine);
        core=1.0-smoothstep(4.0,9.0,dot(offset,offset));
        farSide=core*smoothstep(0.0,0.35,dot(offset,ray)*rsqrt(ray2));
    }
    float3 a=input.world_position-wrist0.xyz;
    float3 b=input.world_position-wrist1.xyz;
    float hands=max(wrist0.w*(1.0-smoothstep(1.0,3.24,dot(a,a))),
                    wrist1.w*(1.0-smoothstep(1.0,3.24,dot(b,b))));
    coverage*=1.0-hands*(1.0-core)*smoothstep(1.3,2.5,depth);

    // Keep the original normal test for loose hair, sleeves and missing
    // pose data. A clipped near surface must never expose the reverse side.
    float facing=dot(input.normal,ray);
    bool inside=facing>0.0 && facing*facing>0.0004*dot(input.normal,input.normal)*ray2;
    float interior=max(closeDepth,1.0-smoothstep(12.0,16.0,depth));
    coverage=max(coverage,inside ? interior : farSide*interior);
    uint2 p=uint2(input.position.xy);
    uint2 cell=uint2(p.x^p.y,p.y);
    uint rank=((cell.x&1u)<<3u)|((cell.y&1u)<<2u)|(cell.x&2u)|((cell.y&2u)>>1u);
    return coverage>(float(rank)+0.5)/16.0;
}
struct RoomTargets { float4 color: SV_Target0; float4 motion: SV_Target1; };
RoomTargets roomPixel(RoomPixel input) {
    RoomTargets result;
    result.color=roomSurface(input);
    if (mode.x != 0 && mode.y != -3 && result.color.a <= 0) discard;
    if (temporal.w > 0 && result.color.a < 1) discard;
    if (temporal.w < 0 && result.color.a >= 1) discard;
    [branch] if (item_direction.w>0) { if (shoulderOccluded(input)) discard; }
    float2 current=input.current_clip.xy/input.current_clip.w;
    float2 previous=input.previous_clip.xy/max(input.previous_clip.w,0.00001);
    result.motion=float4((previous-current)*float2(0.5,-0.5),
        input.previous_clip.z/max(input.previous_clip.w,0.00001),
        temporal.z!=0 && input.previous_clip.w>0 ? 1:0);
    return result;
}
float4 roomColorPixel(RoomPixel input):SV_Target {
    float4 result=roomSurface(input);
    if (mode.x != 0 && mode.y != -3 && result.a <= 0) discard;
    if (temporal.w > 0 && result.a < 1) discard;
    if (temporal.w < 0 && result.a >= 1) discard;
    [branch] if (item_direction.w>0) { if (shoulderOccluded(input)) discard; }
    return result;
}
)";
    ComPtr<ID3DBlob> vertex, pixel, title_pixel, solid_pixel, message_pixel, room_vertex, room_pixel, diagnostics;
    const UINT flags = D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_WARNINGS_ARE_ERRORS;
    auto compile = [&](const char *entry, const char *profile, ID3DBlob **result)
    {
        const HRESULT hr = D3DCompile(shader, strlen(shader), "recvx_quad", nullptr, nullptr, entry,
                                      profile, flags, 0, result, &diagnostics);
        if (FAILED(hr) && diagnostics)
            fprintf(stderr, "%s\n", static_cast<const char *>(diagnostics->GetBufferPointer()));
        return r.check(hr, entry);
    };
    if (!compile("vertex", "vs_5_0", &vertex) || !compile("pixel", "ps_5_0", &pixel) ||
        !compile("titlePixel", "ps_5_0", &title_pixel) ||
        !compile("messagePixel", "ps_5_0", &message_pixel) ||
        !r.check(r.device->CreatePixelShader(message_pixel->GetBufferPointer(),
                                             message_pixel->GetBufferSize(), nullptr, &r.message_ps),
                 "Create message shader") ||
        !compile("solidPixel", "ps_5_0", &solid_pixel) ||
        !r.check(r.device->CreatePixelShader(solid_pixel->GetBufferPointer(),
                                             solid_pixel->GetBufferSize(), nullptr, &r.solid_ps),
                 "Create solid shader") ||
        !r.check(r.device->CreatePixelShader(title_pixel->GetBufferPointer(),
                                             title_pixel->GetBufferSize(), nullptr, &r.title_ps),
                 "Create Title shader") ||
        !r.check(r.device->CreateVertexShader(vertex->GetBufferPointer(), vertex->GetBufferSize(),
                                              nullptr, &r.vs),
                 "CreateVertexShader") ||
        !r.check(r.device->CreatePixelShader(pixel->GetBufferPointer(), pixel->GetBufferSize(),
                                             nullptr, &r.ps),
                 "CreatePixelShader"))
        return false;
    const char *rotated_shader = R"(
cbuffer Params : register(b0) { float4 rect; float4 uv; float4 tint; float4 title; float4 screenRect; float4 renderSize; };
struct Input { float2 position: POSITION; float2 uv: TEXCOORD0; float4 color: COLOR0; };
struct Output { float4 position: SV_Position; float2 uv: TEXCOORD0; };
Output rotatedVertex(Input input) {
    Output output;
    output.position = float4(2.0 * input.position.x / screenRect.z - 1.0,
                             1.0 - 2.0 * input.position.y / screenRect.w, 0, 1);
    output.position.xy*=rect.xy;
    output.uv = input.uv;
    return output;
}
)";
    ComPtr<ID3DBlob> rotated_vertex;
    if (!r.check(D3DCompile(rotated_shader, strlen(rotated_shader), "recvx_rotated", nullptr,
                            nullptr, "rotatedVertex", "vs_5_0", flags, 0,
                            &rotated_vertex, &diagnostics), "rotatedVertex") ||
        !r.check(r.device->CreateVertexShader(rotated_vertex->GetBufferPointer(),
                                              rotated_vertex->GetBufferSize(), nullptr,
                                              &r.rotated_vs), "Create rotated vertex shader"))
        return false;
    const D3D11_INPUT_ELEMENT_DESC rotated_elements[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 8, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 16, D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    if (!r.check(r.device->CreateInputLayout(rotated_elements, 3,
                                             rotated_vertex->GetBufferPointer(),
                                             rotated_vertex->GetBufferSize(),
                                             &r.rotated_layout), "Create rotated input layout"))
        return false;
    auto compile_room = [&](const char *entry, const char *profile, ID3DBlob **result, bool receiver=true, bool hd=false)
    {
        const D3D_SHADER_MACRO macros[]={{"RECVX_SHADOW_RECEIVER",receiver?"1":"0"},
            {"RECVX_HD_COLOR",hd?"1":"0"},{nullptr,nullptr}};
        const HRESULT hr = D3DCompile(room_shader, strlen(room_shader), "recvx_room", macros,
                                      nullptr, entry, profile, flags, 0, result, &diagnostics);
        if (FAILED(hr) && diagnostics)
            fprintf(stderr, "%s\n", static_cast<const char *>(diagnostics->GetBufferPointer()));
        return hd ? SUCCEEDED(hr) : r.check(hr, entry);
    };
    if (!compile_room("roomVertex", "vs_5_0", &room_vertex) ||
        !compile_room("roomPixel", "ps_5_0", &room_pixel) ||
        !r.check(r.device->CreateVertexShader(room_vertex->GetBufferPointer(), room_vertex->GetBufferSize(),
                                              nullptr, &r.room_vs),
                 "Create room vertex shader") ||
        !r.check(r.device->CreatePixelShader(room_pixel->GetBufferPointer(), room_pixel->GetBufferSize(),
                                             nullptr, &r.room_ps),
                 "Create room pixel shader"))
        return false;
    room_pixel.Reset();
    if(!compile_room("roomColorPixel","ps_5_0",&room_pixel) ||
       !r.check(r.device->CreatePixelShader(room_pixel->GetBufferPointer(),room_pixel->GetBufferSize(),nullptr,&r.room_color_ps),"Room color PS"))return false;
    ComPtr<ID3DBlob> plain_vertex,plain_pixel;
    if(!compile_room("roomVertex","vs_5_0",&plain_vertex,false) ||
       !compile_room("roomPixel","ps_5_0",&plain_pixel,false) ||
       !r.check(r.device->CreateVertexShader(plain_vertex->GetBufferPointer(),plain_vertex->GetBufferSize(),nullptr,&r.room_plain_vs),"Plain room VS") ||
       !r.check(r.device->CreatePixelShader(plain_pixel->GetBufferPointer(),plain_pixel->GetBufferSize(),nullptr,&r.room_plain_ps),"Plain room PS"))return false;
    plain_pixel.Reset();
    if(!compile_room("roomColorPixel","ps_5_0",&plain_pixel,false) ||
       !r.check(r.device->CreatePixelShader(plain_pixel->GetBufferPointer(),plain_pixel->GetBufferSize(),nullptr,&r.room_plain_color_ps),"Plain room color PS"))return false;
    // Do not make the optional shaders a prerequisite for the original renderer.
    r.hd.initialize(r.device.Get(),[&]() {
        for(unsigned receiver=0;receiver<2;++receiver)for(unsigned temporal=0;temporal<2;++temporal) {
            ComPtr<ID3DBlob> blob;
            if(!compile_room(temporal?"roomPixel":"roomColorPixel","ps_5_0",&blob,receiver!=0,true) ||
               FAILED(r.device->CreatePixelShader(blob->GetBufferPointer(),blob->GetBufferSize(),nullptr,
                    &r.hd_room_ps[receiver][temporal])))return false;
        }
        return true;
    });
    const D3D11_INPUT_ELEMENT_DESC room_elements[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R32_FLOAT, 0, 32, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 2, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 36, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"POSITION", 1, DXGI_FORMAT_R32G32B32_FLOAT, 1, 0, D3D11_INPUT_PER_VERTEX_DATA, 0}};
    if (!r.check(r.device->CreateInputLayout(room_elements, 6, room_vertex->GetBufferPointer(),
                                             room_vertex->GetBufferSize(), &r.room_layout),
                 "Create room input layout"))
        return false;
    ComPtr<ID3DBlob> shadow_vertex,shadow_pixel;
    if(!compile_room("shadowVertex","vs_5_0",&shadow_vertex) || !compile_room("shadowPixel","ps_5_0",&shadow_pixel) ||
       !r.check(r.device->CreateVertexShader(shadow_vertex->GetBufferPointer(),shadow_vertex->GetBufferSize(),nullptr,&r.shadow_vs),"Shadow VS") ||
       !r.check(r.device->CreatePixelShader(shadow_pixel->GetBufferPointer(),shadow_pixel->GetBufferSize(),nullptr,&r.shadow_ps),"Shadow PS"))return false;
    const D3D11_INPUT_ELEMENT_DESC shadow_elements[]={
        {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,24,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"COLOR",2,DXGI_FORMAT_R32G32B32A32_FLOAT,0,36,D3D11_INPUT_PER_VERTEX_DATA,0}};
    if(!r.check(r.device->CreateInputLayout(shadow_elements,3,shadow_vertex->GetBufferPointer(),shadow_vertex->GetBufferSize(),&r.shadow_layout),"Shadow layout"))return false;
    D3D11_BUFFER_DESC shadow_cb={};shadow_cb.ByteWidth=336;shadow_cb.Usage=D3D11_USAGE_DYNAMIC;shadow_cb.BindFlags=D3D11_BIND_CONSTANT_BUFFER;shadow_cb.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
    if(!r.check(r.device->CreateBuffer(&shadow_cb,nullptr,&r.shadow_constants),"Shadow constants"))return false;
    static_assert(sizeof(WorldLights)==(1+8*4)*16,"WorldLights b3 packing");
    D3D11_BUFFER_DESC world_cb={};
    world_cb.ByteWidth=sizeof(WorldLights);
    world_cb.Usage=D3D11_USAGE_DEFAULT;
    world_cb.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    const WorldLights empty_lights{};
    D3D11_SUBRESOURCE_DATA initial_lights={&empty_lights,0,0};
    if(!r.check(r.device->CreateBuffer(&world_cb,&initial_lights,&r.world_constants),"World lights"))return false;
    D3D11_BUFFER_DESC modifier_cb=shadow_cb;modifier_cb.ByteWidth=16u;
    if(!r.check(r.device->CreateBuffer(&modifier_cb,nullptr,&r.modifier_constants),"Modifier constants"))return false;
    D3D11_BUFFER_DESC modifier_desc={};modifier_desc.ByteWidth=512u*static_cast<UINT>(sizeof(ModifierVolume));
    modifier_desc.Usage=D3D11_USAGE_DYNAMIC;modifier_desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    modifier_desc.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
    if(!r.check(r.device->CreateBuffer(&modifier_desc,nullptr,&r.modifier_buffer),"Modifier volume buffer"))return false;
    D3D11_SHADER_RESOURCE_VIEW_DESC modifier_view={};modifier_view.Format=DXGI_FORMAT_R32G32B32A32_FLOAT;
    modifier_view.ViewDimension=D3D11_SRV_DIMENSION_BUFFER;modifier_view.Buffer.NumElements=512u*(RECVX_MODIFIER_MAX_PLANES+1u);
    if(!r.check(r.device->CreateShaderResourceView(r.modifier_buffer.Get(),&modifier_view,&r.modifier_srv),"Modifier volume SRV"))return false;
    r.modifier_uploaded_valid=r.modifier_volumes_uploaded_valid=false;
    // Depth-only bilinear PCF comparisons supply the soft footprint. Clear depth
    // means no caster, so a separate mask texture/pass is unnecessary.
    D3D11_SAMPLER_DESC ss={};ss.Filter=D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
    ss.AddressU=ss.AddressV=ss.AddressW=D3D11_TEXTURE_ADDRESS_BORDER;
    for(float &component:ss.BorderColor)component=1;
    ss.ComparisonFunc=D3D11_COMPARISON_LESS_EQUAL;ss.MaxLOD=D3D11_FLOAT32_MAX;
    if(!r.check(r.device->CreateSamplerState(&ss,&r.shadow_sampler),"Shadow comparison sampler"))return false;
    const char *line_shader = R"(
cbuffer LineParams : register(b0) { row_major float4x4 view_projection; float4 padding[18];float4 temporal; };
struct Input { float3 position: POSITION; uint argb: COLOR0; };
struct Output { float4 position: SV_Position; float4 color: COLOR0; };
Output lineVertex(Input input) {
    Output output;
    output.position=mul(float4(input.position,1),view_projection);
    output.position.xy+=temporal.xy*output.position.w;
    output.color=float4((input.argb>>16)&255,(input.argb>>8)&255,input.argb&255,
                        min(255u,((input.argb>>24)*255u)/128u))/255.0;
    return output;
}
float4 linePixel(Output input): SV_Target { return input.color; }
)";
    ComPtr<ID3DBlob> line_vertex, line_pixel;
    if (!r.check(D3DCompile(line_shader,strlen(line_shader),"recvx_spark_line",nullptr,nullptr,
        "lineVertex","vs_5_0",flags,0,&line_vertex,&diagnostics),"lineVertex") ||
        !r.check(D3DCompile(line_shader,strlen(line_shader),"recvx_spark_line",nullptr,nullptr,
        "linePixel","ps_5_0",flags,0,&line_pixel,&diagnostics),"linePixel") ||
        !r.check(r.device->CreateVertexShader(line_vertex->GetBufferPointer(),line_vertex->GetBufferSize(),
        nullptr,&r.line_vs),"Create line VS") ||
        !r.check(r.device->CreatePixelShader(line_pixel->GetBufferPointer(),line_pixel->GetBufferSize(),
        nullptr,&r.line_ps),"Create line PS")) return false;
    const D3D11_INPUT_ELEMENT_DESC line_elements[] = {
        {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"COLOR",0,DXGI_FORMAT_R32_UINT,0,12,D3D11_INPUT_PER_VERTEX_DATA,0}};
    D3D11_BUFFER_DESC line_buffer={};
    line_buffer.ByteWidth=8192*sizeof(LineVertex);line_buffer.Usage=D3D11_USAGE_DYNAMIC;
    line_buffer.BindFlags=D3D11_BIND_VERTEX_BUFFER;line_buffer.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
    if(!r.check(r.device->CreateInputLayout(line_elements,2,line_vertex->GetBufferPointer(),
        line_vertex->GetBufferSize(),&r.line_layout),"Create line layout") ||
       !r.check(r.device->CreateBuffer(&line_buffer,nullptr,&r.line_vertices),"Create line buffer"))return false;
    D3D11_BUFFER_DESC room_cb = {};
    room_cb.ByteWidth = 128 * sizeof(float);
    room_cb.Usage = D3D11_USAGE_DYNAMIC;
    room_cb.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    room_cb.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    if (!r.check(r.device->CreateBuffer(&room_cb, nullptr, &r.room_constants),
                 "Create room constants"))
        return false;
    for(auto &buffer:r.split_constants)
        if(!r.check(r.device->CreateBuffer(&room_cb,nullptr,&buffer),"Create OT alpha constants"))return false;
    D3D11_BUFFER_DESC cb = {};
    cb.ByteWidth = 96;
    cb.Usage = D3D11_USAGE_DEFAULT;
    cb.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    if (!r.check(r.device->CreateBuffer(&cb, nullptr, &r.constants), "Create constants"))
        return false;
    D3D11_SAMPLER_DESC sampler = {};
    sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.MaxLOD = D3D11_FLOAT32_MAX;
    sampler.ComparisonFunc = D3D11_COMPARISON_NEVER;
    if (!r.check(r.device->CreateSamplerState(&sampler, &r.point), "Point sampler"))
        return false;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    if (!r.check(r.device->CreateSamplerState(&sampler, &r.point_repeat), "Point repeat sampler"))
        return false;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    if (!r.check(r.device->CreateSamplerState(&sampler, &r.linear), "Linear sampler"))
        return false;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    if (!r.check(r.device->CreateSamplerState(&sampler, &r.linear_repeat), "Linear repeat sampler"))
        return false;
    D3D11_BLEND_DESC blend = {};
    blend.IndependentBlendEnable=TRUE;
    blend.RenderTarget[1].RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;
    auto &b = blend.RenderTarget[0];
    b.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (!r.check(r.device->CreateBlendState(&blend, &r.opaque), "Opaque state"))
        return false;
    b.BlendEnable = TRUE;
    b.SrcBlend = D3D11_BLEND_SRC_ALPHA;
    b.DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    b.BlendOp = b.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    b.SrcBlendAlpha = D3D11_BLEND_ONE;
    b.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    if (!r.check(r.device->CreateBlendState(&blend, &r.alpha), "Straight alpha state"))
        return false;
    b.DestBlend = D3D11_BLEND_ONE;
    if (!r.check(r.device->CreateBlendState(&blend, &r.additive), "Additive effect state"))
        return false;
    // alpha_tbl[11][3]=0x46: RGB=(0-Cd)*As+Cd. Preserve the native
    // framebuffer-alpha convention independently of this exact RGB equation.
    b.SrcBlend = D3D11_BLEND_ZERO;
    b.DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    if (!r.check(r.device->CreateBlendState(&blend, &r.destination_attenuate), "Destination attenuation state"))
        return false;
    D3D11_RASTERIZER_DESC raster = {};
    raster.FillMode = D3D11_FILL_SOLID;
    raster.CullMode = D3D11_CULL_NONE;
    raster.DepthClipEnable = TRUE;
    raster.MultisampleEnable = TRUE;
    D3D11_DEPTH_STENCIL_DESC depth = {};
    if (!r.check(r.device->CreateRasterizerState(&raster, &r.raster), "Raster state") ||
        !r.check(r.device->CreateDepthStencilState(&depth, &r.depth), "Depth-disabled state"))
        return false;
    D3D11_RASTERIZER_DESC sr=raster;sr.MultisampleEnable=FALSE;
    sr.DepthBias=160;sr.SlopeScaledDepthBias=1.5f;
    if(!r.check(r.device->CreateRasterizerState(&sr,&r.shadow_raster),"Shadow bias raster"))return false;
    D3D11_DEPTH_STENCIL_DESC sd={};sd.DepthEnable=TRUE;
    sd.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ALL;sd.DepthFunc=D3D11_COMPARISON_LESS_EQUAL;
    if(!r.check(r.device->CreateDepthStencilState(&sd,&r.shadow_depth),"Shadow depth state"))return false;
    raster.ScissorEnable = TRUE;
    if(!r.check(r.device->CreateRasterizerState(&raster,&r.raster_scissor), "Item scissor raster state"))return false;
    depth.DepthEnable = TRUE;
    depth.DepthFunc = D3D11_COMPARISON_GREATER_EQUAL;
    depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    if (!r.check(r.device->CreateDepthStencilState(&depth, &r.depth_write), "Title depth write"))
        return false;
    depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    if(!r.check(r.device->CreateDepthStencilState(&depth, &r.depth_read), "Title depth read"))return false;
    const char *post_shader=R"(
cbuffer Post : register(b0) { float4 texel; float4 jitter; };
Texture2D colorTexture:register(t0); Texture2D motionTexture:register(t1);
Texture2D depthTexture:register(t2); Texture2D historyTexture:register(t3);
Texture2D historyDepth:register(t4); SamplerState sampleState:register(s0); SamplerState pointState:register(s1);
struct Output {float4 position:SV_Position;float2 uv:TEXCOORD0;};
Output postVertex(uint id:SV_VertexID) {
    Output o; o.uv=float2((id<<1)&2,id&2);
    o.position=float4(o.uv*float2(2,-2)+float2(-1,1),0,1);return o;
}
float4 copyPixel(Output i):SV_Target {return colorTexture.SampleLevel(sampleState,i.uv,0);}
float4 maskPixel(Output i):SV_Target {return 1-colorTexture.SampleLevel(sampleState,i.uv,0).w;}
float luma(float3 c) {return dot(c,float3(0.299,0.587,0.114));}
float4 fxaaPixel(Output i):SV_Target {
    float2 uv=i.uv,d=texel.xy;
    float4 center=colorTexture.SampleLevel(sampleState,uv,0);
    float nw=luma(colorTexture.SampleLevel(sampleState,uv+float2(-1,-1)*d,0).rgb);
    float ne=luma(colorTexture.SampleLevel(sampleState,uv+float2(1,-1)*d,0).rgb);
    float sw=luma(colorTexture.SampleLevel(sampleState,uv+float2(-1,1)*d,0).rgb);
    float se=luma(colorTexture.SampleLevel(sampleState,uv+d,0).rgb),m=luma(center.rgb);
    float lo=min(m,min(min(nw,ne),min(sw,se))),hi=max(m,max(max(nw,ne),max(sw,se)));
    if(hi-lo<max(0.0312,hi*0.125))return center;
    float2 dir=float2(-((nw+ne)-(sw+se)),(nw+sw)-(ne+se));
    float reduce=max((nw+ne+sw+se)*0.03125,0.0078125);
    dir=clamp(dir/(min(abs(dir.x),abs(dir.y))+reduce),-8,8)*d;
    float3 a=0.5*(colorTexture.SampleLevel(sampleState,uv-dir/6,0).rgb+
                         colorTexture.SampleLevel(sampleState,uv+dir/6,0).rgb);
    float3 b=a*0.5+0.25*(colorTexture.SampleLevel(sampleState,uv-dir*0.5,0).rgb+
                                      colorTexture.SampleLevel(sampleState,uv+dir*0.5,0).rgb);
    float lb=luma(b);return float4(lb<lo || lb>hi ? a:b,center.a);
}
float4 taaPixel(Output i):SV_Target {
    float2 uv=i.uv+jitter.xy;
    float4 current=colorTexture.SampleLevel(sampleState,uv,0);
    float4 mv=motionTexture.SampleLevel(pointState,uv,0);
    float2 previous=i.uv+mv.xy;
    float oldDepth=historyDepth.SampleLevel(pointState,previous+jitter.zw,0).r;
    if(texel.z==0 || mv.w<0.99 || any(previous<=0) || any(previous>=1) ||
       abs(oldDepth-mv.z)>max(0.0002,abs(mv.z)*0.01))return current;
    float3 lo=current.rgb,hi=current.rgb;
    [unroll] for(int y=-1;y<=1;y++) [unroll] for(int x=-1;x<=1;x++) {
        float3 c=colorTexture.SampleLevel(sampleState,uv+float2(x,y)*texel.xy,0).rgb;
        lo=min(lo,c);hi=max(hi,c);
    }
    float3 old=clamp(historyTexture.SampleLevel(sampleState,previous,0).rgb,lo,hi);
    return float4(lerp(current.rgb,old,0.9),current.a);
}
)";
    auto post_compile=[&](const char *entry,const char *profile,ID3DBlob **blob) {
        diagnostics.Reset();
        HRESULT hr=D3DCompile(post_shader,strlen(post_shader),"recvx_post",nullptr,nullptr,
            entry,profile,flags,0,blob,&diagnostics);
        if(FAILED(hr) && diagnostics)fprintf(stderr,"%s\n",static_cast<const char*>(diagnostics->GetBufferPointer()));
        return r.check(hr,entry);
    };
    ComPtr<ID3DBlob> post_vertex,post_pixel;
    if(!post_compile("postVertex","vs_5_0",&post_vertex) ||
       !r.check(r.device->CreateVertexShader(post_vertex->GetBufferPointer(),post_vertex->GetBufferSize(),nullptr,&r.post_vs),"Post VS"))return false;
    const char *entries[]={"copyPixel","fxaaPixel","taaPixel","maskPixel"};
    ID3D11PixelShader **outputs[]={r.copy_ps.GetAddressOf(),r.fxaa_ps.GetAddressOf(),r.taa_ps.GetAddressOf(),r.mask_ps.GetAddressOf()};
    for(unsigned i=0;i<4;i++) {
        post_pixel.Reset();
        if(!post_compile(entries[i],"ps_5_0",&post_pixel) ||
            !r.check(r.device->CreatePixelShader(post_pixel->GetBufferPointer(),post_pixel->GetBufferSize(),nullptr,outputs[i]),entries[i]))return false;
    }
    cb.ByteWidth=32;
    return r.check(r.device->CreateBuffer(&cb,nullptr,&r.post_constants),"Post constants");
}

bool QuadRenderer::modifier_volumes(const ModifierVolume *volumes,unsigned count)
{
    // 旧入口的主视图和镜面共用同一组只读体积。
    return modifier_volume_views(volumes,count,volumes,count);
}

bool QuadRenderer::modifier_volume_views(const ModifierVolume *main_volumes,unsigned main_count,
    const ModifierVolume *mirror_volumes,unsigned mirror_count)
{
    auto &r=*impl;
    if(main_count>512u || mirror_count>512u || (main_count && !main_volumes) ||
       (mirror_count && !mirror_volumes) || source_ot_pending() || r.source_active ||
       r.shadow_collecting || r.shadow_replaying || !r.scene_projection)
        return r.invalid("renderer.modifier.volume: invalid frame admission");
    const auto valid=[](const ModifierVolume *volumes,unsigned count) {
        for(unsigned v=0;v<count;++v) {
            const auto &volume=volumes[v];
            if(!std::isfinite(volume.plane_count) || volume.plane_count<1 || volume.plane_count>static_cast<float>(RECVX_MODIFIER_MAX_PLANES) ||
               volume.plane_count!=std::floor(volume.plane_count))return false;
            for(unsigned p=0;p<RECVX_MODIFIER_MAX_PLANES;++p)for(unsigned c=0;c<4u;++c)
                if(!std::isfinite(volume.planes[p][c]))return false;
            for(float value:volume.reserved)if(value!=0)return false;
        }
        return true;
    };
    if(!valid(main_volumes,main_count) || !valid(mirror_volumes,mirror_count))
        return r.invalid("renderer.modifier.volume: invalid derived planes");
    // 发布前为两组视图和上传副本预留空间。任一分配失败都保留上次的值。
    try {
        r.modifier_volumes.reserve(main_count);
        r.mirror_modifier_volumes.reserve(mirror_count);
        r.modifier_uploaded_volumes.reserve((std::max)(main_count, mirror_count));
    } catch(const std::bad_alloc &) {
        return r.invalid("renderer.modifier.volume: view storage refused");
    }
    // 只复制平面数值，不持有房间或角色指针。
    if(main_count)r.modifier_volumes.assign(main_volumes,main_volumes+main_count);
    else r.modifier_volumes.clear();
    if(mirror_count)r.mirror_modifier_volumes.assign(mirror_volumes,mirror_volumes+mirror_count);
    else r.mirror_modifier_volumes.clear();
    return true;
}

bool QuadRenderer::hd_textures_available() const
{
    return impl->hd.available();
}

void QuadRenderer::hd_textures(bool enabled)
{
    impl->options.hd_textures=enabled;
}

void QuadRenderer::character_shadows(CharacterShadows mode)
{
    auto &r=*impl;
    if(mode!=r.options.character_shadows && source_ot_pending()) {
        r.invalid("renderer.source-ot.pending: shadow replacement requires explicit retirement");return;
    }
    if(mode!=r.options.character_shadows) {
        r.invalidate_scene_projection();
        r.options.character_shadows=mode;r.history_reset=true;r.history_valid=false;
        r.shadow_draws.clear();r.shadow_draw_count=0;r.shadow_queue_failed=false;
        r.shadow_gpu_vertices.clear();r.shadow_gpu_indices.clear();
        r.shadow_collecting=r.shadow_receiving=r.shadow_depth_pass=false;
        r.shadow_role=ShadowRole::Occluder;
        r.shadow_debug=ShadowDebugInfo{};r.shadow_debug_frame_valid=false;r.shadow_debug_miss_frames=0;
        r.shadow_stable_target=-2;r.shadow_direction_valid=false;r.shadow_center_valid=false;r.shadow_direction_time={};
        r.shadow_history.clear();r.shadow_group_count=0;r.shadow_active_groups=0;
        if(r.context) {
            ID3D11ShaderResourceView *empty[3]={};r.context->PSSetShaderResources(1,3,empty);
            r.context->OMSetRenderTargets(0,nullptr,nullptr);
        }
        for(unsigned i=0;i<Impl::shadow_capacity;++i){r.shadow_srv[i].Reset();r.shadow_dsv[i].Reset();r.shadow_map[i].Reset();}

    }
}
bool QuadRenderer::silhouette_shadows() const
{
    return impl->options.character_shadows==CharacterShadows::Silhouette;
}
QuadRenderer::ShadowRole QuadRenderer::shadow_role(ShadowRole role)
{
    auto &r=*impl;const auto previous=r.shadow_role;r.shadow_role=role;return previous;
}
uint64_t QuadRenderer::shadow_group(uint64_t group_id, const float *anchor, const float *posed_anchor)
{
    auto &r=*impl; const uint64_t previous=r.shadow_group_id;
    r.shadow_group_id=group_id;
    if (r.shadow_collecting && r.shadow_role==ShadowRole::Caster && group_id) {
        unsigned index=0;
        for(;index<r.shadow_group_count && r.shadow_groups[index].id!=group_id;++index) {}
        if(index==r.shadow_group_count && index<Impl::shadow_capacity) {
            r.caster_bounds[index]=Impl::CasterBounds{};
            auto &group=r.shadow_groups[r.shadow_group_count++];
            const auto old=r.shadow_history.find(group_id);
            group=old==r.shadow_history.end()?Impl::ShadowGroupState{}:old->second;
            group.id=group_id;group.has_anchor=false;group.has_posed_anchor=false;
        }
        if(index<r.shadow_group_count && anchor && std::isfinite(anchor[0]) &&
            std::isfinite(anchor[1]) && std::isfinite(anchor[2])) {
            auto &group=r.shadow_groups[index];
            std::copy_n(anchor,3,group.anchor);group.has_anchor=true;
        }
        if(index<r.shadow_group_count && posed_anchor && std::isfinite(posed_anchor[0]) &&
            std::isfinite(posed_anchor[1]) && std::isfinite(posed_anchor[2])) {
            auto &group=r.shadow_groups[index];
            std::copy_n(posed_anchor,3,group.posed_anchor);group.has_posed_anchor=true;
        }
    }
    return previous;
}
void QuadRenderer::cancel_character_shadows()
{
    auto &r=*impl;
    if(r.shadow_collecting) {
        // Aborted collection may not publish state. Successful per-frame
        // cleanup below releases packets without discarding temporal history.
        r.shadow_draws.clear();r.shadow_history.clear();r.shadow_debug=ShadowDebugInfo{};
        r.shadow_gpu_vertices.clear();r.shadow_gpu_indices.clear();
    }
    r.shadow_queue_failed=false;
    r.shadow_draw_count=0;r.shadow_role=ShadowRole::Occluder;
    r.shadow_group_id=0;r.shadow_group_count=0;
    if(r.shadow_collecting || r.shadow_receiving || r.shadow_depth_pass) {
        r.shadow_collecting=r.shadow_receiving=r.shadow_depth_pass=false;
        if(r.context) {
            r.context->OMSetRenderTargets(0,nullptr,nullptr);
            ID3D11ShaderResourceView *empty[3]={};r.context->PSSetShaderResources(1,3,empty);
        }
    }
}
bool QuadRenderer::shadow_debug_info(ShadowDebugInfo &info) const
{
    info=impl->shadow_debug;
    const auto owner=impl->shadow_history.find(info.actor_owner);
    if(owner==impl->shadow_history.end() ||
       std::chrono::duration<double>(std::chrono::steady_clock::now()-owner->second.direction_time).count()>0.5)
        info.valid=false;
    return info.valid;
}
bool QuadRenderer::draw_shadow_debug(const float view_projection[16])
{
    auto &r=*impl;
    if(!r.shadow_debug.valid || (r.shadow_debug.target==-2 && !r.shadow_debug.fading) ||
       !view_projection || r.scene_finished)return true;
    const auto &d=r.shadow_debug;
    std::vector<LineVertex> lines;
    const float radius=(std::max)((r.shadow_group_count ? r.shadow_groups[0].region[3] : r.shadow_region[3])*0.10f,0.08f);
    const uint32_t red=0xffff3030u,green=0xff40ff60u;
    auto segment=[&](const float a[3],const float b[3],uint32_t color) {
        lines.push_back({a[0],a[1],a[2],color});lines.push_back({b[0],b[1],b[2],color});
    };
    for(unsigned ring=0;ring<3;++ring) {
        const unsigned axis0=(ring+1)%3,axis1=(ring+2)%3;
        for(unsigned i=0;i<16;++i) {
            const float a=6.28318530718f*float(i)/16.0f;
            const float b=6.28318530718f*float(i+1)/16.0f;
            float p[3]={d.light_position[0],d.light_position[1],d.light_position[2]};
            float q[3]= {p[0],p[1],p[2]};
            p[axis0]+=std::cos(a)*radius;p[axis1]+=std::sin(a)*radius;
            q[axis0]+=std::cos(b)*radius;q[axis1]+=std::sin(b)*radius;
            segment(p,q,red);
        }
    }
    const float length=(std::max)((r.shadow_group_count ? r.shadow_groups[0].region[3] : r.shadow_region[3])*0.85f,0.5f);
    float tip[3]={d.anchor[0]+d.direction[0]*length,d.anchor[1]+d.direction[1]*length,
        d.anchor[2]+d.direction[2]*length};
    segment(d.anchor,tip,green);
    float side[3]={d.direction[2],0.0f,-d.direction[0]};
    const float side_len=std::sqrt(side[0]*side[0]+side[2]*side[2]);
    if(side_len>0.0001f) { side[0]/=side_len;side[2]/=side_len; }
    else { side[0]=1.0f;side[2]=0.0f; }
    const float head=length*0.16f;
    float h0[3]={tip[0]-d.direction[0]*head+side[0]*head*0.55f,
        tip[1]-d.direction[1]*head,tip[2]-d.direction[2]*head+side[2]*head*0.55f};
    float h1[3]={tip[0]-d.direction[0]*head-side[0]*head*0.55f,
        tip[1]-d.direction[1]*head,tip[2]-d.direction[2]*head-side[2]*head*0.55f};
    segment(tip,h0,green);segment(tip,h1,green);
    return draw_lines(lines.data(),static_cast<unsigned>(lines.size()),view_projection,false);
}
bool QuadRenderer::begin_character_shadows(const RoomLighting &lights, const float *player_position,
    const float *lighter_position)
{
    auto &r=*impl;
    if(!silhouette_shadows() || !r.device || !r.rtv || r.scene_finished || r.shadow_collecting || r.shadow_replaying || lights.count>4)
        return r.invalid("renderer.character-shadow.begin: invalid scene/light owner");
    for(unsigned axis=0;axis<3;++axis)
        if(!std::isfinite(lights.direction[axis]) || !std::isfinite(lights.directional_rgb[axis]))
            return r.invalid("renderer.character-shadow.light: non-finite directional source");
    for(unsigned i=0;i<lights.count;++i) {
        const auto &point=lights.points[i];
        for(unsigned axis=0;axis<3;++axis)
            if(!std::isfinite(point.position[axis]) || !std::isfinite(point.rgb[axis]))
                return r.invalid("renderer.character-shadow.light: non-finite point source");
        const float near2=point.squared_ranges?point.near_squared:point.near_range*point.near_range;
        const float far2=point.squared_ranges?point.far_squared:point.far_range*point.far_range;
        if(!std::isfinite(near2) || !std::isfinite(far2) || near2<0 || far2<0)
            return r.invalid("renderer.character-shadow.light: invalid squared ranges");
    }
    for(unsigned axis=0;axis<3;++axis)
        if((player_position && !std::isfinite(player_position[axis])) ||
           (lighter_position && !std::isfinite(lighter_position[axis])))
            return r.invalid("renderer.character-shadow.anchor: non-finite source position");
    r.shadow_has_player=player_position!=nullptr;r.shadow_has_lighter=player_position && lighter_position;
    if(player_position)std::copy_n(player_position,3,r.shadow_player);
    if(lighter_position)std::copy_n(lighter_position,3,r.shadow_lighter);
    r.shadow_lights=lights;r.shadow_draw_count=0;
    r.shadow_gpu_vertices.clear();r.shadow_gpu_indices.clear();
    if(r.shadow_warmup_frames) {
        --r.shadow_warmup_frames;
        r.shadow_collecting=false;r.shadow_receiving=false;r.shadow_role=ShadowRole::Occluder;
        return true;
    }
    r.shadow_group_id=0;r.shadow_group_count=0;
    const auto now=std::chrono::steady_clock::now();
    for(auto it=r.shadow_history.begin();it!=r.shadow_history.end();) {
        if(std::chrono::duration<double>(now-it->second.direction_time).count()>0.5)
            it=r.shadow_history.erase(it);
        else ++it;
    }
    for(auto &group:r.shadow_groups)group=Impl::ShadowGroupState{};
    r.shadow_debug_frame_valid=false;
    r.shadow_target=-2;r.shadow_collecting=true;r.shadow_role=ShadowRole::Occluder;
    return true;
}
bool QuadRenderer::end_character_shadows()
try {
    auto &r=*impl;
    if(!r.shadow_collecting)return true;
    // 部分写入由原取消路径退休，不能将此前的前缀当成完整帧。
    if(r.shadow_queue_failed)return false;
    r.shadow_collecting=false;
    // Replay the sealed frame arrays. Release all borrowed SRVs on every exit.
    // No pointers into actor/room/decode arenas survive the presentation call.
    r.shadow_draws.resize(r.shadow_draw_count);
    auto &packets=r.shadow_draws;r.shadow_draw_count=0;
    const auto &gpu_vertices=r.shadow_gpu_vertices;
    const auto &gpu_indices=r.shadow_gpu_indices;
    const auto shadow_begin=std::chrono::steady_clock::now();
    const auto saved_motion=r.motion_id;const auto saved_role=r.shadow_role;
    struct Restore {
        Impl &r; uint64_t motion; ShadowRole role;
        ~Restore() {
            r.motion_id=motion;r.shadow_role=role;
            for(auto &draw:r.shadow_draws)draw.texture.Reset();
            r.shadow_gpu_vertices.clear();r.shadow_gpu_indices.clear();
            r.shadow_replaying=false;r.shadow_depth_pass=r.shadow_receiving=false;
            r.replay_bindings={};
            r.shadow_constant_stream=false;
            r.context->OMSetRenderTargets(0,nullptr,nullptr);
            ID3D11ShaderResourceView *empty[3]={};r.context->PSSetShaderResources(1,3,empty);
        }
    } restore{r,saved_motion,saved_role};
    unsigned casters=0;
    for(const auto &draw:packets)
        if(draw.role==ShadowRole::Caster && draw.depth_write && !draw.additive)++casters;
    /* Build an independent light basis for each actor group.  Group identity
     * comes from the source actor pool/motion scope, so attachments remain in
     * the same group as their owning character. */
    r.shadow_debug_frame_valid=false;
    unsigned caster_vertices=0;
    for(unsigned gi=0; gi<r.shadow_group_count; ++gi) {
        auto &g=r.shadow_groups[gi];
        const auto &extent_source=r.caster_bounds[gi];
        if(!extent_source.vertices){g.valid=false;r.shadow_history.erase(g.id);continue;}
        caster_vertices+=extent_source.vertices;
        const auto &minv=extent_source.low;
        const auto &maxv=extent_source.high;
        float center_g[3]={};float radius_g=0;for(unsigned a=0;a<3;++a){center_g[a]=(minv[a]+maxv[a])*0.5f;float h=(maxv[a]-minv[a])*0.5f;radius_g+=h*h;}radius_g=std::sqrt(radius_g);
        if(!std::isfinite(radius_g)||radius_g<=0.0001f){g.valid=false;r.shadow_history.erase(g.id);continue;}
        const float *anchor_g=g.has_anchor?g.anchor:center_g;
        const auto now=std::chrono::steady_clock::now();
        float anchor_jump2=0;
        for(unsigned a=0;a<3;++a){const float delta=anchor_g[a]-g.previous_anchor[a];anchor_jump2+=delta*delta;}
        if(g.anchor_valid && anchor_jump2>g.region[3]*g.region[3]) {
            // Teleport/reused owner: do not sweep the old direction across a cut.
            g.direction_valid=false;g.valid=false;g.stable_source=UINT64_MAX;g.pending_source=UINT64_MAX;
        }
        std::copy_n(anchor_g,3,g.previous_anchor);g.anchor_valid=true;
        const double elapsed=g.direction_time.time_since_epoch().count()==0?1.0:
            std::chrono::duration<double>(now-g.direction_time).count();
        const float alpha=!g.direction_valid || elapsed>=0.5?1.0f:
            1.0f-std::exp(-static_cast<float>((std::max)(elapsed,0.0))/0.10f);
        // Fixed, unanimated lighter calibration: RGB published by Monitor's
        // lighter owner. The overridden flame shadow itself always has weight 1.
        constexpr float lighter_reference=0.2126f*3.16f+0.7152f*2.06f+0.0722f*0.7f;
        float scores[4]={};uint64_t keys[4]={};int target=-2,current=-2;
        float best=0;unsigned excluded=0;
        for(unsigned li=0;li<r.shadow_lights.count;++li) {
            const auto &point=r.shadow_lights.points[li];
            // Source-authored flashing remains in material illumination only.
            if(point.source_type>=10u && point.source_type<=12u){++excluded;continue;}
            keys[li]=point.source_record==UINT32_MAX?(0x200000000ull+li):
                (uint64_t(point.source_event)<<32)|point.source_record;
            float d2=0;
            for(unsigned a=0;a<3;++a){const float delta=anchor_g[a]-point.position[a];d2+=delta*delta;}
            const float near2=point.squared_ranges?point.near_squared:point.near_range*point.near_range;
            const float far2=point.squared_ranges?point.far_squared:point.far_range*point.far_range;
            const float luminance=(std::max)(0.0f,0.2126f*point.rgb[0]+0.7152f*point.rgb[1]+0.0722f*point.rgb[2]);
            // Same radial attenuation as the room shader, without a surface
            // normal term: a character is not one arbitrarily oriented polygon.
            const float attenuation=d2<=far2?(d2<=near2?1.0f:near2/(std::max)(d2,0.000001f)):0.0f;
            scores[li]=luminance*attenuation/lighter_reference;
            if(keys[li]==g.stable_source)current=int(li);
            if(scores[li]>0.000001f && scores[li]>best){best=scores[li];target=int(li);}
        }
        bool switching=false;
        if(r.shadow_has_lighter) {
            target=-3;g.pending_source=UINT64_MAX;
        } else if(current>=0 && target>=0 && target!=current) {
            // Reject near-ties; require a sustained 20% advantage before
            // handing one character's sole shadow to another light owner.
            if(best>(std::max)(scores[current]*1.20f,0.000001f)) {
                if(g.pending_source!=keys[target]){g.pending_source=keys[target];g.switch_time=now;}
                switching=std::chrono::duration<double>(now-g.switch_time).count()<0.15;
                if(switching)target=current;
                else g.pending_source=UINT64_MAX;
            } else {target=current;g.pending_source=UINT64_MAX;}
        } else g.pending_source=UINT64_MAX;
        float light[3]={};float target_strength=g.strength, target_visibility=0;
        if(target==-3) {
            std::copy_n(r.shadow_lighter,3,light);target_strength=0.45f;target_visibility=1;
            g.stable_source=UINT64_MAX-1;g.source_record=UINT32_MAX;g.source_type=4;g.source_event=false;
            const float flame_rgb[3]={3.16f,2.06f,0.7f};std::copy_n(flame_rgb,3,g.light_rgb);
        } else if(target>=0) {
            const auto &point=r.shadow_lights.points[target];
            std::copy_n(point.position,3,light);std::copy_n(point.rgb,3,g.light_rgb);
            // Rank by raw irradiance above; map only the selected light to
            // display darkness. Weak ordinary lights retain a readable silhouette.
            const float effective=scores[target];
            const float x=std::clamp(effective/0.5f,0.0f,1.0f);
            target_strength=0.14f+0.28f*std::sqrt(x);
            const float admission=std::clamp((effective-0.001f)/0.009f,0.0f,1.0f);
            target_visibility=admission*admission*(3.0f-2.0f*admission);
            g.stable_source=keys[target];g.source_record=point.source_record;
            g.source_type=point.source_type;g.source_event=point.source_event;
        }
        // Authored cinematic motion can place the mesh far from a zero logical
        // work position. Use its evaluated world root for projection direction.
        const float *direction_anchor=g.has_posed_anchor?g.posed_anchor:anchor_g;
        float yaw=g.yaw;
        if(target!=-2) {
            const float dx=direction_anchor[0]-light[0],dz=direction_anchor[2]-light[2];
            const float horizontal=std::sqrt(dx*dx+dz*dz);
            const float target_yaw=horizontal>0.0001f?std::atan2(dz,dx):g.yaw;
            yaw=g.direction_valid?g.yaw+std::remainder(target_yaw-g.yaw,6.28318530718f)*alpha:target_yaw;
            std::copy_n(light,3,g.light_position);
            g.direction_valid=true;
        }
        // At most one projection per actor. A lost/disabled owner fades its
        // existing direction to zero; it never becomes a fresh candidate.
        // Retain the mapped strength when a light disappears, fading visibility
        // to zero instead of clamping every fading pixel to the strength floor.
        const bool has_history=g.direction_time.time_since_epoch().count()!=0;
        g.strength=has_history?g.strength+(target_strength-g.strength)*alpha:target_strength;
        g.visibility=has_history?g.visibility+(target_visibility-g.visibility)*alpha:target_visibility;
        // Shader keeps the shared 45% combined-darkness ceiling. Per-character
        // ordinary strength is at most 42%; the lighter remains 45%.
        g.weight=std::clamp(g.strength*g.visibility/0.45f,0.0f,1.0f);
        g.valid=g.direction_valid && g.weight>0.001f;
        g.target=target;g.yaw=yaw;g.direction_time=now;
        constexpr float diagonal=0.70710678118f; // Fixed 45 degree elevation.
        g.direction[0]=std::cos(yaw)*diagonal;g.direction[1]=-diagonal;g.direction[2]=std::sin(yaw)*diagonal;
        std::copy_n(center_g,3,g.center);
        g.region[0]=center_g[0];g.region[1]=minv[1];g.region[2]=center_g[2];
        g.region[3]=(std::max)(radius_g*4.0f,2.0f);
        r.shadow_history[g.id]=g;
        if(r.shadow_history.size()>Impl::shadow_capacity) {
            auto oldest=r.shadow_history.begin();
            for(auto it=r.shadow_history.begin();it!=r.shadow_history.end();++it)
                if(it->second.direction_time<oldest->second.direction_time)oldest=it;
            r.shadow_history.erase(oldest);
        }
        if(!r.shadow_debug_frame_valid) {
            auto &debug=r.shadow_debug;debug=ShadowDebugInfo{};debug.valid=true;debug.target=target;debug.actor_owner=g.id;
            debug.source_record=g.source_record;debug.source_type=g.source_type;debug.source_event=g.source_event;
            debug.candidates=r.shadow_lights.count-excluded;debug.excluded=excluded;
            debug.effective_brightness=target>=0?scores[target]:(target==-3?1.0f:0.0f);
            debug.switching=switching;debug.fading=target_visibility<g.visibility && g.valid;
            std::copy_n(g.light_position,3,debug.light_position);std::copy_n(g.light_rgb,3,debug.light_rgb);
            std::copy_n(g.direction,3,debug.direction);std::copy_n(direction_anchor,3,debug.anchor);
            debug.shadow_strength=g.strength*g.visibility;debug.visibility=g.visibility;r.shadow_debug_frame_valid=true;
        }
        // The posed bounding sphere encloses every caster in any light basis.
        // Five percent padding covers the PCF footprint; the old 2.5x radius
        // wasted most texels on empty space and magnified silhouette steps.
        float right[3]={std::sin(yaw),0,-std::cos(yaw)},up[3]={g.direction[1]*right[2]-g.direction[2]*right[1],g.direction[2]*right[0]-g.direction[0]*right[2],g.direction[0]*right[1]-g.direction[1]*right[0]},view[16]={};for(unsigned a=0;a<3;++a){view[a*4]=right[a];view[a*4+1]=up[a];view[a*4+2]=g.direction[a];view[12]-=center_g[a]*right[a];view[13]-=center_g[a]*up[a];view[14]-=center_g[a]*g.direction[a];}view[15]=1;float extent=radius_g*1.05f,proj[16]={};proj[0]=proj[5]=1/extent;proj[10]=1/(8*radius_g);proj[14]=0.5f;proj[15]=1;for(unsigned row=0;row<4;++row)for(unsigned col=0;col<4;++col){float value=0;for(unsigned k=0;k<4;++k)value+=view[row*4+k]*proj[k*4+col];g.matrix[row*4+col]=value;}
    }
    if (r.shadow_debug_frame_valid) {
        r.shadow_debug_miss_frames=0;
        r.shadow_debug_generation=r.generation;
    } else if (r.shadow_debug.valid && r.shadow_debug_generation==r.generation &&
               r.shadow_debug_miss_frames++ < 8u) {
        /* Keep the overlay stable while the published light owner catches up;
         * the production receiver remains disabled for this frame. */
    } else {
        r.shadow_debug=ShadowDebugInfo{};r.shadow_debug_miss_frames=0;
    }
    if (r.shadow_group_count && !r.ensure_shadow_resources()) return false;
    const auto upload_frame=[&](ComPtr<ID3D11Buffer> &buffer,UINT &capacity,size_t bytes,UINT bind,const void *data) {
        if(!bytes)return true;
        if(bytes>UINT_MAX)return r.invalid("renderer.character-shadow.geometry: byte budget exceeded");
        if(bytes>capacity) {
            D3D11_BUFFER_DESC desc={};desc.ByteWidth=static_cast<UINT>(bytes);
            desc.Usage=D3D11_USAGE_DYNAMIC;desc.BindFlags=bind;desc.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
            ComPtr<ID3D11Buffer> next;
            if(!r.check(r.device->CreateBuffer(&desc,nullptr,&next),"Shadow frame geometry allocation","renderer.shadow.geometry-allocation"))return false;
            buffer=next;capacity=desc.ByteWidth;
        }
        D3D11_MAPPED_SUBRESOURCE mapped={};
        if(!r.check(r.context->Map(buffer.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped),"Shadow frame geometry map","renderer.shadow.geometry-map"))return false;
        std::memcpy(mapped.pData,data,bytes);r.context->Unmap(buffer.Get(),0);return true;
    };
    if(!upload_frame(r.room_vertices,r.room_vertex_capacity,gpu_vertices.size()*sizeof(RoomVertex),D3D11_BIND_VERTEX_BUFFER,gpu_vertices.data()) ||
       !upload_frame(r.room_indices,r.room_index_capacity,gpu_indices.size()*sizeof(uint16_t),D3D11_BIND_INDEX_BUFFER,gpu_indices.data()))return false;
    r.shadow_constant_maps=r.shadow_constant_binds=r.shadow_constant_reuses=0;
    const auto casts_depth=[&](const Impl::ShadowDraw &draw) {
        return draw.shadow_group<r.shadow_group_count && r.shadow_groups[draw.shadow_group].valid &&
            draw.role==ShadowRole::Caster && draw.depth_write && !draw.additive &&
            (!draw.blend || draw.alpha_depth_write);
    };
    // Non-temporal packets have fixed constants before submission. Upload them
    // once per page; old D3D11/temporal paths retain their checked dynamic owner.
    if(r.context1 && r.options.temporal==TemporalAA::Off) {
        auto &data=r.shadow_constant_data;data.clear();
        // 分别跟踪深度、普通颜色和透明两遍。只保存编号，扩容不会留下悬空引用。
        unsigned last_record[4]={UINT_MAX,UINT_MAX,UINT_MAX,UINT_MAX};
        for(auto &draw:packets) {
            if(draw.has_lighting && draw.lighting.count>4)
                return r.invalid("Room light count exceeds EasyMulti capacity");
            if(data.size()>UINT_MAX-4u)return r.invalid("Shadow constant record budget exceeded");
            draw.constant_records.fill(UINT_MAX);
            const auto append=[&](unsigned variant,const std::array<float,128> &values) {
                auto &last=last_record[variant];
                // 比较整条常量的原始字节，保留有符号零和逐视图投影、灯光、雾的差异。
                if(last==UINT_MAX || std::memcmp(data[last].data(),values.data(),sizeof(values))) {
                    last=static_cast<unsigned>(data.size());
                    data.push_back(values);
                }
                draw.constant_records[variant]=last;
            };
            if(casts_depth(draw)) {
                std::array<float,128> depth={};
                std::copy_n(draw.color.data(),4,depth.data()+16);
                depth[20]=draw.texture_slot>=0?1.0f:0.0f;
                depth[23]=draw.alpha_range==TextureAlphaRange::Byte128?255.0f/128.0f:1.0f;
                append(0,depth);
            }
            if(draw.source_ot_color_owned)continue;
            std::array<float,128> color={};float projection[16];
            world_projection(draw.projection.data(),projection);
            Impl::room_material_constants(r.world_visibility,color.data(),projection,draw.color.data(),draw.texture_slot,
                draw.alpha_range,draw.has_fog?&draw.fog:nullptr,draw.has_lighting?&draw.lighting:nullptr);
            if(draw.additive)color[67]=color[107]=0;
            std::copy_n(projection,16,color.data()+80);
            if(draw.blend && draw.depth_write && draw.alpha_depth_write) {
                color[99]=1;append(2,color);
                color[99]=-1;append(3,color);
            } else append(1,color);
        }
        const size_t pages=(data.size()+127)/128;
        while(r.shadow_constant_pages.size()<pages) {
            D3D11_BUFFER_DESC desc={};desc.ByteWidth=65536;desc.Usage=D3D11_USAGE_DYNAMIC;
            desc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;desc.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
            ComPtr<ID3D11Buffer> page;
            if(!r.check(r.device->CreateBuffer(&desc,nullptr,&page),"Shadow constant page","renderer.shadow.constant-page"))return false;
            r.shadow_constant_pages.push_back(std::move(page));
        }
        for(size_t page=0;page<pages;++page) {
            const size_t count=(std::min)(size_t(128),data.size()-page*128);
            D3D11_MAPPED_SUBRESOURCE mapping={};auto *buffer=r.shadow_constant_pages[page].Get();
            if(!r.check(r.context->Map(buffer,0,D3D11_MAP_WRITE_DISCARD,0,&mapping),"Shadow constants page map","renderer.shadow.constants-map"))return false;
            std::memcpy(mapping.pData,data.data()+page*128,count*sizeof(data[0]));
            r.context->Unmap(buffer,0);++r.shadow_constant_maps;
        }
        r.shadow_constant_stream=true;
    }
    r.replay_bindings={};
    r.shadow_replaying=true;
    const auto submit=[&](const Impl::ShadowDraw &draw) {
        Impl::ReplayScope scope(r, draw);
        r.shadow_vertex_offset=draw.vertex_offset;r.shadow_index_offset=draw.index_offset;
        r.shadow_constant_records=draw.constant_records;
        return draw_room(gpu_vertices.data()+draw.vertex_offset/sizeof(RoomVertex),draw.vertex_count,
            gpu_indices.data()+draw.index_offset/sizeof(uint16_t),draw.index_count,draw.projection.data(),draw.color.data(),
            draw.texture_slot,draw.blend,draw.linear,!r.shadow_depth_pass && draw.has_fog?&draw.fog:nullptr,
            !r.shadow_depth_pass && draw.has_lighting?&draw.lighting:nullptr,draw.depth_write,draw.alpha_range,
            draw.additive,draw.alpha_depth_write,draw.has_scissor?&draw.scissor:nullptr);
    };
    const auto depth_begin=std::chrono::steady_clock::now();
    if(r.shadow_group_count) {
        r.shadow_depth_pass=true;
        r.shadow_role=ShadowRole::Caster;
        for(unsigned group=0; group<r.shadow_group_count; ++group) if(r.shadow_groups[group].valid) {
            r.shadow_pass_group=group;r.shadow_constants_valid=false;
            r.context->OMSetRenderTargets(0,nullptr,r.shadow_dsv[group].Get());
            r.context->ClearDepthStencilView(r.shadow_dsv[group].Get(),D3D11_CLEAR_DEPTH,1,0);
            for(const auto &draw:packets)
                if(draw.shadow_group==group && casts_depth(draw) && !submit(draw))return false;
        }
        r.shadow_depth_pass=false;r.context->OMSetRenderTargets(0,nullptr,nullptr);
    }
    const auto replay_begin=std::chrono::steady_clock::now();
    r.shadow_active_groups=0;
    for(unsigned i=0;i<r.shadow_group_count;++i)if(r.shadow_groups[i].valid)++r.shadow_active_groups;
    r.shadow_receiving=r.shadow_active_groups!=0;r.shadow_constants_valid=false;
    static uint64_t last_group_generation=UINT64_MAX;
    static unsigned last_group_count=UINT_MAX;
    if(last_group_generation!=r.generation || last_group_count!=r.shadow_group_count) {
        // 零组时也必须结束本行。先在栈上写好各组，再一次输出，避免夹入音频线程的回执。
        char details[Impl::shadow_capacity*96u]={};
        size_t used=0;
        for(unsigned i=0;i<r.shadow_group_count;++i) {
            const int written=std::snprintf(details+used,sizeof(details)-used,"%s%u:%u/w=%.3f/t=%d",
                i?",":"",i,r.shadow_groups[i].valid?1u:0u,r.shadow_groups[i].weight,r.shadow_groups[i].target);
            if(written<0 || static_cast<size_t>(written)>=sizeof(details)-used) {
                std::snprintf(details,sizeof(details),"unavailable");
                break;
            }
            used+=static_cast<size_t>(written);
        }
        fprintf(stderr,"Native character shadow groups: generation=%llu count=%u valid=%s\n",
            static_cast<unsigned long long>(r.generation),r.shadow_group_count,r.shadow_group_count?details:"none");
        last_group_generation=r.generation;last_group_count=r.shadow_group_count;
    }
    r.shadow_bounded_checks=r.shadow_scalar_checks=r.shadow_reused_vertices=0;
#ifndef RECVX_DISTRIBUTION
    r.shadow_batch_reused_vertices=0;
#endif
    for(const auto &draw:packets)if(!draw.source_ot_color_owned && !submit(draw))return false;
    const auto replay_end=std::chrono::steady_clock::now();
    const double prepare_ms=std::chrono::duration<double,std::milli>(depth_begin-shadow_begin).count();
    const double depth_ms=std::chrono::duration<double,std::milli>(replay_begin-depth_begin).count();
    const double color_ms=std::chrono::duration<double,std::milli>(replay_end-replay_begin).count();
    if(prepare_ms+depth_ms+color_ms>50.0)
        fprintf(stderr,"Native shadow slow submission: generation=%llu groups=%u packets=%zu vertices=%zu prepare_upload_ms=%.3f depth_ms=%.3f color_ms=%.3f scope=cpu-submission-gpu-asynchronous\n",
            static_cast<unsigned long long>(r.generation),r.shadow_active_groups,packets.size(),gpu_vertices.size(),prepare_ms,depth_ms,color_ms);
    r.shadow_prepare_ms+=prepare_ms;
    r.shadow_depth_ms+=depth_ms;
    r.shadow_replay_ms+=color_ms;
    if(++r.shadow_timing_samples==60u) {
        fprintf(stderr,"Native shadow constants: generation=%llu packets=%zu mode=%s "
            "page_maps=%u range_binds=%u temporal=%u modifier_maps=%u modifier_reuses=%u vertices=%zu indices=%zu "
            "light_bounded=%zu light_scalar=%zu caster_vertices=%u color_reused_vertices=%zu "
#ifndef RECVX_DISTRIBUTION
            "batch_reused_vertices=%zu "
#endif
            "range_records=%zu range_reuses=%u "
            "scope=frame-upload-before-ot-flush\n",
            static_cast<unsigned long long>(r.generation),packets.size(),
            r.shadow_constant_stream?"paged":"legacy",r.shadow_constant_maps,r.shadow_constant_binds,
            r.options.temporal!=TemporalAA::Off?1u:0u,r.modifier_frame_maps,r.modifier_frame_reuses,gpu_vertices.size(),gpu_indices.size(),
            r.shadow_bounded_checks,r.shadow_scalar_checks,caster_vertices,r.shadow_reused_vertices,
#ifndef RECVX_DISTRIBUTION
            r.shadow_batch_reused_vertices,
#endif
            r.shadow_constant_stream?r.shadow_constant_data.size():size_t(0),r.shadow_constant_reuses);
        fprintf(stderr,"Native character shadow timing: generation=%llu samples=60 caster_batches=%u queued_draws=%zu "
            "depth_submit_ms=%.3f color_replay_submit_ms=%.3f direction=%.4f/%.4f/%.4f "
            "prepare_upload_ms=%.3f scope=cpu-submission-gpu-asynchronous\n",static_cast<unsigned long long>(r.generation),casters,packets.size(),
            r.shadow_depth_ms/60,r.shadow_replay_ms/60,r.shadow_debug.direction[0],r.shadow_debug.direction[1],r.shadow_debug.direction[2],
            r.shadow_prepare_ms/60);
        r.shadow_timing_samples=0;r.shadow_prepare_ms=r.shadow_depth_ms=r.shadow_replay_ms=0;
    }
    static uint64_t last_generation=UINT64_MAX,last_actor=0,last_source=UINT64_MAX;
    static int last_kind=-4;
    const auto &debug=r.shadow_debug;
    const uint64_t source=(uint64_t(debug.source_event)<<32)|debug.source_record;
    const int kind=debug.target<0?debug.target:0;
    if(debug.valid && (last_generation!=r.generation || last_actor!=debug.actor_owner || last_source!=source || last_kind!=kind)) {
        fprintf(stderr,"Native character shadow: generation=%llu actor=%llu table=%s record=%u type=%u "
            "root=(%.3f,%.3f,%.3f) direction=(%.4f,%.4f,%.4f) target=%d eligible=%u excluded=%u effective_raw=%.5f shadow_strength=%.5f visibility=%.5f state=%s caster_batches=%u "
            "mode=silhouette map=512 projection=parallel elevation=45 runtime-parity=unverified\n",
            static_cast<unsigned long long>(r.generation),static_cast<unsigned long long>(debug.actor_owner),
            debug.target==-3?"lighter":debug.source_event?"event":"room",debug.source_record,debug.source_type,
            debug.anchor[0],debug.anchor[1],debug.anchor[2],debug.direction[0],debug.direction[1],debug.direction[2],
            debug.target,debug.candidates,debug.excluded,debug.effective_brightness,debug.shadow_strength,debug.visibility,
            debug.fading?"fade-out":debug.target==-2?"no-source":"tracking",casters);
        last_generation=r.generation;last_actor=debug.actor_owner;last_source=source;last_kind=kind;
    }
    return true;
} catch (const std::bad_alloc &) {
    return impl->invalid("renderer.character-shadow.replay: allocation refused; prefix retained");
}

bool QuadRenderer::configure(const GraphicsOptions &options)
{
    auto &r=*impl;
    if(source_ot_pending())return r.invalid("renderer.source-ot.pending: configure requires explicit flush or retirement");
    if(r.output || (r.device && options.backend!=r.options.backend) ||
        unsigned(options.character_shadows)>unsigned(CharacterShadows::Silhouette) ||
        unsigned(options.backend)>unsigned(RenderBackend::Vulkan) || (options.internal_width==0)!=(options.internal_height==0) ||
        options.internal_width>16384 || options.internal_height>16384 ||
        (options.internal_width && (options.internal_width<320 || options.internal_height<240)) || options.internal_scale<1 || options.internal_scale>16 ||
        (options.msaa_samples!=1 && options.msaa_samples!=2 && options.msaa_samples!=4 && options.msaa_samples!=8) ||
        options.dlss_quality>3 || options.xess_quality>3 || options.fsr_quality>2 || unsigned(options.temporal)>unsigned(TemporalAA::Xess))
        return r.invalid("Invalid graphics options or target already allocated");
    if(!valid_postprocess(options.post) || unsigned(options.texture_filter)>unsigned(TextureFilter::Linear) ||
       (options.anisotropy!=1 && options.anisotropy!=2 && options.anisotropy!=4 && options.anisotropy!=8 && options.anisotropy!=16))
        return r.invalid("Invalid postprocess or texture filtering options");
    if(options.temporal!=TemporalAA::Off && options.msaa_samples!=1)
        return r.invalid("Temporal AA requires msaa_samples=1");
#ifndef RECVX_NGX
    if(options.temporal==TemporalAA::Dlss || options.temporal==TemporalAA::Dlaa)
        return r.invalid("DLSS/DLAA requires an NGX-enabled build; configure RECVX_NGX_SDK_ROOT");
#endif
#ifndef RECVX_XESS
    if(options.temporal==TemporalAA::Xess)return r.invalid("XeSS requires an XeSS-enabled build; configure RECVX_XESS_SDK_ROOT");
#endif
    if(options.fsr1 && options.temporal!=TemporalAA::Off)return r.invalid("FSR1 and temporal AA are mutually exclusive");
    if(!scene_graphics_options_equal(r.options,options))r.invalidate_scene_projection(true);
    r.options=options;return true;
}

bool QuadRenderer::wide_scene() const
{
    return wide_render_size(impl->output_width,impl->output_height);
}

bool QuadRenderer::apply_postprocess(const PostProcessOptions &options)
{
    auto &r=*impl;
    if(same_grade(r.options.post,options))return true;
    if(!r.projection_pass_available() || source_ot_pending() || r.source_packet_pending || r.source_capture)
        return r.invalid("Invalid live postprocess boundary");
    std::string error;
    if(!r.postprocess.update(options,error))return r.invalid(error.c_str());
    r.invalidate_scene_projection();
    r.options.post=options;
    return true;
}

bool QuadRenderer::resize_scene(unsigned width,unsigned height)
{
    auto &r=*impl;
    // 更换目标失败后尺寸可能仍相同，只有完整建好的目标才可以复用。
    if(r.projection_ready && width==r.output_width && height==r.output_height)return true;
    if(r.width!=640u || r.height!=480u || width<320u || height<240u || width>16384u || height>16384u ||
       !r.projection_pass_available() || source_ot_pending() || r.source_packet_pending ||
       r.source_capture)return r.invalid("Invalid live scene resize boundary");
    // Keep the device, swap chain, leases and PS2 logical canvas. target()
    // invalidates projection samples, recreates reconstruction and clears history.
    r.options.internal_width=width;r.options.internal_height=height;r.options.internal_scale=1u;
    return target(640u,480u);
}

bool QuadRenderer::target(uint32_t width, uint32_t height)
{
    auto &r=*impl;
    if(source_ot_pending())return r.invalid("renderer.source-ot.pending: target requires explicit flush or retirement");
    if(!r.device || !width || !height || width>4096 || height>4096)
        return r.invalid("Unsupported logical render target size/state");
    const unsigned out_w=r.options.internal_width?r.options.internal_width:width*r.options.internal_scale;
    const unsigned out_h=r.options.internal_height?r.options.internal_height:height*r.options.internal_scale;
    if(out_w>D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION || out_h>D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION)
        return r.invalid("Internal resolution exceeds D3D11 texture dimensions");
    // Before native/vendor state replacement, not merely before the RTV reset.
    // A partial target failure cannot admit receipts from the previous target.
    r.invalidate_scene_projection(true);
    unsigned scene_w=out_w,scene_h=out_h;
    const bool native_vendor=r.options.backend!=RenderBackend::D3D11 &&
        (r.options.temporal==TemporalAA::Dlss || r.options.temporal==TemporalAA::Dlaa || r.options.temporal==TemporalAA::Xess);
    if(native_vendor) {
        r.context->ClearState();r.context->Flush();r.native_temporal.reset();
        r.native_temporal=std::make_unique<NativeTemporal>();
        if(!r.native_temporal->initialize(r.backend,r.device.Get(),r.context.Get(),r.options,
            out_w,out_h,scene_w,scene_h))return r.invalid(r.native_temporal->error());
    }

    if(r.options.fsr1 && (!r.easu_ps || !r.rcas_ps)) {
        ComPtr<ID3DBlob> post_pixel,diagnostics;
        std::string fsr_shader;for(const char *chunk:recvx_fsr_chunks)fsr_shader+=chunk;
        const char *fsr_entries[]={"easuPixel","rcasPixel"};
        // 第二段编译失败时保留已创建的第一段，重试时只补齐缺失的着色器。
        ID3D11PixelShader **fsr_outputs[]={r.easu_ps.GetAddressOf(),r.rcas_ps.GetAddressOf()};
        for(unsigned i=0;i<2;++i) {
            if(*fsr_outputs[i])continue;
            post_pixel.Reset();diagnostics.Reset();
            const HRESULT hr=D3DCompile(fsr_shader.data(),fsr_shader.size(),"recvx_fsr1",nullptr,nullptr,
                fsr_entries[i],"ps_5_0",D3DCOMPILE_ENABLE_STRICTNESS,0,&post_pixel,&diagnostics);
            if(FAILED(hr) && diagnostics)fprintf(stderr,"%s\n",static_cast<const char*>(diagnostics->GetBufferPointer()));
            if(!r.check(hr,fsr_entries[i]) || !r.check(r.device->CreatePixelShader(post_pixel->GetBufferPointer(),
                post_pixel->GetBufferSize(),nullptr,fsr_outputs[i]),"FSR1 shader"))return false;
        }
    }

#ifdef RECVX_NGX
    if(r.ngx_feature) {NVSDK_NGX_D3D11_ReleaseFeature(r.ngx_feature);r.ngx_feature=nullptr;}
    const NVSDK_NGX_PerfQuality_Value qualities[]={NVSDK_NGX_PerfQuality_Value_MaxQuality,
        NVSDK_NGX_PerfQuality_Value_Balanced,NVSDK_NGX_PerfQuality_Value_MaxPerf,NVSDK_NGX_PerfQuality_Value_UltraPerformance};
    const auto quality=r.options.temporal==TemporalAA::Dlaa ? NVSDK_NGX_PerfQuality_Value_DLAA : qualities[r.options.dlss_quality];
    if(!native_vendor && (r.options.temporal==TemporalAA::Dlss || r.options.temporal==TemporalAA::Dlaa)) {
        auto ngx_check=[&](NVSDK_NGX_Result result,const char *operation) {
            if(NVSDK_NGX_SUCCEED(result))return true;
            snprintf(r.error,sizeof(r.error),"%s failed: NGX 0x%08x (no fallback)",operation,unsigned(result));return false;
        };
        if(!r.ngx_initialized) {
            wchar_t executable[32768]={},local[32768]={};
            if(!GetModuleFileNameW(nullptr,executable,32768) ||
                !GetEnvironmentVariableW(L"LOCALAPPDATA",local,32768))return r.invalid("NGX application/cache path missing");
            const auto directory=std::filesystem::path(executable).parent_path();
            const auto cache=std::filesystem::path(local)/L"recvx-native"/L"ngx";
            std::error_code ec;std::filesystem::create_directories(cache,ec);
            if(ec)return r.invalid("Cannot create NGX cache directory");
            const wchar_t *paths[]={directory.c_str()};
            NVSDK_NGX_FeatureCommonInfo info={};info.PathListInfo.Path=paths;info.PathListInfo.Length=1;
            if(!ngx_check(NVSDK_NGX_D3D11_Init_with_ProjectID("7f2f3e9d-f878-4c39-b3d8-0d8896ddbcad",
                NVSDK_NGX_ENGINE_TYPE_CUSTOM,"recvx-native-1",cache.c_str(),r.device.Get(),&info),"NGX initialize"))return false;
            r.ngx_initialized=true;
            if(!ngx_check(NVSDK_NGX_D3D11_GetCapabilityParameters(&r.ngx_parameters),"NGX capabilities"))return false;
        }
        int available=0;
        if(!r.ngx_parameters || !ngx_check(r.ngx_parameters->Get(NVSDK_NGX_Parameter_SuperSampling_Available,&available),"DLSS availability") || !available)
            return r.invalid("DLSS/DLAA unsupported by installed GPU/driver/runtime (no fallback)");
        if(r.options.temporal==TemporalAA::Dlss) {
            unsigned max_w=0,max_h=0,min_w=0,min_h=0;float sharpness=0;
            if(!ngx_check(NGX_DLSS_GET_OPTIMAL_SETTINGS(r.ngx_parameters,out_w,out_h,quality,
                &scene_w,&scene_h,&max_w,&max_h,&min_w,&min_h,&sharpness),"DLSS optimal settings"))return false;
            if(!scene_w || !scene_h || scene_w>out_w || scene_h>out_h)return r.invalid("NGX invalid optimal render size");
        }
        NVSDK_NGX_DLSS_Create_Params create={};
        create.Feature={scene_w,scene_h,out_w,out_h,quality};
        create.InFeatureCreateFlags=NVSDK_NGX_DLSS_Feature_Flags_MVLowRes |
            NVSDK_NGX_DLSS_Feature_Flags_DepthInverted | NVSDK_NGX_DLSS_Feature_Flags_AutoExposure;
        if(!ngx_check(NGX_D3D11_CREATE_DLSS_EXT(r.context.Get(),&r.ngx_feature,r.ngx_parameters,&create),"Create DLSS/DLAA"))return false;
    }
#endif
#ifdef RECVX_XESS
    if(r.xess) {xessDestroyContext(r.xess);r.xess=nullptr;}
    if(!native_vendor && r.options.temporal==TemporalAA::Xess) {
        // Check and preload app-local signed-vendor dependencies before invoking delay imports.
        if(!r.xess_runtime || !r.xess_backend) {
            wchar_t executable[32768]={};
            if(!GetModuleFileNameW(nullptr,executable,32768))return r.invalid("XeSS executable path missing");
            const auto directory=std::filesystem::path(executable).parent_path();
            if(!r.xess_runtime)r.xess_runtime=LoadLibraryExW((directory/L"libxess.dll").c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
            if(!r.xess_runtime)return r.invalid("XeSS libxess.dll missing or incompatible beside executable");
            if(!r.xess_backend)r.xess_backend=LoadLibraryExW((directory/L"libxess_dx11.dll").c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
            if(!r.xess_backend)return r.invalid("XeSS libxess_dx11.dll missing or incompatible beside executable");
        }
        auto check_xess=[&](xess_result_t result,const char *operation) {
            if(result==XESS_RESULT_SUCCESS)return true;
            snprintf(r.error,sizeof(r.error),"%s failed: XeSS %d (D3D11 requires supported Intel GPU; no fallback)",operation,int(result));return false;
        };
        const xess_quality_settings_t xess_qualities[]={XESS_QUALITY_SETTING_QUALITY,XESS_QUALITY_SETTING_BALANCED,
            XESS_QUALITY_SETTING_PERFORMANCE,XESS_QUALITY_SETTING_ULTRA_PERFORMANCE};
        const xess_2d_t output={out_w,out_h};xess_2d_t input={};
        if(!check_xess(xessD3D11CreateContext(r.device.Get(),&r.xess),"XeSS context") ||
           !check_xess(xessGetInputResolution(r.xess,&output,xess_qualities[r.options.xess_quality],&input),"XeSS input size"))return false;
        scene_w=input.x;scene_h=input.y;
        if(!scene_w || !scene_h || scene_w>out_w || scene_h>out_h)return r.invalid("XeSS invalid input dimensions");
        xess_d3d11_init_params_t init={};init.outputResolution=output;init.qualitySetting=xess_qualities[r.options.xess_quality];
        init.initFlags=XESS_INIT_FLAG_INVERTED_DEPTH|XESS_INIT_FLAG_LDR_INPUT_COLOR|XESS_INIT_FLAG_RESPONSIVE_PIXEL_MASK;
        if(!check_xess(xessD3D11Init(r.xess,&init),"XeSS initialize") ||
           !check_xess(xessSetVelocityScale(r.xess,float(scene_w),float(scene_h)),"XeSS motion scale"))return false;
    }
#endif
    if(r.options.fsr1) {
        const float ratios[]={1.5f,1.7f,2.0f};const float ratio=ratios[r.options.fsr_quality];
        scene_w=(std::max)(1u,unsigned(std::lround(float(out_w)/ratio)));scene_h=(std::max)(1u,unsigned(std::lround(float(out_h)/ratio)));
    }
    UINT color_quality=0,depth_quality=0;
    const bool temporal=r.options.temporal!=TemporalAA::Off;
    const DXGI_FORMAT depth_format=temporal?DXGI_FORMAT_D32_FLOAT:DXGI_FORMAT_D16_UNORM;
    if(!r.check(r.device->CheckMultisampleQualityLevels(DXGI_FORMAT_R8G8B8A8_UNORM,r.options.msaa_samples,&color_quality),"MSAA color support") ||
        !r.check(r.device->CheckMultisampleQualityLevels(depth_format,r.options.msaa_samples,&depth_quality),"MSAA depth support"))return false;
    if(!color_quality || !depth_quality)return r.invalid("Requested MSAA sample count unsupported (no fallback)");
    r.context->OMSetRenderTargets(0,nullptr,nullptr);
    ID3D11ShaderResourceView *empty[6]={};r.context->PSSetShaderResources(0,6,empty);
    r.rtv.Reset();r.dsv.Reset();r.output.Reset();r.staging.Reset();r.previous.Reset();r.previous_srv.Reset();r.zbuffer.Reset();
    r.scene.Reset();r.scene_rtv.Reset();r.scene_dsv.Reset();r.resolved.Reset();r.resolved_srv.Reset();
    r.composition.Reset();r.composition_rtv.Reset();r.composition_srv.Reset();r.filtered.Reset();r.filtered_rtv.Reset();r.filtered_srv.Reset();
    r.motion.Reset();r.motion_srv.Reset();r.motion_rtv.Reset();r.depth_srv.Reset();r.history.Reset();r.history_srv.Reset();
    r.history_depth.Reset();r.history_depth_srv.Reset();r.composition_depth.Reset();r.composition_dsv.Reset();
    r.previous_rtv.Reset();r.readback_color.Reset();r.readback_rtv.Reset();
    r.vendor_velocity.Reset();r.vendor_velocity_rtv.Reset();r.vendor_velocity_srv.Reset();
    r.vendor_color.Reset();r.vendor_color_rtv.Reset();r.vendor_color_srv.Reset();
    r.vendor_output.Reset();r.vendor_output_srv.Reset();
    r.vendor_mask.Reset();r.vendor_mask_rtv.Reset();r.vendor_mask_srv.Reset();
    r.width=r.height=0;
    auto color_target=[&](unsigned w,unsigned h,DXGI_FORMAT format,UINT binds,
        ComPtr<ID3D11Texture2D> &texture,ComPtr<ID3D11RenderTargetView> *view,ComPtr<ID3D11ShaderResourceView> *srv) {
        D3D11_TEXTURE2D_DESC d={};d.Width=w;d.Height=h;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
        d.Format=format;d.BindFlags=binds;
        if(!r.check(r.device->CreateTexture2D(&d,nullptr,&texture),"AA texture allocation"))return false;
        if(view && !r.check(r.device->CreateRenderTargetView(texture.Get(),nullptr,view->GetAddressOf()),"AA target view"))return false;
        return !srv || r.check(r.device->CreateShaderResourceView(texture.Get(),nullptr,srv->GetAddressOf()),"AA texture view");
    };
    const UINT sampled_color=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
    if(!color_target(out_w,out_h,DXGI_FORMAT_R8G8B8A8_UNORM,sampled_color|D3D11_BIND_UNORDERED_ACCESS,r.composition,&r.composition_rtv,&r.composition_srv) ||
        !color_target(out_w,out_h,DXGI_FORMAT_R8G8B8A8_UNORM,sampled_color,r.filtered,&r.filtered_rtv,&r.filtered_srv) ||
        !color_target(scene_w,scene_h,DXGI_FORMAT_R8G8B8A8_UNORM,sampled_color,r.resolved,nullptr,&r.resolved_srv) ||
        !color_target(scene_w,scene_h,DXGI_FORMAT_R8G8B8A8_UNORM,sampled_color,r.previous,&r.previous_rtv,&r.previous_srv) ||
        !color_target(width,height,DXGI_FORMAT_R8G8B8A8_UNORM,D3D11_BIND_RENDER_TARGET,r.readback_color,&r.readback_rtv,nullptr))return false;
    D3D11_TEXTURE2D_DESC d={};d.Width=scene_w;d.Height=scene_h;d.MipLevels=d.ArraySize=1;
    d.SampleDesc.Count=r.options.msaa_samples;d.Format=DXGI_FORMAT_R8G8B8A8_UNORM;d.BindFlags=D3D11_BIND_RENDER_TARGET;
    if(!r.check(r.device->CreateTexture2D(&d,nullptr,&r.scene),"Scene target allocation") ||
        !r.check(r.device->CreateRenderTargetView(r.scene.Get(),nullptr,&r.scene_rtv),"Scene target view"))return false;
    d.Format=temporal?DXGI_FORMAT_R32_TYPELESS:depth_format;
    d.BindFlags=D3D11_BIND_DEPTH_STENCIL|(temporal?D3D11_BIND_SHADER_RESOURCE:0);
    if(!r.check(r.device->CreateTexture2D(&d,nullptr,&r.zbuffer),"Scene depth allocation"))return false;
    D3D11_DEPTH_STENCIL_VIEW_DESC dv={};dv.Format=depth_format;
    dv.ViewDimension=r.options.msaa_samples>1?D3D11_DSV_DIMENSION_TEXTURE2DMS:D3D11_DSV_DIMENSION_TEXTURE2D;
    if(!r.check(r.device->CreateDepthStencilView(r.zbuffer.Get(),&dv,&r.scene_dsv),"Scene depth view"))return false;
    if(temporal) {
        D3D11_SHADER_RESOURCE_VIEW_DESC sv={};sv.Format=DXGI_FORMAT_R32_FLOAT;sv.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2D;sv.Texture2D.MipLevels=1;
        if(!r.check(r.device->CreateShaderResourceView(r.zbuffer.Get(),&sv,&r.depth_srv),"Temporal depth view") ||
            !color_target(scene_w,scene_h,DXGI_FORMAT_R16G16B16A16_FLOAT,sampled_color,r.motion,&r.motion_rtv,&r.motion_srv) ||
            !color_target(out_w,out_h,DXGI_FORMAT_R8G8B8A8_UNORM,D3D11_BIND_SHADER_RESOURCE,r.history,nullptr,&r.history_srv) ||
            !color_target(scene_w,scene_h,DXGI_FORMAT_R32_TYPELESS,D3D11_BIND_SHADER_RESOURCE,r.history_depth,nullptr,nullptr))return false;
    }
    if(r.options.temporal==TemporalAA::Dlss || r.options.temporal==TemporalAA::Dlaa || r.options.temporal==TemporalAA::Xess) {
        if(!color_target(scene_w,scene_h,DXGI_FORMAT_R16G16_FLOAT,sampled_color,r.vendor_velocity,&r.vendor_velocity_rtv,&r.vendor_velocity_srv) ||
           !color_target(scene_w,scene_h,DXGI_FORMAT_R8_UNORM,sampled_color,r.vendor_mask,&r.vendor_mask_rtv,&r.vendor_mask_srv))return false;
    }
    if(r.options.temporal==TemporalAA::Xess || native_vendor) {
        if(!color_target(scene_w,scene_h,DXGI_FORMAT_R16G16B16A16_FLOAT,sampled_color,r.vendor_color,&r.vendor_color_rtv,&r.vendor_color_srv) ||
           !color_target(out_w,out_h,DXGI_FORMAT_R16G16B16A16_FLOAT,D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS,r.vendor_output,nullptr,&r.vendor_output_srv))return false;
    }
    r.vendor_depth.Reset();
    if(native_vendor && !color_target(scene_w,scene_h,DXGI_FORMAT_R32_FLOAT,
        D3D11_BIND_SHADER_RESOURCE,r.vendor_depth,nullptr,nullptr))return false;
    if(temporal) {
        D3D11_SHADER_RESOURCE_VIEW_DESC hv={};hv.Format=DXGI_FORMAT_R32_FLOAT;
        hv.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2D;hv.Texture2D.MipLevels=1;
        if(!r.check(r.device->CreateShaderResourceView(r.history_depth.Get(),&hv,&r.history_depth_srv),"History depth view"))return false;
    }
    d.Width=out_w;d.Height=out_h;d.SampleDesc.Count=1;d.Format=DXGI_FORMAT_D16_UNORM;d.BindFlags=D3D11_BIND_DEPTH_STENCIL;
    if(!r.check(r.device->CreateTexture2D(&d,nullptr,&r.composition_depth),"Composition depth") ||
        !r.check(r.device->CreateDepthStencilView(r.composition_depth.Get(),nullptr,&r.composition_dsv),"Composition depth view"))return false;
    d.Width=width;d.Height=height;d.Format=DXGI_FORMAT_R8G8B8A8_UNORM;d.BindFlags=0;
    d.Usage=D3D11_USAGE_STAGING;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    if(!r.check(r.device->CreateTexture2D(&d,nullptr,&r.staging),"Logical diagnostic readback"))return false;
    std::string post_error;
    if(!r.postprocess.initialize(r.device.Get(),r.options.post,out_w,out_h,post_error)) return r.invalid(post_error.c_str());
    D3D11_SAMPLER_DESC world_sampler={};
    world_sampler.Filter=r.options.anisotropy>1?D3D11_FILTER_ANISOTROPIC:D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    world_sampler.MaxAnisotropy=r.options.anisotropy;
    world_sampler.AddressU=world_sampler.AddressV=world_sampler.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
    world_sampler.ComparisonFunc=D3D11_COMPARISON_NEVER; world_sampler.MaxLOD=D3D11_FLOAT32_MAX;
    r.world_sampler.Reset();
    if(!r.check(r.device->CreateSamplerState(&world_sampler,&r.world_sampler),"World texture sampler")) return false;
    world_sampler.AddressU=world_sampler.AddressV=world_sampler.AddressW=D3D11_TEXTURE_ADDRESS_WRAP;
    if(!r.check(r.device->CreateSamplerState(&world_sampler,&r.world_sampler_repeat),"World repeat sampler")) return false;
    fprintf(stderr,"Native postprocess: enabled=%u movies=%u movie_focus=%u EV=%.3f gamma=%.3f shadow_lift=%.3f highlight_compression=%.3f bloom=%.3f LUT=%u filter=%u anisotropy=%u scope=scene-before-ui SDR live-grade\n",
        unsigned(r.options.post.enabled),unsigned(r.options.post.movies),unsigned(r.options.post.movie_focus),r.options.post.exposure,r.options.post.gamma,
        r.options.post.shadow_lift,r.options.post.highlight_compression,r.options.post.bloom,
        unsigned(!r.options.post.lut_path.empty()),unsigned(r.options.texture_filter),r.options.anisotropy);
    r.width=width;r.height=height;r.scene_width=scene_w;r.scene_height=scene_h;r.output_width=out_w;r.output_height=out_h;
    r.render_width=scene_w;r.render_height=scene_h;r.rtv=r.scene_rtv;r.dsv=r.scene_dsv;r.output=r.scene;
    r.scene_finished=false;r.scene_drawn=false;r.history_valid=false;r.history_reset=true;
    r.motion_frames.clear();r.motion_ordinals.clear();
    // Allocate the fixed shadow atlas with the other scene targets.  Scene
    // entry and camera cuts then only clear/rebind existing D3D resources.
    if (r.options.character_shadows == CharacterShadows::Silhouette &&
        !r.ensure_shadow_resources()) return false;
    fprintf(stderr,"Native graphics targets: logical=%ux%u internal=%ux%u reconstructed=%ux%u scale=%u msaa=%u fxaa=%u temporal=%u fsr1=%u diagnostic=%ux%u aspect=expand-no-crop\n",
        width,height,scene_w,scene_h,out_w,out_h,r.options.internal_scale,r.options.msaa_samples,unsigned(r.options.fxaa),unsigned(r.options.temporal),unsigned(r.options.fsr1),width,height);
    // Includes initial creation and vendor resize after ClearState.
    // b3 must also be resident for disabled and auxiliary room draws.
    r.bind_world_constants();
    r.projection_ready=true;
    return true;
}

bool QuadRenderer::blit(void *source,void *destination,unsigned width,unsigned height,unsigned filter)
{
    auto &r=*impl;
    auto *srv=static_cast<ID3D11ShaderResourceView*>(source);
    auto *rtv=static_cast<ID3D11RenderTargetView*>(destination);
    if(!srv || !rtv || !width || !height)return r.invalid("Invalid post-process resource");
    ComPtr<ID3D11Resource> resource;srv->GetResource(&resource);
    ComPtr<ID3D11Texture2D> texture;
    if(!r.check(resource.As(&texture),"Post source texture"))return false;
    D3D11_TEXTURE2D_DESC desc={};texture->GetDesc(&desc);
    const float constants[8]={(filter==2 || filter==3)?float(desc.Width):1.0f/float(desc.Width),
        (filter==2 || filter==3)?float(desc.Height):1.0f/float(desc.Height),float(width),float(height),0,0,0,0};
    ID3D11ShaderResourceView *empty[5]={};
    r.context->OMSetRenderTargets(0,nullptr,nullptr);
    r.context->PSSetShaderResources(0,5,empty);
    r.context->UpdateSubresource(r.post_constants.Get(),0,nullptr,constants,0,0);
    D3D11_VIEWPORT viewport={0,0,float(width),float(height),0,1};
    if(filter==4 || filter==6) {
        // Capture the same fitted film as the window when a diagnostic
        // readback uses a different aspect ratio from the scene.
        const bool film=r.hd_movie_canvas && srv==r.ui_srv.Get();
        const unsigned source_width=film ? r.ui_width : r.output_width;
        const unsigned source_height=film ? r.ui_height : r.output_height;
        const float scale=(std::min)(float(width)/float(source_width),float(height)/float(source_height));
        viewport.Width=float(source_width)*scale;viewport.Height=float(source_height)*scale;
        viewport.TopLeftX=(float(width)-viewport.Width)*0.5f;viewport.TopLeftY=(float(height)-viewport.Height)*0.5f;
        if(filter==6 && !r.hd_movie_canvas) {
            const float logical_scale=viewport.Height/480.0f;
            viewport.TopLeftX+=float(r.display_x)*logical_scale;
            viewport.TopLeftY+=float(r.display_y)*logical_scale;
        }
        const float black[4]={0,0,0,1};r.context->ClearRenderTargetView(rtv,black);
    }
    r.context->RSSetViewports(1,&viewport);r.context->RSSetState(r.raster.Get());
    r.context->OMSetRenderTargets(1,&rtv,nullptr);
    r.context->OMSetDepthStencilState(r.depth.Get(),0);
    r.context->OMSetBlendState(r.opaque.Get(),nullptr,0xffffffff);
    r.context->IASetInputLayout(nullptr);
    r.context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    r.context->VSSetShader(r.post_vs.Get(),nullptr,0);
    r.context->PSSetShader(filter==5?r.mask_ps.Get():filter==3?r.rcas_ps.Get():filter==2?r.easu_ps.Get():filter==1?r.fxaa_ps.Get():r.copy_ps.Get(),nullptr,0);
    r.context->PSSetConstantBuffers(0,1,r.post_constants.GetAddressOf());
    r.context->PSSetShaderResources(0,1,&srv);
    r.context->PSSetSamplers(0,1,r.linear.GetAddressOf());
    r.context->PSSetSamplers(1,1,r.point.GetAddressOf());
    r.context->Draw(3,0);
    r.context->OMSetRenderTargets(0,nullptr,nullptr);
    r.context->PSSetShaderResources(0,5,empty);
    return r.check(r.device->GetDeviceRemovedReason(),"Post-process/device state");
}

bool QuadRenderer::resolve_color()
{
    auto &r=*impl;
    r.context->OMSetRenderTargets(0,nullptr,nullptr);
    ID3D11ShaderResourceView *empty[5]={};r.context->PSSetShaderResources(0,5,empty);
    if(!r.scene_finished) {
        if(r.options.msaa_samples>1)r.context->ResolveSubresource(r.resolved.Get(),0,r.scene.Get(),0,DXGI_FORMAT_R8G8B8A8_UNORM);
        else r.context->CopyResource(r.resolved.Get(),r.scene.Get());
    }
    return true;
}

bool QuadRenderer::capture_destination()
{
    auto &r=*impl;
    if(source_ot_pending())return r.invalid("renderer.source-ot.pending: destination capture requires explicit flush or retirement");
    if(!r.projection_ready)return r.invalid("Destination snapshot requires a complete scene target");
    if(!resolve_color())return false;
    D3D11_TEXTURE2D_DESC desc={};
    if(r.previous)r.previous->GetDesc(&desc);
    if(!r.previous || !r.previous_srv || !r.previous_rtv ||
       desc.Width!=r.render_width || desc.Height!=r.render_height) {
        // 先释放旧尺寸以控制峰值。尺寸变化后申请失败，下一次仍能从空槽完整重建。
        r.previous_srv.Reset();r.previous_rtv.Reset();r.previous.Reset();
        desc.Width=r.render_width;desc.Height=r.render_height;
        desc.MipLevels=desc.ArraySize=desc.SampleDesc.Count=1;
        desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
        ComPtr<ID3D11Texture2D> snapshot;
        ComPtr<ID3D11ShaderResourceView> snapshot_srv;
        ComPtr<ID3D11RenderTargetView> snapshot_rtv;
        if(!r.check(r.device->CreateTexture2D(&desc,nullptr,&snapshot),"Destination snapshot allocation") ||
           !r.check(r.device->CreateShaderResourceView(snapshot.Get(),nullptr,&snapshot_srv),"Destination snapshot SRV") ||
           !r.check(r.device->CreateRenderTargetView(snapshot.Get(),nullptr,&snapshot_rtv),"Destination snapshot RTV"))return false;
        r.previous=std::move(snapshot);r.previous_srv=std::move(snapshot_srv);r.previous_rtv=std::move(snapshot_rtv);
    }
    return blit(r.scene_finished?r.ui_srv.Get():r.resolved_srv.Get(),r.previous_rtv.Get(),r.render_width,r.render_height,false);
}

void QuadRenderer::world_projection(const float source[16],float output[16]) const
{
    const auto &r=*impl;
    if(!r.source_active && !r.scene_finished && r.scene_projection) {
        scene_projection_apply(r.scene_projection->transform,source,output);return;
    }
    float x=1,y=1;
    if(!r.source_active && r.width && r.height && r.output_width && r.output_height)r.view_scale(x,y);
    // Auxiliary targets retain PS2 framing; legacy scenes retain live scoping.
    scene_projection_apply(scene_projection_transform(x,y,r.world_framing),source,output);
}

bool QuadRenderer::prepare_scene_projection(const SceneProjectionKey &key,SceneProjectionSample &sample) const
{
    const auto &r=*impl;
    unsigned scene_w=0,scene_h=0,output_w=0,output_h=0;
    // Commit may invalidate once for a new key and once for clear. Do not
    // issue a receipt that would rotate its owner identity during that commit.
    if(!r.projection_pass_available() || r.frame_number==UINT64_MAX || r.projection_revision>=UINT64_MAX-1 ||
       !std::isfinite(key.framing.zoom) || key.framing.zoom<=0.0f || !std::isfinite(key.framing.shift_x) ||
       !std::isfinite(key.framing.shift_y) || !std::isfinite(key.framing.depth_scale) || key.framing.depth_scale<=0.0f ||
       !r.projection_targets_current(scene_w,scene_h,output_w,output_h))return false;
    auto prepared=std::make_shared<SceneProjectionData>();
    prepared->owner=r.projection_owner;prepared->epoch=r.projection_epoch;prepared->revision=r.projection_revision;
    prepared->frame=r.frame_number+1;prepared->key=key;prepared->device=r.device.Get();
    prepared->scene=r.scene.Get();prepared->depth=r.zbuffer.Get();prepared->composition=r.composition.Get();
    prepared->composition_depth=r.composition_depth.Get();prepared->scene_rtv=r.scene_rtv.Get();
    prepared->scene_dsv=r.scene_dsv.Get();prepared->composition_dsv=r.composition_dsv.Get();
    prepared->logical_width=r.width;prepared->logical_height=r.height;
    prepared->scene_width=scene_w;prepared->scene_height=scene_h;
    prepared->output_width=output_w;prepared->output_height=output_h;prepared->temporal=r.options.temporal;
    float x=1,y=1;r.view_scale(x,y);
    prepared->transform=scene_projection_transform(x,y,key.framing);
    scene_frame_jitter(prepared->frame,prepared->temporal!=TemporalAA::Off,prepared->jitter);
    scene_jitter_ndc(prepared->temporal!=TemporalAA::Off,prepared->jitter,scene_w,scene_h,prepared->jitter_ndc);
    if(!scene_projection_clip(prepared->transform,prepared->jitter_ndc,prepared->effect_scale,prepared->effect_shift))return false;
    sample.data_=std::move(prepared);return true;
}

bool QuadRenderer::scene_projection_pending(const SceneProjectionSample &sample) const
{
    return sample.data_ && impl->projection_sample_pending(*sample.data_);
}

bool QuadRenderer::source_effect_clip(const SceneProjectionSample &sample,float scale[2],float shift[2]) const
{
    const auto &r=*impl;
    if(!scale || !shift || !sample.data_ || !r.projection_pass_available())return false;
    const auto &data=*sample.data_;
    // A scope restore affects future candidates, never this accepted scene.
    const bool committed=r.scene_projection==sample.data_ && !r.scene_finished &&
        data.frame==r.frame_number && r.projection_sample_current(data);
    if(!committed && !r.projection_sample_pending(data))return false;
    std::copy_n(data.effect_scale,2,scale);std::copy_n(data.effect_shift,2,shift);return true;
}

bool QuadRenderer::source_effect_clip(float scale[2],float shift[2]) const
{
    const auto &r=*impl;
    if(r.scene_projection && !r.scene_finished) {
        SceneProjectionSample sample;sample.data_=r.scene_projection;
        return source_effect_clip(sample,scale,shift);
    }
    if(!scale || !shift || r.shadow_collecting || r.shadow_replaying || r.shadow_depth_pass ||
       r.shadow_constant_stream || r.source_active || r.trusted_room_submission ||
       !r.width || !r.height || !r.output_width || !r.output_height ||
       !r.scene_width || !r.scene_height)return false;
    float x=1,y=1;r.view_scale(x,y);
    float ndc[2];r.current_scene_jitter(ndc);
    return scene_projection_clip(scene_projection_transform(x,y,r.world_framing),ndc,scale,shift);
}

QuadRenderer::WorldFraming QuadRenderer::world_framing(WorldFraming value)
{
    const auto previous=impl->world_framing;
    if(previous.zoom!=value.zoom || previous.shift_x!=value.shift_x || previous.shift_y!=value.shift_y ||
       previous.depth_scale!=value.depth_scale)impl->invalidate_scene_projection();
    impl->world_framing=value;
    return previous;
}

bool QuadRenderer::expanded_view() const
{
    const auto &r=*impl;
    return uint64_t(r.output_width)*r.height!=uint64_t(r.output_height)*r.width;
}

void QuadRenderer::temporal_scene(uint64_t generation,uint64_t camera_identity)
{
    auto &r=*impl;
    // Camera cuts do not change world-space shadow direction. Room replacement does.
    if(generation!=r.generation) {
        r.source_current_texture_global_index=UINT32_MAX;
        r.shadow_timing_samples=0;r.shadow_prepare_ms=r.shadow_depth_ms=r.shadow_replay_ms=0;
        r.shadow_direction_valid=false;r.shadow_center_valid=false;r.shadow_stable_target=-2;
        r.shadow_direction_time={};
        r.shadow_history.clear();r.shadow_group_count=0;r.shadow_active_groups=0;
        r.shadow_debug=ShadowDebugInfo{};r.shadow_debug_frame_valid=false;
    }
    if(generation!=r.generation || camera_identity!=r.camera_identity) {
        r.invalidate_scene_projection();r.scene_projection.reset();
        r.generation=generation;r.camera_identity=camera_identity;
        r.history_reset=true;r.history_valid=false;r.motion_frames.clear();
    }
}

uint64_t QuadRenderer::motion_identity(uint64_t identity)
{
    auto &r=*impl;const auto previous=r.motion_id;r.motion_id=identity;return previous;
}

bool QuadRenderer::source_target_active() const {return impl->source_active;}

bool QuadRenderer::source_target_available(uint64_t generation) const {
    return !impl->source_failed && impl->source_valid && impl->source_generation==generation;
}

bool QuadRenderer::retire_source_target() {
    auto &r=*impl;
    if(source_ot_pending())return r.invalid("renderer.source-ot.pending: source target retirement requires explicit flush or retirement");
    if(r.source_active)return r.invalid("Source target retired while borrowed");
    if(r.source_capture)return r.invalid("Source capture retirement required before target retirement");
    if(!release_texture(render_small_texture_slot) || !release_texture(render_full_texture_slot))return false;
    r.source_target.Reset();r.source_depth.Reset();r.source_rtv.Reset();r.source_dsv.Reset();
    r.source_full.Reset();r.source_full_rtv.Reset();r.source_generation=0;r.source_valid=false;
    r.source_failed=false; // Both targets and published views have retired.
    r.source_full_valid=false;r.source_full_frame=0;
    return true;
}

bool QuadRenderer::allocate_source_target(unsigned scale) {
    auto &r=*impl;
    if(scale!=1 && scale!=2)return r.invalid("Source target scale invalid");
    const unsigned size=512u*scale;
    if(r.source_target)return r.texture_width[render_small_texture_slot]==size ||
        r.invalid("Source target scale changed within its generation");
    D3D11_TEXTURE2D_DESC d={};d.Width=d.Height=size;d.ArraySize=d.MipLevels=d.SampleDesc.Count=1;
    d.Format=DXGI_FORMAT_R8G8B8A8_UNORM;d.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11ShaderResourceView> srv;
    if(!r.check(r.device->CreateTexture2D(&d,nullptr,&r.source_target),"Source target allocation") ||
       !r.check(r.device->CreateRenderTargetView(r.source_target.Get(),nullptr,&r.source_rtv),"Source target RTV") ||
       !r.check(r.device->CreateShaderResourceView(r.source_target.Get(),nullptr,&srv),"Source target SRV")) {r.source_failed=true;return false;}
    d.Format=DXGI_FORMAT_D32_FLOAT;d.BindFlags=D3D11_BIND_DEPTH_STENCIL;
    if(!r.check(r.device->CreateTexture2D(&d,nullptr,&r.source_depth),"Source depth allocation") ||
       !r.check(r.device->CreateDepthStencilView(r.source_depth.Get(),nullptr,&r.source_dsv),"Source depth view")) {r.source_failed=true;return false;}
    r.slots[render_small_texture_slot]=srv;r.texture_width[render_small_texture_slot]=size;r.texture_height[render_small_texture_slot]=size;
    return true;
}

bool QuadRenderer::initialize_source_target(uint64_t generation, unsigned scale) {
    auto &r=*impl;
    if(source_ot_pending() || !r.device || !r.context || r.source_active ||
       r.shadow_collecting || r.shadow_replaying || r.source_capture)
        return r.invalid("Source small target initialization owner invalid");
    if(!source_targets_generation(generation))return false;
    if(!allocate_source_target(scale))return false;
    if(source_target_available(generation))return true;

    // Ps2TextureMalloc calls StoreRenderTex before any auxiliary CUT update.
    // Scale the seed viewport with the target to preserve its logical crop.
    const float clear[4]={0,0,0,0};
    r.context->ClearRenderTargetView(r.source_rtv.Get(),clear);
    if(r.scene_finished && !blit(r.resolved_srv.Get(),r.source_rtv.Get(),r.width*scale,r.height*scale,0)) {
        r.source_failed=true;
        return false;
    }
    if(!r.check(r.device->GetDeviceRemovedReason(),"Source small target initialization")) {
        r.source_failed=true;
        return false;
    }
    r.source_valid=true;
    return true;
}

bool QuadRenderer::begin_source_target(uint64_t generation, unsigned scale) {
    auto &r=*impl;
    if(source_ot_pending())return r.invalid("renderer.source-ot.pending: source target begin requires explicit flush or retirement");
    if(!generation || r.source_active || r.shadow_collecting || r.source_capture)
        return r.invalid("Source target owner invalid");
    r.invalidate_scene_projection();
    if(!source_targets_generation(generation) || !allocate_source_target(scale))return false;
    r.source_active=true;r.source_valid=false;
    r.source_saved_rtv=r.rtv;r.source_saved_dsv=r.dsv;r.source_saved_width=r.render_width;r.source_saved_height=r.render_height;
    r.context->OMSetRenderTargets(0,nullptr,nullptr);
    ID3D11ShaderResourceView *empty[5]={};r.context->PSSetShaderResources(0,5,empty);
    r.rtv=r.source_rtv;r.dsv=r.source_dsv;
    r.render_width=r.texture_width[render_small_texture_slot];
    r.render_height=r.texture_height[render_small_texture_slot];
    const float black[4]={0,0,0,1};r.context->ClearRenderTargetView(r.rtv.Get(),black);
    r.context->ClearDepthStencilView(r.dsv.Get(),D3D11_CLEAR_DEPTH,0,0);
    return true;
}

bool QuadRenderer::end_source_target(bool submitted) {
    auto &r=*impl;
    if(source_ot_pending())return r.invalid("renderer.source-ot.pending: source target end requires explicit flush or retirement");
    if(!r.source_active)return r.invalid("Source target not borrowed");
    r.invalidate_scene_projection();
    r.context->OMSetRenderTargets(0,nullptr,nullptr);
    r.rtv=r.source_saved_rtv;r.dsv=r.source_saved_dsv;r.render_width=r.source_saved_width;r.render_height=r.source_saved_height;
    r.source_saved_rtv.Reset();r.source_saved_dsv.Reset();r.source_active=false;
    const bool device_ok=r.check(r.device->GetDeviceRemovedReason(),"Source target submission");
    // A refused room/actor pass leaves a real GPU prefix, even on a healthy device.
    r.source_valid=submitted && device_ok;
    if(!r.source_valid)r.source_failed=true;
    return r.source_valid;
}

bool QuadRenderer::source_targets_generation(uint64_t generation) {
    auto &r=*impl;
    if(!generation)return r.invalid("Source target generation missing");
    if(r.source_generation!=generation) {
        if(!retire_source_target())return false;
        r.source_generation=generation;
    }
    if(r.source_failed)return r.invalid("Source target generation previously refused; retirement required");
    return true;
}

bool QuadRenderer::capture_source_frame(uint64_t generation) {
    auto &r=*impl;
    if(source_ot_pending())return r.invalid("renderer.source-ot.pending: legacy heat capture requires explicit flush or retirement");
    if(r.source_capture)return r.invalid("Held source capture excludes legacy capture");
    if(!source_targets_generation(generation))return false;
    r.source_full_valid=false;
    if(r.source_active || r.shadow_collecting || !resolve_color())return r.invalid("Source full target borrow invalid");
    // Preserve the authored 480/512 V range while retaining the scene's
    // actual sample density. A fixed 512-wide capture aliases a wide PC frame.
    const unsigned capture_width=(std::max)(512u,r.scene_finished?r.output_width:r.scene_width);
    const unsigned requested_rows=(std::max)(480u,r.scene_finished?r.output_height:r.scene_height);
    // Multiples of15 keep480/512 exactly; cap only the padded extreme at
    // D3D11's16384 texture limit. Ordinary720/1080/1440/2160 rows are exact.
    const unsigned capture_rows=(std::min)(15360u,((requested_rows+14u)/15u)*15u);
    const unsigned capture_height=capture_rows/15u*16u;
    if(r.source_full) {
        D3D11_TEXTURE2D_DESC previous={};r.source_full->GetDesc(&previous);
        if(previous.Width!=capture_width || previous.Height!=capture_height) {
            if(!release_texture(render_full_texture_slot))return false;
            r.source_full.Reset();r.source_full_rtv.Reset();
        }
    }
    if(!r.source_full) {
        D3D11_TEXTURE2D_DESC d={};d.Width=capture_width;d.Height=capture_height;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
        d.Format=DXGI_FORMAT_R8G8B8A8_UNORM;d.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
        ComPtr<ID3D11ShaderResourceView> srv;
        if(!r.check(r.device->CreateTexture2D(&d,nullptr,&r.source_full),"Full source target") ||
           !r.check(r.device->CreateRenderTargetView(r.source_full.Get(),nullptr,&r.source_full_rtv),"Full source RTV") ||
           !r.check(r.device->CreateShaderResourceView(r.source_full.Get(),nullptr,&srv),"Full source SRV")) {r.source_failed=true;return false;}
        r.slots[render_full_texture_slot]=srv;r.texture_width[render_full_texture_slot]=capture_width;r.texture_height[render_full_texture_slot]=capture_height;
    }
    // The source samples480/512 of the height, including at native resolution.
    const float black[4]={0,0,0,1};r.context->ClearRenderTargetView(r.source_full_rtv.Get(),black);
    const bool submitted=blit(r.scene_finished?r.ui_srv.Get():r.resolved_srv.Get(),r.source_full_rtv.Get(),capture_width,capture_rows,0);
    if(!submitted)r.source_failed=true;
    r.source_full_valid=submitted;
    if(submitted)r.source_full_frame=r.frame_number;
    return submitted;
}

bool QuadRenderer::select_source_heat_texture(uint64_t generation,uint32_t global_index) {
    auto &r=*impl;
    if(r.source_capture || !generation || global_index!=1u || generation!=r.source_generation ||
       r.source_failed || r.source_active || !r.source_full_valid ||
       r.source_full_frame!=r.frame_number || !r.source_full || !r.source_full_rtv)
        return r.invalid("Source heat current capture/global-index required");
    return select_texture(render_full_texture_slot);
}

bool QuadRenderer::capture_source_frame(const SceneProjectionSample &sample,uint64_t generation,
    uint64_t view_serial,uint64_t full_draw_serial,SourceCaptureLease &lease)
{
    auto &r=*impl;
    if(source_ot_pending())return r.invalid("renderer.source-ot.pending: held heat capture requires explicit flush or retirement");
    if(lease.data_ || r.source_capture || !generation || !view_serial || !full_draw_serial ||
       full_draw_serial<=r.source_capture_serial || !sample.data_ ||
       sample.data_->key.generation!=generation || r.scene_projection!=sample.data_ ||
       r.scene_finished || sample.data_->frame!=r.frame_number ||
       !r.projection_pass_available() || !r.projection_sample_current(*sample.data_) ||
       r.rtv.Get()!=sample.data_->scene_rtv || r.dsv.Get()!=sample.data_->scene_dsv ||
       r.render_width!=sample.data_->scene_width || r.render_height!=sample.data_->scene_height)
        return r.invalid("Full source capture committed scene/identity required");
    if(!source_targets_generation(generation))return false;
    // Preserve the native density/padded-bottom adaptation. It is not the
    // source512 projection, bottom32 content or source context2 clear.
    const unsigned capture_width=(std::max)(512u,r.scene_width);
    const unsigned requested_rows=(std::max)(480u,r.scene_height);
    const unsigned capture_rows=(std::min)(15360u,((requested_rows+14u)/15u)*15u);
    const unsigned capture_height=capture_rows/15u*16u;
    if(!capture_width || !capture_height || capture_width>D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION ||
       capture_height>D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION)
        return r.invalid("Full source capture extent exceeds D3D11 dimensions");
    std::shared_ptr<SourceCaptureData> data;
    try { data=std::make_shared<SourceCaptureData>(); }
    catch(const std::bad_alloc &) { return r.invalid("Full source capture metadata allocation failed"); }
    data->owner=r.projection_owner;data->sample=sample.data_;data->device=r.device;
    data->generation=generation;data->view_serial=view_serial;data->full_draw_serial=full_draw_serial;
    data->width=capture_width;data->height=capture_height;data->rows=capture_rows;
    // Publish ownership before any reached GPU operation. Later failure keeps
    // every accepted texture/RTV/SRV and a nonreplayable identity.
    r.source_capture=data;lease.data_=data;r.source_capture_serial=full_draw_serial;
    r.source_full_valid=false; // A held capture never authorizes later legacy freshness.
    const auto failed=[&]() {
        data->state=SourceCaptureData::State::Failed;r.source_failed=true;return false;
    };
    if(!resolve_color())return failed();
    D3D11_TEXTURE2D_DESC desc={};desc.Width=capture_width;desc.Height=capture_height;
    desc.MipLevels=desc.ArraySize=desc.SampleDesc.Count=1;
    desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
    if(!r.check(r.device->CreateTexture2D(&desc,nullptr,&data->texture),"Held full source target") ||
       !r.check(r.device->CreateRenderTargetView(data->texture.Get(),nullptr,&data->rtv),"Held full source RTV") ||
       !r.check(r.device->CreateShaderResourceView(data->texture.Get(),nullptr,&data->srv),"Held full source SRV"))
        return failed();
    const float black[4]={0,0,0,1};r.context->ClearRenderTargetView(data->rtv.Get(),black);
    if(!blit(r.resolved_srv.Get(),data->rtv.Get(),capture_width,capture_rows,0))return failed();
    data->state=SourceCaptureData::State::Captured;
    return true;
}

bool QuadRenderer::clear_source_frame(const SourceCaptureLease &lease,
    const SceneProjectionSample &sample,uint64_t generation,uint64_t view_serial,
    uint64_t full_draw_serial)
{
    auto &r=*impl;
    const auto &data=lease.data_;
    if(source_ot_pending())return r.invalid("renderer.source-ot.pending: source clear requires explicit flush or retirement");
    if(!data || r.source_capture!=data || data->state!=SourceCaptureData::State::Captured ||
       data->owner!=r.projection_owner || data->device.Get()!=r.device.Get() ||
       !generation || !view_serial || !full_draw_serial ||
       data->generation!=generation || data->view_serial!=view_serial || data->full_draw_serial!=full_draw_serial ||
       generation!=r.source_generation || full_draw_serial!=r.source_capture_serial || r.source_failed ||
       !sample.data_ || data->sample!=sample.data_ || r.scene_projection!=sample.data_ ||
       sample.data_->key.generation!=generation || r.scene_finished || sample.data_->frame!=r.frame_number ||
       !r.projection_pass_available() || !r.projection_sample_current(*sample.data_) ||
       r.rtv.Get()!=sample.data_->scene_rtv || r.dsv.Get()!=sample.data_->scene_dsv ||
       r.render_width!=sample.data_->scene_width || r.render_height!=sample.data_->scene_height ||
       !data->texture || !data->rtv || !data->srv ||
       (sample.data_->temporal!=TemporalAA::Off && !r.motion_rtv))
        return r.invalid("Full source clear captured scene/sample/identity required");
    // A reached clear cannot replay after its first GPU mutation. Keep this
    // capture as the current sample's temporal-isolation witness until finish.
    data->state=SourceCaptureData::State::Clearing;
    r.context->OMSetRenderTargets(0,nullptr,nullptr);
    ID3D11ShaderResourceView *empty[5]={};r.context->PSSetShaderResources(0,5,empty);
    // Native full extent/density is an adapter, not the PS2 640x480 crop or
    // capture bottom32 history. Never clear capture/composition/UI resources.
    const float zero[4]={};
    r.context->ClearRenderTargetView(r.rtv.Get(),zero);
    r.context->ClearDepthStencilView(r.dsv.Get(),D3D11_CLEAR_DEPTH,0,0);
    if(r.motion_rtv)r.context->ClearRenderTargetView(r.motion_rtv.Get(),zero);
    r.motion_frames.clear();r.motion_ordinals.clear();
    r.history_valid=false;r.history_reset=true;
    if(!r.check(r.device->GetDeviceRemovedReason(),"Full source clear/device state")) {
        data->state=SourceCaptureData::State::Failed;r.source_failed=true;return false;
    }
    data->state=SourceCaptureData::State::Cleared;return true;
}

bool QuadRenderer::select_source_heat_texture(const SourceCaptureLease &lease,
    const SceneProjectionSample &sample,uint64_t generation,uint64_t view_serial,
    uint64_t full_draw_serial,uint32_t global_index)
{
    auto &r=*impl;
    const auto &data=lease.data_;
    if(!data || r.source_capture!=data || data->state!=SourceCaptureData::State::Cleared ||
       data->heat_complete || data->heat_strips>=15u ||
       data->owner!=r.projection_owner || data->device.Get()!=r.device.Get() ||
       !generation || !view_serial || !full_draw_serial || global_index!=1u ||
       data->generation!=generation || data->view_serial!=view_serial || data->full_draw_serial!=full_draw_serial ||
       generation!=r.source_generation || r.source_failed || !sample.data_ || data->sample!=sample.data_ ||
       r.scene_projection!=sample.data_ || r.scene_finished || sample.data_->frame!=r.frame_number ||
       !r.projection_pass_available() || !r.projection_sample_current(*sample.data_) ||
       r.rtv.Get()!=sample.data_->scene_rtv || r.dsv.Get()!=sample.data_->scene_dsv ||
       r.render_width!=sample.data_->scene_width || r.render_height!=sample.data_->scene_height ||
       !data->texture || !data->rtv || !data->srv)
        return r.invalid("Held source heat capture/sample/identity required");
    // A capture receipt owns this real SRV; a mutable source_full slot is never
    // used as freshness evidence. Non-power-of-two native captures are legal.
    ID3D11ShaderResourceView *empty=nullptr;r.context->PSSetShaderResources(0,1,&empty);
    r.slots[render_full_texture_slot]=data->srv;
    r.texture_width[render_full_texture_slot]=data->width;
    r.texture_height[render_full_texture_slot]=data->height;
    r.texture_address_mode[render_full_texture_slot]=RECVX_TEXTURE_ADDRESS_REPEAT;
    r.discard_texture_pixels(render_full_texture_slot);
    return select_texture(render_full_texture_slot);
}

bool QuadRenderer::complete_source_heat(const SourceCaptureLease &lease,
    const SceneProjectionSample &sample,uint64_t generation,uint64_t view_serial,
    uint64_t full_draw_serial)
{
    auto &r=*impl;const auto &data=lease.data_;
    // A foreign handle cannot poison another capture. Once this owner has a
    // reached H prefix, every refusal remains nonreplayable until retirement.
    if(!data || r.source_capture!=data || data->owner!=r.projection_owner ||
       data->device.Get()!=r.device.Get())
        return r.invalid("Source heat completion owner/receipt required");
    if(data->state!=SourceCaptureData::State::Cleared || data->heat_complete ||
       data->heat_strips!=15u || !generation || !view_serial || !full_draw_serial ||
       data->generation!=generation || data->view_serial!=view_serial ||
       data->full_draw_serial!=full_draw_serial || full_draw_serial!=r.source_capture_serial ||
       generation!=r.source_generation || r.source_failed || !sample.data_ ||
       data->sample!=sample.data_ || r.scene_projection!=sample.data_ || r.scene_finished ||
       sample.data_->key.generation!=generation || sample.data_->frame!=r.frame_number ||
       !r.projection_pass_available() || !r.projection_sample_current(*sample.data_) ||
       source_ot_pending() || r.rtv.Get()!=sample.data_->scene_rtv ||
       r.dsv.Get()!=sample.data_->scene_dsv || r.render_width!=sample.data_->scene_width ||
       r.render_height!=sample.data_->scene_height || !data->srv ||
       r.slots[render_full_texture_slot].Get()!=data->srv.Get()) {
        data->state=SourceCaptureData::State::Failed;r.source_failed=true;
        return r.invalid("Source heat completion requires 15 restored ordered strips in the same scene");
    }
    data->heat_complete=true;return true;
}

bool QuadRenderer::retire_source_capture(SourceCaptureLease &lease)
{
    auto &r=*impl;
    if(source_ot_pending())return r.invalid("renderer.source-ot.pending: capture retirement requires explicit flush or retirement");
    if(!lease.data_)return r.source_capture?r.invalid("Held source capture handle required for retirement"):true;
    const auto &data=lease.data_;
    if(r.source_capture!=data || data->device.Get()!=r.device.Get() ||
       r.source_active || r.shadow_collecting || r.shadow_replaying || r.shadow_depth_pass ||
       r.shadow_constant_stream || r.trusted_room_submission || r.host_overlay_pass)
        return r.invalid("Source capture retirement owner/borrow invalid");
    if(!release_texture(render_full_texture_slot))return false;
    // A prior legacy target has lost its scratch publication. Retire it too,
    // so a later excluded scope allocates and publishes a fresh legacy view.
    r.source_full.Reset();r.source_full_rtv.Reset();
    r.source_full_valid=false;r.source_full_frame=0;
    // If release succeeded, both renderer and host receipt can retire. Source
    // failure is cleared only by the existing target retirement gate.
    r.source_capture.reset();lease.data_.reset();return true;
}

bool QuadRenderer::refuse_source_capture(const SourceCaptureLease &lease)
{
    auto &r=*impl;
    const auto &data=lease.data_;
    if(!data)return r.source_capture?r.invalid("Source capture failure requires its held receipt"):true;
    if(r.source_capture!=data || data->owner!=r.projection_owner || data->device.Get()!=r.device.Get())
        return r.invalid("Source capture failure owner/receipt invalid");
    data->state=SourceCaptureData::State::Failed;r.source_failed=true;
    return true;
}

void QuadRenderer::world_visibility(const WorldVisibility &value)
{
    impl->world_visibility=value;
    if(value.enhanced) {
        auto &r=*impl;
        r.context->UpdateSubresource(r.world_constants.Get(),0,nullptr,&value.lights,0,0);
    }
}

bool QuadRenderer::room_brightness(uint64_t generation,uint64_t &serial,float &level) const
{
    const auto &r=*impl;
    if(!r.measured_serial || r.measured_room!=generation || serial==r.measured_serial)return false;
    serial=r.measured_serial;level=r.measured_light;
    return true;
}

bool QuadRenderer::finish_scene()
{
    auto &r=*impl;
    if(r.source_capture && (r.source_failed || r.source_capture->state!=SourceCaptureData::State::Cleared ||
        !r.source_capture->heat_complete)) {
        r.source_capture->state=SourceCaptureData::State::Failed;r.source_failed=true;
        return r.invalid("Source capture incomplete/failed; retirement required before scene completion");
    }
    if(source_ot_pending())return r.invalid("renderer.source-ot.pending: scene completion requires explicit flush or retirement");
    // The held clear receipt is the only isolation owner. It survives H and
    // stays live through temporal completion; no extra frame counter is used.
    const bool source_heat_isolated=r.source_capture &&
        r.source_capture->state==SourceCaptureData::State::Cleared &&
        r.source_capture->owner==r.projection_owner && r.source_capture->device.Get()==r.device.Get() &&
        r.source_capture->sample && r.source_capture->sample==r.scene_projection &&
        r.source_capture->sample->frame==r.frame_number;
    if(source_heat_isolated) {r.history_valid=false;r.history_reset=true;}
    if(!r.scene_finished)r.invalidate_scene_projection();
    if(r.shadow_collecting && !end_character_shadows())return false;
    if(r.scene_finished)return true;
    if(!r.scene || !r.composition)return r.invalid("Scene completion target missing");
    if(!resolve_color())return false;
    const bool temporal=r.options.temporal!=TemporalAA::Off && r.scene_drawn;
    if(temporal && r.vendor_velocity && !blit(r.motion_srv.Get(),r.vendor_velocity_rtv.Get(),r.scene_width,r.scene_height,0))return false;
    if(temporal && r.vendor_mask && !blit(r.motion_srv.Get(),r.vendor_mask_rtv.Get(),r.scene_width,r.scene_height,5))return false;
    if(r.options.fsr1 && r.scene_drawn) {
        if(!blit(r.resolved_srv.Get(),r.filtered_rtv.Get(),r.output_width,r.output_height,2) ||
           !blit(r.filtered_srv.Get(),r.composition_rtv.Get(),r.output_width,r.output_height,3))return false;
    }
    else if(temporal && r.native_temporal) {
        if(!blit(r.resolved_srv.Get(),r.vendor_color_rtv.Get(),r.scene_width,r.scene_height,0))return false;
        r.context->OMSetRenderTargets(0,nullptr,nullptr);
        ID3D11ShaderResourceView *empty[5]={};r.context->PSSetShaderResources(0,5,empty);
        // R32_FLOAT alias copy avoids native APIs borrowing a depth-stencil resource.
        r.context->CopyResource(r.vendor_depth.Get(),r.zbuffer.Get());
        ID3D11Texture2D *textures[]={r.vendor_color.Get(),r.vendor_velocity.Get(),r.vendor_depth.Get(),r.vendor_mask.Get(),r.vendor_output.Get()};
        const auto now=std::chrono::steady_clock::now();
        const float elapsed=r.history_valid?float(std::chrono::duration<double,std::milli>(now-r.temporal_time).count()):33.333f;
        r.temporal_time=now;
        if(!r.native_temporal->evaluate(textures,r.jitter[0],r.jitter[1],source_heat_isolated || !r.history_valid || r.history_reset,elapsed))
            return r.invalid(r.native_temporal->error());
        if(!blit(r.vendor_output_srv.Get(),r.composition_rtv.Get(),r.output_width,r.output_height,0))return false;
    }
#ifdef RECVX_XESS
    else if(temporal && r.options.temporal==TemporalAA::Xess) {
        if(!blit(r.resolved_srv.Get(),r.vendor_color_rtv.Get(),r.scene_width,r.scene_height,0))return false;
        xess_d3d11_execute_params_t eval={};eval.pColorTexture=r.vendor_color.Get();
        eval.pVelocityTexture=r.vendor_velocity.Get();eval.pDepthTexture=r.zbuffer.Get();eval.pOutputTexture=r.vendor_output.Get();
        eval.jitterOffsetX=r.jitter[0];eval.jitterOffsetY=r.jitter[1];eval.exposureScale=1;
        eval.pResponsivePixelMaskTexture=r.vendor_mask.Get();
        eval.resetHistory=source_heat_isolated || !r.history_valid || r.history_reset;eval.inputWidth=r.scene_width;eval.inputHeight=r.scene_height;
        const auto result=xessD3D11Execute(r.xess,&eval);r.context->ClearState();
        if(result!=XESS_RESULT_SUCCESS) {snprintf(r.error,sizeof(r.error),"XeSS execute failed: %d (no fallback)",int(result));return false;}
        if(!blit(r.vendor_output_srv.Get(),r.composition_rtv.Get(),r.output_width,r.output_height,0))return false;
    }
#endif
    else if(temporal && r.options.temporal==TemporalAA::Taa) {
        if(!blit(r.resolved_srv.Get(),r.composition_rtv.Get(),r.output_width,r.output_height,false))return false;
        const float constants[8]={1.0f/float(r.scene_width),1.0f/float(r.scene_height),
            r.history_valid && !r.history_reset && !source_heat_isolated?1.0f:0.0f,0,
            r.jitter[0]/float(r.scene_width),r.jitter[1]/float(r.scene_height),
            r.previous_jitter[0]/float(r.scene_width),r.previous_jitter[1]/float(r.scene_height)};
        r.context->UpdateSubresource(r.post_constants.Get(),0,nullptr,constants,0,0);
        ID3D11ShaderResourceView *sources[]={r.resolved_srv.Get(),r.motion_srv.Get(),r.depth_srv.Get(),r.history_srv.Get(),r.history_depth_srv.Get()};
        r.context->OMSetRenderTargets(1,r.composition_rtv.GetAddressOf(),nullptr);
        r.context->PSSetShaderResources(0,5,sources);
        r.context->PSSetShader(r.taa_ps.Get(),nullptr,0);
        r.context->Draw(3,0);
        r.context->OMSetRenderTargets(0,nullptr,nullptr);
        ID3D11ShaderResourceView *empty[5]={};r.context->PSSetShaderResources(0,5,empty);
    }
#ifdef RECVX_NGX
    else if(temporal && (r.options.temporal==TemporalAA::Dlss || r.options.temporal==TemporalAA::Dlaa)) {
        NVSDK_NGX_D3D11_DLSS_Eval_Params eval={};
        eval.Feature.pInColor=r.resolved.Get();eval.Feature.pInOutput=r.composition.Get();
        eval.pInDepth=r.zbuffer.Get();eval.pInMotionVectors=r.vendor_velocity.Get();
        eval.InJitterOffsetX=r.jitter[0];eval.InJitterOffsetY=r.jitter[1];
        eval.InRenderSubrectDimensions.Width=r.scene_width;eval.InRenderSubrectDimensions.Height=r.scene_height;
        eval.pInBiasCurrentColorMask=r.vendor_mask.Get();
        eval.InReset=source_heat_isolated || !r.history_valid || r.history_reset;
        eval.InMVScaleX=float(r.scene_width);eval.InMVScaleY=float(r.scene_height);
        eval.InPreExposure=1;eval.InExposureScale=1;
        const auto now=std::chrono::steady_clock::now();
        eval.InFrameTimeDeltaInMsec=r.history_valid?float(std::chrono::duration<double,std::milli>(now-r.temporal_time).count()):33.333f;
        r.temporal_time=now;
        const auto result=NGX_D3D11_EVALUATE_DLSS_EXT(r.context.Get(),r.ngx_feature,r.ngx_parameters,&eval);
        // NGX owns arbitrary pipeline bindings during evaluation. Subsequent draws bind their own state.
        r.context->ClearState();
        if(!NVSDK_NGX_SUCCEED(result)) {
            snprintf(r.error,sizeof(r.error),"Evaluate DLSS/DLAA failed: NGX 0x%08x (no fallback)",unsigned(result));return false;
        }
    }
#endif
    else if(!blit(r.resolved_srv.Get(),r.composition_rtv.Get(),r.output_width,r.output_height,false))return false;
    // External temporal backends may clear or replace all pipeline state.
    if(temporal && (r.native_temporal || r.options.temporal==TemporalAA::Xess ||
       r.options.temporal==TemporalAA::Dlss || r.options.temporal==TemporalAA::Dlaa))
        r.bind_world_constants();
    // Evaluate the configured backend above with reset; H color/depth cannot
    // become motion history for the next ordinary world sample.
    if(temporal && !source_heat_isolated) {
        r.context->CopyResource(r.history.Get(),r.composition.Get());
        r.context->CopyResource(r.history_depth.Get(),r.zbuffer.Get());
    }
    r.history_valid=temporal && !source_heat_isolated;r.history_reset=!r.history_valid;
    if(r.options.fxaa && r.scene_drawn) {
        if(!blit(r.composition_srv.Get(),r.filtered_rtv.Get(),r.output_width,r.output_height,true))return false;
        r.context->CopyResource(r.composition.Get(),r.filtered.Get());
    }
    // Read only a tiny pre-grade, pre-HUD image. Never wait for the GPU, submit a
    // duplicate sample for a repeated view, or mix room generations.
    const auto &meter=r.world_visibility;
    if(meter.meter_serial && r.scene_drawn && !source_heat_isolated) {
        constexpr unsigned columns=32,rows=18;
        if(!r.meter_rtv) {
            D3D11_TEXTURE2D_DESC desc={};
            desc.Width=columns;desc.Height=rows;
            desc.MipLevels=desc.ArraySize=desc.SampleDesc.Count=1;
            desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
            desc.BindFlags=D3D11_BIND_RENDER_TARGET;
            if(!r.check(r.device->CreateTexture2D(&desc,nullptr,&r.meter_target),"Light meter target"))return false;
            desc.BindFlags=0;desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
            if(!r.check(r.device->CreateTexture2D(&desc,nullptr,&r.meter_read),"Light meter staging") ||
               !r.check(r.device->CreateRenderTargetView(r.meter_target.Get(),nullptr,&r.meter_rtv),"Light meter view"))return false;
        }
        if(r.pending_serial) {
            D3D11_MAPPED_SUBRESOURCE pixels={};
            const HRESULT status=r.context->Map(r.meter_read.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&pixels);
            if(status!=DXGI_ERROR_WAS_STILL_DRAWING) {
                if(!r.check(status,"Light meter map"))return false;
                float strips[2]={};
                // A chest lamp can now cross either side of the screen.
                // Collect the strips separately and cap point highlights.
                for(unsigned y=2;y<rows-2;++y)for(unsigned x=0;x<columns;++x) {
                    if(x>=4 && x<columns-4)continue;
                    const auto *pixel=static_cast<const uint8_t *>(pixels.pData)+y*pixels.RowPitch+x*4;
                    strips[x<4?0:1]+=(std::min)(0.55f,(0.2126f*pixel[0]+0.7152f*pixel[1]+0.0722f*pixel[2])/255.0f);
                }
                r.context->Unmap(r.meter_read.Get(),0);
                for(float &level:strips)level/=float(4*(rows-4));
                // Off: require both sides to be dark (<.145). On: limit
                // the brighter side's contribution to .05 above the darker
                // one. If only one side catches the beam, the other stays
                // below .145, so the reading cannot cross .20 by itself.
                const float low=(std::min)(strips[0],strips[1]);
                const float high=(std::max)(strips[0],strips[1]);
                r.measured_light=r.pending_beam?(std::min)(low+0.05f,0.5f*(low+high)):high;
                r.measured_room=r.pending_room;r.measured_serial=r.pending_serial;r.pending_serial=0;
            }
        }
        if(!r.pending_serial && (meter.meter_generation!=r.measured_room || !r.measured_serial ||
            meter.meter_serial>=r.measured_serial+3)) {
            if(!blit(r.composition_srv.Get(),r.meter_rtv.Get(),columns,rows,0))return false;
            r.context->CopyResource(r.meter_read.Get(),r.meter_target.Get());
            // Retain the state of this copy, not the later Map frame.
            r.pending_beam=meter.beam>0;
            r.pending_room=meter.meter_generation;r.pending_serial=meter.meter_serial;
        }
    }
    if(r.scene_drawn && r.options.post.enabled) {
        std::string error;
        if(!r.postprocess.draw(r.context.Get(),r.composition_srv.Get(),r.filtered_rtv.Get(),nullptr,r.options.fsr1,error))
            return r.invalid(error.c_str());
        r.context->CopyResource(r.composition.Get(),r.filtered.Get());
    }
    unsigned ui_width=r.output_width,ui_height=r.output_height;
    if(r.swapchain) {
        DXGI_SWAP_CHAIN_DESC swap={};RECT client={};
        if(!r.check(r.swapchain->GetDesc(&swap),"UI window description"))return false;
        if(GetClientRect(swap.OutputWindow,&client) && client.right>0 && client.bottom>0) {
            const double scale=(std::min)(double(client.right)/r.output_width,double(client.bottom)/r.output_height);
            ui_width=(std::max)(1u,unsigned(std::lround(r.output_width*scale)));
            ui_height=(std::max)(1u,unsigned(std::lround(r.output_height*scale)));
            if (r.hd_movie_canvas) { ui_width=unsigned(client.right); ui_height=unsigned(client.bottom); }
        }
    }
    if(!r.ui_dsv || ui_width!=r.ui_width || ui_height!=r.ui_height) {
        // 新尺寸和最后创建的深度视图共同标记就绪，失败后切回旧尺寸也必须重建。
        r.ui_width=r.ui_height=0;
        r.ui_dsv.Reset();r.ui_depth.Reset();r.ui_srv.Reset();r.ui_rtv.Reset();r.ui_color.Reset();
        D3D11_TEXTURE2D_DESC desc={};desc.Width=ui_width;desc.Height=ui_height;
        desc.MipLevels=desc.ArraySize=desc.SampleDesc.Count=1;
        desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
        if(!r.check(r.device->CreateTexture2D(&desc,nullptr,&r.ui_color),"Window UI color") ||
           !r.check(r.device->CreateRenderTargetView(r.ui_color.Get(),nullptr,&r.ui_rtv),"Window UI target") ||
           !r.check(r.device->CreateShaderResourceView(r.ui_color.Get(),nullptr,&r.ui_srv),"Window UI view"))return false;
        desc.Format=DXGI_FORMAT_D16_UNORM;desc.BindFlags=D3D11_BIND_DEPTH_STENCIL;
        if(!r.check(r.device->CreateTexture2D(&desc,nullptr,&r.ui_depth),"Window UI depth") ||
           !r.check(r.device->CreateDepthStencilView(r.ui_depth.Get(),nullptr,&r.ui_dsv),"Window UI depth view"))return false;
        r.ui_width=ui_width;r.ui_height=ui_height;
    }
    if(!blit(r.composition_srv.Get(),r.ui_rtv.Get(),ui_width,ui_height,0))return false;
    r.context->ClearDepthStencilView(r.ui_dsv.Get(),D3D11_CLEAR_DEPTH,0,0);
    r.output=r.ui_color;r.rtv=r.ui_rtv;r.dsv=r.ui_dsv;
    r.render_width=ui_width;r.render_height=ui_height;r.scene_finished=true;
    return true;
}

float QuadRenderer::ui_pixel_density() const
{
    const auto &r=*impl;
    if(!r.width || !r.height || !r.output_width || !r.output_height)return 1.0f;
    if(r.scene_finished && r.ui_width && r.ui_height)
        return (std::min)(float(r.ui_width)/float(r.width),float(r.ui_height)/float(r.height));
    if(r.swapchain) {
        DXGI_SWAP_CHAIN_DESC desc={};RECT client={};
        if(SUCCEEDED(r.swapchain->GetDesc(&desc)) && GetClientRect(desc.OutputWindow,&client) && client.right>0 && client.bottom>0) {
            const float scale=(std::min)(float(client.right)/float(r.output_width),float(client.bottom)/float(r.output_height));
            return scale*(std::min)(float(r.output_width)/float(r.width),float(r.output_height)/float(r.height));
        }
    }
    return (std::min)(float(r.output_width)/float(r.width),float(r.output_height)/float(r.height));
}

void QuadRenderer::movie_canvas() { impl->hd_movie_canvas=true; }
bool QuadRenderer::draw_movie_image(const Quad &original,float display_aspect)
{
    auto &r=*impl;
    if(!r.scene_finished || r.selected!=movie_texture_slot || !r.srv || !r.ui_rtv ||
       !r.render_width || !r.render_height || !r.width || !r.height)
        return r.invalid("Movie canvas unavailable");
    float sx=1,sy=1; r.ui_scale(sx,sy);
    const float width=float(r.render_width),height=float(r.render_height);
    Quad q=original;
    if(r.hd_movie_canvas) {
        if(!std::isfinite(display_aspect) || display_aspect<=0)
            return r.invalid("HD movie aspect unavailable");
        const float canvas=width/height;
        const float x=(display_aspect<canvas ? display_aspect/canvas : 1.0f)/sx;
        const float y=(display_aspect>canvas ? canvas/display_aspect : 1.0f)/sy;
        q.left=float(r.width)*(1-x)*0.5f; q.right=float(r.width)*(1+x)*0.5f;
        q.top=float(r.height)*(1-y)*0.5f; q.bottom=float(r.height)*(1+y)*0.5f;
    }
    if(!r.options.post.enabled || !r.options.post.movies)return draw(q,false,true);

    // Same pixel edges as submit()/ui_mapping(). Source UVs cover the film,
    // not the surrounding bars. Never resample through the scene AA targets.
    const PostProcessPass::MovieViewport movie={
        width*(0.5f+(q.left/float(r.width)-0.5f)*sx),
        height*(0.5f+(q.top/float(r.height)-0.5f)*sy),
        width*sx*((q.right-q.left)/float(r.width)),
        height*sy*((q.bottom-q.top)/float(r.height))};
    std::string error;
    if(!r.postprocess.draw(r.context.Get(),r.srv.Get(),r.ui_rtv.Get(),&movie,false,error))
        return r.invalid(error.c_str());
    return true;
}

bool QuadRenderer::texture(uint32_t width, uint32_t height, const uint8_t *rgba, size_t size)
{
    return texture_slot(0, width, height, rgba, size) && select_texture(0);
}

// Invert the same centered UI mapping and final backbuffer viewport as
// draw() and blit(filter=6), including PS2 screen position calibration.
bool QuadRenderer::menu_point(unsigned client_width,unsigned client_height,int x,int y,float &u,float &v) const
{
    const auto &r=*impl;
    if(!client_width || !client_height || !r.output_width || !r.output_height ||
       !r.render_width || !r.render_height || r.hd_movie_canvas ||
       r.width!=640u || r.height!=480u || x<0 || y<0 ||
       unsigned(x)>=client_width || unsigned(y)>=client_height)return false;
    const float scale=(std::min)(float(client_width)/float(r.output_width),
                                  float(client_height)/float(r.output_height));
    const float w=float(r.output_width)*scale,h=float(r.output_height)*scale;
    float sx=1,sy=1;
    r.ui_scale(sx,sy);
    const float dx=float(x)+0.5f-float(client_width)*0.5f-float(r.display_x)*h/480.0f;
    const float dy=float(y)+0.5f-float(client_height)*0.5f-float(r.display_y)*h/480.0f;
    u=320.0f+dx*640.0f/(w*sx);
    v=240.0f+dy*480.0f/(h*sy);
    return std::abs(dx)<w*0.5f && std::abs(dy)<h*0.5f;
}

Quad QuadRenderer::hud_viewport() const
{
    float sx=1,sy=1;
    if(impl->render_width && impl->render_height)impl->ui_scale(sx,sy);
    return {320-320/sx,240-240/sy,320+320/sx,240+240/sy,0,0,1,1,{1,1,1,1}};
}

Quad QuadRenderer::artwork_rect(float top,float bottom) const
{
    const auto &r=*impl;
    float sx=1,sy=1;
    if(r.render_width && r.render_height)r.ui_scale(sx,sy);
    const float span=(std::min)(4.0f/3.0f,1.0f/sx);
    const float side=(span-1.0f)*320.0f;
    const float crop=(1.0f-span*0.75f)*0.5f;
    return {-side,top,640.0f+side,bottom,crop,0,1.0f-crop,1,{1,1,1,1}};
}

bool QuadRenderer::artwork_available(unsigned slot) const
{
    return texture_available(slot) && impl->texture_width[slot]==1920u && impl->texture_height[slot]==1080u;
}

bool QuadRenderer::supports_scene_msaa(unsigned samples) const
{
    // Query the same non-temporal color/depth pair as target(). Do not
    // allocate a second device, change the target or poison renderer errors.
    UINT color=0,depth=0;
    return impl->device.Get() &&
        SUCCEEDED(impl->device->CheckMultisampleQualityLevels(DXGI_FORMAT_R8G8B8A8_UNORM,samples,&color)) &&
        SUCCEEDED(impl->device->CheckMultisampleQualityLevels(DXGI_FORMAT_D16_UNORM,samples,&depth)) &&
        color!=0 && depth!=0;
}

bool QuadRenderer::texture_available(unsigned slot) const
{
    return slot < texture_slots && impl->slots[slot].Get() != nullptr;
}

bool QuadRenderer::select_texture(unsigned slot)
{
    auto &r = *impl;
    if (slot >= texture_slots || !r.slots[slot])
        return r.invalid("Unregistered texture slot");
    if (r.srv.Get() != r.slots[slot].Get()) r.srv = r.slots[slot];
    r.selected = slot;
    return true;
}

bool QuadRenderer::texture_slot(unsigned slot, uint32_t width, uint32_t height, const uint8_t *rgba,
                                size_t size, uint8_t address_mode)
{
    auto &r = *impl;
    const unsigned extent=slot>=host_overlay_texture_slot?16384u:4096u;
    if (slot >= texture_slots || !r.device || !rgba || !width || !height || width > extent || height > extent ||
        size != static_cast<uint64_t>(width) * height * 4 ||
        address_mode > RECVX_TEXTURE_ADDRESS_REPEAT ||
        !repeat_dimensions_supported(width, height, address_mode))
        return r.invalid("Invalid texture size/state");
    if (r.slots[slot] && r.texture_width[slot] == width && r.texture_height[slot] == height &&
        r.texture_address_mode[slot] == address_mode &&
        r.texture_pixels[slot].matches(rgba, size)) {
        r.texture_source_global_index[slot] = UINT32_MAX;
        return true;
    }
    Impl::PixelCopy retained;
    retained.assign(rgba, size);
    ComPtr<ID3D11ShaderResourceView> view;
    if (!r.upload_rgba({width, height, rgba, size, address_mode}, view, "Texture upload", "Texture view"))
        return false;
    r.note_object_texture_write(slot);
    r.slots[slot] = view;
    r.texture_width[slot] = width;
    r.texture_height[slot] = height;
    r.texture_address_mode[slot] = address_mode;
    r.texture_source_global_index[slot] = UINT32_MAX;
    r.texture_pixels[slot] = std::move(retained);
    if (r.selected == slot)
        r.srv = view;
    return true;
}

bool QuadRenderer::release_texture(unsigned slot)
{
    auto &r = *impl;
    if (slot >= texture_slots || !r.device)
        return r.invalid("Invalid texture release slot/device");
    // 回标题或显式清槽时释放整组。普通关包只撤下活动槽，保留设备成品。
    if (slot >= inventory_texture_slot && slot < inventory_texture_slot + inventory_texture_capacity)
        inventory_cache.reset();
    ID3D11ShaderResourceView *empty = nullptr;
    r.context->PSSetShaderResources(0, 1, &empty);
    if (r.selected == slot)
        r.srv.Reset();
    r.slots[slot].Reset();
    r.texture_width[slot] = r.texture_height[slot] = 0;
    r.texture_address_mode[slot] = RECVX_TEXTURE_ADDRESS_CLAMP;
    r.texture_source_global_index[slot] = UINT32_MAX;
    r.discard_texture_pixels(slot);
    return true;
}

bool QuadRenderer::texture_batch(unsigned first, unsigned capacity,
                                 const TexturePixels *images, unsigned count)
{
    return texture_batch_range(first, capacity, images, count, 0, 0);
}

bool QuadRenderer::player_texture_batch(const TexturePixels *images,
    unsigned player_count, unsigned weapon_count)
{
    if (!player_count || player_count > player_texture_capacity || weapon_count > weapon_texture_capacity)
        return impl->invalid("Invalid player/weapon texture counts");
    return texture_batch_range(player_texture_slot, player_texture_capacity + weapon_texture_capacity,
        images, player_texture_capacity + weapon_count, player_count, player_texture_capacity);
}

bool QuadRenderer::texture_batch_range(unsigned first, unsigned capacity,
    const TexturePixels *images, unsigned count, unsigned gap_begin, unsigned gap_end)
{
    auto &r = *impl;
    if (!r.device || first > texture_slots || capacity > texture_slots - first ||
        count > capacity || (count && !images))
        return r.invalid("Invalid model texture batch range");
    std::vector<ComPtr<ID3D11ShaderResourceView>> staged(count);
    std::vector<Impl::PixelCopy> retained(count);
    std::vector<bool> reused(count, false);
    for (unsigned i = 0; i < count; ++i)
    {
        if (i >= gap_begin && i < gap_end) continue;
        const auto &im = images[i];
        if (!im.rgba || !im.width || !im.height || im.width > 4096 || im.height > 4096 ||
            im.size != static_cast<uint64_t>(im.width) * im.height * 4 ||
            im.address_mode > RECVX_TEXTURE_ADDRESS_REPEAT ||
            !repeat_dimensions_supported(im.width, im.height, im.address_mode))
            return r.invalid("Invalid model texture batch pixels");
        const unsigned slot = first + i;
        if (r.slots[slot] && r.texture_width[slot] == im.width &&
            r.texture_height[slot] == im.height &&
            r.texture_address_mode[slot] == im.address_mode &&
            r.texture_pixels[slot].matches(im.rgba, im.size)) {
            reused[i] = true;
            continue;
        }
        retained[i].assign(im.rgba, im.size);
        if (!r.upload_rgba(im, staged[i], "Model texture upload", "Model texture view")) return false;
    }
    ID3D11ShaderResourceView *empty = nullptr;
    r.context->PSSetShaderResources(0, 1, &empty);
    for (unsigned i = 0; i < capacity; ++i)
    {
        const unsigned slot = first + i;
        const bool populated = i < count && (i < gap_begin || i >= gap_end);
        if (!populated) {
            r.slots[slot].Reset();
            r.discard_texture_pixels(slot);
        } else if (!reused[i]) {
            r.note_object_texture_write(slot);
            r.slots[slot] = std::move(staged[i]);
            r.texture_pixels[slot] = std::move(retained[i]);
        }
        r.texture_width[slot] = populated ? images[i].width : 0;
        r.texture_height[slot] = populated ? images[i].height : 0;
        r.texture_address_mode[slot] = populated ? images[i].address_mode : RECVX_TEXTURE_ADDRESS_CLAMP;
        r.texture_source_global_index[slot] = populated ? images[i].source_global_index : UINT32_MAX;
        if (r.selected == slot) r.srv = r.slots[slot];
    }
    return true;
}

bool QuadRenderer::texture_batch_resident(unsigned first, unsigned capacity,
    const TexturePixels *images, unsigned count, std::shared_ptr<ResidentTextureBatch> &resident)
{
    auto &r = *impl;
    if (!r.device || first > texture_slots || capacity > texture_slots - first ||
        count > capacity || (count && !images))
        return r.invalid("Invalid resident model texture range");
    if (!resident) {
        std::shared_ptr<ResidentTextureBatch> staged;
        if (!resident_texture_create(images, count, staged) ||
            !bind_resident_textures(first, capacity, *staged)) return false;
        resident = std::move(staged);
        return true;
    }
    if (resident->device.Get() != r.device.Get() || resident->entries.size() != count)
        return r.invalid("Resident model texture owner changed without retirement");
    for (unsigned i = 0; i < count; ++i) {
        const auto &im = images[i];
        const auto &entry = resident->entries[i];
        if (!im.rgba || !entry.view || !im.width || !im.height ||
            im.width > 4096 || im.height > 4096 ||
            im.size != static_cast<uint64_t>(im.width)*im.height*4 ||
            entry.width != im.width || entry.height != im.height ||
            im.address_mode > RECVX_TEXTURE_ADDRESS_REPEAT ||
            !repeat_dimensions_supported(im.width, im.height, im.address_mode) ||
            entry.address_mode != im.address_mode || entry.global_index != im.source_global_index)
            return r.invalid("Invalid resident model texture identity");
    }
    return bind_resident_textures(first, capacity, *resident);
}

bool QuadRenderer::bind_resident_textures(unsigned first, unsigned capacity, const ResidentTextureBatch &resident)
{
    auto &r = *impl;
    const auto count = resident.entries.size();
    if (!r.device || resident.device.Get() != r.device.Get() || first > texture_slots ||
        capacity > texture_slots - first || count > capacity)
        return r.invalid("Invalid resident texture binding");
    // 创建时已逐张验证，重绑只借用原视图。短批次成功后清空尾槽。
    ID3D11ShaderResourceView *empty = nullptr;
    r.context->PSSetShaderResources(0, 1, &empty);
    const ResidentTexture unused{};
    const bool shared=first==room_object_shared_texture_slot && capacity==room_object_shared_texture_capacity;
    const unsigned used=static_cast<unsigned>(count);
    const unsigned scan=shared?(std::max)(used,r.object_texture_prefix):capacity;
    for (unsigned i = 0; i < scan; ++i) {
        const unsigned slot = first + i;
        const auto &entry = i < count ? resident.entries[i] : unused;
        if (r.slots[slot].Get() != entry.view.Get() || r.texture_source_global_index[slot] != entry.global_index)
            r.bind_borrowed_view(slot, entry);
    }
    if(!shared)return true;
    r.object_texture_prefix=used;
#ifndef RECVX_DISTRIBUTION
    ++r.room_uploads.shared_texture_binds;
    r.room_uploads.shared_texture_scans+=scan;
#endif
    return true;
}

bool QuadRenderer::refresh_inventory_textures(const TexturePixels *images, unsigned count,
    const ResidentTextureBatch &previous, unsigned reuse_mask, std::shared_ptr<ResidentTextureBatch> &resident)
{
    // 旧批次仍持有全部视图。新批次逐槽借用或上传，成功后才一起切换。
    static_assert(inventory_texture_capacity < 32u);
    if (count != inventory_texture_capacity || !reuse_mask ||
        (reuse_mask >> inventory_texture_capacity) || previous.entries.size() != count ||
        previous.device.Get() != impl->device.Get())
        return impl->invalid("Invalid inventory texture reuse owner");
    std::shared_ptr<ResidentTextureBatch> staged;
    if (!resident_texture_create(images, count, staged, &previous, reuse_mask) ||
        !bind_resident_textures(inventory_texture_slot, count, *staged)) return false;
    resident = std::move(staged);
    return true;
}

bool QuadRenderer::resident_texture_create(const TexturePixels *images, unsigned count,
    std::shared_ptr<ResidentTextureBatch> &resident, const ResidentTextureBatch *previous, unsigned reuse_mask)
{
    auto &r = *impl;
    // 通用批次允许空集和武器槽等大批次，房间流仍在入口独立限制为 1 到 256 张。
    if (!r.device || (count && !images) || count > texture_slots)
        return r.invalid("Invalid resident texture publication owner");
    auto staged = std::make_shared<ResidentTextureBatch>();
    staged->device = r.device;
    staged->entries.resize(count);
    for (unsigned i = 0; i < count; ++i) {
        const auto &im = images[i];
        if (!im.rgba || !im.width || !im.height || im.width > 4096u || im.height > 4096u ||
            im.size != static_cast<uint64_t>(im.width)*im.height*4u ||
            im.address_mode > RECVX_TEXTURE_ADDRESS_REPEAT ||
            !repeat_dimensions_supported(im.width, im.height, im.address_mode))
            return r.invalid("Invalid Monitor model texture pixels");
        auto &entry = staged->entries[i];
        if (previous && i < inventory_texture_capacity && (reuse_mask & (1u << i))) {
            // 复用槽传入本次原图，已缓存的高清视图须与其四倍尺寸和寻址信息一致。
            if (!resident_texture_view_valid(*previous, r.device.Get(), i))
                return r.invalid("Invalid inventory texture reuse view");
            const auto &old = previous->entries[i];
            if (old.width != im.width * 4u || old.height != im.height * 4u ||
                old.address_mode != im.address_mode || old.global_index != im.source_global_index)
                return r.invalid("Invalid inventory texture reuse identity");
            entry = old;
            continue;
        }
        if (!r.upload_rgba(im, entry.view, "Monitor model texture upload", "Monitor model texture view"))
            return false;
        entry.width = im.width;
        entry.height = im.height;
        entry.address_mode = im.address_mode;
        entry.global_index = im.source_global_index;
    }
    resident = std::move(staged);
    return true;
}

bool QuadRenderer::room_model_publish(uint64_t generation, unsigned stream,
    const TexturePixels *images, unsigned count)
{
    auto &r = *impl;
    if (!r.device || !generation || !stream || !images || !count || count > 256u ||
        (r.room_model_generation && r.room_model_generation != generation))
        return r.invalid("Invalid Monitor model texture publication owner");
    if (r.room_models.find(stream) != r.room_models.end())
        return r.invalid("Monitor model list already published");
    std::shared_ptr<ResidentTextureBatch> staged;
    if (!resident_texture_create(images, count, staged)) return false;
    r.room_models.emplace(stream,std::move(staged));
    r.room_model_generation = generation;
    return true;
}

bool QuadRenderer::room_model_bind(uint64_t generation, unsigned stream, unsigned first, unsigned capacity)
{
    auto &r = *impl;
    const auto found = r.room_models.find(stream);
    if (!r.device || !generation || generation != r.room_model_generation || found == r.room_models.end() ||
        first > texture_slots || capacity > texture_slots-first || !found->second || found->second->entries.size() > capacity)
        return r.invalid("Unpublished Monitor model list binding");
    return bind_resident_textures(first, capacity, *found->second);
}

bool QuadRenderer::room_model_texture_acquire(uint64_t generation, unsigned stream,
    unsigned local, TextureLease &lease)
{
    auto &r = *impl;
    const auto found = r.room_models.find(stream);
    if (!r.device || !generation || generation != r.room_model_generation ||
        found == r.room_models.end() || !found->second ||
        !resident_texture_view_valid(*found->second, r.device.Get(), local))
        return r.invalid("Unpublished Monitor room texture acquisition");
    TextureLease staged;
    staged.batch_ = found->second;
    staged.local_ = local;
    lease = std::move(staged);
    return true;
}

bool QuadRenderer::texture_lease_create(const TexturePixels &image, TextureLease &lease)
{
    std::shared_ptr<ResidentTextureBatch> resident;
    if (!resident_texture_create(&image, 1u, resident)) return false;
    TextureLease staged;
    staged.batch_ = std::move(resident);
    lease = std::move(staged);
    return true;
}

bool QuadRenderer::texture_binding_acquire(unsigned slot,TextureLease &lease)
{
    auto &r=*impl;
    if(!r.device || slot>=texture_slots || !r.slots[slot] ||
       !r.texture_width[slot] || !r.texture_height[slot])
        return r.invalid("Model snapshot requires an actual texture binding");
    try {
        auto resident=std::make_shared<ResidentTextureBatch>();
        resident->device = r.device;
        resident->entries.push_back({r.slots[slot], r.texture_width[slot], r.texture_height[slot],
                                     r.texture_address_mode[slot], r.texture_source_global_index[slot]});
        if(!resident_texture_view_valid(*resident,r.device.Get(),0u))
            return r.invalid("Model snapshot texture metadata refused");
        TextureLease staged;staged.batch_=std::move(resident);lease=std::move(staged);return true;
    } catch(const std::bad_alloc &) {
        return r.invalid("Model snapshot texture lease allocation refused");
    }
}

bool QuadRenderer::texture_lease_bind(const TextureLease &lease, unsigned slot)
{
    auto &r = *impl;
    if (!lease.batch_ || slot >= texture_slots ||
        !resident_texture_view_valid(*lease.batch_, r.device.Get(), lease.local_))
        return r.invalid("Invalid held texture resource binding");
    const auto &entry = lease.batch_->entries[lease.local_];
    if (r.slots[slot].Get() == entry.view.Get() && r.texture_source_global_index[slot] == entry.global_index)
        return true;
    ID3D11ShaderResourceView *empty = nullptr;
    r.context->PSSetShaderResources(0, 1, &empty);
    r.bind_borrowed_view(slot, entry);
    return true;
}

bool QuadRenderer::room_model_texture_bind(uint64_t generation, unsigned stream, unsigned local, unsigned slot)
{
    TextureLease lease;
    return room_model_texture_acquire(generation, stream, local, lease) &&
        texture_lease_bind(lease, slot);
}

bool QuadRenderer::room_models_retire(uint64_t generation)
{
    auto &r = *impl;
    if(source_ot_pending())return r.invalid("renderer.source-ot.pending: model retirement requires explicit flush or retirement");
    if (r.room_models.empty()) return true;
    if (!r.device || !generation || generation != r.room_model_generation)
        return r.invalid("Monitor model list retirement generation mismatch");
    ID3D11ShaderResourceView *empty = nullptr;
    r.context->PSSetShaderResources(0,1,&empty);
    for (unsigned slot = 0; slot < texture_slots; ++slot) {
        if (!r.slots[slot]) continue;
        bool borrowed = false;
        for (const auto &entry : r.room_models) {
            for (const auto &texture : entry.second->entries)
                if (r.slots[slot].Get() == texture.view.Get()) { borrowed = true; break; }
            if (borrowed) break;
        }
        if (!borrowed) continue;
        if (r.selected == slot) r.srv.Reset();
        r.slots[slot].Reset(); r.texture_width[slot] = r.texture_height[slot] = 0;
        r.texture_address_mode[slot] = RECVX_TEXTURE_ADDRESS_CLAMP;
        r.texture_source_global_index[slot] = UINT32_MAX;
        r.discard_texture_pixels(slot);
    }
    r.room_models.clear(); r.room_model_generation = 0;
    r.object_texture_prefix=room_object_shared_texture_capacity;
    r.source_current_texture_global_index = UINT32_MAX;
    return true;
}

bool QuadRenderer::texture_palette_batch(unsigned first, unsigned capacity,
                                        const TexturePixels *images, unsigned count,
                                        const uint32_t *words, const uint8_t *known,
                                        unsigned palette_count)
{
    auto &renderer = *impl;
    if (!renderer.device || !words || !known || palette_count != 1024)
        return renderer.invalid("Invalid texture/palette publication");
    for (unsigned index = 0; index < palette_count; ++index)
        if (known[index] > 1)
            return renderer.invalid("Invalid texture/palette known marker");
    uint32_t staged_words[1024];
    uint8_t staged_known[1024];
    std::memcpy(staged_words, words, sizeof(staged_words));
    std::memcpy(staged_known, known, sizeof(staged_known));
    if (!texture_batch(first, capacity, images, count)) return false;
    std::memcpy(renderer.palette, staged_words, sizeof(staged_words));
    std::memcpy(renderer.palette_known, staged_known, sizeof(staged_known));
    return true;
}

bool QuadRenderer::palette(const uint32_t *words, const uint8_t *known, unsigned count)
{
    auto &r = *impl;
    if (!r.device || !words || !known || count != 1024)
        return r.invalid("Invalid palette publication");
    for (unsigned index = 0; index < count; ++index)
        if (known[index] > 1)
            return r.invalid("Invalid palette known marker");
    std::memcpy(r.palette, words, sizeof(r.palette));
    std::memcpy(r.palette_known, known, sizeof(r.palette_known));
    return true;
}

bool QuadRenderer::palette_snapshot(uint32_t *words, uint8_t *known, unsigned count) const
{
    const auto &renderer = *impl;
    if (!renderer.device || !words || !known || count != 1024) return false;
    std::memcpy(words, renderer.palette, sizeof(renderer.palette));
    std::memcpy(known, renderer.palette_known, sizeof(renderer.palette_known));
    return true;
}

bool QuadRenderer::clear(const float color[4])
{
    return clear_scene(color,{});
}

bool QuadRenderer::clear(const float color[4],const SceneProjectionSample &sample)
{
    auto &r=*impl;
    if(source_ot_pending())return r.invalid("renderer.source-ot.pending: clear requires explicit flush or retirement");
    if(!sample.data_ || !r.projection_sample_pending(*sample.data_) || !color)
        return r.invalid("renderer.scene-projection.clear: stale sample or scene state");
    for(unsigned i=0;i<4;++i)
        if(!std::isfinite(color[i]) || color[i]<0 || color[i]>1)
            return r.invalid("Invalid clear color");
    // Only after complete admission may the prospective room/camera own history.
    temporal_scene(sample.data_->key.generation,sample.data_->key.camera_identity);
    return clear_scene(color,sample.data_);
}

bool QuadRenderer::clear_scene(const float color[4],const std::shared_ptr<const SceneProjectionData> &sample)
{
    auto &r = *impl;
    if(source_ot_pending())return r.invalid("renderer.source-ot.pending: clear requires explicit flush or retirement");
    if(r.shadow_collecting)cancel_character_shadows();
    r.shadow_draw_count=0;
    r.shadow_collecting=r.shadow_receiving=r.shadow_depth_pass=false;r.shadow_role=ShadowRole::Occluder;
    if (!r.rtv || !color)
        return r.invalid("No render target/color");
    for (unsigned i = 0; i < 4; i++)
        if (!std::isfinite(color[i]) || color[i] < 0 || color[i] > 1)
            return r.invalid("Invalid clear color");
    r.invalidate_scene_projection();
    ID3D11ShaderResourceView *empty_hd=nullptr;
    r.context->PSSetShaderResources(6,1,&empty_hd);
    if(r.hd.begin(r.device.Get(),r.options.hd_textures)) {
        r.history_reset=true;r.history_valid=false;
    }
    if(!r.scene_drawn) {r.history_reset=true;r.history_valid=false;r.motion_frames.clear();}
    r.hd_movie_canvas=false;
    r.modifier_volumes.clear();r.mirror_modifier_volumes.clear();
    r.modifier_frame_maps=r.modifier_frame_reuses=0;
    ID3D11ShaderResourceView *modifier_empty=nullptr;r.context->PSSetShaderResources(5,1,&modifier_empty);
    r.scene_finished=false;r.scene_drawn=false;++r.frame_number;r.motion_ordinals.clear();r.motion_id=0;
    for(auto it=r.motion_frames.begin();it!=r.motion_frames.end();) {
        if(it->second.frame+1<r.frame_number)it=r.motion_frames.erase(it);else ++it;
    }
    r.previous_jitter[0]=r.jitter[0];r.previous_jitter[1]=r.jitter[1];
    if(sample)std::copy_n(sample->jitter,2,r.jitter);
    else scene_frame_jitter(r.frame_number,r.options.temporal!=TemporalAA::Off,r.jitter);
    r.scene_projection=sample;
    r.render_width=r.scene_width;r.render_height=r.scene_height;
    r.output=r.scene;r.rtv=r.scene_rtv;r.dsv=r.scene_dsv;
    r.context->OMSetRenderTargets(0,nullptr,nullptr);
    ID3D11ShaderResourceView *empty[5]={};r.context->PSSetShaderResources(0,5,empty);
    if(r.motion_rtv) {const float zero[4]={};r.context->ClearRenderTargetView(r.motion_rtv.Get(),zero);}
    r.context->ClearDepthStencilView(r.composition_dsv.Get(),D3D11_CLEAR_DEPTH,0,0);
    r.context->ClearRenderTargetView(r.rtv.Get(), color);
    r.context->ClearDepthStencilView(r.dsv.Get(), D3D11_CLEAR_DEPTH, 0, 0);
    return true;
}

bool QuadRenderer::draw(const Quad &q, bool blend, bool linear)
{
    return submit(q, blend, linear, 0, 0, 0);
}

bool QuadRenderer::draw_rotated(const RotatedQuad &q, bool blend, bool linear)
{
    return draw_rotated_batch(&q, 1, blend, linear, false);
}

bool QuadRenderer::draw_rotated_batch(const RotatedQuad *quads, unsigned count, bool blend, bool linear, bool source_alpha)
{
    auto &r = *impl;
    if (!r.device || !r.rtv || !r.srv || !r.rotated_vs || !r.rotated_layout)
        return r.invalid("Rotated quad renderer state missing");
    constexpr unsigned max_quads = 17;
    if (!quads || !count || count > max_quads)
        return r.invalid("Rotated quad count invalid");
    struct Vertex { float position[2], uv[2], color[4]; } vertices[max_quads * 6];
    const unsigned indices[6] = {0, 1, 2, 0, 2, 3};
    for (unsigned quad = 0; quad < count; ++quad) {
        const auto &q = quads[quad];
        if (memcmp(q.color, quads[0].color, sizeof(q.color)))
            return r.invalid("Rotated quad batch tint changed");
        for (unsigned i = 0; i < 6; ++i) {
            const unsigned source = indices[i];
            auto &vertex = vertices[quad * 6 + i];
            memcpy(vertex.position, q.position[source], sizeof(vertex.position));
            memcpy(vertex.uv, q.uv[source], sizeof(vertex.uv));
            memcpy(vertex.color, q.color, sizeof(vertex.color));
            for (unsigned j = 0; j < 2; ++j) {
                if (!std::isfinite(vertex.position[j]) || std::abs(vertex.position[j]) > 32768)
                    return r.invalid("Rotated quad position out of range");
                if (!std::isfinite(vertex.uv[j])) return r.invalid("Rotated quad UV invalid");
            }
        }
    }
    constexpr UINT capacity = 256u * 6u * static_cast<UINT>(sizeof(Vertex));
    const UINT bytes = count * 6u * static_cast<UINT>(sizeof(Vertex));
    if (!r.rotated_vertices) {
        D3D11_BUFFER_DESC desc = {};
        desc.ByteWidth = capacity; desc.Usage = D3D11_USAGE_DYNAMIC;
        desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (!r.check(r.device->CreateBuffer(&desc, nullptr, &r.rotated_vertices),
                     "Create rotated vertex buffer")) return false;
    }
    // Append only to untouched bytes. On wrap, DISCARD gives outstanding
    // draws their original storage even across frames and retained Presents.
    const UINT offset = bytes <= capacity - r.rotated_cursor ? r.rotated_cursor : 0;
    const D3D11_MAP mode = offset ? D3D11_MAP_WRITE_NO_OVERWRITE : D3D11_MAP_WRITE_DISCARD;
    D3D11_MAPPED_SUBRESOURCE mapping = {};
    if (!r.check(r.context->Map(r.rotated_vertices.Get(), 0, mode, 0, &mapping),
                 "Map rotated vertex buffer")) return false;
    std::memcpy(static_cast<unsigned char *>(mapping.pData) + offset, vertices, bytes);
    r.context->Unmap(r.rotated_vertices.Get(), 0);
    r.rotated_cursor = offset + bytes;
    const float bounds[4] = {0, 0, static_cast<float>(r.width), static_cast<float>(r.height)};
    float constants[24] = {};
    memcpy(constants + 8, quads[0].color, sizeof(quads[0].color));
    if (source_alpha) constants[13] = -1.0f;
    if(r.scene_finished && r.selected!=movie_texture_slot)
        for(unsigned i=8;i<11;++i) constants[i]*=r.options.post.ui_brightness;
    memcpy(constants + 16, bounds, sizeof(bounds));
    r.ui_scale(constants[0],constants[1]);
    r.upload_quad_constants(constants);
    D3D11_VIEWPORT viewport = {0, 0, static_cast<float>(r.render_width), static_cast<float>(r.render_height), 0, 1};
    const UINT stride = sizeof(Vertex);
    r.context->RSSetViewports(1, &viewport);
    r.context->RSSetState(r.raster.Get());
    r.context->OMSetRenderTargets(1, r.rtv.GetAddressOf(), nullptr);
    r.context->OMSetBlendState(blend ? r.alpha.Get() : r.opaque.Get(), nullptr, 0xffffffff);
    r.context->OMSetDepthStencilState(r.depth.Get(),0);
    r.context->IASetInputLayout(r.rotated_layout.Get());
    r.context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    r.context->IASetVertexBuffers(0, 1, r.rotated_vertices.GetAddressOf(), &stride, &offset);
    r.context->VSSetShader(r.rotated_vs.Get(), nullptr, 0);
    r.context->PSSetShader(r.ps.Get(), nullptr, 0);
    r.context->VSSetConstantBuffers(0, 1, r.constants.GetAddressOf());
    r.context->PSSetConstantBuffers(0, 1, r.constants.GetAddressOf());
    r.context->PSSetShaderResources(0, 1, r.srv.GetAddressOf());
    ID3D11SamplerState *sampler = linear ? r.linear.Get() : r.point.Get();
    r.context->PSSetSamplers(0, 1, &sampler);
    r.context->Draw(count * 6, 0);
    return r.check(r.device->GetDeviceRemovedReason(), "Rotated draw/device state");
}


bool QuadRenderer::draw_title(const Quad &q, uint32_t argb, uint16_t depth, bool transparent)
{
    auto &r = *impl;
    const float w = static_cast<float>(r.texture_width[r.selected]);
    const float h = static_cast<float>(r.texture_height[r.selected]);
    const float coords[] = {q.left,   q.top,    q.right,  q.bottom,
                            q.u0 * w, q.v0 * h, q.u1 * w, q.v1 * h};
    for (float value : coords)
        if (!std::isfinite(value) || value != std::floor(value) || std::abs(value) > 32768)
            return r.invalid("Title sprites require bounded integer endpoints/texels");
    if (!r.rtv || !r.srv || q.right <= q.left || q.bottom <= q.top ||
        (q.u1 - q.u0) * w != q.right - q.left || (q.v1 - q.v0) * h != q.bottom - q.top)
        return r.invalid("Title sprites require unit texel/pixel mapping");
    if (transparent)
    {
        r.context->OMSetRenderTargets(0, nullptr, nullptr);
        ID3D11ShaderResourceView *empty = nullptr;
        r.context->PSSetShaderResources(1, 1, &empty);
        if(!capture_destination())return false;
    }
    return transparent ? (submit(q, false, false, 2, argb, depth) &&
                          submit(q, false, false, 3, argb, depth))
                       : submit(q, false, false, 1, argb, depth);
}

bool QuadRenderer::draw_ui_text(const Quad &q, uint32_t argb, uint16_t depth)
{
    // Host labels retain the title plan's depth/order but sample Unicode ink
    // in physical output pixels, independent of the GS atlas texel contract.
    Quad tinted=q;
    tinted.color[0]=float((argb>>16)&255u)/255.0f;
    tinted.color[1]=float((argb>>8)&255u)/255.0f;
    tinted.color[2]=float(argb&255u)/255.0f;
    tinted.color[3]=float((argb>>24)&255u)/255.0f;
    return submit(tinted,true,true,7,0,depth);
}

bool QuadRenderer::draw_solid(const Quad &q, uint32_t argb, uint16_t depth)
{
    auto &r = *impl;
    const float coords[] = {q.left, q.top, q.right, q.bottom};
    for (float v : coords)
        if (!std::isfinite(v) || v != std::floor(v) || std::abs(v) > 2047)
            return r.invalid("Solid strip requires bounded integer coordinates");
    if (!r.rtv || q.right <= q.left || q.bottom <= q.top)
        return r.invalid("Invalid solid rectangle/target");
    r.context->OMSetRenderTargets(0, nullptr, nullptr);
    ID3D11ShaderResourceView *empty = nullptr;
    r.context->PSSetShaderResources(1, 1, &empty);
    if(!capture_destination())return false;
    return submit(q, false, false, 4, argb, depth);
}

bool QuadRenderer::draw_solid_triangle(float x, float y, float width, float height,
                                       bool down, uint32_t argb, uint16_t depth)
{
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(width) ||
        !std::isfinite(height) || width != 16.0f || height != 8.0f ||
        x != std::floor(x) || y != std::floor(y) || width <= 0 || height <= 0)
        return impl->invalid("Source cursor triangle requires 16x8 integer geometry");
    /* Rasterize the original 16x8 polygon as non-overlapping horizontal strips.
     * This preserves its integer pixel footprint while reusing the validated
     * solid-polygon blend/depth boundary. */
    for (int row = 0; row < 8; ++row) {
        const float inset = down ? float(row) : float(7 - row);
        const float left = x + inset;
        const float right = x + width - inset;
        if (right <= left) continue;
        if (!draw_solid({left, y + float(row), right, y + float(row + 1),
                         0, 0, 0, 0, {1, 1, 1, 1}}, argb, depth)) return false;
    }
    return true;
}

bool QuadRenderer::draw_polygon_rect(const Quad &quad, uint32_t argb)
{
    auto &r = *impl;
    if (!r.rtv) return r.invalid("Source polygon target missing");
    r.context->OMSetRenderTargets(0, nullptr, nullptr);
    ID3D11ShaderResourceView *empty = nullptr;
    r.context->PSSetShaderResources(1, 1, &empty);
    if (!capture_destination()) return false;
    return submit(quad, false, false, 4, argb, 0, true);
}

#ifndef RECVX_DISTRIBUTION
QuadRenderer::RoomUploadCounts QuadRenderer::room_upload_counts() const
{
    return impl->room_uploads;
}
#endif

bool QuadRenderer::draw_room(const RoomVertex *vertices, uint32_t vertex_count,
                             const uint16_t *indices, uint32_t index_count,
                             const float view_projection[16], const float color[4],
                             int texture_slot, bool blend, bool linear,
                             const RoomFog *fog, const RoomLighting *lighting, bool depth_write,
                             TextureAlphaRange alpha_range, bool additive, bool alpha_depth_write,
                             const RoomScissor *scissor, const ScreenMaterial *screen, bool source_2d,
                             bool source_3d, SourceBlend source_blend, ItemAlphaPass item_alpha_pass)
{
    auto &r = *impl;
    if(r.shadow_collecting && r.shadow_queue_failed)return false;
    const bool item_alpha = item_alpha_pass != ItemAlphaPass::None;
    if (item_alpha && (!r.scene_finished || r.rtv.Get() != r.ui_rtv.Get() ||
        r.dsv.Get() != r.ui_dsv.Get() || !scissor || !blend || !depth_write || alpha_depth_write ||
        !view_projection || screen || source_2d || source_3d || r.source_active || r.source_packet_pending ||
        r.source_ot.active || r.shadow_collecting || r.shadow_depth_pass || r.shadow_replaying ||
        r.shadow_constant_stream || r.trusted_room_submission || alpha_range != TextureAlphaRange::Byte128 ||
        (item_alpha_pass != ItemAlphaPass::Depth && item_alpha_pass != ItemAlphaPass::Color)))
        return r.invalid("Item alpha pass requires the inventory composition target");
    float source_projection[16]={};
    const bool source_heat=screen && screen->source_heat_packet;
    const bool source_heat_depth=screen && screen->source_heat_depth;
    if(source_heat_depth && !source_heat)return r.invalid("Source heat depth requires H packet material");
    struct HeatSubmission {
        Impl &renderer;std::shared_ptr<SourceCaptureData> capture;bool submitted=false;
        ~HeatSubmission() {
            if(capture && !submitted) {
                capture->state=SourceCaptureData::State::Failed;renderer.source_failed=true;
            }
        }
    } heat_submission{r,source_heat_depth?r.source_capture:nullptr};
    // A reached source tag can contain only GS kick-suppressed or derived-
    // filtered triangles. Deferred tags still retain source bytes, FIFO and SRV;
    // immediate tags finish after validation without geometry/shadow/motion.
    const bool empty_source_packet=r.source_packet_pending &&
        !source_2d && !source_3d &&
        vertex_count==0u && index_count==0u;
    const bool queue_source_effect=r.source_packet_pending && r.source_packet_pending->deferred &&
        (source_2d || source_3d) && !r.source_ot.replaying;
    if(source_2d && source_3d)return r.invalid("Source effect projection owners conflict");
    if(source_blend!=SourceBlend::Existing &&
       (source_blend!=SourceBlend::DestinationAttenuate || !source_3d || !blend || additive))
        return r.invalid("Source destination attenuation material invalid");
    if(source_3d) {
        /* Ordinary source effect quads share the room projection, but
         * cannot borrow shadow/auxiliary/lighting or trusted geometry owners.
         * The caller has accepted source blend8/6 or8/3 (GS0x44),
         * additive8/10 (GS0x48), or explicit11/3 destination attenuation.
         * A same-draw published-fog borrow uses the existing per-corner
         * power/255 shader path and generic fog validation below. */
        // One source sprite may expand to exactly three crossed strips in
        // the shoulder pass. Validate every strip on capture and replay.
        const bool crossed=vertex_count==12u && index_count==18u &&
            source_blend==SourceBlend::Existing && texture_slot>=int(room_effect_texture_slot) &&
            texture_slot<int(room_effect_texture_slot+room_effect_texture_capacity);
        if((r.shadow_collecting && !queue_source_effect) || r.shadow_replaying || r.shadow_depth_pass ||
           r.shadow_constant_stream || r.source_active || r.trusted_room_submission ||
           lighting || screen || scissor || !view_projection ||
           !blend || !depth_write || !alpha_depth_write ||
           alpha_range!=TextureAlphaRange::Byte128 || texture_slot<0 ||
           !vertices || !indices || !color || (!crossed && (vertex_count!=4u || index_count!=6u)))
            return r.invalid("Source 3D ownership/material invalid");
        const uint16_t strip[6]={0,1,2,2,1,3};
        for(unsigned i=0;i<index_count;++i)if(indices[i]!=4u*(i/6u)+strip[i%6u])
            return r.invalid("Source 3D strip topology invalid");
        for(unsigned i=0;i<4u;++i)
            if(color[i]!=1.0f)return r.invalid("Source 3D tint contract invalid");
        for(unsigned i=0;i<vertex_count;++i) {
            for(float component:vertices[i].tint)
                if(!std::isfinite(component) || component<0.0f || component>1.0f)
                    return r.invalid("Source 3D corner color invalid");
        }
    }
    if(source_2d) {
        // Full OT admits source 2D only through an identified packet. Keep
        // that refusal without deriving the packet projection from the OT.
        if(r.source_ot.active && r.source_ot.scope!=SourceDrawScope::OrdinaryMain &&
           !r.source_packet_pending && !r.source_ot.replaying)
            return r.invalid("Source full 2D packet owner required");
        const bool custom_2d=r.source_ot.replaying?r.source_ot.replay_custom_2d:
            (r.source_packet_pending && r.source_packet_pending->custom_2d);
        const auto domain=r.source_ot.replaying?r.source_ot.replay_2d_domain:
            (r.source_packet_pending?r.source_packet_pending->source_2d_domain:Source2DDomain::OrdinaryUI);
        const bool full_source_2d=domain==Source2DDomain::FullScene;
        if(full_source_2d && (!r.source_ot_current() ||
           (!queue_source_effect && !r.source_ot.replaying) ||
           (r.source_ot.replaying && (!view_projection ||
            view_projection!=r.source_ot.replay_2d_projection))))
            return r.invalid("Source full 2D sample/command owner invalid");
        /* Source ordinary 2D is not a room-camera or render-texture
         * draw. Admit only the captured strip/material contract.
         * GS packing gives Z16=65534 under the source clip bounds;
         * global OT order and device parity remain separate. */
        if((r.shadow_collecting && !queue_source_effect) || r.shadow_replaying || r.shadow_depth_pass ||
           r.shadow_constant_stream || r.source_active || r.trusted_room_submission ||
           lighting || fog || screen || scissor || additive ||
           (view_projection && !(full_source_2d && r.source_ot.replaying)) ||
           !blend || !depth_write || !alpha_depth_write ||
           alpha_range!=TextureAlphaRange::Byte128 || (!custom_2d && texture_slot<0) ||
           !vertices || !indices || !color ||
           (custom_2d?(vertex_count!=3u && vertex_count!=4u):vertex_count!=4u) ||
           index_count!=(vertex_count-2u)*3u ||
           !r.width || !r.height || !r.render_width || !r.render_height)
            return r.invalid("Source 2D ownership/material invalid");
        const uint16_t strip[6]={0,1,2,2,1,3},fan[6]={0,1,2,0,2,3};
        for(unsigned i=0;i<index_count;++i) {
            const uint16_t expected=custom_2d?(vertex_count==3u?uint16_t(i):fan[i]):strip[i];
            if(indices[i]!=expected)return r.invalid("Source 2D primitive topology invalid");
        }
        for(unsigned i=0;i<4u;++i)if(color[i]!=1.0f)
            return r.invalid("Source 2D tint contract invalid");
        for(unsigned i=0;i<vertex_count;++i) {
            if(!std::isfinite(vertices[i].z) || vertices[i].z<0.0f || vertices[i].z>1.0f ||
               (!custom_2d && vertices[i].z!=65534.0f/65535.0f))
                return r.invalid("Source 2D depth contract invalid");
            for(unsigned channel=0;channel<4u;++channel) {
                const float component=vertices[i].tint[channel];
                const float maximum=custom_2d && texture_slot<0 && channel<3u?255.0f/128.0f:1.0f;
                if(!std::isfinite(component) || component<0.0f || component>maximum)
                    return r.invalid("Source 2D corner color invalid");
            }
        }
        if(full_source_2d) {
            if(!r.source_ot.replaying) {
                /* The full raster coordinates were mapped by the presenter.
                 * Apply the same immutable world framing/jitter once here;
                 * hold_source_draw saves this effective matrix with the tag.
                 * Replay consumes that exact saved command, not live UI scale. */
                const auto &sample=*r.source_ot.sample;
                source_projection[0]=sample.effect_scale[0];
                source_projection[5]=sample.effect_scale[1];
                source_projection[12]=sample.effect_shift[0];
                source_projection[13]=sample.effect_shift[1];
                source_projection[10]=source_projection[15]=1.0f;
                view_projection=source_projection;
            }
        } else {
            float sx=1.0f,sy=1.0f;r.ui_scale(sx,sy);
            source_projection[0]=sx;source_projection[5]=sy;
            source_projection[10]=source_projection[15]=1.0f;
            view_projection=source_projection;
        }
    }
    if(screen && (r.shadow_collecting || lighting || fog || blend || additive))
        return r.invalid("Source screen material ownership invalid");
    if(screen)for(float value:screen->offset)if(!std::isfinite(value))
        return r.invalid("Source screen RGB offset invalid");
    if(source_heat) {
        // Only a fresh full caller's cleared scene may enable GEQUAL/write.
        // Excluded legacy H retains its existing disabled-depth adapter.
        if(!screen->full_screen || source_2d || source_3d || r.shadow_replaying ||
           r.shadow_depth_pass || r.shadow_constant_stream || r.source_active ||
           r.trusted_room_submission || scissor || depth_write!=source_heat_depth || alpha_depth_write ||
           !linear || alpha_range!=TextureAlphaRange::Byte255 ||
           texture_slot!=static_cast<int>(render_full_texture_slot) ||
           !vertices || !indices || !view_projection || !color ||
           vertex_count!=32u || index_count!=90u)
            return r.invalid("Source heat packet ownership/material invalid");
        if(source_heat_depth) {
            const auto &data=r.source_capture;
            if(!data || data->state!=SourceCaptureData::State::Cleared ||
               data->heat_complete || data->heat_strips>=15u || screen->source_heat_strip!=data->heat_strips ||
               data->owner!=r.projection_owner || data->device.Get()!=r.device.Get() ||
               !data->generation || data->generation!=r.source_generation ||
               !data->view_serial || !data->full_draw_serial ||
               data->full_draw_serial!=r.source_capture_serial || r.source_failed ||
               !data->sample || data->sample!=r.scene_projection || r.scene_finished ||
               data->sample->key.generation!=data->generation || data->sample->frame!=r.frame_number ||
               !r.projection_pass_available() || !r.projection_sample_current(*data->sample) ||
               source_ot_pending() || !data->srv ||
               r.slots[render_full_texture_slot].Get()!=data->srv.Get() ||
               r.rtv.Get()!=data->sample->scene_rtv || r.dsv.Get()!=data->sample->scene_dsv ||
               r.render_width!=data->sample->scene_width || r.render_height!=data->sample->scene_height)
                return r.invalid("Source heat depth cleared capture/sample/SRV required");
        } else if(r.source_capture)return r.invalid("Held source heat requires cleared depth material");
        for(unsigned i=0;i<16u;++i)
            if(view_projection[i]!=(i%5u==0u?1.0f:0.0f))
                return r.invalid("Source heat packet projection invalid");
        for(unsigned i=0;i<4u;++i)if(color[i]!=1.0f)
            return r.invalid("Source heat packet tint invalid");
        for(float value:screen->offset)if(value<0.0f || value>1.0f)
            return r.invalid("Source heat packet fog color invalid");
        for(unsigned i=0;i<32u;++i) {
            const auto &vertex=vertices[i];
            if(!std::isfinite(vertex.z) || vertex.z<0.0f || vertex.z>1.0f || vertex.fog!=128.0f)
                return r.invalid("Source heat packet depth/fog invalid");
            for(unsigned channel=0;channel<4u;++channel) {
                const float value=vertex.tint[channel];
                const float maximum=channel<3u?255.0f/128.0f:127.0f/255.0f;
                if(!std::isfinite(value) || value<0.0f || value>maximum)
                    return r.invalid("Source heat packet color invalid");
            }
        }
        for(unsigned cell=0;cell<15u;++cell) {
            const unsigned a=cell*2u;
            const uint16_t expected[]={static_cast<uint16_t>(a),static_cast<uint16_t>(a+1u),
                static_cast<uint16_t>(a+2u),static_cast<uint16_t>(a+2u),
                static_cast<uint16_t>(a+1u),static_cast<uint16_t>(a+3u)};
            for(unsigned i=0;i<6u;++i)if(indices[cell*6u+i]!=expected[i])
                return r.invalid("Source heat packet strip topology invalid");
        }
    }
    static constexpr float light_limit = 16384.0f;
    if(r.shadow_collecting && !empty_source_packet && !queue_source_effect) {
        if(!vertices || !indices || !view_projection || !color || !vertex_count || !index_count ||
           vertex_count>65535 || index_count>3u*65535u || index_count%3 ||
           texture_slot < -1 || texture_slot>=static_cast<int>(texture_slots) ||
           (texture_slot>=0 && !r.slots[texture_slot]) ||
           r.shadow_draw_count>=32768u || r.shadow_gpu_vertices.size()+vertex_count>8u*1024u*1024u ||
           r.shadow_gpu_vertices.size()+vertex_count>UINT_MAX/sizeof(RoomVertex) ||
           r.shadow_gpu_indices.size()+index_count>UINT_MAX/sizeof(uint16_t))
            return r.invalid("renderer.character-shadow.queue: invalid submission or frame budget exceeded");
        unsigned group_index=UINT_MAX;
        for(unsigned group=0;group<r.shadow_group_count;++group)
            if(r.shadow_groups[group].id==r.shadow_group_id) {group_index=group;break;}
        // 与原包围盒遍历使用同一条件，包含透明投影体和归排序表绘制颜色的包。
        // 先在本批副本累积，顶点或索引拒绝不影响之前已接收的范围。
        const bool collect_bounds=group_index<r.shadow_group_count && r.shadow_role==ShadowRole::Caster &&
            depth_write && !additive;
        auto next_bounds=collect_bounds?r.caster_bounds[group_index]:Impl::CasterBounds{};
        // Only cache checks for our own color replay. Preserve the caster path's fog requirement.
        bool color_bounded=lighting && !r.trusted_room_submission && (fog || !collect_bounds) &&
            !(r.source_packet_pending && r.source_packet_pending->deferred);
        for(unsigned i=0;i<vertex_count;++i) {
            const auto &v=vertices[i];
            if(!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z) ||
               !std::isfinite(v.u) || !std::isfinite(v.v) || !std::isfinite(v.tint[3]))
                return r.invalid("renderer.character-shadow.vertex: non-finite pose/coverage");
            if(collect_bounds) {
                // 严格比较保留第一个等值坐标，包含符号不同的零。
                if(v.x<next_bounds.low[0])next_bounds.low[0]=v.x;
                if(v.y<next_bounds.low[1])next_bounds.low[1]=v.y;
                if(v.z<next_bounds.low[2])next_bounds.low[2]=v.z;
                if(v.x>next_bounds.high[0])next_bounds.high[0]=v.x;
                if(v.y>next_bounds.high[1])next_bounds.high[1]=v.y;
                if(v.z>next_bounds.high[2])next_bounds.high[2]=v.z;
            } else if(color_bounded) {
                // Batches excluded from caster bounds must check their own positions.
                color_bounded=v.x>=-light_limit && v.x<=light_limit &&
                    v.y>=-light_limit && v.y<=light_limit && v.z>=-light_limit && v.z<=light_limit;
            }
            if(color_bounded)
                color_bounded=(!fog || (v.fog>=0.0f && v.fog<=255.0f)) &&
                    v.nx>=-light_limit && v.nx<=light_limit && v.ny>=-light_limit &&
                    v.ny<=light_limit && v.nz>=-light_limit && v.nz<=light_limit;
        }
        for(unsigned i=0;i<index_count;++i)if(indices[i]>=vertex_count)
            return r.invalid("renderer.character-shadow.index: outside pose");
        // 分配失败时保留已接受的前缀和未发布的尾部，禁止继续入队或回放。
        // 两段几何都写入后才引用新偏移，排序表和时域序号也成功才计入本帧。
        r.shadow_queue_failed=true;
        auto &frame_vertices=r.shadow_gpu_vertices;
        auto &frame_indices=r.shadow_gpu_indices;
        const auto vertex_start=frame_vertices.size();
        const auto index_start=frame_indices.size();
        try {
            if(r.shadow_draw_count==r.shadow_draws.size())r.shadow_draws.emplace_back();
            frame_vertices.insert(frame_vertices.end(),vertices,vertices+vertex_count);
            frame_indices.insert(frame_indices.end(),indices,indices+index_count);
        } catch(const std::bad_alloc &) {
            return r.invalid("renderer.character-shadow.queue: geometry allocation refused; prefix retained");
        }
        auto &draw=r.shadow_draws[r.shadow_draw_count];
        draw.texture.Reset();draw.trusted=r.trusted_room_submission;
        draw.vertex_offset=static_cast<UINT>(vertex_start*sizeof(RoomVertex));
        draw.index_offset=static_cast<UINT>(index_start*sizeof(uint16_t));
        draw.vertex_count=vertex_count;draw.index_count=index_count;
        std::copy_n(view_projection,16,draw.projection.begin());std::copy_n(color,4,draw.color.begin());
        draw.has_fog=fog!=nullptr;if(fog)draw.fog=*fog;
        // Shadow replay outlives the mirror scope. Carry its exclusion into
        // both the paged constants and the immediate colour path.
        if(fog && r.source_ot.active && (r.source_ot.scope==SourceDrawScope::ModelMirror ||
           r.source_ot.scope==SourceDrawScope::MirrorFinal)) {
            draw.fog.material_override=true;
            draw.fog.shoulder_fade=0.0f;
        }
        draw.has_lighting=lighting!=nullptr;if(lighting)draw.lighting=*lighting;
        draw.has_scissor=scissor!=nullptr;if(scissor)draw.scissor=*scissor;
        draw.texture_slot=texture_slot;
        draw.texture_address_mode=RECVX_TEXTURE_ADDRESS_CLAMP;
        if(texture_slot>=0) {
            draw.texture=r.slots[texture_slot];
            draw.texture_address_mode=r.texture_address_mode[texture_slot];
        }
        draw.blend=blend;draw.linear=linear;draw.depth_write=depth_write;draw.alpha_range=alpha_range;
        draw.additive=additive;draw.alpha_depth_write=alpha_depth_write;draw.role=r.shadow_role;
        draw.shadow_group=group_index;
        draw.color_bounds=Impl::ColorBounds::Unchecked;
        if(collect_bounds) {
            // The group's running bounds include every position in this packet.
            if(color_bounded &&
               next_bounds.low[0]>=-light_limit && next_bounds.high[0]<=light_limit &&
               next_bounds.low[1]>=-light_limit && next_bounds.high[1]<=light_limit &&
               next_bounds.low[2]>=-light_limit && next_bounds.high[2]<=light_limit)
                draw.color_bounds=Impl::ColorBounds::CasterGroup;
            next_bounds.vertices+=vertex_count;
            r.caster_bounds[group_index]=next_bounds;
        } else if(color_bounded)draw.color_bounds=Impl::ColorBounds::Batch;
        draw.motion_id=r.motion_id;
        draw.source_ot_color_owned=false;draw.fixed_motion=false;draw.motion_ordinal=0;
        if(r.source_packet_pending) {
            if(r.source_packet_pending->deferred) {
                float effective_projection[16];
                world_projection(view_projection,effective_projection);
                if(!r.hold_source_draw(vertices,vertex_count,indices,index_count,effective_projection,color,
                    texture_slot,blend,linear,fog,lighting,depth_write,alpha_range,additive,
                    scissor,source_2d,source_3d,source_blend))return false;
                draw.source_ot_color_owned=true;
            }
        }
        // 排序表接管的颜色已在原位置登记序号，其余时域批次按到达顺序登记一次。
        if(r.source_ot.active && !draw.source_ot_color_owned && r.options.temporal!=TemporalAA::Off) {
            try {
                auto &ordinal=r.motion_ordinals[r.motion_id];
                if(ordinal==UINT_MAX)
                    return r.invalid("renderer.source-ot.accept: motion ordinal exhausted");
                draw.motion_ordinal=ordinal++;
                draw.fixed_motion=true;
            } catch(const std::bad_alloc &) {
                return r.invalid("renderer.character-shadow.queue: motion allocation refused; prefix retained");
            }
        }
        ++r.shadow_draw_count;
        r.shadow_queue_failed=false;
        return true;
    }
    float display_projection[16];
    if(view_projection && !source_2d && !r.shadow_depth_pass && !r.source_ot.replaying && !(screen && screen->full_screen)) {
        // 分页颜色记录前 16 个数就是本次 world_projection 的结果，校验也读这一份。
        // 缺记录时仍按原顺序检查几何、材质，最终由绑定处拒绝。
        const unsigned variant=blend && depth_write && alpha_depth_write?2u:1u;
        if(r.shadow_constant_stream && r.shadow_replaying &&
           r.shadow_constant_records[variant]<r.shadow_constant_data.size()) {
            view_projection=r.shadow_constant_data[r.shadow_constant_records[variant]].data();
        } else {
            world_projection(view_projection,display_projection);
            view_projection=display_projection;
        }
    }
    if (!r.device || !r.rtv || !r.dsv || !view_projection || !color ||
        (!empty_source_packet && (!vertices || !indices || !vertex_count || !index_count)) ||
        (index_count % 3) != 0 || vertex_count > 65535 || index_count > 3u * 65535u)
        return r.invalid("Invalid room geometry/renderer state");
    const auto *packet = r.replay_draw;
    if (texture_slot < -1 || texture_slot >= static_cast<int>(texture_slots) ||
        (packet && packet->texture_slot != texture_slot))
        return r.invalid("Room texture slot is unregistered");
    ID3D11ShaderResourceView *texture = nullptr;
    if (texture_slot >= 0) {
        texture = packet ? packet->texture.Get() : r.slots[texture_slot].Get();
        if (!texture) return r.invalid("Room texture slot is unregistered");
    }
    if (alpha_range != TextureAlphaRange::Byte128 && alpha_range != TextureAlphaRange::Byte255)
        return r.invalid("Invalid room texture alpha range");
    if (!r.trusted_room_submission) {
        for (unsigned i = 0; i < 16; ++i)
            if (!std::isfinite(view_projection[i]))
                return r.invalid("Room view-projection contains non-finite values");
        for (unsigned i = 0; i < 4; ++i)
            if (!std::isfinite(color[i]) || color[i] < 0 || color[i] > 1)
                return r.invalid("Invalid room color");
    }
    // 只复用同一封存批次的顶点范围。投影、材质、雾状态和各盏灯仍在此处检查。
    const bool reuse_vertices = r.shadow_replaying && !r.shadow_depth_pass && packet &&
        packet->color_bounds!=Impl::ColorBounds::Unchecked && packet->has_fog==(fog!=nullptr) &&
        lighting && !r.trusted_room_submission;
    if (reuse_vertices) {
        if(packet->color_bounds==Impl::ColorBounds::CasterGroup)r.shadow_reused_vertices+=vertex_count;
#ifndef RECVX_DISTRIBUTION
        else r.shadow_batch_reused_vertices+=vertex_count;
#endif
    }
    if (fog) {
        if (!std::isfinite(fog->near_z) || !std::isfinite(fog->far_z) ||
            (fog->enabled && !std::isfinite(static_cast<float>(fog->color))))
            return r.invalid("Invalid room fog state");
        if (!r.trusted_room_submission && !reuse_vertices)
            for (uint32_t i = 0; i < vertex_count; ++i)
                if (!std::isfinite(vertices[i].fog) || vertices[i].fog < 0 || vertices[i].fog > 255)
                    return r.invalid("Invalid room fog vertex");
    }
    // 只验证 CPU 侧的溢出条件。位置、法线和光照分量的绝对值若都不超过 2^14，
    // 距离平方小于 2^32，点积绝对值小于 2^31。正的 float 距离平方开方至少
    // 为 2^-75，衰减不放大，乘颜色后仍小于 2^121。越界走原逐点检查，不裁值。
    bool bounded_vertices = lighting && !r.trusted_room_submission;
    if (!r.trusted_room_submission && !reuse_vertices) for (uint32_t i = 0; i < vertex_count; ++i) {
        const RoomVertex &v = vertices[i];
        if (bounded_vertices &&
            v.x >= -light_limit && v.x <= light_limit && v.y >= -light_limit && v.y <= light_limit &&
            v.z >= -light_limit && v.z <= light_limit && v.nx >= -light_limit && v.nx <= light_limit &&
            v.ny >= -light_limit && v.ny <= light_limit && v.nz >= -light_limit && v.nz <= light_limit) {
            // 阴影收集已检查同一份封存顶点的 UV，独立排序表和即时绘制仍自行检查。
            if (r.shadow_replaying || (std::isfinite(v.u) && std::isfinite(v.v))) continue;
        }
        bounded_vertices = false;
        if (!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z) ||
            !std::isfinite(v.nx) || !std::isfinite(v.ny) || !std::isfinite(v.nz) ||
            !std::isfinite(v.u) || !std::isfinite(v.v))
            return r.invalid("Room vertex contains non-finite position/normal/UV");
    }
    // Only immediate, validated triangle lists can omit their identity index stream.
    // Packed replays keep both offsets. Temporal history still uses the original indices.
    bool direct_vertices=false;
    if (!r.trusted_room_submission && !r.shadow_replaying) {
        uint32_t first_unchecked=0;
        if(index_count==vertex_count && !r.source_ot.replaying && !r.source_packet_pending &&
           !r.shadow_depth_pass && !screen && !source_2d && !source_3d) {
            // Each matching index is already in range. Check the first mismatch and the entire tail.
            while(first_unchecked<index_count && indices[first_unchecked]==first_unchecked)++first_unchecked;
            direct_vertices=first_unchecked==index_count;
        }
        for (uint32_t i = first_unchecked; i < index_count; ++i)
            if (indices[i] >= vertex_count)
                return r.invalid("Room index outside vertex array");
    }
    if (lighting) {
        if (lighting->count > 4) return r.invalid("Room light count exceeds EasyMulti capacity");
        for (float component : lighting->ambient)
            if (!std::isfinite(component)) return r.invalid("Invalid room ambient");
        for (unsigned axis = 0; axis < 3; ++axis)
            if (!std::isfinite(lighting->direction[axis]) || !std::isfinite(lighting->directional_rgb[axis]))
                return r.invalid("Invalid room directional light");
        if (lighting->has_item_light) for (unsigned axis = 0; axis < 3; ++axis)
            if (!std::isfinite(lighting->item_direction[axis]) || !std::isfinite(lighting->item_rgb[axis]))
                return r.invalid("Invalid item highlight light");
        const auto bounded_vector = [](const float (&values)[3]) {
            for (float value : values)
                if (value < -light_limit || value > light_limit) return false;
            return true;
        };
        // 每个方向光或点光源单独计数。超范围只让对应光源回到原检查顺序。
        const bool bounded_direction = bounded_vertices && bounded_vector(lighting->ambient) &&
            bounded_vector(lighting->direction) && bounded_vector(lighting->directional_rgb);
        if (r.shadow_replaying && !r.trusted_room_submission)
            (bounded_direction ? r.shadow_bounded_checks : r.shadow_scalar_checks) += vertex_count;
        if (!r.trusted_room_submission && !bounded_direction) for (uint32_t vertex = 0; vertex < vertex_count; ++vertex) {
            const auto &v = vertices[vertex];
            const float dot = v.nx * lighting->direction[0] + v.ny * lighting->direction[1] +
                              v.nz * lighting->direction[2];
            if (!std::isfinite(dot)) return r.invalid("Room directional dot product overflow");
            for (unsigned axis = 0; axis < 3; ++axis)
                if (!std::isfinite(lighting->ambient[axis] +
                    (dot > 0 ? dot : 0.0f) * lighting->directional_rgb[axis]))
                    return r.invalid("Room directional accumulation overflow");
        }
        for (unsigned i = 0; i < lighting->count; ++i) {
            const auto &point = lighting->points[i];
            for (unsigned axis = 0; axis < 3; ++axis)
                if (!std::isfinite(point.position[axis]) || !std::isfinite(point.rgb[axis]))
                    return r.invalid("Invalid room point light");
            const float near2 = point.squared_ranges ? point.near_squared : point.near_range * point.near_range;
            const float far2 = point.squared_ranges ? point.far_squared : point.far_range * point.far_range;
            /* njCnkSetEasy/SimpleMultiLightRange stores independent squares.
             * Authored event lights may reverse or sign these radii; neither
             * ordering nor sign is a malformed-source condition. */
            if (!std::isfinite(near2) || !std::isfinite(far2) || near2 < 0 || far2 < 0)
                return r.invalid("Invalid room light range");
            const bool bounded_point = bounded_vertices && bounded_vector(point.position) && bounded_vector(point.rgb);
            if (r.shadow_replaying && !r.trusted_room_submission)
                (bounded_point ? r.shadow_bounded_checks : r.shadow_scalar_checks) += vertex_count;
            if (bounded_point) continue;
            if (!r.trusted_room_submission) for (uint32_t vertex = 0; vertex < vertex_count; ++vertex) {
                const auto &v = vertices[vertex];
                const float dx = point.position[0] - v.x, dy = point.position[1] - v.y,
                            dz = point.position[2] - v.z;
                const float distance2 = dx * dx + dy * dy + dz * dz;
                if (!std::isfinite(distance2))
                    return r.invalid("Room point-light distance overflow");
                /* VU RSQRT saturates Q to finite max at zero distance. With
                 * zero delta, the normal dot and light contribution are zero. */
                if (distance2 == 0) continue;
                if (distance2 <= far2) {
                    const float dot = v.nx * dx + v.ny * dy + v.nz * dz;
                    if (!std::isfinite(dot)) return r.invalid("Room point-light dot product overflow");
                    float weight = dot > 0 ? dot / std::sqrt(distance2) : 0.0f;
                    if (distance2 > near2) weight *= near2 / distance2;
                    if (!std::isfinite(weight)) return r.invalid("Room point-light weight overflow");
                    for (float component : point.rgb)
                        if (!std::isfinite(weight * component))
                            return r.invalid("Room point-light color overflow");
                }
            }
        }
    }
    D3D11_RECT scissor_rect = {};
    if(scissor) {
        if(!r.raster_scissor || !r.width || !r.height || !r.output_width || !r.output_height ||
           !r.render_width || !r.render_height)return r.invalid("Item scissor target required");
        // Same centered aspect mapping as world_projection; render resolution
        // may differ from output resolution under MSAA/temporal/upscaling.
        float sx=1,sy=1;r.view_scale(sx,sy);
        const auto edge=[](double value,double extent,bool upper) {
            return static_cast<LONG>((std::max)(0.0,(std::min)(extent,upper?std::ceil(value):std::floor(value))));
        };
        const auto x=[&](int32_t value) {return r.render_width*(0.5+(double(value)/r.width-0.5)*sx);};
        const auto y=[&](int32_t value) {return r.render_height*(0.5+(double(value)/r.height-0.5)*sy);};
        scissor_rect={edge(x(scissor->left),r.render_width,false),edge(y(scissor->top),r.render_height,false),
            edge(x(scissor->right),r.render_width,true),edge(y(scissor->bottom),r.render_height,true)};
        // GS inverted bounds represent an empty clip, not an unsupported draw.
        if(scissor->right<=scissor->left)scissor_rect.right=scissor_rect.left;
        if(scissor->bottom<=scissor->top)scissor_rect.bottom=scissor_rect.top;
    }
    if(r.source_packet_pending && r.source_packet_pending->deferred)
        return r.hold_source_draw(vertices,vertex_count,indices,index_count,
            view_projection,color,texture_slot,blend,linear,
            fog,lighting,depth_write,alpha_range,additive,scissor,source_2d,source_3d,source_blend);
    // Keep deferred empty tags in the OT above; an immediate empty tag has
    // already consumed its source command and all material/resource checks.
    if(empty_source_packet)return true;
    /* DISCARD gives each queued draw its own storage while retaining the
     * buffer allocation across batches. Grow only after successful creation. */
    const auto upload = [&](ComPtr<ID3D11Buffer> &buffer, UINT &capacity,
                            UINT bytes, UINT bind, const void *source) {
        if (bytes > capacity) {
            D3D11_BUFFER_DESC desc = {};
            desc.ByteWidth = bytes;
            desc.Usage = D3D11_USAGE_DYNAMIC;
            desc.BindFlags = bind;
            desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
            ComPtr<ID3D11Buffer> replacement;
            if (!r.check(r.device->CreateBuffer(&desc, nullptr, &replacement),
                         "Room dynamic buffer allocation")) return false;
            buffer = replacement;
            capacity = bytes;
        }
        D3D11_MAPPED_SUBRESOURCE mapping = {};
        if (!r.check(r.context->Map(buffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0,
                                   &mapping), "Room dynamic buffer map")) return false;
        memcpy(mapping.pData, source, bytes);
        r.context->Unmap(buffer.Get(), 0);
        return true;
    };
    const bool packed=r.shadow_replaying || (r.source_ot.replaying && r.source_ot.geometry_uploaded);
    auto &vertex_buffer=packed?r.room_vertices:r.strip_vertices;
    auto &index_buffer=packed?r.room_indices:r.strip_indices;
    if (!packed) {
        if (!upload(vertex_buffer, r.strip_vertex_capacity,
                vertex_count * static_cast<UINT>(sizeof(RoomVertex)),
                D3D11_BIND_VERTEX_BUFFER, vertices)) return false;
        if (!direct_vertices && !upload(index_buffer, r.strip_index_capacity,
                index_count * static_cast<UINT>(sizeof(uint16_t)),
                D3D11_BIND_INDEX_BUFFER, indices)) return false;
    }
    if(r.shadow_depth_pass) {
        // Depth-only submission never needs room lighting, temporal history,
        // room render targets or a receiver constant update.
        float constants[128]={};constants[16]=color[0];constants[17]=color[1];constants[18]=color[2];constants[19]=color[3];
        constants[20]=texture_slot>=0?1.0f:0.0f;
        constants[23]=alpha_range==TextureAlphaRange::Byte128?255.0f/128.0f:1.0f;
        if(!r.bind_room_constants(constants,0))return false;
        if(!r.shadow_constants_valid) {
            float sc[84]={}; const auto &group=r.shadow_groups[r.shadow_pass_group]; std::copy_n(group.matrix,16,sc);
            sc[48]=1.0f;sc[49]=1.0f/512.0f;sc[51]=1.0f;std::copy_n(group.region,4,sc+60);std::copy_n(group.direction,3,sc+72);
            if(!r.write_constants(r.shadow_constants.Get(),sc,sizeof(sc)))return false;
            r.shadow_constants_valid=true;
            r.context->VSSetConstantBuffers(1,1,r.shadow_constants.GetAddressOf());
            r.context->PSSetConstantBuffers(1,1,r.shadow_constants.GetAddressOf());
            D3D11_VIEWPORT vp={0,0,512,512,0,1};r.context->RSSetViewports(1,&vp);
            r.context->RSSetState(r.shadow_raster.Get());
            r.context->OMSetBlendState(r.opaque.Get(),nullptr,0xffffffff);
            r.context->OMSetDepthStencilState(r.shadow_depth.Get(),0);
            r.context->IASetInputLayout(r.shadow_layout.Get());
            r.context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            r.context->VSSetShader(r.shadow_vs.Get(),nullptr,0);r.context->PSSetShader(r.shadow_ps.Get(),nullptr,0);
        }
        UINT stride=sizeof(RoomVertex),offset=r.shadow_replaying?r.shadow_vertex_offset:(r.source_ot.replaying?r.source_ot.vertex_offset:0);
        r.context->IASetVertexBuffers(0,1,r.room_vertices.GetAddressOf(),&stride,&offset);
        r.context->IASetIndexBuffer(r.room_indices.Get(),DXGI_FORMAT_R16_UINT,r.shadow_replaying?r.shadow_index_offset:(r.source_ot.replaying?r.source_ot.index_offset:0));
        r.context->PSSetShaderResources(0,1,&texture);
        /* PS2 deferred/shadow OT tags force clamp regardless of source
         * surface ClampFlag. Keep this pass on the fixed clamp samplers. */
        ID3D11SamplerState *sampler=linear?r.linear.Get():r.point.Get();
        r.context->PSSetSamplers(0,1,&sampler);
        r.context->DrawIndexed(index_count,0,0);
        return r.check(r.device->GetDeviceRemovedReason(),"Shadow draw/device state","renderer.shadow.draw");
    }
    const bool temporal=!source_2d && r.options.temporal!=TemporalAA::Off && !r.scene_finished && !r.source_active && !screen;
    bool motion_valid=false;
    const auto key=std::make_pair(r.motion_id,temporal?
        (r.fixed_motion?r.fixed_motion_ordinal:r.motion_ordinals[r.motion_id]++):0u);
    float constants[128] = {};
    if (temporal) {
        const auto found = r.motion_frames.find(key);
        motion_valid = found != r.motion_frames.end() && found->second.frame + 1 == r.frame_number &&
            found->second.positions.size() == vertex_count && found->second.texture == texture_slot &&
            found->second.indices.size() == index_count &&
            std::equal(found->second.indices.begin(), found->second.indices.end(), indices);
        // 历史有效时先上传旧位置，再原地写入本帧。首次或拓扑变化时用本帧作回退，
        // 上传失败不改变历史，重复绘制也不会提前覆盖上一帧。
        const auto copy_positions = [&](std::array<float, 3> *out) {
            for (unsigned i = 0; i < vertex_count; ++i)
                std::memcpy(out[i].data(), &vertices[i].x, 3 * sizeof(float));
        };
        std::vector<std::array<float, 3>> current;
        if (!motion_valid) {
            current.resize(vertex_count);
            copy_positions(current.data());
        }
        const auto *previous = motion_valid ? found->second.positions.data() : current.data();
        if (!upload(r.motion_vertices, r.motion_capacity, vertex_count * unsigned(sizeof(*previous)),
                    D3D11_BIND_VERTEX_BUFFER, previous)) return false;
        std::memcpy(constants + 80, motion_valid ? found->second.matrix.data() : view_projection, 16 * sizeof(float));
        r.current_scene_jitter(constants + 96);
        constants[98] = motion_valid && depth_write && !blend ? 1.0f : 0.0f;
        if (!motion_valid && depth_write && !blend) r.history_reset = true;
        auto &frame = motion_valid ? found->second : r.motion_frames[key];
        if (motion_valid) {
            copy_positions(frame.positions.data());
        } else {
            frame.indices.assign(indices, indices + index_count);
            frame.positions = std::move(current);
        }
        std::memcpy(frame.matrix.data(), view_projection, 16 * sizeof(float));
        frame.frame = r.frame_number;
        frame.texture = texture_slot;
        r.scene_drawn = true;
    } else {
        std::memcpy(constants + 80, view_projection, 16 * sizeof(float));
        if (!r.scene_finished && !r.shadow_depth_pass && !r.source_active) r.scene_drawn = true;
    }
    if(!r.shadow_constant_stream)
        Impl::room_material_constants(r.world_visibility,constants,view_projection,color,texture_slot,alpha_range,fog,lighting);
    const auto packet_scope=r.source_ot.replaying?r.source_ot.replay_scope:r.source_ot.scope;
    if(source_2d || screen || r.source_active || (r.source_ot.active &&
       (packet_scope==SourceDrawScope::ModelMirror || packet_scope==SourceDrawScope::MirrorFinal)))
        constants[67]=constants[75]=constants[103]=constants[107]=0;
    else if(source_3d || additive)constants[67]=constants[107]=0;
    if(screen) {constants[21]=source_heat?(source_heat_depth?-3.0f:-2.0f):-1.0f;std::copy_n(screen->offset,3,constants+24);}
    const bool receives_shadow=!source_2d && !screen && !r.source_active && r.shadow_receiving && r.shadow_role==ShadowRole::Occluder &&
        depth_write && !blend && !additive;
    if(receives_shadow && (!packed || !r.replay_bindings.shadow_bound)) {
        if(!r.shadow_constants_valid) {
            float sc[84]={};
            for(unsigned i=0;i<Impl::shadow_capacity;++i) {
                const auto &g=r.shadow_groups[i];
                std::copy_n(g.matrix,16,sc+i*16);
                sc[48+i*4]=(r.shadow_receiving && r.shadow_role==ShadowRole::Occluder && depth_write && !blend && !additive && g.valid) ? 1.0f : 0.0f;
                sc[49+i*4]=1.0f/512.0f;
                sc[60+i*4]=g.region[0]; sc[61+i*4]=g.region[1]; sc[62+i*4]=g.region[2]; sc[63+i*4]=g.region[3];
                sc[72+i*4]=g.direction[0]; sc[73+i*4]=g.direction[1]; sc[74+i*4]=g.direction[2]; sc[75+i*4]=g.weight;
            }
            if(!r.write_constants(r.shadow_constants.Get(),sc,sizeof(sc)))return false;
            r.shadow_constants_valid=true;
        }
        r.context->VSSetConstantBuffers(1,1,r.shadow_constants.GetAddressOf());
        r.context->PSSetConstantBuffers(1,1,r.shadow_constants.GetAddressOf());
        ID3D11ShaderResourceView *sv[3]={r.shadow_receiving?r.shadow_srv[0].Get():nullptr,
            r.shadow_receiving?r.shadow_srv[1].Get():nullptr,r.shadow_receiving?r.shadow_srv[2].Get():nullptr};
        r.context->PSSetShaderResources(1,3,sv); ID3D11SamplerState *samplers[3]={r.shadow_sampler.Get(),r.shadow_sampler.Get(),r.shadow_sampler.Get()};
        r.context->PSSetSamplers(1,3,samplers);
        if(packed)r.replay_bindings.shadow_bound=true;
    }
    // 排序桶可能交错主场景与镜面包，按每个包入队时的视图选择体积。
    const bool final_mirror=r.source_ot.active && packet_scope==SourceDrawScope::MirrorFinal;
    const auto &volumes=final_mirror?r.mirror_modifier_volumes:r.modifier_volumes;
    float modifier[4]={0.0f,static_cast<float>(RECVX_MODIFIER_MAX_PLANES),0.0f,0.0f};
    if(!source_2d && !screen && !r.source_active && !r.shadow_collecting &&
       !r.shadow_depth_pass && r.shadow_role==ShadowRole::Occluder && depth_write && !blend && !additive)
        modifier[0]=static_cast<float>(volumes.size());
    // 同一段回放内两份体积数据已固定。切换主视图、镜面或禁用时重新绑定，
    // 即使两个视图的体积数相同也不能共用。即时绘制仍逐次检查。
    const auto modifier_state = modifier[0] == 0.0f ? Impl::ModifierBinding::Disabled :
        final_mirror ? Impl::ModifierBinding::Mirror : Impl::ModifierBinding::Main;
    if (!packed || r.replay_bindings.modifier != modifier_state) {
        if (!r.bind_modifier_constants(modifier, volumes)) return false;
        if (packed) r.replay_bindings.modifier = modifier_state;
    } else if (r.shadow_replaying) {
        ++r.modifier_frame_reuses;
    }
    D3D11_VIEWPORT viewport = {0, 0, static_cast<float>(r.render_width), static_cast<float>(r.render_height), 0, 1};
    UINT stride = sizeof(RoomVertex), offset = r.shadow_replaying?r.shadow_vertex_offset:(r.source_ot.replaying?r.source_ot.vertex_offset:0);
    auto &bindings=r.replay_bindings;
    const bool first_color=!packed || !bindings.valid;
    const bool target_changed=first_color || bindings.temporal!=temporal;
    if(first_color) {
        r.context->RSSetViewports(1, &viewport);
        r.context->IASetInputLayout(r.room_layout.Get());
        r.context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    }
    if(target_changed) {
        ID3D11RenderTargetView *targets[]={r.rtv.Get(),r.motion_rtv.Get()};
        r.context->OMSetRenderTargets(temporal?2:1,targets,r.dsv.Get());
    }
    if(first_color || scissor)r.context->RSSetState(scissor?r.raster_scissor.Get():r.raster.Get());
    if(scissor)r.context->RSSetScissorRects(1,&scissor_rect);
    // Room preview uses the same PS2-style reversed depth convention as the
    // existing title path. The host matrix supplies depth in [0,1] and the
    // target was cleared to zero by clear().
    /* PS2 transparent/OT surfaces are composited in submission order.  They
     * must test the room depth but cannot publish a nearer depth that hides a
     * later source-owned actor (Claire, enemies or linked objects).  The old
     * host path wrote depth for every batch, so alpha-blended wall/light
     * polygons could cover the character with a dark translucent surface. */
    const bool effective_depth_write = depth_write && !blend;
    const bool split_alpha=blend && depth_write && alpha_depth_write;
    const auto set_depth=[&](ID3D11DepthStencilState *value) {
        if(!packed || bindings.depth!=value)r.context->OMSetDepthStencilState(value,0);
        if(packed)bindings.depth=value;
    };
    if(!split_alpha && !item_alpha)
        set_depth(screen && screen->full_screen && !source_heat_depth ? r.depth.Get() :
            effective_depth_write ? r.depth_write.Get() : r.depth_read.Get());
    auto *blend_state=blend ? (source_blend==SourceBlend::DestinationAttenuate ?
        r.destination_attenuate.Get() : (additive ? r.additive.Get() : r.alpha.Get())) : r.opaque.Get();
    if(first_color || bindings.blend!=blend_state)
        r.context->OMSetBlendState(blend_state,nullptr,0xffffffff);
    if(packed)bindings.blend=blend_state;
    // Packed geometry already has one VB/IB pair per replay. Use DrawIndexed
    // offsets so non-temporal draws can share both bindings. Temporal motion
    // retains its separate zero-based stream and per-draw VB byte offset.
    const UINT index_offset=r.shadow_replaying?r.shadow_index_offset:
        (r.source_ot.replaying?r.source_ot.index_offset:0u);
    const UINT first_index=static_cast<UINT>(index_offset/sizeof(uint16_t));
    const INT base_vertex=temporal?0:static_cast<INT>(offset/sizeof(RoomVertex));
    if(target_changed || temporal) {
        ID3D11Buffer *streams[]={vertex_buffer.Get(),temporal?r.motion_vertices.Get():vertex_buffer.Get()};
        const UINT strides[]={stride,temporal?unsigned(sizeof(std::array<float,3>)):stride};
        const UINT offsets[]={temporal?offset:0u,0u};
        r.context->IASetVertexBuffers(0,2,streams,strides,offsets);
    }
    if(first_color && !direct_vertices)r.context->IASetIndexBuffer(index_buffer.Get(),DXGI_FORMAT_R16_UINT,0);
    // Resolve from the captured original view, never from a newer occupant of the slot.
    const bool changed_texture=target_changed || bindings.texture!=texture;
    const bool allow_hd=texture && !source_heat && alpha_range==TextureAlphaRange::Byte128;
    auto *color_view=allow_hd?r.hd.color(texture):texture;
    const bool uses_hd=color_view!=texture;
    if(target_changed || bindings.receives_shadow!=receives_shadow || bindings.uses_hd!=uses_hd) {
        r.context->VSSetShader(receives_shadow?r.room_vs.Get():r.room_plain_vs.Get(),nullptr,0);
        auto *pixel_shader=receives_shadow?(temporal?r.room_ps.Get():r.room_color_ps.Get()):
            (temporal?r.room_plain_ps.Get():r.room_plain_color_ps.Get());
        if(uses_hd)pixel_shader=r.hd_room_ps[unsigned(receives_shadow)][unsigned(temporal)].Get();
        r.context->PSSetShader(pixel_shader,nullptr,0);
        if(packed) {
            bindings.valid=true;bindings.temporal=temporal;bindings.receives_shadow=receives_shadow;
        }
    }
    // Split alpha draws bind variants2/3 immediately before each draw,
    // binding variant1 here has no consumer and needlessly maps legacy b0.
    if (item_alpha) {
        const bool write_item_depth = item_alpha_pass == ItemAlphaPass::Depth;
        constants[99] = write_item_depth ? 1.0f : -1.0f;
        if (!r.bind_room_constants(constants,write_item_depth ? 2u : 3u)) return false;
        set_depth(write_item_depth ? r.depth_write.Get() : r.depth_read.Get());
    } else if (!split_alpha && !r.bind_room_constants(constants)) return false;
    const bool source_filter=source_2d || source_3d || source_heat;
    const bool filtered=source_filter?linear:(r.options.texture_filter==TextureFilter::Linear ||
        (r.options.texture_filter==TextureFilter::Authored && linear));
    const bool repeat = source_heat || (texture_slot >= 0 &&
        (packet ? packet->texture_address_mode : r.texture_address_mode[texture_slot]) == RECVX_TEXTURE_ADDRESS_REPEAT);
    // The source effect filter is point/linear; world anisotropy and
    // world filter overrides do not change this authored service.
    ID3D11SamplerState *sampler = filtered ?
        (source_filter ? (repeat ? r.linear_repeat.Get() : r.linear.Get()) :
            (repeat ? r.world_sampler_repeat.Get() : r.world_sampler.Get())) :
        (repeat ? r.point_repeat.Get() : r.point.Get());
    if(changed_texture)r.context->PSSetShaderResources(0,1,&texture);
    if(uses_hd && (changed_texture || !bindings.uses_hd))r.context->PSSetShaderResources(6,1,&color_view);
    if(packed)bindings.uses_hd=uses_hd;
    if(first_color || bindings.sampler!=sampler)r.context->PSSetSamplers(0,1,&sampler);
    if(packed) {bindings.texture=texture;bindings.sampler=sampler;}
    const auto draw_triangles=[&]() {
        if(direct_vertices)r.context->Draw(vertex_count,0);
        else r.context->DrawIndexed(index_count,first_index,base_vertex);
    };
    if (split_alpha) {
        /* Ps2ZbuffOff uses GEQUAL128 with alpha-fail FB_ONLY, rather
         * than disabling all Z writes. Character hair can contain both
         * opaque texels that occlude eyes/teeth and translucent edges.
         * Split the same draw by final alpha without changing its material.
         * Ordinary room/effect callers retain their existing depth policy. */
        constants[99]=1;
        if(!r.bind_room_constants(constants,2))return false;
        set_depth(r.depth_write.Get());
        draw_triangles();
        constants[99]=-1;
        if(!r.bind_room_constants(constants,3))return false;
        set_depth(r.depth_read.Get());
        draw_triangles();
    } else draw_triangles();
    if(scissor)r.context->RSSetState(r.raster.Get());
    const bool device_ok=r.check(r.device->GetDeviceRemovedReason(), "Room draw/device state");
#ifndef RECVX_DISTRIBUTION
    if(device_ok && direct_vertices)++r.room_uploads.linear_batches;
#endif
    if(device_ok && heat_submission.capture)++heat_submission.capture->heat_strips;
    heat_submission.submitted=device_ok;return device_ok;
}

bool QuadRenderer::begin_source_ot(const SceneProjectionSample &sample,uint64_t generation,
    uint64_t view_serial,uint64_t draw_serial,SourceDrawScope scope)
{
    auto &r=*impl;auto &ot=r.source_ot;auto &scene=r.source_scene;
    if((scope!=SourceDrawScope::OrdinaryMain && scope!=SourceDrawScope::FullMain) ||
       ot.active || ot.failed || !ot.draws.empty() || scene.failed ||
       !generation || !view_serial || !draw_serial ||
       !sample.data_ || sample.data_!=r.scene_projection || sample.data_->frame!=r.frame_number ||
       sample.data_->key.generation!=generation || generation!=r.generation || r.scene_finished ||
       r.source_scene_last_frame==r.frame_number ||
       !r.projection_pass_available() || !r.projection_sample_current(*sample.data_) ||
       r.rtv.Get()!=r.scene_rtv.Get() || r.dsv.Get()!=r.scene_dsv.Get())
        return r.invalid("renderer.source-ot.begin: fresh committed main scene required");
    // Reserve before publishing a reached invocation. Allocation failure does
    // not consume its identity or replace any retained prior scene prefix.
    try { scene.invocations.reserve(4096u); }
    catch(const std::bad_alloc &) { return r.invalid("renderer.source-ot.begin: invocation storage refused"); }
    scene.invocations.clear();scene.sample=sample.data_;
    scene.generation=generation;scene.view_serial=view_serial;scene.frame=r.frame_number;
    scene.main_scope=scope;scene.main_serial=draw_serial;scene.mirror_serial=0;scene.next_model=1;
    scene.current=0;scene.main_flushed=scene.final_started=scene.final_flushed=scene.failed=false;
    scene.invocations.push_back({{scope,draw_serial,0},false});
    r.source_scene_last_frame=r.frame_number;
    ot.active=true;ot.failed=false;ot.generation=generation;ot.view_serial=view_serial;
    ot.draw_serial=draw_serial;ot.scope=scope;ot.frame=r.frame_number;ot.source_bytes=0;
    ot.sample=sample.data_;ot.target=r.rtv;ot.depth=r.dsv;
    ot.width=r.render_width;ot.height=r.render_height;
    ot.heads.fill(-1);ot.tails.fill(-1);return true;
}

bool QuadRenderer::begin_source_model_mirror(const SceneProjectionSample &sample,
    uint64_t generation,uint64_t view_serial,uint64_t main_draw_serial,
    SourceDrawScope main_scope,uint64_t mirror_serial,uint32_t model_ordinal)
{
    auto &r=*impl;auto &ot=r.source_ot;auto &scene=r.source_scene;
    if(!source_ot_matches(sample,generation,view_serial,main_draw_serial,main_scope) ||
       scene.current!=0u || scene.invocations[0].closed || scene.main_flushed || scene.final_started ||
       scene.main_scope!=main_scope || scene.main_serial!=main_draw_serial ||
       !mirror_serial || mirror_serial<=r.source_mirror_serial || !model_ordinal ||
       model_ordinal!=scene.next_model || scene.invocations.size()>=4095u ||
       r.source_packet_pending || ot.replaying) {
        if(ot.active)ot.failed=true;
        return r.invalid("renderer.source-ot.model-mirror: ordered main invocation required");
    }
    // Capacity was reserved before main. No allocation or external work is
    // performed between registration and selecting this exact invocation.
    scene.invocations.push_back({{SourceDrawScope::ModelMirror,mirror_serial,model_ordinal},false});
    scene.current=scene.invocations.size()-1u;scene.mirror_serial=mirror_serial;
    r.source_mirror_serial=mirror_serial;++scene.next_model;
    ot.scope=SourceDrawScope::ModelMirror;ot.draw_serial=mirror_serial;return true;
}

bool QuadRenderer::end_source_model_mirror(uint64_t mirror_serial,uint32_t model_ordinal)
{
    auto &r=*impl;auto &ot=r.source_ot;auto &scene=r.source_scene;
    if(!r.source_ot_current() || scene.current==0u || r.source_packet_pending || ot.replaying ||
       r.shadow_replaying || r.shadow_depth_pass || r.shadow_constant_stream ||
       scene.invocations[scene.current].closed || ot.scope!=SourceDrawScope::ModelMirror ||
       ot.draw_serial!=mirror_serial || scene.invocations[scene.current].identity.model_ordinal!=model_ordinal) {
        if(ot.active)ot.failed=true;
        return r.invalid("renderer.source-ot.model-mirror.end: reached invocation required");
    }
    scene.invocations[scene.current].closed=true;scene.current=0;
    ot.scope=scene.main_scope;ot.draw_serial=scene.main_serial;return true;
}

bool QuadRenderer::begin_source_final_mirror(const SceneProjectionSample &sample,
    uint64_t generation,uint64_t view_serial,uint64_t main_draw_serial,
    SourceDrawScope main_scope,uint64_t mirror_serial)
{
    auto &r=*impl;auto &ot=r.source_ot;auto &scene=r.source_scene;
    const bool ordinary=main_scope==SourceDrawScope::OrdinaryMain;
    const bool full=main_scope==SourceDrawScope::FullMain;
    const bool same=sample.data_ && scene.sample==sample.data_ && scene.sample==r.scene_projection &&
        scene.generation==generation && scene.view_serial==view_serial && scene.main_serial==main_draw_serial &&
        scene.main_scope==main_scope && scene.frame==r.frame_number && generation==r.generation &&
        !scene.failed && !scene.final_started && !scene.final_flushed && scene.current==0u &&
        scene.invocations.size()<4096u && mirror_serial && mirror_serial>r.source_mirror_serial;
    const auto &capture=r.source_capture;
    const bool full_ready=full && scene.main_flushed && !ot.active && !ot.failed && ot.draws.empty() &&
        scene.invocations.size() && scene.invocations[0].closed && capture &&
        capture->state==SourceCaptureData::State::Cleared && capture->heat_complete && capture->heat_strips==15u &&
        capture->sample==sample.data_ && capture->generation==generation && capture->view_serial==view_serial &&
        capture->full_draw_serial==main_draw_serial && !r.source_failed;
    if(!same || (!ordinary && !full) ||
       (ordinary && (!source_ot_matches(sample,generation,view_serial,main_draw_serial,main_scope) ||
        scene.main_flushed || scene.invocations[0].closed)) || (full && !full_ready) ||
       r.source_packet_pending || ot.replaying || r.shadow_collecting || r.shadow_replaying ||
       r.shadow_depth_pass || r.shadow_constant_stream || r.trusted_room_submission || r.host_overlay_pass ||
       r.scene_finished || !r.projection_pass_available() || !r.projection_sample_current(*sample.data_) ||
       r.rtv.Get()!=sample.data_->scene_rtv || r.dsv.Get()!=sample.data_->scene_dsv ||
       r.render_width!=sample.data_->scene_width || r.render_height!=sample.data_->scene_height) {
        if(scene.sample)scene.failed=true;
        if(ot.active)ot.failed=true;
        return r.invalid("renderer.source-ot.final-mirror: same scene and completed predecessor required");
    }
    scene.invocations[0].closed=true;
    scene.invocations.push_back({{SourceDrawScope::MirrorFinal,mirror_serial,0},false});
    scene.current=scene.invocations.size()-1u;scene.mirror_serial=mirror_serial;
    r.source_mirror_serial=mirror_serial;scene.final_started=true;
    if(full) {
        ot.active=true;ot.failed=false;ot.generation=generation;ot.view_serial=view_serial;ot.frame=r.frame_number;
        ot.source_bytes=0;ot.sample=sample.data_;ot.target=r.rtv;ot.depth=r.dsv;
        ot.width=r.render_width;ot.height=r.render_height;ot.heads.fill(-1);ot.tails.fill(-1);
    }
    ot.scope=SourceDrawScope::MirrorFinal;ot.draw_serial=mirror_serial;return true;
}

bool QuadRenderer::source_invocation(SourceInvocation &invocation) const
{
    const auto &r=*impl;const auto &scene=r.source_scene;
    if(!r.source_ot_current() || r.source_ot.replaying || scene.invocations[scene.current].closed)return false;
    invocation=scene.invocations[scene.current].identity;return true;
}

bool QuadRenderer::draw_source_packet(const SourcePacket &packet,
    const RoomVertex *vertices,uint32_t vertex_count,const uint16_t *indices,uint32_t index_count,
    const float view_projection[16],const float color[4],int texture_slot,bool blend,bool linear,
    const RoomFog *fog,const RoomLighting *lighting,bool depth_write,TextureAlphaRange alpha_range,
    bool additive,bool alpha_depth_write,const RoomScissor *scissor,bool source_2d,bool source_3d,bool trusted,
    SourceBlend source_blend)
{
    auto &r=*impl;auto &ot=r.source_ot;
    if(r.source_packet_pending || ot.replaying || r.shadow_replaying || r.shadow_depth_pass ||
       !r.source_ot_current() || packet.bucket>=4096u || !packet.source_bytes ||
       packet.generation!=ot.generation || packet.view_serial!=ot.view_serial ||
       packet.draw_serial!=ot.draw_serial || packet.scope!=ot.scope ||
       r.source_scene.invocations[r.source_scene.current].closed ||
       packet.model_ordinal!=r.source_scene.invocations[r.source_scene.current].identity.model_ordinal ||
       (packet.deferred && (!blend || !depth_write)) || (trusted && (source_2d || source_3d)) ||
       (packet.custom_2d && (!source_2d || source_3d || !packet.deferred)) ||
       (packet.source_2d_domain!=Source2DDomain::OrdinaryUI &&
        packet.source_2d_domain!=Source2DDomain::FullScene) ||
       (source_2d && (packet.source_2d_domain==Source2DDomain::FullScene)!=
        (packet.scope==SourceDrawScope::FullMain || packet.scope==SourceDrawScope::MirrorFinal)) ||
       (source_2d && packet.scope==SourceDrawScope::ModelMirror) ||
       (!source_2d && packet.source_2d_domain!=Source2DDomain::OrdinaryUI)) {
        if(ot.active)ot.failed=true;
        return r.invalid("renderer.source-ot.packet: caller/material/identity refused");
    }
    const bool previous_trust=r.trusted_room_submission;
    r.source_packet_pending=&packet;r.trusted_room_submission=trusted;
    struct Restore {
        Impl &r;bool trusted;
        ~Restore(){r.source_packet_pending=nullptr;r.trusted_room_submission=trusted;}
    } restore{r,previous_trust};
    try {
        const bool accepted=draw_room(vertices,vertex_count,indices,index_count,view_projection,color,
            texture_slot,blend,linear,fog,lighting,depth_write,alpha_range,additive,alpha_depth_write,
            scissor,nullptr,source_2d,source_3d,source_blend);
        if(!accepted)ot.failed=true;
        return accepted;
    } catch(const std::bad_alloc &) {
        ot.failed=true;return r.invalid("renderer.source-ot.packet: allocation refused; prefix retained");
    }
}

bool QuadRenderer::flush_source_ot()
{
    auto &r=*impl;auto &ot=r.source_ot;
    if(!r.source_ot_current() || ot.scope==SourceDrawScope::ModelMirror ||
       r.source_packet_pending || ot.replaying ||
       r.shadow_collecting || r.shadow_replaying || r.shadow_depth_pass ||
       r.shadow_constant_stream || r.trusted_room_submission || r.host_overlay_pass) {
        if(ot.active)ot.failed=true;
        return r.invalid("renderer.source-ot.flush: same target and complete producer pass required");
    }
    const auto saved_motion=r.motion_id;const auto saved_role=r.shadow_role;
    const bool saved_fixed=r.fixed_motion;const unsigned saved_ordinal=r.fixed_motion_ordinal;
    struct Restore {
        Impl &r;uint64_t motion;ShadowRole role;bool fixed;unsigned ordinal;
        ~Restore(){r.motion_id=motion;r.shadow_role=role;r.fixed_motion=fixed;
            r.fixed_motion_ordinal=ordinal;r.source_ot.replay_2d_projection=nullptr;
            r.source_ot.replay_scope=SourceDrawScope::OrdinaryMain;
            r.replay_bindings={};
            r.source_ot.replaying=false;r.source_ot.geometry_uploaded=false;}
    } restore{r,saved_motion,saved_role,saved_fixed,saved_ordinal};
    r.replay_bindings={};
    ot.replaying=true;
    try {
    const auto upload=[&](ComPtr<ID3D11Buffer> &buffer,UINT &capacity,size_t bytes,UINT bind,const void *data) {
        if(!bytes)return true;
        if(bytes>UINT_MAX)return r.invalid("renderer.source-ot.geometry: byte overflow");
        if(bytes>capacity) {
            D3D11_BUFFER_DESC desc={};desc.ByteWidth=static_cast<UINT>(bytes);desc.Usage=D3D11_USAGE_DYNAMIC;
            desc.BindFlags=bind;desc.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
            ComPtr<ID3D11Buffer> next;
            if(!r.check(r.device->CreateBuffer(&desc,nullptr,&next),"Source OT geometry allocation"))return false;
            buffer=next;capacity=desc.ByteWidth;
        }
        D3D11_MAPPED_SUBRESOURCE mapping={};
        if(!r.check(r.context->Map(buffer.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapping),"Source OT geometry map"))return false;
        std::memcpy(mapping.pData,data,bytes);r.context->Unmap(buffer.Get(),0);return true;
    };
    if(!upload(r.room_vertices,r.room_vertex_capacity,ot.gpu_vertices.size()*sizeof(RoomVertex),D3D11_BIND_VERTEX_BUFFER,ot.gpu_vertices.data()) ||
       !upload(r.room_indices,r.room_index_capacity,ot.gpu_indices.size()*sizeof(uint16_t),D3D11_BIND_INDEX_BUFFER,ot.gpu_indices.data())) {ot.failed=true;return false;}
    ot.geometry_uploaded=true;
    if(ot.has_pane && ot.has_blast)Impl::order_pane_blasts(ot);
    for(const int32_t head:ot.heads) {
        for(int32_t index=head;index>=0;index=ot.draws[index].next) {
            const int32_t replay=ot.draws[index].replay;
            const auto &packet=ot.draws[replay<0?index:replay];const auto &draw=packet.draw;
            if(!r.source_invocation_known(packet.invocation)) {
                ot.failed=true;return r.invalid("renderer.source-ot.consume: unregistered invocation");
            }
            if(!r.source_ot_current()) {ot.failed=true;return r.invalid("renderer.source-ot.consume: stale target/sample");}
            // Empty source tags were admitted with their real budget and lease.
            // Consumption advances FIFO without inventing a device draw.
            if(!draw.index_count)continue;
            Impl::ReplayScope scope(r, draw);
            ot.vertex_offset=draw.vertex_offset;ot.index_offset=draw.index_offset;
            // Same-flush packed upload: never borrow expired shadow frame offsets
            // or its constant page. The accepted projection is already effective;
            // replay must not apply world framing a second time.
            const bool full_source_2d=packet.source_2d && packet.source_2d_domain==Source2DDomain::FullScene;
            ot.replay_2d_projection=full_source_2d?draw.projection.data():nullptr;
            ot.replay_custom_2d=packet.custom_2d;
            ot.replay_2d_domain=packet.source_2d_domain;
            ot.replay_scope=packet.invocation.scope;
            const bool accepted=draw_room(ot.gpu_vertices.data()+draw.vertex_offset/sizeof(RoomVertex),draw.vertex_count,
                ot.gpu_indices.data()+draw.index_offset/sizeof(uint16_t),draw.index_count,
                packet.source_2d && !full_source_2d?nullptr:draw.projection.data(),draw.color.data(),draw.texture_slot,
                draw.blend,draw.linear,draw.has_fog?&draw.fog:nullptr,
                draw.has_lighting?&draw.lighting:nullptr,draw.depth_write,draw.alpha_range,
                draw.additive,draw.alpha_depth_write,draw.has_scissor?&draw.scissor:nullptr,
                nullptr,packet.source_2d,packet.source_3d,draw.source_blend);
            if(!accepted){ot.failed=true;return false;}
        }
    }
    } catch(const std::bad_alloc &) {
        ot.failed=true;return r.invalid("renderer.source-ot.consume: allocation refused; prefix retained");
    }
    // A late refusal above keeps every command and real SRV until explicit
    // common retirement. A successful flush is the last command consumer.
    auto &scene=r.source_scene;
    scene.invocations[scene.current].closed=true;
    if(ot.scope==SourceDrawScope::MirrorFinal)scene.final_flushed=true;
    else scene.main_flushed=true;
    ot.draws.clear();ot.gpu_vertices.clear();ot.gpu_indices.clear();
    ot.sample.reset();ot.target.Reset();ot.depth.Reset();
    ot.has_pane=ot.has_blast=false;
    ot.active=false;ot.source_bytes=0;ot.generation=ot.view_serial=ot.draw_serial=ot.frame=0;
    ot.width=ot.height=0;ot.heads.fill(-1);ot.tails.fill(-1);return true;
}

bool QuadRenderer::discard_source_ot(uint64_t generation)
{
    auto &r=*impl;auto &ot=r.source_ot;
    auto &scene=r.source_scene;
    if(!ot.active && !ot.failed && ot.draws.empty() && !scene.sample)return true;
    if((generation && ((ot.generation && generation!=ot.generation) ||
        (scene.generation && generation!=scene.generation))) || r.source_packet_pending || ot.replaying ||
       r.shadow_collecting || r.shadow_replaying || r.shadow_depth_pass || r.shadow_constant_stream ||
       r.trusted_room_submission || r.host_overlay_pass)
        return r.invalid("renderer.source-ot.retire: owner or active borrow refused");
    if(r.context) {
        ID3D11ShaderResourceView *empty=nullptr;r.context->PSSetShaderResources(0,1,&empty);
    }
    ot.draws.clear();ot.gpu_vertices.clear();ot.gpu_indices.clear();
    ot.sample.reset();ot.target.Reset();ot.depth.Reset();
    ot.has_pane=ot.has_blast=false;
    ot.active=ot.failed=false;ot.source_bytes=0;
    scene.invocations.clear();scene.sample.reset();scene.generation=scene.view_serial=scene.frame=0;
    scene.main_serial=scene.mirror_serial=0;scene.current=0;scene.next_model=1;
    scene.main_flushed=scene.final_started=scene.final_flushed=scene.failed=false;
    ot.generation=ot.view_serial=ot.draw_serial=ot.frame=0;
    ot.width=ot.height=0;ot.heads.fill(-1);ot.tails.fill(-1);return true;
}

bool QuadRenderer::source_ice_texture(int texture_slot, bool ice)
{
    auto &r=*impl;
    if(texture_slot>=0 && r.source_ot.active && !r.source_ot.failed && !r.source_active &&
       !r.source_ot.replaying && !r.shadow_replaying && !r.scene_finished) {
        r.source_current_texture_global_index=
            static_cast<unsigned>(texture_slot)<texture_slots && r.slots[texture_slot] ?
            r.texture_source_global_index[texture_slot] : UINT32_MAX;
    }
    const uint32_t id=r.source_current_texture_global_index & 0xfffffu;
    return ice && ((id>=26510u && id<=26614u) || id==107170u);
}

bool QuadRenderer::source_ot_active() const
{
    const auto &ot=impl->source_ot;return ot.active || ot.failed || impl->source_scene.failed;
}

bool QuadRenderer::source_ot_matches(const SceneProjectionSample &sample,uint64_t generation,
    uint64_t view_serial,uint64_t draw_serial,SourceDrawScope scope,uint32_t model_ordinal) const
{
    const auto &r=*impl;const auto &ot=r.source_ot;
    return sample.data_ && sample.data_==ot.sample && r.source_ot_current() &&
        generation==ot.generation && view_serial==ot.view_serial && draw_serial==ot.draw_serial && scope==ot.scope &&
        !r.source_scene.invocations[r.source_scene.current].closed &&
        model_ordinal==r.source_scene.invocations[r.source_scene.current].identity.model_ordinal &&
        !ot.replaying && !r.shadow_replaying && !r.shadow_depth_pass &&
        !r.shadow_constant_stream && !r.trusted_room_submission && !r.host_overlay_pass;
}

bool QuadRenderer::source_ot_clip(float scale[2],float shift[2]) const
{
    const auto &r=*impl;const auto &ot=r.source_ot;
    if(!scale || !shift || !r.source_ot_current() || ot.replaying || r.shadow_replaying || r.shadow_depth_pass)return false;
    std::copy_n(ot.sample->effect_scale,2,scale);std::copy_n(ot.sample->effect_shift,2,shift);return true;
}

bool QuadRenderer::source_ot_pending() const
{
    const auto &ot=impl->source_ot;return ot.active || ot.failed || !ot.draws.empty() || impl->source_scene.failed;
}

bool QuadRenderer::draw_room_trusted(const RoomVertex *vertices, uint32_t vertex_count,
                                     const uint16_t *indices, uint32_t index_count,
                                     const float view_projection[16], const float color[4],
                                     int texture_slot, bool blend, bool linear,
                                     const RoomFog *fog, const RoomLighting *lighting,
                                     bool depth_write, TextureAlphaRange alpha_range,
                                     bool additive, bool alpha_depth_write)
{
    auto &r = *impl;
    struct RestoreTrust {
        bool &flag;
        bool saved;
        ~RestoreTrust() { flag = saved; }
    } restore{r.trusted_room_submission, r.trusted_room_submission};
    r.trusted_room_submission = true;
    return draw_room(vertices, vertex_count, indices, index_count,
                     view_projection, color, texture_slot, blend, linear,
                     fog, lighting, depth_write, alpha_range, additive, alpha_depth_write);
}

bool QuadRenderer::draw_lines(const LineVertex *vertices,unsigned count,const float view_projection[16],bool additive)
{
    auto &r=*impl;
    float display_projection[16];
    if(view_projection) {world_projection(view_projection,display_projection);view_projection=display_projection;}
    if(!r.device || !r.rtv || !r.dsv || !vertices || !view_projection ||
       !count || count>8192 || (count&1u))return r.invalid("Invalid effect line submission");
    for(unsigned i=0;i<count;++i)
        if(!std::isfinite(vertices[i].x) || !std::isfinite(vertices[i].y) ||
           !std::isfinite(vertices[i].z))return r.invalid("Invalid spark line position");
    for(unsigned i=0;i<16;++i)
        if(!std::isfinite(view_projection[i]))return r.invalid("Invalid spark line projection");
    D3D11_MAPPED_SUBRESOURCE mapping={};
    if(!r.check(r.context->Map(r.line_vertices.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapping),
        "Map spark lines"))return false;
    memcpy(mapping.pData,vertices,count*sizeof(*vertices));r.context->Unmap(r.line_vertices.Get(),0);
    float constants[128]={};memcpy(constants,view_projection,16*sizeof(float));
    if(r.options.temporal!=TemporalAA::Off && !r.scene_finished && !r.source_active)
        r.current_scene_jitter(constants+88);
    if(!r.upload_room_constants(constants))return false;
    D3D11_VIEWPORT viewport={0,0,static_cast<float>(r.render_width),static_cast<float>(r.render_height),0,1};
    r.context->RSSetViewports(1,&viewport);r.context->RSSetState(r.raster.Get());
    r.context->OMSetRenderTargets(1,r.rtv.GetAddressOf(),r.dsv.Get());
    r.context->OMSetDepthStencilState(r.depth_read.Get(),0);
    r.context->OMSetBlendState(additive?r.additive.Get():r.alpha.Get(),nullptr,0xffffffff);
    const UINT stride=sizeof(LineVertex),offset=0;
    r.context->IASetInputLayout(r.line_layout.Get());
    r.context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
    r.context->IASetVertexBuffers(0,1,r.line_vertices.GetAddressOf(),&stride,&offset);
    r.context->VSSetShader(r.line_vs.Get(),nullptr,0);r.context->PSSetShader(r.line_ps.Get(),nullptr,0);
    r.context->VSSetConstantBuffers(0,1,r.room_constants.GetAddressOf());
    r.context->Draw(count,0);
    return r.check(r.device->GetDeviceRemovedReason(),"Spark line device state");
}

bool QuadRenderer::draw_screen_fade(uint32_t argb)
{
    auto &r = *impl;
    if (!r.rtv || !r.width || !r.height) return r.invalid("Screen fade target missing");
    const Quad quad = {0, 0, static_cast<float>(r.width), static_cast<float>(r.height),
                      0, 0, 0, 0, {1,1,1,1}};
    r.context->OMSetRenderTargets(0, nullptr, nullptr);
    ID3D11ShaderResourceView *empty = nullptr;
    r.context->PSSetShaderResources(1, 1, &empty);
    if(!capture_destination())return false;
    return submit(quad, false, false, 5, argb, 0);
}

bool QuadRenderer::draw_message(const Quad &quad, uint32_t argb)
{
    auto &r=*impl;
    if (!r.rtv || !r.srv) return r.invalid("Message target/texture missing");
    r.context->OMSetRenderTargets(0,nullptr,nullptr);
    ID3D11ShaderResourceView *empty=nullptr;
    r.context->PSSetShaderResources(1,1,&empty);
    if(!capture_destination())return false;
    return submit(quad,false,false,6,argb,0);
}

bool QuadRenderer::draw_adv(const Quad &quad,uint32_t argb,bool transparent,bool linear)
{
    auto &r=*impl;
    if(!r.rtv || !r.srv)return r.invalid("ADV target/texture missing");
    if(transparent) {
        r.context->OMSetRenderTargets(0,nullptr,nullptr);
        ID3D11ShaderResourceView *empty=nullptr;r.context->PSSetShaderResources(1,1,&empty);
        if(!capture_destination())return false;
    }
    return submit(quad,false,linear,transparent ? 8 : 9,argb,0);
}

bool QuadRenderer::submit(const Quad &q, bool blend, bool linear, int title_pass, uint32_t argb,
                          uint16_t depth, bool source_polygon, const float *fade)
{
    auto &r = *impl;
    const float coordinates[] = {q.left, q.top, q.right, q.bottom, q.u0, q.v0, q.u1, q.v1};
    for (float value : coordinates)
        if (!std::isfinite(value) || std::abs(value) > 32768)
            return r.invalid("Non-finite or out-of-range quad coordinate");
    for (float value : q.color)
        if (!std::isfinite(value) || value < 0 || value > 1)
            return r.invalid("Invalid tint");
    if (!r.width || !r.rtv || (!r.srv && (title_pass < 4 || title_pass==7)) || q.right <= q.left || q.bottom <= q.top)
        return r.invalid("Invalid quad or incomplete renderer state");
    const float w = static_cast<float>(r.width), h = static_cast<float>(r.height);
    float data[24] = {2 * q.left / w - 1,
                      1 - 2 * q.top / h,
                      2 * q.right / w - 1,
                      1 - 2 * q.bottom / h,
                      q.u0,
                      q.v0,
                      q.u1,
                      q.v1,
                      q.color[0],
                      q.color[1],
                      q.color[2],
                      q.color[3],
                      depth / 65535.0f,
                      static_cast<float>(title_pass),
                      0,
                      0,
                      q.left, q.top, q.right, q.bottom};
    if (title_pass == 7) { /* Host straight-alpha tint is already normalized. */ }
    else if (title_pass == 6) {
        data[8]=static_cast<float>(((argb>>16)&255)>>1);
        data[9]=static_cast<float>(((argb>>8)&255)>>1);
        data[10]=static_cast<float>((argb&255)>>1);
        data[11]=static_cast<float>(((argb>>24)+1)>>1);
    }
    else if (title_pass >= 4 && title_pass < 8)
    {
        data[8] = static_cast<float>((argb >> 16) & 255);
        data[9] = static_cast<float>((argb >> 8) & 255);
        data[10] = static_cast<float>(argb & 255);
        data[11] = static_cast<float>(title_pass == 5 || source_polygon ? ((argb >> 24)+1u)>>1 : argb >> 25);
    }
    else if (title_pass)
    {
        data[8] = static_cast<float>((((argb >> 16) & 255) + 1) >> 1);
        data[9] = static_cast<float>((((argb >> 8) & 255) + 1) >> 1);
        data[10] = static_cast<float>(((argb & 255) + 1) >> 1);
        data[11] = static_cast<float>(((argb >> 24) + 1) >> 1);
        data[14] = q.u0 * static_cast<float>(r.texture_width[r.selected]) - q.left;
        data[15] = q.v0 * static_cast<float>(r.texture_height[r.selected]) - q.top;
    }
    if(!r.host_overlay_pass && r.scene_finished && r.selected!=movie_texture_slot && title_pass!=4 && title_pass!=5)
        for(unsigned i=8;i<11;++i) data[i]*=r.options.post.ui_brightness;
    r.ui_mapping(data,title_pass==5);
    if(fade) {
        data[13]=-2.0f;
        data[14]=data[22]+fade[0]*data[20];
        data[15]=fade[1]*data[20];
        data[16]=fade[2]*data[20];
    }
    // Full-width source solid bars/masks cover the expanded view as well.
    if(title_pass==4 && !source_polygon && q.left<=0 && q.right>=w) {data[0]=-1;data[2]=1;}
    if(title_pass==4 && !source_polygon && q.top<=0 && q.bottom>=h) {data[1]=1;data[3]=-1;}
    r.upload_quad_constants(data);
    D3D11_VIEWPORT viewport = {0, 0, float(r.render_width), float(r.render_height), 0, 1};
    r.context->RSSetViewports(1, &viewport);
    r.context->RSSetState(r.raster.Get());
    r.context->OMSetRenderTargets(1, r.rtv.GetAddressOf(), title_pass ? r.dsv.Get() : nullptr);
    r.context->OMSetDepthStencilState(
        source_polygon ? r.depth.Get() : title_pass==7 ? r.depth_read.Get() :
        title_pass && title_pass < 5 ? (title_pass >= 3 ? r.depth_read.Get() : r.depth_write.Get()) : r.depth.Get(),
        0);
    r.context->OMSetBlendState(blend ? r.alpha.Get() : r.opaque.Get(), nullptr, 0xffffffff);
    r.context->IASetInputLayout(nullptr);
    r.context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    r.context->VSSetShader(r.vs.Get(), nullptr, 0);
    r.context->PSSetShader(title_pass >= 8 ? r.title_ps.Get() : title_pass == 7 ? r.ps.Get() : title_pass == 6 ? r.message_ps.Get() : title_pass >= 4 ? r.solid_ps.Get()
                                           : (title_pass ? r.title_ps.Get() : r.ps.Get()),
                           nullptr, 0);
    r.context->VSSetConstantBuffers(0, 1, r.constants.GetAddressOf());
    r.context->PSSetConstantBuffers(0, 1, r.constants.GetAddressOf());
    r.context->PSSetShaderResources(0, 1, r.srv.GetAddressOf());
    ID3D11ShaderResourceView *previous = title_pass > 1 ? r.previous_srv.Get() : nullptr;
    r.context->PSSetShaderResources(1, 1, &previous);
    ID3D11SamplerState *sampler = linear ? r.linear.Get() : r.point.Get();
    r.context->PSSetSamplers(0, 1, &sampler);
    r.context->Draw(6, 0);
    return r.check(r.device->GetDeviceRemovedReason(), "Draw/device state");
}

bool QuadRenderer::draw_state_photo(const Quad &q,float center,float half_span,float falloff)
{
    const float fade[]={center,half_span,falloff};
    return submit(q,true,true,0,0,0,false,fade);
}

Quad QuadRenderer::state_viewport(unsigned width,unsigned height,float &hud_left) const
{
    const auto &r=*impl;
    hud_left=0;
    if(!width || !height || !r.output_width || !r.output_height || !r.ui_width || !r.ui_height)return {};
    const float fit=(std::min)(float(width)/float(r.output_width),float(height)/float(r.output_height));
    const float w=fit*float(r.output_width),h=fit*float(r.output_height);
    const float x=(float(width)-w)*0.5f+float(r.display_x)*h/480.0f;
    const float y=(float(height)-h)*0.5f+float(r.display_y)*h/480.0f;
    // present() temporarily replaces render_width/height with the client size.
    const float sx=(std::min)(1.0f,(4.0f/3.0f)*float(r.ui_height)/float(r.ui_width));
    const float span=(std::min)(4.0f/3.0f,1.0f/sx);
    hud_left=x+w*0.5f+(320.0f*span-132.0f)*sx*w/640.0f;
    return {x,y,x+w,y+h,0,0,1,1,{1,1,1,1}};
}

bool QuadRenderer::begin_state_photo()
{
    auto &r=*impl;
    if(!r.scene_finished || !r.scene_drawn || !r.composition_srv || r.hd_movie_canvas ||
       r.host_overlay_pass || r.source_active || source_ot_pending())return false;
    if(!r.photo_rtv) {
        D3D11_TEXTURE2D_DESC desc={};
        desc.Width=photo_width;desc.Height=photo_height;
        desc.MipLevels=desc.ArraySize=desc.SampleDesc.Count=1;
        desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.BindFlags=D3D11_BIND_RENDER_TARGET;
        if(!r.check(r.device->CreateTexture2D(&desc,nullptr,&r.photo_target),"State photo target"))return false;
        desc.BindFlags=0;desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        if(!r.check(r.device->CreateTexture2D(&desc,nullptr,&r.photo_read),"State photo staging") ||
           !r.check(r.device->CreateRenderTargetView(r.photo_target.Get(),nullptr,&r.photo_rtv),"State photo view"))return false;
    }
    // The graded composition excludes every HUD pass. Fit instead of stretching 4:3.
    if(!blit(r.composition_srv.Get(),r.photo_rtv.Get(),photo_width,photo_height,4))return false;
    r.context->CopyResource(r.photo_read.Get(),r.photo_target.Get());
    r.photo_pending=true;
    return true;
}

int QuadRenderer::poll_state_photo(uint8_t *rgba,size_t bytes)
{
    auto &r=*impl;
    if(!r.photo_pending || !rgba || bytes!=photo_width*photo_height*4u)return -1;
    D3D11_MAPPED_SUBRESOURCE pixels={};
    const HRESULT hr=r.context->Map(r.photo_read.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&pixels);
    if(hr==DXGI_ERROR_WAS_STILL_DRAWING)return 0;
    r.photo_pending=false;
    if(!r.check(hr,"State photo readback"))return -1;
    for(unsigned y=0;y<photo_height;++y)
        memcpy(rgba+y*photo_width*4u,static_cast<const uint8_t *>(pixels.pData)+size_t(y)*pixels.RowPitch,photo_width*4u);
    r.context->Unmap(r.photo_read.Get(),0);
    return 1;
}

bool QuadRenderer::readback(uint8_t *rgba, size_t size)
{
    auto &r = *impl;
    if(source_ot_pending())return r.invalid("renderer.source-ot.pending: diagnostic readback requires explicit flush or retirement");
    if(r.shadow_collecting)return r.invalid("renderer.character-shadow.readback: intermediate capture requires original mode; final capture follows end_character_shadows");
    if (!r.staging || !r.width || !rgba || size != static_cast<uint64_t>(r.width) * r.height * 4)
        return r.invalid("Invalid readback destination/state");
    LARGE_INTEGER frequency = {}, begin = {}, copied = {}, mapped = {}, finished = {};
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&begin);
    r.context->OMSetRenderTargets(0, nullptr, nullptr);
    if(!resolve_color() || !blit(r.scene_finished?r.ui_srv.Get():r.resolved_srv.Get(),
        r.readback_rtv.Get(),r.width,r.height,4))return false;
    r.context->CopyResource(r.staging.Get(), r.readback_color.Get());
    QueryPerformanceCounter(&copied);
    D3D11_MAPPED_SUBRESOURCE mapping = {};
    if (!r.check(r.context->Map(r.staging.Get(), 0, D3D11_MAP_READ, 0, &mapping), "Readback map"))
        return false;
    QueryPerformanceCounter(&mapped);
    for (uint32_t y = 0; y < r.height; y++)
        memcpy(rgba + static_cast<size_t>(y) * r.width * 4,
               static_cast<const uint8_t *>(mapping.pData) +
                   static_cast<size_t>(y) * mapping.RowPitch,
               static_cast<size_t>(r.width) * 4);
    r.context->Unmap(r.staging.Get(), 0);
    QueryPerformanceCounter(&finished);
    static unsigned samples = 0;
    static double copy_ms = 0, map_ms = 0, pixels_ms = 0;
    copy_ms += 1000.0 * (copied.QuadPart - begin.QuadPart) / frequency.QuadPart;
    map_ms += 1000.0 * (mapped.QuadPart - copied.QuadPart) / frequency.QuadPart;
    pixels_ms += 1000.0 * (finished.QuadPart - mapped.QuadPart) / frequency.QuadPart;
    if (++samples == 180) {
        fprintf(stderr, "Native readback timing: samples=180 copy_submit_ms=%.3f "
            "map_wait_ms=%.3f pixel_copy_unmap_ms=%.3f\n",
            copy_ms / samples, map_ms / samples, pixels_ms / samples);
        samples = 0;
        copy_ms = map_ms = pixels_ms = 0;
    }
    return true;
}

bool QuadRenderer::attach_window(void *hwnd, const bool *debug_fps)
{
    auto &r = *impl;
    if (!r.device || !r.width || r.swapchain || !IsWindow(static_cast<HWND>(hwnd)))
        return r.invalid("Invalid window/renderer state");
    RECT client={};GetClientRect(static_cast<HWND>(hwnd),&client);
    r.debug_fps = debug_fps;
    if(!r.backend.create_swapchain(r.device.Get(),static_cast<HWND>(hwnd),
        unsigned((std::max)(1L,client.right)),unsigned((std::max)(1L,client.bottom)),r.swapchain.GetAddressOf()))
        return r.invalid(r.backend.error().c_str());
    return true;
}

void QuadRenderer::host_overlay(HostOverlay draw,void *context)
{
    impl->host_overlay=draw;impl->host_overlay_context=context;
}

QuadRenderer::PresentStamp QuadRenderer::last_present() const
{
    return impl->present_stamp;
}

bool QuadRenderer::device_lost() const
{
    return impl->removal_reported;
}

bool QuadRenderer::recreate_menu_device()
{
    if (!device_lost() || !impl->swapchain || !impl->projection_pass_available() ||
        impl->room_model_generation || !impl->room_models.empty() ||
        source_ot_pending() || impl->source_ot.replaying || impl->source_packet_pending || impl->source_capture ||
        impl->source_failed || impl->source_generation || impl->source_target || impl->source_full)
        return false;

    const auto options=impl->options;
    const auto width=impl->width, height=impl->height;
    const bool warp=impl->use_warp, debug=impl->use_debug_layer;
    const auto serial=impl->present_stamp.serial;
    // Release every old view and the flip chain before reusing its HWND.
    // Keep the renderer address registered with the original host callbacks.
    std::unique_ptr<Impl> replacement;
    try { replacement=std::make_unique<Impl>(); }
    catch (const std::bad_alloc &) { return impl->invalid("Menu device allocation failed"); }
    inventory_cache.reset();
    inventory_art={};
    manual_art={};
    impl=std::move(replacement);
    impl->present_stamp.serial=serial;
    return configure(options) && initialize(warp,debug) && target(width,height);
}

bool QuadRenderer::present(bool &occluded, unsigned sync_interval)
{
    auto &r = *impl;
    ++r.present_stamp.serial;
    r.present_stamp.qpc = 0;
    occluded = false;
    if (!r.swapchain || !r.output || !r.width)
        return r.invalid("No window or render target to present");
    const bool debug_fps = r.debug_fps && *r.debug_fps;
    if (debug_fps != r.fps_active) {
        r.fps_active = debug_fps;
        r.fps_ready = false;
        r.fps_frames = 0;
        r.fps_start = std::chrono::steady_clock::now();
    }
    DXGI_SWAP_CHAIN_DESC desc = {};
    if (!r.check(r.swapchain->GetDesc(&desc), "Swapchain description"))
        return false;
    if(!finish_scene())return false;
    RECT client={};GetClientRect(desc.OutputWindow,&client);
    const unsigned window_width=unsigned((std::max)(0L,client.right)),window_height=unsigned((std::max)(0L,client.bottom));
    if(!window_width || !window_height) {occluded=true;return true;}
    r.context->OMSetRenderTargets(0,nullptr,nullptr);
    if (desc.BufferDesc.Width != window_width || desc.BufferDesc.Height != window_height) {
        // Flush deferred destruction and wait for the actual D3D12 queue before
        // releasing old wrapped images. ResizeBuffers(0) keeps the count.
        r.context->Flush();
        if(!r.backend.wait_idle()) {
            // Preserve an ordinary wait failure unless the native device confirms removal.
            auto *native=r.backend.native_device12();
            if(native && !r.check(native->GetDeviceRemovedReason(),r.backend.error().c_str()))return false;
            return r.invalid(r.backend.error().c_str());
        }
        r.release_swapchain_targets();
        r.context->Flush(); // Commit D3D11 deferred object destruction before resize.
        if(!r.check(r.swapchain->ResizeBuffers(0,window_width,window_height,DXGI_FORMAT_UNKNOWN,0),"ResizeBuffers"))return false;
    }
    ComPtr<ID3D11Texture2D> backbuffer;
    ComPtr<ID3D11RenderTargetView> backbuffer_rtv;
    struct WrappedFrame {
        ID3D11On12Device *bridge;
        ID3D11DeviceContext *context;
        ID3D11Resource *resource=nullptr;
        void release() {
            if(!resource)return;
            context->OMSetRenderTargets(0,nullptr,nullptr);
            bridge->ReleaseWrappedResources(&resource,1);
            context->Flush();resource=nullptr;
        }
        ~WrappedFrame() {release();}
    } wrapped{r.backend.on12(),r.context.Get()};
    if(wrapped.bridge) {
        ComPtr<IDXGISwapChain3> chain;
        if(!r.check(r.swapchain.As(&chain),"D3D12 swapchain index"))return false;
        const UINT index=chain->GetCurrentBackBufferIndex();
        if(index>=desc.BufferCount || index>=r.wrapped_targets.size())
            return r.invalid("D3D12 swapchain buffer index invalid");
        auto &target=r.wrapped_targets[index];
        if(!target.view) {
            ComPtr<ID3D12Resource> image;
            Impl::WrappedTarget created;
            D3D11_RESOURCE_FLAGS flags={};flags.BindFlags=D3D11_BIND_RENDER_TARGET;
            if(!r.check(chain->GetBuffer(index,IID_PPV_ARGS(&image)),"D3D12 backbuffer") ||
                !r.check(wrapped.bridge->CreateWrappedResource(image.Get(),&flags,
                    D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_PRESENT,
                    IID_PPV_ARGS(&created.resource)),"Wrap D3D12 backbuffer") ||
                !r.check(r.device->CreateRenderTargetView(created.resource.Get(),nullptr,
                    &created.view),"Wrapped backbuffer target"))return false;
            target=std::move(created);
        }
        wrapped.resource=target.resource.Get();
        wrapped.bridge->AcquireWrappedResources(&wrapped.resource,1);
        backbuffer_rtv=target.view;
    } else if(r.options.backend==RenderBackend::D3D11 && r.swapchain_target) {
        backbuffer_rtv=r.swapchain_target;
    } else {
        if(!r.check(r.swapchain->GetBuffer(0,IID_PPV_ARGS(&backbuffer)),"Swapchain backbuffer") ||
            !r.check(r.device->CreateRenderTargetView(backbuffer.Get(),nullptr,&backbuffer_rtv),"Swapchain target"))return false;
        if(r.options.backend==RenderBackend::D3D11)r.swapchain_target=backbuffer_rtv;
    }
    if(!blit(r.ui_srv.Get(),backbuffer_rtv.Get(),window_width,window_height,6))return false;
    if (r.host_overlay) {
        // Borrow only the final backbuffer; retained scene/readback and PS2
        // fades must not accumulate host text across repeated presentations.
        const auto scene_target=r.rtv;
        const auto scene_texture=r.srv;
        const unsigned selected=r.selected,scene_width=r.render_width,scene_height=r.render_height;
        const unsigned logical_width=r.width,logical_height=r.height;
        r.render_width=r.width=window_width;r.render_height=r.height=window_height;
        r.rtv=backbuffer_rtv;r.host_overlay_pass=true;
        const bool drawn=r.host_overlay(r.host_overlay_context,*this,window_width,window_height,
            r.fps_ready,r.fps_value);
        r.host_overlay_pass=false;
        r.context->OMSetRenderTargets(0,nullptr,nullptr);
        r.rtv=scene_target;r.srv=scene_texture;r.selected=selected;
        r.render_width=scene_width;r.render_height=scene_height;
        r.width=logical_width;r.height=logical_height;
        if(!drawn)return false;
    }
    if (sync_interval > 4) return r.invalid("Invalid DXGI present interval");
    wrapped.release(); // transition to PRESENT and submit before the actual Present.
    const HRESULT result = r.swapchain->Present(sync_interval, 0);
    if (result == S_OK) {
        LARGE_INTEGER completed{};
        if (QueryPerformanceCounter(&completed)) r.present_stamp.qpc = completed.QuadPart;
    }
    occluded = result == DXGI_STATUS_OCCLUDED;
    if (debug_fps) {
        const auto now = std::chrono::steady_clock::now();
        if (result == S_OK) {
            // Count successful Present calls, independently of source task ticks.
            const double seconds = std::chrono::duration<double>(now - r.fps_start).count();
            ++r.fps_frames;
            if (seconds >= 0.5) {
                r.fps_value = r.fps_frames / seconds;
                r.fps_ready = true;
                r.fps_frames = 0;
                r.fps_start = now;
            }
        } else {
            r.fps_frames = 0;
            r.fps_ready = false;
            r.fps_start = now;
        }
    }
    return r.check(result, "Present") &&
           r.check(r.device->GetDeviceRemovedReason(), "Present/device state");
}

bool QuadRenderer::debug_errors()
{
    auto &r = *impl;
    if (!r.messages)
        return false;
    bool found = false;
    for (UINT64 i = 0; i < r.messages->GetNumStoredMessages(); i++)
    {
        SIZE_T size = 0;
        r.messages->GetMessage(i, nullptr, &size);
        std::vector<uint8_t> bytes(size);
        auto *message = reinterpret_cast<D3D11_MESSAGE *>(bytes.data());
        if (SUCCEEDED(r.messages->GetMessage(i, message, &size)) &&
            message->Severity <= D3D11_MESSAGE_SEVERITY_WARNING)
        {
            fprintf(stderr, "D3D11: %s\n", message->pDescription);
            found = true;
        }
    }
    r.messages->ClearStoredMessages(); // Consume once; do not rescan informational history every frame.
    return found;
}
} // namespace recvx

