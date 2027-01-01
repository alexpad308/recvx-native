#ifndef RECVX_QUAD_H
#define RECVX_QUAD_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include "platform/pc/modern/renderer/postprocess.h"
#include "versions/ps2/runtime/effect_resource.h"

namespace recvx
{
// Midpoint between 4:3 and 16:9. Custom pixel sizes retain their dimensions.
constexpr bool wide_render_size(unsigned width,unsigned height) noexcept
{
    return height && 9u*width>=14u*height;
}
struct ResidentTextureBatch;
namespace art { struct InventoryCache; }
struct SceneProjectionData;
struct SourceCaptureData;
// Renderer-issued next-scene projection receipt. It retains identity metadata,
// not GPU resources; only its issuing renderer can admit or commit it.
class SceneProjectionSample {
  public:
    explicit operator bool() const noexcept { return static_cast<bool>(data_); }
    void reset() noexcept { data_.reset(); }

  private:
    friend class QuadRenderer;
    std::shared_ptr<const SceneProjectionData> data_;
};
// Holds immutable GPU resources independently of a live room map. This does
// not retain CPU textures, palettes or source owners, or admit a stale frame.
class TextureLease {
  public:
    explicit operator bool() const noexcept { return static_cast<bool>(batch_); }
    void reset() noexcept { batch_.reset(); local_ = 0; }

  private:
    friend class QuadRenderer;
    std::shared_ptr<const ResidentTextureBatch> batch_;
    unsigned local_ = 0;
};
// One renderer-issued immutable full capture. Failed allocation/submission
// prefixes remain held until the issuing renderer accepts explicit retirement.
// This receipt is separate from resident asset size/repeat admission.
class SourceCaptureLease {
  public:
    SourceCaptureLease() = default;
    SourceCaptureLease(const SourceCaptureLease &) = delete;
    SourceCaptureLease &operator=(const SourceCaptureLease &) = delete;
    SourceCaptureLease(SourceCaptureLease &&) noexcept = default;
    SourceCaptureLease &operator=(SourceCaptureLease &&) noexcept = default;
    explicit operator bool() const noexcept { return static_cast<bool>(data_); }

  private:
    friend class QuadRenderer;
    std::shared_ptr<SourceCaptureData> data_;
};
// Host pixel-edge coordinates and normalized UVs. This is NOT yet the Ninja
// endpoint/depth/GS blend translation contract. Render order is submission order.
struct Quad
{
    float left, top, right, bottom;
    float u0, v0, u1, v1;
    float color[4];
};

/* Per-draw logical pixel edges; exclusive right/bottom. The concrete
 * item caller supplies source GS bounds; default room callers have no scissor. */
struct RoomScissor {int32_t left,top,right,bottom;};
// Host-owned room geometry. Coordinates are decoded from room resources and
// are deliberately independent of PS2 runtime pointer-bearing structures.
struct RoomVertex
{
    float x, y, z;
    float nx, ny, nz;
    float u = 0, v = 0;
    float fog = 255.0f;
    float tint[4] = {1,1,1,1};
};

// Small screen surfaces retain the legacy RGB-offset adapter. H heat packets
// select their own byte-domain MODULATE/TCC0/F128 contract. Only a same-sample
// Cleared capture may enable source_heat_depth; legacy surfaces keep disabled Z.
struct ScreenMaterial {
    float offset[3] = {};
    bool full_screen = false;
    bool source_heat_packet = false;
    bool source_heat_depth = false;
    // Zero-based original H strip; meaningful only for a held cleared capture.
    unsigned source_heat_strip = 0;
};

struct RoomFog
{
    uint32_t color = 0;
    float near_z = 0.0f;
    float far_z = 0.0f;
    bool enabled = false;
    bool material_override = false; // GS fog channel reused for an effect's own tint.
    // Local player color pass only. Copied by value with CNK material snapshots.
    float shoulder_fade = 0;
    float wrists[2][4] = {};
    float shoulder_eye[4] = {}; // World eye and shared proximity fade.
    float shoulder_chest[4] = {}; // Chest origin and reference view depth.
    float shoulder_neck[4] = {}; // Neck origin and inverse squared spine length.
};
struct LineVertex { float x, y, z; uint32_t argb; };

struct RoomPointLight
{
    float position[3] = {};
    float near_range = 0;
    float rgb[3] = {};
    float far_range = 0;
    // Source CNK_LIGHT consumers can supply stored squares without sqrt/resquare.
    float near_squared = 0, far_squared = 0;
    bool squared_ranges = false;
    // Derived source metadata; never uploaded to the material shader.
    uint32_t source_record = UINT32_MAX, source_type = 0;
    bool source_event = false;
};

// Prepared EasyMulti DifAmb input, in the same space as RoomVertex.
struct RoomLighting
{
    float ambient[3] = {};
    uint32_t count = 0;
    RoomPointLight points[4];
    float direction[3] = {}; // Prepared vector toward the directional light.
    float directional_rgb[3] = {};
    float item_direction[3] = {};
    float item_rgb[3] = {};
    bool has_item_light = false;
    bool easy_multi_dif_spe2_amb = false;
};

struct RotatedQuad
{
    float position[4][2];
    float uv[4][2];
    float color[4];
};

bool make_rotated_quad(float center_x, float center_y, float width, float height,
                       float angle_degrees, float u0, float v0, float u1, float v1,
                       const float color[4], RotatedQuad &result);
bool make_anchored_quad(float x, float y, float width, float height,
                        float pivot_x, float pivot_y, float angle_degrees,
                        float u0, float v0, float u1, float v1,
                        const float color[4], RotatedQuad &result);

struct TexturePixels
{
    uint32_t width, height;
    const uint8_t *rgba;
    size_t size;
    uint8_t address_mode = 0; /* RecvxTextureAddressMode; clamp default. */
    uint32_t source_global_index = UINT32_MAX;
};

enum class CharacterShadows { Original, Silhouette };
struct ShadowDebugInfo
{
    bool valid = false;
    float light_position[3] = {};
    float light_rgb[3] = {};
    float shadow_strength = 0.0f; // Smoothed final darkening, before coverage/receiver fade.
    float visibility = 0.0f; // Smoothed source admission, independent of light ranking.
    float direction[3] = {};
    float anchor[3] = {};
    int target = -2;
    uint32_t source_record = UINT32_MAX, source_type = 0;
    bool source_event = false;
    unsigned candidates = 0, excluded = 0;
    float effective_brightness = 0;
    bool switching = false, fading = false;
    uint64_t actor_owner = 0;
};
enum class RenderBackend { D3D11, D3D12, Vulkan };
enum class TemporalAA { Off, Taa, Dlss, Dlaa, Xess };
struct GraphicsOptions {
    PostProcessOptions post;
    CharacterShadows character_shadows = CharacterShadows::Silhouette;
    TextureFilter texture_filter = TextureFilter::Authored;
    unsigned anisotropy = 8;
    bool hd_textures = true;
    RenderBackend backend = RenderBackend::D3D11;
    unsigned internal_width = 0, internal_height = 0; // Zero selects legacy logical-size scaling.
    unsigned internal_scale = 1; // Per-axis multiplier of the logical target, 1..16.
    unsigned msaa_samples = 1;   // 1, 2, 4 or 8; device support is checked.
    bool fxaa = false;
    TemporalAA temporal = TemporalAA::Off;
    bool fsr1 = false;
    unsigned xess_quality = 0, fsr_quality = 0;
    unsigned dlss_quality = 0; // 0 quality, 1 balanced, 2 performance, 3 ultra performance.
};

/* The typed SRV stores the planes and a float4 with the active plane count
 * for each value-only convex group in original modifier FIFO order. */
struct ModifierVolume {
    float planes[RECVX_MODIFIER_MAX_PLANES][4]{};
    float plane_count=0;
    float reserved[3]{};
};
static_assert(sizeof(ModifierVolume)==(RECVX_MODIFIER_MAX_PLANES+1u)*16u,"Modifier volume GPU layout");
class QuadRenderer
{
    struct Impl;
    std::unique_ptr<Impl> impl;

