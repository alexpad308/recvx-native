#ifndef RECVX_MONITOR_H
#define RECVX_MONITOR_H

#include "host/disc/disc.h"
#include "versions/ps2/runtime/room_resource.h"
#include "game/mercenaries.h"
#include "versions/ps2/runtime/event_runtime.h"
#include "versions/ps2/runtime/message_runtime.h"
#include "versions/ps2/runtime/model_textures.h"
#include "versions/ps2/runtime/player_weapon.h"
#include "versions/ps2/runtime/player_appearance.h"
#include "versions/ps2/runtime/inventory_resource.h"
#include "versions/ps2/runtime/inventory_types.h"
#include "versions/ps2/runtime/inventory_context_use.h"
#include "versions/ps2/runtime/item_display_resource.h"
#include "versions/ps2/runtime/gun_spark.h"
#include "versions/ps2/runtime/door_resource.h"
#include "versions/ps2/ninja/title_draw.h"
#include "versions/ps2/runtime/crane_draw_host.h"

#ifdef __cplusplus
extern "C"
{
#endif

    /* Native renderer reservation for one complete PS2 room main-texture set.
     * Rooms can exceed the original 32-slot bring-up budget; the decoded
     * resource count remains authoritative and this is only host GPU storage. */
#define RECVX_ROOM_GPU_TEXTURE_CAPACITY 128u

    typedef struct RecvxGameOverVertex { float x,y,z,u,v; uint32_t color; } RecvxGameOverVertex;
    typedef struct RecvxGameOverDraw {
        uint64_t generation; unsigned count, black;
        RecvxGameOverVertex vertices[480];
        /* Source-owned retry prompt opacity/selection; Unicode belongs to UI. */
        unsigned retry_prompt, retry_cursor, retry_selected;
        uint32_t retry_argb;
        RecvxMessageFontPolygon retry_arrow;
    } RecvxGameOverDraw;
    /* Presentation hold: while a hunter decapitation is still on screen, the
     * game-over state machine is not advanced, so the cut keeps its screen time
     * before the fade/ YOU DIED sequence. Returns 1 while the hold is active. */
    int recvx_monitor_gameover_hold(void);
    int recvx_monitor_gameover_tick(void);
    int recvx_monitor_countdown_control(void);
    int recvx_monitor_countdown_draw(RecvxMessageDrawList *draw);
    const RecvxGameOverDraw *recvx_monitor_gameover_draw(void);
    int recvx_monitor_retry_loading(void);
    int recvx_monitor_title_handoff_ready(void);
    struct RecvxTypewriterMenu;
    const RecvxRoomActorState *recvx_monitor_player_actor(void);
    struct RecvxTypewriterScreen;
    /* Borrowed modal owners. No GPU acceptance or task completion implied. */
    const struct RecvxTypewriterMenu *recvx_monitor_typewriter_menu(void);
    const struct RecvxTypewriterScreen *recvx_monitor_typewriter_screen(void);

    /* Loads the first source-audited Monitor resources synchronously. Original
     * effect initialization later reuses SYSTEM texture input as arena work;
     * this resource-only API refuses after that input retires. */
    int recvx_monitor_load_startup_resources(void);
    /* Task21 serial requests on the same room/voice/arms resource owners. */
    int recvx_monitor_sound_bank_pending(void);
    /* Request flags: room1, arms2, voice4; completion uses bank_pending. */
    int recvx_monitor_sound_request_pending(unsigned request);
    int recvx_monitor_sound_request_room(void);
    int recvx_monitor_sound_request_voice(void);
    int recvx_monitor_sound_request_arms(void);
    /* Returns 0 on rejected retirement; old borrowers remain live. */
    int recvx_monitor_attach(RecvxDisc *disc);
    int recvx_monitor_load_system_settings(void);
    int recvx_monitor_detach(void);
#define RECVX_MONITOR_TEXTURE_PLAYER_SWAP 8u
#define RECVX_MONITOR_PLAYER_TEXTURE_COUNT 256u
#define RECVX_MONITOR_WEAPON_TEXTURE_COUNT 512u

    /* A callback publishes all textures in one reserved GPU range atomically.
     * group 0 is player, group 1 is weapons, group 2 is inventory preparation,
     * group 3 reserves RECVX_ROOM_GPU_TEXTURE_CAPACITY slots for the main room.
     * group 4 is the independent pickup display texture owner.
     * group 6 is the independent sp_evt computer SYSTEM[2] texture owner.
     * group 7 is the independent Options ADV[4] texture owner.
     * Zero count releases an individual group.
     * Group 8 replaces groups 0 and 1 together. Supply a nonempty player
     * list padded with NULL to RECVX_MONITOR_PLAYER_TEXTURE_COUNT followed
     * by the weapon list (possibly empty). Retire each group as usual.
     * Return 0 on success; failed calls must preserve the previous group. */
    typedef int (*RecvxMonitorModelTextures)(void *context, unsigned group,
        const RecvxModelTexture *const *textures, unsigned count);
    typedef int (*RecvxMonitorPalette)(void *context, const uint32_t *words,
        const uint8_t *known, unsigned count);
    int recvx_monitor_bind_model_textures(RecvxMonitorModelTextures publish, void *context);
    /* One source model list per acceptance. UINT32_MAX stream retires all
     * room-generation resident model lists before CPU/raw storage is freed. */
    typedef int (*RecvxMonitorRoomModelTextures)(void *context, uint64_t generation,
        uint32_t stream, const RecvxModelTexture *textures, unsigned count);
    int recvx_monitor_bind_room_model_textures(RecvxMonitorRoomModelTextures publish, void *context);
    /* Accepted CPU list is borrowed for derived backend bindings only. */
    int recvx_monitor_room_model_textures(uint32_t stream,
        const RecvxModelTexture **textures, unsigned *count);

    /* Offscreen frame acceptance only. Window present remains PC-owned.
       NULL resource/frame requests retirement of the reserved GPU range.
       A rejection retains scalar/pose/timing and the pending sound request. */
    typedef int (*RecvxMonitorDoorPresent)(void *context,
        const RecvxDoorResource *resource, const RecvxDoorFrame *frame);
    int recvx_monitor_bind_door_present(RecvxMonitorDoorPresent present, void *context);
    int recvx_monitor_door_frame(const RecvxDoorResource **resource,
        const RecvxDoorFrame **frame);
    int recvx_monitor_bind_palette(RecvxMonitorPalette publish, void *context);
    typedef int (*RecvxMonitorRoomRestore)(void *context,
        const RecvxModelTexture *const *textures, unsigned count,
        const uint32_t *words, const uint8_t *known, unsigned palette_count);
    int recvx_monitor_bind_room_restore(RecvxMonitorRoomRestore publish, void *context);
    int recvx_monitor_restore_room_resources(void);
    int recvx_monitor_publish_palette(void);
    int recvx_monitor_prepare_inventory(void);
    int recvx_monitor_release_inventory_gpu(void);
    const RecvxInventoryResource *recvx_monitor_inventory_resource(void);
    typedef struct RecvxInventoryShutterDraw {
        float x, y, width, height, u0, v0, u1, v1;
        float color[4];
        /* Derived SpriteSet2D submission; no mutable PARTS state. */
        float pivot_x, pivot_y, angle, priority;
        unsigned sprite_attributes, submitted;
        unsigned source_center; /* Original PARTS.cen_no, for derived presentation only. */
        unsigned axe_icon;
    } RecvxInventoryShutterDraw;
    typedef struct RecvxManualPageSnapshot {
        const RecvxInventoryResource *wallpaper;
        const RecvxMessageDrawList *text;
        unsigned page, last_page, message, file;
        unsigned left_attributes,right_attributes,input_ready;
        float text_offset_x;
        /* Captured at the source text submission, before PageScroll writes. */
        float text_scroll_x;
        unsigned title_page;
        unsigned scroll;
        uint32_t tab_color, tab_attributes;
        float tab_x;
        uint64_t wallpaper_generation;
        /* Accepted per-tick source parts22b[1..4]; no retained resource pointer. */
        RecvxInventoryShutterDraw parts[4];
        unsigned texture_slots[4];
    } RecvxManualPageSnapshot;
    /* Borrowed CPU page owner; does not imply GPU publication or exit support. */
    int recvx_monitor_manual_page_snapshot(RecvxManualPageSnapshot *snapshot);
    typedef struct RecvxFileViewSnapshot {
        unsigned active, selecting, group, tag, file, collected;
        unsigned mode, phase, resource_phase, animation, input_ready;
        unsigned book_only;
        int book_angle;
        const RecvxMessageDrawList *title;
    } RecvxFileViewSnapshot;
    int recvx_monitor_file_view_snapshot(RecvxFileViewSnapshot *snapshot);
    typedef struct RecvxPickupDisplaySnapshot {
        const RecvxItemDisplayResource *resource;
        uint16_t item_id;
        float camera_z;
        uint8_t inspecting;
        uint8_t inspection_hints;
        uint8_t inspection_direction;
        unsigned texture_count;
        uint8_t active;
        uint8_t input_ready; /* Source status40 clear after opening completes. */
    } RecvxPickupDisplaySnapshot;
      /* Borrowed prepared owner. active requires pickup or inspection mode;
       * resource preparation alone must not trigger a renderer draw. */
    int recvx_monitor_pickup_display_snapshot(RecvxPickupDisplaySnapshot *snapshot);
    int recvx_monitor_inventory_room_hidden(void);
    int recvx_monitor_inventory_ui_active(void);
    enum { RECVX_INVENTORY_TABS, RECVX_INVENTORY_INSPECT, RECVX_INVENTORY_BOX };
    int recvx_monitor_inventory_controls(void);
    int recvx_monitor_event_confirm_wait(void);
    int recvx_monitor_message_input(void);
    /* Original menu atlas fields, projected as host integers; no disk overlay. */
    typedef struct RecvxInventoryMenuAtlas {
        int sx, sy, cx, cy, u1, v1, u2, v2, texid, attr;
    } RecvxInventoryMenuAtlas;
    typedef struct RecvxInventoryDrawSnapshot
    {
        uint32_t status_flags;
        RecvxInventoryShutterDraw shutters[4];
        RecvxInventoryPulseDraw window_back;
        RecvxInventoryShutterDraw label;
        RecvxInventoryShutterDraw status_parts[11]; /* Derived parts10[0..10]. */
        unsigned status_texture_slots[11];
        RecvxInventoryShutterDraw inspection_parts[4]; /* Derived parts10[11..14]. */
        unsigned inspection_part_count, inspection_texture_slots[4];
        RecvxInventoryShutterDraw fixed_icon, item_icons[10];
        unsigned fixed_icon_texture_slot, item_icon_count, item_icon_texture_slots[10];
        RecvxInventoryShutterDraw equipped_icon, quantities[40];
        unsigned equipped_icon_texture_slot, quantity_count, quantity_list_count;
        unsigned quantity_texture_slots[40];
        unsigned list_frame_count, list_frame_back_count;
        RecvxInventoryShutterDraw list_frame[24];
        unsigned list_frame_texture_slots[24];
        unsigned description_panel_count, equipment_backing_count;
        RecvxInventoryShutterDraw description_panel[32], equipment_backing[8];
        unsigned description_panel_texture_slots[32], equipment_backing_texture_slots[8];
        unsigned equipment_frame_count, standard_frame_count;
        RecvxInventoryShutterDraw equipment_frame[16], standard_frame[8];
        unsigned equipment_frame_texture_slots[16], standard_frame_texture_slots[8];
        unsigned status_border_count;
        RecvxInventoryShutterDraw status_border[48];
        unsigned status_border_texture_slots[48];
        unsigned background_part_count, navigation_part_count;
        RecvxInventoryShutterDraw background_parts[15], navigation_parts[17];
        unsigned background_texture_slots[15], navigation_texture_slots[17];
        RecvxInventoryDecorationFrame decoration;
        unsigned decoration_visible;
        unsigned player;
        unsigned health;
        RecvxInventoryPulse pulse;
        RecvxInventoryHealingPulse healing_pulse;
        RecvxInventoryPulseDraw healing_draw;
        RecvxInventoryPulseFrame pulse_frame;
        unsigned item_id;
        uint32_t packed_item;
        uint32_t equipped_item;
        uint32_t packed_items[10];
        unsigned item_slot_count;
        unsigned item_quantity;
        unsigned list_cursor;
        unsigned command_cursor, command_max;
        unsigned main_command_active, item_prompt_active;
        /* Read-only source PARTS/atlas projections; frontend does not derive styles. */
        RecvxInventoryShutterDraw main_backings[4], main_labels[4];
        unsigned combination_active;
        float command_offset_x, command_offset_y;
        unsigned command_frame_count;
        RecvxInventoryShutterDraw command_frame[32];
        unsigned command_frame_texture_slots[32];
        unsigned command_option_count;
        RecvxInventoryShutterDraw command_options[5];
        RecvxInventoryShutterDraw cursor_draws[2];
        unsigned cursor_texture_slots[2];
        unsigned cursor_visible;
        float cursor_x, cursor_y, cursor_width;
        float cursor_color[4];
        /* Zero uses the ordinary cursor, including ItemCommand's subcsr0
         * entry frame; two is published after ItemCombination shows cursor1. */
        unsigned combination_cursor_count;
        float combination_cursor_x[2], combination_cursor_y[2];
        float combination_cursor_width[2];
        float combination_cursor_color[2][4];
        unsigned box_active, box_part_count;
        RecvxInventoryShutterDraw box_parts[256];
        unsigned box_texture_slots[256];
        unsigned box_line_count;
        float box_line_y[3];
        uint32_t box_line_colors[3][2];
    } RecvxInventoryDrawSnapshot;
    int recvx_monitor_inventory_draw_snapshot(RecvxInventoryDrawSnapshot *snapshot);
    int recvx_monitor_axe(int equipped);
    int recvx_monitor_inventory_name_draws(RecvxMessageDrawList *draw);
    int recvx_monitor_inventory_fixed_item(uint32_t *item, unsigned *center);
    int recvx_monitor_inventory_shutter(unsigned *horizontal, unsigned *vertical);
    int recvx_monitor_inventory_center(unsigned center, float *x, float *y);
    enum { RECVX_MAP_DRAW_CAPACITY=128, RECVX_MAP_SPRITE_CAPACITY=24 };
    typedef struct RecvxMapDraw {
        const RecvxRoomGeometry *geometry;
        float matrix[16], color[4];
    } RecvxMapDraw;
    typedef struct RecvxMapSprite {
        float left, top, right, bottom, u0, v0, u1, v1;
        uint32_t color;
        unsigned atlas;
    } RecvxMapSprite;
    typedef struct RecvxMapFrame {
        uint64_t generation;
        float view_projection[16];
        /* A positive gauge scale identifies the focused view. */
        float gauge_scale, gauge_x, gauge_z;
        unsigned page_entry; /* MRY.AFS page identity. Zero means no map. */
        uint32_t cursor_color;
        float compass_sin, compass_cos;
        RecvxMapDraw draws[RECVX_MAP_DRAW_CAPACITY];
        RecvxMapSprite sprites[RECVX_MAP_SPRITE_CAPACITY];
        const unsigned char *rgba[2];
        unsigned width[2], height[2], count, sprite_count, visible, zoom_controls;
    } RecvxMapFrame;
    int recvx_monitor_map_tick(void);
    const RecvxMapFrame *recvx_monitor_map_frame(void);
    int recvx_monitor_inventory_tick(void);
    int recvx_monitor_last_resource_count(void);
    unsigned recvx_monitor_last_message_size(void);
    unsigned recvx_monitor_last_system_size(void);
    /* Validates the disk representation without publishing production model
     * links or O_WORK. No PS2 overlays, texture upload or complete bhInitEffect.
     * Copied inspection views live until the session detaches. */
    int recvx_monitor_validate_effect_resource(void);
    /* Host implementation of the reached bhInitEffect boundary. It realizes
     * the source-confirmed effect graph, palette banks and texture slots into
     * CPU-owned registries, then executes original arena O_WORK allocation.
     * Raw SYSTEM texture input is retired after registration; copied registry
     * views remain valid. GPU upload remains a separate renderer service. */
    int recvx_monitor_initialize_effect(void);
    unsigned recvx_monitor_effect_texture_count(void);
    int recvx_monitor_effect_texture(unsigned slot, unsigned char *rgba, size_t rgba_size,
                                     uint32_t *width, uint32_t *height);
    int recvx_monitor_effect_texture_global_index(unsigned slot, uint32_t *global_index);
    int recvx_monitor_effect_texture_address_mode(unsigned slot,
                                                  RecvxTextureAddressMode *mode);
    /* Derived ordinary-zombie blood color: alpha-weighted group17/palette0
     * texture RGB with bhEff300's neutral 0x80 material modulation. Cached
     * per system-effect generation; no source blood/actor state is changed. */
    int recvx_monitor_blood_pool_color(float rgb[3]);
    unsigned recvx_monitor_effect_animation_count(void);
    unsigned recvx_monitor_effect_2d_draws(RecvxEffect2DDraw *draws, unsigned capacity);
    /* Presentation is borrowed only by reached source BG/TRS primitives;
     * a count query remains read-only and accepts NULL. */
    unsigned recvx_monitor_effect_3d_draws(RecvxEffect3DDraw *draws, unsigned capacity,
        const RecvxEffect3DPresentation *presentation);
    /* ID353 uses the early Albinoid ef_trs pass in the main view. */
    unsigned recvx_monitor_grenade_overlays(uint32_t *colors, unsigned capacity);
    unsigned recvx_monitor_albinoid_light_draws(RecvxEffect3DDraw *draws, unsigned capacity);
    /* Existing source ef_fnc snapshots, submitted after ordinary 2D. */
    unsigned recvx_monitor_effect_custom_draws(RecvxEffect3DDraw *draws, unsigned capacity);
    const RecvxEffectInstance *recvx_monitor_lighter_effect(void);
    /* Borrow only the equipped player flame; room prop flames are excluded. */
    const RecvxEffectInstance *recvx_monitor_player_lighter_effect(void);
    /* Borrowed bhEff308 line work; renderer uses time!=0, not draw_count. */
    const RecvxGunSparkWork *recvx_monitor_gun_spark(unsigned slot);
    uint64_t recvx_monitor_effect_generation(void);
    int recvx_monitor_lighter_texture(unsigned char *rgba, size_t size,
        uint32_t *width, uint32_t *height, uint32_t *slot);
    int recvx_monitor_effect_room_texture(uint32_t stream, uint32_t slot,
                                          unsigned char *rgba, size_t rgba_size,
                                          uint32_t *width, uint32_t *height);
    const RecvxMessageDrawList *recvx_monitor_message_draws(void);
    int recvx_monitor_font_texture(unsigned slot, unsigned char *rgba, size_t size,
                                   uint32_t *width, uint32_t *height);
    /* Executes the first original Monitor initialization step with host-owned
     * O_WRK pools. */
    int recvx_monitor_initialize_object_pool(void);
    /* Advances the source-derived Monitor boundary by one host task call.
     * The sequence covers camera, player allocation, bhInitEnemy clear,
     * complete AllItemInit (ordinary startup admission) and SYSTEM.AFS request before
     * stopping at the x64 runtime parser seam. */
    int recvx_monitor_tick(void);
    /* Original task20: an empty queue is idle. The isolated entry above can
     * bootstrap startup for standalone room/door diagnostics. */
    int recvx_monitor_task_tick(void);
    /* VsyncFunc sound-pack request/read prefix; no fake bank completion. */
    int recvx_monitor_arms_sound_tick(void);
    int recvx_monitor_finish_room_new_game(void);
    const char *recvx_monitor_failure(void);
    unsigned recvx_monitor_player_workspace_bytes(void);
    int32_t recvx_monitor_player_hp(void);
    unsigned recvx_monitor_player_status(void);
    unsigned recvx_monitor_trigger_weapon(void);
    RecvxPlayerAppearance recvx_monitor_live_appearance(void);
    /* PC wardrobe choices for the three story profiles. No PS2 bit fields. */
    unsigned recvx_monitor_outfits(void);
    void recvx_monitor_set_outfits(unsigned choices);
    /* One optional PC prompt after the flight save branches or a midpoint slot load. */
    int recvx_monitor_take_midpoint_prompt(void);
    /* Owned by the caller until recvx_weapon_resource_destroy. */
    int recvx_monitor_create_unarmed(unsigned profile, RecvxWeaponResource **output,
        char *error, size_t error_size);
    /* Owned by the caller until recvx_player_resource_destroy. */
    int recvx_monitor_create_npc_appearance(RecvxPlayerAppearance appearance,
        RecvxPlayerResource **output, char *error, size_t error_size);
    RecvxStoryNpc recvx_monitor_story_npc(unsigned actor_id);
    /* Matches only the installed story double. The renderer borrows the same
     * resource and texture publication as the interactive player. */
    int recvx_monitor_cinematic_player(unsigned actor_id, unsigned *first, unsigned *count);
    char recvx_monitor_player_weapon(void);
    const RecvxPlayerResource *recvx_monitor_player_resource(void);
    int recvx_monitor_player_texture_view(unsigned model,unsigned *first,unsigned *count);
    const RecvxPlayerHairObject *recvx_monitor_player_hair(void);
    int recvx_monitor_player_body_visible(void);
    unsigned recvx_monitor_player_draw_status(void);
    const RecvxPlayerWeaponState *recvx_monitor_player_weapon_state(void);
    unsigned recvx_monitor_enemy_work_bytes(void);
    unsigned recvx_monitor_enemy_slots(void);
    unsigned recvx_monitor_item_words(void);
    int recvx_monitor_room_ready(void);
    /* Current room camera/pose/light after a completed original Game scan;
     * resource attachment alone does not imply a drawable source frame. */
    /* Number of main textures accepted by the room-generation GPU owner; zero pending. */
    unsigned recvx_monitor_room_main_texture_count(void);
    int recvx_monitor_room_frame_ready(void);
    /* Initial Load/Opening reveal waits for its first completed Game frame. */
    int recvx_monitor_room_reveal_pending(void);
    uint64_t recvx_monitor_room_generation(void);
    unsigned recvx_monitor_arrival_flags(void);
    const RecvxRoomGeometry *recvx_monitor_room_geometry(void);
    const RecvxRoomCameraView *recvx_monitor_room_camera(void);
    int recvx_monitor_sound_camera_tick(void);
    const RecvxRoomResourceView *recvx_monitor_room_resource(void);
    const RecvxRoomRuntimeView *recvx_monitor_room_runtime(void);
    /* Presentation callers consume the completed Game draw-view snapshot. */
    int recvx_monitor_object_draw_context(RecvxRoomObjectDrawContext *context);
    typedef struct RecvxMonitorPointLight {
        RecvxRoomLightView light;
        uint32_t record;
        uint8_t event;
    } RecvxMonitorPointLight;
    typedef struct RecvxLocalEmitter {
        float position[3], rgb[3], near_range, far_range;
        uint32_t record, type;
        uint8_t event, flash, linked;
    } RecvxLocalEmitter;
    typedef struct RecvxMonitorLightFrame {
        uint32_t valid, has_directional, point_count, shadow_point_count, shadow_points_excluded;
        RecvxRoomLightView directional;
        RecvxMonitorPointLight points[3], shadow_points[3];
        /* Presentation tap before the three-slot material selection. */
        uint32_t emitter_count;
        float lightning;
        RecvxLocalEmitter emitters[96];
    } RecvxMonitorLightFrame;
    /* Owned values, never pointers into room resources or scheduler locals. */
    const RecvxMonitorLightFrame *recvx_monitor_light_frame(void);
    /* One completed source Game callback's presentation values.  This is a
     * value snapshot only: room/resource owners and effect queues remain
     * borrowed through their existing generation gates. */
    typedef struct RecvxMonitorDrawViewContext {
        uint64_t view_serial;
        /* A reached bounded ordinary bhAllDrawModel invocation has one
         * process-monotonic ID, including when its pt10 effect gate is off.
         * part_flags records that gate; zero means no ordinary invocation. */
        uint64_t source_draw_serial;
        /* A full main final-loop invocation is independent of the pt10 gate. */
        uint64_t full_draw_serial;
        uint64_t generation;
        uint32_t stage, room, room_case;
        int32_t frame;
        uint32_t game_frame; /* Same completed Game clock as the Effect control pass. */
        uint32_t event_tick;
        int32_t task;
        uint32_t script_pc;
        uint8_t event_camera_active;
        uint8_t heat_enabled;
        uint8_t background_valid;
        uint8_t valid;
        /* Frozen alongside the view, never re-sampled by extra presents. */
        int32_t shoulder_hp, shoulder_max_hp, shoulder_ammo;
        float chest_joints[4][3], chest_forward[3];
        RecvxPlayerAppearance chest_appearance;
        uint8_t chest_valid;
        uint32_t shoulder_equipment; /* Equipped PIP item and ammunition flags, no quantity. */
        float shoulder_pulse;
        float shoulder_fade;
        uint8_t shoulder_health, shoulder_poisoned;
        uint8_t fire_mode_count, fire_mode_bolts;
        uint8_t shoulder_view, shoulder_aim, shoulder_hud, shoulder_unlimited;
#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)
        RecvxShoulderTrace shoulder_trace;
#endif
        RecvxRoomCameraView camera;
        /* Bounded full uses512x480/1984,2048 and camera D-prime; ordinary
         * stays640x480/2048,2048. camera.source_view is always the original
         * ordinary producer receipt, not a second full camera work owner. */
        float screen_width, screen_height;
        float aspect[2], offset[2];
        /* Same draw-phase NaView A/B, consumed at the reached H packet. */
        float depth_coefficients[2];
        int32_t movie_fog;
        RecvxRoomFogState fog;
        float shoulder_fog_reduction;
        RecvxMonitorLightFrame light;
        uint32_t background_color;
        uint32_t part_flags, game_flags, camera_flags, cut;
        uint32_t player_draw_status, player_draw_model_flags;
        int player_sleep_count;
        uint32_t special_flags, state_flags, loop_now, loop_count;
        /* 1: prepared ordinary main; 0: existing special-scope boundary. */
        uint32_t effect_prepare_scope;
        /* Frozen bounded full scope; does not widen effect_prepare_scope. */
        uint32_t full_heat_scope;
        /* Bounded pre-tail NONE TRS/BG/id20 commands under the derived full
         * projection. This does not adopt live NaView or source-clear. */
        uint32_t full_three_queue_scope;
        /* Frozen event identity for scoped presentation; cut is UINT32_MAX
         * for every event shot and cannot identify its authored camera. */
        uint32_t event_camera_number, event_camera_key;
        uint32_t model_snapshot_scope,mirror_phase;
        uint64_t mirror_serial_base,mirror_draw_serial;
        RecvxMirrorPlane mirror_plane;
        RecvxThermometerDraw thermometer;
    } RecvxMonitorDrawViewContext;

    enum { RECVX_ENEMY_HIT_COUNT=3, RECVX_ENEMY_HIT_TICKS=30 };
    typedef struct RecvxEnemyHit {
        unsigned loss, ticks;
    } RecvxEnemyHit;
    typedef struct RecvxEnemyHealth {
        uint64_t slot_generation;
        int32_t hp, peak;
        unsigned id, damage_ticks, poisoned;
        unsigned slot, dead;
        RecvxEnemyHit hits[RECVX_ENEMY_HIT_COUNT];
    } RecvxEnemyHealth;
    void recvx_monitor_enemy_hud_enabled(int enabled);
    /* Borrow only during this model submission, including main-view capture. */
    const RecvxEnemyHealth *recvx_monitor_enemy_health(const RecvxMonitorDrawViewContext *view,
        unsigned slot, unsigned id);
    /* Session presentation policy. Zero keeps source fog, positive selects
     * the returned draw copy, negative refuses the frame. */
    typedef int (*RecvxMonitorShoulderFog)(void *context, const RecvxMonitorDrawViewContext *view,
        const RecvxRoomResourceView *room, RecvxRoomFogState *fog, float *reduction);
    void recvx_monitor_set_shoulder_fog(RecvxMonitorShoulderFog policy, void *context);
    /* Capability and identity are separate: a malformed prepared identity
     * must refuse rather than re-enter legacy source producers. */
    static inline int recvx_monitor_effect_packets_prepared(const RecvxMonitorDrawViewContext *view)
    {
        return view && (view->effect_prepare_scope==1u || view->full_three_queue_scope==1u);
    }
    static inline uint64_t recvx_monitor_effect_packet_serial(const RecvxMonitorDrawViewContext *view)
    {
        if(!view)return 0;
        if(view->mirror_phase==1u && view->mirror_draw_serial &&
           (view->effect_prepare_scope==1u || view->full_three_queue_scope==1u))return view->mirror_draw_serial;
        if(view->effect_prepare_scope==1u && !view->full_heat_scope &&
           !view->full_three_queue_scope && !view->full_draw_serial)return view->source_draw_serial;
        if(!view->effect_prepare_scope && view->full_heat_scope==1u &&
           view->full_three_queue_scope==1u && !view->source_draw_serial)return view->full_draw_serial;
        return 0;
    }
    /* Derived pre-tail values for the actual full heat consumer. The live
     * screen controller remains authoritative; no pointer into it escapes. */
    typedef struct RecvxMonitorFullHeatSnapshot {
        uint64_t generation, screen_generation, view_serial, full_draw_serial;
        uint32_t full_allocated, valid;
        float depth_coefficients[2];
        RecvxScreenVertex grid[256];
    } RecvxMonitorFullHeatSnapshot;
    /* NULL until a complete Game callback publishes a same-generation view;
     * replacement/retirement revokes the snapshot with the room owner. */
    const RecvxMonitorDrawViewContext *recvx_monitor_draw_view_context(void);
    const RecvxRoomDrawVisibility *recvx_monitor_draw_visibility(const RecvxMonitorDrawViewContext *view);
    void recvx_monitor_enemy_draw_visibility(const RecvxRoomDrawVisibility *visibility,
        unsigned slot, RecvxRoomEntityState *state);
    /* First static mesh hit on this view's segment, 1 when unobstructed. */
    float recvx_monitor_shoulder_hit(const RecvxMonitorDrawViewContext *view,
        const float origin[3], const float delta[3]);
    /* Only model presenters use this call-local pre-tail borrow. It never
     * publishes a partially completed Game to ordinary consumers. */
    const RecvxMonitorDrawViewContext *recvx_monitor_model_draw_view_context(void);
    const RecvxMonitorFullHeatSnapshot *recvx_monitor_full_heat_snapshot(void);
    /* Retain a reached consumer failure until the shared GPU retirement gate. */
    int recvx_monitor_full_heat_refuse(uint64_t generation, uint64_t view_serial,
        uint64_t full_draw_serial);
    /* Derived commands only. All callbacks return zero on acceptance.
     * Texture/projection run at the original source read, never at begin.
     * Tokens are opaque host-owned leases; no source work pointer escapes.
     * Failed attempts remain held until the room/session GPU gate accepts. */
    typedef struct RecvxMonitorEffectFrameHost {
        int (*begin)(void *context, const RecvxMonitorDrawViewContext *view);
        int (*texture)(void *context, uint32_t stream, uint32_t slot, uint64_t *token);
        int (*projection)(void *context, RecvxEffect3DPresentation *presentation);
        int (*emit3d)(void *context, uint64_t token, unsigned family,
            unsigned queue, unsigned source_slot, const RecvxEffect3DDraw *draw);
        int (*emit2d)(void *context, uint64_t token, unsigned queue,
            unsigned source_slot, const RecvxEffect2DDraw *draw);
        int (*emit_crane)(void *context, uint64_t token, unsigned queue,
            unsigned source_slot, const RecvxCraneDrawPacket *draw);
        int (*finish)(void *context, int accepted);
        int (*models)(void *context, const RecvxMonitorDrawViewContext *view, unsigned phase);
        int (*mirror)(void *context, const RecvxMonitorDrawViewContext *view);
    } RecvxMonitorEffectFrameHost;
    int recvx_monitor_bind_effect_frame_host(const RecvxMonitorEffectFrameHost *host, void *context);
    int recvx_monitor_effect_frame_refuse(uint64_t generation, uint64_t draw_serial);
    const RecvxEventRuntime *recvx_monitor_event_runtime(void);
    /* Run the complete source bhInitEvent control body over live owners.
     * A rejected actor, opcode or audio service retains accepted writes/PC.
     * Room/session retirement is required before a new initialization attempt;
     * the Monitor keeps Game/Event publication closed after rejection. */
    int recvx_monitor_init_event(void);
    /* Source bhControlEvent after bhInitEvent has completed. */
    int recvx_monitor_control_event(void);
    /* Movie presentation overrides from executed source njFog/BackColor calls.
     * -1 means no Movie override; 0/1 are explicit disabled/enabled states. */
    int recvx_monitor_movie_fog(void);
    int recvx_monitor_eor_fog(void);
    const RecvxRoomFogState *recvx_monitor_published_fog(void);
    int recvx_monitor_render_background(uint32_t *color);
    int recvx_monitor_publish_background(void *context);
    /* Source-ordered Movie lifecycle with explicit unsupported branches. */
    int recvx_monitor_movie_tick(void);
    /* Narrow bhSysCallGame seam: one source loop over the attached room. */
    enum { RECVX_MONITOR_WAITING = 2 };
    int recvx_monitor_game_tick(void);
    int recvx_monitor_typewriter_tick(void);
    /* Source bhSysCallDoordemo seam.  A validated type0 door request loads
     * the target RDX entry through the existing room owner. */
    int recvx_monitor_door_tick(void);
    /* PC door controls. Manual mode accepts new input edges.
     * Automatic mode completes a door transition without
     * presenting its intermediate frames. */
    const RecvxScreenEffects *recvx_monitor_screen_effects(void);
    const RecvxEffectInstance *recvx_monitor_screen_surface(void);
    /* Draw-time source feedback; identity/generation checked, no effect tick. */
    int recvx_monitor_screen_visibility(uint64_t generation, const RecvxEffectInstance *surface, int backface);
    int recvx_monitor_screen_accept(uint64_t generation, uint64_t serial);
    void recvx_monitor_set_claire_costume_override(int costume);
    void recvx_monitor_set_player_appearance(RecvxPlayerAppearance appearance);
    /* The selected override (including original), not the resolved actor. */
    RecvxPlayerAppearance recvx_monitor_selected_appearance(void);
    enum { RECVX_PLAYER_APPEARANCE_WAITING = -1 };
    /* Main thread, before the next Game scan. Zero accepts the selection;
     * WAITING defers it until a live frame can adopt it. Other results leave
     * the current appearance intact. */
    int recvx_monitor_apply_player_appearance(RecvxPlayerAppearance appearance,
        char *error, size_t error_size);
    uint64_t recvx_monitor_player_appearance_revision(void);
#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)
    void recvx_monitor_set_aim_debug(int enabled);
    int recvx_monitor_aim_debug(void);
#endif
    void recvx_monitor_set_shoulder_output(unsigned width,unsigned height);
    void recvx_monitor_set_shoulder_view(int enabled);
    void recvx_monitor_set_auto_shoulder_swap(int enabled);
    int recvx_monitor_scope_active(void);
    int recvx_monitor_cinematic_input(void);
    int recvx_monitor_player_control_available(void);
    /* A single host sample. Only the next ordinary player scan may use it. */
    unsigned recvx_monitor_aim_weapon(void);
    unsigned recvx_monitor_raise_weapon(void);
    int recvx_monitor_damage_fire_hold(unsigned weapon,int recovering);
    void recvx_monitor_weapon_input(unsigned fire_weapon,int swap,int reload,int scope,int zoom,int turn);
    void recvx_monitor_run_mode(int toggle,int default_run,int toggle_3d,int default_run_3d,
        int held,int pressed);
    void recvx_monitor_clear_run_input(void);
    void recvx_monitor_release_shoulder_input(void);
    float recvx_monitor_inventory_offset(unsigned center,float side);
    void recvx_monitor_inventory_mouse_view(float x,float y,int moved,int click,float side);
    void recvx_monitor_inventory_mouse(float x,float y,int moved,int click);
    void recvx_monitor_inventory_wheel(int steps);
    void recvx_monitor_map_pressure(int pressure);
    void recvx_monitor_map_mouse(float x,float y,int click,int steps);
    int recvx_monitor_pointer_modal(void);
    int recvx_monitor_run_dialog(void);
    enum {
        RECVX_BATTLE_FIRST, RECVX_BATTLE_CLASSIC, RECVX_BATTLE_MODERN,
        RECVX_CARD_LEFT=26, RECVX_CARD_TOP=113, RECVX_CARD_PITCH=200,
        RECVX_CARD_WIDTH=188, RECVX_CARD_HEIGHT=254
    };
    int recvx_monitor_battle_card(void);
    int recvx_monitor_battle_view(void);
    void recvx_monitor_save_scroll(unsigned top);
    void recvx_monitor_menu_mouse(float x,float y,int moved,int click,int steps);
    void recvx_monitor_options_activity(void);
    int recvx_monitor_options_active(void);
    void recvx_monitor_shoulder_mouse(float dx,float dy);
    /* -1 disables both paths, 0 allows input, 1 skips automatically. */
    void recvx_monitor_set_door_skip_always(int enabled);
    int recvx_monitor_door_skip_always(void);
    /* Loading remains active even when a skipped cinematic produced no frame. */
    int recvx_monitor_door_active(void);
    /* Options and console use the same original type-255 departure.
     * Destination checks mode and excludes RM5500. A listed RDX can have no POS.
     * Practice begins only after the preflight and the original door request. */
    int recvx_monitor_travel_destination(unsigned index);
    unsigned recvx_monitor_travel_suggest(unsigned index, unsigned position);
    int recvx_monitor_travel_practice(void);
    /* Extra title choice survives the source fade and Opening, until cold detach. */
    void recvx_monitor_select_merc(void);
    int recvx_monitor_merc_session(void);
    int recvx_monitor_merc_select(RecvxMercMap map, RecvxMercSeat seat);
    int recvx_monitor_merc_replay(RecvxMercMap map, RecvxMercSeat seat, uint64_t seed);
    RecvxMercMap recvx_monitor_merc_map(void);
    RecvxMercFighter recvx_monitor_merc_fighter(void);
    RecvxMercView recvx_monitor_merc_view(void);
    int recvx_monitor_merc_finished(void);
    int recvx_monitor_merc_preview(uint64_t *total);
    void recvx_monitor_merc_vote(int extract);
    /* Read-only presentation. Pickup previews can inspect the current
     * bag, but never commit an inventory change or advance the run. */
    typedef enum RecvxMercHint {
        RECVX_MERC_HINT_STOPPED, RECVX_MERC_HINT_DOOR, RECVX_MERC_HINT_READY,
        RECVX_MERC_HINT_ACTIVE, RECVX_MERC_HINT_EXIT, RECVX_MERC_HINT_EXTRACTED,
        RECVX_MERC_HINT_TIMEOUT, RECVX_MERC_HINT_DEAD, RECVX_MERC_HINT_EXAMINE_EXIT,
        RECVX_MERC_HINT_EXAMINE_BONUS, RECVX_MERC_HINT_EXAMINE_TIME, RECVX_MERC_HINT_HOME_EXIT,
        RECVX_MERC_HINT_HOME_USE, RECVX_MERC_HINT_UNKNOWN,
        RECVX_MERC_HINT_FORWARD, RECVX_MERC_HINT_BACK, RECVX_MERC_HINT_PICKUP,
        RECVX_MERC_HINT_FULL, RECVX_MERC_HINT_RESCUE, RECVX_MERC_HINT_WAVE, RECVX_MERC_HINT_DISTANCE,
        RECVX_MERC_HINT_DAMAGE_WAIT,
    } RecvxMercHint;
    typedef struct RecvxMercMarker {
        float x, z;
        int visible;
    } RecvxMercMarker;
    typedef struct RecvxMercHud {
        uint64_t total;
        unsigned seconds, kills, chain, chest_seconds, target;
        unsigned best_chain, elapsed;
        uint64_t extraction;
        float radar_x, radar_z, radar_scale;
        int solo;
        RecvxMercHint hint;
        RecvxMercMarker player, enemies[RECVX_MERC_ROOM_TARGETS], pillar, chest, exit_point;
        RecvxMercMarker forward, back, drops[RECVX_MERC_ROOM_TARGETS];
        unsigned destination, room, leg, legs;
        uint64_t time_bonus, base_points, combo_bonus, rescue_bonus, seed, run_id;
        unsigned remaining_ticks, elapsed_ticks;
        unsigned chain_ticks, chest_ticks, chest_bonus, room_left, next_tier;
        unsigned rescue_ticks, rescues, rescue_layout;
        RecvxMercDrop pickup;
        RecvxMercMarker rescue;
        RecvxMercFighter contact;
        char grade[3];
        int32_t yaw;
    } RecvxMercHud;
    int recvx_monitor_merc_snapshot(RecvxMercHud *out);
    void recvx_monitor_merc_command(const char *action, char *out, size_t capacity);

    /* Host observations survive a retry's cold detach. No SAVEFILE fields. */
    typedef struct RecvxRunEvents {
        uint64_t loads, battle_starts, finishes, goals;
        int finish_ticks, contestant, goal_ticks;
        uint64_t pickups;
        unsigned pickup_id;
    } RecvxRunEvents;
    RecvxRunEvents recvx_monitor_run_events(void);
    int recvx_monitor_room_read_waiting(void);

    /* Options holds a draft only. Commit once between scans after ADV releases the room. */
    typedef struct RecvxBagSnapshot {
        uint64_t generation, appearance;
        unsigned mode, actor, costume, capacity, weapon, hard;
        uint32_t words[12];
    } RecvxBagSnapshot;
    int recvx_monitor_bag_snapshot(RecvxBagSnapshot *bag);
    /* Catalog keys are the upper half of a packed item. Zero denotes an unavailable entry. */
    unsigned recvx_bag_default(unsigned key,unsigned mode);
    unsigned recvx_bag_limit(unsigned key,unsigned mode);
    /* 1 accepted, 0 stale/invalid, 2 transient wait, -1 retained source failure. */
    int recvx_monitor_bag_apply(const RecvxBagSnapshot *expected,const uint32_t draft[12]);

    typedef struct RecvxQuickBag {
        uint64_t generation;
        unsigned mode, actor, equipped, words[12];
    } RecvxQuickBag;
    int recvx_monitor_quick_bag(RecvxQuickBag *bag);
    int recvx_monitor_quick_equip(const RecvxQuickBag *expected,unsigned slot);
    int recvx_monitor_quick_busy(void);
    /* 0 queued, -1 unavailable, -2 busy, -3 in flight, -4 invalid room,
     * position or mode. */
    int recvx_monitor_teleport_request(unsigned stage, unsigned room,
        unsigned room_case, unsigned position);
    /* Call once per frame between scheduler ticks, never from inside one.
     * Validates the destination RDX/POS before it mutates any door scalar.
     * Returns 0 idle, 1 waiting for a safe frame, 2 issued, 3 attached,
     * -1 expired, rejected before issue or stalled after issue. */
    int recvx_monitor_teleport_service(void);
    /* 0 idle, 2 queued, 3 issued, 4 attached, 5 rejected, 6 stalled. */
    int recvx_monitor_teleport_state(void);
    /* Negative request rejection code retained for the console to report. */
    int recvx_monitor_teleport_reason(void);
    /* Host presentation only: a skipped door remains black during attachment. */
    int recvx_monitor_door_blackout(void);
    int recvx_monitor_comp_event_tick(void);
    int recvx_monitor_terminal_open(void);
    void recvx_monitor_terminal_key(unsigned key);
    void recvx_monitor_terminal_clear(void);
    void recvx_monitor_auto_skip(int enabled);
    int recvx_monitor_skipping_scene(void);
    enum { RECVX_COMPUTER_MAX_DRAWS = 1024 };
    typedef struct RecvxComputerDraw {
        float x1,y1,x2,y2,u1,v1,u2,v2,priority;
        uint32_t color;
        int texture; /* -1 uniform polygon; 0..2 original computer atlas. */
        unsigned blend;
    } RecvxComputerDraw;
    /* Derived frame-local original Easy model preview; room owns all resources. */
    typedef struct RecvxComputerCharacter {
        unsigned active, record, ordinal, count;
        uint64_t generation;
        RecvxRoomResourceView resource;
        RecvxRoomObjectPose pose[256];
        RecvxRoomObjectWork work[256];
        float position[3];
        int32_t angles[3];
    } RecvxComputerCharacter;
    typedef struct RecvxComputerFrame {
        RecvxComputerCharacter character;
        RecvxComputerDraw draws[RECVX_COMPUTER_MAX_DRAWS];
        unsigned count;
        RecvxMessageDrawList message;
        /* Actual bhDispMessage call, including empty regional messages.
         * Frame-local room borrow, never a gameplay owner. */
        RecvxMessageTextOrigin caption;
        float caption_x,caption_y;
    } RecvxComputerFrame;
    int recvx_monitor_computer_frame(const RecvxComputerFrame **frame);
    enum { RECVX_OPTIONS_MAX_DRAWS = 256 };
    typedef struct RecvxOptionsDraw {
        QUAD quad;
        float priority;
        uint32_t top_color,bottom_color;
        int texture; /* -1 rectangle strip with vertical color interpolation. */
        unsigned blend,linear;
    } RecvxOptionsDraw;
    typedef struct RecvxOptionsFrame {
        RecvxOptionsDraw draws[RECVX_OPTIONS_MAX_DRAWS];
        unsigned count;
    } RecvxOptionsFrame;
    /* Synchronous borrowed frame. Empty while original ranking resources load. */
    typedef struct RecvxRankingFrame {
        RecvxOptionsFrame background;
        RecvxMessageFontPolygon glyphs[RECVX_MESSAGE_MAX_GLYPHS];
        RecvxMessageGlyph characters[RECVX_MESSAGE_MAX_GLYPHS];
        RecvxMessageTextOrigin origins[RECVX_MESSAGE_MAX_GLYPHS];
        uint32_t count,notice_start,fade_argb;
    } RecvxRankingFrame;
    /* SLPM-650.22 display order. Save and result values retain the original bits. */
    static inline int recvx_monitor_rank_letter(int rank)
    {
        switch (rank) {
        case 1:  return 'S';
        case 2:  return 'A';
        case 4:  return 'B';
        case 8:  return 'C';
        case 16: return 'D';
        case 32: return 'E';
        default: return 0;
        }
    }
    int recvx_monitor_ranking_tick(void);
    int recvx_monitor_ranking_frame(const RecvxRankingFrame **frame);
    int recvx_monitor_options_title_begin(void);
    /* Both title and gameplay borrow the same host page for one scan. */
    enum RecvxOptionsAction {
        RECVX_OPTIONS_IDLE, RECVX_OPTIONS_UP, RECVX_OPTIONS_DOWN,
        RECVX_OPTIONS_LEFT, RECVX_OPTIONS_RIGHT, RECVX_OPTIONS_CONFIRM,
        RECVX_OPTIONS_CANCEL, RECVX_OPTIONS_PREV, RECVX_OPTIONS_NEXT, RECVX_OPTIONS_PREVIEW
    };
    enum RecvxOptionsReply {
        RECVX_OPTIONS_STAY, RECVX_OPTIONS_MOVE, RECVX_OPTIONS_ACCEPT,
        RECVX_OPTIONS_BACK, RECVX_OPTIONS_LEAVE, RECVX_OPTIONS_SAVED,
        RECVX_OPTIONS_PAGE
    };
    typedef int (*RecvxOptionsPage)(void *context, int action, unsigned ok, unsigned cancel);
    void recvx_monitor_options_page(RecvxOptionsPage page, void *context);
    int recvx_monitor_options_tick(void);
    int recvx_monitor_options_frame(const RecvxOptionsFrame **frame);

#ifdef __cplusplus
}
#endif

#endif