  public:
    static constexpr unsigned room_texture_slot = 2;
    static constexpr unsigned room_texture_capacity = 128;
    static constexpr unsigned actor_texture_slot = room_texture_slot + room_texture_capacity;
    static constexpr unsigned movie_texture_slot = 258;
    static constexpr unsigned message_texture_slot = 259;
    static constexpr unsigned player_texture_slot = 263;
    static constexpr unsigned player_texture_capacity = 256;
    static constexpr unsigned weapon_texture_slot = player_texture_slot + player_texture_capacity;
    static constexpr unsigned weapon_texture_capacity = 512;
    static constexpr unsigned inventory_texture_slot = weapon_texture_slot + weapon_texture_capacity;
    static constexpr unsigned inventory_texture_capacity = 9; // subtx5 + numeric CLUT variants4
    static constexpr unsigned effect_texture_slot = inventory_texture_slot + inventory_texture_capacity;
    static constexpr unsigned effect_texture_capacity = 8;
    static constexpr unsigned manual_texture_slot = effect_texture_slot + effect_texture_capacity;
    static constexpr unsigned manual_texture_capacity = 5;
    static constexpr unsigned lighter_texture_slot = manual_texture_slot + manual_texture_capacity;
    static constexpr unsigned pickup_texture_slot = lighter_texture_slot + 1;
    static constexpr unsigned pickup_texture_capacity = 8;
    static constexpr unsigned object_texture_slot = pickup_texture_slot + pickup_texture_capacity;
    static constexpr unsigned object_texture_capacity = 16;
    static constexpr unsigned chair_texture_slot = object_texture_slot + object_texture_capacity;
    static constexpr unsigned linked_object_texture_slot = chair_texture_slot + object_texture_capacity;
    static constexpr unsigned linked_object_texture_capacity = 9 * object_texture_capacity;
    static constexpr unsigned cinematic_item_texture_slot = linked_object_texture_slot + linked_object_texture_capacity;
    // DC requires four font pages; PS2's single message slot and DC startup
    // fade/edge slots must remain outside this published range.
    static constexpr unsigned dc_message_texture_slot = cinematic_item_texture_slot + object_texture_capacity;
    static constexpr unsigned dc_message_texture_capacity = 4;
    static constexpr unsigned door_texture_slot = dc_message_texture_slot + dc_message_texture_capacity;
    static constexpr unsigned door_texture_capacity = 19; // MRY[113] and MRY[153].
    static constexpr unsigned typewriter_texture_slot = door_texture_slot + door_texture_capacity;
    static constexpr unsigned typewriter_texture_capacity = 8; // ITEM[144]3 + font4 + optional joined wall.
    static constexpr unsigned exit_prompt_texture_slot = typewriter_texture_slot + typewriter_texture_capacity;
    static constexpr unsigned ui_text_texture_slot = exit_prompt_texture_slot + 1;
    static constexpr unsigned title_text_texture_slot = ui_text_texture_slot + 1;
    static constexpr unsigned title_text_texture_capacity = 14;
    static constexpr unsigned debug_fps_texture_slot = title_text_texture_slot + title_text_texture_capacity;
    static constexpr unsigned room_effect_texture_slot = debug_fps_texture_slot + 1;
    static constexpr unsigned room_effect_texture_capacity = 64;
    // PS2 room objects/items may use the full 256-name MLD texture list.
    // Borrowed per submission; keep DC's cinematic range and persistent
    // object/actor/UI ranges independent of this model-sized scratch range.
    static constexpr unsigned room_object_shared_texture_slot = room_effect_texture_slot + room_effect_texture_capacity;
    static constexpr unsigned room_object_shared_texture_capacity = 256;
    static constexpr unsigned computer_texture_slot = room_object_shared_texture_slot + room_object_shared_texture_capacity;
    static constexpr unsigned computer_texture_capacity = 4; // SYSTEM[2]3 + reserved (preserve later slot offsets).
    static constexpr unsigned options_texture_slot = computer_texture_slot + computer_texture_capacity;
    static constexpr unsigned options_texture_capacity = 13; // ADV[4]3, optional wall, white, eight gradients.
    static constexpr unsigned game_text_texture_slot = options_texture_slot + options_texture_capacity;
    static constexpr unsigned input_hint_texture_slot = game_text_texture_slot + 1;
    static constexpr unsigned host_overlay_texture_slot = input_hint_texture_slot + 1;
    static constexpr unsigned host_overlay_texture_capacity = 48;
    static constexpr unsigned subtitle_texture_slot = host_overlay_texture_slot + host_overlay_texture_capacity;
    static constexpr unsigned render_small_texture_slot = subtitle_texture_slot + 1;
    static constexpr unsigned render_full_texture_slot = render_small_texture_slot + 1;
    static constexpr unsigned gameover_text_texture_slot = render_full_texture_slot + 1;
    static constexpr unsigned map_texture_slot = gameover_text_texture_slot + 1;
    static constexpr unsigned host_fade_texture_slot = map_texture_slot + 2;
    static constexpr unsigned steve_remains_texture_slot = host_fade_texture_slot + 1;
    static constexpr unsigned demo_text_texture_slot = steve_remains_texture_slot + 1;
    static constexpr unsigned title_art_slot = demo_text_texture_slot + 1; // sky, US, JP
    static constexpr unsigned title_legal_slot = title_art_slot + 3;
    static constexpr unsigned title_options_slot = title_legal_slot + 1;
    static constexpr unsigned shoulder_hud_slot = title_options_slot + 1;
    static constexpr unsigned map_prompt_slot = shoulder_hud_slot + 1;
    static constexpr unsigned battle_cards_slot = map_prompt_slot + 1;
    static constexpr unsigned battle_labels_slot = battle_cards_slot + 1;
    static constexpr unsigned severed_leg_slot = battle_labels_slot + 1;
    static constexpr unsigned condition_slot = severed_leg_slot + 1;
    static constexpr unsigned clock_slot = condition_slot + 1;
    static constexpr unsigned result_slot = clock_slot + 1;
    static constexpr unsigned unlock_slot = result_slot + 1;
    static constexpr unsigned axe_slot = unlock_slot + 1;
    static constexpr unsigned wardrobe_slot = axe_slot + 1;
    static constexpr unsigned manual_plate_slot = wardrobe_slot + 3;
    static constexpr unsigned travel_texture_slot = manual_plate_slot + 1;
    static constexpr unsigned travel_view_slot = travel_texture_slot + 1;
    static constexpr unsigned quick_icons_slot = travel_view_slot + 1;
    static constexpr unsigned quick_text_slot = quick_icons_slot + 1;
    static constexpr unsigned darkside_slot = quick_text_slot + 1;
    static constexpr unsigned darkside_texture_capacity = 9;
    static constexpr unsigned speedrun_slot = darkside_slot + darkside_texture_capacity;
    static constexpr unsigned bag_sheet_slot = speedrun_slot + 1;
    static constexpr unsigned challenge_hud_slot = bag_sheet_slot + 3; // after two ItemSet pages and the axe
    static constexpr unsigned challenge_hud_capacity = 4; // solid, clock, score, prompt
    static constexpr unsigned arena_menu_slot = challenge_hud_slot + challenge_hud_capacity;
    static constexpr unsigned arena_menu_capacity = 4; // desk/result, dossier, chapters, labels
    static constexpr unsigned state_photo_slot = arena_menu_slot + arena_menu_capacity;
    static constexpr unsigned state_label_slot = state_photo_slot + 10;
    static constexpr unsigned enemy_health_slot = state_label_slot + 2;
    static constexpr unsigned texture_slots = enemy_health_slot + 1;
    QuadRenderer();
    ~QuadRenderer();
    QuadRenderer(const QuadRenderer &) = delete;
    QuadRenderer &operator=(const QuadRenderer &) = delete;
    bool initialize(bool warp, bool debug);
    // Select backend before initialize(); other options may change before target().
    bool configure(const GraphicsOptions &options);
    bool target(uint32_t width, uint32_t height);
    bool apply_postprocess(const PostProcessOptions &options);
    bool resize_scene(unsigned width,unsigned height);
    bool wide_scene() const;
    // Per-device metadata for the two model-backed menu groups. Committed
    // only after a successful texture_batch, including zero-count retirement.
    struct MenuPublication {
        unsigned language=0;
        uint64_t font_revision=0;
        unsigned localized=0,baked_hd=0;
    } inventory_art,manual_art;
    std::shared_ptr<art::InventoryCache> inventory_cache;
    // Source coordinates stay logical. Complete scene AA before messages/UI.
    bool finish_scene();
    // Active only between main room submission and its final OT flush.
    // Packed for b3. A negative inverse range identifies a spotlight.
    struct WorldLamp {
        float center[3]={}, inverse_range=0;
        float axis[3]={}, half_length=0;
        float rgb[3]={}, width=0;
        float bounds[4]={}; // min XZ, max XZ
    };
    struct WorldLights {
        float sky[3]={}, count=0;
        WorldLamp lamps[8]={};
    };
    struct WorldVisibility {
        WorldLights lights{};
        bool enhanced=false, pixel_lamp=false;
        float fog_reduction=0, beam=0;
        float eye[3]={}, forward[3]={};
        uint64_t meter_generation=0, meter_serial=0;
    };
    void world_visibility(const WorldVisibility &value);
    bool room_brightness(uint64_t generation, uint64_t &serial, float &level) const;
    // Initialize the small render texture from the completed scene at allocation.
    bool initialize_source_target(uint64_t generation, unsigned scale);
    // Source auxiliary target is isolated from scene AA/history and output size.
    bool begin_source_target(uint64_t generation, unsigned scale);
    // Always restore the borrow; publish only when the complete caller pass succeeded.
    bool end_source_target(bool submitted);
    bool source_target_available(uint64_t generation) const;
    bool source_target_active() const;
    bool retire_source_target();
    bool capture_source_frame(uint64_t generation);
    // Reached H texture service: only the current successful legacy capture.
    // This admission is not an immutable full-frame capture lease.
    bool select_source_heat_texture(uint64_t generation, uint32_t global_index);
    // Fresh capture of the same committed main scene. The reached H texture
    // service must borrow this exact sample/generation/view/full identity.
    bool capture_source_frame(const SceneProjectionSample &sample, uint64_t generation,
        uint64_t view_serial, uint64_t full_draw_serial, SourceCaptureLease &lease);
    // Clear native scene color/depth/motion once after that fresh capture,
    // retaining the same committed sample/frame and accepted failure prefix.
    bool clear_source_frame(const SourceCaptureLease &lease,
        const SceneProjectionSample &sample, uint64_t generation,
        uint64_t view_serial, uint64_t full_draw_serial);
    bool select_source_heat_texture(const SourceCaptureLease &lease,
        const SceneProjectionSample &sample, uint64_t generation, uint64_t view_serial,
        uint64_t full_draw_serial, uint32_t global_index);
    // Complete only after all 15 ordered H device submissions and the source
    // fog restores succeeded. Cleared alone does not prove H completion.
    bool complete_source_heat(const SourceCaptureLease &lease,
        const SceneProjectionSample &sample, uint64_t generation, uint64_t view_serial,
        uint64_t full_draw_serial);
    // Retire the full scratch reference before dropping held capture resources.
    // A failed retirement keeps both the receipt and its accepted GPU prefix.
    bool retire_source_capture(SourceCaptureLease &lease);
    // Latch a reached failure even after present switched targets. Retain the
    // exact held capture and accepted GPU prefix until common retirement.
    bool refuse_source_capture(const SourceCaptureLease &lease);
    bool source_targets_generation(uint64_t generation);
    // Native enhancement only. Commands own derived vertices and borrowed SRVs
    // until end; no second animation/controller evaluation or PS2 writeback.
    void hd_textures(bool enabled);
    bool hd_textures_available() const;
    void character_shadows(CharacterShadows mode);
    bool silhouette_shadows() const;
    bool modifier_volumes(const ModifierVolume *volumes,unsigned count);
    // Immutable main/final-mirror values, published together before source OT.
    // Per-model reflection precedes the final mirror effect draw and uses main.
    bool modifier_volume_views(const ModifierVolume *main_volumes,unsigned main_count,
        const ModifierVolume *mirror_volumes,unsigned mirror_count);
    bool begin_character_shadows(const RoomLighting &lights, const float *player_position = nullptr,
        const float *lighter_position = nullptr);
    bool end_character_shadows();
    void cancel_character_shadows();
    bool shadow_debug_info(ShadowDebugInfo &info) const;
    bool draw_shadow_debug(const float view_projection[16]);
    enum class ShadowRole { Occluder, Caster, Excluded };
    ShadowRole shadow_role(ShadowRole role);
    uint64_t shadow_group(uint64_t group_id, const float *anchor = nullptr, const float *posed_anchor = nullptr);
    static bool human_shadow_actor(unsigned actor_id) { return actor_id>=91u && actor_id<=98u; }
    static uint64_t actor_shadow_group(unsigned slot, unsigned actor_id)
    { return 0x100000000ull + (uint64_t(actor_id) << 16) + slot; }
    struct ShadowCasterScope {
        QuadRenderer &renderer; ShadowRole previous_role; uint64_t previous_group;
        ShadowCasterScope(QuadRenderer &r, bool enabled, uint64_t group_id = 0, const float *anchor = nullptr, const float *posed_anchor = nullptr)
            : renderer(r), previous_role(r.shadow_role(enabled?ShadowRole::Caster:ShadowRole::Excluded)),
              previous_group(r.shadow_group(group_id,anchor,posed_anchor)) {}
        ~ShadowCasterScope() { renderer.shadow_group(previous_group); renderer.shadow_role(previous_role); }
    };
    // Original njAdjustDisplay projection, in 640x480 logical pixels.
    bool display_adjust(int x,int y);
    bool menu_point(unsigned client_width,unsigned client_height,int x,int y,float &u,float &v) const;
    // Physical pixels per logical UI pixel in the window, independent of scene resolution.
    float ui_pixel_density() const;
    // Replacement movies use the actual client canvas, independent of scene aspect.
    void movie_canvas();
    // Grade the selected film directly into its fitted rectangle before subtitles.
    bool draw_movie_image(const Quad &original, float display_aspect);
    // Derived host view only; PS2 camera and gameplay frustum remain source-owned.
    void world_projection(const float source[16], float output[16]) const;
    // Read-only ordinary source-effect clip transform from the same world
    // framing and current temporal shift as its subsequent draw_room call.
    bool source_effect_clip(float scale[2],float shift[2]) const;
    struct WorldFraming { float zoom=1.0f, shift_x=0.0f, shift_y=0.0f, depth_scale=1.0f; };
    struct SceneProjectionKey {
        uint64_t generation=0, camera_identity=0;
        WorldFraming framing{};
    };
    // Read-only preparation for the next clear; failure leaves sample unchanged.
    bool prepare_scene_projection(const SceneProjectionKey &key, SceneProjectionSample &sample) const;
    // Read-only admission for a candidate that has not yet been committed.
    // Unlike source_effect_clip, an active scene receipt is never pending.
    bool scene_projection_pending(const SceneProjectionSample &sample) const;
    // Accept either an unchanged pending receipt or this scene's committed receipt.
    bool source_effect_clip(const SceneProjectionSample &sample, float scale[2], float shift[2]) const;
    // Presentation-only, eased from identity at 4:3 to full strength at 16:9.
    WorldFraming world_framing(WorldFraming value);
    struct WorldFramingScope {
        QuadRenderer &renderer; WorldFraming previous; bool active=true;
        WorldFramingScope(QuadRenderer &r, WorldFraming value)
            : renderer(r), previous(r.world_framing(value)) {}
        WorldFramingScope(const WorldFramingScope &)=delete;
        WorldFramingScope &operator=(const WorldFramingScope &)=delete;
        void restore() { if(active) { renderer.world_framing(previous); active=false; } }
        ~WorldFramingScope() { restore(); }
    };
    bool expanded_view() const;
    void temporal_scene(uint64_t generation, uint64_t camera_identity);
    uint64_t motion_identity(uint64_t identity);
    struct MotionScope {
        QuadRenderer &renderer;
        uint64_t previous;
        MotionScope(QuadRenderer &r, uint64_t id) : renderer(r), previous(r.motion_identity(id)) {}
        ~MotionScope() { renderer.motion_identity(previous); }
    };
    bool texture(uint32_t width, uint32_t height, const uint8_t *rgba, size_t size);
    bool texture_slot(unsigned slot, uint32_t width, uint32_t height, const uint8_t *rgba,
                      size_t size, uint8_t address_mode = RECVX_TEXTURE_ADDRESS_CLAMP);
    bool select_texture(unsigned slot);
    bool texture_available(unsigned slot) const;
    bool supports_scene_msaa(unsigned samples) const;
    // Artwork availability depends on the uploaded image. Only the draw
    // rectangle depends on aspect: 4:3 takes the central 1440x1080 pixels.
    Quad artwork_rect(float top=0,float bottom=480) const;
    Quad hud_viewport() const;
    bool artwork_available(unsigned slot) const;
    bool release_texture(unsigned slot);
    // Publish one complete model texture range atomically; a failed upload
    // preserves all old views. Unused tail slots are released only on success.
    bool texture_batch(unsigned first, unsigned capacity, const TexturePixels *images, unsigned count);
    // Weapons begin at player_texture_capacity, even when the player uses fewer slots.
    bool player_texture_batch(const TexturePixels *images, unsigned player_count, unsigned weapon_count);
    // Immutable decoded images: caller retires the resident set when its source
    // generation changes. Shared scratch slots borrow SRVs without re-uploading.
    bool texture_batch_resident(unsigned first, unsigned capacity, const TexturePixels *images,
        unsigned count, std::shared_ptr<ResidentTextureBatch> &resident);
    bool refresh_inventory_textures(const TexturePixels *images, unsigned count,
        const ResidentTextureBatch &previous, unsigned reuse_mask, std::shared_ptr<ResidentTextureBatch> &resident);
    bool bind_resident_textures(unsigned first, unsigned capacity, const ResidentTextureBatch &resident);
    // Monitor publishes immutable model lists without touching draw scratch slots.
    bool room_model_publish(uint64_t generation, unsigned stream, const TexturePixels *images, unsigned count);
    bool room_model_bind(uint64_t generation, unsigned stream, unsigned first, unsigned capacity);
    bool room_model_texture_bind(uint64_t generation, unsigned stream, unsigned local, unsigned slot);
    // Capture/materialize real immutable resources without touching draw slots.
    // Outputs change only after a successful acquisition or upload.
    bool room_model_texture_acquire(uint64_t generation, unsigned stream, unsigned local, TextureLease &lease);
    bool texture_lease_create(const TexturePixels &image, TextureLease &lease);
    // Retain the actual immutable SRV/address binding before a scratch lane
    // is reused. No texture decode, upload, or source resource ownership.
    bool texture_binding_acquire(unsigned slot, TextureLease &lease);
    // A held GPU resource may bind after its room map retires. Callers own
    // frame admission and must drop their leases at accepted owner retirement.
    bool texture_lease_bind(const TextureLease &lease, unsigned slot);
    bool room_models_retire(uint64_t generation);
    bool texture_palette_batch(unsigned first, unsigned capacity,
                               const TexturePixels *images, unsigned count,
                               const uint32_t *words, const uint8_t *known, unsigned palette_count);
    bool palette(const uint32_t *words, const uint8_t *known, unsigned count);
    bool palette_snapshot(uint32_t *words, uint8_t *known, unsigned count) const;
    bool clear(const float color[4]);
    // Validate before any clear/history side effect; commit the receipt once.
    bool clear(const float color[4], const SceneProjectionSample &sample);
    bool draw(const Quad &quad, bool blend, bool linear);
    bool draw_rotated(const RotatedQuad &quad, bool blend, bool linear);
    bool draw_rotated_batch(const RotatedQuad *quads, unsigned count, bool blend, bool linear, bool source_alpha);
    // Narrow Title sprite contract: integer endpoints, unit texel/pixel mapping,
    // clamp + fixed-point bilinear, GS 0..128 alpha, MODULATE, ALPHA=0x44.
    // Texture input uses the reversible normalized alpha from the Title decoder.
    // depth is already converted to PS2 Z16. This is not a general GS API.
    bool draw_title(const Quad &quad, uint32_t argb, uint16_t depth, bool transparent);
    // PC-owned Unicode label: normalized UVs and straight alpha at output density.
    bool draw_ui_text(const Quad &quad, uint32_t argb, uint16_t depth);
    // Uniform njDrawPolygon rectangle: full RGB, alpha>>1 (0..127), signed
    // ALPHA=0x44 blend, GEQUAL / FB_ONLY. No texture or depth writes.
    bool draw_solid(const Quad &quad, uint32_t argb, uint16_t depth);
    // Captured njDrawPolygon2D rectangle: fractional endpoints, full RGB,
    // ceil(alpha/2), ordered composition without a second depth owner.
    bool draw_polygon_rect(const Quad &quad, uint32_t argb);
    // Small source-style filled triangle used by the PS2 save/load cursor.
    bool draw_solid_triangle(float x, float y, float width, float height,
                             bool down, uint32_t argb, uint16_t depth = 0);
    // Gameplay screen.c/njDrawPolygon2D overlay: ceil(alpha/2), full RGB,
    // signed GS blend. Native final composition bypasses room preview depth.
    bool draw_screen_fade(uint32_t argb);
    // Message njDrawPolygon2DM: raw GS alpha, RGB>>1, ceil(alpha/2),
    // fixed-point bilinear at supplied ST endpoints, signed ALPHA=0x44.
    // Overlay composition; full original OT/depth interaction remains pending.
    bool draw_message(const Quad &quad, uint32_t argb);
    // ADV scaled sprites retain GS alpha/tint semantics without unit UV mapping.
    bool draw_adv(const Quad &quad,uint32_t argb,bool transparent,bool linear);
    // Texture upload bytes may carry alpha in 0..128 or 0..255.
    // Callers select the decoded representation, independent of device state.
    enum class TextureAlphaRange { Byte128, Byte255 };
    // Exact source RGB11/3: Cd*(1-As). Native framebuffer-alpha policy remains
    // the existing alpha compositor; this does not claim GS framebuffer-A parity.
    enum class SourceBlend : uint8_t { Existing, DestinationAttenuate };
    // StatusMain walks the item OT twice. These phases use its UI depth target.
    enum class ItemAlphaPass : uint8_t { None, Depth, Color };
#ifndef RECVX_DISTRIBUTION
    // Per-device totals. The b0 counts exclude paged shadow and split OT constants.
    // Shared texture counts cover full object/item ranges and actual slot comparisons.
    struct RoomUploadCounts {
        uint64_t linear_batches=0, b0_maps=0, b0_reuses=0;
        uint64_t shared_texture_binds=0, shared_texture_scans=0;
    };
    RoomUploadCounts room_upload_counts() const;
#endif
    // Character OT callers may opt into GEQUAL128 depth writes with
    // FB_ONLY for failing alpha. Ordinary room/effect policy stays explicit.
    // Static room triangle-list boundary with row-major view-projection,
    // optional texture with explicit alpha range, diffuse tint and zero-alpha discard.
    // Blend uses native straight alpha; PS2 lighting/fog/OT parity is pending.
    // source_2d is the narrow ordinary PS2 effect strip: four NDC
    // corners, source Z16 plateau, authored filter and local alpha/depth.
    // It uses centered UI scaling without world framing or temporal/shadow ownership.
    // source_3d admits the ordinary source effect quad with authored filtering,
    // four corner colors, published per-corner fog and alpha/depth. Its captured
    // effective VP retains the shared world framing and temporal projection.
    bool draw_room(const RoomVertex *vertices, uint32_t vertex_count,
                   const uint16_t *indices, uint32_t index_count,
                   const float view_projection[16], const float color[4],
                   int texture_slot = -1, bool blend = false, bool linear = true,
                   const RoomFog *fog = nullptr, const RoomLighting *lighting = nullptr,
                   bool depth_write = true,
                   TextureAlphaRange alpha_range = TextureAlphaRange::Byte128,
                   bool additive = false, bool alpha_depth_write = false,
                   const RoomScissor *scissor = nullptr, const ScreenMaterial *screen = nullptr,
                   bool source_2d = false, bool source_3d = false,
                   SourceBlend source_blend = SourceBlend::Existing,
                   ItemAlphaPass item_alpha_pass = ItemAlphaPass::None);
    // Submission path for geometry that has already passed the room boundary
    // checks at its source-owned decode/cache boundary.  It keeps the same
    // D3D11 draw semantics while avoiding repeated per-vertex validation for
    // every actor batch in a frame.
    bool draw_room_trusted(const RoomVertex *vertices, uint32_t vertex_count,
                           const uint16_t *indices, uint32_t index_count,
                           const float view_projection[16], const float color[4],
                           int texture_slot = -1, bool blend = false, bool linear = true,
                           const RoomFog *fog = nullptr, const RoomLighting *lighting = nullptr,
                           bool depth_write = true,
                           TextureAlphaRange alpha_range = TextureAlphaRange::Byte128,
                           bool additive = false, bool alpha_depth_write = false);
    // The reached source primitive owns bucket/admission and packet bytes.
    // Main scene: begin after the sample's clear; flush after every
    // reached producer and shadow color pass, before capture/UI/presentation.
    enum class SourceDrawScope : uint8_t { OrdinaryMain, FullMain, ModelMirror, MirrorFinal };
    // Scene identity survives OT flush. Every invocation is admitted once,
    // closed once, and retained for deferred packet provenance until retirement.
    struct SourceInvocation {
        SourceDrawScope scope=SourceDrawScope::OrdinaryMain;
        uint64_t serial=0;
        uint32_t model_ordinal=0;
    };
    enum class Source2DDomain : uint8_t { OrdinaryUI, FullScene };
    struct SourcePacket {
        uint32_t bucket=0, source_bytes=0; bool deferred=false;
        uint64_t generation=0, view_serial=0, draw_serial=0;
        SourceDrawScope scope=SourceDrawScope::OrdinaryMain;
        // Complete custom njDrawPolygon2D fan; only the source OT consumer
        // admits 3/4 corners and optional texture with its source color domain.
        bool custom_2d=false;
        // Frozen by the producer and retained with each deferred command.
        Source2DDomain source_2d_domain=Source2DDomain::OrdinaryUI;
        uint32_t model_ordinal=0;
        // The effect camera is the same snapshot used to project the sprite.
        bool blast=false;
        float eye_x=0, eye_z=0;
    };
    bool begin_source_ot(const SceneProjectionSample &sample, uint64_t generation,
        uint64_t view_serial, uint64_t draw_serial,
        SourceDrawScope scope = SourceDrawScope::OrdinaryMain);
    // A model reflection follows its entire normal model, sharing the main
    // OT and sample. Ending it restores the still-open main invocation.
    // Caller serials are process-monotonic across mirror invocations; ordinals
    // are scene-local, start at1 and cannot skip or repeat.
    bool begin_source_model_mirror(const SceneProjectionSample &sample,
        uint64_t generation, uint64_t view_serial, uint64_t main_draw_serial,
        SourceDrawScope main_scope, uint64_t mirror_serial, uint32_t model_ordinal);
    bool end_source_model_mirror(uint64_t mirror_serial, uint32_t model_ordinal);
    // Ordinary final reflection joins the same OT. Full final reflection may
    // start a second OT only after the first flush and all15 H strips commit.
    // It never clears, prepares another sample, or permits reopening main.
    bool begin_source_final_mirror(const SceneProjectionSample &sample,
        uint64_t generation, uint64_t view_serial, uint64_t main_draw_serial,
        SourceDrawScope main_scope, uint64_t mirror_serial);
    bool source_invocation(SourceInvocation &invocation) const;
    bool draw_source_packet(const SourcePacket &packet,
        const RoomVertex *vertices, uint32_t vertex_count,
        const uint16_t *indices, uint32_t index_count,
        const float view_projection[16], const float color[4],
        int texture_slot = -1, bool blend = false, bool linear = true,
        const RoomFog *fog = nullptr, const RoomLighting *lighting = nullptr,
        bool depth_write = true, TextureAlphaRange alpha_range = TextureAlphaRange::Byte128,
        bool additive = false, bool alpha_depth_write = false,
        const RoomScissor *scissor = nullptr, bool source_2d = false,
        bool source_3d = false, bool trusted = false,
        SourceBlend source_blend = SourceBlend::Existing);
    bool flush_source_ot();
    // Explicit common GPU retirement; preserves held commands on owner/borrow
    // refusal. A zero generation is only for a caller without an active room.
    bool discard_source_ot(uint64_t generation = 0);
    // Failed admission remains active until explicit common retirement.
    bool source_ot_active() const;
    // The original OT uses the last selected texture for untextured packets.
    // Sample before enqueue, while the producer's GPU texture lease is bound.
    bool source_ice_texture(int texture_slot, bool ice);
    // Read-only admission for a pure queue consumer during shadow collection;
    // never authorizes a shadow replay, auxiliary target or a different sample.
    bool source_ot_matches(const SceneProjectionSample &sample, uint64_t generation,
        uint64_t view_serial, uint64_t draw_serial,
        SourceDrawScope scope = SourceDrawScope::OrdinaryMain,
        uint32_t model_ordinal = 0) const;
    bool source_ot_clip(float scale[2],float shift[2]) const;
    bool source_ot_pending() const;
    // Fitted scene in client pixels, including display adjustment. The right
    // HUD limit follows the same artwork mapping as the health warning.
    Quad state_viewport(unsigned width,unsigned height,float &hud_left) const;
    static constexpr unsigned photo_width=384,photo_height=216;
    bool begin_state_photo();
    // 0 still drawing, 1 copied, -1 unavailable.
    int poll_state_photo(uint8_t *rgba,size_t bytes);
    bool draw_state_photo(const Quad &quad,float center,float half_span,float falloff);
    bool readback(uint8_t *rgba, size_t size);
    // Concrete bhEff308/bhEff106 callers, up to 4096 ordered lines per batch.
    // Native line rasterization and
    // straight alpha approximate GS0x40; depth test on, writes off.
    bool draw_lines(const LineVertex *vertices, unsigned count,
                    const float view_projection[16], bool additive = false);
    // HWND and optional debug toggle are borrowed until renderer destruction;
    // caller owns their lifetime and pumps messages on the rendering thread.
    // The offscreen target remains readable and is copied to the back buffer.
    bool attach_window(void *hwnd, const bool *debug_fps = nullptr);
    // Called once per presentation in physical client pixels, after scene/UI
    // composition. The callback owns text/layout; the renderer only owns metrics
    // and device submission. No scene coordinates, AA or grading apply here.
    using HostOverlay = bool (*)(void *, QuadRenderer &, unsigned, unsigned, bool, double);
    void host_overlay(HostOverlay draw, void *context);
    // Present the retained output. sync_interval=1 uses the desktop vertical
    // blank; high-FPS presentation passes use 0 so DXGI does not cap them at
    // the monitor's refresh interval.
    bool present(bool &occluded, unsigned sync_interval = 1);
    // Only an idle menu owner may replace the device. All GPU slots expire.
    bool device_lost() const;
    bool recreate_menu_device();
    // One serial per attempt. QPC is zero for occlusion or an unsuccessful
    // attempt. Completion measures host Present, not display scanout.
    struct PresentStamp { uint64_t serial = 0; int64_t qpc = 0; };
    PresentStamp last_present() const;
    const char *error() const;
    bool debug_errors();

  private:
    bool texture_batch_range(unsigned first, unsigned capacity, const TexturePixels *images,
        unsigned count, unsigned gap_begin, unsigned gap_end);
    bool resident_texture_create(const TexturePixels *images, unsigned count,
        std::shared_ptr<ResidentTextureBatch> &resident,
        const ResidentTextureBatch *previous = nullptr, unsigned reuse_mask = 0);
    bool clear_scene(const float color[4], const std::shared_ptr<const SceneProjectionData> &sample);
    bool allocate_source_target(unsigned scale);
    bool resolve_color();
    bool capture_destination();
    bool blit(void *source, void *destination, unsigned width, unsigned height, unsigned filter);
    bool submit(const Quad &quad, bool blend, bool linear, int title_pass, uint32_t argb,
                uint16_t depth, bool source_polygon = false, const float *fade = nullptr);
};
} // namespace recvx
#endif
