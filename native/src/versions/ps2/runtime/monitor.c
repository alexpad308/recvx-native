#include "versions/ps2/runtime/monitor.h"
#include "game/bit_flags.h"
#include "versions/ps2/runtime/mercenaries_route.h"
#include "versions/ps2/runtime/exit_chain.h"
#include <limits.h>
#include <float.h>
#include "versions/ps2/runtime/inventory_context_use.h"
#include "versions/ps2/runtime/system_flow.h"
#include "versions/ps2/runtime/title_media.h"
#include "versions/ps2/runtime/save_store.h"
#include "versions/ps2/runtime/save_format.h"
#include "versions/ps2/runtime/room_checkpoint.h"
#include "versions/ps2/cri/adxf.h"
#include "versions/ps2/content/baseline.h"
#include "versions/ps2/runtime/opening_host.h"
#include "versions/ps2/runtime/camera.h"
#include "versions/ps2/runtime/event_camera_clip.h"
#include "versions/ps2/runtime/effect_resource.h"
#include "versions/ps2/runtime/effect_runtime.h"
#include "versions/ps2/runtime/expand.h"
#include "versions/ps2/runtime/room_resource.h"
#include "versions/ps2/runtime/actor_graph_room_api.h"
#include "versions/ps2/runtime/actor_graph_room.h"
#include "versions/ps2/runtime/handgun_kills.h"
#include "versions/ps2/runtime/crane_draw_host.h"
#include "versions/ps2/runtime/room_catalog.h"
#include "versions/ps2/runtime/room_directory.h"
#include "versions/ps2/runtime/room_prefetch.h"
#include "versions/ps2/runtime/dc_extras.h"
#include "versions/ps2/runtime/screen_fade.h"
#include "versions/ps2/runtime/game_sound.h"
#include "versions/ps2/runtime/game_pad.h"
#include "versions/ps2/runtime/game_sound_host.h"
#include "versions/ps2/content/voice_adx.h"
#include "versions/ps2/content/adx_lifecycle.h"
#include "versions/ps2/runtime/movie_task.h"
#include "versions/ps2/runtime/background.h"
#include "versions/ps2/runtime/subtask.h"
#include "versions/ps2/runtime/system_sound.h"
#include "versions/ps2/runtime/weapon_resource.h"
#include "versions/ps2/runtime/weapon_fire.h"
#include "versions/ps2/runtime/player_resource.h"
#include "versions/ps2/runtime/player_control.h"
#include "versions/ps2/runtime/player_room_attach.h"
#include "versions/ps2/runtime/player_knife.h"
#include "versions/ps2/runtime/player_event.h"
#include "versions/ps2/runtime/player_weapon.h"
#include "versions/ps2/runtime/arms_sound_bank.h"
#include "versions/ps2/runtime/inventory_navigation.h"
#include "versions/ps2/runtime/item_tables.h"
#include "versions/ps2/runtime/inventory_types.h"
#include "versions/ps2/runtime/inventory_combine.h"
#include "versions/ps2/runtime/item_display_resource.h"
#include "versions/ps2/runtime/typewriter_screen.h"
#include "versions/ps2/runtime/door_resource.h"
#include "versions/ps2/runtime/door_request.h"
#include "versions/ps2/input/pad.h"
#ifdef RECVX_MOVIE_DECODER
#include "versions/ps2/content/movie_runtime.h"
#endif
#include "host/memory/arena.h"
#include "host/audio/output_settings.h"
#include "platform/pc/modern/input/vibration.h"
#include "versions/ps2/runtime/title_state_host.h"
#include <stdio.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <math.h>

extern unsigned char *bhGetFreeMemory(int size, int alignment);

static int monitor_effect_parent(void *context,uint64_t generation,
    const RecvxEffectInstance *instance,unsigned matrix_read,uint32_t *flags,float matrix[16]);
static unsigned monitor_u32(const unsigned char *p);
static int sp_destroy(int retire_work, int reset_flags);
static void monitor_map_retire(void);
static int sp_room_retire(void);
static int sp_room_retirement_ready(void);
static int options_cold_retire(void);
static int options_font_texture(unsigned slot,unsigned char *rgba,size_t size,uint32_t *width,uint32_t *height);
static int monitor_range(unsigned total, unsigned off, unsigned bytes);
static int monitor_load_native_slot(unsigned slot);
static void monitor_door_pending_destroy(void);
static RecvxGameSoundContext game_sound_context;
/* PS2's SpqFileReadRequestFlag is one SYS-owned serial request identity.  The
 * room/voice/arms/door payload owners below retain their own bytes, but admission,
 * ordering and terminal refusal belong to this monitor owner. */
typedef struct RecvxMonitorSoundBankOwner {
    unsigned active, kind, phase, admitted;
    unsigned stage, room, player, weapon, key, source_flags;
    uint64_t generation;
    RecvxDisc *disc;
    int result;
} RecvxMonitorSoundBankOwner;
enum {
    RECVX_MONITOR_SOUND_NONE = 0,
    RECVX_MONITOR_SOUND_ROOM = 1,
    RECVX_MONITOR_SOUND_VOICE = 2,
    RECVX_MONITOR_SOUND_ARMS = 3,
    RECVX_MONITOR_SOUND_DOOR = 4,
    RECVX_MONITOR_SOUND_REQUESTED = 1,
    RECVX_MONITOR_SOUND_ADVANCING = 2,
    RECVX_MONITOR_SOUND_COMPLETE = 3,
    RECVX_MONITOR_SOUND_FAILED = 4
};
static RecvxMonitorSoundBankOwner sound_bank_owner;
static RecvxPlayerKnifeWork player_knife_work;
static RecvxRoomPrefetch *room_prefetch;
static RecvxRoomDemand *room_demand;
static unsigned room_demand_entry;
/* Immutable resource operand for one case0 request; SYS remains scheduler owner. */
static struct {
    unsigned stage, room, room_case, entry, compressed;
    RecvxDisc *disc;
    uint64_t departure_generation;
    const char *name; /* Static catalog string, no arena borrow. */
    unsigned char *checkpoint;
    unsigned valid;
} room_request_operand;
/* Checked delayed equivalent of kind2 case0's memp=mempb. This is only a
 * resource operand; SYS mn_md/mn_stack remain the sole scheduler. */
static struct {
    unsigned valid, stage, room, room_case;
    uint64_t departure_generation;
    unsigned char *checkpoint;
} door_arena_request;
static int door_room_load_pending;
static unsigned door_room_load_stage, door_room_load_room;
static unsigned door_room_sound_key; /* Accepted derived request, not a second sound case. */
/* Demand/read/expand failures are source partial writes, not transient tick
 * errors. Bind the refusal to the same immutable request identity so the
 * queue cannot silently replay it after monitor_failure is cleared. */
static struct {
    unsigned stage, room, room_case, entry;
    uint64_t departure_generation;
    const char *reason;
} room_request_rejection;
static int monitor_room_request_rejected(void);
static void monitor_room_request_reject(const char *reason);
static int monitor_room_request_resolve(unsigned *bytes);
static int monitor_room_request_preflight(void);
static int monitor_room_demand_request(void);
/* Source system.c static unsigned char VibWait: zero initialized, no reset
 * on room requests. Preserve byte wrap even while a file remains busy. */
static unsigned char monitor_room_vibration_wait;
static int monitor_room_demand_expand(void);
static int monitor_room_demand_status(void);
static void monitor_room_demand_cancel(void);

static const char *monitor_failure;
typedef struct MonitorInventoryFailure {
    unsigned active;
    unsigned stage, room;
    uint64_t generation;
    uint32_t mode;
    const char *reason;
} MonitorInventoryFailure;
static MonitorInventoryFailure inventory_failure;
static void monitor_inventory_failure_clear(void)
{
    memset(&inventory_failure, 0, sizeof(inventory_failure));
}
static int monitor_inventory_failure_candidate(void);
static void monitor_inventory_failure_latch(const char *reason);

/* Admission receipt only: SYS/room/actor owners retain every accepted write.
 * This survives borrower/demand retirement inside the same initializer. */
static struct {
    unsigned incomplete, stage, room, room_case, entry;
    uint64_t departure_generation;
    const char *step, *failure; /* Static diagnostics, no resource borrows. */
} room_initializer_prefix;

static int monitor_room_initializer_ready(void)
{
    if (!room_initializer_prefix.incomplete) return 1;
    monitor_failure = room_initializer_prefix.failure ? room_initializer_prefix.failure :
        "Monitor room initializer retained prefix; session retirement required";
    return 0;
}

static void monitor_room_initializer_refuse(void)
{
    if (!monitor_failure)
        monitor_failure = "Monitor room initializer service required";
    if (!room_initializer_prefix.failure) {
        room_initializer_prefix.failure = monitor_failure;
        fprintf(stderr, "Monitor boundary=room.initializer-prefix caller=bhInitReadRDT "
            "target=%u/%u/%u entry=%u departure_generation=%llu mode=0x%08x "
            "step=%s reason=%s partial_writes=retained replay=refused retirement=session\n",
            room_initializer_prefix.stage, room_initializer_prefix.room,
            room_initializer_prefix.room_case, room_initializer_prefix.entry,
            (unsigned long long)room_initializer_prefix.departure_generation,
            sys ? sys->mn_md : 0u, room_initializer_prefix.step, monitor_failure);
    }
}

static void monitor_room_initializer_retire(void)
{
    memset(&room_initializer_prefix, 0, sizeof(room_initializer_prefix));
}

static int monitor_native_system_valid(const unsigned char *config)
{
    const int x=(int)(signed char)config[13],y=(int)(signed char)config[14];
    const unsigned sound=(unsigned)config[8]|((unsigned)config[9]<<8)|
        ((unsigned)config[10]<<16)|((unsigned)config[11]<<24);
    return recvx_ps2_config_payload_valid(config,RECVX_PS2_CONFIG_PAYLOAD_SIZE) &&
       config[12]<3u && config[15]<=1u && x>= -10 && x<=10 && y>= -10 && y<=10 && sound<=1u;
}
static int monitor_apply_native_system(const unsigned char *config)
{
    if(!monitor_native_system_valid(config) || recvx_pcm_sound_mode_set((int)config[8]))return 0;
    memcpy(&sys->ssd_ver, config + 0x00, sizeof(sys->ssd_ver));
    memcpy(&sys->ssd_flg, config + 0x04, sizeof(sys->ssd_flg));
    memcpy(&sys->ssd_reserve, config + 0x08, sizeof(sys->ssd_reserve));
    sys->keytype = (char)config[0x0c];
    sys->adjust_x = (char)config[0x0d];
    sys->adjust_y = (char)config[0x0e];
    sys->vibration = (char)config[0x0f];
    memcpy(sys->best_tm, config + 0x10, sizeof(sys->best_tm));
    fprintf(stderr, "Monitor title native system load accepted: ssd_ver=%u ssd_flg=0x%08x keytype=%d adjust=%d,%d vibration=%d owner=save_store\n",
            sys->ssd_ver, sys->ssd_flg, (int)sys->keytype, (int)sys->adjust_x,
            (int)sys->adjust_y, (int)sys->vibration);
    return 1;
}

int recvx_monitor_load_system_settings(void)
{
    unsigned char config[RECVX_PS2_CONFIG_PAYLOAD_SIZE]={0};
    const int result=recvx_save_store_read_system_optional(config,sizeof(config));
    if(result==2)return 1;
    if(result || !monitor_apply_native_system(config)) {
        monitor_failure="Native system settings malformed or delivery failed";return 0;
    }
    return 1;
}

static int monitor_set_fade(void *context, uint32_t argb, unsigned duration)
{
    (void)context;
    if (!sys) return -1;
    bhSetScreenFade(argb, (float)duration);
    return 0;
}

static int monitor_event_adx_play_flag(void *context,unsigned slot,unsigned *flag)
{
    (void)context;
    return recvx_adx_runtime_play_flag(slot,flag);
}

static int monitor_event_voice_snapshot(void *context, RecvxVoiceRuntimeSnapshot *snapshot)
{
    (void)context;
    return recvx_voice_runtime_snapshot(snapshot);
}

static int monitor_event_midi_slot_set(void *context, unsigned object_slots,
                                       unsigned event_slots)
{
    (void)context;
    if (object_slots > UCHAR_MAX || event_slots > UCHAR_MAX) return -1;
    const int result = CustomMidiSlotDef((int)object_slots, (int)event_slots);
    /* sdfunc.c writes the default partition before returning 1. The event
     * caller continues in both cases. Do not retry or reset live voices. */
    if (result == 1 && MaxSlotObjectSe == 1 && MaxSlotEventSe == 4) {
        fprintf(stderr, "Event MIDI fallback: room=%d/%d/%d frame=%d requested=%u/%u applied=%d/%d owner=CustomMidiSlotDef\n",
            sys->stg_no, sys->rom_no, sys->rcase, sys->eor_ct, object_slots, event_slots,
            MaxSlotObjectSe, MaxSlotEventSe);
        return 0;
    }
    return result;
}

static uint64_t room_resource_generation; /* Borrowed before initial Event publication. */
/* One request per live Monitor session. Practice survives later rejected
 * requests. Only a fresh session or Battle re-selection starts a clean run. */
static struct {
    unsigned state, stage, room, room_case, position, index, frames;
    uint64_t generation;
    int mode, reason;
} monitor_teleport;
static int monitor_travel_practice;
static int merc_title_session;
static RecvxMercRoute merc_route;
static int merc_title_loadout(void);
static unsigned merc_title_examine(void);
static unsigned merc_pending;
static uint32_t merc_door_index = UINT32_MAX;
static void merc_practice_complete(unsigned passes);
static void merc_practice_depart(void);
static void merc_practice_retire(void)
{
    recvx_merc_route_retire(&merc_route, merc_route.game.run.run_id);
    merc_pending = 0;
    merc_door_index = UINT32_MAX;
}
static RecvxRunEvents run_events;
RecvxRunEvents recvx_monitor_run_events(void) { return run_events; }
int recvx_monitor_room_read_waiting(void) { return recvx_room_demand_waiting(room_demand); }
static uint64_t quick_generation;
int recvx_monitor_quick_busy(void) { return quick_generation!=0; }
static int monitor_event_register_object_se(void *context, int object_number,
                                           const float position[3],
                                           int sound_number, int priority)
{
    recvx_game_sound_object_context(context,room_resource_generation);
    return recvx_game_sound_register_object_source(context, object_number, position, sound_number, priority);
}

static RecvxDisc *source;
static int resource_count;
static unsigned message_size;
static unsigned system_size;
static unsigned char *message_data;
static unsigned char *system_data;
/* SYSTEM transport extent survives until cold retirement. Once original
 * O_WORK reuses its texture bytes, only copied registry/manifest views live. */
static struct {
    unsigned char *begin, *end;
    unsigned input_retired, attempted, models_attempted;
} effect_arena;
/* Request transport only: no second startup phase/state machine. ADXF is
 * pumped by recvx_title_state_service_files, never by a status query. */
static ADXF startup_read_handle;
static unsigned char *startup_read_data;
static size_t startup_read_bytes;
static unsigned startup_read_kind;
/* Byte transport/accepted-prefix receipt, never a second mode controller. */
static struct {
    RecvxDisc *disc;
    RecvxRange range;
    uint64_t generation;
    unsigned selector, begun, completed, initialized;
    const char *failure;
} startup_owner;
static int monitor_startup_reject(const char *reason);
static int monitor_startup_matches(void);
static void monitor_startup_cancel(void)
{
    if (startup_read_handle) {
        ADXF_Stop(startup_read_handle);
        ADXF_Close(startup_read_handle);
        startup_read_handle = NULL;
    }
    startup_read_data = NULL;
    startup_read_bytes = 0;
    startup_read_kind = 0;
    memset(&startup_owner, 0, sizeof(startup_owner));
    if (sys) {
        sys->mes_ip = sys->mes_sp = NULL;
        sys->doordp = NULL;
        sys->now_load_display = 0;
    }
}

static int object_pool_initialized;
static int effect_resource_validated;
static int effect_initialized;
static RecvxEffectRuntimeManifest effect_manifest;
static RecvxEffectInstancePool effect_instances;
static RecvxWeatherState *weather_state;
static RecvxScreenEffects screen_effects;
static RecvxWeaponFireState *weapon_fire_state;
static RecvxGunSparkPool gun_sparks;

__declspec(align(16)) static RecvxEffectObjectGraph effect_objects;
static RecvxEffectPaletteBankSnapshot effect_palettes;
/* Normal room EOR owns the source effect palette independently from the
 * inventory backup page. Inventory mode temporarily publishes its own owner. */
static RecvxInventoryPalettes source_palettes;
/* Dynamic room palettes are source-owned, but publication must remain tied to
 * the accepted room generation. A failed GPU palette upload keeps this dirty
 * latch set; retirement clears it only after the owner is released. */
static uint64_t source_palette_generation;
static uint64_t source_palette_published_generation;
static int source_palette_publish_pending;
static RecvxInventoryPalettes inventory_palettes;
static unsigned inventory_texture_count;
typedef struct {float x,y;} RecvxFilePoint2;
typedef union {uint32_t color;struct {uint16_t u,v;} tex;} RecvxFilePackedColor;
typedef struct { float a,r,g,b; } RecvxFileColor;
typedef struct { void *texaddr; uint32_t attr; } RecvxFileTexName;
typedef struct { RecvxFileTexName *textures; int nbTexture; } RecvxFileTexList;
#include "file_view_types.inc"
_Static_assert(sizeof(RecvxPulseWork)==0x120,"PS2 pointer-free PULSE_WORK size");
_Static_assert(offsetof(RecvxPulseWork,pulseflg)==0x114,"PS2 pulse flag offset");

/* Source ItemCombination static locals; cursor PARTS/atlas live separately. */
typedef struct MonitorCursorAnimation {
    float delta[2];
    uint8_t steps, delay, result;
} MonitorCursorAnimation;
_Static_assert(sizeof(RecvxFilePart)==0x30,"PS2 pointer-free PARTS size");
_Static_assert(offsetof(RecvxFilePart,anim)==0x0f,"PS2 PARTS signed animation offset");

/* Independent projection of S_WORK (PS2 size 0xd8); never a disk overlay.
 * Source globals start in BSS. pip is rebound by bhInitEvent. */
typedef struct MonitorInventoryWork {
    uint16_t subscreenmode, taskloop;
    uint16_t mode, maincsr, listcsr;
    uint16_t itemid;
    uint16_t cmbitm;
    const uint32_t *gb; /* Source quantity-table cursor, never a guest address. */
    uint32_t statusflg;
    uint8_t flgtest, flgchk;
    uint8_t status_initialized;
    float cursor_brightness;
    unsigned cursor_colorcount, cursor_rising;
    RecvxInventoryDecoration decoration;
    RecvxInventoryDecorationFrame decoration_frame;
    RecvxInventoryPulseDraw window_back; /* Derived per-tick submission, never control. */
    RecvxPulseWork pulse_work; /* Complete original work; snapshots are derived. */
    RecvxInventoryPulseDraw healing_draw;
    RecvxInventoryPulseFrame pulse_frame;
    uint8_t testmode, sprflg;
    uint8_t health, previous_health;
    int16_t open1, open2;
    float clip[2][2];
    uint16_t listcsr_0, listcsr_2;
    uint16_t sakai;
    uint8_t wait, flag, dnum, dflg, keywait, boxwait;
    int8_t number; /* Source char: ItemBox scroll uses -19 and +19. */
    int16_t ips1, ipsdisp; /* Source signed shorts: scrolling wraps after subtraction. */
    unsigned int *bxp; /* Borrowed SYS.itm slice; never a separate inventory. */
    uint8_t box_border_color, box_border_falling, box_border_tick;
    unsigned box_border_count;
    float box_border_y[3];
    uint32_t box_border_colors[3][2];
    uint16_t subcsr, wn, wn_num, mesid;
    int16_t inspect_at_angle, actioncount;
    uint16_t inspect_slot;
    uint8_t inspect_action_flags[3];
    uint8_t wait_, number_, flag_; /* Original command motion, separate from MainCommand. */
    uint16_t combine_first_slot;
    uint16_t combine_first_screen;
    MonitorCursorAnimation combine_animation;
    unsigned char *subp;
    unsigned int *pip;
    NJS_SCREEN screen;
    struct {void *textures; int nbTexture;} subtx_list;
    void *subtx[5];
    unsigned char *ssp, *sspb;
    /* Host input for one status scan, independent of inventory contents. */
    float pointer_x, pointer_y, pointer_side;
    int pointer_moved, pointer_click, pointer_wheel;
    int inspect_pointer_valid;
    int inspect_pitch,inspect_yaw;
    int inspect_mouse_turn;
    unsigned pointer_pickup;
} MonitorInventoryWork;
static MonitorInventoryWork inventory_work;
static float inventory_model_depth[4]; /* Borrow StatusDepthInit until the status task closes. */
static int fv_MultiWindowBack(const MonitorInventoryWork *st,RecvxInventoryPulseDraw *draw);
static int monitor_inventory_background_navigation_snapshot(RecvxInventoryDrawSnapshot *snapshot);
static void fv_BgColorInit(void);
static void monitor_inventory_pulse_snapshot(RecvxInventoryPulse *pulse,
    RecvxInventoryHealingPulse *healing);
static int file_use_pulse_init(MonitorInventoryWork *st);
static int monitor_inventory_read_status(void);

/* Derived admission/view only: ItemCommand.testmode and ItemCombination.subcsr
 * are the sole production lifecycle, including case5 message retirement. */
static int monitor_inventory_combining(void) {
    return inventory_work.mode==4u && inventory_work.testmode==2u &&
        inventory_work.subcsr!=4u;
}

/* FV_WORK is an x64 runtime object; original disk/source size is 0xd0.
 * All pointer fields refer to native owners, never PS2 address overlays. */
static FV_WORK fvwork;
/* One source menu-center/atlas owner shared by ordinary and FILE callers.
 * Definitions and source initializers are emitted in file_view.inc. */
static float cen_pos[12][6], cen_pos99[12][6];
static RecvxFilePart parts_09b[8];
static RecvxInventoryMenuAtlas parts_15[8];
static RecvxInventoryMenuAtlas parts_00[8], parts_11[4], parts_12[4], parts_13[4];
static RecvxFilePart parts_00b[24], parts_01b[24];
static RecvxInventoryMenuAtlas parts_08[4], parts_19[32], parts_10[20], parts_14[24];
static RecvxFilePart parts_08b[8], parts_10b[24], parts_06b[24];
static unsigned char cnt;
static void fv_AllItemInit(void);
static void fv_CenterPositionInit(void);
static void fv_StatusCancel(MonitorInventoryWork *st);
static void monitor_inventory_motion_init(void);
static int monitor_inventory_part_snapshot(const RecvxFilePart *part,
    const RecvxInventoryMenuAtlas *atlas,unsigned extent,float offset_x,float offset_y,
    RecvxInventoryShutterDraw *draw);
static int monitor_inventory_status_border_snapshot(RecvxInventoryDrawSnapshot *snapshot);
static int monitor_inventory_fixed_frames_snapshot(RecvxInventoryDrawSnapshot *snapshot);
static int monitor_inventory_panel_backings_snapshot(RecvxInventoryDrawSnapshot *snapshot);
static int monitor_inventory_list_frame_snapshot(RecvxInventoryDrawSnapshot *snapshot);
static int monitor_inventory_item_icons_snapshot(RecvxInventoryDrawSnapshot *snapshot);
static int monitor_inventory_quantity_arms_snapshot(RecvxInventoryDrawSnapshot *snapshot);
static int monitor_inventory_cursors_snapshot(RecvxInventoryDrawSnapshot *snapshot);
static int monitor_inventory_inspection_hints_snapshot(RecvxInventoryDrawSnapshot *snapshot);
static int monitor_inventory_command_frame_snapshot(RecvxInventoryDrawSnapshot *snapshot);
static int monitor_box_snapshot(RecvxInventoryDrawSnapshot *snapshot);
static RecvxMessageDrawList inventory_name_draws;
static RecvxMessageFontStyle inventory_name_style;
static uint64_t inventory_name_generation;
static int inventory_name_ready;
static int monitor_file_tick(void);
static int monitor_file_page_snapshot(RecvxManualPageSnapshot *snapshot);
static int monitor_file_parts_tick(void);

static RecvxEffectTextureSlot effect_slots[RECVX_EFFECT_RUNTIME_MAX_SLOTS];
static RecvxTextureRegistry *texture_registry;
static RecvxTextureRegistryList *system_texture_registrations;
static unsigned system_registration_attempted;
static unsigned effect_slot_count;
static unsigned effect_animation_count;
static RecvxMessageDrawList message_draws;
static int monitor_player_boundary;
static char player_frame_failure[256];
static unsigned axe_pickup;
static uint16_t player_interaction_item_id; /* Source SYS sb_id owner. */
static RecvxItemDisplayResource *pickup_display_resource;
static uint16_t pickup_display_id;
static unsigned pickup_display_gpu_count;
/* One SITEM arena and SYS sb_* transport view. Raw data and source O_WORK
 * borrow the title allocation; decoded pose/geometry belong to the resource. */
/* PS2 requests0x20000. Current mounted US item packages require277728 bytes
 * including O_WORK; use a bounded host capacity, not an original-size claim. */
#define ITEM_DISPLAY_ARENA_BYTES 0x80000u
_Static_assert(sizeof(RecvxRoomObjectWork)==80u,"PS2 display O_WORK size");
typedef struct ItemDisplayLoadWork {
    uint32_t flags;
    uint16_t item_id,resource_id,read_id;
    size_t keep,read_offset,read_size;
    unsigned char *arena,*bytes;
    const unsigned char *read_model,*read_texture,*model,*texture;
    RecvxRange range;
    ADXF handle;
    RecvxDisc *disc;
    uint64_t generation,serial;
    size_t read_capacity;
    unsigned read_disc;
    unsigned char wait;
    int failure;
} ItemDisplayLoadWork;
static ItemDisplayLoadWork item_display_load;
static uint64_t item_display_load_serial;
static void item_load_reset(void);
static int item_load_retire(void);
static int item_load_textures_retire(void);
static void fv_StatusDepthInit(void);
static void fv_ItemArenaInit(MonitorInventoryWork *st,ItemDisplayLoadWork *load);
static void fv_ItemArenaReset(MonitorInventoryWork *st,ItemDisplayLoadWork *load);
static unsigned char *fv_bhKeepObjWork(void *owner,unsigned object_count,
    unsigned char *sp,void (*publish)(void *,unsigned char *));
/* Complete bhInitEffect executes in the actual actor source family. */
static int monitor_effect_model_size(void *context,const unsigned char *dp,int *size);
static int monitor_effect_model_publish(void *context,unsigned effect,const unsigned char *dp,int size);
static int monitor_effect_keep_work(void *context,unsigned effect);
static int monitor_item_load_tick(uint32_t *mode);
static unsigned inspection_transition;
static int player_initialized;
static int player_startup_attempted;
static unsigned char *player_workspace[11];
#pragma warning(push)
#pragma warning(disable:4244)
#include "screen_player.inc"
#pragma warning(pop)
static unsigned player_workspace_bytes;
static int32_t player_hp;
static unsigned player_stflg;
static char player_weapon;
static int player_sleep_tail; /* system.c pl_sleep_cnt, written by bhInitModelSet. */
static int32_t event_hand_change_saved_weapon; /* Original bhEtask[1].wpnr_no BSS. */
/* Derived borrow of the graph source pool, never a second gameplay owner. */
static RecvxActorGraphRoomOwner *enemy_work_owner;
static unsigned char *enemy_work;
static unsigned enemy_work_bytes;
static unsigned enemy_slot_count;
static unsigned item_initialized_words;

static unsigned monitor_phase;
/* Only reentrancy is host-owned; all gameplay queue state lives in SYS. */
static unsigned monitor_dispatching;
/* Failed source request prefixes retire only with the cold queue session. */
static const char *subtask_failure;
static uint32_t monitor_pending_word(void)
{
    return (uint32_t)sys->mn_mode0 | ((uint32_t)sys->mn_mode1 << 8) |
        ((uint32_t)sys->mn_mode2 << 16) | ((uint32_t)sys->mn_mode3 << 24);
}
/* All bhCheckSubTask/door/event producers publish through the live SYS
 * pending word. bhSysCallMonitor's generated queue-begin owns the only
 * pending->mn_stack transition; callers must not maintain a second FIFO. */
static int monitor_queue_publish(uint32_t word, const char *caller)
{
    if (!sys || !word || sys->mn_setct < 0 || sys->mn_setct >= 8 ||
        monitor_pending_word() != 0u) {
        monitor_failure = "Monitor pending queue owner occupied or malformed";
        fprintf(stderr,
            "Monitor boundary=queue.publish caller=%s word=0x%08x pending=0x%08x "
            "count=%d active=0x%08x partial_writes=retained replay=refused\n",
            caller ? caller : "unknown", word, sys ? monitor_pending_word() : 0u,
            sys ? sys->mn_setct : -1, sys ? sys->mn_md : 0u);
        return 0;
    }
    sys->mn_mode0 = (unsigned char)(word & 0xffu);
    sys->mn_mode1 = (unsigned char)((word >> 8) & 0xffu);
    sys->mn_mode2 = (unsigned char)((word >> 16) & 0xffu);
    sys->mn_mode3 = (unsigned char)((word >> 24) & 0xffu);
    return 1;
}
static void monitor_queue_reset(void)
{
    monitor_dispatching=0;
    subtask_failure=NULL;
    monitor_inventory_failure_clear();
    /* Cold attach/detach is the only retirement for the shared source
     * request. Room/bank/Stop paths must leave a failed prefix intact. */
    memset(&sound_bank_owner, 0, sizeof(sound_bank_owner));
    memset(&door_arena_request, 0, sizeof(door_arena_request));
    /* Cold attach/detach retires the request and its dispatch selector together.
     * A fresh saved-room load must not inherit a departed door transaction. */
    door_room_load_pending = 0;
    door_room_load_stage = door_room_load_room = 0;
    door_room_sound_key = 0;
    if(sys) {
        sys->mn_md=0;sys->mn_setct=0;
        sys->sdm_flg=0;sys->sdm_mode=0;
        memset(sys->mn_stack,0,sizeof(sys->mn_stack));
    }
}
/* Resource lifetime guard includes requests not yet dispatched. This is not
 * the source mn_md gate used by gameplay callers. Corrupt counts reject. */
static int monitor_item_read_pending(void)
{
    if(!sys || sys->mn_setct<0 || sys->mn_setct>8)return 1;
    if((sys->mn_md&255u)==6u || sys->mn_mode0==6u)return 1;
    for(int i=0;i<sys->mn_setct;++i)
        if((sys->mn_stack[i]&255u)==6u)return 1;
    return 0;
}
static unsigned char *queued_weapon_data;
static size_t queued_weapon_capacity;
static unsigned queued_weapon_size, queued_weapon_entry;
static ADXF queued_weapon_handle;
static RecvxDisc *queued_weapon_disc;
static uint64_t queued_weapon_generation;
static unsigned queued_weapon_player, queued_weapon_number, queued_weapon_selector;
static int queued_weapon_failure;
static const char *queued_weapon_reason;
static void monitor_weapon_read_cancel(void);
static int monitor_weapon_cold_retire(void);
static RecvxWeaponResource *queued_weapon_host;
/* Borrowed identity only: permits a rejected sound request to retry without
 * replacing the already accepted weapon/GPU owner a second time. */
static const RecvxWeaponResource *queued_weapon_installed;
enum { MONITOR_TITLE_RETURN_COPY_BYTES = RECVX_PDM_SAVE_BYTES };
typedef struct MonitorTitleReturnOwner {
    unsigned char *pdm_dp;
    unsigned char *pdm_pd;
    unsigned entry, selector;
    int pdm_no;
    size_t read_size, capacity;
    uint64_t generation;
    RecvxDisc *disc;
    ADXF handle;
    const char *failure;
    int active, attempted, placed;
} MonitorTitleReturnOwner;
static MonitorTitleReturnOwner title_return_owner;
static int title_return_data_loaded;
static int native_load_requested;
static int native_load_applied;
/* The source clears ss_flg 0x200 before FinishRoom. Retain the initial
 * placement operand only until that consumer, never across later doors. */
static int monitor_saved_start(void)
{
    return native_load_requested || (title_return_owner.active && !title_return_owner.placed);
}
static unsigned native_load_sound_key, native_load_sound_valid;
static RecvxEnemyShotSource native_load_enemy_shot;
static void monitor_checkpoint_room_digest(const uint8_t *data, char digest[65]);
static struct {
    uint8_t candidate[RECVX_ROOM_CHECKPOINT_BYTES];
    uint8_t certified[RECVX_ROOM_CHECKPOINT_BYTES];
    uint64_t candidate_generation, certified_generation, restored_generation, serial;
    unsigned loading, load_room_checked, rejected, rejection_reported;
} room_checkpoint;
/* Session resets retire blobs, while this process-wide sequence stays monotonic. */
static uint64_t room_checkpoint_serial;
static void monitor_checkpoint_reset(void);
static void monitor_checkpoint_prepare(void);
static int monitor_checkpoint_accept_room(void);
static int typewriter_active;
static int typewriter_committed;
static unsigned typewriter_tasks_before;
static int typewriter_load_mode;
static unsigned typewriter_suppressed_before;
static RecvxTypewriterMenu typewriter_menu;
enum MenuMouseOwner { MouseNone,MouseSave,MouseRetry,MouseRank,MouseComputer,MouseDialog,MouseBattle };
static struct {
    enum MenuMouseOwner owner;
    int x,y,click,wheel;
    unsigned save_top_plus_one;
} menu_mouse;
/* RM5500 owns the two original perspectives. The PC overlay only distinguishes
 * the two control schemes that both enter SyukanModeSet(1). */
enum BattleConfirmation { BattleBrowsing, BattleQueued, BattleCommitted };
/* Keep published view IDs (including ranking) independent of card order. */
static const int battle_modes[]={RECVX_BATTLE_CLASSIC,RECVX_BATTLE_MODERN,RECVX_BATTLE_FIRST};
static int battle_card,battle_view=-1;
static enum BattleConfirmation battle_confirm;
int recvx_monitor_battle_view(void) {return battle_view;}
static RecvxTypewriterScreen *typewriter_screen;
static unsigned char *typewriter_saved_memory;
static int typewriter_menu_started;
static int typewriter_mirror_pending;
static int typewriter_print_midpoint; /* ev56 before the committed save cleared it */
static double typewriter_mirror_started;
static unsigned typewriter_audio_waits;
static RecvxPlayerResource *player_host;
static RecvxMonitorModelTextures model_textures_publish;
static void *model_textures_context;
static RecvxMonitorPalette palette_publish;
static void *palette_context;
static RecvxMonitorRoomRestore room_restore_publish;
static void *room_restore_context;
static unsigned player_gpu_count, weapon_gpu_count;
/* Main-room CPU pixels and GPU acceptance have the same room-generation owner.
 * Inventory backups are independent copies; presenters never upload this set. */
static RecvxModelTexture *room_main_textures;
static unsigned room_main_texture_count, room_main_gpu_count;
static uint64_t room_main_texture_generation;
typedef struct MonitorRoomModelList {
    RecvxMldBlockView model;
    RecvxModelTexture *textures;
    unsigned count;
    uint8_t first_bank; /* Actual first decoded slot, including VQ bank255. */
    RecvxTextureRegistryList *registrations;
} MonitorRoomModelList;
static MonitorRoomModelList *room_model_lists;
static uint64_t room_model_list_generation;
static int room_model_gpu_retired; /* Checked host borrower gate, separate from source list release. */
/* Immediate bhSetRoom effects: accepted-prefix receipts, never SYS txr cursors. */
static MonitorRoomModelList *room_effect_lists;
static uint32_t room_effect_first, room_effect_count;
static int monitor_room_effect_lists_publish(void);
/* Accepted RDT publication receipt. Keep target identity with the generation;
 * a completion tick must never bind a different door/room request. */
static struct {
    uint64_t generation;
    unsigned stage, room, room_case, entry;
} room_rdt_registration_pending;
static RecvxMonitorRoomModelTextures room_model_textures_publish;
static void *room_model_textures_context;
static int monitor_room_model_list_publish(uint32_t stream);
static int monitor_room_model_lists_retire(void);
static int monitor_live_registered_texture(const RecvxTextureRegistryList *registrations, unsigned slot,
    unsigned char *rgba, size_t rgba_size, uint32_t *width, uint32_t *height,
    uint8_t *address_mode);

static RecvxPlayerWeaponState player_weapons;
static RecvxRoomActorState player_actor;
static RecvxPlayerActionWork player_action_work;
static RecvxPlayerCollisionProbe player_collision_probe;
static RecvxPlayerFloorState player_floor_state;
static RecvxPlayerPouchState player_pouch_state;
static int32_t player_push_count;
static unsigned pending_reload_weapon;
static int crossbow_triple;
static unsigned fire_mode_notice,fire_mode_request;
static int shoulder_enabled; /* Selected play style, also used before the first camera pose. */
static int rifle_shoulder,rifle_toggle_pending; /* MR-7 preference and one deferred recoil edge. */
static RecvxPlayerHairObject player_hair;
static RecvxArmsSoundBank arms_sound_bank;
static int monitor_install_weapon(RecvxWeaponResource **resource, unsigned weapon);
static void monitor_title_return_reset(void);
static int fv_MonitorTitleReturn(uint32_t *mode);
static int fv_MonitorInitialWeapon(uint32_t *mode);
static int fv_MonitorStartup(uint32_t *mode);
static int fv_MonitorInitialize(uint32_t *mode);
static int fv_MonitorPlayerRead(uint32_t *mode);
static int fv_MonitorPlayerChangeBegin(uint32_t *mode);
static int fv_MonitorPlayerChangeRead(uint32_t *mode);
static int monitor_initialize_enemy(void);
static void fv_MonitorRoomWindReset(unsigned stage, unsigned room);
static void fv_MonitorRoomEventSeed(void);
static int fv_RoomChangeSystem(void);
static int fv_MonitorRoomHandoff(uint32_t *mode);
static int fv_MonitorRoomArrivalTail(uint32_t *mode);
static int monitor_room_checkpoint(void);
static int monitor_event_retry_point(void *context);
static void monitor_gameover_reset(void);
static int ranking_retire(void);
static int monitor_begin_ranking(void);
static int monitor_countdown_set(void *context,unsigned mode);
static int monitor_countdown_check(void);
static void monitor_countdown_restore_after_load(const unsigned char *payload);
static unsigned retry_loading;
static struct {
    unsigned valid, sound_key, sound_valid;
    RecvxEnemyShotSource enemy_shot;
    int triple;
    uint64_t generation;
    uint8_t bytes[RECVX_PS2_SAVE_PAYLOAD_SIZE];
} retry_checkpoint;
static int fv_MonitorRoomRequest(uint32_t *mode);
static int fv_MonitorRoomExpand(uint32_t *mode);
static int fv_MonitorRoomRegister(uint32_t *mode, int registration_status);
static int fv_MonitorRoomTextureStep(int *pending);
static int source_bhFinishRoomCollision(void);
static void source_bhFinishRoomCommonTail(void);
static int fv_MonitorInventoryMode(uint32_t *mode);
static RecvxInventoryResource *inventory_resource;
static RecvxTextureRegistryList *inventory_registrations;
static unsigned inventory_registry_collect_pending;
static unsigned inventory_resource_source_owned;
static uint64_t inventory_registration_generation;
static int monitor_inventory_source_retire(void);
static int monitor_inventory_source_bind(void);
static int monitor_inventory_raw_prepare(const unsigned char *bytes,size_t size);
/* Mode5 owns request phase in SYS.mn_md. This is only persistent transport;
 * the shared file service pumps it, never status polling. No PS2 raw pointer
 * is overlaid: subtxp is represented by this bounded input until case3 copies. */
static struct {
    ADXF handle;
    unsigned char *data;
    size_t size, capacity;
    RecvxRange range;
    uint64_t generation;
    unsigned disc, complete;
} inventory_read;
static int monitor_inventory_bind_read(void);
static void monitor_inventory_read_retire(void)
{
    if(inventory_read.handle) {
        ADXF_Stop(inventory_read.handle);ADXF_Close(inventory_read.handle);
    }
    free(inventory_read.data);memset(&inventory_read,0,sizeof(inventory_read));
}
static RecvxInventoryResource *file_resource;
static uint64_t file_resource_generation;
static RecvxMessageDrawList file_page_draws;
/* Bounded transport spans only. FV_WORK.mode_02/afsmode own all phases. */
typedef struct FileReadSpan {
    unsigned char *bytes;
    size_t capacity,size;
    unsigned entry,rewound;
} FileReadSpan;
static FileReadSpan file_read_spans[2];
static int file_view_active;
static const char *file_source_failure;
static unsigned file_read_pending;
static unsigned file_gpu_count;
/* Transient submissions only; FileScrollSet/PageScroll/FileEtcDisplay own PARTS. */
static struct {
    RecvxInventoryShutterDraw parts[4];
    unsigned texture_slots[4];
    uint64_t generation;
} file_parts_frame;
static unsigned file_draw_message;
static float file_draw_text_x=68.0f;
static int file_page_visible;
static int file_selection_active;
static RecvxMessageDrawList file_title_draws;
static int player_lighter_light_installed;
/* The lighter temporarily owns room light slot 1.  Keep the complete room
 * record so unequipping can restore the original owner instead of only
 * clearing the enabled bit. */
static RecvxRoomLightView player_lighter_saved_light;
static int player_lighter_saved_light_valid;
static uint64_t effect_resource_generation;
static int player_lighter_effect_slot = -1;
static unsigned inventory_gpu_count;
static RecvxModelTexture *inventory_room_backup;
/* Registry owns snapshot storage; this is the mode5 borrow/identity only. */
static RecvxTextureRegistrySave *inventory_room_save;
static uint64_t inventory_room_save_generation;
static unsigned inventory_room_save_restored; /* Actual source+GPU acceptance. */
static int monitor_inventory_source_restore(void);
static int monitor_inventory_failure_candidate(void)
{
    const uint32_t pending = sys ? (uint32_t)sys->mn_mode0 |
        ((uint32_t)sys->mn_mode1 << 8) | ((uint32_t)sys->mn_mode2 << 16) |
        ((uint32_t)sys->mn_mode3 << 24) : 0u;
    return sys && (((sys->mn_md & 255u) == 5u) || ((pending & 255u) == 5u) ||
        inventory_work.subscreenmode || inventory_palettes.active ||
        monitor_item_read_pending() || item_display_load.flags || item_display_load.bytes ||
        item_display_load.handle || item_display_load.failure ||
        inventory_room_backup || inventory_resource);
}
static void monitor_inventory_failure_latch(const char *reason)
{
    if (!monitor_inventory_failure_candidate() || inventory_failure.active) return;
    inventory_failure.active = 1;
    inventory_failure.stage = sys ? (unsigned)(uint8_t)sys->stg_no : 0u;
    inventory_failure.room = sys ? (unsigned)(uint8_t)sys->rom_no : 0u;
    inventory_failure.generation = room_resource_generation;
    inventory_failure.mode = sys ? sys->mn_md : 0u;
    inventory_failure.reason = reason ? reason : "Monitor inventory retained prefix; session retirement required";
    fprintf(stderr, "Monitor boundary=inventory.mode5-prefix caller=ItemTaskCheck/bhSysCallMonitor "
        "stage=%u room=%u generation=%llu mode=0x%08x partial_writes=retained replay=refused "
        "retirement=cold-session reason=%s\n", inventory_failure.stage, inventory_failure.room,
        (unsigned long long)inventory_failure.generation, inventory_failure.mode, inventory_failure.reason);
}

static unsigned inventory_room_count, inventory_active;
static unsigned char *inventory_saved_memory;
static RecvxEventCameraClip room_game_clip;
static int room_game_clip_valid;
static unsigned char *player_data;
static unsigned player_data_size;
static char player_data_hash[65];
static ADXF player_read_handle;
static unsigned player_read_entry;
/* Transport receipt only. SYS mn_md owns dispatch; failures retire cold. */
static struct {
    RecvxDisc *disc;
    RecvxRange range;
    uint64_t generation;
    unsigned entry, player, selector, story_player;
    int32_t costume, story_costume;
    unsigned attempted, complete, installed;
    const char *failure;
} player_read_owner;
static int monitor_player_read_reject(const char *reason);
static int monitor_player_read_matches(void);
static void monitor_player_read_cancel(void)
{
    if (player_read_handle) {
        ADXF_Stop(player_read_handle);
        ADXF_Close(player_read_handle);
        player_read_handle = NULL;
    }
    player_read_entry = 0;
    memset(&player_read_owner, 0, sizeof(player_read_owner));
}
static unsigned player_model_block_size;
static unsigned player_motion_block_size;
static unsigned player_object_block_size;
/* Attempt receipt only; live SYS mode owns dispatch; room/cold retirement resets. */
static uint64_t player_change_generation;
static const char *player_change_failure;
/* All persistent startup/player/weapon allocations precede this checkpoint. */
static unsigned char *room_memory_base;
static unsigned room_compressed_size;
static unsigned char *room_expanded;
static size_t room_expanded_size;
static uint64_t duel_generation; /* Installed demand only. Never set by speculative reads. */
/* Borrowed room-arena storage and acceptance receipt, never another collision
 * state. Retain allocation on binder refusal; reuse accepted mutable records. */
static struct {
    uint64_t generation;
    RecvxRoomCollisionRecord *records;
    size_t count;
    int accepted;
} room_finish_collision;
/* Source bhInitDoor/bhReadDoorData owner.  The resource stays alive from
 * accepted door request until room publication; it is never borrowed by the
 * destination room transaction. */
static RecvxDoorResource *door_resource;
static RecvxDoorProcedures door_procedures;
static RecvxDoorResource *door_previous_resource;
static RecvxDoorProcedures door_previous_procedures;
/* MPAC-selected RequestDoorSoundBank resources stay staged until the door
 * presentation owner can accept its complete lifecycle. No Play is inferred. */
static RecvxDoorSoundBank *door_sound_stage;
/* Monitor-level staged door owner.  MPAC/procedure state survives a
 * shared-file WAITING result; it is published only after the same identity
 * reaches READEND and RequestDoorSoundBank accepts the bank. */
static struct {
    unsigned active, stage, room, type, attributes, source_ss_flg;
    uint64_t room_generation;
    RecvxDisc *disc;
    RecvxDoorResource *resource;
    RecvxDoorProcedures procedures;
    RecvxDoorSoundBank *sound;
} door_resource_pending;
static RecvxDoorFrame door_frame;
static int door_frame_valid, door_cinematic_complete;
/* Presenter upload can precede frame/audio commit or fail after upload.
 * Bind that actual resource attempt independently from the visible frame. */
static struct {
    const RecvxDoorResource *resource;
    RecvxDisc *disc;
    uint64_t generation;
} door_gpu_borrow;
/* PC bring-up control.  The source door task remains authoritative; this
 * flag only selects the completion edge used by the existing owner. */
static int door_skip_mode;
static int claire_costume_override = -1;
static RecvxPlayerAppearance player_appearance;
static unsigned story_outfits;
static int story_midpoint_prompt;
int recvx_monitor_take_midpoint_prompt(void)
{
    if (!story_midpoint_prompt || recvx_monitor_typewriter_menu()) return 0;
    story_midpoint_prompt = 0;
    return 1;
}
unsigned recvx_monitor_outfits(void) { return story_outfits; }
void recvx_monitor_set_outfits(unsigned choices) { story_outfits=choices&7u; }
static uint64_t player_appearance_revision;
static void shoulder_retire(void);
static void shoulder_mesh_release(void);

/* SYS and the transport receipt keep the real story identity. Only resource
 * and player-action consumers select the optional playable character. */
static unsigned monitor_player_profile(void)
{
    return sys ? recvx_player_appearance_profile(player_appearance, (unsigned char)sys->ply_id) : UINT_MAX;
}
static uint32_t door_skip_input;
static uint32_t door_skip_previous_actions, door_skip_close_list;
static int door_skipped, door_skip_close_fade_pending;
static unsigned door_trace_phase = UINT_MAX;
static RecvxMonitorDoorPresent door_present;
static void *door_present_context;
/* Only an untouched host loading gate can resume departure. Accepted sound
 * or attachment prefixes stay with their owners and refuse same-session replay. */
static struct {
    unsigned valid, phase, sound_prefix, bgm_stop;
    uint32_t tasks, suppressed, special, pad_on, pad_press;
    uint8_t mode, demo_mode;
    uint32_t fade_pbk, fade_callback;
    float fade_ct, fade_hkn, fade_an, fade_rn, fade_gn, fade_bn;
    float fade_ao, fade_ro, fade_go, fade_bo, fade_ap, fade_rp, fade_gp, fade_bp;
} door_loading_gate;

/* bhSetRoom's original main-MLD writer has one pending/accepted byte owner.
 * A retained failed prefix cannot execute again until demand cancellation. */
static unsigned char *room_main_model;
static struct {
    unsigned char *data;
    const unsigned char *demand;
    size_t size;
    uint32_t offset;
    int attempted, ready;
} room_main_model_pending;

/* Door sound can span many Monitor scans. Keep one validated, unpublished
 * decode with its demand. No GPU, actor, arena or sound ownership here. */
static struct {
    RecvxRoomDemand *demand;
    RecvxRoomResourceView view;
    RecvxRoomModelSummary model;
    RecvxRoomRecordSummary records;
    RecvxRoomGeometry *geometry;
    RecvxRoomRuntimeView *runtime;
    size_t size;
    unsigned waits;
} door_decode;

static void monitor_door_decode_release(void)
{
    free(door_decode.geometry);
    free(door_decode.runtime);
    memset(&door_decode,0,sizeof(door_decode));
}

static int monitor_room_main_model_prepare(RecvxRoomResourceView *view, char *error, size_t error_size)
{
    if (room_main_model_pending.attempted) {
        if (!room_main_model_pending.ready || room_main_model_pending.demand != view->data ||
            room_main_model_pending.offset != view->model_offset ||
            room_main_model_pending.size != view->model_size) {
            snprintf(error,error_size,"room main flat-off prefix retained; cancellation required");
            return 0;
        }
        view->model.data = room_main_model_pending.data;
        return 1;
    }
    room_main_model_pending.data = malloc(view->model_size);
    if (!room_main_model_pending.data) {
        snprintf(error,error_size,"room main MLD allocation required");
        return 0;
    }
    memcpy(room_main_model_pending.data,view->model.data,view->model_size);
    room_main_model_pending.demand = view->data;
    room_main_model_pending.offset = view->model_offset;
    room_main_model_pending.size = view->model_size;
    room_main_model_pending.attempted = 1;
    if (recvx_room_model_flat_off(room_main_model_pending.data,view->model_size,&view->model,error,error_size))
        return 0;
    room_main_model_pending.ready = 1;
    return 1;
}

static RecvxRoomResourceView room_view;
static RecvxRoomModelSummary room_model_summary;
static RecvxRoomRecordSummary room_record_summary;
static RecvxRoomGeometry room_geometry;
static RecvxRoomRuntimeView room_runtime;
#include "versions/ps2/runtime/effect_work_image.h"
enum { EFFECT_IMAGE_WORK_BYTES=0x9c000,EFFECT_IMAGE_QUEUE_BYTES=0x4830,
    EFFECT_IMAGE_CHARGE=EFFECT_IMAGE_WORK_BYTES+EFFECT_IMAGE_QUEUE_BYTES };
typedef struct RecvxMonitorEffectImage {
    unsigned char *scratch;
    uint64_t generation,serial,work_hash,queue_hash,control_revision;
    const RecvxActorSourceState *actor_owner;
    const RecvxWeatherState *weather_owner;
    const RecvxWeaponFireState *weapon_owner;
    const RecvxEffectRuntimeManifest *manifest;
    const RecvxEffectObjectGraph *graph;
    void *actor,*weather,*weapon;
    RecvxEffectInstancePool pool; /* Only instances and three actual lists copy. */
    RecvxGunSparkPool sparks;
    unsigned work_saved,queues_saved,failed;
} RecvxMonitorEffectImage;
static RecvxMonitorEffectImage effect_work_image;
static uint64_t effect_work_image_serial;
static uint64_t effect_materialization_revision;
static void monitor_effect_image_retire(void)
{
    free(effect_work_image.actor);free(effect_work_image.weather);free(effect_work_image.weapon);
    memset(&effect_work_image,0,sizeof(effect_work_image));
}
static int monitor_effect_image_reject(RecvxMonitorEffectImage *s,const char *reason)
{
    s->failed=1;
    monitor_failure=reason;
    fprintf(stderr,"Monitor boundary=effect.work-image.owner caller=bhPushEffectWork/bhPopEffectWork "
        "stage=%d room=%d generation=%llu serial=%llu work=%u queues=%u reason=%s prefix=retained\n",
        sys->stg_no,sys->rom_no,(unsigned long long)room_resource_generation,
        (unsigned long long)s->serial,s->work_saved,s->queues_saved,reason);
    return -1;
}
static uint64_t monitor_effect_image_hash(const unsigned char *data,size_t bytes)
{
    uint64_t hash=14695981039346656037ull;
    for(size_t i=0;i<bytes;++i){hash^=data[i];hash*=1099511628211ull;}
    return hash;
}
/* Native scratch envelope represents pointer-bearing typed value images stored
 * outside the guest-sized extent. It occupies the exact source scratch region
 * without advancing memp. Every byte is witnessed: allocation/raw writes that
 * cover it are REQUIRED, never hidden by the detached image. This is not a PS2
 * byte serialization or support for restoring a source-corrupted snapshot. */
static uint64_t monitor_effect_image_stamp(RecvxMonitorEffectImage *s,size_t offset,size_t bytes)
{
    for(size_t i=0;i<bytes;++i)
        s->scratch[offset+i]=(unsigned char)(0xa7u ^ (unsigned char)(s->serial>>((i&7u)*8u)) ^ (unsigned char)(i*29u));
    return monitor_effect_image_hash(s->scratch+offset,bytes);
}
static int monitor_effect_image_scratch(RecvxMonitorEffectImage *s,unsigned charge)
{
    if(s->failed)return -1;
    if(charge!=EFFECT_IMAGE_CHARGE)return monitor_effect_image_reject(s,"effect image guest extent");
    unsigned char *scratch=NULL;
    const int result=recvx_title_effect_scratch(charge,&scratch);
    /* The source replaces ef_psp even on a failed second push. */
    monitor_effect_image_retire();s->scratch=scratch;
    if(result<0)return monitor_effect_image_reject(s,"effect image live arena");
    if(result>0)return 0;
    if(effect_work_image_serial==UINT64_MAX)return monitor_effect_image_reject(s,"effect image serial exhausted");
    s->serial=++effect_work_image_serial;s->generation=room_resource_generation;
    s->control_revision=effect_materialization_revision;
    s->actor_owner=room_runtime.actor_graph_owner?&room_runtime.actor_graph_owner->source:NULL;
    s->weather_owner=weather_state;s->weapon_owner=weapon_fire_state;
    s->manifest=effect_instances.manifest;s->graph=effect_instances.graph;
    if(!s->actor_owner || !s->generation || !s->manifest || !s->graph)
        return monitor_effect_image_reject(s,"effect image source owner");
    s->actor=calloc(1,recvx_actor_effect_image_size());
    if(weather_state)s->weather=calloc(1,recvx_weather_effect_image_size());
    if(weapon_fire_state)s->weapon=calloc(1,recvx_weapon_effect_image_size());
    if(!s->actor || (weather_state && !s->weather) || (weapon_fire_state && !s->weapon))
        return monitor_effect_image_reject(s,"effect image native storage");
    return 0;
}
static int monitor_effect_image_owners(RecvxMonitorEffectImage *s)
{
    if(s->generation!=room_resource_generation || s->control_revision!=effect_materialization_revision ||
        !room_runtime.actor_graph_owner ||
       s->actor_owner!=&room_runtime.actor_graph_owner->source ||
       s->weather_owner!=weather_state || s->weapon_owner!=weapon_fire_state ||
       s->manifest!=effect_instances.manifest || s->graph!=effect_instances.graph ||
       effect_instances.actor_slot_owner!=s->actor_owner ||
       effect_instances.actor_slot_generation!=s->generation)return -1;
    return 0;
}
static int monitor_effect_image_families(RecvxMonitorEffectImage *s,int operation)
{
    if(recvx_actor_effect_image(&room_runtime.actor_graph_owner->source,s->actor,
       recvx_actor_effect_image_size(),operation))return -1;
    if(weather_state && recvx_weather_effect_image(weather_state,s->weather,
       recvx_weather_effect_image_size(),operation))return -1;
    if(weapon_fire_state && recvx_weapon_effect_image(weapon_fire_state,s->weapon,
       recvx_weapon_effect_image_size(),operation))return -1;
    return 0;
}
static int monitor_effect_image_copy(RecvxMonitorEffectImage *s,int operation,unsigned words)
{
    const int queues=operation==RECVX_EFFECT_IMAGE_SAVE_QUEUES || operation==RECVX_EFFECT_IMAGE_RESTORE_QUEUES;
    if(s->failed || !s->scratch || words!=(unsigned)(queues?EFFECT_IMAGE_QUEUE_BYTES:EFFECT_IMAGE_WORK_BYTES)/4u ||
       monitor_effect_image_owners(s))return monitor_effect_image_reject(s,"effect image copy identity");
    if(operation==RECVX_EFFECT_IMAGE_RESTORE_WORK) {
        if(!s->work_saved || !s->queues_saved || recvx_arena_available(s->scratch)<EFFECT_IMAGE_CHARGE ||
           monitor_effect_image_hash(s->scratch,EFFECT_IMAGE_WORK_BYTES)!=s->work_hash ||
           monitor_effect_image_hash(s->scratch+EFFECT_IMAGE_WORK_BYTES,EFFECT_IMAGE_QUEUE_BYTES)!=s->queue_hash)
            return monitor_effect_image_reject(s,"effect image scratch overwritten or incomplete");
        if(monitor_effect_image_families(s,RECVX_EFFECT_IMAGE_CHECK))
            return monitor_effect_image_reject(s,"effect image source generation or slot claim changed");
    }
    if(monitor_effect_image_families(s,operation))return monitor_effect_image_reject(s,"effect image family copy prefix");
    if(operation==RECVX_EFFECT_IMAGE_SAVE_WORK) {
        memcpy(s->pool.instances,effect_instances.instances,sizeof(s->pool.instances));
        s->sparks=gun_sparks;
        s->work_hash=monitor_effect_image_stamp(s,0,EFFECT_IMAGE_WORK_BYTES);s->work_saved=1;
    } else if(operation==RECVX_EFFECT_IMAGE_RESTORE_WORK) {
        memcpy(effect_instances.instances,s->pool.instances,sizeof(s->pool.instances));gun_sparks=s->sparks;
    } else {
        RecvxEffectInstancePool *to=operation==RECVX_EFFECT_IMAGE_SAVE_QUEUES?&s->pool:&effect_instances;
        const RecvxEffectInstancePool *from=operation==RECVX_EFFECT_IMAGE_SAVE_QUEUES?&effect_instances:&s->pool;
        memcpy(to->bg_opaque_slots,from->bg_opaque_slots,sizeof(to->bg_opaque_slots));
        to->bg_opaque_count=from->bg_opaque_count;to->bg_opaque_generation=from->bg_opaque_generation;
        memcpy(to->trs2d_slots,from->trs2d_slots,sizeof(to->trs2d_slots));
        to->trs2d_count=from->trs2d_count;to->trs2d_generation=from->trs2d_generation;
        memcpy(to->trs3d_slots,from->trs3d_slots,sizeof(to->trs3d_slots));
        to->trs3d_count=from->trs3d_count;to->trs3d_generation=from->trs3d_generation;
        if(operation==RECVX_EFFECT_IMAGE_SAVE_QUEUES) {
            s->queue_hash=monitor_effect_image_stamp(s,EFFECT_IMAGE_WORK_BYTES,EFFECT_IMAGE_QUEUE_BYTES);s->queues_saved=1;
        }
    }
    return 0;
}
#include "effect_work_snapshot.inc"
static int monitor_event_effect_snapshot(void *context,int restore)
{
    (void)context;
    RecvxMonitorEffectImage *s=&effect_work_image;
    if(s->failed)return -1;
    const int32_t casing=effect_instances.casing_cursor;
    const uint32_t rng=sys->random_state;
    int result=1;
    if(restore)source_bhPopEffectWork(s);else result=source_bhPushEffectWork(s);
    fprintf(stderr,"Event effect image: operation=%s result=%d generation=%llu serial=%llu "
        "scratch=%u work=%u queues=%u failed=%u rng_same=%u casing_same=%u gpu=live\n",
        restore?"pop":"push",result,(unsigned long long)s->generation,(unsigned long long)s->serial,
        (unsigned)(s->scratch!=NULL),s->work_saved,s->queues_saved,s->failed,
        (unsigned)(rng==sys->random_state),(unsigned)(casing==effect_instances.casing_cursor));
    return result<0 || s->failed?-1:0; /* Authored arena refusal is ignored by Event. */
}


/* Two room-lifetime graph owners let a new room be staged and validated before
 * the previous source owner is retired. The active pointer is published only
 * after the candidate room and graph agree. */
static RecvxActorGraphRoomOwner *room_actor_graph_slots[2];
static RecvxActorGraphRoomOwner *room_actor_graph_active;

/* Retained only if candidate cleanup is rejected: room_binding still borrows it. */
static RecvxRoomRuntimeView *room_actor_graph_candidate;

static uint64_t room_player_attempted, room_player_committed;

static int monitor_room_dynamic_collision_reset(void);
static int monitor_room_blood_cursor_reset(void);

static void monitor_enemy_work_retire(void)
{
    enemy_work_owner = NULL;
    enemy_work = NULL;
    enemy_work_bytes = enemy_slot_count = 0;
    sys->enemy_work = NULL;
    sys->enemy_work_bytes = sys->enemy_slot_count = 0;
}

static int monitor_enemy_work_publish(RecvxActorGraphRoomOwner *owner)
{
    unsigned char *work = NULL;
    unsigned bytes = 0, slots = 0;
    if (recvx_room_actor_graph_enemy_work(owner, &work, &bytes, &slots)) {
        monitor_failure = "bhInitEnemy source workspace owner required";
        return 0;
    }
    enemy_work_owner = owner;
    sys->enemy_work = enemy_work = work;
    sys->enemy_work_bytes = enemy_work_bytes = bytes;
    sys->enemy_slot_count = enemy_slot_count = slots;
    return 1;
}

static int monitor_room_dynamic_collision_reset(void)
{
    /* The accepted replacement already retired the departure graph. Materialize
     * only its destination owner here; bhInitEnemy remains after bhInitCamera. */
    if (room_actor_graph_active || room_runtime.actor_graph_owner || room_actor_graph_candidate)
        return 0;
    RecvxActorGraphRoomOwner *owner = enemy_work_owner ?
        enemy_work_owner : room_actor_graph_slots[0];
    if (owner && owner != room_actor_graph_slots[0] && owner != room_actor_graph_slots[1]) return 0;
    if (!owner) owner = room_actor_graph_slots[0] = recvx_room_actor_graph_create();
    return owner && recvx_room_actor_graph_reset_dynamic_collision(owner) == RECVX_ROOM_OK;
}

static int monitor_room_blood_cursor_reset(void)
{
    if (room_actor_graph_active || room_runtime.actor_graph_owner || room_actor_graph_candidate)
        return 0;
    RecvxActorGraphRoomOwner *owner = enemy_work_owner ?
        enemy_work_owner : room_actor_graph_slots[0];
    if (!owner || (owner != room_actor_graph_slots[0] && owner != room_actor_graph_slots[1])) return 0;
    return recvx_room_actor_graph_reset_blood_cursor(owner) == RECVX_ROOM_OK;
}

static int monitor_actor_graph_retirement_rejected(const char *caller, unsigned slot, int result)
{
    fprintf(stderr,"Monitor boundary=room.actor-retirement caller=%s room=%d/%d frame=%d generation=%llu "
        "mode=0x%08x phase=%u slot=%u result=%d effect_generation=%llu owner=retained partial_writes=retained\n",
        caller,sys ? (int)sys->stg_no : -1,sys ? (int)sys->rom_no : -1,sys ? sys->eor_ct : -1,
        (unsigned long long)room_resource_generation,sys ? sys->mn_md : 0u,
        monitor_phase,slot,result,(unsigned long long)effect_instances.actor_slot_generation);
    monitor_failure = "Monitor actor/effect retirement owner required";
    return 0;
}

static int monitor_actor_graph_candidate_retire(void)
{
    if (!room_actor_graph_candidate) return 1;
    RecvxActorGraphRoomOwner *owner = room_actor_graph_candidate->actor_graph_owner;
    if (owner) {
        const int result = recvx_room_actor_graph_detach(room_actor_graph_candidate, owner);
        if (result) return monitor_actor_graph_retirement_rejected("candidate", 2u, result);
        if (enemy_work_owner == owner) monitor_enemy_work_retire();
    }
    free(room_actor_graph_candidate);
    room_actor_graph_candidate = NULL;
    return 1;
}

static int monitor_actor_graph_reset(int preserve_prepared)
{
    if (room_runtime.actor_graph_owner && room_runtime.actor_graph_owner != room_actor_graph_active)
        return monitor_actor_graph_retirement_rejected("reset.room-owner", 2u, RECVX_ROOM_REQUIRED);
    if (room_actor_graph_active && room_actor_graph_slots[0] != room_actor_graph_active &&
        room_actor_graph_slots[1] != room_actor_graph_active)
        return monitor_actor_graph_retirement_rejected("reset.slot-owner", 2u, RECVX_ROOM_REQUIRED);
    if (!monitor_actor_graph_candidate_retire()) return 0;
    for (unsigned i = 0; i < 2; ++i) {
        RecvxActorGraphRoomOwner *owner = room_actor_graph_slots[i];
        /* Initial entry already prepared this exact source pool in case4.
         * Preserve it only while no live room owns it; session reset never does. */
        if (preserve_prepared && owner && owner == enemy_work_owner &&
            !room_actor_graph_active && !room_runtime.actor_graph_owner) {
            const int prepared = recvx_room_actor_graph_prepare_enemy(owner);
            if (prepared) return monitor_actor_graph_retirement_rejected("reset.prepared", i, prepared);
            continue;
        }
        const int result = recvx_room_actor_graph_destroy(owner);
        if (result) return monitor_actor_graph_retirement_rejected("reset", i, result);
        if (enemy_work_owner == owner) monitor_enemy_work_retire();
        if (owner && room_actor_graph_active == owner) {
            recvx_contact_sound_stop();
            room_actor_graph_active = NULL;
        }
        room_actor_graph_slots[i] = NULL;
    }
    return 1;
}

static void monitor_player_graph_failure(RecvxActorGraphRoomOwner *candidate)
{
    /* The independent graph attach service may retire its failed candidate,
     * including the already accepted source PP_WORK. Do not let phase8 reuse
     * a player commit whose dependency has been lost, or rerun the prefix. */
    if (candidate && candidate == enemy_work_owner &&
        room_player_committed == room_resource_generation) {
        room_player_committed = 0;
        fprintf(stderr, "Monitor boundary=room.player-pouch.attach caller=bhFinishRoom generation=%llu dependency=unaccepted partial_writes=retained replay=refused\n",
            (unsigned long long)room_resource_generation);
    }
}

static int monitor_attach_actor_graph(void)
{
    char graph_error[160] = {0};
    if (!monitor_actor_graph_candidate_retire()) return 0;
    RecvxActorGraphRoomOwner *candidate = room_actor_graph_slots[0];
    RecvxActorGraphRoomOwner *previous = room_actor_graph_active;
    RecvxRoomRuntimeView *graph_candidate = malloc(sizeof(*graph_candidate));
    room_actor_graph_candidate = graph_candidate;
    if (graph_candidate) *graph_candidate = room_runtime;
    if (graph_candidate) memset(&graph_candidate->actor_graph_owner, 0,
        sizeof(graph_candidate->actor_graph_owner));
    if (graph_candidate) graph_candidate->actor_graph_generation = 0;
    if (graph_candidate) memset(graph_candidate->actor_source_identity, 0,
        sizeof(graph_candidate->actor_source_identity));
    if (graph_candidate) memset(graph_candidate->actor_source_valid, 0,
        sizeof(graph_candidate->actor_source_valid));
    if (!candidate)
        candidate = room_actor_graph_slots[0] = recvx_room_actor_graph_create();
    if (candidate == previous)
        candidate = room_actor_graph_slots[1] ? room_actor_graph_slots[1] :
            (room_actor_graph_slots[1] = recvx_room_actor_graph_create());
    if (!candidate || candidate == previous || !graph_candidate ||
        (enemy_work_owner && candidate != enemy_work_owner) ||
        recvx_room_actor_graph_attach_mode(graph_candidate, candidate,
            (unsigned)sys->gm_mode, sys->hard_story,
            room_resource_generation, graph_error, sizeof(graph_error)) ||
        recvx_room_actor_graph_validate(graph_candidate, candidate,
            graph_error, sizeof(graph_error))) {
        monitor_player_graph_failure(candidate);
        fprintf(stderr, "Monitor actor graph room binding failed at commit: %s\n",
                graph_error[0] ? graph_error : "source owner required");
        if (!monitor_actor_graph_candidate_retire()) return 0;
        if (enemy_work_owner == candidate) monitor_enemy_work_retire();
        monitor_failure = "room actor graph binding";
        return 0;
    }
    if(recvx_room_actor_graph_bind_table_effects(graph_candidate,&effect_instances,
            graph_error,sizeof(graph_error))) {
        fprintf(stderr,"Monitor source table effect binding rejected: %s\n",graph_error);
        monitor_failure="room table effect source owner required";
        return 0;
    }
    if (recvx_room_actor_graph_publish(&room_runtime, graph_candidate,
            candidate, graph_error, sizeof(graph_error))) {
        monitor_player_graph_failure(candidate);
        fprintf(stderr, "Monitor actor graph room publication failed: %s\n",
                graph_error[0] ? graph_error : "candidate publication rejected");
        if (!monitor_actor_graph_candidate_retire()) return 0;
        monitor_failure = "room actor graph publication";
        return 0;
    }
    recvx_contact_sound_stop();
    room_actor_graph_active = candidate;
    candidate->source.recorded_demo=title_return_owner.active!=0;
    player_action_work.pickup_generation=0;
    free(graph_candidate);
    room_actor_graph_candidate = NULL;
    if (previous && previous != candidate) {
        const int retired = recvx_room_actor_graph_destroy(previous);
        if (retired) return monitor_actor_graph_retirement_rejected("replacement", 2u, retired);
        if (enemy_work_owner == previous) monitor_enemy_work_retire();
        if (room_actor_graph_slots[0] == previous) room_actor_graph_slots[0] = NULL;
        if (room_actor_graph_slots[1] == previous) room_actor_graph_slots[1] = NULL;
    }
    if (!monitor_enemy_work_publish(candidate)) return 0;
    fprintf(stderr,
        "Monitor actor graph room owner attached: generation=%llu actors=%u scheduler=existing-room-loop\n",
        (unsigned long long)room_resource_generation,
        recvx_room_actor_graph_actor_count(room_actor_graph_active));
    return 1;
}

static void monitor_actor_boundary_context(void);
static int monitor_player_footstep(void *context, unsigned type, unsigned floor);
static int monitor_actor_explosion_sound_light(void *context, const float position[3]);
static uint32_t *monitor_player_hand_action_flags(void *context);
static uint8_t *monitor_player_hand_action_mode(void *context);
static uint32_t *monitor_player_hand_action_node_flags(void *context, unsigned node);
static int monitor_player_weapon_sound(void *,unsigned,unsigned,const float[3]);
static int monitor_player_weapon_effect(void *,const RecvxEffectSpawn *,const float[3],int);
static int monitor_player_weapon_action_effect(void *,const RecvxEffectSpawn *);
static int monitor_actor_explosion_visual(void *context, const float position[3],
    const float camera_direction[3], uint32_t *random_state);

static RecvxItemBoxResume item_box_resume;
/* Game-only ordinary cursor. The sound resume keeps its own source phase. */
static unsigned object_control_index, object_control_count;
static uint64_t item_box_invocation_serial;
static int item_box_player_gate, item_box_player_control_executed;
/* The item-box continuation retains the completed player passes and their camera gates. */
static unsigned item_box_player_passes;
enum { PLAYER_PASS_SCRIPT=1u, PLAYER_PASS_DEATH=2u, PLAYER_PASS_STAIR=4u,
       PLAYER_PASS_NON_ACTION=8u, PLAYER_PASS_BASIC=16u, PLAYER_PASS_PUSH_FORWARD=32u };

static int monitor_item_box_sound(void *context,unsigned prepare)
{
    (void)context;
    if(prepare)return recvx_game_sound_prepare_item_box(&game_sound_context);
    CallSystemSe(0,(int)0x80000240u);
    return !recvx_system_sound_healthy();
}

static int monitor_item_box_sound_reached(void *context,unsigned prepare)
{
    RecvxItemBoxResume *resume=context;
    RecvxItemBoxSoundReceipt actual,before;
    if(prepare || !resume || !resume->active ||
       resume->phase!=RECVX_ITEM_BOX_WAIT_SOUND ||
       recvx_game_sound_item_box_receipt(&game_sound_context,&actual))return -1;
    if(!resume->bank_generation) {
        resume->sound_session=actual.session;resume->bank_generation=actual.bank_generation;
        resume->sound_archive=actual.archive;resume->sound_key=actual.key;
    } else if(resume->sound_session!=actual.session ||
        resume->bank_generation!=actual.bank_generation ||
        resume->sound_archive!=actual.archive || resume->sound_key!=actual.key)return -1;
    before=actual;
    const int result=recvx_game_sound_prepare_item_box(&game_sound_context);
    if(result)return result;
    if(recvx_game_sound_item_box_receipt(&game_sound_context,&actual) ||
       before.session!=actual.session || before.bank_generation!=actual.bank_generation ||
       before.disc!=actual.disc || before.archive!=actual.archive || before.key!=actual.key)return -1;
    game_sound_context.source_sound_prefix=1u;
    CallSystemSe(0,(int)0x80000240u);
    return recvx_system_sound_healthy()?0:-1;
}

static int monitor_actor_system_sound(void *context, int parameter, int number)
{
    (void)context;
    CallSystemSe(parameter, number);
    return !recvx_system_sound_healthy();
}

static int monitor_player_event_stand_live(char *error,size_t error_size);

static int monitor_security_cut(void *context,unsigned cut);
static int monitor_ufo_fade(void *context,unsigned color,float frames)
{
    (void)context; bhSetScreenFade(color,frames); return 0;
}
static int monitor_ufo_stand(void *context)
{
    (void)context;
    char error[128] = {0};
    if (!sys || !player_host || !sys->plexwp || sys->plexwp != player_workspace[8])
        return RECVX_ROOM_REQUIRED;
    const int result = recvx_room_actor_graph_player_stand_active(&room_runtime,
        player_host, &player_actor, &room_runtime.player_state, &player_action_work,
        &player_stflg, sys->plexwp, 124u, error, sizeof(error));
    sys->player_flags = player_action_work.flags;
    sys->player_status_flags = player_stflg;
    return result;
}
static int monitor_ufo_stop_sound(void *context)
{
    (void)context; return recvx_game_sound_source_control_stop(2u);
}

static int monitor_thunder_background(void *context,unsigned slot,int number)
{
    if(slot>UINT8_MAX || number<0 || number>UINT16_MAX)return -2;
    return recvx_game_sound_background_se_on(context,(uint8_t)slot,(uint16_t)number,0u);
}

static RecvxEventRuntime event_runtime;
static int monitor_actor_graph_input(RecvxActorGraphFrameInput *output)
{
    RecvxActorGraphFrameInput input = {0};
    input.effects = &effect_instances;
    input.sparks = &gun_sparks;
    input.special_flags = sys ? sys->sp_flg : 0;
    input.special_flags_owner = sys ? &sys->sp_flg : NULL;
    input.game_mode = sys ? (uint32_t)sys->gm_mode : 0;
    input.hard_story = sys ? sys->hard_story : 0u;
    input.game_flags = sys ? sys->gm_flg : 0;
    input.game_flags_owner = sys ? &sys->gm_flg : NULL;
    input.game_frame = sys ? sys->gfrm_ct : 0;
    input.object_water_allocate = bhGetFreeMemory;
    input.state_flags = sys ? sys->state_flags : 0;
    input.state_flags_owner = sys ? &sys->state_flags : NULL;
    input.player_control_active = !inventory_active;
    input.modern_controls = (uint8_t)(shoulder_enabled && sys && (unsigned)sys->gm_mode < 3u);
    input.player_death_task_flags = sys ? &sys->ts_flg : NULL;
    input.player_death_point_flags = sys ? &sys->pt_flg : NULL;
    input.player_death_gameover_modes = sys ? &sys->gov_md0 : NULL;
    input.player_death_fade_alpha = sys ? &sys->fade_an : NULL;
    input.player_death_fade_red = sys ? &sys->fade_rn : NULL;
    input.player_death_fade_green = sys ? &sys->fade_gn : NULL;
    input.player_death_fade_blue = sys ? &sys->fade_bn : NULL;
    input.pad_on = sys ? sys->pad_on : 0;
    input.pad_press = sys ? sys->pad_ps : 0;
    input.pad_old = sys ? sys->pad_old : 0;
    input.room_flags = sys ? sys->room_flags : 0;
    input.room_flags_owner = sys ? &sys->room_flags : NULL;
    input.callback_flags_owner = sys ? &sys->cb_flg : NULL;
    input.stage = sys ? (uint32_t)(uint8_t)sys->stg_no : 0;
    input.room_number = sys ? (uint32_t)(uint8_t)sys->rom_no : 0;
    input.room_case = sys ? (uint32_t)(uint8_t)sys->rcase : 0;
    input.last_loop = sys && sys->loop_ct != 0 && sys->loop_now == sys->loop_ct - 1u;
    input.random_state = sys ? &sys->random_state : NULL;
    input.wind = sys ? &sys->wind : NULL;
    input.thunder_owner = sys ? &sys->thunder : NULL;
    input.event_flags = sys ? sys->event_flags : NULL;
    input.event_flag_count = sys ? sizeof(sys->event_flags)/sizeof(sys->event_flags[0]) : 0;
    input.system_sound = monitor_actor_system_sound;
    input.system_sound_context = NULL;
    input.monitor_camera_owner = &cam;
    input.monitor_cut = monitor_security_cut;
    input.ufo_fixed_camera_owner = sys ? &sys->fixcno : NULL;
    input.ufo_background_count_owner = sys ? &sys->bcl_ct : NULL;
    input.ufo_fade_color_owner = sys ? &sys->fade_pbk : NULL;
    input.ufo_fade = monitor_ufo_fade;
    input.ufo_stand = monitor_ufo_stand;
    input.ufo_stop_sound = monitor_ufo_stop_sound;
    input.ufo_context = NULL;
    /* bhSetExplosionEffect offsets the center along the world-space camera vector. */
    if (room_runtime.camera.valid)
        memcpy(input.camera_direction, room_runtime.camera.source_view.direction, sizeof(input.camera_direction));
    if (player_host && player_host->model_count && player_host->models[0].pose &&
        player_host->models[0].work && player_host->models[0].model.object_count) {
        input.player_resource = player_host;
        input.material_weapons = &player_weapons;
        input.player_actor = &player_actor;
        input.player_entity = &room_runtime.player_state;
        input.player_pose = player_host->models[0].pose;
        input.player_work = player_host->models[0].work;
        input.player_node_count = player_host->models[0].model.object_count;
        input.player_hp = &player_hp;
        input.player_status_flags = &player_stflg;
        input.player_attack_flags = &player_knife_work.attack_flags;
        input.player_push_count = &player_push_count;
        input.player_action = &player_action_work;
        input.player_collision = &player_collision_probe;
        input.player_floor = &player_floor_state;
        input.player_floor_index_owner = &event_runtime.floor_index;
        input.player_expansion_workspace = sys ? sys->plexwp : NULL;
        input.player_etc_workspace = sys ? sys->pletcp : NULL;
        input.player_etc_workspace_size = 32768u;
        input.player_head_workspace = sys ? sys->plhdwp : NULL;
        input.player_workspace_size = 124;
        if (!sys || recvx_player_dimensions(monitor_player_profile(),
                &input.player_radius, &input.player_height)) {
            fprintf(stderr, "Monitor boundary=player.dimensions caller=actor-graph generation=%llu player=%u source=PlyInfo reason=identity-required\n",
                (unsigned long long)room_resource_generation, monitor_player_profile());
            monitor_failure = "actor graph player dimensions owner required";
            return 0;
        }
    }
    input.weapon_sound=monitor_player_weapon_sound;
    input.weapon_effect=monitor_player_weapon_effect;
    input.equipment_action=recvx_player_equipment_action;
    input.equipment_weapon=recvx_player_equipment_weapon;
    input.equipment_action_effect=monitor_player_weapon_action_effect;
    input.equipment_player_mode0=player_actor.mode[0];
    input.equipment_player_mode1=player_actor.mode[1];
    input.equipment_player_id=monitor_player_profile();
    if (sys && input.equipment_player_id == 3u && (unsigned char)sys->ply_id < 3u)
        input.story_reaction_row = 1u + (unsigned char)sys->ply_id;
    input.weapon_context=&game_sound_context;
    input.enemy_sound_check = recvx_game_sound_enemy_check;
    input.stop_scanner = recvx_game_sound_stop_scanner;
    input.enemy_sound_request = recvx_game_sound_request_enemy;
    input.enemy_sound_basic = recvx_game_sound_request_enemy_basic;
    input.worm_camera_offset = &cam.ofx;
    input.enemy_sound_context = &game_sound_context;
    input.player_voice_request = recvx_game_sound_request_player_voice;
    input.player_voice_context = &game_sound_context;
    /* Scripted movement and stairs call the same source footstep service. */
    input.player_footstep = monitor_player_footstep;
    input.player_footstep_context = &game_sound_context;
    input.player_action_sound = recvx_game_sound_play_action;
    input.player_action_sound_context = &game_sound_context;
    input.explosion_sound_light = monitor_actor_explosion_sound_light;
    input.explosion_sound_light_context = NULL;
    input.explosion_visual = monitor_actor_explosion_visual;
    input.explosion_visual_context = NULL;
    input.vibration_request = recvx_title_actor_vibration;
    *output=input;
    return 1;
}

static int monitor_actor_graph_frame(int *player_script_executed)
{
    if (!room_actor_graph_active || room_runtime.actor_graph_owner != room_actor_graph_active)
        return 0;
    RecvxActorGraphFrameInput input;
    if (!monitor_actor_graph_input(&input)) return 0;
    /* bhCineSet(1/4) can reopen sp_flg after bhSetDoorCall. On PS2,
     * bhStartDoorDemo closes Player before the next mode-7 wall check.
     * During native door preparation that check could snap a scripted lift
     * pose to the departure floor. Hold only the released script controller,
     * leaving the model, SYS gates and pending sound/resource owners live. */
    if (sys && monitor_phase == 9u && !sys->door_demo_mode &&
        (sys->cb_flg & (1u | 4u)) == 1u && !(sys->state_flags & 4u) &&
        (player_stflg & 0x80010000u) == 0x80000000u && player_actor.mode[0] == 7u &&
        input.player_control_active && player_hp >= 0 && recvx_player_control_gate(input.special_flags, player_stflg)) {
        input.player_control_active = 0;
        recvx_system_frame_log("Monitor scripted door hold: room=%u/%u generation=%llu tick=%u "
            "floor=%d y=%.4f target=%u/%u/%u\n",
            input.stage, input.room_number, (unsigned long long)room_resource_generation, input.game_frame,
            (int)player_actor.floor, room_runtime.player_state.position[1],
            (unsigned)sys->door_stage, (unsigned)sys->door_room, (unsigned)sys->door_position);
    }
    char error[192] = {0};
    const int result = recvx_room_actor_graph_frame(&room_runtime,
        room_actor_graph_active, &input, player_script_executed, error, sizeof(error));
    if (result != RECVX_ROOM_OK) {
        fprintf(stderr, "Monitor actor graph frame required: %s\n",
            error[0] ? error : "source frame rejected");
        monitor_actor_boundary_context();
        monitor_failure = "room actor graph frame";
        return 0;
    }
    if (room_actor_graph_active->source.steve_stop_bgm) {
        if (recvx_game_sound_stop_bgm(&game_sound_context, 0)) {
            monitor_failure = "Steve pursuit StopBgm";
            return 0;
        }
        room_actor_graph_active->source.steve_stop_bgm = 0;
    }
    if (sys) {
        sys->player_flags = player_action_work.flags;
        sys->player_status_flags = player_stflg;
        sys->player_flags2 = player_actor.flags2;
    }
    return 1;
}
static int monitor_source_object_draw_context(RecvxRoomObjectDrawContext *context);
static RecvxMonitorLightFrame light_frame;
/* One immutable value snapshot for the completed source Game callback.  The
 * serial is process-monotonic and intentionally survives room retirement;
 * generation/validity are revoked with the room owner below. */
static RecvxMonitorDrawViewContext draw_view_context;
static uint64_t draw_view_serial;
// 每个工作槽仅保留显隐、休眠和投影开关。姿态、矩阵、资源仍由原工作对象管理。
static RecvxRoomDrawVisibility draw_visibility;
static int monitor_capture_visibility(const RecvxMonitorDrawViewContext *view)
{
    const RecvxRoomRuntimeView *room=&room_runtime;
    if (room->enemy_pool_count>RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        room->object_count>RECVX_ROOM_RUNTIME_MAX_OBJECTS || room->item_count>RECVX_ROOM_RUNTIME_MAX_ITEMS)
        return 0;
    RecvxRoomDrawVisibility *sample=&draw_visibility;
    sample->generation=view->generation;
    sample->enemy_count=room->enemy_pool_count;
    sample->object_count=room->object_count;
    sample->item_count=room->item_count;
    // 保留模型隐藏位和阴影位，将休眠标志压入空闲的第 1 位。
    sample->player=recvx_room_visibility_bits(view->player_draw_status,view->player_draw_model_flags);
    for (unsigned i=0;i<sample->enemy_count;++i) {
        const RecvxRoomEntityState *state=&room->enemy_state[i];
        sample->enemies[i]=recvx_room_visibility_bits(state->status_flags,state->model_flags);
        sample->enemy_epoch[i]=room->actor_graph_owner ? room->actor_graph_owner->source.slot_generation[i] : 0;
    }
    for (unsigned i=0;i<sample->object_count;++i) {
        const RecvxRoomEntityState *state=&room->object_state[i];
        sample->objects[i]=recvx_room_visibility_bits(state->status_flags,state->model_flags);
    }
    for (unsigned i=0;i<sample->item_count;++i) {
        const RecvxRoomEntityState *state=&room->item_state[i];
        sample->items[i]=recvx_room_visibility_bits(state->status_flags,state->model_flags);
    }
    sample->view_serial=view->view_serial;
    return 1;
}

const RecvxRoomDrawVisibility *recvx_monitor_draw_visibility(const RecvxMonitorDrawViewContext *view)
{
    if (!view || !view->valid || !view->view_serial || view->model_snapshot_scope ||
        view->generation!=room_resource_generation || view->generation!=draw_visibility.generation ||
        view->view_serial!=draw_visibility.view_serial) return NULL;
    return &draw_visibility;
}

void recvx_monitor_enemy_draw_visibility(const RecvxRoomDrawVisibility *visibility,
    unsigned slot, RecvxRoomEntityState *state)
{
    if (!visibility || !state || slot>=visibility->enemy_count) return;
    const uint64_t epoch=room_runtime.actor_graph_owner ?
        room_runtime.actor_graph_owner->source.slot_generation[slot] : 0;
    if (visibility->enemy_epoch[slot]==epoch)
        recvx_room_draw_visibility_apply(state,visibility->enemies[slot]);
}
static RecvxMonitorFullHeatSnapshot full_heat_snapshot;
static uint64_t full_heat_draw_serial;
/* Publication can be revoked before host borrowers retire. Keep that receipt
 * and a retained failure independent of the current published snapshot. */
static unsigned full_heat_pending, full_heat_failed;
static RecvxMonitorEffectFrameHost effect_frame_host;
static void *effect_frame_host_context;
static uint64_t ordinary_draw_serial;
/* One block per accepted mirror scene: <=4094 model calls then final pass.
 * This process serial survives room/session/Load retirement. */
static uint64_t mirror_draw_serial;
static unsigned effect_frame_attempt, effect_frame_failed;
static unsigned effect_frame_source_phase;
static RecvxMonitorDrawViewContext effect_frame_attempt_view;
static const RecvxMonitorDrawViewContext *model_capture_view;
static int monitor_model_capture(RecvxMonitorDrawViewContext *phase,unsigned at)
{
    if(!phase->model_snapshot_scope)return 1;
    if(model_capture_view || !effect_frame_host.models) {
        monitor_failure="Game model snapshot host required";return 0;
    }
    model_capture_view=phase;
    const int result=effect_frame_host.models(effect_frame_host_context,phase,at);
    model_capture_view=NULL;
    if(result)monitor_failure="Game pre-tail whole-model snapshot required";
    return result==0;
}
/* Game-only completion: shared sound task handling also serves Event. */
static int monitor_effect_frame_result(int accepted)
{
    if(effect_frame_attempt) {
        if(effect_frame_host.finish(effect_frame_host_context,accepted))accepted=0;
        effect_frame_attempt=0;
        if(!accepted) {
            const RecvxMonitorDrawViewContext *v=&effect_frame_attempt_view;
            effect_frame_failed=1;
            if(v->full_three_queue_scope)full_heat_failed=1;
            fprintf(stderr,"Native boundary failure: boundary=effect.frame.phase caller=bhAllDrawModel "
                "stage=%u room=%u case=%u generation=%llu view_serial=%llu draw_serial=%llu "
                "frame=%d tick=%u task=%d script_pc=0x%x loop=%u/%u "
                "reason=%s source_writes=retained leases=retained replay=refused\n",
                v->stage,v->room,v->room_case,(unsigned long long)v->generation,
                (unsigned long long)v->view_serial,(unsigned long long)recvx_monitor_effect_packet_serial(v),
                v->frame,v->event_tick,v->task,v->script_pc,v->loop_now,v->loop_count,
                monitor_failure?monitor_failure:"host-finish");
        }
    }
    return accepted;
}
static void monitor_draw_view_retire(void)
{
    draw_visibility.view_serial=0;
    memset(&draw_view_context, 0, sizeof(draw_view_context));
    memset(&full_heat_snapshot, 0, sizeof(full_heat_snapshot));
}
/* Record only the rejected view and its current source owners. The caller
 * may retire the view and replace monitor_failure immediately afterwards. */
static void monitor_draw_refusal_context(const RecvxMonitorDrawViewContext *view)
{
    if(monitor_failure)fprintf(stderr,"Draw monitor before retirement: %s\n",monitor_failure);
    if(!sys || view->generation!=room_resource_generation)return;
    fprintf(stderr,"Native boundary context: boundary=room.frame.player caller=bhAllDrawModel "
        "generation=%llu frame=%d cut=%u player=%u weapon=%u mode=%u/%u/%u/%u motion=%u "
        "sample=%d type=%d flag=%u flags=0x%08x event=%u\n",
        (unsigned long long)view->generation,view->frame,(unsigned)view->cut,monitor_player_profile(),
        (unsigned)(uint8_t)player_weapon,(unsigned)player_actor.mode[0],(unsigned)player_actor.mode[1],
        (unsigned)player_actor.mode[2],(unsigned)player_actor.mode[3],(unsigned)player_actor.motion_number,
        (int)player_actor.frame,battle_view,(unsigned)view->shoulder_view,(unsigned)view->game_flags,
        (unsigned)view->event_camera_active);
    const RecvxActorGraphRoomOwner *owner=room_runtime.actor_graph_owner;
    if(!owner || owner!=room_actor_graph_active || !owner->attached || owner->room_binding!=&room_runtime ||
       owner->room_generation!=view->generation || owner->source.room_generation!=view->generation ||
       room_runtime.actor_graph_generation!=view->generation)return;
    const RecvxActorSourceState *actors=&owner->source;
    const unsigned count=actors->system.ewk_n;
    if(count>RECVX_ROOM_RUNTIME_MAX_ENEMIES)return;
    /* Bound the failure tail even in crowded rooms. Include linked hit
     * proxies: their damage is consumed by a different body. */
    unsigned written=0;
    for(unsigned slot=0;slot<count && written<24u;++slot) {
        const BH_PWORK *actor=&actors->actors[slot];
        if(!actors->slot_generation[slot] || !(actor->flg&1u))continue;
        fprintf(stderr,"Native boundary context: boundary=room.frame.enemy caller=bhAllDrawModel "
            "generation=%llu frame=%d slot=%u resource_generation=%llu id=%u type=%u "
            "mode=%u/%u/%u/%u motion=%u sample=%d model=%u flags=0x%08x status=0x%08x hp=%d\n",
            (unsigned long long)view->generation,view->frame,slot,(unsigned long long)actors->slot_generation[slot],
            (unsigned)actor->id,(unsigned)actor->type,(unsigned)actor->mode0,(unsigned)actor->mode1,
            (unsigned)actor->mode2,(unsigned)actor->mode3,(unsigned)actor->mtn_no,(int)actor->frm_no,
            (unsigned)actor->mdl_no,(unsigned)actor->mdflg,(unsigned)actor->stflg,(int)actor->hp);
        ++written;
    }
}
int recvx_monitor_full_heat_refuse(uint64_t generation,uint64_t view_serial,uint64_t full_draw_serial)
{
    if(!draw_view_context.valid || !draw_view_context.full_heat_scope ||
       !full_heat_snapshot.valid || !full_draw_serial ||
       generation!=draw_view_context.generation || view_serial!=draw_view_context.view_serial ||
       full_draw_serial!=draw_view_context.full_draw_serial ||
       generation!=full_heat_snapshot.generation || view_serial!=full_heat_snapshot.view_serial ||
       full_draw_serial!=full_heat_snapshot.full_draw_serial)return 0;
    monitor_draw_refusal_context(&draw_view_context);
    full_heat_failed=1;
    if(draw_view_context.full_three_queue_scope)effect_frame_failed=1;
    fprintf(stderr,"Native boundary failure: boundary=screen.full.consumer caller=bhDrawFullScreenRenderTexture "
        "stage=%u room=%u case=%u generation=%llu screen_generation=%llu view_serial=%llu full_draw_serial=%llu "
        "frame=%d tick=%u task=%d script_pc=0x%x loop=%u/%u "
        "source_writes=retained gpu_prefix=retained replay=refused\n",
        draw_view_context.stage,draw_view_context.room,draw_view_context.room_case,
        (unsigned long long)generation,(unsigned long long)full_heat_snapshot.screen_generation,
        (unsigned long long)view_serial,(unsigned long long)full_draw_serial,
        draw_view_context.frame,draw_view_context.event_tick,draw_view_context.task,
        draw_view_context.script_pc,draw_view_context.loop_now,draw_view_context.loop_count);
    monitor_draw_view_retire();
    monitor_failure="Game full heat consumer prefix retained; retirement required";
    return 1;
}
int recvx_monitor_effect_frame_refuse(uint64_t generation,uint64_t draw_serial)
{
    if(!draw_view_context.valid || !recvx_monitor_effect_packets_prepared(&draw_view_context) ||
       !draw_serial || generation!=draw_view_context.generation ||
       draw_serial!=recvx_monitor_effect_packet_serial(&draw_view_context))return 0;
    monitor_draw_refusal_context(&draw_view_context);
    effect_frame_failed=1;
    if(draw_view_context.full_three_queue_scope)full_heat_failed=1;
    monitor_draw_view_retire();
    monitor_failure="Game source draw consumer prefix retained; retirement required";
    return 1;
}
static int monitor_draw_view_reserve_serial(uint64_t *serial)
{
    if (!serial || draw_view_serial == UINT64_MAX) return 0;
    *serial = ++draw_view_serial;
    return *serial != 0;
}
/* Derived publication receipt, never an alternate gameplay/task owner. */
static uint64_t room_frame_generation;
/* Derived attachment receipt. SYS and room_runtime remain the only owners. */
static uint64_t room_publication_generation;

/* Keep free-form diagnostics local. Only internal player identifiers fit
 * the native report's reason field. */
static const char *monitor_player_reason(const char *error)
{
    if(!strncmp(error,"player.",7)) {
        const size_t length=strlen(error);
        if(length>7 && length<=96 &&
           strspn(error,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-")==length)
            return error;
    }
    if(!strcmp(error,"item interaction owner required"))return "player.item-interaction.owner";
    if(!strcmp(error,"lighter arm IK required"))return "player.lighter.arm-ik";
    if(!strcmp(error,"floor sound records required"))return "player.floor-sound.records";
    if(!strcmp(error,"player stair footstep delivery required"))return "player.footstep.delivery";
    if(!strcmp(error,"bhSetMotion data/frame invalid"))return "player.motion.data-frame";
    if(!strcmp(error,"bhGetFrameNum invalid motion frame range"))return "player.motion.frame-range";
    return "unreported";
}

/* Only the PS2 aim and attack bits, never host key codes or input text.
 * This is a snapshot at refusal, not an attribution of the failing call. */
static void monitor_attack_context(unsigned held,unsigned previous,unsigned pressed,unsigned weapon)
{
    fprintf(stderr,"Native attack context: caller=monitor_attack_context generation=%llu frame=%d "
        "weapon=%u mode=%u/%u/%u/%u motion=%u flag=0x%x flags=0x%x sample=0x%x status=0x%08x\n",
        (unsigned long long)room_resource_generation,sys ? sys->eor_ct : -1,
        weapon,(unsigned)player_actor.mode[0],(unsigned)player_actor.mode[1],
        (unsigned)player_actor.mode[2],(unsigned)player_actor.mode[3],(unsigned)player_actor.motion_number,
        held&0x110u,pressed&0x110u,previous&0x110u,(unsigned)player_knife_work.attack_flags);
}

static void monitor_actor_boundary_context(void)
{
    if(sys)monitor_attack_context(sys->pad_on,sys->pad_old,sys->pad_ps,player_action_work.weapon_number);
    fprintf(stderr,"Native boundary context: caller=bhControlEnemy frame=%d tick=%u task=%d script_pc=0x%x generation=%llu\n",
        sys ? sys->eor_ct : -1,event_runtime.timer,event_runtime.task,event_runtime.pc,
        (unsigned long long)room_resource_generation);
}

static uint32_t monitor_event_failure_dump_pc = UINT32_MAX;
static RecvxMessageRuntime message_runtime;
static RecvxMessageModalInput message_pad;
static RecvxMovieTaskState movie_task;
static int movie_fog = -1, movie_background_valid;
static uint32_t movie_background;

/* bhStartDoorDemo disables the source fog before the old room is retired.
 * Keep that handoff explicit and local to the destination transition: the
 * first attached frame is valid without fog, while the destination EOR owns
 * the later static-CUT publication. Other player, weapon, event and input
 * owners remain live across this boundary. */
static void monitor_room_change_fog_handoff(void)
{
    if (!sys || !door_room_load_pending)
        return;
    movie_fog = 0;
    room_runtime.published_fog.valid = 0;
    sys->state_flags &= ~2u;
    sys->fog_ct = 0;
    sys->gm_flg |= 0x10u;
    fprintf(stderr,
        "Monitor room-change fog handoff: old_owner=retired new_owner=pending "
        "movie_fog=0 published=false fog_ct=0 eor=requested\n");
}

static int monitor_pause_camera(void *context, unsigned operand)
{
    (void)context;
    return recvx_camera_pause_event(&room_runtime,operand);
}

static int monitor_set_fixed_camera(void *context,unsigned cut,
    char *error,size_t error_size)
{
    (void)context;
    uint32_t color=movie_background;
    const int result=recvx_camera_apply_fixed_cut(&room_runtime,cut,&color,error,error_size);
    if(result) {
        if(error && error_size && !*error)
            snprintf(error,error_size,"bhCamSet2 fixed CUT resource/pose/clip malformed or required");
        fprintf(stderr,"Native boundary failure: boundary=event.camera.fixed-owner caller=bhCamSet2/bhSetFixedCut "
            "room=%d/%d frame=%d tick=%u task=%d script_pc=0x%x generation=%llu mode=%u cut=%u "
            "camver=%d result=%d partial_writes=retained reason=%s\n",
            sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
            (unsigned long long)room_resource_generation,0u,cut,cam.camver,result,
            error&&error_size ? error : "unavailable");
        return result;
    }
    if(sys->back_color_enabled){movie_background=color;movie_background_valid=1;}
    return 0;
}

static int monitor_security_cut(void *context,unsigned cut)
{
    (void)context;
    char error[128]={0};
    uint32_t color=movie_background;
    const int result=recvx_camera_set_monitor_cut(&room_runtime,cut,&color,error,sizeof(error));
    if(!result) {
        if(sys->back_color_enabled){movie_background=color;movie_background_valid=1;}
        room_game_clip.near_z=-room_runtime.camera.clip_near;
        room_game_clip.far_z=-room_runtime.camera.clip_far;
        room_game_clip.volume_x=room_runtime.camera.clip_volume_x;
        room_game_clip.volume_y=room_runtime.camera.clip_volume_y;
        room_game_clip.ice=room_runtime.camera.clip_ice;room_game_clip_valid=1;
    }
    return result;
}

static int monitor_event_explosion(void *context, unsigned sign_flags, const float position[3])
{
    (void)context; (void)sign_flags;
    if (!sys || !position) return -2;
    if(!weapon_fire_state)weapon_fire_state=recvx_weapon_fire_create();
    if(!weapon_fire_state)return -1;
    const int result=recvx_weapon_explosion_submit(weapon_fire_state,&effect_instances,
        recvx_monitor_room_generation(),position,room_runtime.camera.source_view.direction,&sys->random_state);
    if (result < 0) return result;
    fprintf(stderr, "Monitor explosion effect accepted: position=%.3f,%.3f,%.3f owner=original-23-24-25\n",
            position[0], position[1], position[2]);
    return 0;
}

static int monitor_actor_explosion_sound_light(void *context, const float position[3])
{
    (void)context;
    if (!sys || !position || !room_runtime.light_count) return -1;
    if (recvx_game_sound_play_action(&game_sound_context, 534u, 1u)) return -1;
    RecvxRoomLightView *light = &room_runtime.lights[0];
    light->flags = 3u; light->type = 101u; light->aspect_speed = 8;
    light->weapon_flash = 0; /* A room object owns this explosion. */
    light->link_flags = light->link_number = light->link_object = 0;
    light->mode = 0; light->source = 4;
    light->r = 4.5f; light->g = 3.0f; light->b = 1.5f;
    light->near_range = 30.0f; light->far_range = 200.0f;
    light->px = position[0]; light->py = position[1]; light->pz = position[2];
    light->lx = light->ly = light->lz = 0.0f; light->ct0 = 0;
    return 0;
}

static int monitor_actor_explosion_visual(void *context, const float position[3],
    const float camera_direction[3], uint32_t *random_state)
{
    (void)context;
    if (!sys || !position || !camera_direction || !random_state) return -1;
    if (!weapon_fire_state) weapon_fire_state = recvx_weapon_fire_create();
    if (!weapon_fire_state) return -1;
    return recvx_weapon_explosion_submit(weapon_fire_state, &effect_instances,
        recvx_monitor_room_generation(), position, camera_direction, random_state);
}

static int monitor_event_weapon_fire(void *context, unsigned enemy_slot, unsigned node,
    unsigned weapon, unsigned hand, int32_t angle, unsigned sound_number, unsigned alternate,
    const float position[3],
    const float node_matrix[16])
{
    (void)context;
    if (!sys || !position || !node_matrix || weapon >= 23u) return -2;
    float wrist[16];
    if(enemy_slot==UINT32_MAX && player_host && player_host->appearance_data && (node==9u || node==13u)) {
        const int result=recvx_room_actor_graph_player_appearance_joint(&room_runtime,player_host,node,wrist);
        if(result)return result==RECVX_ROOM_REQUIRED?-1:-2;
        node_matrix=wrist;position=wrist+12;
    }
    /* Original order is audible submission before effect creation. An error
     * after that prefix is terminal; never retry an accepted sound. */
    if (sound_number) {
        const int sound=recvx_game_sound_play_weapon(&game_sound_context,sound_number,alternate,position);
        if(sound) return sound;
    }
    if (!weapon_fire_state) weapon_fire_state=recvx_weapon_fire_create();
    const int result=recvx_weapon_fire_submit(weapon_fire_state,&effect_instances,&room_runtime,
        &gun_sparks,recvx_monitor_room_generation(),sys->state_flags,room_runtime.camera.cut_index,
        enemy_slot,node,weapon,hand,angle,node_matrix);
    fprintf(stderr, "Monitor weapon fire source: enemy=%u node=%u weapon=%u hand=%u angle=%d sound=%u result=%d owner=bhSetGunFire\n",
        enemy_slot,node,weapon,hand,angle,sound_number,result);
    return result;
}

static int monitor_event_weapon_casing(void *context,unsigned enemy,unsigned node,unsigned weapon,
    unsigned hand,int32_t angle,const float matrix[16],const float root[16])
{
    (void)context;
    float wrist[16];
    if(enemy==UINT32_MAX && player_host && player_host->appearance_data && (node==9u || node==13u)) {
        const int result=recvx_room_actor_graph_player_appearance_joint(&room_runtime,player_host,node,wrist);
        if(result)return result==RECVX_ROOM_REQUIRED?-1:-2;
        matrix=wrist;
    }
    if(!weapon_fire_state)weapon_fire_state=recvx_weapon_fire_create();
    return recvx_weapon_casing_submit(weapon_fire_state,&effect_instances,recvx_monitor_room_generation(),
        enemy,node,weapon,hand,angle,matrix,root);
}
static int monitor_clear_weapon_effect_expansion(void *context,RecvxEffectInstancePool *pool,
    unsigned slot)
{
    (void)context;
    if(pool!=&effect_instances)return -1;
    return recvx_weapon_clear_effect_expansion(weapon_fire_state,pool,recvx_monitor_room_generation(),slot);
}

static int monitor_clear_casings(void *context)
{
    (void)context;
    if(!weapon_fire_state)weapon_fire_state=recvx_weapon_fire_create();
    if(!weapon_fire_state)return -1;
    /* Actor-owned magazine works expose reservations, not active flags.
     * Retire on their real source owner before borrowing the shared view. */
    int result=0;
    if(effect_instances.actor_slot_owner &&
       recvx_room_actor_graph_clear_casings(&room_runtime,&effect_instances))result=-1;
    if(!result)result=recvx_weapon_casings_clear(weapon_fire_state,&effect_instances,
        recvx_monitor_room_generation());
    fprintf(stderr,"Monitor casing retirement: room=%d/%d generation=%llu tick=%u "
        "task=%d script_pc=0x%x result=%d owner=bhDeleteYakkyou\n",
        sys?sys->stg_no:-1,sys?sys->rom_no:-1,
        (unsigned long long)recvx_monitor_room_generation(),event_runtime.timer,
        event_runtime.task,event_runtime.pc,result);
    return result;
}
static int monitor_player_weapon_emit(void *context,unsigned weapon,unsigned node,unsigned hand,
    int32_t angle,const float matrix[16],const float root[16],int casing)
{
    (void)context;
    if(!sys)return -2;
    if(!weapon_fire_state)weapon_fire_state=recvx_weapon_fire_create();
    if(casing)return recvx_weapon_casing_submit(weapon_fire_state,&effect_instances,
        recvx_monitor_room_generation(),UINT32_MAX,node,weapon,hand,angle,matrix,root);
    return recvx_weapon_fire_submit_ex(weapon_fire_state,&effect_instances,&room_runtime,
        &gun_sparks,recvx_monitor_room_generation(),sys->state_flags,room_runtime.camera.cut_index,
        UINT32_MAX,node,weapon,hand,angle,matrix,monitor_player_profile(),
        room_runtime.player_state.angles[1],recvx_title_weapon_vibration,NULL,&sys->random_state);
}
static int monitor_player_weapon_emit_borrowed(void *context,unsigned weapon,unsigned node,unsigned hand,
    int32_t angle,int casing,RecvxWeaponEmitterMatrix matrix,void *matrix_context,
    unsigned player_id,int32_t body_yaw)
{
    (void)context;
    if(!sys)return -2;
    if(!weapon_fire_state)weapon_fire_state=recvx_weapon_fire_create();
    return recvx_weapon_emitter_submit(weapon_fire_state,&effect_instances,&room_runtime,
        &gun_sparks,recvx_monitor_room_generation(),sys->state_flags,room_runtime.camera.cut_index,
        node,weapon,hand,angle,casing,matrix,matrix_context,
        player_id,body_yaw,recvx_title_weapon_vibration,NULL,&sys->random_state);
}
static uint32_t *monitor_player_hand_action_flags(void *context)
{
    (void)context;
    return player_weapons.initialized ? &player_weapons.hands[0].flags : NULL;
}
static uint8_t *monitor_player_hand_action_mode(void *context)
{
    (void)context;
    return player_weapons.initialized ? &player_weapons.hands[0].mode0 : NULL;
}
static uint32_t *monitor_player_hand_action_node_flags(void *context, unsigned node)
{
    (void)context;
    if (!player_weapons.initialized || !player_weapons.resource) return NULL;
    RecvxWeaponHand *hand = player_weapons.hands[0].hand;
    if (!hand || hand != &player_weapons.resource->hands[0] || !hand->node_flags.values ||
        hand->node_flags.count != hand->model.object_count || node >= hand->node_flags.count)
        return NULL;
    return &hand->node_flags.values[node];
}

static int monitor_player_weapon_action_effect(void *context, const RecvxEffectSpawn *request)
{
    (void)context;
    if (!weapon_fire_state) weapon_fire_state = recvx_weapon_fire_create();
    if (!weapon_fire_state) return -2;
    return recvx_weapon_action_submit(weapon_fire_state, &effect_instances,
        recvx_monitor_room_generation(), request);
}

static int monitor_player_weapon_effect(void *context,const RecvxEffectSpawn *request,const float offset[3],int node)
{
    (void)context;
    if(!weapon_fire_state)weapon_fire_state=recvx_weapon_fire_create();
    return recvx_weapon_impact_submit(weapon_fire_state,&effect_instances,recvx_monitor_room_generation(),request,offset,node);
}
static int monitor_retire_reload_casing(void *context, unsigned slot)
{
    (void)context;
    return recvx_weapon_retire_reload_casing(weapon_fire_state, &effect_instances,
        recvx_monitor_room_generation(), slot);
}
static int monitor_player_weapon_sound(void *context,unsigned number,unsigned alternate,
    const float position[3])
{
    RecvxGameSoundContext *sound=context;
    if(!sound || !sys)return -2;
    /* Original bank gate and first-person mode read the current source owners. */
    sound->game_flags=sys->gm_flg;
    return recvx_game_sound_play_weapon_source(sound,number,alternate,
        arms_sound_bank.request,position);
}
static int monitor_casing_sound(void *context,unsigned number,const float position[3])
{
    /* CallYakkyouSe does not enqueue while SpqFileReadRequestFlag == 2.
     * This is the same request owner used by the native Vsync bank loader. */
    if (arms_sound_bank.request == 2u) return 0;
    return recvx_game_sound_play_casing(context,number,position);
}
static int monitor_procedural_effect(void *context,unsigned id,unsigned type,
    const float position[3],const float offset[3],int32_t ax,int32_t ay)
{
    (void)context;
    if(!weapon_fire_state)weapon_fire_state=recvx_weapon_fire_create();
    return recvx_weapon_event_effect(weapon_fire_state,&effect_instances,recvx_monitor_room_generation(),
        id,type,position,offset,ax,ay);
}
static int monitor_hit_particle(void *context,unsigned weapon,uint32_t color,
    const float position[3],const float direction[3])
{
    (void)context;char error[192]={0};
    const int result=recvx_room_actor_graph_event_particle(&room_runtime,weapon,position,direction,
        color,error,sizeof(error));
    if(result)fprintf(stderr,"Monitor event particle rejected: weapon=%u %s\n",weapon,error);
    return result==RECVX_ROOM_OK?0:result==RECVX_ROOM_REQUIRED?-1:-2;
}
static int monitor_camera_offset(void *context, const float offset[3])
{
    (void)context;
    return recvx_camera_set_offset(&room_runtime, offset);
}

/* One bhControlLight invocation. Each record completes color, link, selection
 * and retained work before the next record can consume RNG. Game stages the
 * owner image; InitCamSet keeps the accepted source prefix on the live owner. */
static int monitor_control_light(const RecvxRoomCameraView *frame_camera,
    RecvxMonitorLightFrame *output, int retain_prefix, int shoulder_main)
{
    sys->state_flags=(sys->state_flags&~0x1000000u)|
        (room_runtime.event_camera_active?0x1000000u:0u);
    memset(output,0,sizeof(*output));
    if (sys->gm_flg & 0x80u) return 0;
    RecvxRoomLightView staged_room[RECVX_ROOM_RUNTIME_MAX_LIGHTS];
    RecvxRoomLightView staged_event[RECVX_ROOM_RUNTIME_MAX_LIGHTS];
    RecvxRoomLightView *room_lights=retain_prefix?room_runtime.lights:staged_room;
    RecvxRoomLightView *event_lights=retain_prefix?room_runtime.event_lights:staged_event;
    if (!retain_prefix) {
        memcpy(staged_room,room_runtime.lights,sizeof(staged_room));
        memcpy(staged_event,room_runtime.event_lights,sizeof(staged_event));
    }
    uint32_t staged_seed=sys->random_state;
    /* Lamps exposed only by the free camera must not advance gameplay RNG. */
    uint32_t visibility_seed=staged_seed;
    uint32_t *random_state=retain_prefix?&sys->random_state:&staged_seed;
    const unsigned base_count=room_runtime.event_camera_active?4u:room_runtime.light_count;
    if (base_count>room_runtime.light_count || room_runtime.light_count>RECVX_ROOM_RUNTIME_MAX_LIGHTS ||
        room_runtime.event_light_count>RECVX_ROOM_RUNTIME_MAX_LIGHTS) {
        monitor_failure="bhControlLight selected table required";
        return -1;
    }
    const unsigned count=base_count+(room_runtime.event_camera_active?room_runtime.event_light_count:0u);
    RecvxMonitorLightFrame selected={0};
    for (unsigned i=0;i<count;++i) {
        RecvxRoomLightView *light=i<base_count?&room_lights[i]:&event_lights[i-base_count];
        /* bhSetHideObjLgt writes only bit 1 of room slots 4+. Ignore
         * that CUT mask locally for the moving camera. Bit 0, scripted
         * disable, borrowed player slots and event tables still own lifetime. */
        const uint32_t cut_bit=shoulder_main && !room_runtime.event_camera_active &&
            i>=4u && i<base_count && (frame_camera->hidden_lights[i/32u]&(0x80000000u>>(i&31u))) ?
            (~light->flags&2u) : 0u;
        if (((light->flags|cut_bit)&3u)!=3u) continue;
        /* The native color facade returns the source's local color/direction
         * through work fields. Keep those call-local until the original tail. */
        RecvxRoomLightView evaluated=*light;
        evaluated.flags|=cut_bit;
        if (sys->sp_flg&0x80u) {
            evaluated.work_position[0]=light->px;
            evaluated.work_position[1]=light->py;
            evaluated.work_position[2]=light->pz;
            evaluated.work_direction[0]=light->vx;
            evaluated.work_direction[1]=light->vy;
            evaluated.work_direction[2]=light->vz;
            evaluated.work_near_range=light->near_range;
            evaluated.work_far_range=light->far_range;
        }
        const int color_result=recvx_room_light_flicker_sys(&evaluated,sys->sp_flg,
            cut_bit ? &visibility_seed : random_state,&sys->thunder);
        /* Only these source scalar writes precede link/projection. In
         * particular wr/wvx/wpx and ranges must not escape on late refusal. */
        light->flags=evaluated.flags&~cut_bit;
        light->mode=evaluated.mode;
        light->ct0=evaluated.ct0;
        light->spot=evaluated.spot;
        light->diffuse=evaluated.diffuse;
        light->ambient=evaluated.ambient;
        memcpy(light->work_angles,evaluated.work_angles,sizeof(light->work_angles));
        if (color_result) {
            monitor_failure="bhControlLight color source rejected";
            fprintf(stderr,"Native boundary failure: boundary=light.color.source caller=bhControlLight "
                "light=%u event=%u type=%u task=%d script_pc=0x%x generation=%llu result=%d publication=%s\n",
                i,i>=base_count?1u:0u,light->type,event_runtime.task,event_runtime.pc,
                (unsigned long long)room_resource_generation,color_result,
                retain_prefix?"accepted-prefix-retained":"staged-unpublished");
            return color_result==RECVX_ROOM_REQUIRED?-1:-2;
        }
        /* The source entered this record with both bits. Color may clear a
         * bit without skipping its link/select/tail. The gate is call-local. */
        const uint32_t source_flags=evaluated.flags;
        evaluated.flags|=3u;
        int link_result=0;
        if (evaluated.link_flags==2) {
            link_result=recvx_room_light_link_enemy(&evaluated,0u,&room_runtime);
        } else if (evaluated.link_flags==1) {
            const float *matrix=NULL;
            float wrist[16];
            if (sys->player_flags&1u) {
                if (evaluated.link_object<0) {
                    monitor_failure="bhControlLight player link index malformed";
                    return -2;
                }
                if (evaluated.link_object) {
                    if (!player_host || !player_host->model_count || !player_host->models[0].work ||
                        (unsigned)evaluated.link_object>=player_host->models[0].model.object_count) {
                        monitor_failure="bhControlLight player link required";
                        return -1;
                    }
                    const unsigned node=(unsigned)evaluated.link_object;
                    const RecvxPlayerModel *body=&player_host->models[0];
                    matrix=body->work[node].matrix;
                    /* Only the source weapon flash and installed lighter
                     * use the rendered hand. Keep scripted lights unchanged. */
                    if(i<base_count && player_host->appearance_data && (node==9u || node==13u) &&
                       ((i==0u && evaluated.type==100u) || (i==1u && player_lighter_light_installed))) {
                        if(recvx_player_appearance_joint(player_host,body->work,body->model.object_count,node,wrist)) {
                            monitor_failure="bhControlLight weapon appearance joint invalid";
                            return -2;
                        }
                        matrix=wrist;
                    }
                } else matrix=room_runtime.player_state.matrix;
            }
            link_result=recvx_room_light_link_player(&evaluated,sys->player_flags,0u,matrix);
        } else if (evaluated.link_flags==3 || evaluated.link_flags==4) {
            link_result=recvx_room_light_link_object(&evaluated,0u,&room_runtime);
        } else if (evaluated.link_flags==5) {
            monitor_failure="bhControlLight effect link owner required";
            return -1;
        } else if (evaluated.link_flags!=0) {
            /* Original switch default detaches an unknown link kind. */
            evaluated.link_flags=0; evaluated.link_number=0;
            light->link_flags=0; light->link_number=0;
        }
        if (link_result) {
            monitor_failure="bhControlLight linked owner rejected";
            return link_result==RECVX_ROOM_REQUIRED?-1:-2;
        }
        const int parent_active=(evaluated.flags&3u)==3u;
        evaluated.flags&=source_flags;
        light->flags=evaluated.flags&~cut_bit;
        if (!parent_active) continue; /* Original inactive-parent continue. */
        if (evaluated.link_flags) {
            light->px=evaluated.px; light->py=evaluated.py; light->pz=evaluated.pz;
            evaluated.work_position[0]=evaluated.px;
            evaluated.work_position[1]=evaluated.py;
            evaluated.work_position[2]=evaluated.pz;
        }
        /* The local values, including linked positions during freeze, feed
         * selection before the source's retained work writes. */
        /* Observe the original result once, including the last tick of
         * self-clearing flashes. No second evaluation or random advance. */
        if (evaluated.type==7u) {
            for (unsigned axis=0;axis<3u;++axis)
                if (evaluated.work_color[axis]>selected.lightning)
                    selected.lightning=evaluated.work_color[axis];
        }
        if (evaluated.source==4 && selected.emitter_count<sizeof(selected.emitters)/sizeof(selected.emitters[0])) {
            RecvxLocalEmitter *sample=&selected.emitters[selected.emitter_count++];
            memcpy(sample->position,evaluated.work_position,sizeof(sample->position));
            memcpy(sample->rgb,evaluated.work_color,sizeof(sample->rgb));
            sample->near_range=evaluated.work_near_range;
            sample->far_range=evaluated.work_far_range;
            sample->type=evaluated.type;
            sample->record=i<base_count?i:i-base_count;
            sample->event=(uint8_t)(i>=base_count);
            sample->flash=evaluated.weapon_flash;
            sample->linked=(uint8_t)(evaluated.link_flags!=0);
        }
        if (evaluated.source==2 && !selected.has_directional) {
            selected.has_directional=1u;
            selected.directional=evaluated;
        }
        const int material_point=selected.point_count<3u;
        const int shadow_excluded=evaluated.weapon_flash || (evaluated.type>=10u && evaluated.type<=12u);
        const int shadow_point=!shadow_excluded && selected.shadow_point_count<3u;
        if (evaluated.source==4 && (material_point || shadow_point)) {
            int visible=1;
            if (!shoulder_main && !room_runtime.event_camera_active && (room_runtime.camera.flags&0x10u)) {
                const float aspect[2]={fNaViwAspectW,fNaViwAspectH},offset[2]={2048.0f,2048.0f};
                float point[3],screen[2];
                const float *position=evaluated.work_position;
                for (unsigned axis=0;axis<3;++axis)
                    point[axis]=position[0]*frame_camera->view_matrix[axis]+
                        position[1]*frame_camera->view_matrix[4+axis]+position[2]*frame_camera->view_matrix[8+axis]+
                        frame_camera->view_matrix[12+axis];
                if (recvx_room_light_project(point,aspect,frame_camera->screen_distance,offset,screen) ||
                    recvx_room_light_screen_visible(frame_camera->flags,frame_camera->light_clip_margin,
                        screen[0],screen[1],offset[0],offset[1],&visible)) {
                    if (material_point) {
                        monitor_failure="bhControlLight point projection rejected";
                        return -2;
                    }
                    visible=0;
                }
            }
            if (visible) {
                const RecvxMonitorPointLight point={evaluated,i<base_count?i:i-base_count,
                    (uint8_t)(i>=base_count)};
                if (material_point) {
                    selected.points[selected.point_count++]=point;
                    if (shadow_excluded) ++selected.shadow_points_excluded;
                }
                if (shadow_point) selected.shadow_points[selected.shadow_point_count++]=point;
            }
        }
        if (sys->sp_flg&0x80u) {
            memcpy(light->work_position,evaluated.work_position,sizeof(light->work_position));
            memcpy(light->work_direction,evaluated.work_direction,sizeof(light->work_direction));
            memcpy(light->work_color,evaluated.work_color,sizeof(light->work_color));
            light->work_near_range=evaluated.work_near_range;
            light->work_far_range=evaluated.work_far_range;
        }
    }
    if (!retain_prefix) {
        memcpy(room_runtime.lights,staged_room,sizeof(staged_room));
        memcpy(room_runtime.event_lights,staged_event,sizeof(staged_event));
        sys->random_state=staged_seed;
    }
    /* GM80 returns above and retains the old dirf bit. */
    sys->state_flags=(sys->state_flags&~0x10000u)|(selected.has_directional?0x10000u:0u);
    selected.valid=1u;
    *output=selected;
#ifndef RECVX_DISTRIBUTION
    static int trace_light_owners=-1;
    if (trace_light_owners<0) {
        const char *value=getenv("RECVX_ROOM_LIGHT_TRACE");
        trace_light_owners=value && *value && *value!='0';
    }
    if (trace_light_owners && (sys->eor_ct%30u)==0u)
        for (unsigned i=0;i<selected.point_count;++i) {
            const RecvxMonitorPointLight *point=&selected.points[i];
            const RecvxRoomLightView *light=&point->light;
            fprintf(stderr,"Monitor light owner: boundary=light.frame.owner caller=bhControlLight "
                "room=%u/%u generation=%llu tick=%u cut=%u table=%s record=%u point_slot=%u "
                "type=%u weapon_flash=%u link=%d/%d/%d world=%.5f,%.5f,%.5f rgb=%.5f,%.5f,%.5f "
                "range=%.5f,%.5f special=0x%08x callback=0x%08x\n",
                (unsigned char)sys->stg_no,(unsigned char)sys->rom_no,
                (unsigned long long)recvx_monitor_room_generation(),(unsigned)sys->eor_ct,
                room_runtime.camera.cut_index,point->event?"event":"room",point->record,i,
                light->type,(unsigned)light->weapon_flash,light->link_flags,light->link_number,light->link_object,
                light->work_position[0],light->work_position[1],light->work_position[2],
                light->work_color[0],light->work_color[1],light->work_color[2],
                light->work_near_range,light->work_far_range,sys->sp_flg,sys->cb_flg);
        }
#endif
    recvx_system_frame_log("Monitor Light selected: table=%s directional=%u points=%u clip_margin=%u snapshot=%s\n",
        room_runtime.event_camera_active?"event":"room",selected.has_directional?1u:0u,
        selected.point_count,(unsigned)room_runtime.camera.light_clip_margin,retain_prefix?"call-local":"published");
    return 0;
}

static int monitor_camera_ground(float position[3],char *error,size_t error_size)
{
    const int result=recvx_room_actor_graph_player_ground_position(&room_runtime,position);
    if(result) {
        if(error && error_size)snprintf(error,error_size,
            "camera source ground owner required: result=%d generation=%llu",result,
            (unsigned long long)room_resource_generation);
        return result==RECVX_ROOM_BAD_MODEL?-2:-1;
    }
    return 0;
}

static int monitor_event_camera_apply(unsigned mode, const RecvxRoomEventCameraSelection *selection,
    int cam_set, char *error, size_t error_size)
{
    /* bhCheckCut(1) uses ground only for ordinary CUT selection. */
    const int battle_eye=mode==1u && recvx_camera_battle_eye_release();
    uint32_t color=movie_background;
    float ground[3];const float *source_ground=NULL;
    if(mode==1u && (sys->sp_flg&0x40u) && !battle_eye) {
        const int ground_result=monitor_camera_ground(ground,error,error_size);
        if(ground_result)return ground_result;
        source_ground=ground;
    }
    const int result=recvx_camera_set_event(&room_runtime,mode,player_actor.floor,source_ground,
        &player_action_work,selection,&color,error,error_size);
    if (result) return result;
    if (battle_eye) {
        /* event.c bhCamSet has a final njClipZ after bhCheckCut(1).
         * bhInitCamSet instead keeps the weapon-specific eye depth.
         * Neither replaces the saved ordinary GameNear/GameFar. */
        if (cam_set) {
            const float far_z=(sys->ts_flg&0x200u)?20000.0f:99.0f;
            RecvxRoomCameraView eye;
            if (recvx_room_camera_reclip(&room_runtime.camera,1.0f,far_z,&eye)) {
                if (error && error_size) snprintf(error,error_size,"bhCamSet Battle eye clip malformed");
                return -2;
            }
            njClipZ(-1.0f,-far_z);
            room_runtime.camera=eye;
        }
        fprintf(stderr,"Monitor Battle eye release: caller=%s room=%d/%d generation=%llu "
            "frame=%d weapon=%u cut=%u clip=%.1f/%.1f gm=%08x\n",
            cam_set?"bhCamSet":"bhInitCamSet",sys->stg_no,sys->rom_no,
            (unsigned long long)room_resource_generation,sys->eor_ct,(unsigned)player_action_work.weapon_number,
            (unsigned)room_runtime.camera.cut_index,room_runtime.camera.clip_near,room_runtime.camera.clip_far,
            (unsigned)sys->gm_flg);
    } else if (mode == 1) {
        room_game_clip.near_z = -room_runtime.camera.clip_near;
        room_game_clip.far_z = -room_runtime.camera.clip_far;
        room_game_clip.volume_x = room_runtime.camera.clip_volume_x;
        room_game_clip.volume_y = room_runtime.camera.clip_volume_y;
        room_game_clip.ice = room_runtime.camera.clip_ice;
        room_game_clip_valid = 1;
        fprintf(stderr, "Monitor static clip owner refreshed: near=%.3f far=%.3f\n",
                room_runtime.camera.clip_near, room_runtime.camera.clip_far);
    }
    if (sys->back_color_enabled) { movie_background=color; movie_background_valid=1; }
    return 0;
}

static int monitor_set_camera(void *context, unsigned mode,
    const RecvxRoomEventCameraSelection *selection, char *error, size_t error_size)
{
    (void)context;
    return monitor_event_camera_apply(mode,selection,1,error,error_size);
}

/* bhCk reads the four saved placement bytes at PS2 SYS+0x88 through
 * rm_flg+8 or sp_flg+6 words. Pack them in PS2 little-endian order. */
static int monitor_flag_word_read(void *context, unsigned kind, unsigned word, uint32_t *value)
{
    (void)context;
    if (!value || !((kind == 4u && word == 8u) || (kind == 6u && word == 6u))) return -1;
    if (!sys) return -2;
    *value = (uint32_t)(uint8_t)sys->pos_no |
        ((uint32_t)(uint8_t)sys->cut_no << 8) |
        ((uint32_t)(uint8_t)sys->flr_no << 16) |
        ((uint32_t)(uint8_t)sys->reserve0 << 24);
    return 0;
}

/* Only bhInitCamSet reaches these three source continuations immediately.
 * This projection does not advance CUT/EVC interpolation, enqueue effects or
 * replace an already committed draw context; the later Game pass is distinct. */
static int monitor_init_camera(void *context, char *error, size_t error_size)
{
    (void)context;
    int result = monitor_event_camera_apply(1u,NULL,0,error,error_size);
    if (result) return result;
    RecvxRoomCameraView camera_view = {0};
    result = recvx_camera_control_view(&room_runtime, &camera_view, error, error_size);
    if (result) return result;
    RecvxMonitorLightFrame source_light = {0};
    result = monitor_control_light(&camera_view, &source_light, 1, 0);
    if (result && error && error_size) snprintf(error, error_size, "%s",
        monitor_failure ? monitor_failure : "bhInitCamSet immediate light rejected");
    return result;
}

int recvx_monitor_movie_fog(void) { return movie_fog; }
const RecvxRoomFogState *recvx_monitor_published_fog(void)
{
    return recvx_monitor_room_ready() ? &room_runtime.published_fog : NULL;
}
// 只记录本次 EOR 真的处理过的事件雾。倒计时尚未结束时不能提前发布。
static uint64_t event_fog_generation;
static int event_fog_frame;
int recvx_monitor_eor_fog(void)
{
    const int event_ready=sys && (sys->gm_flg&(0x200000u|0x40u|0x10u))==0x10u &&
        (cam.flg&2u) && !sys->fog_ct && room_runtime.event_camera_active;
    const int result=recvx_camera_eor_fog(&room_runtime, &movie_fog);
    event_fog_generation=event_ready && !result ? room_resource_generation : 0;
    if(event_fog_generation)event_fog_frame=sys->eor_ct;
    return result;
}

// 进门时强制选镜晚于 EOR，事件跨段时逻辑游标又早于当前姿态。
// 只在这两处修正绘制副本，不消费雾请求、倒计时或后续任务的状态。
static int monitor_pair_draw_fog(RecvxMonitorDrawViewContext *view)
{
    if (inventory_active || movie_task.requested ||
        (view->game_flags & (0x200000u|0x40u|0x10u)) != 0x10u) return 0;
    const int entry=room_frame_generation!=view->generation && sys->door_demo_mode==2u &&
        !view->event_camera_active && !(view->camera_flags&2u) && room_runtime.static_camera.valid &&
        view->cut!=UINT32_MAX && sys->fog_ct!=INT_MIN && sys->fog_ct<=1;
    const int segment=view->event_camera_active && (view->camera_flags&2u) &&
        event_fog_generation==view->generation && event_fog_frame==view->frame &&
        (view->event_camera_number!=(uint32_t)cam.evc_no || view->event_camera_key!=(uint32_t)cam.keyf_no);
    if (!entry && !segment) return 0;
    const RecvxRoomCameraView *camera=&view->camera;
    const int enabled=(camera->flags&8u)!=0;
    if (entry && enabled && recvx_camera_entry_fog(&view->camera))return -1;
    const uint32_t color=(view->state_flags&0x100000u)?sys->fog_color:camera->fog_color;
    const float old_near=view->fog.near_z, old_far=view->fog.far_z;
    const int rebuild=enabled && (!view->fog.valid || old_near!=camera->fog_near ||
        old_far!=camera->fog_far || view->fog.color!=color);
    if (!rebuild && view->movie_fog==enabled && ((view->state_flags&2u)!=0)==enabled) return 0;
    if (rebuild) {
        char error[128]={0};
        if (recvx_room_fog_generate(camera->fog_near,camera->fog_far,color,&view->fog,
                error,sizeof(error))!=RECVX_ROOM_OK) {
            fprintf(stderr,"Monitor boundary=camera.draw-fog caller=bhSysCallGame room=%u/%u/%u "
                "generation=%llu frame=%d cut=%u camera=%u key=%u reason=%s\n",
                view->stage,view->room,view->room_case,(unsigned long long)view->generation,
                view->frame,view->cut,view->event_camera_number,view->event_camera_key,error);
            return -1;
        }
    }
    view->movie_fog=enabled;
    view->state_flags=(view->state_flags&~2u)|(enabled?2u:0u);
#ifndef RECVX_DISTRIBUTION
    fprintf(stderr,"Monitor camera draw fog: cause=%s room=%u/%u/%u generation=%llu view=%llu "
        "frame=%d cut=%u camera=%u key=%u enabled=%d old=%.3f/%.3f pose=%.3f/%.3f\n",
        entry?"entry":"event",view->stage,view->room,view->room_case,
        (unsigned long long)view->generation,(unsigned long long)view->view_serial,
        view->frame,view->cut,view->event_camera_number,view->event_camera_key,enabled,
        old_near,old_far,camera->fog_near,camera->fog_far);
#endif
    return 1;
}
static RecvxMonitorShoulderFog shoulder_fog_policy;
static void *shoulder_fog_context;

void recvx_monitor_set_shoulder_fog(RecvxMonitorShoulderFog policy, void *context)
{
    shoulder_fog_policy=policy;
    shoulder_fog_context=context;
}

static int monitor_shoulder_draw_fog(RecvxMonitorDrawViewContext *view)
{
    if (!shoulder_fog_policy || !view->shoulder_view || view->event_camera_active ||
        (view->camera_flags&2u) || (view->game_flags&(0x200000u|0x40u)) ||
        inventory_active || movie_task.requested || !room_runtime.resource ||
        view->movie_fog<0 || (view->movie_fog && !view->fog.valid) ||
        (!view->movie_fog && (view->camera.flags&8u) && !(view->game_flags&0x10u))) return 0;

    RecvxRoomFogState fog={0};
    float reduction=0;
    const int result=shoulder_fog_policy(shoulder_fog_context,view,room_runtime.resource,&fog,&reduction);
    if (result<=0) return result;
    if (!fog.valid || !isfinite(reduction) || reduction<0.0f || reduction>1.0f) return -1;
    /* The scenario owns colour fades even when the camera supplies the range. */
    if ((view->state_flags&0x100000u) && view->fog.valid) fog.color=view->fog.color;
    view->fog=fog;
    view->camera.fog_near=fog.near_z;
    view->camera.fog_far=fog.far_z;
    view->camera.fog_color=fog.color;
    view->shoulder_fog_reduction=reduction;
    view->movie_fog=1;
    view->state_flags|=2u; /* Keep per-model fog exclusions paired with the draw copy. */
    return 1;
}

int recvx_monitor_render_background(uint32_t *color)
{
    if (!color || !movie_background_valid) return 0;
    *color = movie_background;
    return 1;
}
int recvx_monitor_publish_background(void *context)
{
    (void)context;
    if (!sys || !room_runtime.resource || !room_runtime.camera.valid) return 1;
    RecvxBackgroundInput input = {0};
    input.stage = (unsigned char)sys->stg_no;
    input.room = (unsigned char)sys->rom_no;
    input.room_case = (unsigned char)sys->rcase;
    input.event_camera = (sys->state_flags & 1u) != 0;
    /* st_flg mask0x1 also covers bhSetFixedCut. EOR reads CAM_WORK.evc_no
     * even then; a displaced host EVC snapshot is not a source dependency. */
    input.camera_number = input.event_camera ? (unsigned)cam.evc_no : room_runtime.static_camera.cut_index;
    input.room_color = room_runtime.state.background_color;
    input.fog_color = room_runtime.camera.fog_color;
    memcpy(input.event_flags,sys->event_flags,sizeof(input.event_flags));
    uint32_t color;
    const int result = recvx_background_select(&input,&color);
    if (result) return result;
    movie_background = color; movie_background_valid = 1;
    sys->back_color_enabled=1;
    fprintf(stderr,"EOR background published: camera=%s number=%u room_color=0x%08x selected=0x%08x source=bhChangeBackColor\n",
            input.event_camera ? "event" : "static",input.camera_number,input.room_color,color);
    return 0;
}
const RecvxGunSparkWork *recvx_monitor_gun_spark(unsigned slot) {
    if(slot>=RECVX_EFFECT_INSTANCE_CAPACITY || !gun_sparks.slots[slot].active ||
       !gun_sparks.slots[slot].initialized ||
       !(effect_instances.instances[slot].flags&1u) ||
       effect_instances.instances[slot].id!=308u)return NULL;
    return &gun_sparks.slots[slot];
}
/* Footstep/weapon sound may precede a later source/projection rejection in either
 * Game or Event. Keep that task from importing and replaying the old cadence. */
/* Effect controllers can consume RNG/write SYS before any sound is reached.
 * Keep their Game prefix across type100 WAITING and all later task rejection;
 * only successful Game completion or accepted room retirement releases it. */
static unsigned game_effect_prefix, game_effect_prefix_failed;
static unsigned game_player_death_prefix, game_player_death_failed;
static int monitor_source_sound_task_result(int accepted)
{
    recvx_game_sound_enemy_task_result(&game_sound_context,accepted);
    recvx_game_sound_object_task_result(&game_sound_context,accepted);
    recvx_game_sound_user_task_result(&game_sound_context,accepted);
    if(!accepted && game_sound_context.source_sound_prefix)
        game_sound_context.source_sound_failed=1u;
    if(!accepted)recvx_room_actor_graph_player_head_result(&room_runtime,0);
    if(!accepted && game_effect_prefix)game_effect_prefix_failed=1u;
    if(!accepted && game_player_death_prefix)game_player_death_failed=1u;
    if(accepted)game_sound_context.source_sound_prefix=0u;
    return accepted;
}

static int monitor_player_footstep(void *context, unsigned type, unsigned floor)
{
    RecvxGameSoundContext *sound = context;
    if (!sound || !sys || type > 1u || floor > 4u) {
        fprintf(stderr, "Monitor player footstep parameters required: type=%u floor=%u\n", type, floor);
        return -2;
    }
    /* Syukan reads live SYS; camera/player coordinates retain task snapshots. */
    sound->game_flags = sys->gm_flg;
    const int result = recvx_game_sound_play_footstep(sound,type,floor,0u,1u,
        sound->player_position);
    fprintf(stderr, "Monitor player footstep delivery: type=%u floor=%u result=%d "
        "request_phase=pre-motion publication_phase=validated-frame player_position=%.6f,%.6f,%.6f\n",
        type, floor, result, sound->player_position[0], sound->player_position[1], sound->player_position[2]);
    return result; /* Source prefixes are terminal on failure, never WAITING. */
}

static int monitor_event_foot_se(void *context, unsigned floor_sound, unsigned type,
                                 unsigned enabled, unsigned actor, const float position[3])
{
    RecvxGameSoundContext *sound = context;
    const int alias_control = type == 0x9eu && !enabled && !actor;
    if (!sound || !position || actor >= 3u || (type > 3u && !alias_control) ||
        floor_sound > 127u || enabled > 1u)
        return -2;
    /* Keep the prior Event control-failure gate before any new source prefix. */
    const int refused = recvx_system_sound_control_status();
    if (refused) return refused;
    if (!sys) return -1;
    sound->game_flags = sys->gm_flg;
    /* Flag0 still reaches source spatial/slot/control writes and ListNo=-1.
     * Ordinary and Event footsteps share RequestInfo, SYS RNG and port owners. */
    const int result = recvx_game_sound_play_footstep(sound, type, floor_sound,
        actor, enabled, position);
    fprintf(stderr, "Monitor event footstep delivery: actor=%u type=%u floor=%u enabled=%u result=%d "
                    "position=%.6f,%.6f,%.6f source=bhFootSeCall owner=complete-footstep\n",
            actor, type, floor_sound, enabled, result, position[0], position[1], position[2]);
    return result; /* A source prefix cannot WAIT or replay after refusal. */
}
typedef struct MonitorFootstepEffectContext {
    RecvxGameSoundContext *sound;
    RecvxEffectInstancePool *effects;
} MonitorFootstepEffectContext;

/* bhCPM2_act_run/wlk/bak and quick-turn retirement emit the ordinary step
 * and bhSetWaterSplash3 as one source-side cadence. Floor flg2 bit8 emits
 * only id11 x2; id108 belongs to the separate deep-water stflg branch.
 * Stage all effect instances first, then submit the
 * sound, and publish the pool only after both owners accept the request. */
static int monitor_player_footstep_effect(void *context, unsigned type, unsigned floor,
    unsigned effect, const float position[3], int32_t angle_y)
{
    MonitorFootstepEffectContext *owner = context;
    if (!owner || !owner->sound || !owner->effects || !position ||
        type > 1u || floor > 4u || effect > 255u) {
        fprintf(stderr, "Monitor floor footstep parameters required: type=%u floor=%u effect=%u\n",
            type, floor, effect);
        return -2;
    }
    RecvxEffectInstancePool staged = *owner->effects;
    RecvxEffectSpawn spawn = {0};
    for (unsigned side = 0; side < 2u; ++side) {
        memset(&spawn, 0, sizeof(spawn));
        spawn.flags = 1u;
        spawn.id = 11u;
        spawn.type = (uint16_t)effect;
        spawn.angle_y = (int16_t)((uint32_t)angle_y + (side ? (uint32_t)-16384 : 16384u));
        memcpy(spawn.position, position, sizeof(spawn.position));
        spawn.scale[0] = spawn.scale[1] = spawn.scale[2] = 0.8f;
        {
            const int result = recvx_effect_set_table(&staged, &spawn);
            if (result < 0) {
                unsigned active = 0, transient = 0;
                for (unsigned slot = 0; slot < RECVX_EFFECT_INSTANCE_CAPACITY; ++slot) {
                    const RecvxEffectInstance *instance = &owner->effects->instances[slot];
                    if (instance->flags & 3u) {
                        ++active;
                        if (instance->id == 11u || instance->id == 108u) ++transient;
                    }
                }
                fprintf(stderr, "Monitor footstep effect staging failed: id=%u type=%u result=%d "
                    "active=%u transient=%u capacity=%u phase=effect-11\n",
                    spawn.id, spawn.type, result, active, transient,
                    (unsigned)RECVX_EFFECT_INSTANCE_CAPACITY);
                for (unsigned slot = 0; slot < RECVX_EFFECT_INSTANCE_CAPACITY; ++slot) {
                    const RecvxEffectInstance *instance = &owner->effects->instances[slot];
                    if (instance->flags & 3u)
                        fprintf(stderr, "Monitor footstep effect active: slot=%u id=%u type=%u "
                            "flags=0x%08x status=0x%08x mode=%u animation=%u\n",
                            slot, instance->id, instance->type, instance->flags,
                            instance->status_flags, instance->mode, instance->animation_index);
                }
                return -2;
            }
            staged.instances[result].native_owner = RECVX_EFFECT_NATIVE_OWNER_FOOTSTEP;
        }
    }
    const int sound_result = monitor_player_footstep(owner->sound, type, floor);
    if (sound_result) return sound_result;
    *owner->effects = staged;
    fprintf(stderr, "Monitor floor footstep effect committed: type=%u floor=%u effect=%u "
        "position=%.3f,%.3f,%.3f angle=%d effects=11x2 scope=production-cpu-publication\n",
        type, floor, effect, position[0], position[1], position[2], angle_y);
    return 0;
}

static int monitor_player_stair_call(int begin, unsigned index, unsigned down,
    char *error, size_t error_size)
{
    RecvxActorGraphFrameInput input;
    if (!monitor_actor_graph_input(&input)) {
        if (error && error_size) snprintf(error, error_size, "player.dimensions: SYS identity required");
        return -2;
    }
    player_floor_state.callback_flags=sys->cb_flg;
    const int result=recvx_room_actor_graph_player_stair(&room_runtime,&input,
        begin,index,down,&player_floor_state,error,error_size);
    if(result)return result==RECVX_ROOM_REQUIRED?-2:-1;
    sys->player_flags=player_action_work.flags;
    sys->player_status_flags=player_stflg;
    sys->player_flags2=player_actor.flags2;
    sys->state_flags|=4u;
    sys->cb_flg=(sys->cb_flg&~0x08000200u)|(player_floor_state.callback_flags&0x08000200u);
    event_runtime.floor_index=(uint32_t)player_floor_state.floor_index;
    if(player_weapons.control_failed) {
        if(error && error_size)snprintf(error,error_size,"equipment hands retained source prefix");
        return -2;
    }
    if(player_weapons.initialized) {
        const int pose=recvx_player_weapon_pose(&player_weapons,error,error_size);
        if(pose)return pose==RECVX_ROOM_REQUIRED?-2:-1;
    }
    return 0;
}

static int monitor_player_kaidan_motion(void *context, unsigned flg, unsigned idx,
    char *error, size_t error_size)
{
    (void)context;
    return monitor_player_stair_call(2,idx,flg,error,error_size);
}

static int monitor_player_staircase_tick(void)
{
    char error[192]={0};
    if(monitor_player_stair_call(0,0,0,error,sizeof(error))) {
        fprintf(stderr,"Monitor original player stair required: %s\n",error);
        return -1;
    }
    return 0;
}

/* Selected enemy reactions retain the original player common tail. Enemy
 * control already produced the reaction root before this player slot. */
static int monitor_player_non_action_tick(char *error, size_t error_size)
{
    if(!sys || !recvx_player_control_gate(sys->sp_flg,player_stflg))return 1;
    RecvxActorGraphFrameInput input;
    if(!monitor_actor_graph_input(&input) ||
       recvx_room_actor_graph_player_non_action(&room_runtime,&input,error,error_size))return 0;
    sys->player_flags=player_action_work.flags;
    sys->player_status_flags=player_stflg;sys->player_flags2=player_actor.flags2;
    return 1;
}
static int event_initialized;
/* A rejected source prefix is not a transaction. Only room/session retirement
 * clears this latch; phase8 must not rebind or replay an accepted prefix. */
static int event_init_attempted;
/* Attachment remains published while task21 completes the bank queue.
 * Retired with the room; never reset by another binding attempt. */
static struct {
    uint64_t generation, bank_generation;
    unsigned door, arrival_attempted, complete;
    unsigned saved_entry;
    unsigned bank_accepted, bank_key;
    RecvxEnemyShotSource enemy_shot;
    int failure;
} room_sound_resume;
static uint64_t crane_sound_generation;
/* Room-generation receipts for irreversible FinishRoom arena/source work. */
static uint64_t room_finish_work_attempted, room_finish_work_committed;

typedef struct MonitorRoomMaterial {
    struct MonitorRoomMaterial *next;
    unsigned char *data;
    RecvxRoomSkinView *skin;
    RecvxRoomSkinVertex *skin_vertices;
    size_t size;
    uint32_t source_offset;
    uint64_t generation;
} MonitorRoomMaterial;
static MonitorRoomMaterial *room_materials;
static unsigned room_object_prefix_failed; /* A failed object alpha/model tail cannot replay. */
static unsigned room_item_prefix_failed; /* Original item backup/RNG/material/model prefix. */

/* Only the accepted common GPU retirement gate calls this release. Failed
 * initialization may retain a partial chain; every alias is merely a view. */
static void monitor_room_materials_release(void)
{
    for (unsigned item = 0; item < 2u; ++item) {
        const unsigned count = item ? room_runtime.item_count : room_runtime.object_count;
        const unsigned limit = item ? RECVX_ROOM_RUNTIME_MAX_ITEMS : RECVX_ROOM_RUNTIME_MAX_OBJECTS;
        for (unsigned index = 0; index < count && index < limit; ++index) {
            RecvxRoomEntityView *entity = item ? &room_runtime.items[index] : &room_runtime.objects[index];
            entity->material_data = NULL;
            entity->material_size = 0;
            entity->skin = NULL; entity->skin_vertices = NULL;
        }
    }
    while (room_materials) {
        MonitorRoomMaterial *owner = room_materials;
        room_materials = owner->next;
        free(owner->skin_vertices); free(owner->skin);
        free(owner->data);
        free(owner);
    }
    room_object_prefix_failed = 0;
    room_item_prefix_failed = 0;
}


static const char *event_init_stage = "not-entered";

static void monitor_head_release_enemy(void)
{
    player_hair.enemy_room = NULL;
    player_hair.enemy_slot = 0;
    memset(&player_hair.enemy_identity, 0, sizeof(player_hair.enemy_identity));
    player_hair.enemy_identity_valid = 0;
}

/* bhFinishRoom publishes MSP/LSP and the room/enemy motion banks into the
 * live room runtime.  Those pointers borrow the room generation arena and
 * must be revoked together with the actor graph before that arena is reused.
 * Keep this as one retirement seam so initial entry, return entry and detach
 * cannot leave an old ID-cache bank looking like a current owner. */
static void monitor_room_motion_borrows_retire(void)
{
    /* Event Common24/34 can bind the session hands to this room arena.
     * Revoke before arena reuse on initial/return/Load/detach alike. */
    for (unsigned i = 0; i < 2u; ++i) {
        player_weapons.hands[i].motion.motion_bank = NULL;
        player_weapons.hands[i].motion.previous_motion_bank = NULL;
        player_weapons.hands[i].motion.motion_type = NULL;
    }
    /* Hair Common24/34 borrows the same room arena; the installed hair
     * survives room changes, so revoke both selected and interpolation banks. */
    player_hair.animation.motion_bank = NULL;
    player_hair.animation.previous_motion_bank = NULL;
    player_hair.animation.motion_type = NULL;
    /* A reserved, inactive slot has no bhInitRoomChangePlayer rebind.
     * Retire only a departing enemy link, including a skipped restore. */
    if (!player_hair.installed && player_hair.enemy_room)
        monitor_head_release_enemy();
    /* Enemy-linked EXP came from this room arena. Preserve source flags/mode,
     * revoke before rewind and require a real reinstall before reuse. */
    if (player_hair.exp_room_generation) {
        player_hair.exp0 = NULL;
        player_hair.exp3 = NULL;
    }
    if (room_runtime.enemy_count <= RECVX_ROOM_RUNTIME_MAX_ENEMIES) {
        for (uint32_t i = 0; i < room_runtime.enemy_count; ++i) {
            const uint32_t slot = room_runtime.enemy_pool_slot[i];
            if (slot < RECVX_ROOM_RUNTIME_MAX_ENEMIES) {
                room_runtime.actor_state[slot].motion_bank = NULL;
                room_runtime.actor_state[slot].previous_motion_bank = NULL;
            }
            room_runtime.motion.enemy_banks[i] = NULL;
        }
    }
    for (uint32_t i = 0; i < RECVX_ROOM_RUNTIME_MAX_ITEMS; ++i) {
        room_runtime.item_motion_state[i].motion_bank = NULL;
        room_runtime.item_motion_state[i].previous_motion_bank = NULL;
    }
    if (room_runtime.object_motion_state) {
        for (size_t i = 0; i < room_runtime.object_motion_capacity; ++i) {
            room_runtime.object_motion_state[i].motion_bank = NULL;
            room_runtime.object_motion_state[i].previous_motion_bank = NULL;
        }
    }
    /* FinishRoom model work, node flags and entity poses borrow the room-generation
     * arena. Revoke every consumer view before arena reuse. */
    for (uint32_t i = 0; i < room_runtime.enemy_count && i < RECVX_ROOM_RUNTIME_MAX_ENEMIES; ++i) {
        RecvxRoomEnemyContainer *enemy = &room_runtime.enemy_models[i];
        const uint32_t slot = room_runtime.enemy_pool_slot[i];
        if (slot < RECVX_ROOM_RUNTIME_MAX_ENEMIES) {
            room_runtime.enemy_state[slot].active_nodes = NULL;
            room_runtime.actor_state[slot].mask_context = NULL;
        }
        for (uint32_t model = 0; model < enemy->model_count && model < RECVX_ROOM_ENEMY_MAX_MODELS; ++model) {
            RecvxRoomEnemyModel *view = &enemy->models[model];
            view->object_work = NULL; view->pose = NULL;
            view->mask_workspace = NULL; view->face_hierarchy = NULL;
            view->skin = NULL; view->skin_vertices = NULL; view->face_vertices = NULL;
            view->skinned_vertices = NULL; view->mask_control = NULL;
            view->node_flags.values = NULL; view->node_flags.count = 0;
            view->mask_nodes.values = NULL; view->mask_nodes.count = 0;
        }
    }
    for (uint32_t i = 0; i < room_runtime.object_count && i < RECVX_ROOM_RUNTIME_MAX_OBJECTS; ++i) {
        room_runtime.objects[i].object_work = NULL; room_runtime.objects[i].pose = NULL;
        room_runtime.object_state[i].active_nodes = NULL;
        room_runtime.objects[i].node_flags.values = NULL; room_runtime.objects[i].node_flags.count = 0;
    }
    for (uint32_t i = 0; i < room_runtime.item_count && i < RECVX_ROOM_RUNTIME_MAX_ITEMS; ++i) {
        room_runtime.items[i].object_work = NULL; room_runtime.items[i].pose = NULL;
        room_runtime.item_state[i].active_nodes = NULL;
        room_runtime.items[i].node_flags.values = NULL; room_runtime.items[i].node_flags.count = 0;
    }
    room_runtime.object_work = NULL;
    room_runtime.object_work_attempted = room_runtime.object_work_bound = 0;
    room_runtime.object_motion_state = NULL;
    room_runtime.object_motion_capacity = 0;
    room_runtime.motion.room_bank = NULL;
    memset(room_runtime.motion.enemy_id_cache, 0,
        sizeof(room_runtime.motion.enemy_id_cache));
    room_runtime.motion.msp_offset = 0;
    room_runtime.motion.lsp_offset = 0;
    room_runtime.motion.source_msp_offset = 0;
    room_runtime.motion.source_lsp_offset = 0;
    room_runtime.motion.streams_pending = 0;
}

/* bhInitReadRDT clears source room tables/ROM_WORK before their storage is
 * reused. Revoke native borrowed projections at the accepted retirement seam;
 * do not let a later texture/attachment failure expose the departure scripts. */
static void monitor_room_borrows_retire(void)
{
    duel_generation = 0;
    monitor_map_retire();
    /* Retire the failed-call receipt, preserving source BSS slot switches. */
    monitor_draw_view_retire();
    monitor_room_motion_borrows_retire();
    /* Invalidate room-object parents before reusing the room table. The hand
     * remains installed and an authored detach still consumes its own fields. */
    room_runtime.equipment_parent_generation = 0;
    game_sound_context.source_sound_failed = game_sound_context.source_sound_prefix = 0;
    game_effect_prefix = game_effect_prefix_failed = 0;
    game_player_death_prefix = game_player_death_failed = 0;
    game_sound_context.camera_valid=0;
    game_sound_context.occlusion_generation=0;
    game_sound_context.sound_collision=NULL;
    game_sound_context.sound_collision_context=NULL;
    room_publication_generation = 0;
    room_frame_generation = 0;
    event_initialized = 0;
    event_init_attempted = 0;
    memset(&room_sound_resume, 0, sizeof(room_sound_resume));
    crane_sound_generation=0;
    recvx_system_task_continuation_retire();
    pending_reload_weapon=0;
    fire_mode_notice=fire_mode_request=0;
    rifle_shoulder=rifle_toggle_pending=0;
    shoulder_retire();
    shoulder_mesh_release();
    memset(&item_box_resume, 0, sizeof(item_box_resume));
    object_control_index = object_control_count = 0;
    room_runtime.object_draw_list_generation=0;
    memset(room_runtime.object_draw_list_count,0,sizeof(room_runtime.object_draw_list_count));
    item_box_invocation_serial = 0;
    item_box_player_gate = item_box_player_control_executed = 0;
    item_box_player_passes = 0;
    room_finish_work_attempted = room_finish_work_committed = 0;
    room_player_attempted = room_player_committed = 0;
    player_change_generation = 0; player_change_failure = NULL;
    room_runtime.effect_pool = NULL;
    event_init_stage = "not-entered";
    memset(&room_finish_collision, 0, sizeof(room_finish_collision));
    player_sleep_tail=0;
    memset(&event_runtime, 0, sizeof(event_runtime));
    event_runtime.task = -1;
    memset(&message_draws, 0, sizeof(message_draws));
    memset(&inventory_name_draws, 0, sizeof(inventory_name_draws));
    inventory_name_ready = 0;
    memset(&light_frame, 0, sizeof(light_frame));
    room_game_clip_valid = 0;
    if (!sys) return;
    sys->room_view = NULL;
    sys->room_geometry = NULL;
    sys->room_runtime = NULL;
    sys->room_player_placement = NULL;
    sys->room_model_objects = 0;
    sys->room_geometry_vertices = 0;
    sys->room_geometry_indices = 0;
    sys->room_finish_committed = 0;
    sys->room_finish_new_game = 0;
}

static int monitor_room_publication_matches(void)
{
    return sys && room_publication_generation != 0 &&
        room_publication_generation == room_resource_generation &&
        sys->room_view == &room_view && sys->room_geometry == &room_geometry &&
        sys->room_runtime == &room_runtime &&
        sys->room_player_placement == &room_runtime.player_placement &&
        room_runtime.resource == &room_view && room_view.data == room_expanded;
}
static int monitor_finish_collision_bind(void)
{
    char error[160] = {0};
    if (recvx_room_bind_collision(&room_view, room_finish_collision.records,
            room_finish_collision.count, &room_runtime.collision, error, sizeof(error))) {
        fprintf(stderr, "Monitor boundary=room.finish-collision caller=bhFinishRoom "
            "generation=%llu allocation=retained source_flags=retained reason=%s\n",
            (unsigned long long)room_resource_generation, error);
        monitor_failure = "bhFinishRoom collision reset";
        return 0;
    }
    if (merc_title_session && recvx_merc_arena_layout(&merc_route, &room_runtime)) {
        monitor_failure = "merc.arena.layout at bhFinishRoom";
        return 0;
    }
    return 1;
}

static int monitor_finish_collision(void)
{
    const size_t count = (size_t)room_view.counts[6] + room_view.counts[7] + room_view.counts[8];
    if (!room_resource_generation || room_runtime.resource != &room_view ||
        count > (size_t)INT_MAX / sizeof(RecvxRoomCollisionRecord)) {
        monitor_failure = "bhFinishRoom collision storage owner/size";
        return 0;
    }
    if (room_finish_collision.generation) {
        if (room_finish_collision.generation != room_resource_generation ||
            room_finish_collision.count != count || (count && !room_finish_collision.records)) {
            monitor_failure = "bhFinishRoom collision allocation generation";
            return 0;
        }
    } else {
        for (unsigned group = 0; group < 3u; ++group)
            if (room_runtime.collision.counts[group] || room_runtime.collision.records[group]) {
                monitor_failure = "bhFinishRoom collision already owned";
                return 0;
            }
        RecvxRoomCollisionRecord *records = count ?
            (RecvxRoomCollisionRecord *)bhGetFreeMemory((int)(count * sizeof(*records)), 32) : NULL;
        if (count && !records) {
            monitor_failure = "bhFinishRoom collision allocation required";
            return 0;
        }
        room_finish_collision.records = records;
        room_finish_collision.count = count;
        room_finish_collision.generation = room_resource_generation;
    }
    if (room_finish_collision.accepted) {
        size_t offset = 0;
        for (unsigned group = 0; group < 3u; ++group) {
            const uint32_t expected = room_view.counts[6u + group];
            RecvxRoomCollisionRecord *records = expected ? room_finish_collision.records + offset : NULL;
            if (room_runtime.collision.counts[group] != expected ||
                room_runtime.collision.records[group] != records) {
                monitor_failure = "bhFinishRoom collision accepted borrow changed";
                return 0;
            }
            offset += expected;
        }
        return 1;
    }
    /* Allocation admission is host-only. Once entered, preserve the original
     * flag writes even when malformed records reject at the reset service. */
    const uint32_t before_game = sys->gm_flg, before_pad = sys->pad_on;
    if (!source_bhFinishRoomCollision()) return 0;
    room_finish_collision.accepted = 1;
    fprintf(stderr, "Monitor finish-room collision accepted: generation=%llu walls=%u misc=%u floors=%u "
        "host_bytes=%zu gm=0x%08x->0x%08x pad=0x%08x->0x%08x retry=reuse\n",
        (unsigned long long)room_resource_generation, room_runtime.collision.counts[0],
        room_runtime.collision.counts[1], room_runtime.collision.counts[2], count * sizeof(RecvxRoomCollisionRecord),
        before_game, sys->gm_flg, before_pad, sys->pad_on);
    return 1;
}

/* The room camera snapshot is a native prerequisite for the source
 * bhSetPlayer forced-CUT call.  Door-return keeps its source path and only
 * uses this helper after bhInitRoomChangePlayer/body preparation. */
static int monitor_prepare_room_player_camera(const RecvxRoomPlayerPlacement *placement,
    char *error, size_t error_size)
{
    if (!placement || recvx_room_camera_initial_at(&room_view, placement->position[0], placement->position[1],
            placement->position[2], placement->floor, cam.ncut, &room_runtime.camera, error, error_size) != RECVX_ROOM_OK) {
        fprintf(stderr, "Monitor room camera failed: %s\n", error ? error : "camera snapshot");
        monitor_failure = "room CUT camera snapshot";
        return 0;
    }
    if (error && error_size) error[0] = 0;
    RecvxEventCameraClip initial_clip;
    RecvxRoomCameraView initial_reclip, initial_camera;
    const int clip_result = recvx_room_camera_clip((unsigned char)sys->stg_no, (unsigned char)sys->rom_no,
        room_runtime.camera.cut_index, cam.flg, sys->room_ice, &initial_clip);
    if (!clip_result) sys->room_ice = (unsigned char)initial_clip.ice;
    if (clip_result || recvx_room_camera_reclip(&room_runtime.camera, -initial_clip.near_z,
            -initial_clip.far_z, &initial_reclip) || recvx_room_camera_apply_clip(&initial_reclip,
            initial_clip.volume_x, initial_clip.volume_y, initial_clip.ice, &initial_camera,
            error, error_size)) {
        fprintf(stderr, "Native boundary failure: boundary=room.cut.clip caller=bhInitRoomChangePlayer/bhSetPlayer "
            "stage=%u room=%u case=%u generation=%llu cut=%u selector_result=%d reason=%s\n",
            (unsigned)(uint8_t)sys->stg_no, (unsigned)(uint8_t)sys->rom_no, (unsigned)(uint8_t)sys->rcase,
            (unsigned long long)room_resource_generation, room_runtime.camera.cut_index, clip_result,
            error && error_size && error[0] ? error : "clip selector or projection");
        monitor_failure = "room CUT clip/volume consumer required";
        return 0;
    }
    room_runtime.camera = initial_camera;
    room_game_clip = initial_clip;
    room_game_clip_valid = 1;
    room_runtime.static_camera = room_runtime.camera;
    if (recvx_camera_start_active(&room_runtime, placement->global_position, placement->floor,
            &player_action_work, error, error_size)) {
        fprintf(stderr, "Monitor room source camera rejected: %s\n", error ? error : "active CUT");
        monitor_failure = "room active CUT initialization required";
        return 0;
    }
    monitor_room_change_fog_handoff();
    room_runtime.event_camera_active = 0;
    memset(&room_runtime.event_camera_controller, 0, sizeof(room_runtime.event_camera_controller));
    return 1;
}

/* The source forced CUT owns visibility, light selection and the EOR fog
 * request together. Reuse it at accepted entry/reveal boundaries, then refresh
 * the native clip view from that same camera; never derive a second mask. */
static int monitor_publish_entry_cut(const char *caller)
{
    char error[192] = {0};
    float ground[3];
    const int ground_result=monitor_camera_ground(ground,error,sizeof(error));
    const int result = ground_result ? ground_result : recvx_camera_check_player_cut_forced(&room_runtime,
        ground, player_actor.floor, &player_action_work, error, sizeof(error));
    if (result) {
        fprintf(stderr, "Monitor boundary=camera.entry-cut caller=%s room=%d/%d/%d generation=%llu "
            "result=%d reason=%s source_writes=retained replay=refused\n",
            caller, sys->stg_no, sys->rom_no, sys->rcase,
            (unsigned long long)room_resource_generation, result, error);
        monitor_failure = "entry/reveal forced CUT owner required";
        return 0;
    }
    room_game_clip.near_z = -room_runtime.camera.clip_near;
    room_game_clip.far_z = -room_runtime.camera.clip_far;
    room_game_clip.volume_x = room_runtime.camera.clip_volume_x;
    room_game_clip.volume_y = room_runtime.camera.clip_volume_y;
    room_game_clip.ice = room_runtime.camera.clip_ice;
    room_game_clip_valid = 1;
    return 1;
}

int recvx_monitor_finish_room_new_game(void)
{
    /* Zero-wall rooms legitimately publish collision.records[0]==NULL; the
     * accepted receipt (generation-tagged) is the collision-binding witness. */
    if (!sys || !room_runtime.resource ||
        !room_finish_collision.accepted ||
        room_finish_collision.generation != room_resource_generation ||
        !room_runtime.player_placement.valid || !room_runtime.camera.valid ||
        !room_runtime.effects_bound ||
        /* Source FinishRoom also initializes rooms with zero enemy records. */
        !room_runtime.object_work_bound ||
        (!room_runtime.object_work_count && (room_runtime.enemy_count ||
            room_runtime.object_count > 4u || room_runtime.item_count)) ||
        sys->room_finish_committed || !sys->room_finish_new_game)
        return 0;
    for (unsigned i = 0; i < room_runtime.enemy_count; ++i) {
        if (!(room_runtime.enemies[i].flags & 1u)) continue;
        const unsigned slot = room_runtime.enemy_pool_slot[i];
        if (slot >= room_runtime.enemy_pool_count ||
            !room_runtime.actor_state[slot].motion_bank ||
            !room_runtime.enemy_models[i].model_count)
            return 0;
    }
    sys->fade_an = 255.0f;
    sys->pt_flg = UINT32_MAX;
    sys->fade_rn = sys->fade_gn = sys->fade_bn = 0;
    bhSetScreenFade(0, 10.0f);
    sys->sp_flg = 0xffffffffu;
    sys->ss_flg &= ~0x100u;
    memset(sys->player_mode, 0, sizeof(sys->player_mode));
    source_bhFinishRoomCommonTail();
    sys->room_finish_committed = 1;
    fprintf(stderr, "Monitor bhFinishRoom New Game tail committed: sp=0x%08x ss=0x%08x gm=0x%08x ts=0x%08x previous=%d/%d/%d/%d player_mode=0/0/0/0\n",
            sys->sp_flg, sys->ss_flg, sys->gm_flg, sys->ts_flg,
            sys->stg_nob, sys->rom_nob, sys->pos_nob, sys->rcase_b);
    return 1;
}

static int monitor_finish_room_change(void)
{
    if (!sys || !door_room_load_pending || !room_runtime.resource ||
        !room_runtime.player_placement.valid || !room_runtime.camera.valid ||
        !room_runtime.event_pointer_valid)
        return 0;
    /* bhFinishRoom's common tail is also required after bhInitRoomChangePlayer:
     * publish the new room as the previous-room baseline only after every
     * attach consumer has succeeded. */
    source_bhFinishRoomCommonTail();
    sys->room_finish_committed = 1;
    fprintf(stderr, "Monitor bhFinishRoom room-change tail committed: gm=0x%08x ts=0x%08x previous=%d/%d/%d/%d\n",
        sys->gm_flg, sys->ts_flg, sys->stg_nob, sys->rom_nob,
        sys->pos_nob, sys->rcase_b);
    return 1;
}

int recvx_monitor_bind_model_textures(RecvxMonitorModelTextures publish, void *context)
{
    if (!source || !publish || model_textures_publish || player_gpu_count) return 0;
    model_textures_publish = publish;
    model_textures_context = context;
    return 1;
}

int recvx_monitor_bind_room_model_textures(RecvxMonitorRoomModelTextures publish, void *context)
{
    if (!source || !publish || room_model_textures_publish || room_model_lists) return 0;
    room_model_textures_publish = publish;
    room_model_textures_context = context;
    return 1;
}

int recvx_monitor_bind_effect_frame_host(const RecvxMonitorEffectFrameHost *host,void *context)
{
    if(!source || !host || effect_frame_host.begin || effect_frame_attempt || effect_frame_failed ||
       full_heat_pending || full_heat_failed ||
       !host->begin || !host->texture || !host->projection || !host->emit3d ||
       !host->emit2d || !host->emit_crane || !host->finish)return 0;
    effect_frame_host=*host;effect_frame_host_context=context;return 1;
}

int recvx_monitor_bind_door_present(RecvxMonitorDoorPresent present, void *context)
{
    if (!source || !present || door_present) return 0;
    door_present=present;door_present_context=context;return 1;
}
int recvx_monitor_door_frame(const RecvxDoorResource **resource, const RecvxDoorFrame **frame)
{
    if (!resource || !frame || !door_frame_valid || !door_resource) return 0;
    *resource=door_resource;*frame=&door_frame;return 1;
}

int recvx_monitor_bind_palette(RecvxMonitorPalette publish, void *context)
{
    if (!publish || palette_publish) return 0;
    palette_publish = publish;
    palette_context = context;
    return 1;
}

int recvx_monitor_bind_room_restore(RecvxMonitorRoomRestore publish, void *context)
{
    if (!source || !publish || room_restore_publish) return 0;
    room_restore_publish = publish;
    room_restore_context = context;
    return 1;
}

int recvx_monitor_restore_room_resources(void)
{
    /* Isolated device inspection must not consume production source restore. */
    if(inventory_room_save)return RECVX_ROOM_REQUIRED;
    if (room_model_gpu_retired) {
        monitor_failure = "Monitor room source retirement already accepted; modal restore refused";
        return RECVX_ROOM_REQUIRED;
    }
    if (!room_restore_publish || !inventory_room_backup || !inventory_room_count || inventory_room_count > RECVX_ROOM_GPU_TEXTURE_CAPACITY ||
        inventory_palettes.active != 1) return RECVX_ROOM_REQUIRED;
    RecvxInventoryPalettes restored = inventory_palettes;
    if (recvx_inventory_palettes_pop(&restored)) return RECVX_ROOM_BAD_ARGUMENT;
    const RecvxModelTexture *textures[RECVX_ROOM_GPU_TEXTURE_CAPACITY];
    for (unsigned index = 0; index < inventory_room_count; ++index)
        textures[index] = &inventory_room_backup[index];
    if (!room_main_textures || room_main_texture_generation != room_resource_generation ||
        room_main_texture_count != inventory_room_count) return RECVX_ROOM_REQUIRED;
    const int result = room_restore_publish(room_restore_context, textures, inventory_room_count,
        restored.words, restored.known, 1024);
    if (!result) room_main_gpu_count = room_main_texture_count;
    return result;
}

static void monitor_source_palette_mark(uint64_t generation, unsigned palette_count)
{
    if (!palette_count) return;
    if (source_palette_generation != generation)
        fprintf(stderr, "Monitor source palette dirty: generation=%llu palettes=%u owner=room/source\n",
            (unsigned long long)generation, palette_count);
    source_palette_generation = generation;
    source_palette_publish_pending = 1;
}

int recvx_monitor_publish_palette(void)
{
    const RecvxInventoryPalettes *owner = inventory_palettes.active ?
        &inventory_palettes : &source_palettes;
    if (!palette_publish || !owner->active) return RECVX_ROOM_REQUIRED;
    if (!inventory_palettes.active && !source_palette_publish_pending &&
        source_palette_published_generation == source_palette_generation)
        return RECVX_ROOM_OK;
    if (!inventory_palettes.active && source_palette_generation &&
        source_palette_generation != room_resource_generation) {
        monitor_failure = "Monitor source palette generation required";
        return RECVX_ROOM_REQUIRED;
    }
    const int result = palette_publish(palette_context, owner->words,
                                       owner->known, 1024);
    if (result) {
        source_palette_publish_pending = 1;
        return result;
    }
    if (!inventory_palettes.active) {
        source_palette_published_generation = source_palette_generation;
        source_palette_publish_pending = 0;
    }
    return RECVX_ROOM_OK;
}

static int monitor_room_textures_retire(void)
{
    if (room_main_gpu_count && (!model_textures_publish ||
        model_textures_publish(model_textures_context, 3, NULL, 0))) {
        fprintf(stderr,"Monitor boundary=room.texture-retirement generation=%llu resource_generation=%llu count=%u cpu=retained gpu=retained\n",
            (unsigned long long)room_main_texture_generation,
            (unsigned long long)room_resource_generation, room_main_gpu_count);
        monitor_failure = "Monitor main-room texture retirement required";
        return 0;
    }
    room_main_gpu_count = 0;
    if (!monitor_room_model_lists_retire()) return 0;
    recvx_model_textures_destroy(room_main_textures, room_main_texture_count);
    room_main_textures = NULL;
    room_main_texture_count = 0;
    room_main_texture_generation = 0;
    return 1;
}

/* Case3 calls this once per source scan after case2 effect registration.
 * The receipt is retained independently from CPU decode/GPU acceptance, so a
 * malformed suffix cannot replay an accepted registration or palette prefix. */
static int monitor_room_model_list_decode(uint32_t stream,
    RecvxModelTexture **textures, unsigned *texture_count)
{
    MonitorRoomModelList *list = &room_model_lists[stream];
    if (*textures) return 1;
    if (list->registrations) {
        monitor_failure = "Monitor model registered prefix requires retirement before replay";
        return 0;
    }
    if (!texture_registry || !source_palettes.active || inventory_palettes.active) {
        monitor_failure = "Monitor model source texture/palette owner required";
        return 0;
    }
    uint32_t offset = 0, names = 0;
    size_t end = 0;
    char error[192] = {0};
    if (recvx_room_model_texture_stream(&room_view, &list->model, stream,
            &offset, &end, &names, error, sizeof(error))) {
        fprintf(stderr,"Monitor boundary=room.model-texture.operand caller=bhSetMemPvpTexture stream=%u generation=%llu reason=%s\n",
            stream,(unsigned long long)room_resource_generation,error);
        monitor_failure = "Monitor model texture operand required";
        return 0;
    }
    RecvxEffectRuntimeManifest *manifest = calloc(1,sizeof(*manifest));
    if (!manifest) { monitor_failure = "Monitor model texture parser allocation required"; return 0; }
    list->registrations = recvx_texture_registry_model_list_create(texture_registry,names);
    if (!list->registrations) {
        free(manifest); monitor_failure = "Monitor model TEXNAME storage required"; return 0;
    }
    RecvxEffectPaletteOwner palettes = { &sys->ef_pbnk, source_palettes.words,
        source_palettes.known, &sys->gm_flg, list->registrations };
    const int32_t bank_before = sys->ef_pbnk;
    const int result = recvx_effect_append_texture_stream_live(room_view.data,end,offset,manifest,&palettes);
    const unsigned slots = manifest->texture_slot_count;
    monitor_source_palette_mark(room_resource_generation, manifest->palette_count);
    free(manifest);
    /* Source bhSetMemPvpTexture advances TEXNAME only for accepted descriptors;
     * a model TEXLIST is a capacity, so skipped/dirty descriptors may leave a
     * suffix unused, while an overrun is malformed and cannot be published. */
    if (result != RECVX_EFFECT_OK || !slots || slots > names ||
        recvx_texture_registry_list_count(list->registrations) != slots ||
        (!stream && slots > RECVX_ROOM_GPU_TEXTURE_CAPACITY)) {
        fprintf(stderr,"Monitor boundary=room.model-texture.registration caller=bhSetMemPvpTexture stream=%u generation=%llu result=%d slots=%u names=%u bank_before=%d bank_after=%d source_prefix=retained replay=refused\n",
            stream,(unsigned long long)room_resource_generation,result,slots,names,bank_before,sys->ef_pbnk);
        monitor_failure = "Monitor model texture registration/count required";
        return 0;
    }
    RecvxModelTexture *staged = calloc(slots,sizeof(*staged));
    if (!staged) { monitor_failure = "Monitor model texture pixel allocation required"; return 0; }
    unsigned failed_slot = 0;
    const char *failed_phase = "metadata";
    for (unsigned i = 0; i < slots; ++i) {
        uint32_t width = 0, height = 0;
        failed_slot = i; failed_phase = "metadata";
        if (!recvx_texture_registry_global_index(list->registrations,i,&staged[i].info.global_index) ||
            !monitor_live_registered_texture(list->registrations,i,NULL,0,&width,&height,NULL)) goto failed;
        staged[i].info.width = (uint16_t)width; staged[i].info.height = (uint16_t)height;
        failed_phase = "address";
        if (!monitor_live_registered_texture(list->registrations,i,NULL,0,&width,&height,&staged[i].address_mode)) goto failed;
        staged[i].rgba_size = (size_t)width*height*4u;
        failed_phase = "allocation";
        staged[i].rgba = malloc(staged[i].rgba_size);
        if (!staged[i].rgba) goto failed;
        failed_phase = "pixels";
        if (!monitor_live_registered_texture(list->registrations,i,
                staged[i].rgba,staged[i].rgba_size,&width,&height,&staged[i].address_mode)) goto failed;
    }
    *textures = staged; *texture_count = slots;
    return 1;
failed:
    {
        const unsigned char *data = NULL; size_t size = 0;
        const RecvxEffectRuntimeTexture *texture = NULL; uint32_t bank = UINT32_MAX;
        const int descriptor = recvx_texture_registry_view(list->registrations,failed_slot,
            &data,&size,&texture,&bank);
        recvx_model_textures_destroy(staged,slots);
        fprintf(stderr,"Monitor boundary=room.model-texture.decode caller=bhSetMemPvpTexture "
            "stream=%u slot=%u phase=%s generation=%llu descriptor=%d gidx=%u "
            "pict_format=%u image_type=%u clut_type=%u bank=%u width=%u height=%u "
            "source_prefix=retained partial_cpu=retired replay=refused\n",
            stream,failed_slot,failed_phase,(unsigned long long)room_resource_generation,descriptor,
            texture ? texture->global_index : UINT32_MAX,
            texture ? (unsigned)texture->pict_format : 0u,
            texture ? (unsigned)texture->image_type : 0u,
            texture ? (unsigned)texture->clut_type : 0u,bank,
            texture ? (unsigned)texture->width : 0u,texture ? (unsigned)texture->height : 0u);
    }
    monitor_failure = "Monitor model registered-surface decode required";
    return 0;
}

static int monitor_room_textures_publish(void)
{
    if (!room_resource_generation || !room_view.data || !model_textures_publish) {
        monitor_failure = "Monitor main-room texture publisher required";
        return 0;
    }
    if (room_main_textures && room_main_texture_generation != room_resource_generation) {
        monitor_failure = "Monitor main-room texture generation required";
        return 0;
    }
    if (room_view.model.texture_offset == UINT32_MAX) {
        RecvxRoomTextureSet empty;
        if (room_main_textures || room_main_texture_count || room_main_gpu_count ||
            recvx_room_main_textures(&room_view,&empty,NULL,0) || empty.count) {
            monitor_failure="Monitor invalid empty main texture stream";
            return 0;
        }
        room_main_texture_generation=room_resource_generation;
        return 1;
    }
    /* Stream0 pixels keep their established owner for inventory modal reuse;
     * only its source registration receipt lives in room_model_lists[0]. */
    if (!monitor_room_model_list_decode(0,&room_main_textures,&room_main_texture_count)) return 0;
    room_main_texture_generation = room_resource_generation;
    if (room_main_gpu_count == room_main_texture_count) return 1;
    const RecvxModelTexture *textures[RECVX_ROOM_GPU_TEXTURE_CAPACITY];
    for (unsigned i = 0; i < room_main_texture_count; ++i) textures[i] = &room_main_textures[i];
    if (model_textures_publish(model_textures_context, 3, textures, room_main_texture_count)) {
        fprintf(stderr,"Monitor boundary=room.texture-publication generation=%llu count=%u cpu=retained completion=unpublished\n",
            (unsigned long long)room_resource_generation, room_main_texture_count);
        monitor_failure = "Monitor main-room texture GPU publication required";
        return 0;
    }
    room_main_gpu_count = room_main_texture_count;
    fprintf(stderr,"Monitor main-room texture published: generation=%llu count=%u owner=Monitor-main-room\n",
        (unsigned long long)room_resource_generation, room_main_gpu_count);
    return 1;
}

static int monitor_door_gpu_retire(void)
{
    if (!door_gpu_borrow.resource) return 1;
    if (door_gpu_borrow.disc != source || !door_resource ||
        door_gpu_borrow.resource != door_resource ||
        door_gpu_borrow.generation != door_resource->generation || !door_present ||
        door_present(door_present_context,NULL,NULL)) {
        monitor_failure="Monitor door GPU retirement prefix retained";
        fprintf(stderr,"Monitor boundary=MON-DOOR-GPU-RETIRE-01 caller=bhExitDoor/cold/restore "
            "room=%d/%d mode=0x%08x frame=%d source_generation=%llu current_generation=%llu "
            "frame_committed=%d identity=%d resource=retained callback=retained\n",
            sys->stg_no,sys->rom_no,sys->mn_md,sys->eor_ct,
            (unsigned long long)door_gpu_borrow.generation,
            (unsigned long long)(door_resource ? door_resource->generation : 0),
            door_frame_valid,door_gpu_borrow.disc==source && door_gpu_borrow.resource==door_resource);
        return 0;
    }
    memset(&door_gpu_borrow,0,sizeof(door_gpu_borrow));
    return 1;
}

static int monitor_cold_model_gpu_retire(void)
{
    /* Each accepted lane clears only its own receipt. A later refusal keeps
     * the CPU resources, callbacks and unretired lanes for checked cleanup. */
    if (inventory_gpu_count && recvx_monitor_release_inventory_gpu()) {
        monitor_failure="Monitor inventory cold GPU retirement required";return 0;
    }
    if (!item_load_textures_retire() || !monitor_weapon_cold_retire()) return 0;
    if (file_gpu_count) {
        if (!model_textures_publish || model_textures_publish(model_textures_context,5,NULL,0)) {
            monitor_failure="Monitor FileView cold GPU retirement required";
            fprintf(stderr,"Monitor boundary=MON-COLD-MODEL-GPU-01 group=5 room=%d/%d "
                "generation=%llu mode=0x%08x frame=%d count=%u cpu=retained callback=retained\n",
                sys->stg_no,sys->rom_no,(unsigned long long)room_resource_generation,
                sys->mn_md,sys->eor_ct,file_gpu_count);return 0;
        }
        file_gpu_count=0;
    }
    if (player_gpu_count) {
        if (!model_textures_publish || model_textures_publish(model_textures_context,0,NULL,0)) {
            monitor_failure="Monitor player cold GPU retirement required";
            fprintf(stderr,"Monitor boundary=MON-COLD-MODEL-GPU-01 group=0 room=%d/%d "
                "generation=%llu mode=0x%08x frame=%d count=%u cpu=retained callback=retained\n",
                sys->stg_no,sys->rom_no,(unsigned long long)room_resource_generation,
                sys->mn_md,sys->eor_ct,player_gpu_count);return 0;
        }
        player_gpu_count=0;
    }
    return monitor_door_gpu_retire();
}

static int monitor_release_model_textures(void)
{
    if (inventory_gpu_count || file_gpu_count || pickup_display_gpu_count ||
        player_gpu_count || weapon_gpu_count || door_gpu_borrow.resource) {
        monitor_failure="Monitor model CPU release requires accepted GPU retirement";
        return 0;
    }
    inventory_name_ready=0;inventory_name_draws.count=0;
    recvx_save_store_mirror_cancel();
    typewriter_mirror_pending = 0;
    typewriter_print_midpoint = 0;
    recvx_typewriter_screen_destroy(typewriter_screen);
    typewriter_screen = NULL;
    memset(&typewriter_menu, 0, sizeof(typewriter_menu));
    typewriter_menu_started = 0;
    typewriter_saved_memory = NULL;
    recvx_model_textures_destroy(inventory_room_backup, inventory_room_count);
    inventory_room_backup = NULL;
    inventory_room_count = inventory_active = 0;
    inventory_saved_memory = NULL;
    room_game_clip_valid = 0;
    recvx_inventory_resource_destroy(inventory_resource);
    inventory_resource = NULL;inventory_resource_source_owned=0;
    memset(&file_parts_frame,0,sizeof(file_parts_frame));
    recvx_inventory_resource_destroy(file_resource);
    file_resource = NULL;
    recvx_item_display_resource_destroy(pickup_display_resource);
    pickup_display_resource = NULL;
    pickup_display_id = 0;
    item_load_reset();
    axe_pickup=0;
    player_interaction_item_id = 0;
    memset(&file_page_draws, 0, sizeof(file_page_draws));
    memset(file_read_spans,0,sizeof(file_read_spans));
    file_view_active = 0;
    player_lighter_light_installed = 0;
    memset(&player_lighter_saved_light, 0, sizeof(player_lighter_saved_light));
    player_lighter_saved_light_valid = 0;
    player_lighter_effect_slot = -1;
    memset(&fvwork,0,sizeof(fvwork));
    file_selection_active=0;file_read_pending=0;file_page_visible=0;
    recvx_arms_sound_bank_reset(&arms_sound_bank);
    recvx_player_weapon_destroy(&player_weapons);
    model_textures_publish = NULL;
    model_textures_context = NULL;
    door_present=NULL;door_present_context=NULL;
    door_frame_valid=door_cinematic_complete=0;
    door_skipped = 0;
    door_skip_close_list = 0;
    door_skip_close_fade_pending = 0;
    door_trace_phase=UINT_MAX;
    return 1;
}

static int monitor_room_model_lists_prepare(void)
{
    if (room_model_lists) {
        if (room_model_list_generation == room_resource_generation &&
            sys->txr_n && sys->txr_n <= RECVX_ROOM_RUNTIME_MAX_TEXTURES &&
            sys->txr_ct <= sys->txr_n) return 1;
        monitor_failure = "Monitor model texture list generation required";
        return 0;
    }
    RecvxMldBlockView *models = calloc(RECVX_ROOM_RUNTIME_MAX_TEXTURES,sizeof(*models));
    MonitorRoomModelList *lists = calloc(RECVX_ROOM_RUNTIME_MAX_TEXTURES,sizeof(*lists));
    uint32_t count = 0;
    char error[192] = {0};
    if (!models || !lists || recvx_room_model_texture_plan(&room_runtime,models,
            RECVX_ROOM_RUNTIME_MAX_TEXTURES,&count,error,sizeof(error))) {
        free(models); free(lists);
        fprintf(stderr,"Monitor boundary=room.texture-plan caller=bhSetRoom mode=0x%08x generation=%llu reason=%s\n",
            sys->mn_md,(unsigned long long)room_resource_generation,error);
        monitor_failure = "Monitor room model texture registration required";
        return 0;
    }
    for (uint32_t i = 0; i < count; ++i) lists[i].model = models[i];
    free(models);
    room_model_lists = lists;
    room_model_list_generation = room_resource_generation;
    room_model_gpu_retired = 0;
    sys->txr_n = count; sys->txr_ct = 0;
    return 1;
}

static int monitor_room_model_list_publish(uint32_t stream)
{
    if (!room_model_lists || room_model_gpu_retired || room_model_list_generation != room_resource_generation ||
        stream >= sys->txr_n || stream != sys->txr_ct) {
        monitor_failure = "Monitor model texture publication owner required";
        return 0;
    }
    if (stream == 0u) return monitor_room_textures_publish();
    MonitorRoomModelList *list = &room_model_lists[stream];
    if (!room_model_textures_publish) {
        monitor_failure = "Monitor model texture GPU service required";
        return 0;
    }
    if (!monitor_room_model_list_decode(stream,&list->textures,&list->count)) return 0;
    if (room_model_textures_publish(room_model_textures_context,room_resource_generation,
            stream,list->textures,list->count)) {
        fprintf(stderr,"Monitor boundary=room.model-texture.publish caller=bhSysCallMonitor mode=0x%08x stream=%u/%u generation=%llu cpu=retained accepted_prefix=%u\n",
            sys->mn_md,stream,sys->txr_n,(unsigned long long)room_resource_generation,sys->txr_ct);
        monitor_failure = "Monitor model texture GPU publication required";
        return 0;
    }
    return 1;
}

static int monitor_room_model_gpu_retire(void)
{
    if (room_model_gpu_retired && !full_heat_pending && !full_heat_failed) {
        monitor_room_materials_release();
        return 1;
    }
    if((effect_frame_host.begin || full_heat_pending || full_heat_failed) && !room_model_textures_publish) {
        monitor_failure="Game source command GPU retirement gate required";return 0;
    }
    /* A bound host can hold SYSTEM-derived effect leases even when no extra
     * room list was accepted. Give it the retirement gate before source release;
     * a hostless caller still needs a callback for actually accepted GPU lists. */
    if (room_model_textures_publish ?
        room_model_textures_publish(room_model_textures_context,room_model_list_generation,UINT32_MAX,NULL,0) :
        (sys->txr_ct > 1u || room_runtime.effect_texture_accepted)) {
        fprintf(stderr,"Monitor boundary=room.model-texture.retirement caller=Monitor-room/session generation=%llu accepted=%u total=%u effects_accepted=%u effects_total=%u cpu=retained gpu=retained\n",
            (unsigned long long)room_model_list_generation,sys->txr_ct,sys->txr_n,room_runtime.effect_texture_accepted,room_effect_count);
        monitor_failure = "Monitor model texture GPU retirement required";
        return 0;
    }
    /* The host gate has now dropped all command/lease/failed receipts. */
    effect_frame_attempt=effect_frame_failed=0;
    full_heat_pending=full_heat_failed=0;
    monitor_draw_view_retire();
    effect_frame_source_phase=0;memset(&effect_frame_attempt_view,0,sizeof(effect_frame_attempt_view));
    room_model_gpu_retired = 1;
    monitor_room_materials_release();
    room_runtime.effect_texture_owner_map_valid = 0; /* GPU bindings have retired. */
    return 1;
}

static int monitor_room_registry_retire(void)
{
    for (uint32_t i=0;i<room_effect_count;++i) {
        RecvxTextureRegistryList **list=&room_effect_lists[i].registrations;
        if (*list && !recvx_texture_registry_list_release(*list)) {
            monitor_failure="Monitor room source texture release prefix retained; session reset required";return 0;
        }
        *list=NULL;
    }
    return 1;
}
static int monitor_room_effect_registry_retire(void)
{
    const RecvxEffectTextureOwner *owner = &sys->effect_textures;
    if (!room_model_gpu_retired || owner->first_slot != (uint32_t)owner->ef_ctb ||
        owner->nbTexture != owner->ef_extn) {
        monitor_failure = "Monitor effect retirement source list view required";
        return 0;
    }
    return monitor_room_registry_retire();
}
static int monitor_system_registry_retire(void)
{
    /* SYSTEM effect caches materialize immutable GPU leases at decode;
     * the room host gate drops them before source registry retirement.
     * Bootstrap font/message owners are separate and retain no TIM2 borrow. */
    if (system_texture_registrations &&
        !recvx_texture_registry_list_release(system_texture_registrations)) {
        monitor_failure="Monitor SYSTEM source release prefix retained";return 0;
    }
    system_texture_registrations=NULL;system_registration_attempted=0;
    recvx_texture_registry_destroy(texture_registry);texture_registry=NULL;
    /* Checked cold retirement revokes the original SYS list/count owner too.
     * A retry keeps SYS allocated while its old texture lists are gone. */
    memset(&sys->effect_textures,0,sizeof(sys->effect_textures));
    inventory_room_save=NULL;inventory_room_save_generation=0;inventory_room_save_restored=0;
    return 1;
}

#include "room_effect_retirement.inc"

static int monitor_room_model_lists_retire(void)
{
    if (!room_model_lists) {
        /* Cold/failed attachment can still retain a bound command owner.
         * No source list exists to force the normal path through its gate. */
        if((effect_frame_host.begin || full_heat_pending || full_heat_failed || room_materials) &&
           !monitor_room_model_gpu_retire())return 0;
        memset(&room_rdt_registration_pending, 0, sizeof(room_rdt_registration_pending));return 1;
    }
    if (sys->txr_n > RECVX_ROOM_RUNTIME_MAX_TEXTURES || sys->txr_ct > sys->txr_n) {
        monitor_failure = "Monitor model texture retirement cursor malformed";
        return 0;
    }
    RecvxEffectTextureOwner *owner = &sys->effect_textures;
    if (owner->ef_ctb < 0 || owner->ef_ctb > owner->ef_ct || owner->ef_ct > 450 ||
        owner->ef_extn < 0 || owner->ef_extn != owner->ef_ct - owner->ef_ctb ||
        (owner->first_slot != 0u && owner->first_slot != (uint32_t)owner->ef_ctb) ||
        owner->nbTexture != (owner->first_slot ? owner->ef_extn : owner->ef_ct)) {
        monitor_failure = "Monitor effect retirement slot extent malformed";
        return 0;
    }
    /* Host GPU borrowers must accept retirement before any source decrement.
     * Once accepted, retries do not resubmit the device batch. Source receipts
     * then retire main/enemy/object/item before the original effect list view.
     * Include a failed current scan even though txr_ct has not advanced. */
    if (!monitor_room_model_gpu_retire()) return 0;
    for (uint32_t i = 0; i < sys->txr_n; ++i) {
        RecvxTextureRegistryList **list = &room_model_lists[i].registrations;
        if (*list && !recvx_texture_registry_list_release(*list)) {
            monitor_failure = "Monitor model source release prefix retained; session reset required";
            return 0;
        }
        *list = NULL;
    }
    if (!source_bhReleaseMainTextureEffects()) return 0;
    /* A failed effect scan may have a registration prefix but extn remains0. */
    if (!owner->ef_extn && !monitor_room_registry_retire()) return 0;
    /* Original bhReleaseMainTexture ends with bhGarbageTexture(tbuf,256).
     * Collect only after all source releases and the GPU gate accepted. */
    if (!recvx_texture_registry_collect(texture_registry)) {
        monitor_failure = "Monitor texture collection ring/extent required";
        return 0;
    }
    for (uint32_t i = 1; i < sys->txr_n; ++i)
        recvx_model_textures_destroy(room_model_lists[i].textures,room_model_lists[i].count);
    for (uint32_t i = 0; i < room_effect_count; ++i)
        recvx_model_textures_destroy(room_effect_lists[i].textures,room_effect_lists[i].count);
    free(room_effect_lists); room_effect_lists = NULL;
    room_effect_first = room_effect_count = room_runtime.effect_texture_accepted = 0;
    /* All GPU borrowers accepted retirement before source slot ownership moves. */
    sys->effect_textures.ef_ct = sys->effect_textures.ef_ctb;
    room_runtime.effect_textures = NULL;
    room_runtime.effect_texture_owner_map_valid = 0;
    room_runtime.effect_texture_attempted = 0;
    room_runtime.effect_texture_first = room_runtime.effect_texture_total = 0;
    for (unsigned id = 0; id < 450u; ++id) room_runtime.effect_texture_stream[id] = UINT32_MAX;
    source_palette_generation = 0;
    source_palette_published_generation = 0;
    source_palette_publish_pending = 0;
    free(room_model_lists); room_model_lists = NULL;
    inventory_room_save=NULL;inventory_room_save_generation=0;inventory_room_save_restored=0;
    room_model_list_generation = 0;
    room_model_gpu_retired = 0;
    memset(&room_rdt_registration_pending, 0, sizeof(room_rdt_registration_pending));
    sys->txr_n = sys->txr_ct = 0;
    return 1;
}

int recvx_monitor_room_model_textures(uint32_t stream,
    const RecvxModelTexture **textures, unsigned *count)
{
    if (!textures || !count || !room_model_lists || room_model_gpu_retired ||
        room_model_list_generation != room_resource_generation ||
        sys->txr_n > RECVX_ROOM_RUNTIME_MAX_TEXTURES || sys->txr_ct > sys->txr_n ||
        stream >= sys->txr_ct) return 0;
    if (!stream) {
        if (!room_main_gpu_count || room_main_texture_generation != room_resource_generation) return 0;
        *textures = room_main_textures; *count = room_main_texture_count;
    } else {
        *textures = room_model_lists[stream].textures; *count = room_model_lists[stream].count;
    }
    return *textures && *count;
}

/* The startup task owns the already-open disc. This service preserves the
 * original request/status boundary; it is not a replacement for the complete
 * bhSysCallMonitor body. */
static int monitor_battle_service(unsigned opcode, unsigned operand);

int recvx_monitor_attach(RecvxDisc *disc)
{
    memset(&monitor_teleport, 0, sizeof(monitor_teleport));
    merc_practice_retire();
    merc_title_session = 0;
    monitor_travel_practice = 0;
    quick_generation = 0;
    if (!ranking_retire()) return 0;
    if (!options_cold_retire()) return 0;
    if (!monitor_cold_model_gpu_retire()) return 0;
    if (!monitor_actor_graph_reset(0)) return 0;
    if (!sp_destroy(1,1)) return 0;
    if (!monitor_inventory_source_retire()) return 0;
    monitor_room_borrows_retire();
    if (!monitor_room_textures_retire()) return 0;
    if (!monitor_system_registry_retire()) return 0;
    monitor_room_initializer_retire();
    room_model_textures_publish = NULL; room_model_textures_context = NULL;
    memset(&effect_frame_host,0,sizeof(effect_frame_host));effect_frame_host_context=NULL;
    monitor_startup_cancel();
    monitor_player_read_cancel();
    monitor_inventory_read_retire();
    monitor_room_demand_cancel();
    monitor_door_pending_destroy();
    recvx_room_prefetch_destroy(room_prefetch);
    room_prefetch=recvx_room_prefetch_create(disc);
    memset(&game_sound_context, 0, sizeof(game_sound_context));
    if (!monitor_release_model_textures()) return 0;
    monitor_weapon_read_cancel();
#ifdef RECVX_MOVIE_DECODER
    recvx_movie_runtime_reset();
#endif
    memset(&message_runtime, 0, sizeof(message_runtime));
    memset(&message_pad, 0, sizeof(message_pad));
    memset(&movie_task, 0, sizeof(movie_task));
    movie_fog = -1; movie_background_valid = 0; movie_background = 0;
    monitor_effect_image_retire();
    recvx_weather_destroy(weather_state); weather_state=NULL;
    recvx_weapon_fire_destroy(weapon_fire_state); weapon_fire_state=NULL;
    memset(&effect_instances, 0, sizeof(effect_instances));
    memset(&screen_effects,0,sizeof(screen_effects));
    memset(&event_runtime, 0, sizeof(event_runtime));
    event_initialized = 0;
    source = disc;
    recvx_voice_runtime_attach(disc);
    recvx_camera_reset_production();
    resource_count = 0;
    message_size = 0;
    system_size = 0;
    inventory_name_ready=0;inventory_name_draws=(RecvxMessageDrawList){0};
    inventory_name_style=(RecvxMessageFontStyle){0};
    message_data = NULL;
    system_data = NULL;
    memset(&effect_arena,0,sizeof(effect_arena));
    object_pool_initialized = 0;
    effect_resource_validated = 0;
    memset(&message_draws,0,sizeof(message_draws));
    effect_initialized = 0;
    effect_slot_count = 0;
    effect_animation_count = 0;
    monitor_player_boundary = 0;
    monitor_failure = NULL;
    player_initialized = 0;
    player_startup_attempted = 0;
    memset(player_workspace, 0, sizeof(player_workspace));
    player_workspace_bytes = 0;
    player_hp = 0;
    sys->countdown_reloading=0;
    sys->evt_tmd=sys->evt_tim=sys->evt_tdg=sys->evt_fcd=sys->evt_fcdct=0;
    player_stflg = 0;
    player_weapon = 0;
    enemy_work = NULL;
    enemy_work_bytes = 0;
    enemy_slot_count = 0;
    item_initialized_words = 0;
    monitor_phase = 0;
    story_midpoint_prompt = 0;
    door_loading_gate.valid = 0;
    recvx_door_resource_destroy(door_resource);
    door_resource = NULL;
    recvx_game_sound_discard_door(door_sound_stage);
    door_sound_stage = NULL;
    recvx_door_resource_destroy(door_previous_resource);
    door_previous_resource = NULL;
    memset(&door_procedures, 0, sizeof(door_procedures));
    memset(&door_previous_procedures, 0, sizeof(door_previous_procedures));
    monitor_queue_reset();
    monitor_title_return_reset();
    native_load_requested = 0;
    native_load_applied = 0;
    memset(&native_load_enemy_shot, 0, sizeof(native_load_enemy_shot));
    native_load_sound_key=native_load_sound_valid=0;
    monitor_checkpoint_reset();
    monitor_gameover_reset();
    retry_loading = 0;
    memset(&retry_checkpoint, 0, sizeof(retry_checkpoint));
    memset(sys->ply_pos, 0, sizeof(sys->ply_pos));
    sys->ply_ang = 0;
    sys->flr_no = 0;
    typewriter_active = 0;
    typewriter_committed = 0;
    typewriter_tasks_before = 0;
    typewriter_load_mode = 0;
    room_runtime.equipment_parent_generation = 0;
    room_runtime.equipment_parent_scalar = NULL;
    room_runtime.equipment_parent_work = NULL;
    room_runtime.player_model_work = NULL; room_runtime.player_model_work_count = 0;
    room_runtime.effect_pool = NULL;
    recvx_player_resource_destroy(player_host);
    player_host = NULL;
    memset(&player_hair, 0, sizeof(player_hair));
    memset(&player_actor, 0, sizeof(player_actor));
    memset(&player_action_work, 0, sizeof(player_action_work));
    memset(&player_knife_work,0,sizeof(player_knife_work));
    memset(&gun_sparks,0,sizeof(gun_sparks));
    memset(&player_collision_probe, 0, sizeof(player_collision_probe));
    memset(&player_floor_state, 0, sizeof(player_floor_state));
    memset(&player_pouch_state, 0, sizeof(player_pouch_state)); player_push_count=0;
    player_data = NULL;
    player_data_size = 0;
    player_data_hash[0] = 0;
    player_model_block_size = 0;
    player_motion_block_size = 0;
    player_object_block_size = 0;
    room_memory_base = NULL;
    free(room_main_model); room_main_model = NULL;
    room_compressed_size = 0;
    room_expanded = NULL;
    room_expanded_size = 0;
    sys->rdtp = NULL; sys->rdtsz = 0; sys->error = 0;
    memset(&room_view, 0, sizeof(room_view));
    memset(&room_model_summary, 0, sizeof(room_model_summary));
    memset(&room_record_summary, 0, sizeof(room_record_summary));
    memset(&room_geometry, 0, sizeof(room_geometry));
    memset(&room_runtime, 0, sizeof(room_runtime));
    memset(&light_frame, 0, sizeof(light_frame));
    monitor_draw_view_retire();
    room_frame_generation = 0;
    memset(sys->itm, 0, sizeof(sys->itm));
    memset(sys->ic_flg, 0, sizeof(sys->ic_flg));
    sys->room_view = NULL;
    sys->room_geometry = NULL;
    sys->room_runtime = NULL;
    sys->room_player_placement = NULL;
    sys->room_model_objects = 0;
    sys->room_geometry_vertices = 0;
    sys->room_geometry_indices = 0;
    sys->enemy_work = NULL;
    sys->enemy_work_bytes = 0;
    sys->enemy_slot_count = 0;
    sys->item_initialized_words = 0;
    sys->plmdlp = sys->lmmdlp = sys->wrmdlp = sys->wlmdlp = NULL;
    sys->plmthp = sys->plbmtp = sys->plwmtp = sys->plzmtp = NULL;
    sys->plexwp = sys->plhdwp = sys->pletcp = NULL;
    memset(&effect_palettes, 0, sizeof(effect_palettes));
    memset(&source_palettes, 0, sizeof(source_palettes));
    source_palette_generation = 0;
    source_palette_published_generation = 0;
    source_palette_publish_pending = 0;
    memset(&inventory_palettes, 0, sizeof(inventory_palettes));
    inventory_texture_count = 0;
    memset(&inventory_work, 0, sizeof(inventory_work));
    for(unsigned i=0;i<3u;++i)parts_09b[i].atr&=0xdfu;
    memset(effect_slots, 0, sizeof(effect_slots));
    memset(&effect_manifest, 0, sizeof(effect_manifest));
    memset(&effect_objects, 0, sizeof(effect_objects));
    return 1;
}

int recvx_monitor_detach(void)
{
    memset(&monitor_teleport, 0, sizeof(monitor_teleport));
    merc_practice_retire();
    merc_title_session = 0;
    monitor_travel_practice = 0;
    quick_generation = 0;
    if (!ranking_retire()) return 0;
    if (!options_cold_retire()) return 0;
    if (!monitor_cold_model_gpu_retire()) return 0;
    if (!monitor_actor_graph_reset(0)) return 0;
    if (!sp_destroy(1,1)) return 0;
    if (!monitor_inventory_source_retire()) return 0;
    monitor_room_borrows_retire();
    if (!monitor_room_textures_retire()) return 0;
    if (!monitor_system_registry_retire()) return 0;
    monitor_room_initializer_retire();
    monitor_startup_cancel();
    monitor_player_read_cancel();
    monitor_inventory_read_retire();
    memset(&game_sound_context, 0, sizeof(game_sound_context));
    if (!monitor_release_model_textures()) return 0;
    monitor_weapon_read_cancel();
    room_model_textures_publish = NULL; room_model_textures_context = NULL;
    memset(&effect_frame_host,0,sizeof(effect_frame_host));effect_frame_host_context=NULL;
    palette_publish = NULL;
    palette_context = NULL;
    room_restore_publish = NULL;
    room_restore_context = NULL;
#ifdef RECVX_MOVIE_DECODER
    recvx_movie_runtime_reset();
#endif
    recvx_voice_runtime_attach(NULL);
    memset(&message_runtime, 0, sizeof(message_runtime));
    memset(&message_pad, 0, sizeof(message_pad));
    memset(&movie_task, 0, sizeof(movie_task));
    movie_fog = -1; movie_background_valid = 0; movie_background = 0;
    monitor_effect_image_retire();
    recvx_weather_destroy(weather_state); weather_state=NULL;
    recvx_weapon_fire_destroy(weapon_fire_state); weapon_fire_state=NULL;
    memset(&effect_instances, 0, sizeof(effect_instances));
    memset(&screen_effects,0,sizeof(screen_effects));
    memset(&event_runtime, 0, sizeof(event_runtime));
    battle_view=-1;
    crossbow_triple=0;fire_mode_notice=fire_mode_request=0;
    battle_confirm=BattleBrowsing;
    recvx_camera_reset_production();
    memset(&effect_objects, 0, sizeof(effect_objects));
    monitor_room_demand_cancel();
    monitor_door_pending_destroy();
    recvx_room_prefetch_destroy(room_prefetch);room_prefetch=NULL;
    source = NULL;
    resource_count = 0;
    message_size = 0;
    system_size = 0;
    inventory_name_ready=0;inventory_name_draws=(RecvxMessageDrawList){0};
    inventory_name_style=(RecvxMessageFontStyle){0};
    message_data = NULL;
    system_data = NULL;
    memset(&effect_arena,0,sizeof(effect_arena));
    object_pool_initialized = 0;
    effect_resource_validated = 0;
    memset(&message_draws,0,sizeof(message_draws));
    effect_initialized = 0;
    effect_slot_count = 0;
    effect_animation_count = 0;
    monitor_player_boundary = 0;
    monitor_failure = NULL;
    player_initialized = 0;
    player_startup_attempted = 0;
    memset(player_workspace, 0, sizeof(player_workspace));
    player_workspace_bytes = 0;
    player_hp = 0;
    sys->countdown_reloading=0;
    sys->evt_tmd=sys->evt_tim=sys->evt_tdg=sys->evt_fcd=sys->evt_fcdct=0;
    player_stflg = 0;
    player_weapon = 0;
    enemy_work = NULL;
    enemy_work_bytes = 0;
    enemy_slot_count = 0;
    item_initialized_words = 0;
    sys->room_view = NULL;
    sys->room_geometry = NULL;
    sys->room_runtime = NULL;
    sys->room_player_placement = NULL;
    sys->room_model_objects = 0;
    sys->room_geometry_vertices = 0;
    sys->room_geometry_indices = 0;
    monitor_phase = 0;
    story_midpoint_prompt = 0;
    door_loading_gate.valid = 0;
    recvx_door_resource_destroy(door_resource);
    door_resource = NULL;
    recvx_game_sound_discard_door(door_sound_stage);
    door_sound_stage = NULL;
    recvx_door_resource_destroy(door_previous_resource);
    door_previous_resource = NULL;
    memset(&door_procedures, 0, sizeof(door_procedures));
    memset(&door_previous_procedures, 0, sizeof(door_previous_procedures));
    monitor_queue_reset();
    monitor_title_return_reset();
    native_load_requested = 0;
    native_load_applied = 0;
    memset(&native_load_enemy_shot, 0, sizeof(native_load_enemy_shot));
    native_load_sound_key=native_load_sound_valid=0;
    monitor_checkpoint_reset();
    monitor_gameover_reset();
    retry_loading = 0;
    memset(&retry_checkpoint, 0, sizeof(retry_checkpoint));
    memset(sys->ply_pos, 0, sizeof(sys->ply_pos));
    sys->ply_ang = 0;
    sys->flr_no = 0;
    typewriter_active = 0;
    typewriter_committed = 0;
    typewriter_tasks_before = 0;
    typewriter_load_mode = 0;
    room_runtime.equipment_parent_generation = 0;
    room_runtime.equipment_parent_scalar = NULL;
    room_runtime.equipment_parent_work = NULL;
    room_runtime.player_model_work = NULL; room_runtime.player_model_work_count = 0;
    room_runtime.effect_pool = NULL;
    recvx_player_resource_destroy(player_host);
    player_host = NULL;
    memset(&player_hair, 0, sizeof(player_hair));
    memset(&player_actor, 0, sizeof(player_actor));
    memset(&player_action_work, 0, sizeof(player_action_work));
    memset(&player_knife_work,0,sizeof(player_knife_work));
    memset(&gun_sparks,0,sizeof(gun_sparks));
    memset(&player_collision_probe, 0, sizeof(player_collision_probe));
    memset(&player_floor_state, 0, sizeof(player_floor_state));
    memset(&player_pouch_state, 0, sizeof(player_pouch_state)); player_push_count=0;
    player_data = NULL;
    player_data_size = 0;
    player_data_hash[0] = 0;
    player_model_block_size = 0;
    player_motion_block_size = 0;
    player_object_block_size = 0;
    if (room_expanded)
        recvx_expand_free(room_expanded);
    room_memory_base = NULL;
    free(room_main_model); room_main_model = NULL;
    room_compressed_size = 0;
    room_expanded = NULL;
    room_expanded_size = 0;
    sys->rdtp = NULL; sys->rdtsz = 0; sys->error = 0;
    memset(&room_view, 0, sizeof(room_view));
    memset(&room_model_summary, 0, sizeof(room_model_summary));
    memset(&room_record_summary, 0, sizeof(room_record_summary));
    memset(&room_geometry, 0, sizeof(room_geometry));
    memset(&room_runtime, 0, sizeof(room_runtime));
    memset(&light_frame, 0, sizeof(light_frame));
    monitor_draw_view_retire();
    room_frame_generation = 0;
    memset(sys->itm, 0, sizeof(sys->itm));
    memset(sys->ic_flg, 0, sizeof(sys->ic_flg));
    sys->enemy_work = NULL;
    sys->enemy_work_bytes = 0;
    sys->enemy_slot_count = 0;
    sys->item_initialized_words = 0;
    sys->plmdlp = sys->lmmdlp = sys->wrmdlp = sys->wlmdlp = NULL;
    sys->plmthp = sys->plbmtp = sys->plwmtp = sys->plzmtp = NULL;
    sys->plexwp = sys->plhdwp = sys->pletcp = NULL;
    memset(&effect_palettes, 0, sizeof(effect_palettes));
    memset(&source_palettes, 0, sizeof(source_palettes));
    source_palette_generation = 0;
    source_palette_published_generation = 0;
    source_palette_publish_pending = 0;
    memset(&inventory_palettes, 0, sizeof(inventory_palettes));
    inventory_texture_count = 0;
    memset(&inventory_work, 0, sizeof(inventory_work));
    for(unsigned i=0;i<3u;++i)parts_09b[i].atr&=0xdfu;
    memset(effect_slots, 0, sizeof(effect_slots));
    memset(&effect_manifest, 0, sizeof(effect_manifest));
    return 1;
}

static int monitor_startup_reject(const char *reason)
{
    if (!startup_owner.failure) {
        startup_owner.failure = reason ? reason : "Monitor startup prefix required";
        fprintf(stderr,"Monitor boundary=monitor.startup.source caller=bhSysCallMonitor.case0-5 "
            "mode=0x%08x room=%d/%d generation=%llu kind=%u completed=0x%x initialized=%u "
            "task=%d pc=0x%x disc=%p partial_writes=retained replay=refused reason=%s\n",
            sys ? sys->mn_md : 0u,sys ? sys->stg_no : -1,sys ? sys->rom_no : -1,
            (unsigned long long)startup_owner.generation,startup_read_kind,
            startup_owner.completed,startup_owner.initialized,event_runtime.task,event_runtime.pc,
            (void *)startup_owner.disc,startup_owner.failure);
    }
    monitor_failure = startup_owner.failure;
    return 0;
}
static int monitor_startup_matches(void)
{
    if (startup_owner.failure) return monitor_startup_reject(startup_owner.failure);
    if (!startup_owner.begun || startup_owner.initialized) return 1;
    if (!sys || !source || startup_owner.disc != source ||
        startup_owner.generation != room_resource_generation ||
        startup_owner.selector != (sys->ss_flg & 1u))
        return monitor_startup_reject("Monitor startup transport identity changed");
    return 1;
}
static int monitor_startup_range(unsigned kind, RecvxRange *range)
{
    RecvxRange archive;
    RecvxAfs afs;
    if (!source || kind > 1u) return 0;
    if (!kind) return recvx_disc_find(source, "SYSMES.ALD", range);
    return recvx_disc_find(source, "SYSTEM.AFS", &archive) &&
        recvx_afs_open(source, archive, &afs) && recvx_afs_entry(source, &afs, 1, range);
}
static size_t monitor_startup_size(unsigned kind)
{
    RecvxRange range;
    const size_t expected = kind ? 1100316u : 89088u;
    if (!monitor_startup_matches()) return 0;
    if (!monitor_startup_range(kind, &range) || range.size != expected) {
        monitor_failure = "Monitor startup resource missing/unsupported identity";
        return 0;
    }
    return expected;
}
/* Only bulk reads before the first restored RDX is installed. Task20
 * submits these in order while Game/Event are suspended. Bank reads,
 * post-attach work, ordinary loads, retry and doors use normal service. */
static int monitor_checkpoint_bulk_read(void)
{
    return room_checkpoint.loading && native_load_requested && monitor_phase < 8u &&
        !door_room_load_pending && sys && (sys->ts_flg & 0x180u) == 0x180u;
}

static int monitor_startup_submit(unsigned kind)
{
    RecvxRange range;
    const unsigned char *accepted = kind ? system_data : message_data;
    if (!monitor_startup_matches()) return 0;
    if (kind > 1u || startup_read_handle || player_read_handle || queued_weapon_handle ||
        GetReadFileStatus() != 0)
        return monitor_startup_reject("Monitor startup read owner busy/malformed");
    /* An isolated resource-only API may already own this completed prefix.
     * Reuse its bytes; production still performs source publication/split. */
    if (accepted) {
        if (kind && effect_arena.input_retired)
            return monitor_startup_reject("Monitor SYSTEM input retired by source work");
        if (!(startup_owner.completed & (1u << kind)))
            return monitor_startup_reject("Monitor startup accepted bytes unowned");
        startup_read_data = kind ? system_data : message_data;
        startup_read_bytes = kind ? system_size : message_size;
        startup_read_kind = kind;
        return 1;
    }
    if (!monitor_startup_size(kind) || !monitor_startup_range(kind, &range))
        return monitor_startup_reject(monitor_failure);
    /* Opening normally owns these pools before Monitor. Explicit kind0 must
     * reserve its missing backing before SYSTEM's later source arena reuse. */
    if (kind && (!sys->obwp || !sys->itwp)) {
        if (sys->obwp || sys->itwp)
            return monitor_startup_reject("Monitor object pool backing owner malformed");
        sys->obwp=(O_WRK *)bhGetFreeMemory(32 * sizeof(O_WRK),32);
        sys->itwp=(O_WRK *)bhGetFreeMemory(32 * sizeof(O_WRK),32);
    }
    if (!startup_owner.begun) {
        startup_owner.disc = source;
        startup_owner.generation = room_resource_generation;
        startup_owner.selector = sys->ss_flg & 1u;
        startup_owner.begun = 1;
    }
    startup_owner.range = range;
    startup_read_kind = kind;
    startup_read_handle = ADXF_OpenRange(range);
    if (!startup_read_handle) return monitor_startup_reject("Monitor startup ADXF open");
    const int sectors = ADXF_GetFsizeSct(startup_read_handle);
    const size_t bytes = sectors > 0 ? (size_t)sectors * 2048u : 0;
    if (!bytes || bytes > INT_MAX || bytes < range.size)
        return monitor_startup_reject("Monitor startup sector span malformed");
    startup_read_data = bhGetFreeMemory((int)bytes, 32);
    startup_read_bytes = bytes;
    if (kind) {
        effect_arena.begin=startup_read_data;
        effect_arena.end=startup_read_data+bytes;
    }
    if (!startup_read_data || recvx_adxf_read_asset(startup_read_handle, sectors,
            startup_read_data, bytes, monitor_checkpoint_bulk_read()) != sectors)
        return monitor_startup_reject("Monitor startup ADXF submit");
    return 1;
}
static int monitor_startup_status(void)
{
    if (!monitor_startup_matches()) return -1;
    if (!startup_read_handle) return GetReadFileStatus();
    const int status = ADXF_GetStat(startup_read_handle);
    if (status == ADXF_STAT_READING) return 1;
    if (status != ADXF_STAT_READEND) {
        monitor_startup_reject("Monitor startup ADXF completion");
        return -1;
    }
    char digest[65];
    const unsigned logical = startup_read_kind ? 1100316u : 89088u;
    const char *expected = startup_read_kind ?
        "e28b265583075675ef6dcb16ac7014d071463b12635cbe4f7a298f90b793d723" :
        "7c815761f1e74494683c970a36aff2b8729b63c4f006ab64f63b1fdb4caee58e";
    if (logical != startup_owner.range.size || logical > startup_read_bytes ||
        !recvx_sha256_bytes(startup_read_data, logical, digest) || strcmp(digest, expected)) {
        monitor_startup_reject("Monitor startup resource hash unsupported");
        return -1;
    }
    /* Publish each accepted prefix separately; the second failure keeps first. */
    if (startup_read_kind) {
        if (effect_arena.input_retired || effect_arena.begin!=startup_read_data ||
            effect_arena.end!=startup_read_data+startup_read_bytes) {
            monitor_startup_reject("Monitor SYSTEM completed input owner changed");
            return -1;
        }
        system_data = startup_read_data;
        system_size = logical;
    } else {
        message_data = startup_read_data;
        message_size = logical;
    }
    resource_count = (message_data != NULL) + (system_data != NULL);
    startup_owner.completed |= 1u << startup_read_kind;
    ADXF_Close(startup_read_handle);
    startup_read_handle = NULL;
    return GetReadFileStatus();
}
static int monitor_startup_split(void)
{
    RecvxSystemMessageTables tables;
    if (!monitor_startup_matches()) return 0;
    if (!message_data || sys->mes_ip != message_data ||
        recvx_message_system_tables(message_data, message_size, &tables) != RECVX_MESSAGE_OK)
        return monitor_startup_reject("Monitor startup message table malformed");
    /* Original table writes after bounded admission; no PS2 pointer overlay. */
    sys->mes_ip = tables.names;
    sys->mes_sp = tables.messages;
    return 1;
}
int recvx_monitor_load_startup_resources(void)
{
    /* Isolated resource-only API retains its explicit synchronous contract.
     * Production and kind0 Monitor dispatch never call this pumping helper. */
    if (effect_arena.input_retired) {
        monitor_failure="Resource-only SYSTEM bytes retired by source initialization";
        return 0;
    }
    if (!monitor_startup_matches()) return 0;
    for (unsigned kind = 0; kind < 2u; ++kind) {
        if (kind ? system_data != NULL : message_data != NULL) continue;
        if (!startup_read_handle && !monitor_startup_submit(kind)) return 0;
        if (startup_read_kind != kind)
            return monitor_startup_reject("Monitor startup compatibility read owner mismatch");
        unsigned ticks = 0;
        int status;
        while ((status = monitor_startup_status()) == 1 && ticks++ < 10000u)
            recvx_title_state_service_files();
        if (status != 0)
            return monitor_startup_reject(monitor_failure ? monitor_failure :
                "Monitor startup compatibility read timeout");
    }
    return resource_count == 2;
}

int recvx_monitor_last_resource_count(void)
{
    return resource_count;
}

int recvx_monitor_initialize_object_pool(void)
{
    if (object_pool_initialized)
        return 1;
    if (!source || !system_data)
        return 0;
    if (!sys->obwp || !sys->itwp) return 0;
    /* Case4 clears the actual Opening/explicit-entry backing in source order. */
    bhInitObjItm();
    for (unsigned i = 0; i < 32 * sizeof(O_WRK); ++i)
        if (((const unsigned char *)sys->obwp)[i] || ((const unsigned char *)sys->itwp)[i])
            return 0;
    object_pool_initialized = 1;
    fprintf(stderr, "Monitor object pools initialized: slots=32 bytes_each=%zu total=%zu\n",
            sizeof(O_WRK), 32 * sizeof(O_WRK) * 2u);
    return 1;
}

int recvx_monitor_validate_effect_resource(void)
{
    if (!system_data || system_size != 1100316u)
        return 0;
    if (effect_resource_validated)
        return 1;
    if (recvx_effect_build_runtime_manifest(system_data, system_size, &effect_manifest) !=
        RECVX_EFFECT_OK ||
        effect_manifest.block_count != 4 || effect_manifest.model_count != 9 ||
        effect_manifest.object_count != 9 ||
        effect_manifest.texture_chunk_count != 40 || effect_manifest.tim2_count != 27 ||
        effect_manifest.pli_count != 13 || effect_manifest.palette_count != 28 ||
        effect_manifest.texture_count != 27 || effect_manifest.texture_unit_count != 26 ||
        effect_manifest.texture_slot_count != 40 ||
        effect_manifest.cnk_command_count != 50 || effect_manifest.cnk_vertex_count != 239 ||
        effect_manifest.cnk_triangle_count != 94 || effect_manifest.cnk_strip_count != 48 ||
        effect_manifest.cnk_strip_corner_count != 246 ||
        recvx_effect_runtime_validate_indexed(system_data, system_size, &effect_manifest) !=
            RECVX_EFFECT_OK)
        return 0;
    effect_resource_validated = 1;
    fprintf(stderr,
            "Monitor effect runtime manifest: mld_blocks=%u models=%u texture_chunks=%u "
            "tim2=%u pli=%u palettes=%u bytes=%u\n",
            effect_manifest.block_count, effect_manifest.model_count,
            effect_manifest.texture_chunk_count, effect_manifest.tim2_count,
            effect_manifest.pli_count, effect_manifest.palette_count, system_size);
    fprintf(stderr, "Monitor effect texture registrations: slots=%u indexed=%u\n",
            effect_manifest.texture_slot_count, effect_manifest.texture_unit_count);
    fprintf(stderr, "Monitor effect CNK view: commands=%u\n",
            effect_manifest.cnk_command_count);
    fprintf(stderr, "Monitor effect geometry view: vertices=%u triangles=%u strips=%u corners=%u\n",
            effect_manifest.cnk_vertex_count, effect_manifest.cnk_triangle_count,
            effect_manifest.cnk_strip_count, effect_manifest.cnk_strip_corner_count);
    fprintf(stderr, "Monitor effect object graph inspected: roots=%u nodes=%u work_bytes=%zu publication=source-initialization\n",
            effect_manifest.block_count, effect_manifest.object_count,
            effect_manifest.object_count * sizeof(RecvxEffectObjectWork));
    return 1;
}

static int monitor_effect_model_size(void *context,const unsigned char *dp,int *size)
{
    (void)context;
    const uintptr_t begin=(uintptr_t)system_data,addr=(uintptr_t)dp;
    if(!size || !system_data || addr<begin || addr-begin>system_size ||
       system_size-(size_t)(addr-begin)<4u)return 0;
    int32_t value;memcpy(&value,dp,sizeof(value));
    *size=value;
    return 1;
}
static int monitor_effect_model_publish(void *context,unsigned effect,const unsigned char *dp,int size)
{
    (void)context;
    const unsigned b=effect_objects.block_count;
    if(b>=effect_manifest.block_count || size<=0)return 0;
    const RecvxEffectRuntimeBlock *block=&effect_manifest.blocks[b];
    if(block->effect_index!=effect || block->size!=(unsigned)size ||
       block->resource_offset>system_size || block->size>system_size-block->resource_offset ||
       system_size-block->resource_offset-block->size<4u ||
       dp!=system_data+block->resource_offset)return 0;
    /* This is the reached MLD realization seam. The parser is an inspection
     * view; only this source call publishes this block's actual node links. */
    return recvx_effect_append_object_graph_links(&effect_manifest,&effect_objects,b)==RECVX_EFFECT_OK;
}
static void monitor_effect_work_publish(void *owner,unsigned char *bytes)
{
    const RecvxEffectRuntimeBlock *block=owner;
    RecvxEffectObjectWork *work=(RecvxEffectObjectWork *)bytes;
    for(unsigned part=0;part<block->object_count;++part)
        effect_objects.nodes[block->first_model+part].work=&work[part];
}
static int monitor_effect_keep_work(void *context,unsigned effect)
{
    (void)context;
    unsigned b=0;
    for(;b<effect_manifest.block_count;++b)
        if(effect_manifest.blocks[b].effect_index==effect)break;
    if(b==effect_manifest.block_count)return 0;
    RecvxEffectRuntimeBlock *block=&effect_manifest.blocks[b];
    const uintptr_t cursor=(uintptr_t)sys->memp,end=(uintptr_t)effect_arena.end;
    const uintptr_t aligned=(cursor+15u)&~(uintptr_t)15u;
    if(cursor<(uintptr_t)effect_arena.begin || cursor>UINTPTR_MAX-15u ||
       aligned>end || !block->object_count ||
       block->object_count>(end-aligned)/sizeof(RecvxEffectObjectWork) ||
       block->first_model+block->object_count>effect_objects.object_count)return 0;
    for(unsigned part=0;part<block->object_count;++part)
        if(effect_objects.nodes[block->first_model+part].work)return 0;
    sys->memp=fv_bhKeepObjWork(block,block->object_count,sys->memp,
        monitor_effect_work_publish);
    return 1;
}
static int monitor_effect_work_begin(void *context,unsigned char *data,int count,const int effects[16])
{
    (void)context;
    if(effect_arena.attempted)
        return monitor_startup_reject("Monitor effect arena prefix retained; replay refused");
    if(!effect_resource_validated || effect_arena.begin!=system_data ||
       !effect_arena.end || effect_arena.input_retired || startup_read_handle ||
       !object_pool_initialized || !effect_manifest.block_count ||
       effect_manifest.block_count>16u)
        return monitor_startup_reject("Monitor effect arena source owner required");
    const RecvxEffectRuntimeBlock *last=&effect_manifest.blocks[effect_manifest.block_count-1u];
    const size_t dp=(size_t)last->resource_offset+last->size+4u;
    unsigned char *prepared=NULL;
    if(!data || !effects || dp>system_size || count!=(int)effect_manifest.block_count ||
       data!=system_data+dp || effect_objects.block_count!=effect_manifest.block_count ||
       effect_objects.object_count!=effect_manifest.object_count ||
       ((dp+31u)&~(size_t)31u)!=effect_manifest.texture_stream_offset ||
       recvx_title_state_prepare_rewind(data,&prepared) || prepared!=data ||
       sys->memp!=effect_arena.end ||
       (uintptr_t)sys->obwp+32u*sizeof(O_WRK)>(uintptr_t)system_data ||
       (uintptr_t)sys->itwp+32u*sizeof(O_WRK)>(uintptr_t)system_data)
        return monitor_startup_reject("Monitor effect arena extent/borrow retirement required");
    for(unsigned b=0;b<effect_manifest.block_count;++b)
        if(effects[b]!=(int)effect_manifest.blocks[b].effect_index)
            return monitor_startup_reject("Monitor effect source model list changed");
    /* Every input payload has been copied at the original texture service.
     * Preserve this receipt before original memp=dp and O_WORK writes. */
    effect_arena.attempted=effect_arena.input_retired=1;
    return 1;
}

static int monitor_effect_list_begin(void *context)
{
    (void)context;
    if(system_texture_registrations || system_registration_attempted)return 0;
    if(!texture_registry)texture_registry=recvx_texture_registry_create();
    if(!texture_registry)return 0;
    system_texture_registrations=recvx_texture_registry_list_create(texture_registry,NULL);
    if(!system_texture_registrations)return 0;
    system_registration_attempted=1;
    return 1;
}
static int monitor_effect_register_textures(void *context,const unsigned char *data,int32_t *count)
{
    (void)context;
    const uintptr_t address=(uintptr_t)data,base=(uintptr_t)system_data;
    if(address>=base && address-base<=system_size &&
       address-base!=effect_manifest.texture_stream_offset) {
        fprintf(stderr,"Monitor boundary=monitor.effect.texture-offset caller=bhInitEffect "
            "actual=%zu expected=%zu input_alignment=%u partial_writes=retained replay=refused\n",
            (size_t)(address-base),effect_manifest.texture_stream_offset,(unsigned)(base&31u));
        return monitor_startup_reject("Monitor effect texture stream alignment mismatch");
    }
    if(!count || address<base || address-base>system_size ||
       address-base!=effect_manifest.texture_stream_offset || !system_texture_registrations ||
       effect_objects.block_count!=effect_manifest.block_count ||
       effect_objects.object_count!=effect_manifest.object_count)return 0;
    effect_animation_count=(unsigned)sys->effect_textures.ef_ct;
    if(effect_animation_count!=40u)return 0;
    /* The source ef_tn table owns starts. These are checked derived bounds. */
    for(unsigned id=0;id<20u;++id) {
        const int32_t first=sys->effect_textures.ef_tn[id];
        const int32_t next=id+1u<20u ? sys->effect_textures.ef_tn[id+1u] : sys->effect_textures.ef_ct;
        if(first!=(int32_t)effect_manifest.effect_texture_first[id] || next<first)return 0;
        sys->effect_textures.slot_count[id]=(unsigned)(next-first);
    }
    RecvxEffectRuntimeManifest *registered=calloc(1,sizeof(*registered));
    if(!registered)return 0;
    RecvxEffectPaletteOwner live={&sys->ef_pbnk,source_palettes.words,source_palettes.known,
        &sys->gm_flg,system_texture_registrations};
    source_palettes.active=1;source_palette_publish_pending=1;
    const int result=recvx_effect_append_texture_stream_live(system_data,system_size,
        (size_t)(address-base),registered,&live);
    if(result || registered->texture_slot_count!=effect_manifest.texture_slot_count) {
        free(registered);return 0;
    }
    effect_slot_count=registered->texture_slot_count;
    memcpy(effect_slots,registered->slots,effect_slot_count*sizeof(effect_slots[0]));
    free(registered);
    *count=(int32_t)effect_slot_count;
    return 1;
}
static int monitor_effect_select_textures(void *context)
{
    (void)context;
    return recvx_texture_registry_select(system_texture_registrations);
}
static int monitor_effect_set_bank(void *context,unsigned slot,uint32_t bank)
{
    (void)context;
    return recvx_texture_registry_selected_bank(texture_registry,slot,&bank,1);
}
static int monitor_effect_read_bank(void *context,unsigned slot,uint8_t *bank)
{
    (void)context;
    uint32_t value;
    if(!bank || !recvx_texture_registry_selected_bank(texture_registry,slot,&value,0)) {
        fprintf(stderr,"Monitor boundary=monitor.effect.palette-read caller=bhInitEffect "
            "slot=%u result=unavailable partial_writes=retained replay=refused\n",slot);
        return 0;
    }
    /* Original reads one byte at TEXMEMLIST.bank (+4), including the low
     * byte of UINT32_MAX for direct-color entries. This is a byte view,
     * not admission of a full palette-bank value for indexed rendering. */
    *bank=(uint8_t)value;
    return 1;
}

int recvx_monitor_initialize_effect(void)
{
    if (!effect_resource_validated || !system_data || effect_initialized)
        return effect_initialized;
    if (effect_arena.models_attempted || system_registration_attempted || effect_arena.input_retired) {
        monitor_failure="Monitor SYSTEM initialization prefix retained; session retirement required";
        return 0;
    }
    if (recvx_effect_runtime_stage_palette_banks(system_data, system_size,
                                                  &effect_manifest, &effect_palettes) !=
            RECVX_EFFECT_OK ||
        effect_manifest.texture_slot_count != 40u ||
        effect_manifest.texture_unit_count != 26u ||
        effect_palettes.upload_count != 28u || effect_palettes.overlap_words != 64u)
        return 0;

    if(effect_objects.block_count || effect_objects.object_count ||
       sys->effect_textures.ef_ct || sys->effect_textures.nbTexture)
        return monitor_startup_reject("Monitor effect cold model/texture owner required");
    effect_arena.models_attempted=1;
    /* The same destination later receives bhInitPlayer/bhInitEnemy/RDT. */
    RecvxActorGraphRoomOwner *owner=room_actor_graph_slots[0];
    if(!owner)owner=room_actor_graph_slots[0]=recvx_room_actor_graph_create();
    if(!owner || room_actor_graph_active || room_actor_graph_candidate ||
       room_runtime.actor_graph_owner || enemy_work_owner ||
       effect_instances.actor_slot_owner || effect_instances.actor_slot_generation ||
       effect_instances.manifest || effect_instances.graph ||
       effect_instances.bg_opaque_count || effect_instances.bg_opaque_generation ||
       effect_instances.trs2d_count || effect_instances.trs2d_generation ||
       effect_instances.trs3d_count || effect_instances.trs3d_generation)
        return monitor_startup_reject("Monitor effect fresh actor/instance owner required");
    for(unsigned i=0;i<RECVX_EFFECT_INSTANCE_CAPACITY;++i)
        if(effect_instances.instances[i].flags || effect_instances.instances[i].native_owner)
            return monitor_startup_reject("Monitor effect cold instance storage required");
    const RecvxActorEffectInitialization initialization={
        &sys->effect_textures,&effect_instances.casing_cursor,&sys->eft_n,&sys->ss_flg,
        &sys->memp,system_data,NULL,monitor_effect_model_size,monitor_effect_model_publish,
        monitor_effect_list_begin,monitor_effect_register_textures,monitor_effect_work_begin,
        monitor_effect_keep_work,monitor_effect_select_textures,monitor_effect_set_bank,
        monitor_effect_read_bank
    };
    if(recvx_room_actor_graph_initialize_effect(owner,&initialization)) {
        fprintf(stderr,"Monitor boundary=monitor.effect.initialize caller=bhInitEffect "
            "blocks=%u/%u objects=%u/%u animations=%d list=%d arena=%d input_retired=%d "
            "input_alignment=%u texture_offset=%zu cursor_offset=%zu partial_writes=retained replay=refused\n",
            effect_objects.block_count,effect_manifest.block_count,
            effect_objects.object_count,effect_manifest.object_count,sys->effect_textures.ef_ct,
            system_registration_attempted,effect_arena.attempted,effect_arena.input_retired,
            (unsigned)((uintptr_t)system_data&31u),effect_manifest.texture_stream_offset,
            (size_t)((uintptr_t)sys->memp-(uintptr_t)system_data));
        return monitor_startup_reject("Monitor original bhInitEffect prefix retained");
    }
    if(recvx_effect_instance_pool_bind_initialized(&effect_instances,&effect_manifest,&effect_objects))
        return monitor_startup_reject("Monitor effect initialized pool binding required");
    effect_initialized = 1;
    ++effect_resource_generation;
    fprintf(stderr,
            "Monitor effect initialized: animations=%u texture_slots=%u palette_uploads=%u "
            "dynamic_banks=%u renderer_upload=pending\n",
            effect_animation_count, effect_slot_count, effect_palettes.upload_count,
            effect_palettes.dynamic_count);
    return 1;
}

const RecvxMessageDrawList *recvx_monitor_message_draws(void) { return &message_draws; }

static int monitor_live_registered_texture(const RecvxTextureRegistryList *registrations, unsigned slot,
    unsigned char *rgba, size_t rgba_size, uint32_t *width, uint32_t *height,
    uint8_t *address_mode)
{
    const unsigned char *data; size_t size;
    const RecvxEffectRuntimeTexture *texture; uint32_t bank;
    if (!width || !height || !recvx_texture_registry_view(registrations,slot,
            &data,&size,&texture,&bank) || !texture->width || !texture->height ||
        texture->width>4096u || texture->height>4096u) return 0;
    RecvxTextureAddressMode mode;
    if (!recvx_texture_registry_address_mode(registrations,slot,&mode)) return 0;
    if (address_mode) *address_mode=(uint8_t)mode;
    return recvx_texture_registry_decode(registrations,slot,source_palettes.words,
        source_palettes.known,rgba,rgba_size,width,height);
}


static int monitor_registered_texture(const unsigned char *data, size_t size,
    const RecvxEffectRuntimeManifest *manifest, const RecvxEffectTextureSlot *entry,
    unsigned char *rgba, size_t rgba_size, uint32_t *width, uint32_t *height)
{
    if (!data || !manifest || !entry || !width || !height ||
        entry->texture_index >= manifest->texture_count) return 0;
    const RecvxEffectRuntimeTexture *texture = &manifest->textures[entry->texture_index];
    if (!texture->width || !texture->height || texture->width > 1024u || texture->height > 1024u) return 0;
    if (rgba) {
        if (entry->palette_index == UINT16_MAX) {
            /* Original isVQ registration: one model texture with an embedded
             * CLUT. It has no PLI palette index; reuse the actor decoder. */
            RecvxRoomResourceView texture_view = {0};
            texture_view.data = data;
            texture_view.size = size;
            if (recvx_room_decode_texture_at(&texture_view, texture->chunk_offset,
                    rgba, rgba_size, NULL, 0) != RECVX_ROOM_OK) return 0;
        } else if (recvx_effect_runtime_decode_indexed(data, size, manifest,
                entry->texture_index, entry->palette_index, rgba, rgba_size) != RECVX_EFFECT_OK) return 0;
    }
    *width = texture->width; *height = texture->height;
    return 1;
}
int recvx_monitor_font_texture(unsigned slot, unsigned char *rgba, size_t size,
                               uint32_t *width, uint32_t *height)
{
    if (!effect_initialized) return options_font_texture(slot,rgba,size,width,height);
    if (slot>=4 || slot>=effect_slot_count || !width || !height) return 0;
    return monitor_live_registered_texture(system_texture_registrations,slot,rgba,size,width,height,NULL);
}

unsigned recvx_monitor_effect_texture_count(void)
{
    return effect_slot_count;
}

int recvx_monitor_effect_texture(unsigned slot, unsigned char *rgba, size_t rgba_size,
                                 uint32_t *width, uint32_t *height)
{
    if (!effect_initialized || slot >= effect_slot_count || !width || !height) return 0;
    return monitor_live_registered_texture(system_texture_registrations,slot,rgba,rgba_size,width,height,NULL);
}

int recvx_monitor_effect_texture_global_index(unsigned slot, uint32_t *global_index)
{
    if (!effect_initialized || slot >= effect_slot_count) return 0;
    return recvx_texture_registry_global_index(system_texture_registrations,slot,global_index);
}

int recvx_monitor_effect_texture_address_mode(unsigned slot, RecvxTextureAddressMode *mode)
{
    if (!effect_initialized || slot >= effect_slot_count || !mode) return 0;
    return recvx_texture_registry_address_mode(system_texture_registrations,slot,mode);
}

int recvx_monitor_blood_pool_color(float rgb[3])
{
    static uint64_t cached_generation;
    static float cached_rgb[3];
    if (!rgb || !effect_initialized || !effect_resource_generation) return 0;
    if (cached_generation != effect_resource_generation) {
        const unsigned slot = effect_manifest.effect_texture_first[17];
        uint32_t width = 0, height = 0;
        if (slot >= effect_slot_count ||
            !recvx_monitor_effect_texture(slot, NULL, 0, &width, &height) ||
            !width || !height || (uint64_t)width * height > SIZE_MAX / 4u) return 0;
        const size_t pixels = (size_t)width * height;
        unsigned char *rgba = malloc(pixels * 4u);
        if (!rgba) return 0;
        if (!recvx_monitor_effect_texture(slot, rgba, pixels * 4u, &width, &height)) {
            free(rgba); return 0;
        }
        uint64_t sum[3] = {0}, weight = 0;
        for (size_t i = 0; i < pixels; ++i) {
            /* Match the source texture's 0..128 alpha range. Transparent
             * border texels contribute no arbitrary black/bright RGB. */
            const unsigned alpha = rgba[i * 4u + 3u] > 128u ? 128u : rgba[i * 4u + 3u];
            weight += alpha;
            for (unsigned channel = 0; channel < 3; ++channel)
                sum[channel] += (uint64_t)alpha * rgba[i * 4u + channel];
        }
        free(rgba);
        if (!weight) return 0;
        for (unsigned channel = 0; channel < 3; ++channel)
            cached_rgb[channel] = (float)((double)sum[channel] / ((double)weight * 255.0)) * (128.0f / 255.0f);
        cached_generation = effect_resource_generation;
        fprintf(stderr,"Native blood material derived: generation=%llu group=17 palette=0 slot=%u rgb=%.4f,%.4f,%.4f modulation=128/255 scope=neck-cap\n",
            (unsigned long long)cached_generation,slot,cached_rgb[0],cached_rgb[1],cached_rgb[2]);
    }
    memcpy(rgb,cached_rgb,sizeof(cached_rgb));
    return 1;
}

/* WeaponSet changes the inventory immediately. Retire the outgoing flame
 * at once, but never light a hand still holding the previous weapon. */
static int monitor_player_lighter_equipped(void)
{
    return (uint8_t)player_weapon == 1u &&
        (!quick_generation || (player_weapons.initialized && player_weapons.installed_weapon == 1u));
}

/* bhControlPlayer owns only this bit of plp->flg. Reaction and effect
 * projections can write the other bits independently in the same tick. */
static uint32_t monitor_player_lighter_flags(uint32_t flags)
{
    const uint32_t bit = 0x01000000u;
    return monitor_player_lighter_equipped() ? (flags | bit) : (flags & ~bit);
}

static int monitor_publish_player_lighter(void)
{
    sys->player_flags = monitor_player_lighter_flags(sys->player_flags);
    player_action_work.flags = monitor_player_lighter_flags(player_action_work.flags);
    room_runtime.player_state.flags = monitor_player_lighter_flags(room_runtime.player_state.flags);
    /* Active stairs retain the original work across imports. Do not publish
     * an entire action snapshot over a newer damage or event prefix. */
    RecvxActorGraphRoomOwner *owner = room_runtime.actor_graph_owner;
    if (owner && owner->player_bound) {
        const uint32_t flags = monitor_player_lighter_flags(owner->source.player.flg);
        if (flags != owner->source.player.flg)
            return recvx_room_actor_graph_player_flags_publish(&room_runtime, flags);
    }
    return RECVX_ROOM_OK;
}

static int monitor_player_lighter_slot(int slot)
{
    if (slot < 0 || slot >= RECVX_EFFECT_INSTANCE_CAPACITY) return 0;
    const RecvxEffectInstance *effect = &effect_instances.instances[slot];
    return (effect->flags & 3u) && effect->id == 9u && effect->type == 2u &&
        effect->link_kind == 1u && effect->link_index == 0u && effect->link_node == 9u;
}

const RecvxEffectInstance *recvx_monitor_player_lighter_effect(void)
{
    if (!monitor_player_lighter_equipped() || !monitor_player_lighter_slot(player_lighter_effect_slot))
        return NULL;
    const RecvxEffectInstance *effect = &effect_instances.instances[player_lighter_effect_slot];
    return (effect->flags & 1u) && effect->draw_enabled &&
        !(effect->status_flags & 0x1000000u) ? effect : NULL;
}

const RecvxEffectInstance *recvx_monitor_lighter_effect(void)
{
    /* Fixed room flames and linked cinematic flames use the same controller.
     * Follow the script's visibility handoff, including RM0000 record2. */
    if (sys && room_runtime.effects_bound) for (unsigned record=0;
        record<room_runtime.effect_count; ++record) {
        const int slot = room_runtime.effects[record].slot;
        if (slot >= 0 && slot < RECVX_EFFECT_INSTANCE_CAPACITY) {
            const RecvxEffectInstance *room_effect = &effect_instances.instances[slot];
            if (room_effect->id == 9u && room_effect->type == 1u &&
                (room_effect->flags & 1u) && room_effect->draw_enabled &&
                !(room_effect->status_flags & 0x1000000u)) return room_effect;
        }
    }
    return recvx_monitor_player_lighter_effect();
}

uint64_t recvx_monitor_effect_generation(void)
{
    return effect_initialized ? effect_resource_generation : 0;
}

int recvx_monitor_lighter_texture(unsigned char *rgba, size_t size,
    uint32_t *width, uint32_t *height, uint32_t *slot)
{
    if (!effect_initialized || !width || !height || !slot) return 0;
    const unsigned index = effect_manifest.effect_texture_first[8];
    if (index >= effect_slot_count) return 0;
    if (!monitor_live_registered_texture(system_texture_registrations,index,rgba,size,width,height,NULL))return 0;
    *slot = index;
    return 1;
}

unsigned recvx_monitor_effect_animation_count(void)
{
    return effect_animation_count;
}

/* Borrow only the accepted room list for this resource generation. The
 * registry entry globalIndex can differ from immutable surface metadata. */
static int monitor_room_effect_texture(int32_t texture_id,int32_t animation,uint32_t status,
    uint32_t *gidx,uint32_t *stream,uint32_t *slot)
{
    if(!sys || !gidx || !stream || !slot || (status&0x20u) || texture_id<0 || animation<0 ||
       sys->effect_textures.first_slot || !room_effect_lists ||
       room_model_list_generation!=room_resource_generation ||
       recvx_room_effect_texture_selector(&room_runtime,(uint32_t)texture_id,
           (uint32_t)animation,stream,slot) ||
       *stream<room_effect_first || *stream-room_effect_first>=room_runtime.effect_texture_accepted)return 0;
    const MonitorRoomModelList *list=&room_effect_lists[*stream-room_effect_first];
    if(!list->textures || *slot>=list->count)return 0;
    return recvx_texture_registry_global_index(list->registrations,*slot,gidx);
}
static int monitor_system_effect_ready(void)
{
    return sys && effect_initialized && effect_resource_generation && !sys->effect_textures.first_slot &&
        sys->effect_textures.ef_ctb==40 && effect_slot_count==40u && system_texture_registrations;
}

/* bhGetGidx and the 3D draw service use the same live ef_tn table.
 * SYSTEM owns 0..19 even when the effect was spawned by a room event. */
static int monitor_effect_texture(int32_t texture_id,int32_t animation,uint32_t status,
    uint32_t *gidx,uint32_t *stream,uint32_t *slot)
{
    if(texture_id>=20)return monitor_room_effect_texture(texture_id,animation,status,gidx,stream,slot);
    if(!gidx || !stream || !slot || texture_id<0 || animation<0 || (status&0x20u) ||
       !monitor_system_effect_ready())return 0;
    const int32_t first=sys->effect_textures.ef_tn[texture_id];
    const uint32_t count=sys->effect_textures.slot_count[texture_id];
    if(first<0 || first>=sys->effect_textures.ef_ctb || !count ||
       count>(uint32_t)(sys->effect_textures.ef_ctb-first) || (uint32_t)animation>=count)return 0;
    const uint32_t actual=(uint32_t)first+(uint32_t)animation;
    uint32_t global_index=0;
    if(!recvx_monitor_effect_texture_global_index(actual,&global_index))return 0;
    *gidx=global_index;*stream=UINT32_MAX-1u;*slot=actual;
    return 1;
}

static int monitor_effect_2d_gidx(void *context,int32_t texture_id,int32_t animation,
    uint32_t status,uint32_t *gidx,uint32_t *stream,uint32_t *slot)
{
    (void)context;
    if(monitor_effect_texture(texture_id,animation,status,gidx,stream,slot))return 1;
    fprintf(stderr,"Native boundary failure: boundary=effect.2d.gidx caller=bhGetGidx "
        "room=%d/%d generation=%llu task=%u pc=0x%x texture=%d animation=%d "
        "status=0x%x partial_writes=retained replay=refused\n",
        sys->stg_no,sys->rom_no,(unsigned long long)room_resource_generation,
        (unsigned)event_runtime.task,event_runtime.pc,texture_id,animation,status);
    return 0;
}
/* Stored gidx is an accepted registry borrow, independent of current
 * tex_id/ani_ct. Draw admission precedes source njDrawTextureSub writes. */
static int monitor_effect_stored_gidx(void *context,uint32_t global_index,
    uint32_t stream,uint32_t local_slot)
{
    uint32_t actual=0;(void)context;
    if(stream==UINT32_MAX-1u)
        return monitor_system_effect_ready() &&
            recvx_monitor_effect_texture_global_index(local_slot,&actual) && actual==global_index;
    return sys && !sys->effect_textures.first_slot && room_effect_lists &&
        room_runtime.effect_texture_owner_map_valid &&
        room_model_list_generation==room_resource_generation && stream>=room_effect_first &&
        stream-room_effect_first<room_runtime.effect_texture_accepted &&
        recvx_texture_registry_global_index(room_effect_lists[stream-room_effect_first].registrations,
            local_slot,&actual) && actual==global_index;
}
/* RM5500 events 20..22/25 own only records 12..20 for the original
 * two-panel selection. Keep the source draw, texture checks and lease
 * retirement, including the frame prepared before event 24 starts the door.
 * Suppress just these packets in both presentation paths. */
static int battle_perspective_plate(unsigned slot)
{
    if(!event_runtime.battle_selection_mask || sys->gm_mode!=3 || sys->stg_no!=5 ||
       sys->rom_no!=50 || sys->rcase || room_runtime.effect_count!=21u)return 0;
    for(unsigned i=12u;i<=20u;++i) {
        const RecvxRoomEffectRecord *record=&room_runtime.effects[i];
        if(record->slot==(int)slot && record->spawn.id==20u && record->spawn.type==46u)return 1;
    }
    return 0;
}

unsigned recvx_monitor_effect_2d_draws(RecvxEffect2DDraw *draws, unsigned capacity)
{
    const unsigned count=effect_instances.trs2d_count;
    if(count>RECVX_EFFECT_INSTANCE_CAPACITY || (count &&
        effect_instances.trs2d_generation!=recvx_monitor_room_generation())) {
        fprintf(stderr,"Native boundary failure: boundary=effect.2d.queue caller=bhDrawTrsEffect2D "
            "stage=%d room=%d case=%d generation=%llu queue_generation=%llu count=%u "
            "tick=%u task=%d script_pc=0x%x reason=capacity-or-generation partial_writes=retained replay=refused\n",
            sys->stg_no,sys->rom_no,sys->rcase,(unsigned long long)recvx_monitor_room_generation(),
            (unsigned long long)effect_instances.trs2d_generation,count,event_runtime.timer,
            event_runtime.task,event_runtime.pc);
        monitor_failure="2D source queue generation required";return UINT32_MAX;
    }
    if(!draws)return count; /* Size query cannot bind textures or write source Z. */
    const RecvxMonitorDrawViewContext *prepared=recvx_monitor_draw_view_context();
    if(recvx_monitor_effect_packets_prepared(prepared) || (!prepared && effect_frame_source_phase)) {
        monitor_failure="2D source draw already prepared; immutable bundle required";
        return UINT32_MAX;
    }
    if(capacity<count) {
        fprintf(stderr,"Native boundary failure: boundary=effect.2d.output caller=bhDrawTrsEffect2D "
            "generation=%llu count=%u capacity=%u partial_writes=retained replay=refused\n",
            (unsigned long long)recvx_monitor_room_generation(),count,capacity);
        monitor_failure="2D source output capacity required";return UINT32_MAX;
    }
    /* Bind emitted records to one published context by value. This getter
     * is read-only; hidden output never requires a context. Preserve the
     * reached source Z prefix before refusing an emitted record. */
    const RecvxMonitorDrawViewContext *view_context=recvx_monitor_draw_view_context();
    const uint64_t view_generation=view_context?view_context->generation:0;
    const uint64_t view_serial=view_context?view_context->view_serial:0;
    for(unsigned at=0;at<count;++at) {
        const unsigned slot=effect_instances.trs2d_slots[at];
        memset(&draws[at],0,sizeof(draws[at]));
        if(recvx_effect_source_2d_draw(&effect_instances,slot,sys->gm_flg,
                &draws[at],monitor_effect_stored_gidx,NULL)) {
            fprintf(stderr,"Native boundary failure: boundary=effect.2d.draw caller=bhDrawTrsEffect2D "
                "stage=%d room=%d case=%d generation=%llu queue_generation=%llu "
                "tick=%u task=%d script_pc=0x%x queue=%u slot=%u partial_writes=retained replay=refused\n",
                sys->stg_no,sys->rom_no,sys->rcase,(unsigned long long)recvx_monitor_room_generation(),
                (unsigned long long)effect_instances.trs2d_generation,event_runtime.timer,
                event_runtime.task,event_runtime.pc,at,slot);
            monitor_failure="2D source draw owner required";return UINT32_MAX;
        }
        if(draws[at].draw_enabled) {
            if(!view_serial || view_generation!=effect_instances.trs2d_generation) {
                fprintf(stderr,"Native boundary failure: boundary=effect.2d.view-serial caller=bhDrawTrsEffect2D "
                    "stage=%d room=%d case=%d generation=%llu queue_generation=%llu "
                    "view_generation=%llu view_serial=%llu tick=%u task=%d script_pc=0x%x "
                    "queue=%u slot=%u reason=published-context-owner partial_writes=retained replay=refused\n",
                    sys->stg_no,sys->rom_no,sys->rcase,(unsigned long long)recvx_monitor_room_generation(),
                    (unsigned long long)effect_instances.trs2d_generation,(unsigned long long)view_generation,
                    (unsigned long long)view_serial,event_runtime.timer,event_runtime.task,event_runtime.pc,at,slot);
                monitor_failure="2D source draw view serial required";return UINT32_MAX;
            }
            draws[at].source_generation=view_generation;
            draws[at].source_view_serial=view_serial;
            if(battle_perspective_plate(slot))draws[at].draw_enabled=0;
        }
    }
    return count;
}

/* Called at the original 110 njSetAspect point, after its BHD-derived
 * state write. NaView remains the single authority consumed by Camera/Light;
 * the existing service preserves its own field/register failure prefixes. */
static int monitor_screen_aspect(void *context,float aspect_y)
{
    (void)context;
    BHD_ASPECT_Y=aspect_y;
    njSetAspect(BHD_ASPECT_X,aspect_y);
    return 0;
}

/* The cleared room selector fallback belongs only to the 3D caller. */
static int monitor_effect_3d_texture(int32_t texture_id,int32_t animation,uint32_t status,
    uint32_t *gidx,uint32_t *stream,uint32_t *slot)
{
    /* bhEff119 uses ef_tn[39] + 0. bhSetRoom clears 30..99 before
     * assigning room lists. Without a record 39 this selects SYSTEM
     * slot zero, even on return from a room which registered 39. */
    const int cleared_39=texture_id==39 && !animation && sys &&
        sys->effect_textures.ef_tn[39]==0 && room_runtime.effect_texture_stream[39]==UINT32_MAX;
    if(cleared_39) {
        if(!room_resource_generation || room_model_list_generation!=room_resource_generation ||
           room_model_gpu_retired || !room_effect_lists || !room_runtime.effect_texture_owner_map_valid ||
           room_runtime.effect_textures!=&sys->effect_textures ||
           room_runtime.effect_texture_accepted!=room_runtime.effect_texture_total ||
           sys->effect_textures.nbTexture!=sys->effect_textures.ef_ct || sys->effect_textures.ef_tn[0])
            return 0;
        texture_id=0;
    }
    return monitor_effect_texture(texture_id,animation,status,gidx,stream,slot);
}

/* The draw facade supplies its own source-specific refusal context. */
static int monitor_effect_draw_texture(void *context,int32_t texture_id,int32_t animation,
    uint32_t status,uint32_t *gidx,uint32_t *stream,uint32_t *slot)
{
    (void)context;
    return monitor_effect_3d_texture(texture_id,animation,status,gidx,stream,slot);
}

/* Stateless bridge into the room-owned sampler. The effect library borrows
 * code and copied values, without a link dependency on the higher room library. */
static int monitor_effect_draw_fog(const RecvxEffect3DProjectionBorrow *borrow,float view_z,float *power)
{
    if(!borrow)return RECVX_ROOM_BAD_ARGUMENT;
    RecvxRoomFogState fog={0};
    if(borrow->fog_enabled) {
        fog.density=borrow->fog_density;fog.valid=borrow->fog_valid;
        fog.color=borrow->fog_color;
        memcpy(fog.table,borrow->fog_table,sizeof(fog.table));
    }
    return recvx_room_fog_sample(&fog,view_z,borrow->fog_enabled,power,NULL,0);
}

typedef struct MonitorEffectDrawBorrow {
    uint64_t generation;
    const RecvxEffect3DPresentation *presentation;
    const RecvxMonitorDrawViewContext *phase;
    uint64_t token;
} MonitorEffectDrawBorrow;

static int monitor_prepared_draw_texture(void *context,int32_t texture_id,int32_t animation,
    uint32_t status,uint32_t *gidx,uint32_t *stream,uint32_t *slot)
{
    MonitorEffectDrawBorrow *borrow=context;
    if(!monitor_effect_3d_texture(texture_id,animation,status,gidx,stream,slot))return 0;
    return borrow && !effect_frame_host.texture(effect_frame_host_context,*stream,*slot,&borrow->token);
}
static int monitor_prepared_stored_gidx(void *context,uint32_t gidx,uint32_t stream,uint32_t slot)
{
    MonitorEffectDrawBorrow *borrow=context;
    if(!monitor_effect_stored_gidx(NULL,gidx,stream,slot))return 0;
    return borrow && !effect_frame_host.texture(effect_frame_host_context,stream,slot,&borrow->token);
}

static int monitor_prepared_crane_texture(void *context,unsigned logical,uint32_t *stream,uint32_t *slot,uint64_t *token)
{
    MonitorEffectDrawBorrow *borrow=context; uint32_t gidx=0;
    const int hydraulic=logical>=441u && logical<=444u;
    if((logical!=44u && logical!=440u && !hydraulic) || !stream || !slot || !token || !borrow ||
       !monitor_effect_texture(hydraulic?441:(int32_t)logical,hydraulic?(int32_t)(logical-441u):0,
            0,&gidx,stream,slot))return 1;
    if(effect_frame_host.texture(effect_frame_host_context,*stream,*slot,token) || !*token)return 1;
    borrow->token=*token; return 0;
}
static int monitor_prepared_crane_emit(void *context,uint64_t token,unsigned queue,unsigned source_slot,
    const RecvxCraneDrawPacket *draw)
{
    MonitorEffectDrawBorrow *borrow=context;
    if(!borrow || !draw)return 1;
    return effect_frame_host.emit_crane(effect_frame_host_context,token,queue,source_slot,draw);
}

/* Reached after source W publication. Copy one current-generation borrow;
 * no pointer into the derived camera cache or mutable fog table escapes. */
static int monitor_effect_draw_projection(void *context,RecvxEffect3DProjectionBorrow *borrow)
{
    const MonitorEffectDrawBorrow *input=(const MonitorEffectDrawBorrow *)context;
    const RecvxMonitorDrawViewContext *view_context=input && input->phase ?
        input->phase:recvx_monitor_draw_view_context();
    if(!borrow || !input || !input->generation || !view_context ||
        input->generation!=view_context->generation || (!input->phase && !view_context->valid))return 0;
    const RecvxRoomCameraView *view=&view_context->camera;
    RecvxEffect3DProjectionBorrow prepared={0};
    prepared.generation=input->generation;
    prepared.view_serial=view_context->view_serial;
    prepared.full_draw_serial=(view_context->full_heat_scope && !view_context->mirror_phase)?view_context->full_draw_serial:0;
    if(input->phase) {
        if(effect_frame_host.projection(effect_frame_host_context,&prepared.presentation))return 0;
    } else if(input->presentation)prepared.presentation=*input->presentation;
    prepared.sample_fog=monitor_effect_draw_fog;
    if(view_context->state_flags&0x100u) {
        prepared.mirror_plane=view_context->mirror_plane;prepared.mirror_plane_valid=1;
    }
    memcpy(prepared.view,view->view_matrix,sizeof(prepared.view));
    memcpy(prepared.view_projection,view->view_projection,sizeof(prepared.view_projection));
    prepared.camera_distance=view->screen_distance;
    prepared.screen_width=view_context->screen_width;prepared.screen_height=view_context->screen_height;
    prepared.aspect[0]=view_context->aspect[0];prepared.aspect[1]=view_context->aspect[1];
    prepared.offset[0]=view_context->offset[0];prepared.offset[1]=view_context->offset[1];
    prepared.fog_enabled=(uint8_t)(view_context->movie_fog>0);
    prepared.fog_valid=view_context->fog.valid;
    if(prepared.fog_valid) {
        prepared.fog_density=view_context->fog.density;
        prepared.fog_color=view_context->fog.color;
        memcpy(prepared.fog_table,view_context->fog.table,sizeof(prepared.fog_table));
    }
    *borrow=prepared;return 1;
}

/* The prepared phase is still being assembled. Only the legacy path
 * requires a published view. Never use a previous view to fill a gap. */
static void monitor_effect_3d_failure(const MonitorEffectDrawBorrow *borrow,int trs,
    unsigned count,unsigned at,unsigned slot,const char *reason)
{
    const char *caller=trs?"bhDrawTrsEffect3D":"bhDrawOpqEffect3D";
    const int id=slot<RECVX_EFFECT_INSTANCE_CAPACITY?(int)effect_instances.instances[slot].id:-1;
    const RecvxMonitorDrawViewContext *view=borrow->phase?borrow->phase:recvx_monitor_draw_view_context();
    if(view && view->generation==borrow->generation) {
        fprintf(stderr,"Native boundary context: boundary=effect.3d.view caller=%s "
            "stage=%u room=%u case=%u generation=%llu frame=%d tick=%u task=%d script_pc=0x%x "
            "view_serial=%llu draw_serial=%llu cut=%u event_active=%u event_camera=%u "
            "shoulder_view=%u mirror_phase=%u full_heat_scope=%u index=%u slot=%u id=%d\n",
            caller,view->stage,view->room,view->room_case,(unsigned long long)view->generation,
            view->frame,view->event_tick,view->task,view->script_pc,(unsigned long long)view->view_serial,
            (unsigned long long)recvx_monitor_effect_packet_serial(view),view->cut,
            (unsigned)view->event_camera_active,view->event_camera_number,(unsigned)view->shoulder_view,
            view->mirror_phase,view->full_heat_scope,at,slot,id);
    }
    fprintf(stderr,"Native boundary failure: boundary=effect.%s.draw caller=%s "
        "stage=%d room=%d case=%d generation=%llu resource_generation=%llu "
        "tick=%u task=%d script_pc=0x%x count=%u index=%u slot=%u id=%d reason=%s "
        "partial_writes=retained replay=refused\n",
        trs?"trs":"bg",caller,sys->stg_no,sys->rom_no,sys->rcase,(unsigned long long)recvx_monitor_room_generation(),
        (unsigned long long)borrow->generation,event_runtime.timer,event_runtime.task,event_runtime.pc,
        count,at,slot,id,reason);
}

/* Consume retained source queue slots, never a draw-time ID scan.
 * The size query is read-only. Each emitted slot reserves one output record;
 * source-hidden slots publish a disabled record, preserving the queue count.
 * Work fields stay live (as original pointers did), not copied at enqueue. */
static unsigned monitor_source_3d_draws(RecvxEffect3DDraw *draws, unsigned capacity, int trs,
    const RecvxEffect3DPresentation *presentation,const RecvxMonitorDrawViewContext *phase)
{
    const unsigned count=trs?effect_instances.trs3d_count:effect_instances.bg_opaque_count;
    const uint64_t queue_generation=trs?effect_instances.trs3d_generation:effect_instances.bg_opaque_generation;
    const uint16_t *slots=trs?effect_instances.trs3d_slots:effect_instances.bg_opaque_slots;
    const char *kind=trs?"trs":"bg";
    const char *caller=trs?"bhDrawTrsEffect3D":"bhDrawOpqEffect3D";
    if(count>RECVX_EFFECT_INSTANCE_CAPACITY || (count &&
        queue_generation!=recvx_monitor_room_generation())) {
        fprintf(stderr,"Native boundary failure: boundary=effect.%s.queue caller=%s "
            "stage=%d room=%d case=%d generation=%llu resource_generation=%llu count=%u "
            "tick=%u task=%d script_pc=0x%x reason=capacity-or-generation partial_writes=retained replay=refused\n",
            kind,caller,sys->stg_no,sys->rom_no,sys->rcase,(unsigned long long)recvx_monitor_room_generation(),
            (unsigned long long)queue_generation,count,event_runtime.timer,
            event_runtime.task,event_runtime.pc);
        monitor_failure="source 3D queue generation required";return UINT32_MAX;
    }
    if(!draws && !phase)return count;
    if(capacity<count) {
        fprintf(stderr,"Native boundary failure: boundary=effect.%s.output caller=%s "
            "stage=%d room=%d generation=%llu count=%u capacity=%u tick=%u task=%d script_pc=0x%x reason=output-capacity "
            "partial_writes=retained replay=refused\n",kind,caller,sys->stg_no,sys->rom_no,
            (unsigned long long)recvx_monitor_room_generation(),count,capacity,event_runtime.timer,
            event_runtime.task,event_runtime.pc);
        monitor_failure="source 3D output capacity required";return UINT32_MAX;
    }
    MonitorEffectDrawBorrow borrow={queue_generation,presentation,phase,0};
    unsigned smoke_queued[2]={0},smoke_emitted[2]={0};
    const int trace_smoke=trs && phase && !phase->mirror_phase;
    for(unsigned at=0;at<count;++at) {
        const unsigned slot=slots[at];
        RecvxEffect3DDraw local;
        RecvxEffect3DDraw *draw=phase?&local:&draws[at];memset(draw,0,sizeof(*draw));
        borrow.token=0;
        const uint32_t game=phase?phase->game_flags:sys->gm_flg;
        const uint32_t special=phase?phase->special_flags:sys->sp_flg;
        RecvxEffectGidxService texture=phase?monitor_prepared_draw_texture:monitor_effect_draw_texture;
        RecvxEffectStoredGidxService stored=phase?monitor_prepared_stored_gidx:monitor_effect_stored_gidx;
        const int result=trs?
            recvx_effect_source_trs_draw(&effect_instances,slot,game,special,draw,
                texture,stored,monitor_effect_draw_projection,monitor_effect_parent,&borrow):
            recvx_effect_source_bg_draw(&effect_instances,slot,game,special,draw,
                texture,stored,monitor_effect_draw_projection,monitor_effect_parent,&borrow);
        if(result) {
            monitor_effect_3d_failure(&borrow,trs,count,at,slot,
                slot>=RECVX_EFFECT_INSTANCE_CAPACITY?"invalid-slot":"source-refused");
            monitor_failure="source ordinary 3D draw owner required";return UINT32_MAX;
        }
        if(phase && draw->draw_enabled) {
            draw->source_draw_serial=recvx_monitor_effect_packet_serial(phase);
            if(!borrow.token || effect_frame_host.emit3d(effect_frame_host_context,borrow.token,
                    trs?1u:2u,at,slot,draw)) {
                monitor_effect_3d_failure(&borrow,trs,count,at,slot,
                    borrow.token?"command-refused":"missing-token");
                monitor_failure="source ordinary 3D command publication required";return UINT32_MAX;
            }
        }
        if(trace_smoke) {
            const RecvxEffectInstance *instance=&effect_instances.instances[slot];
            const int smoke_kind=instance->id==182u?1:
                instance->id==2u && instance->type==1u && instance->model_version==0u?0:-1;
            if(smoke_kind>=0) {
                ++smoke_queued[smoke_kind];
                if(draw->draw_enabled)++smoke_emitted[smoke_kind];
            }
        }
    }
    if(trace_smoke) {
        static uint64_t last_generation;
        static unsigned seen_states;
        const unsigned state=(smoke_queued[0]?1u:0u)|(smoke_emitted[0]?2u:0u)|
            (smoke_queued[1]?4u:0u)|(smoke_emitted[1]?8u:0u);
        if(last_generation!=phase->generation) {
            last_generation=phase->generation;
            seen_states=1u; /* Omit the empty queue state. */
        }
        const unsigned state_bit=1u<<state;
        if(!(seen_states&state_bit)) {
            fprintf(stderr,"Monitor smoke source draw: stage=%u room=%u case=%u generation=%llu "
                "frame=%d tick=%u camera=%u key=%u id2_queued=%u id2_emitted=%u id182_queued=%u id182_emitted=%u "
                "scope=prepared-source-packets\n",
                phase->stage,phase->room,phase->room_case,(unsigned long long)phase->generation,
                phase->frame,phase->event_tick,phase->event_camera_number,phase->event_camera_key,
                smoke_queued[0],smoke_emitted[0],smoke_queued[1],smoke_emitted[1]);
            seen_states|=state_bit;
        }
    }
    return count;
}

static int monitor_source_crane_draws(const RecvxMonitorDrawViewContext *phase)
{
    RecvxActorSourceState *state=room_actor_graph_active?&room_actor_graph_active->source:NULL;
    if(!phase || !state)return 1;
    if(!state->system.ef_fncn)return 1;
    if(state->system.ef_fncn>RECVX_EFFECT_INSTANCE_CAPACITY)return 0;
    MonitorEffectDrawBorrow borrow={phase->generation,NULL,phase,0};
    const RecvxCraneDrawHost host={monitor_prepared_crane_texture,monitor_prepared_crane_emit};
    const uintptr_t base=(uintptr_t)state->effects;
    for(unsigned at=0;at<state->system.ef_fncn;++at) {
        O_WRK *work=state->system.ef_fnc[at]; const uintptr_t address=(uintptr_t)work;
        if(!work || address<base || address-base>=sizeof(state->effects) ||
           (address-base)%sizeof(*work)) return 0;
        const unsigned slot=(unsigned)((address-base)/sizeof(*work));
        /* bhDraw022 already published world quads during effect control.
         * Preserve queue indices and never replay the callback in the 2D pass. */
        if(work->id==22u && state->room_generation==phase->generation &&
           recvx_room_linear_fragment_draw(state,slot))continue;
        /* bhEff136 uses ef_fnc in several event rooms. render_afterimages
         * reads this exact list in the world pass, including rigid objects. */
        if(work->id==136u && state->room_generation==phase->generation &&
           state->afterimage_arena && state->effect_epoch[slot] &&
           work->mode0==1u && work->ct0>=0 && work->ct0<=4)continue;
        /* Room effect presentation consumes ID217 and Albinoid model ID364.
         * Actor paths consume the other entries. Preserve the shared indices
         * for ID134/137 callbacks. */
        if(work->id==143u || work->id==149u || work->id==217u || work->id==254u || work->id==260u || work->id==261u || work->id==270u ||
           (work->id>=262u && work->id<=264u) || work->id==269u || work->id==273u || work->id==274u || work->id==275u ||
           work->id==302u || work->id==307u || work->id==308u || work->id==309u ||
           work->id==311u || work->id==312u || work->id==354u || work->id==364u ||
           work->id==365u || work->id==366u)continue;
        if(work->id!=134u && work->id!=137u && work->id!=138u) {
            fprintf(stderr,"Native boundary failure: boundary=effect.custom.queue-owner "
                "caller=monitor_source_crane_draws id=%u queue=%u slot=%zu "
                "generation=%llu view_serial=%llu draw_serial=%llu owner=unregistered "
                "tokens=retained replay=refused\n",(unsigned)work->id,at,
                (size_t)((address-base)/sizeof(*work)),(unsigned long long)phase->generation,
                (unsigned long long)phase->view_serial,
                (unsigned long long)recvx_monitor_effect_packet_serial(phase));
            return 0;
        }
        const uint64_t epoch=state->effect_epoch[slot]; borrow.token=0;
        if(!epoch || recvx_crane_draw_source(state,slot,at,epoch,phase->view_serial,
                recvx_monitor_effect_packet_serial(phase),&host,&borrow))return 0;
    }
    return 1;
}

/* The prepared path bypasses the legacy fill diagnostics. Use the captured
 * view and the retained queue, never a fresh slot walk or texture lookup. */
static void monitor_effect_2d_prepare_failure(const RecvxMonitorDrawViewContext *phase,
    const char *reason, int index, int slot)
{
    const int id=slot>=0 && (unsigned)slot<RECVX_EFFECT_INSTANCE_CAPACITY ?
        (int)effect_instances.instances[slot].id : -1;
    fprintf(stderr,"Native boundary failure: boundary=effect.2d.prepare caller=bhDrawTrsEffect2D "
        "stage=%u room=%u case=%u generation=%llu resource_generation=%llu "
        "view_serial=%llu draw_serial=%llu frame=%d tick=%u task=%d script_pc=0x%x "
        "mode=%u count=%u index=%d slot=%d id=%d reason=%s partial_writes=retained replay=refused\n",
        phase->stage,phase->room,phase->room_case,(unsigned long long)phase->generation,
        (unsigned long long)effect_instances.trs2d_generation,(unsigned long long)phase->view_serial,
        (unsigned long long)recvx_monitor_effect_packet_serial(phase),phase->frame,phase->event_tick,
        phase->task,phase->script_pc,phase->mirror_phase,effect_instances.trs2d_count,index,slot,id,reason);
}

static int monitor_effect_queues_prepare(RecvxMonitorDrawViewContext *phase)
{
    /* World modifier geometry is prepared once before Event/camera tail.
     * Mirror consumes that same placement; no second source matrix write. */
    if(!phase->mirror_phase && room_runtime.actor_graph_owner &&
       recvx_room_actor_graph_shadow_prepare(&room_runtime,
            phase->generation,phase->view_serial,phase->part_flags,phase->game_flags)) {
        monitor_failure="source modifier draw placement required";return 0;
    }
    if(!(phase->part_flags&0x10u))return 1;
    if(monitor_source_3d_draws(NULL,RECVX_EFFECT_INSTANCE_CAPACITY,1,NULL,phase)==UINT32_MAX ||
       monitor_source_3d_draws(NULL,RECVX_EFFECT_INSTANCE_CAPACITY,0,NULL,phase)==UINT32_MAX)return 0;
    const unsigned count=effect_instances.trs2d_count;
    if(count>RECVX_EFFECT_INSTANCE_CAPACITY ||
       (count && effect_instances.trs2d_generation!=phase->generation)) {
        monitor_effect_2d_prepare_failure(phase,"capacity-or-generation",-1,-1);
        monitor_failure="source 2D prepare queue required";return 0;
    }
    MonitorEffectDrawBorrow borrow={phase->generation,NULL,phase,0};
    for(unsigned at=0;at<count;++at) {
        const unsigned slot=effect_instances.trs2d_slots[at];
        RecvxEffect2DDraw draw={0};borrow.token=0;
        if(recvx_effect_source_2d_draw(&effect_instances,slot,phase->game_flags,
                &draw,monitor_prepared_stored_gidx,&borrow)) {
            monitor_effect_2d_prepare_failure(phase,"draw-owner",(int)at,(int)slot);
            monitor_failure="source 2D prepare owner required";return 0;
        }
        if(draw.draw_enabled) {
            draw.source_generation=phase->generation;draw.source_view_serial=phase->view_serial;
            draw.source_draw_serial=recvx_monitor_effect_packet_serial(phase);
            if(!borrow.token || (!battle_perspective_plate(slot) &&
               effect_frame_host.emit2d(effect_frame_host_context,borrow.token,at,slot,&draw))) {
                monitor_effect_2d_prepare_failure(phase,borrow.token?"command-publication":"texture-token",(int)at,(int)slot);
                monitor_failure="source 2D command publication required";return 0;
            }
        }
    }
    if(!monitor_source_crane_draws(phase)) {
        monitor_failure="source custom 2D draw owner required";return 0;
    }
    return 1;
}

static int monitor_effect_frame_prepare(RecvxMonitorDrawViewContext *phase)
{
    if(!effect_frame_host.begin) {
        monitor_failure="Game source draw host required";return 0;
    }
    /* bhAllDrawModel is independent of pt10. Ordinary retains its existing
     * counter; the bounded full commands borrow the already reserved full
     * invocation, never incrementing or relabelling the ordinary identity. */
    if(phase->effect_prepare_scope==1u && !phase->full_three_queue_scope) {
        if(ordinary_draw_serial==UINT64_MAX) {
            monitor_failure="Game ordinary model draw serial exhausted";return 0;
        }
        phase->source_draw_serial=++ordinary_draw_serial;
    }
    if(!recvx_monitor_effect_packet_serial(phase)) {
        monitor_failure="Game prepared command invocation required";return 0;
    }
    effect_frame_source_phase=1;effect_frame_attempt_view=*phase;
    effect_frame_attempt=1;
    if(effect_frame_host.begin(effect_frame_host_context,phase)) {
        monitor_failure="Game source draw begin required";return 0;
    }
    if(!monitor_model_capture(phase,0u) || !monitor_effect_queues_prepare(phase) ||
       !monitor_model_capture(phase,1u))return 0;
    if(phase->mirror_draw_serial) {
        RecvxMonitorDrawViewContext mirror=*phase;
        mirror.mirror_phase=1u;mirror.game_flags|=0x4000u;
        if(recvx_camera_project_mirror(&phase->camera,phase->mirror_plane.position,
            phase->mirror_plane.normal,phase->aspect,phase->full_heat_scope!=0,&mirror.camera) ||
           recvx_camera_mirror_hide(&room_runtime,phase->state_flags,phase->camera_flags,&mirror.camera)) {
            monitor_failure="Game reflected camera/hide owner required";return 0;
        }
        if(phase->full_heat_scope) {
            mirror.screen_width=640.0f;mirror.screen_height=480.0f;
            mirror.offset[0]=mirror.offset[1]=2048.0f;
        }
        if(!effect_frame_host.mirror || effect_frame_host.mirror(effect_frame_host_context,&mirror)) {
            monitor_failure="Game reflected bundle owner required";return 0;
        }
        if(!monitor_model_capture(&mirror,2u) || !monitor_effect_queues_prepare(&mirror))return 0;
    }
    return 1;
}

unsigned recvx_monitor_effect_3d_draws(RecvxEffect3DDraw *draws, unsigned capacity,
    const RecvxEffect3DPresentation *presentation)
{
    unsigned count = 0;
    unsigned smoke_emitters = 0, smoke_children = 0, smoke_drawable = 0;
    if (!draws && capacity) return 0;
    for (unsigned slot = 0; slot < RECVX_EFFECT_INSTANCE_CAPACITY; ++slot) {
        const RecvxEffectInstance *instance = &effect_instances.instances[slot];
        if ((instance->flags & 1u) && instance->id == 181u &&
            !(instance->status_flags & 0x1000000u)) ++smoke_emitters;
        if ((instance->flags & 1u) && instance->id == 182u &&
            !(instance->status_flags & 0x1000000u)) {
            ++smoke_children;
            if (instance->draw_enabled) ++smoke_drawable;
        }
        /* Adopted NONE producers are consumed from their actual source
         * ef_trs tokens below. Independent actor/fire projections keep this route. */
        if(instance->native_owner==RECVX_EFFECT_NATIVE_OWNER_NONE &&
            (instance->id==155u || instance->id==163u || instance->id==176u || instance->id==180u || instance->id==182u || instance->id==188u ||
             instance->id==201u || instance->id==210u || instance->id==211u || instance->id==212u || instance->id==213u ||
             instance->id==218u || instance->id==232u || instance->id==233u || instance->id==234u || instance->id==235u))continue;
        if (!(instance->flags & 1u) || !instance->draw_enabled ||
            (instance->flags & 0x1000000u) || (instance->status_flags & 0x1000000u) ||
            (instance->id != 201u && instance->id != 218u &&
            instance->id != 155u && instance->id != 180u && instance->id != 182u && instance->id != 211u && instance->id != 232u && instance->id != 234u && instance->id != 235u && instance->id != 352u)) continue;
        if (count < capacity) {
            memset(&draws[count], 0, sizeof(draws[count]));
            memcpy(draws[count].position, instance->position, sizeof(draws[count].position));
            memcpy(draws[count].scale, instance->scale, sizeof(draws[count].scale));
            memcpy(draws[count].local_position, instance->quad_position, sizeof(draws[count].local_position));
            memcpy(draws[count].uv, instance->quad_uv, sizeof(draws[count].uv));
            draws[count].angle_z = instance->angle[2];
            if (instance->id == 235u && !(instance->flags & 0x100000u)) {
                /* bhDrawTrsEffect3D keeps the authored Z/Y/X rotation unless
                 * the billboard bit requests njUnitRotPortion. Panel235 is
                 * fixed to the wall; camera-facing placement inverted its UVs. */
                RecvxRoomEntityState transform = {0};
                if ((instance->flags & 0x80u) && !(instance->flags & 0x200000u)) {
                    monitor_failure = "fixed panel active parent matrix required";
                    return UINT32_MAX;
                }
                memcpy(transform.angles, instance->angle, sizeof(transform.angles));
                if (recvx_room_entity_matrix(&transform, NULL, 0, NULL, 0)) {
                    monitor_failure = "fixed panel rotation matrix malformed";
                    return UINT32_MAX;
                }
                draws[count].world_space = 1;
                draws[count].angle_z = 0;
                for (unsigned corner = 0; corner < 4; ++corner) {
                    const float x = instance->quad_position[corner][0] * instance->scale[0];
                    const float y = instance->quad_position[corner][1] * instance->scale[1];
                    const float z = instance->quad_position[corner][2] * instance->scale[2];
                    for (unsigned axis = 0; axis < 3; ++axis)
                        draws[count].local_position[corner][axis] =
                            x * transform.matrix[axis] + y * transform.matrix[4 + axis] +
                            z * transform.matrix[8 + axis];
                }
                draws[count].scale[0] = draws[count].scale[1] = draws[count].scale[2] = 1;
            }
            draws[count].color = instance->color;
            if(instance->id==182u || instance->id==211u || instance->id==232u || instance->id==234u) {
                draws[count].vertex_colors=1;draws[count].color=UINT32_MAX;
                memcpy(draws[count].corner_color,instance->quad_color,sizeof(instance->quad_color));
            }
            draws[count].texture_stream = UINT32_MAX;
            /* tex_id indexes ef_tn, never the TIM2 global index. ani_ct
             * selects a local registration slot (bhEff180 type1 uses 1). */
            if(instance->texture_animation<0 || instance->texture_animation>UINT16_MAX) {
                monitor_failure="effect source ani_ct outside draw slot range";return UINT32_MAX;
            }
            draws[count].texture_slot = (uint16_t)instance->texture_animation;
            if (instance->texture_id >= 0) {
                uint32_t stream = UINT32_MAX, local_slot = 0;
                if (!recvx_room_effect_texture_selector(&room_runtime, (uint32_t)instance->texture_id,
                        (uint32_t)instance->texture_animation, &stream, &local_slot)) {
                    draws[count].texture_stream = stream;
                    draws[count].texture_slot = (uint16_t)local_slot;
                }
            }
            if (instance->id == 352u) {
                draws[count].texture_stream = UINT32_MAX - 1u;
                draws[count].texture_slot = (uint16_t)(effect_manifest.effect_texture_first[8] +
                    (uint32_t)instance->texture_animation);
            }
            if(instance->id==123u) {
                draws[count].texture_stream=UINT32_MAX-1u;
                draws[count].texture_slot=effect_manifest.effect_texture_first[2];
            }
            draws[count].id = instance->id;
            draws[count].type = instance->type;
            draws[count].animation_index = instance->animation_index;
            draws[count].blend_source = instance->blend_source;
            draws[count].blend_destination = instance->blend_destination;
            draws[count].draw_enabled = instance->draw_enabled && (instance->flags & 1u) &&
                !(instance->flags & 0x1000000u) && !(instance->status_flags & 0x1000000u);
        }
        ++count;
    }
    const unsigned weapon_start=count<capacity?count:capacity;
    count+=recvx_weapon_fire_draws(weapon_fire_state,draws?draws+weapon_start:NULL,capacity-weapon_start);
    const unsigned blood_start = count < capacity ? count : capacity;
    const unsigned blood_capacity = capacity - blood_start;
    const unsigned blood = recvx_room_actor_graph_blood_draws(room_actor_graph_active,
        draws ? draws + blood_start : NULL, blood_capacity, RECVX_ACTOR_EFFECT_DRAW_ORDINARY, 0u);
    if(blood==UINT32_MAX) {
        monitor_failure="source actor effect draw/texture owner required";
        return UINT32_MAX;
    }
    for (unsigned i = 0; i < blood && i < blood_capacity; ++i) {
        RecvxEffect3DDraw *draw = &draws[blood_start + i];
        if(draw->id==253u) {
            /* Sand's tex_id82/83 is a room ef_tn selector, not a SYSTEM slot. */
            uint32_t stream=UINT32_MAX,slot=0;
            if(recvx_room_effect_texture_selector(&room_runtime,draw->texture_slot,0,&stream,&slot) ||
               slot>UINT16_MAX) {
                monitor_failure="source sand room texture owner required";return UINT32_MAX;
            }
            draw->texture_stream=stream;draw->texture_slot=(uint16_t)slot;
        } else if((draw->id==252u || draw->id==306u) && draw->texture_stream==UINT32_MAX-1u) {
            uint32_t gidx, stream, slot;
            if (!monitor_effect_3d_texture(draw->texture_slot, 0, 0, &gidx, &stream, &slot) || slot > UINT16_MAX) {
                monitor_failure=draw->id==306u?"effect.306.system-texture":"effect.fire252.system-texture";
                return UINT32_MAX;
            }
            draw->texture_stream=stream;draw->texture_slot=(uint16_t)slot;
        } else if(draw->texture_stream==UINT32_MAX-1u && draw->id!=13u && draw->id!=18u &&
                  draw->id!=22u && draw->id!=130u && draw->id!=131u && draw->id!=132u && draw->id!=254u &&
                  draw->id!=143u && draw->id!=264u && draw->id!=274u && draw->id!=275u) {
            /* alexia_texture already resolved the SYSTEM selectors 4/8/9.
             * Only sprite frames still need an atlas offset here. */
            draw->texture_slot += effect_manifest.effect_texture_first[draw->id == 19u ? 19u : draw->id == 300u ? 17u : (draw->id == 305u || draw->id == 128u || draw->id == 239u) ? 2u :
                draw->id == 302u || draw->id == 355u || draw->id == 148u ? 4u : draw->id == 257u ? 2u : 5u];
        }
    }
    count += blood;
    /* Adopted producers, including black smoke, use retained source slots.
     * Independent weapon/actor projections still have separate draw lists. */
    const unsigned trs_start=count<capacity?count:capacity;
    const RecvxMonitorDrawViewContext *prepared=recvx_monitor_draw_view_context();
    const int prepared_main=recvx_monitor_effect_packets_prepared(prepared);
    if(draws && !prepared && effect_frame_source_phase) {
        monitor_failure="source 3D frame revoked; immutable bundle required";return UINT32_MAX;
    }
    const unsigned trs=prepared_main?0:monitor_source_3d_draws(draws?draws+trs_start:NULL,
        capacity-trs_start,1,presentation,NULL);
    if(trs==UINT32_MAX)return UINT32_MAX;
    count+=trs;
    /* The existing opaque phase follows the ordinary transparent subset. */
    const unsigned bg_start=count<capacity?count:capacity;
    const unsigned bg=prepared_main?0:monitor_source_3d_draws(draws?draws+bg_start:NULL,
        capacity-bg_start,0,presentation,NULL);
    if(bg==UINT32_MAX)return UINT32_MAX;
    count+=bg;
    static uint64_t smoke_trace_generation;
    if (smoke_emitters || smoke_children) {
        const uint64_t generation = recvx_monitor_room_generation();
        if (smoke_trace_generation != generation) {
            fprintf(stderr, "Monitor smoke draw census: generation=%llu emitters=%u children=%u drawable=%u submitted=%u\n",
                (unsigned long long)generation, smoke_emitters, smoke_children, smoke_drawable, count);
            smoke_trace_generation = generation;
        }
    }
    return count;
}


unsigned recvx_monitor_grenade_overlays(uint32_t *colors,unsigned capacity)
{
    const RecvxMonitorDrawViewContext *view=recvx_monitor_draw_view_context();
    if(!view || !(view->part_flags&0x10u))return 0;
    return recvx_room_actor_graph_grenade_overlays(room_actor_graph_active,
        view->generation,view->game_flags,colors,capacity);
}

unsigned recvx_monitor_albinoid_light_draws(RecvxEffect3DDraw *draws,unsigned capacity)
{
    return recvx_room_actor_graph_blood_draws(room_actor_graph_active,draws,capacity,
        RECVX_ACTOR_EFFECT_DRAW_ALBINOID_LIGHT,0u);
}

/* Original bhDrawEffect invokes ef_fnc after ordinary/punch2D, not in
 * ef_trs. These existing weather snapshots keep their own source owner. */
unsigned recvx_monitor_effect_custom_draws(RecvxEffect3DDraw *draws,unsigned capacity)
{
    const unsigned weather=recvx_weather_draws(weather_state,NULL,0);
    const RecvxMonitorDrawViewContext *view=recvx_monitor_draw_view_context();
    const float *camera=view?view->camera.view_matrix:NULL;
    const RecvxWindState *wind=sys?&sys->wind:NULL;
    const unsigned snow=recvx_weather_snow_draws(weather_state,wind,camera,
        draws && capacity>=weather ? draws+weather : NULL,
        draws && capacity>=weather ? capacity-weather : 0);
    if(snow==UINT32_MAX || weather>=UINT32_MAX-snow) {
        monitor_failure="effect219.snow.draw-owner";return UINT32_MAX;
    }
    const unsigned weather_count=weather+snow;
    const unsigned debris=recvx_room_actor_graph_blood_draws(room_actor_graph_active,
        draws && capacity>=weather_count ? draws+weather_count : NULL,
        draws && capacity>=weather_count ? capacity-weather_count : 0,RECVX_ACTOR_EFFECT_DRAW_CUSTOM,
        view?view->part_flags:0u);
    if(debris>=UINT32_MAX-weather_count) {
        monitor_failure="actor custom effect draw owner required";return UINT32_MAX;
    }
    const unsigned count=weather_count+debris;
    if(!draws)return count;
    if(capacity<count || recvx_weather_draws(weather_state,draws,weather)!=weather) {
        monitor_failure="custom effect output capacity required";return UINT32_MAX;
    }
    for(unsigned i=0;i<weather;++i) {
        RecvxEffect3DDraw *draw=&draws[i];
        if(draw->id==107u) {
            uint32_t stream=UINT32_MAX,slot=0;
            if(recvx_room_effect_texture_selector(&room_runtime,32u,draw->texture_slot,&stream,&slot) || slot>UINT16_MAX) {
                monitor_failure="weather effect accepted texture slot required";return UINT32_MAX;
            }
            draw->texture_stream=stream;draw->texture_slot=(uint16_t)slot;
        }
    }
    if(snow) {
        uint32_t gidx,stream,slot;
        if(!monitor_effect_texture(409,0,0,&gidx,&stream,&slot) || slot>UINT16_MAX) {
            monitor_failure="effect219.snow.room-texture409-owner";return UINT32_MAX;
        }
        for(unsigned i=weather;i<weather_count;++i) {
            if(draws[i].id!=219u || draws[i].texture_slot!=409u) {
                monitor_failure="effect219.snow.texture-token";return UINT32_MAX;
            }
            draws[i].texture_stream=stream;draws[i].texture_slot=(uint16_t)slot;
        }
    }
    return count;
}

static int monitor_room_effect_texture_step(void *context, uint32_t id,
    uint32_t stream, uint32_t offset, RecvxRoomEffectTextureAccepted *accepted,
    char *error, size_t error_size)
{
    (void)context;
    if (!accepted || room_runtime.effect_textures != &sys->effect_textures ||
        id >= 450u || !room_effect_lists || stream < room_effect_first ||
        stream - room_effect_first >= room_effect_count ||
        stream - room_effect_first != room_runtime.effect_texture_accepted ||
        room_runtime.effect_texture_stream[id] != stream)
    {
        if (error && error_size) snprintf(error, error_size, "room effect callback owner/stream invalid");
        return RECVX_ROOM_BAD_ARGUMENT;
    }
    if (!source_palettes.active || inventory_palettes.active) {
        monitor_failure = "Monitor room effect source palette owner required";
        return RECVX_ROOM_REQUIRED;
    }
    RecvxEffectPaletteOwner palettes = { &sys->ef_pbnk, source_palettes.words,
        source_palettes.known, &sys->gm_flg, NULL };
    const int32_t palette_bank_before = sys->ef_pbnk;
    MonitorRoomModelList *list = &room_effect_lists[stream - room_effect_first];
        if (!list->textures) {
            if (list->registrations) {
                monitor_failure="Monitor room registered prefix requires retirement";return RECVX_ROOM_REQUIRED;
            }
            RecvxTextureRegistryList *previous=stream==room_effect_first ? system_texture_registrations :
                room_effect_lists[stream-room_effect_first-1u].registrations;
            list->registrations=recvx_texture_registry_list_create(texture_registry,previous);
            if (!list->registrations)return RECVX_ROOM_REQUIRED;
            palettes.registrations=list->registrations;
            const uint32_t count = monitor_u32(room_view.data + room_view.texture_offset);
            size_t end = room_view.size;
            for (uint32_t i = 0; i < count; ++i) {
                const uint32_t candidate = monitor_u32(room_view.data + (size_t)room_view.texture_offset + 4u + (size_t)i*4u);
                if (candidate > offset && candidate < end) end = candidate;
            }
            /* Large parser workspace is transient heap storage, not an x64 stack overlay. */
            RecvxEffectRuntimeManifest *manifest = calloc(1,sizeof(*manifest));
            if (!manifest) { monitor_failure = "Monitor room effect parser allocation required"; return RECVX_ROOM_REQUIRED; }
            const int stream_result = recvx_effect_append_texture_stream_live(room_view.data,end,offset,manifest,&palettes);
            monitor_source_palette_mark(room_resource_generation, manifest->palette_count);
            if (stream_result != RECVX_EFFECT_OK || !manifest->texture_slot_count) {
                fprintf(stderr,"Monitor boundary=room.effect-palette.decode caller=bhSetMemPvpTexture generation=%llu stream=%u bank_before=%d bank_after=%d palette_prefix=retained dirty=%u\n",
                    (unsigned long long)room_resource_generation,stream,palette_bank_before,sys->ef_pbnk,(sys->gm_flg & 0x4u) != 0);
                free(manifest); monitor_failure = "Monitor room effect texture stream required"; return RECVX_ROOM_REQUIRED;
            }
            const unsigned slots = manifest->texture_slot_count;
            if (sys->effect_textures.ef_ct < 0 || sys->effect_textures.ef_ct > 450 ||
                slots > 450u - (unsigned)sys->effect_textures.ef_ct) {
                free(manifest); monitor_failure = "Monitor room effect slot capacity required";
                return RECVX_ROOM_REQUIRED;
            }
            uint32_t resolved_bank=UINT32_MAX;
            if (!recvx_texture_registry_bank(list->registrations,0u,&resolved_bank,0)) {
                free(manifest);return RECVX_ROOM_REQUIRED;
            }
            const uint8_t first_bank=(uint8_t)resolved_bank;
            RecvxModelTexture *staged = calloc(slots,sizeof(*staged));
            if (!staged) { free(manifest); monitor_failure = "Monitor room effect pixels allocation required"; return RECVX_ROOM_REQUIRED; }
            for (unsigned i = 0; i < slots; ++i) {
                uint32_t width = 0, height = 0;
                if (!recvx_texture_registry_global_index(list->registrations,i,&staged[i].info.global_index) ||
                    !monitor_live_registered_texture(list->registrations,i,NULL,0,&width,&height,&staged[i].address_mode)) goto failed;
                staged[i].info.width = (uint16_t)width; staged[i].info.height = (uint16_t)height;
                staged[i].rgba_size = (size_t)width*height*4u;
                staged[i].rgba = malloc(staged[i].rgba_size);
                if (!staged[i].rgba || !monitor_live_registered_texture(list->registrations,i,staged[i].rgba,staged[i].rgba_size,&width,&height,&staged[i].address_mode)) goto failed;
            }
            free(manifest);
            list->textures = staged; list->count = slots; list->first_bank = first_bank;
            goto decoded;
failed:
            free(manifest); recvx_model_textures_destroy(staged,slots);
            fprintf(stderr,"Monitor boundary=room.effect-texture.decode caller=bhSetRoom generation=%llu stream=%u accepted_prefix=%u partial_cpu=retired palette_prefix=retained bank=%d\n",
                (unsigned long long)room_resource_generation,stream,room_runtime.effect_texture_accepted,sys->ef_pbnk);
            monitor_failure = "Monitor room effect texture decode required"; return RECVX_ROOM_REQUIRED;
        }
decoded:
        if (!room_model_textures_publish || room_model_textures_publish(room_model_textures_context,
                room_resource_generation,stream,list->textures,list->count)) {
            fprintf(stderr,"Monitor boundary=room.effect-texture.publish caller=bhSetRoom generation=%llu stream=%u accepted_prefix=%u cpu=retained palette_prefix=retained bank=%d\n",
                (unsigned long long)room_resource_generation,stream,room_runtime.effect_texture_accepted,sys->ef_pbnk);
            monitor_failure = "Monitor room effect GPU publication required"; return RECVX_ROOM_REQUIRED;
        }
    accepted->slot_count = list->count;
    accepted->first_bank = list->first_bank;
    return RECVX_ROOM_OK;
}

static int monitor_room_effect_lists_publish(void)
{
    char error[192] = {0};
    if (!effect_initialized || !room_model_lists || room_model_gpu_retired || room_model_list_generation != room_resource_generation) return 0;
    if (room_runtime.effect_texture_attempted && !room_runtime.effect_texture_owner_map_valid) {
        fprintf(stderr,"Monitor boundary=room.effect-texture.replay caller=bhSetRoom generation=%llu accepted_prefix=%u partial_writes=retained replay=refused\n",
            (unsigned long long)room_resource_generation, room_runtime.effect_texture_accepted);
        monitor_failure = "Monitor effect texture prefix retained; retirement required before replay";
        return 0;
    }
    if (!room_effect_lists) {
        const uint32_t first = room_runtime.texture_owner_stream_count;
        const uint32_t count = monitor_u32(room_view.data + room_view.texture_offset);
        if (first != sys->txr_n || first > count || count > 256u) {
            monitor_failure = "Monitor room effect prior texture owners invalid";
            return 0;
        }
        const uint32_t capacity = count - first;
        room_effect_lists = calloc(capacity ? capacity : 1u, sizeof(*room_effect_lists));
        if (!room_effect_lists) { monitor_failure = "Monitor room effect texture allocation required"; return 0; }
        room_effect_count = capacity;
        room_effect_first = first;
    }
    const int result = recvx_room_publish_effect_texture_map(&room_runtime, room_effect_first,
        &sys->effect_textures, monitor_room_effect_texture_step, NULL, error, sizeof(error));
    if (result) {
        if (!error[0] && monitor_failure) snprintf(error, sizeof(error), "%s", monitor_failure);
        fprintf(stderr,"Monitor boundary=room.effect-texture.registration caller=bhSetRoom generation=%llu accepted_prefix=%u reason=%s partial_writes=retained replay=refused\n",
            (unsigned long long)room_resource_generation, room_runtime.effect_texture_accepted, error);
        if (!monitor_failure) monitor_failure = "Monitor room effect texture registration required";
        return 0;
    }
    room_effect_count = room_runtime.effect_texture_total; /* Unused trailing streams are not registrations. */
    return 1;
}

int recvx_monitor_effect_room_texture(uint32_t stream, uint32_t slot,
    unsigned char *rgba, size_t rgba_size, uint32_t *width, uint32_t *height)
{
    if (sys->effect_textures.first_slot || !room_effect_lists || !room_runtime.effect_texture_owner_map_valid ||
        room_model_list_generation != room_resource_generation ||
        stream < room_effect_first || stream - room_effect_first >= room_runtime.effect_texture_accepted ||
        !width || !height) return 0;
    const MonitorRoomModelList *list = &room_effect_lists[stream-room_effect_first];
    if (!list->textures || slot >= list->count) return 0;
    const RecvxModelTexture *texture = &list->textures[slot];
    if (rgba) {
        if (rgba_size < texture->rgba_size) return 0;
        memcpy(rgba,texture->rgba,texture->rgba_size);
    }
    *width = texture->info.width; *height = texture->info.height;
    return 1;
}

unsigned recvx_monitor_last_message_size(void)
{
    return message_size;
}

unsigned recvx_monitor_last_system_size(void)
{
    return system_size;
}

static unsigned monitor_u32(const unsigned char *p)
{
    return (unsigned)p[0] | ((unsigned)p[1] << 8) | ((unsigned)p[2] << 16) |
           ((unsigned)p[3] << 24);
}

static int monitor_range(unsigned total, unsigned off, unsigned bytes)
{
    return off <= total && bytes <= total - off;
}

static void monitor_title_return_reset(void)
{
    if (title_return_owner.handle) {
        ADXF_Stop(title_return_owner.handle);
        ADXF_Close(title_return_owner.handle);
    }
    /* PDM bytes belong to the title arena; Stop/Close precede its reuse. */
    memset(&title_return_owner, 0, sizeof(title_return_owner));
    title_return_data_loaded = 0;
    if (sys) {
        sys->pdm_dp = NULL;
        sys->pdm_pd = NULL;
        sys->pdm_end = NULL;
        sys->pdm_alpha = 0;
    }
}

static int monitor_title_return_reject(const char *reason)
{
    if (!title_return_owner.failure) {
        title_return_owner.failure = reason;
        fprintf(stderr, "Monitor boundary=title-return.read caller=bhSysCallMonitor "
            "mode=0x%08x entry=%u logical=%zu capacity=%zu generation=%llu "
            "reason=%s partial_writes=retained replay=refused retirement=cold-session\n",
            sys ? sys->mn_md : 0u, title_return_owner.entry,
            title_return_owner.read_size, title_return_owner.capacity,
            (unsigned long long)title_return_owner.generation, reason);
    }
    monitor_failure = title_return_owner.failure;
    return 0;
}

static int monitor_title_return_identity(unsigned *entry)
{
    if (!sys || !source || sys->pdm_no < 0 || sys->pdm_no > 2)
        return monitor_title_return_reject("Monitor title-return PDM identity malformed");
    *entry = (unsigned)sys->pdm_no + ((sys->ss_flg & 1u) ? 7u : 4u);
    if (title_return_owner.attempted &&
        (title_return_owner.entry != *entry || title_return_owner.disc != source ||
         title_return_owner.generation != room_resource_generation ||
         title_return_owner.selector != (sys->ss_flg & 1u) ||
         title_return_owner.pdm_no != sys->pdm_no))
        return monitor_title_return_reject("Monitor title-return PDM identity changed");
    return 1;
}

static size_t monitor_title_return_size(unsigned entry)
{
    unsigned selected;
    RecvxRange archive_range, range;
    RecvxAfs archive;
    if (title_return_owner.failure) { monitor_failure = title_return_owner.failure; return 0; }
    if (!monitor_title_return_identity(&selected)) return 0;
    if (entry != selected || title_return_owner.attempted)
        return (size_t)monitor_title_return_reject("Monitor title-return read prefix retained");
    /* Shared file services advance existing work before a new request enters. */
    if (startup_read_handle || player_read_handle || queued_weapon_handle || GetReadFileStatus() != 0)
        return 0;
    if (!recvx_disc_find(source, "SYSTEM.AFS", &archive_range) ||
        !recvx_afs_open(source, archive_range, &archive) ||
        !recvx_afs_entry(source, &archive, entry, &range) ||
        range.size < MONITOR_TITLE_RETURN_COPY_BYTES || range.size > 16u * 1024u * 1024u)
        return (size_t)monitor_title_return_reject("Monitor title-return SYSTEM.AFS PDM extent required");
    return (size_t)range.size;
}

static int monitor_title_return_submit(unsigned entry, size_t logical)
{
    unsigned selected;
    RecvxRange archive_range, range;
    RecvxAfs archive;
    if (title_return_owner.failure) { monitor_failure = title_return_owner.failure; return 0; }
    if (!monitor_title_return_identity(&selected)) return 0;
    if (entry != selected || title_return_owner.attempted || !logical ||
        logical > 16u * 1024u * 1024u || startup_read_handle || player_read_handle ||
        queued_weapon_handle || GetReadFileStatus() != 0 ||
        !recvx_disc_find(source, "SYSTEM.AFS", &archive_range) ||
        !recvx_afs_open(source, archive_range, &archive) ||
        !recvx_afs_entry(source, &archive, entry, &range) || range.size != logical)
        return monitor_title_return_reject("Monitor title-return read request identity/extent required");
    title_return_owner.entry = entry;
    title_return_owner.pdm_no = sys->pdm_no;
    title_return_owner.selector = sys->ss_flg & 1u;
    title_return_owner.disc = source;
    title_return_owner.generation = room_resource_generation;
    title_return_owner.read_size = logical;
    title_return_owner.capacity = (logical + 2047u) & ~(size_t)2047u;
    title_return_owner.attempted = 1;
    /* Keep the actual arena prefix and handle even when submission refuses. */
    title_return_owner.handle = ADXF_OpenRange(range);
    if (!title_return_owner.handle)
        return monitor_title_return_reject("Monitor title-return ADXF open required");
    const int sectors = ADXF_GetFsizeSct(title_return_owner.handle);
    if (sectors <= 0 || (size_t)sectors * 2048u != title_return_owner.capacity)
        return monitor_title_return_reject("Monitor title-return ADXF sector span malformed");
    title_return_owner.pdm_dp = bhGetFreeMemory((int)title_return_owner.capacity, 32);
    if (!title_return_owner.pdm_dp || ADXF_ReadNw32(title_return_owner.handle,
            sectors, title_return_owner.pdm_dp) != sectors)
        return monitor_title_return_reject("Monitor title-return ADXF submit required");
    return 1;
}

static int monitor_title_return_status(void)
{
    unsigned entry;
    if (title_return_owner.failure) { monitor_failure = title_return_owner.failure; return -1; }
    if (!monitor_title_return_identity(&entry)) return -1;
    if (!title_return_owner.attempted || !title_return_owner.handle ||
        !title_return_owner.pdm_dp || sys->pdm_dp != title_return_owner.pdm_dp) {
        monitor_title_return_reject("Monitor title-return completion owner required");
        return -1;
    }
    const int status = ADXF_GetStat(title_return_owner.handle);
    if (status == ADXF_STAT_READING) return 1;
    if (status != ADXF_STAT_READEND) {
        monitor_title_return_reject("Monitor title-return ADXF completion required");
        return -1;
    }
    return GetReadFileStatus();
}

/* PS2 SYS.version (0x7c) through save_end (0x8b0) is the SAVEFILE
 * 0x834-byte prefix. Project explicitly into the single live native SYS owner.
 * Callers own admission policy: native slots validate before this copy, while
 * source PDM copies raw fields after READEND. No device or room work occurs here. */
static void monitor_copy_save_span(const unsigned char *payload)
{
    const uint32_t encoded_mode = recvx_save_mode(monitor_u32(payload + 0x10));
    memcpy(&sys->version, payload + 0x000, 0x4);
    memcpy(&sys->save_ct, payload + 0x004, 0x4);
    memcpy(&sys->ply_id, payload + 0x008, 0x1);
    memcpy(&sys->stg_no, payload + 0x009, 0x1);
    memcpy(&sys->rom_no, payload + 0x00a, 0x1);
    memcpy(&sys->rcase, payload + 0x00b, 0x1);
    memcpy(&sys->pos_no, payload + 0x00c, 0x1);
    memcpy(&sys->cut_no, payload + 0x00d, 0x1);
    memcpy(&sys->flr_no, payload + 0x00e, 0x1);
    memcpy(&sys->reserve0, payload + 0x00f, 0x1);
    sys->hard_story = encoded_mode == RECVX_SAVE_HARD;
    sys->gm_mode = sys->hard_story ? 0 : (int)encoded_mode;
    memcpy(&sys->event_flags, payload + 0x014, 0x80);
    memcpy(&sys->item_flags, payload + 0x094, 0x40);
    memcpy(&sys->ic_flg, payload + 0x0d4, 0x40);
    memcpy(&sys->edit_flags, payload + 0x114, 0x80);
    memcpy(&sys->key_flags, payload + 0x194, 0x40);
    memcpy(&sys->map_flags, payload + 0x1d4, 0x20);
    memcpy(&sys->itm, payload + 0x1f4, 0x600);
    memcpy(&sys->ply_stflg, payload + 0x7f4, 0x10);
    memcpy(&sys->ply_pos, payload + 0x804, 0xc);
    memcpy(&sys->ply_ang, payload + 0x810, 0x4);
    memcpy(&sys->ply_wno, payload + 0x814, 0x4);
    memcpy(&sys->ply_hp, payload + 0x818, 0x8);
    memcpy(&sys->evt_posno, payload + 0x820, 0x4);
    memcpy(&sys->save_time, payload + 0x824, 0x4);
    memcpy(&sys->standby_time, payload + 0x828, 0x4);
    memcpy(&sys->spray_ct, payload + 0x82c, 0x2);
    memcpy(&sys->retry_ct, payload + 0x82e, 0x2);
    memcpy(&sys->clear_ct, payload + 0x830, 0x2);
    memcpy(&sys->reserve1, payload + 0x832, 0x2);
}

static int monitor_apply_save_span(const unsigned char *payload, size_t size)
{
    if (!sys || !payload || size < MONITOR_TITLE_RETURN_COPY_BYTES ||
        !recvx_save_timer_valid(monitor_u32(payload + 0x10), monitor_u32(payload + 0x1c)))
        return 0;
    monitor_copy_save_span(payload);
    return 1;
}

/* One pointer-free SAVEFILE projection shared by typewriter and room checkpoints.
 * The caller supplies staged inventory/count; encoding never mutates live state.
 * x64 host structs are never copied as a PS2 binary overlay. */
static int monitor_capture_save_span(unsigned char payload[RECVX_PS2_SAVE_PAYLOAD_SIZE],
    const uint32_t *items, int32_t save_count, int retry_status_mask)
{
    const unsigned player = sys ? (unsigned)(uint8_t)sys->ply_id : 4u;
    float position[3];
    int32_t angle;
    uint32_t checksum;
    if (!sys || !payload || !items || player >= 4u) return 0;
    memset(payload, 0, RECVX_PS2_SAVE_PAYLOAD_SIZE);
    memcpy(payload + 0x00, &(uint32_t){10u}, 4);
    memcpy(payload + 0x04, &save_count, 4);
    payload[0x08] = (unsigned char)sys->ply_id;
    payload[0x09] = sys->stg_no;
    payload[0x0a] = sys->rom_no;
    payload[0x0b] = sys->rcase;
    payload[0x0c] = sys->pos_no;
    payload[0x0d] = (unsigned char)room_runtime.camera.cut_index;
    payload[0x0e] = (unsigned char)player_actor.floor;
    if (retry_status_mask) payload[0x0f] = sys->reserve0;
    uint32_t encoded_mode = sys->hard_story ? RECVX_SAVE_HARD : (uint32_t)sys->gm_mode;
    if (sys->gm_mode != 3 && sys->evt_tmd) {
        const unsigned timer = (unsigned)sys->evt_tmd;
        const unsigned spoken = timer == 3u ? (unsigned)sys->evt_fcdct : 0u;
        if (timer > 3u) return 0;
        const unsigned bit = timer == 1u ? 69u : timer == 2u ? 67u : 70u;
        /* A script can clear its marker before the next VSync retires the timer. */
        if (sys->event_flags[2] & (0x80000000u >> (bit % 32u))) {
            if ((unsigned)sys->evt_tim > 18000u || (sys->evt_tim & 1) || spoken > 11u) return 0;
            encoded_mode |= RECVX_TIMER_TAG | (timer << 22) | (spoken << 18) |
                (((unsigned)sys->evt_tim / 2u) << 4);
            if (!recvx_save_timer_valid(encoded_mode, sys->event_flags[2])) return 0;
        }
    }
    memcpy(payload + 0x10, &encoded_mode, 4);
    memcpy(payload + 0x14, sys->event_flags, 0x80);
    memcpy(payload + 0x94, sys->item_flags, 0x40);
    memcpy(payload + 0xd4, sys->ic_flg, sizeof(sys->ic_flg));
    memcpy(payload + 0x114, sys->edit_flags, 0x80);
    memcpy(payload + 0x194, sys->key_flags, 0x40);
    memcpy(payload + 0x1d4, sys->map_flags, 0x20);
    memcpy(payload + 0x1f4, items, sizeof(sys->itm));
    memcpy(payload + 0x7f4, sys->ply_stflg, sizeof(sys->ply_stflg));
    const uint32_t saved_status = retry_status_mask ? player_stflg & 0x78280000u : player_stflg;
    memcpy(payload + 0x7f4 + player * 4u, &saved_status, 4);
    memcpy(position, room_runtime.player_state.position, sizeof(position));
    memcpy(payload + 0x804, position, sizeof(position));
    angle = room_runtime.player_state.angles[1];
    memcpy(payload + 0x810, &angle, 4);
    memcpy(payload + 0x814, sys->ply_wno, sizeof(sys->ply_wno));
    payload[0x814 + player] = (unsigned char)player_weapon;
    memcpy(payload + 0x818, sys->ply_hp, sizeof(sys->ply_hp));
    /* Source TypewriterInit narrows int32 BH_PWORK hp to signed16 SYS ply_hp.
     * Spell out the two's-complement conversion, independent of host layout. */
    const uint32_t hp_bits = (uint32_t)player_hp & 0xffffu;
    const int16_t saved_hp = (int16_t)(hp_bits < 0x8000u ?
        (int32_t)hp_bits : (int32_t)hp_bits - 0x10000);
    memcpy(payload + 0x818 + player * 2u, &saved_hp, sizeof(saved_hp));
    memcpy(payload + 0x820, sys->evt_posno, sizeof(sys->evt_posno));
    memcpy(payload + 0x824, &sys->save_time, 4);
    memcpy(payload + 0x828, &sys->standby_time, 4);
    memcpy(payload + 0x82c, &sys->spray_ct, 2);
    memcpy(payload + 0x82e, &sys->retry_ct, 2);
    memcpy(payload + 0x830, &sys->clear_ct, 2);
    if (retry_status_mask) memcpy(payload + 0x832, &sys->reserve1, 2);
    checksum = recvx_ps2_payload_checksum(payload, RECVX_PS2_SAVE_PAYLOAD_SIZE);
    memcpy(payload + 0x834, &checksum, 4);
    return 1;
}

static int monitor_title_return_copy(size_t size)
{
    if (monitor_title_return_status() != 0 || size != MONITOR_TITLE_RETURN_COPY_BYTES ||
        title_return_owner.read_size < size || title_return_data_loaded || title_return_owner.active)
        return monitor_title_return_reject("Monitor title-return copy owner/extent required");
    const unsigned char *data = title_return_owner.pdm_dp;
    const size_t bytes = title_return_owner.read_size;
    if (bytes - size < 8u || ((bytes - size) & 3u) ||
        monitor_u32(data) != 7u || monitor_u32(data + 0x10) != 0u ||
        data[9] > 9u || data[10] > 99u || data[12] > 31u ||
        monitor_u32(data + bytes - 4u) != UINT32_MAX ||
        data[8] >= 4u || data[0x814u + data[8]] >= 30u ||
        (data[9] >= 6u) != (title_return_owner.selector != 0u))
        return monitor_title_return_reject("Monitor PDM header/stream extent or sentinel malformed");
    for (size_t offset = size; offset < bytes - 4u; offset += 4u)
        if (monitor_u32(data + offset) & ~0x3ffffu)
            return monitor_title_return_reject("Monitor PDM invalid 18-bit input or premature sentinel");
    float position[3];
    memcpy(position, data + 0x804, sizeof(position));
    if (!isfinite(position[0]) || !isfinite(position[1]) || !isfinite(position[2]))
        return monitor_title_return_reject("Monitor PDM non-finite player placement");
    if (!monitor_apply_save_span(data, size))
        return monitor_title_return_reject("Monitor title-return save span required");
    return 1;
}

static void monitor_title_return_complete(void)
{
    title_return_owner.pdm_pd = sys->pdm_pd;
    sys->pdm_end = sys->pdm_dp + title_return_owner.read_size;
    sys->pad_ax = sys->pad_ay = sys->pad_dx = sys->pad_dy = 0;
    sys->pad_al = sys->pad_ar = 0;
    sys->pad_on = sys->pad_oncpy = sys->pad_ps = sys->pad_rs = sys->pad_old = 0;
    fprintf(stderr, "Title PDM entry=%u room=%d/%d player=%d frames=%zu source=SYSTEM.AFS\n",
        title_return_owner.entry, sys->stg_no, sys->rom_no, sys->ply_id,
        (title_return_owner.read_size - MONITOR_TITLE_RETURN_COPY_BYTES) / 4u - 1u);
    title_return_owner.active = 1;
    title_return_data_loaded = 1;
    ADXF_Close(title_return_owner.handle);
    title_return_owner.handle = NULL;
    recvx_opening_clear_title_return();
}

/* Source Monitor mode1/mode3 share one persistent SYSTEM.AFS weapon read owner.
 * The original switch still owns submit/status/install order; the title/Vsync
 * file service alone advances ADXF. Successful installation releases raw
 * transport; rejected prefixes remain resident until cold-session retirement. */
static int monitor_weapon_identity(unsigned *entry)
{
    if (!sys || (unsigned char)sys->ply_id >= 4u ||
        (unsigned char)player_weapon >= 30u) {
        monitor_failure = "Monitor weapon identity malformed";
        return 0;
    }
    *entry = 20u + monitor_player_profile() * 30u + (unsigned char)player_weapon;
    return 1;
}

static int monitor_weapon_cold_retire(void)
{
    /* Clear the count only after acceptance so unified model release below
     * cannot submit the same weapon lane a second time. */
    if (weapon_gpu_count && (!model_textures_publish ||
        model_textures_publish(model_textures_context, 1, NULL, 0))) {
        monitor_failure = "Monitor weapon cold GPU retirement required";
        return 0;
    }
    weapon_gpu_count = 0;
    return 1;
}

static void monitor_weapon_read_cancel(void)
{
    if (queued_weapon_handle) {
        ADXF_Stop(queued_weapon_handle);
        ADXF_Close(queued_weapon_handle);
        queued_weapon_handle = NULL;
    }
    free(queued_weapon_data);
    queued_weapon_data = NULL;
    queued_weapon_capacity = 0;
    queued_weapon_size = queued_weapon_entry = 0;
    queued_weapon_disc = NULL;
    queued_weapon_generation = 0;
    queued_weapon_player = queued_weapon_number = queued_weapon_selector = 0;
    queued_weapon_failure = 0;
    queued_weapon_reason = NULL;
    recvx_weapon_resource_destroy(queued_weapon_host);
    queued_weapon_host = NULL;
    queued_weapon_installed = NULL;
}

static size_t monitor_weapon_read_size(void)
{
    unsigned entry;
    RecvxRange archive_range, range;
    RecvxAfs archive;
    if (!monitor_weapon_identity(&entry)) return 0;
    if (queued_weapon_data || queued_weapon_host || queued_weapon_handle || queued_weapon_failure ||
        !source || !recvx_disc_find(source, "SYSTEM.AFS", &archive_range) ||
        !recvx_afs_open(source, archive_range, &archive) ||
        !recvx_afs_entry(source, &archive, entry, &range) || !range.size ||
        range.size > 16u * 1024u * 1024u) {
        monitor_failure = "Monitor SYSTEM.AFS weapon size/transport required";
        return 0;
    }
    return (size_t)range.size;
}

static int monitor_weapon_read_submit(void)
{
    unsigned entry;
    RecvxRange archive_range, range;
    RecvxAfs archive;
    if (!monitor_weapon_identity(&entry) || !source ||
        !recvx_disc_find(source, "SYSTEM.AFS", &archive_range) ||
        !recvx_afs_open(source, archive_range, &archive) ||
        !recvx_afs_entry(source, &archive, entry, &range) || !range.size ||
        range.size > 16u * 1024u * 1024u || queued_weapon_handle || queued_weapon_data || queued_weapon_host || queued_weapon_failure) {
        queued_weapon_failure = 1;
        monitor_failure = "Monitor SYSTEM.AFS weapon read required";
        return 0;
    }
    const size_t capacity = ((size_t)range.size + 2047u) & ~(size_t)2047u;
    unsigned char *data = (unsigned char *)malloc(capacity);
    if (!data) { queued_weapon_failure = 1; monitor_failure = "Monitor weapon read allocation required"; return 0; }
    ADXF handle = ADXF_OpenRange(range);
    const int sectors = handle ? ADXF_GetFsizeSct(handle) : 0;
    if (!handle || sectors <= 0 || (size_t)sectors * 2048u != capacity ||
        recvx_adxf_read_asset(handle, sectors, data, capacity, monitor_checkpoint_bulk_read()) != sectors) {
        if (handle) { ADXF_Stop(handle); ADXF_Close(handle); }
        free(data); queued_weapon_failure = 1;
        monitor_failure = "Monitor SYSTEM.AFS weapon read request required";
        return 0;
    }
    queued_weapon_data = data;
    queued_weapon_capacity = capacity;
    queued_weapon_size = (unsigned)range.size;
    queued_weapon_entry = entry;
    queued_weapon_handle = handle;
    queued_weapon_disc = source;
    queued_weapon_generation = room_resource_generation;
    queued_weapon_player = monitor_player_profile();
    queued_weapon_number = (unsigned char)player_weapon;
    queued_weapon_selector = sys->ss_flg & 1u;
    queued_weapon_installed = NULL;
    fprintf(stderr, "Monitor boundary=monitor.weapon-read-submit caller=bhSysCallMonitor "
        "generation=%llu entry=%u player=%u weapon=%u logical=%u capacity=%zu owner=ADXF\n",
        (unsigned long long)queued_weapon_generation, entry, queued_weapon_player,
        queued_weapon_number, queued_weapon_size, queued_weapon_capacity);
    return 1;
}

static int monitor_weapon_read_status(void)
{
    if (queued_weapon_failure) {
        monitor_failure = queued_weapon_reason ? queued_weapon_reason : "Monitor retained weapon read prefix";
        return 1;
    }
    if (!queued_weapon_handle) return GetReadFileStatus();
    if (!source || queued_weapon_disc != source || queued_weapon_generation != room_resource_generation ||
        !sys || queued_weapon_player != monitor_player_profile() ||
        queued_weapon_number != (unsigned char)player_weapon || queued_weapon_selector != (sys->ss_flg & 1u)) {
        queued_weapon_failure = 1;
        monitor_failure = "Monitor weapon read identity changed";
        queued_weapon_reason = monitor_failure;
        return 1;
    }
    const int status = ADXF_GetStat(queued_weapon_handle);
    if (status == ADXF_STAT_READING) return 1;
    if (status != ADXF_STAT_READEND) {
        queued_weapon_failure = 1;
        monitor_failure = "Monitor SYSTEM.AFS weapon read failed";
        queued_weapon_reason = monitor_failure;
        return 1;
    }
    return GetReadFileStatus();
}

/* Post-control only. Draw capture, reflections and extra presents never
 * advance contact sound. The original player/room remain authoritative. */
static void monitor_steve_contact(unsigned previous_step,float previous_x,float previous_z)
{
    RecvxActorGraphRoomOwner *owner=room_runtime.actor_graph_owner;
    if(!owner)return;
    RecvxActorSourceState *actors=&owner->source;
    RecvxSteveFinishView view;
    if(!recvx_room_steve_finish(&room_runtime,&view))return;
    if(view.kind!=2u || !view.grounded || view.split_age)return;
    RecvxSteveFinish *finish=&actors->steve_finish;
    if(!finish->landing_sound) {
        finish->landing_sound=1u;
        recvx_contact_sound_play(source,RECVX_CONTACT_BODY);
    }
    /* Forward and reverse cross the same pull centres. Limit chatter
     * from reversing across a boundary, even after a long idle. */
    const unsigned step=view.crawl_steps;
    const float dx=room_runtime.player_state.position[0]-previous_x;
    const float dz=room_runtime.player_state.position[2]-previous_z;
    if(view.age>view.grounded && view.age-view.grounded<=RECVX_STEVE_CRAWL_TICKS &&
       previous_step!=step && (step&15u)==6u && dx*dx+dz*dz>0.0001f &&
       (!finish->last_stroke_sound || view.age-finish->last_stroke_sound>=12u)) {
        finish->last_stroke_sound=view.age;
        recvx_contact_sound_play(source,(step&16u)?RECVX_CONTACT_LEFT:RECVX_CONTACT_RIGHT);
    }
}

/* A hunter can keep updating the flight while player control is gated. */
static void monitor_hunter_contact(void)
{
    RecvxActorGraphRoomOwner *owner=room_runtime.actor_graph_owner;
    if(!owner)return;
    RecvxActorSourceState *actors=&owner->source;
    RecvxHunterDecapitationView flight;
    if(!actors->hunter_decapitation.generation || actors->hunter_decapitation.landing_sound ||
       !recvx_room_actor_graph_hunter_decapitation(&room_runtime,&flight))return;
    if(flight.hold) {
        memcpy(actors->hunter_decapitation.last_claw,flight.hold_matrix,sizeof(flight.hold_matrix));
        actors->hunter_decapitation.claw_valid=1u;
    } else if(flight.landed) {
        actors->hunter_decapitation.landing_sound=1u;
        recvx_contact_sound_play(source,RECVX_CONTACT_HEAD);
    }
}

int recvx_monitor_create_unarmed(unsigned profile, RecvxWeaponResource **output,
    char *error, size_t error_size)
{
    if (!output || *output || profile >= 4u) return RECVX_ROOM_BAD_ARGUMENT;
    RecvxRange range, entry;
    RecvxAfs archive;
    if (!source || !recvx_disc_find(source, "SYSTEM.AFS", &range) ||
        !recvx_afs_open(source, range, &archive) ||
        !recvx_afs_entry(source, &archive, 20u + profile * 30u, &entry) ||
        !entry.size || entry.size > 16u * 1024u * 1024u) return RECVX_ROOM_REQUIRED;
    unsigned char *data = malloc((size_t)entry.size);
    if (!data) return RECVX_ROOM_REQUIRED;
    const int result = recvx_disc_read(source, entry, 0, data, (size_t)entry.size) ?
        recvx_weapon_resource_create(data, (size_t)entry.size, output, error, error_size) :
        RECVX_ROOM_REQUIRED;
    free(data);
    return result;
}

/* Borrow the original Claire unarmed pose once per finish. Only the
 * presentation vertices survive, indexed like the installed hand mesh. */
static void monitor_steve_relaxed_hands(void)
{
    RecvxSteveFinishView view;
    if(!recvx_room_steve_finish(&room_runtime,&view))return;
    RecvxSteveFinish *finish=&room_runtime.actor_graph_owner->source.steve_finish;
    if(finish->hands_checked)return;
    finish->hands_checked=1u;
    if(monitor_player_profile()!=0u || !player_weapons.initialized ||
       !player_weapons.resource || !player_weapons.installed_weapon ||
       player_weapons.installed_weapon>20u)return;

    RecvxWeaponResource *unarmed=NULL;
    char reason[192]={0};
    if(recvx_monitor_create_unarmed(0u,&unarmed,reason,sizeof(reason)))goto done;
    for(unsigned side=0;side<2u;++side) {
        const RecvxRoomGeometry *base=unarmed->hands[side].geometry;
        const RecvxRoomGeometry *live=player_weapons.resource->hands[side].geometry;
        if(!base || !live || base->vertex_count!=43u || live->vertex_count!=43u)goto done;
        for(unsigned i=0;i<43u;++i) {
            unsigned j=0;
            while(j<43u && base->vertices[j].source_index!=live->vertices[i].source_index)++j;
            if(j==43u)goto done;
            finish->relaxed[side][i]=base->vertices[j];
        }
    }
    finish->hands_ready=1u;
done:
    if(!finish->hands_ready)
        fprintf(stderr,"Steve optional open hands unavailable, keeping installed pose: %s\n",
            *reason?reason:"SYSTEM.AFS entry 20 or hand layout");
    if(unarmed)recvx_weapon_resource_destroy(unarmed);
}

static int monitor_fill_steve_weapon(RecvxWeaponResource *weapon, unsigned profile, unsigned number,
    char *error, size_t error_size)
{
    if (profile != 2u) return RECVX_ROOM_OK;
    if (number == 20u) {
        if (weapon->hands[0].model.data || weapon->hands[0].texture_bytes) return RECVX_ROOM_OK;
    } else if ((number != 6u && number != 13u) || weapon->motion.loaded_count) {
        return RECVX_ROOM_OK;
    }
    const unsigned donor_entry = 20u + 30u + number;
    RecvxRange range, entry;
    RecvxAfs archive;
    if (!recvx_disc_find(source, "SYSTEM.AFS", &range) ||
        !recvx_afs_open(source, range, &archive) ||
        !recvx_afs_entry(source, &archive, donor_entry, &entry) ||
        !entry.size || entry.size > 16u * 1024u * 1024u)
        return RECVX_ROOM_REQUIRED;
    const size_t size = (size_t)entry.size;
    unsigned char *data = malloc(size);
    if (!data) return RECVX_ROOM_REQUIRED;
    int result = RECVX_ROOM_REQUIRED;
    if (recvx_disc_read(source, entry, 0, data, size))
        result = recvx_weapon_resource_fill_steve(weapon, data, size, number, error, error_size);
    if (result) free(data);
    else
        fprintf(stderr, "Monitor Steve weapon assets supplemented: weapon=%u original=%u donor=%u slots=%u scope=%u right_nodes=%u\n",
            number, 20u + profile * 30u + number, donor_entry, weapon->motion.loaded_count,
            weapon->scope_atlas.rgba ? 1u : 0u, (unsigned)weapon->hands[0].model.object_count);
    return result;
}

static int monitor_weapon_read_install(void)
{
    unsigned entry;
    if (!monitor_weapon_identity(&entry)) return 0;
    if (!queued_weapon_failure && entry == queued_weapon_entry && !queued_weapon_data && !queued_weapon_host &&
        queued_weapon_installed && player_weapons.initialized &&
        queued_weapon_installed == player_weapons.resource &&
        player_weapons.installed_weapon == (unsigned char)player_weapon) return 1;
    if (queued_weapon_failure || !queued_weapon_handle ||
        entry != queued_weapon_entry || queued_weapon_disc != source ||
        queued_weapon_generation != room_resource_generation ||
        ADXF_GetStat(queued_weapon_handle) != ADXF_STAT_READEND || !queued_weapon_data) {
        monitor_failure = "Monitor weapon completion transport unowned";
        return 0;
    }
    if (!queued_weapon_host) {
        char error[192] = {0};
        int imported = recvx_weapon_resource_create(queued_weapon_data,
            queued_weapon_size, &queued_weapon_host, error, sizeof(error));
        if (!imported) imported = monitor_fill_steve_weapon(queued_weapon_host, queued_weapon_player, queued_weapon_number,
            error, sizeof(error));
        if (imported) {
            queued_weapon_failure = 1;
            monitor_failure = "Monitor weapon CPU conversion malformed/required";
            fprintf(stderr, "Monitor weapon conversion rejected: result=%d reason=%s\n", imported, error);
            return 0;
        }
    }
    if (!monitor_install_weapon(&queued_weapon_host, (unsigned char)player_weapon)) {
        monitor_failure = "Monitor bhSetWeapon resource/GPU installation required";
        return 0;
    }
    queued_weapon_installed = player_weapons.resource;
    ADXF_Stop(queued_weapon_handle); ADXF_Close(queued_weapon_handle); queued_weapon_handle = NULL;
    free(queued_weapon_data); queued_weapon_data = NULL; queued_weapon_capacity = 0; queued_weapon_size = 0;
    return 1;
}

static int monitor_sound_bank_status(void)
{
    /* MIDI and SE retain one failed source prefix until the SE cold session
     * retires. Read that owner directly: Monitor attach, room/bank changes and
     * game-sound reopen must neither clear it nor create another lifetime. */
    const int control = recvx_system_sound_control_status();
    if (control) return control;
    if (sound_bank_owner.phase == RECVX_MONITOR_SOUND_FAILED)
        return sound_bank_owner.result ? sound_bank_owner.result : -1;
    return 0;
}

static int monitor_weapon_sound_request(void)
{
    /* The common owner already reserves this arms request. Observe only the
     * older lower transport here, rather than rejecting our own reservation. */
    if (recvx_game_sound_bank_pending() != 0 || arms_sound_bank.request) {
        monitor_failure = "Monitor arms request overlaps retained bank transfer";
        return 0;
    }
    if (recvx_arms_sound_bank_request(&arms_sound_bank,
            (unsigned char)player_weapon, (sys->ss_flg & 1u) ? 2u : 1u)) {
        monitor_failure = "Monitor arms sound request required";
        return 0;
    }
    arms_sound_bank.install = recvx_system_sound_install_shot;
    arms_sound_bank.finish_fx = recvx_game_sound_room_fx;
    arms_sound_bank.environment = recvx_game_sound_spq_environment;
    sound_bank_owner.phase = RECVX_MONITOR_SOUND_ADVANCING;
    return 1;
}

int recvx_monitor_sound_bank_pending(void)
{
    const int refused = monitor_sound_bank_status();
    if (refused) return refused;
    if (!sound_bank_owner.active || sound_bank_owner.phase == RECVX_MONITOR_SOUND_COMPLETE)
        return 0;
    const int sound = sound_bank_owner.kind == RECVX_MONITOR_SOUND_ARMS ?
        (arms_sound_bank.request ? 1 : 0) : recvx_game_sound_bank_pending();
    if (sound < 0) {
        sound_bank_owner.phase = RECVX_MONITOR_SOUND_FAILED;
        sound_bank_owner.result = sound;
        return sound;
    }
    /* No lower request yet is not completion: the same caller can still owe
     * read admission, a destructive room-case prefix or a door handoff. */
    if (!sound_bank_owner.admitted) return 1;
    /* COMMON/IDX/pack preflight precedes the game request3 handoff. Keep the
     * same SYS reservation until Monitor publishes the prepared resource;
     * observing no game request yet must not admit room/voice/arms here. */
    if (sound || (sound_bank_owner.kind == RECVX_MONITOR_SOUND_DOOR &&
                  door_resource_pending.active)) {
        sound_bank_owner.phase = RECVX_MONITOR_SOUND_ADVANCING;
        return 1;
    }
    sound_bank_owner.phase = RECVX_MONITOR_SOUND_COMPLETE;
    return 0;
}

int recvx_monitor_sound_request_pending(unsigned request)
{
    /* PS2 request flags: room1, arms2, voice4. Task21's request gates may
     * resume their own unaccepted reservation; completion gates may not. */
    const unsigned kind = request == 1u ? RECVX_MONITOR_SOUND_ROOM :
        request == 2u ? RECVX_MONITOR_SOUND_ARMS :
        request == 4u ? RECVX_MONITOR_SOUND_VOICE : RECVX_MONITOR_SOUND_NONE;
    if (!kind) return -2;
    const int pending = recvx_monitor_sound_bank_pending();
    if (pending > 0 && sound_bank_owner.active && !sound_bank_owner.admitted &&
        sound_bank_owner.kind == kind && sound_bank_owner.disc == source &&
        sound_bank_owner.generation == room_resource_generation)
        return 0;
    return pending;
}

static int monitor_sound_bank_begin(unsigned kind, unsigned stage, unsigned room,
                                    unsigned player, unsigned weapon, unsigned key,
                                    unsigned source_flags)
{
    const int refused = monitor_sound_bank_status();
    if (refused) return refused;
    if (sound_bank_owner.active && sound_bank_owner.phase != RECVX_MONITOR_SOUND_COMPLETE) {
        if (sound_bank_owner.kind != kind || sound_bank_owner.disc != source ||
            sound_bank_owner.generation != room_resource_generation ||
            sound_bank_owner.stage != stage || sound_bank_owner.room != room ||
            sound_bank_owner.player != player || sound_bank_owner.weapon != weapon ||
            sound_bank_owner.source_flags != source_flags ||
            (key && sound_bank_owner.key && sound_bank_owner.key != key))
            return RECVX_GAME_SOUND_WAITING;
        return 0;
    }
    sound_bank_owner.active = 1u;
    sound_bank_owner.kind = kind;
    sound_bank_owner.phase = RECVX_MONITOR_SOUND_REQUESTED;
    sound_bank_owner.admitted = 0u;
    sound_bank_owner.stage = stage;
    sound_bank_owner.room = room;
    sound_bank_owner.player = player;
    sound_bank_owner.weapon = weapon;
    sound_bank_owner.key = key;
    sound_bank_owner.source_flags = source_flags;
    sound_bank_owner.generation = room_resource_generation;
    sound_bank_owner.disc = source;
    sound_bank_owner.result = 0;
    return 0;
}

static int monitor_sound_request_result(int result, const char *boundary)
{
    if (result < 0) {
        sound_bank_owner.phase = RECVX_MONITOR_SOUND_FAILED;
        sound_bank_owner.result = result;
        monitor_failure = boundary;
        fprintf(stderr, "Monitor boundary=sound.bank-request mode=%u flags=0x%08x "
            "generation=%llu result=%d replay=refused\n", sys->sdm_mode, sys->sdm_flg,
            (unsigned long long)room_resource_generation, result);
    } else if (!result) {
        sound_bank_owner.admitted = 1u;
        sound_bank_owner.phase = RECVX_MONITOR_SOUND_ADVANCING;
    }
    return result;
}

static int monitor_sound_prepare_room(RecvxGameSoundContext *context,
                                      unsigned stage, unsigned room)
{
    /* FinishRoom already accepted this arrival's destructive case request.
     * Task21 resumes its transfer; it must not consume the reset case again. */
    const int arrival = room_sound_resume.bank_accepted && !room_sound_resume.complete &&
        room_sound_resume.bank_generation == room_resource_generation &&
        stage == (unsigned)(uint8_t)sys->stg_no && room == (unsigned)(uint8_t)sys->rom_no;
    if (arrival) context->room_sound_key = room_sound_resume.bank_key;
    const int owner = monitor_sound_bank_begin(RECVX_MONITOR_SOUND_ROOM,
        stage, room, 0, 0, 0, sys->ss_flg);
    if (owner) return owner;
    if (sound_bank_owner.phase == RECVX_MONITOR_SOUND_COMPLETE) return 0;
    const int result = arrival ? recvx_game_sound_prepare_room(context) :
        recvx_game_sound_prepare_entry(context, stage, room);
    if (result < 0)
        fprintf(stderr, "Sound bank prepare failed: caller=%s stage=%u room=%u arrival=%d key=%u result=%d context=%p game_context=%p\n",
            arrival ? "prepare_room" : "prepare_entry", stage, room, arrival,
            context->room_sound_key, result, (void *)context, (void *)&game_sound_context);
    if (!result) sound_bank_owner.key = context->room_sound_key;
    return monitor_sound_request_result(result, "SoundMonitor room bank request required/malformed");
}

int recvx_monitor_sound_request_room(void)
{
    /* The port defers the SYS room switch until destination publication,
     * while the original already reads it. Target the pending door room
     * so this routine joins the transition request instead of colliding
     * with its retained room-case prefix. */
    const unsigned stage = door_room_load_pending ? door_room_load_stage :
        (unsigned)(uint8_t)sys->stg_no;
    const unsigned room = door_room_load_pending ? door_room_load_room :
        (unsigned)(uint8_t)sys->rom_no;
    return monitor_sound_prepare_room(&game_sound_context, stage, room);
}

int recvx_monitor_sound_request_voice(void)
{
    game_sound_context.player_id = monitor_player_profile();
    game_sound_context.source_ss_flg = sys->ss_flg;
    const int owner = monitor_sound_bank_begin(RECVX_MONITOR_SOUND_VOICE, 0, 0,
        game_sound_context.player_id, 0, 0xfff0u | game_sound_context.player_id,
        game_sound_context.source_ss_flg);
    if (owner) return owner;
    if (sound_bank_owner.phase == RECVX_MONITOR_SOUND_COMPLETE) return 0;
    return monitor_sound_request_result(recvx_game_sound_prepare_player_voice(&game_sound_context),
        "SoundMonitor player voice bank required/malformed");
}

int recvx_monitor_sound_request_arms(void)
{
    const int owner = monitor_sound_bank_begin(RECVX_MONITOR_SOUND_ARMS, 0, 0, 0,
        (unsigned)(uint8_t)player_weapon, 0x4000u | (unsigned)(uint8_t)player_weapon,
        sys->ss_flg);
    if (owner) return owner;
    if (sound_bank_owner.phase == RECVX_MONITOR_SOUND_COMPLETE) return 0;
    const int result = monitor_weapon_sound_request() ? 0 : -1;
    return monitor_sound_request_result(result, "SoundMonitor arms bank request required/malformed");
}

static int monitor_sound_prepare_door(RecvxDoorSoundBank **sound,
                                      unsigned stage, unsigned room, unsigned number)
{
    const int owner = monitor_sound_bank_begin(RECVX_MONITOR_SOUND_DOOR,
        stage, room, 0, 0, 0x8000u | number, sys->ss_flg);
    if (owner) return owner;
    return monitor_sound_request_result(recvx_game_sound_prepare_door(sound,
        source, sys->ss_flg, number),
        "SoundMonitor door bank request required/malformed");
}

static int monitor_sound_request_door(void)
{
    const unsigned stage = door_room_load_pending ? door_room_load_stage :
        (unsigned)(uint8_t)sys->stg_no;
    const unsigned room = door_room_load_pending ? door_room_load_room :
        (unsigned)(uint8_t)sys->rom_no;
    const unsigned number = door_resource ? door_resource->sound_bank : 0u;
    return monitor_sound_prepare_door(&door_sound_stage, stage, room, number);
}

static int monitor_room_request_publish(void)
{
    /* Preserve an independently accepted pending request rather than replacing
     * it with startup mode4. Source ss_flg clearing remains an accepted prefix. */
    if (monitor_pending_word() != 0u) {
        monitor_failure = "Monitor mode1 room handoff pending owner occupied";
        return 0;
    }
    return monitor_queue_publish(4u, "bhSysCallMonitor.case10/bhInitRoomChange");
}

/* Native room adapters retain startup/player/enemy/weapon allocations beyond
 * source mempb. Keep that checkpoint and the old generation until every
 * borrower/GPU owner has retired in monitor_load_room; never rewind live work. */
static int monitor_door_arena_matches(void)
{
    if (!door_arena_request.valid || !door_room_load_pending ||
        door_arena_request.departure_generation != room_resource_generation ||
        door_arena_request.stage != door_room_load_stage ||
        door_arena_request.room != door_room_load_room ||
        door_arena_request.room_case != (unsigned)(uint8_t)sys->rcase ||
        door_arena_request.checkpoint != room_memory_base) {
        monitor_failure = "Monitor kind2 delayed arena operand changed; replay refused";
        return 0;
    }
    return 1;
}

static int monitor_door_arena_defer(void)
{
    const int pending = recvx_monitor_sound_bank_pending();
    if (pending < 0) {
        monitor_failure = "Monitor kind2 retained sound transfer";
        return 0;
    }
    /* Task21/Vsync finish their existing owner before source clears sdm_flg. */
    if (pending || (sys->sdm_flg & 1u)) return 0;
    unsigned char *prepared = NULL;
    if (door_arena_request.valid || !monitor_room_publication_matches() ||
        !door_room_load_pending || !room_memory_base || sys->sdm_mode != 0u ||
        recvx_title_state_prepare_rewind(room_memory_base, &prepared)) {
        monitor_failure = "Monitor kind2 checked delayed arena admission required";
        return 0;
    }
    door_arena_request.valid = 1u;
    door_arena_request.stage = door_room_load_stage;
    door_arena_request.room = door_room_load_room;
    door_arena_request.room_case = (unsigned)(uint8_t)sys->rcase;
    door_arena_request.departure_generation = room_resource_generation;
    door_arena_request.checkpoint = prepared;
    return 1;
}

static int monitor_door_room_publish(void)
{
    if (!monitor_door_arena_matches()) return 0;
    if (door_arena_request.valid != 1u) {
        monitor_failure = "Monitor kind2 mode4 handoff already published; replay refused";
        return 0;
    }
    if (!monitor_queue_publish(4u, "bhSysCallMonitor.kind2.case2")) return 0;
    door_arena_request.valid = 2u;
    return 1;
}

static int monitor_door_no_rdt_required(void)
{
    /* No evidenced native target/placement/door retirement consumer exists
     * without RDT replacement. Preserve source flags and mode3 prefix, stop
     * before task21 could request sound using the retained departure SYS IDs. */
    sound_bank_owner.active = 1u;
    sound_bank_owner.phase = RECVX_MONITOR_SOUND_FAILED;
    sound_bank_owner.result = -1;
    monitor_failure = "Monitor kind2 no-RDT target/retirement consumer required; prefix retained";
    return 0;
}

static int monitor_mode3_sound_wait(void)
{
    if (!arms_sound_bank.request && arms_sound_bank.completed) return 0;
    if (arms_sound_bank.request == 2u) return 1;
    monitor_failure = "Monitor arms sound completion unowned";
    return 1;
}

const RecvxInventoryResource *recvx_monitor_inventory_resource(void) { return inventory_resource; }
int recvx_monitor_inventory_center(unsigned center, float *x, float *y)
{
    if (!x || !y || x == y || center >= 12 || !recvx_monitor_inventory_ui_active() ||
        !isfinite(cen_pos[center][0]) || !isfinite(cen_pos[center][1])) return 0;
    *x = cen_pos[center][0];
    *y = cen_pos[center][1];
    return 1;
}
int recvx_monitor_inventory_shutter(unsigned *horizontal, unsigned *vertical)
{
    if (!horizontal || !vertical || !recvx_monitor_inventory_ui_active() ||
        inventory_work.open1 < 0 || inventory_work.open1 > 23 ||
        inventory_work.open2 < 0 || inventory_work.open2 > 46)
        return 0;
    *horizontal = (unsigned)inventory_work.open1;
    *vertical = (unsigned)inventory_work.open2;
    return 1;
}
int recvx_monitor_inventory_fixed_item(uint32_t *item, unsigned *center)
{
    if (!item || !center || !sys || !inventory_work.pip ||
        !recvx_monitor_inventory_ui_active())
        return 0;
    uint32_t equipment;
    if (recvx_ps2_us_inventory_panel_items(inventory_work.pip, 16, item, &equipment))
        return 0;
    *center = (inventory_work.subscreenmode & 0x4u) ? 9u : 4u;
    if (*center == 9u && !(sys->cb_flg & 0x180000u))
        *item = 0;
    return 1;
}
int recvx_monitor_inventory_room_hidden(void)
{ return sys && inventory_active && (sys->ts_flg & 0x80u); }
int recvx_monitor_inventory_ui_active(void)
{ return recvx_monitor_inventory_room_hidden() && inventory_work.status_initialized &&
         !(inventory_work.statusflg & 0x80000u); }
int recvx_monitor_inventory_controls(void)
{
    if(recvx_monitor_inventory_ui_active() && !file_selection_active && !file_view_active) {
        if(inventory_work.mode==8u && (inventory_work.statusflg&0x10u))return RECVX_INVENTORY_INSPECT;
        if(inventory_work.subscreenmode&4u)return RECVX_INVENTORY_BOX;
    }
    return RECVX_INVENTORY_TABS;
}
static int monitor_event_scheduled(void)
{
    return sys && (sys->tk_flg & 0x100u) && !(sys->ts_flg & 0x100u);
}

int recvx_monitor_event_confirm_wait(void)
{
    return monitor_event_scheduled() &&
        (sys->sp_flg & 0x30u) == 0x30u &&
        recvx_event_waits_for_confirm(recvx_monitor_event_runtime());
}

static int monitor_message_active(void)
{
    if(!monitor_event_scheduled() || !message_runtime.valid || !(sys->state_flags&0x200u))
        return 0;
    if(!(sys->ts_flg&0x200u))return 1;
    if(movie_task.requested || !message_runtime.presentation_ticks)return 0;
    if((sys->state_flags&0x8000u) || (sys->state_flags&0x5000u)==0x1000u)return 1;
    return message_draws.count!=0;
}

int recvx_monitor_message_input(void)
{
    if(!sys)return 0;
    if(message_pad.valid || (sys->state_flags&0x2080u)==0x2080u)return 1;
    /* bhControlMessage sets 0x800 for timed text. It can run alongside
     * gameplay or a skippable scene without borrowing the player's Pad. */
    return monitor_message_active() &&
        (!(sys->state_flags&0x800u) || (sys->state_flags&0x9000u));
}
/* ItemUse and ItemCombination borrow the system message controller. Only
 * expose a page after Event has replaced the previous frame's draw list. */
static int monitor_item_prompt_active(void)
{
    return (inventory_work.subscreenmode & 0xbfu)==2u && inventory_work.mode==4u &&
        (inventory_work.testmode==3u || monitor_inventory_combining()) &&
        (sys->state_flags & 0x200u) && message_runtime.valid && message_runtime.system_table &&
        message_runtime.presentation_ticks && message_draws.count;
}

int recvx_monitor_inventory_draw_snapshot(RecvxInventoryDrawSnapshot *output)
{
    if (!output || !sys || !recvx_monitor_inventory_ui_active() || !inventory_work.pip ||
        inventory_work.listcsr_0 == 0 || inventory_work.listcsr_0 >= 16u ||
        inventory_work.listcsr_2 == 0 ||
        inventory_work.listcsr_2 > ((sys->gm_flg & 0x8000000u) ? 11u : 9u))
        return 0;
    RecvxInventoryDrawSnapshot staged = {0};
    RecvxInventoryDrawSnapshot *snapshot = &staged;
    snapshot->status_flags = inventory_work.statusflg;
    for (unsigned i = 0; i < 4u; ++i) {
        const RecvxFilePart *part = &parts_08b[i];
        if (part->anim < 0 || part->anim >= 3 || part->cen_no>=12u) return 0;
        if(!monitor_inventory_part_snapshot(part,parts_08,4u,cen_pos[part->cen_no][0],
                cen_pos[part->cen_no][1],&snapshot->shutters[i]))return 0;
    }
    /* Consume the accepted tick submission, without rescheduling source draws. */
    snapshot->window_back = inventory_work.window_back;
    /* parts10[15] dispatches through testset19 to the original parts19 atlas. */
    const RecvxFilePart *label_part=&parts_10b[15];
    if (label_part->anim<5 || label_part->anim>19) return 0;
    if(label_part->cen_no>=12u || !monitor_inventory_part_snapshot(label_part,parts_19,32u,
            cen_pos[label_part->cen_no][0],cen_pos[label_part->cen_no][1],&snapshot->label))return 0;
    if(!monitor_inventory_status_border_snapshot(snapshot))return 0;
    if(!monitor_inventory_fixed_frames_snapshot(snapshot))return 0;
    if(!monitor_inventory_panel_backings_snapshot(snapshot))return 0;
    if(!monitor_inventory_list_frame_snapshot(snapshot))return 0;
    if(!monitor_inventory_item_icons_snapshot(snapshot))return 0;
    if(!monitor_inventory_quantity_arms_snapshot(snapshot))return 0;
    if(!monitor_inventory_background_navigation_snapshot(snapshot))return 0;
    snapshot->decoration = inventory_work.decoration_frame;
    snapshot->decoration_visible = inventory_work.decoration_frame.count != 0u;
    snapshot->player = sys->ply_id;
    if (recvx_ps2_us_inventory_health(player_hp, player_stflg, &snapshot->health))
        return 0;
    monitor_inventory_pulse_snapshot(&snapshot->pulse,&snapshot->healing_pulse);
    snapshot->healing_draw = inventory_work.healing_draw;
    snapshot->pulse_frame = inventory_work.pulse_frame;
    /* SpriteOnOff owns atr visibility; capture never reevaluates its gates. */
    {
        for (unsigned i=0;i<11u;++i) {
            const RecvxFilePart *part=&parts_10b[i];
            if(!(part->atr&0x20u))continue;
            const RecvxInventoryMenuAtlas *atlas=i<10u?parts_14:parts_19;
            const unsigned extent=i<10u?24u:32u;
            if(part->parts_num!=(i<10u?14u:19u) || part->cen_no>=12u ||
               part->anim<0 || (unsigned)part->anim>=extent) return 0;
            const int texture_id=atlas[(unsigned)part->anim].texid;
            if(texture_id<0)return 0;
            const unsigned texture=(unsigned)texture_id;
            if(!inventory_resource || texture>=inventory_resource->count ||
               inventory_gpu_count!=inventory_resource->count) {
                monitor_failure="StatusMain status PARTS published texture required";return 0;
            }
            snapshot->status_texture_slots[i]=texture;
            if(!monitor_inventory_part_snapshot(part,atlas,extent,cen_pos[part->cen_no][0],
                cen_pos[part->cen_no][1],&snapshot->status_parts[i]))return 0;
        }
    }
    const unsigned word = inventory_work.pip[inventory_work.listcsr_0];
    const unsigned item_id = (word >> 16) & 0xffu;
    const unsigned slot = inventory_work.listcsr_2;
    snapshot->item_id = item_id;
    snapshot->packed_item = word;
    uint32_t standard;
    if (recvx_ps2_us_inventory_panel_items(inventory_work.pip, 16, &standard,
                                          &snapshot->equipped_item))
        return 0;
    snapshot->item_slot_count = (sys->gm_flg & 0x8000000u) ? 10u : 8u;
    for (unsigned i = 0; i < 10u; ++i)
        snapshot->packed_items[i] = i < snapshot->item_slot_count ?
            inventory_work.pip[2u + i] : 0u;
    snapshot->item_quantity = word & 0xffffu;
    snapshot->list_cursor = slot;
    snapshot->command_cursor = inventory_work.maincsr;
    snapshot->main_command_active = inventory_work.mode == 2;
    snapshot->item_prompt_active = (unsigned)monitor_item_prompt_active();
    for(unsigned i=0;i<4u;++i) {
        const RecvxFilePart *source_parts[2]={&parts_00b[i],&parts_00b[11u+i]};
        RecvxInventoryShutterDraw *draws[2]={&snapshot->main_backings[i],&snapshot->main_labels[i]};
        for(unsigned k=0;k<2u;++k) {
            const RecvxFilePart *part=source_parts[k];
            if(part->anim<0 || part->anim>3) return 0;
            const RecvxInventoryMenuAtlas *atlas=NULL;
            switch(part->parts_num) {
            case 0: atlas=&parts_00[(unsigned)part->anim];break;
            case 10: atlas=&parts_10[(unsigned)part->anim];break;
            case 11: atlas=&parts_11[(unsigned)part->anim];break;
            case 12: atlas=&parts_12[(unsigned)part->anim];break;
            case 13: atlas=&parts_13[(unsigned)part->anim];break;
            default: return 0;
            }
            RecvxInventoryShutterDraw *draw=draws[k];
            /* Atlas pointer above proves the selector; pass its base because
             * SpriteSet2D applies the original animation index itself. */
            const RecvxInventoryMenuAtlas *base=atlas-(unsigned)part->anim;
            if(part->cen_no>=12u)return 0;
            if((part->atr&0x20u) && !monitor_inventory_part_snapshot(part,base,4u,
                    cen_pos[part->cen_no][0],cen_pos[part->cen_no][1],draw))return 0;
        }
    }
    snapshot->combination_active = monitor_inventory_combining() != 0;
    snapshot->command_max = 0;
    snapshot->command_offset_x = cen_pos[11][0];
    snapshot->command_offset_y = cen_pos[11][1];
    /* Command lifetime and option style are derived from original PARTS,
     * including the outgoing panel after FILE changes the selected item id. */
    if (!monitor_inventory_combining() && (parts_06b[0].atr & 0x20u)) {
        snapshot->command_max = parts_06b[9].setnum;
        if (snapshot->command_max < 2u || snapshot->command_max > 4u) return 0;
        if(!monitor_inventory_command_frame_snapshot(snapshot))return 0;
        for (unsigned i=0;i<5u;++i) {
            const RecvxFilePart *part=&parts_06b[13u+i];
            if (!(part->atr & 0x20u)) continue;
            if (part->anim<7 || part->anim>12) return 0;
            RecvxInventoryShutterDraw *draw=&snapshot->command_options[snapshot->command_option_count++];
            if(part->cen_no>=12u || !monitor_inventory_part_snapshot(part,parts_10,20u,
                    cen_pos[part->cen_no][0],cen_pos[part->cen_no][1],draw))return 0;
        }
    }
    if (!file_view_active && !file_selection_active && !(inventory_work.subscreenmode & 8u)) {
        const RecvxFilePart *cursor = &parts_09b[0];
        snapshot->cursor_x = cursor->pos[0]; snapshot->cursor_y = cursor->pos[1];
        snapshot->cursor_width = (cursor->anim==0 || cursor->anim==2) ? (float)parts_15[(unsigned)cursor->anim].sx : 0.0f;
        snapshot->cursor_visible = (cursor->atr & 0x20u) != 0;
        snapshot->cursor_color[0] = cursor->col.r;
        snapshot->cursor_color[1] = cursor->col.g;
        snapshot->cursor_color[2] = cursor->col.b;
        snapshot->cursor_color[3] = cursor->col.a;
    }
    if (monitor_inventory_combining() && inventory_work.subcsr!=0u &&
        (parts_09b[1].atr&0x20u)) {
        snapshot->combination_cursor_count = 2;
        for (unsigned i = 0; i < 2u; ++i) {
            const RecvxFilePart *cursor = &parts_09b[i];
            snapshot->combination_cursor_x[i] = cursor->pos[0];
            snapshot->combination_cursor_y[i] = cursor->pos[1];
            snapshot->combination_cursor_width[i] = (cursor->anim==0 || cursor->anim==2) ? (float)parts_15[(unsigned)cursor->anim].sx : 0.0f;
            snapshot->combination_cursor_color[i][0] = cursor->col.r;
            snapshot->combination_cursor_color[i][1] = cursor->col.g;
            snapshot->combination_cursor_color[i][2] = cursor->col.b;
            snapshot->combination_cursor_color[i][3] = cursor->col.a;
        }
    }
    if(!monitor_inventory_cursors_snapshot(snapshot))return 0;
    if(!monitor_inventory_inspection_hints_snapshot(snapshot))return 0;
    *output = staged;
    if((inventory_work.subscreenmode&4u) && !monitor_box_snapshot(output))return 0;
    return 1;
}

int recvx_monitor_axe(int equipped)
{
    const unsigned *bag=inventory_work.pip;
    if(!sys || !bag || (unsigned char)sys->ply_id>=4u || bag!=sys->itm+16u*(unsigned char)sys->ply_id)return 0;
    if(!equipped && (sys->cb_flg&0x10u))return axe_pickup && player_interaction_item_id==8u;
    const unsigned slot=equipped?bag[0]:inventory_work.listcsr_0;
    return slot && slot<12u && RECVX_AXE_WORD(bag[slot]) &&
        (equipped || inventory_work.itemid==8u);
}

int recvx_monitor_inventory_name_draws(RecvxMessageDrawList *output)
{
    if(!output)return 0;
    if(file_selection_active) {*output=file_title_draws;return 1;}
    *output=(RecvxMessageDrawList){0};
    if(!recvx_monitor_inventory_ui_active() || !inventory_name_ready)return 1;
    if(inventory_name_generation!=room_resource_generation) {
        monitor_failure="inventory name generation malformed";return 0;
    }
    *output=inventory_name_draws;return 1;
}

static int monitor_backup_inventory_room(void)
{
    if (!sys || !model_textures_publish || inventory_room_backup || !sys->memp ||
        !room_main_textures || room_main_texture_generation != room_resource_generation ||
        !room_main_texture_count || room_main_texture_count > RECVX_ROOM_GPU_TEXTURE_CAPACITY ||
        room_main_gpu_count != room_main_texture_count) return -2;
    RecvxModelTexture *staged = calloc(room_main_texture_count, sizeof(*staged));
    if (!staged) return -1;
    for (unsigned i = 0; i < room_main_texture_count; ++i) {
        staged[i].info = room_main_textures[i].info;
        staged[i].address_mode = room_main_textures[i].address_mode;
        staged[i].rgba_size = room_main_textures[i].rgba_size;
        staged[i].rgba = malloc(staged[i].rgba_size);
        if (!staged[i].rgba) goto failed;
        memcpy(staged[i].rgba, room_main_textures[i].rgba, staged[i].rgba_size);
    }
    /* Independent modal backing copy; no second decoder or gameplay owner. */
    inventory_room_backup = staged; inventory_room_count = room_main_texture_count;
    inventory_saved_memory = sys->memp; inventory_active = 1;
    fprintf(stderr, "Monitor inventory room backup: textures=%u owner=host-rgba arena_unchanged=true\n",inventory_room_count);
    return 0;
failed:
    recvx_model_textures_destroy(staged, room_main_texture_count);
    return -2;
}

int recvx_monitor_release_inventory_gpu(void)
{
    inventory_name_ready=0;inventory_name_draws.count=0;
    if (!inventory_resource || !inventory_resource->count || inventory_resource->count > 5 ||
        !model_textures_publish) return -2;
    if (!inventory_gpu_count) return 0;
    if (inventory_gpu_count != inventory_resource->count) return -2;
    const int result = model_textures_publish(model_textures_context, 2, NULL, 0);
    if (result) return result;
    inventory_gpu_count = 0;
    return 0;
}

static int monitor_publish_inventory_resource(const RecvxInventoryResource *resource)
{
    if (!resource || !resource->count || resource->count > 5 || !model_textures_publish)
        return -2;
    if(resource->quantity_count!=4u)return -2;
    const RecvxModelTexture *textures[9];
    for (unsigned index = 0; index < resource->count; ++index)
        textures[index] = &resource->textures[index];
    for(unsigned index=0;index<4;++index)textures[resource->count+index]=&resource->quantity_textures[index];
    return model_textures_publish(model_textures_context, 2, textures, resource->count+4u);
}

int recvx_monitor_prepare_inventory(void)
{
    /* Independent aggregate API cannot consume or bypass mode5 transport. */
    if(inventory_read.data || inventory_read.handle || inventory_registrations ||
       inventory_registry_collect_pending || inventory_resource_source_owned) return -2;
    if (inventory_resource) {
        if (inventory_gpu_count == inventory_resource->count) return 0;
        if (inventory_gpu_count) return -2;
        const int uploaded = monitor_publish_inventory_resource(inventory_resource);
        if (uploaded) return uploaded;
        inventory_gpu_count = inventory_resource->count;
        fprintf(stderr, "Monitor inventory resources republished: textures=%u "
            "owner=retained-rgba GPU=atomic\n", inventory_gpu_count);
        return 0;
    }
    if (!source || !sys || !model_textures_publish) return -1;
    char archive_name[20];
    snprintf(archive_name, sizeof(archive_name), "ITEM%u.AFS", (sys->ss_flg & 1u) ? 2 : 1);
    RecvxRange archive_range, entry;
    RecvxAfs archive;
    if (!recvx_disc_find(source, archive_name, &archive_range) ||
        !recvx_afs_open(source, archive_range, &archive) ||
        !recvx_afs_entry(source, &archive, 145, &entry) || !entry.size ||
        entry.size > 16u * 1024u * 1024u) return -2;
    unsigned char *bytes = malloc((size_t)entry.size);
    if (!bytes) return -1;
    if (!recvx_disc_read(source, entry, 0, bytes, (size_t)entry.size)) { free(bytes); return -2; }
    RecvxInventoryResource *staged = NULL;
    const int parsed = recvx_inventory_resource_create(bytes, (size_t)entry.size, &staged);
    free(bytes);
    if (parsed) return parsed == RECVX_ROOM_REQUIRED ? -1 : -2;
    const int uploaded = monitor_publish_inventory_resource(staged);
    if (uploaded) { recvx_inventory_resource_destroy(staged); return uploaded; }
    inventory_resource = staged;
    inventory_gpu_count = staged->count;
    fprintf(stderr, "Monitor inventory resources prepared: archive=%s entry=145 bytes=%zu "
        "textures=%u palettes=%u GPU=atomic UI=pending palette-backup=pending\n",
        archive_name, staged->size, staged->count, staged->manifest.palette_count);
    return 0;
}

int recvx_monitor_manual_page_snapshot(RecvxManualPageSnapshot *snapshot)
{
    if (!snapshot) return 0;
    memset(snapshot, 0, sizeof(*snapshot));
    if (!file_view_active || !file_resource) return 0;
    return monitor_file_page_snapshot(snapshot);
}

int recvx_monitor_pickup_display_snapshot(RecvxPickupDisplaySnapshot *snapshot)
{
    if(!snapshot)return 0;
    memset(snapshot,0,sizeof(*snapshot));
    if(!pickup_display_resource || pickup_display_gpu_count!=pickup_display_resource->texture_count)
        return 0;
    snapshot->resource=pickup_display_resource;
    snapshot->item_id=pickup_display_id;
    /* FileSelect item139 is the original FileView child-draw path. Its
     * D-pad state belongs to filecsr/ang00 page motion, not ItemModelCheck's
     * whole-object inspection rotation. */
    const int file_book_selection = pickup_display_id==139u && file_selection_active;
    snapshot->inspecting=!file_book_selection &&
        (inventory_work.mode==8u || (inspection_transition && (inventory_work.statusflg&0x10u)));
    snapshot->inspection_hints=!file_selection_active && inventory_work.mode==8u &&
        !(inventory_work.statusflg&(0x80u|0x20000000u));
    snapshot->inspection_direction=(uint8_t)(((sys->pad_on&1u)?1u:(sys->pad_on&2u)?2u:0u) |
        ((sys->pad_on&4u)?4u:(sys->pad_on&8u)?8u:0u));
    snapshot->camera_z=pickup_display_resource->camera.cmat1[14];
    snapshot->texture_count=pickup_display_gpu_count;
    snapshot->active=(file_book_selection || (inventory_work.subscreenmode&0xbfu)==8u || snapshot->inspecting) &&
        (inventory_work.statusflg&0x10u)!=0;
    snapshot->input_ready=snapshot->active && !(inventory_work.statusflg&0x40u) &&
        inventory_work.mode!=0x20u;
    return 1;
}

static int monitor_prepare_manual(const RecvxInventoryFilePage *page,const unsigned char *bytes,size_t size)
{
    if (!source || !sys || !page || !message_data || !bytes || !size) return RECVX_ROOM_REQUIRED;
    RecvxSystemMessageTables tables;
    RecvxMessageDrawList text;
    if (recvx_message_system_tables(message_data, message_size, &tables)) {
        monitor_failure = "Playing Manual message table malformed";
        return RECVX_ROOM_BAD_CHUNK;
    }
    const int text_result = recvx_message_static_draw(tables.messages, tables.messages_size,
        page->message, 68, 64, 0, 2048, &text);
    if (text_result) {
        monitor_failure = text_result == RECVX_MESSAGE_BUDGET ?
            "Playing Manual text budget exhausted" :
            text_result == RECVX_MESSAGE_REQUIRED ? "Playing Manual text control unsupported" :
            "Playing Manual text malformed";
        return text_result == RECVX_MESSAGE_MALFORMED ?
            RECVX_ROOM_BAD_CHUNK : RECVX_ROOM_REQUIRED;
    }
    if(file_resource_generation==UINT64_MAX || file_gpu_count)return RECVX_ROOM_REQUIRED;
    RecvxInventoryResource *staged = NULL;
    const int result = recvx_inventory_resource_create(bytes,size,&staged);
    if (result) return result;
    RecvxInventoryResource *previous = file_resource;
    file_resource = staged;
    ++file_resource_generation;
    file_page_draws = text;
    file_draw_text_x = 68.0f;
    recvx_inventory_resource_destroy(previous);
    fprintf(stderr, "Monitor manual CPU prepared: archive=%s entry=%u bytes=%zu "
        "textures=%u glyphs=%u owner=independent GPU=unpublished\n",
        (sys->ss_flg&1u)?"ITEM2.AFS":"ITEM1.AFS", (unsigned)page->wallpaper, staged->size, staged->count, text.count);
    return RECVX_ROOM_OK;
}

static unsigned finish_motion_allocated;

static int monitor_finish_motion_admit(uint32_t *offsets, RecvxRoomActorState **actors)
{
    if (!room_runtime.resource || room_runtime.resource != &room_view ||
        !room_view.data || room_view.size > UINT32_MAX ||
        room_runtime.enemy_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        room_runtime.enemy_pool_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        room_runtime.motion.room_bank || !room_runtime.motion.streams_pending ||
        room_runtime.motion.msp_offset || room_runtime.motion.lsp_offset) {
        monitor_failure = "FinishRoom motion room owner required";
        return 0;
    }
    for (uint32_t i = 0; i < room_runtime.enemy_count; ++i) {
        const unsigned slot = room_runtime.enemy_pool_slot[i];
        if (slot >= room_runtime.enemy_pool_count) {
            monitor_failure = "FinishRoom motion actor slot malformed";
            return 0;
        }
        RecvxRoomActorState *actor = &room_runtime.actor_state[slot];
        if (actor->id >= 128u || actor->id != room_runtime.enemies[i].id ||
            actor->pool_slot != slot || actor->motion_bank || actor->previous_motion_bank ||
            room_runtime.motion.enemy_banks[i]) {
            monitor_failure = "FinishRoom motion fresh actor owner required";
            return 0;
        }
        actors[i] = actor;
        offsets[i] = room_runtime.motion.enemy_offsets[i];
    }
    offsets[room_runtime.enemy_count] = room_runtime.motion.room_offset;
    offsets[room_runtime.enemy_count + 1u] = room_runtime.motion.source_msp_offset;
    offsets[room_runtime.enemy_count + 2u] = room_runtime.motion.source_lsp_offset;
    finish_motion_allocated = 0;
    return 1;
}

static RecvxRoomMotionBank *monitor_finish_motion_allocate(void)
{
    _Static_assert(sizeof(RecvxRoomMotionBank) <= INT_MAX, "Native bank fits source allocator");
    RecvxRoomMotionBank *bank = (RecvxRoomMotionBank *)bhGetFreeMemory(
        (int)sizeof(RecvxRoomMotionBank), 32);
    if (!bank) monitor_failure = "FinishRoom motion arena allocation required";
    else ++finish_motion_allocated;
    return bank;
}

static RecvxRoomMotionBank *monitor_finish_motion_allocate_source(void *context)
{
    (void)context;
    return monitor_finish_motion_allocate();
}

static int monitor_finish_motion_set(RecvxRoomActorState *actor, unsigned id, uint32_t offset)
{
    uint32_t end = (uint32_t)room_view.size;
    char error[160] = {0};
    const RecvxRoomMotionView *motion = &room_runtime.motion;
    const uint32_t auxiliary[] = {motion->room_offset, motion->source_msp_offset,
                                  motion->source_lsp_offset, room_view.texture_offset};
    for (unsigned i = 0; i < sizeof(auxiliary) / sizeof(auxiliary[0]); ++i)
        if (auxiliary[i] > offset && auxiliary[i] < end) end = auxiliary[i];
    for (uint32_t i = 0; i < room_runtime.enemy_count; ++i)
        if (motion->enemy_offsets[i] > offset && motion->enemy_offsets[i] < end)
            end = motion->enemy_offsets[i];
    const int result = recvx_room_motion_bank_publish(&room_view, offset, end, &room_runtime,
        actor, id, monitor_finish_motion_allocate_source, NULL, error, sizeof(error));
    if (result) {
        const RecvxRoomMotionBank *bank = actor ? actor->motion_bank : room_runtime.motion.room_bank;
        fprintf(stderr, "Monitor boundary=room.finish-motion caller=bhFinishRoom offset=0x%08x "
            "generation=%llu slots=%u loaded=%u reason=%s published_prefix=retained replay=refused\n",
            offset, (unsigned long long)room_resource_generation,
            bank ? bank->slot_count : 0u, bank ? bank->loaded_count : 0u, error[0] ? error : "nonzero motion offset malformed");
        monitor_failure = "FinishRoom published motion realization required";
        return 0;
    }
    return 1;
}

/* Original FinishRoom publishes MSP then LSP only after all motion banks.
 * Checked disk offset -> native borrowed-view publication; no asset mutation. */
static int monitor_finish_stream_publish(uint32_t *published, uint32_t offset)
{
    if (!published ||
        (published != &room_runtime.motion.msp_offset &&
         published != &room_runtime.motion.lsp_offset) ||
        !room_runtime.motion.streams_pending ||
        !room_runtime.resource || room_runtime.resource != &room_view || !room_view.data ||
        !offset || offset == UINT32_MAX || offset > room_view.size ||
        room_view.size - offset < 4u) {
        fprintf(stderr, "Monitor boundary=room.finish-stream caller=bhFinishRoom "
            "generation=%llu offset=0x%08x pending=%u partial_writes=retained replay=refused\n",
            (unsigned long long)room_resource_generation, offset,
            (unsigned)room_runtime.motion.streams_pending);
        monitor_failure = "FinishRoom MSP/LSP resource publication required";
        return 0;
    }
    *published = offset;
    return 1;
}

#include "room_finish_motion.inc"

static int monitor_room_archive_entry(unsigned stage, unsigned room,
    unsigned *entry_index, const char **name)
{
    /* bhSysCallMonitor formats stage/room/rcase before GDFS lookup. RDX
     * variants occupy their own archive entries, so room != entry index. */
    return recvx_room_catalog_find(stage, room, (unsigned)(uint8_t)sys->rcase,
        entry_index, name);
}

/* bhFinishRoom only reads POS when pos_n != 0. A live door can instead
 * carry the session root and the source's distinct ground coordinates.
 * Re-read both after any sound wait, before retiring the departure graph. */
static int monitor_door_placement(const RecvxRoomStateView *target, unsigned position,
    float ground[3], char *error, size_t error_size)
{
    if (target->position_count) {
        RecvxRoomPlayerPlacement placement = {0};
        return recvx_room_place_player(target, position, &placement, error, error_size);
    }
    if (position) {
        if (error && error_size) snprintf(error, error_size, "nonzero position without room POS");
        return RECVX_ROOM_BAD_ARGUMENT;
    }
    if (!sys || !player_initialized || !sys->plexwp || sys->plexwp != player_workspace[8] ||
        !room_actor_graph_active || room_runtime.actor_graph_owner != room_actor_graph_active ||
        room_runtime.actor_graph_generation != room_resource_generation ||
        (unsigned char *)room_actor_graph_active->player_expansion != sys->plexwp) {
        if (error && error_size) snprintf(error, error_size, "no live player for door without POS");
        return RECVX_ROOM_REQUIRED;
    }
    int result = recvx_room_actor_graph_player_ground_position(&room_runtime, ground);
    for (unsigned axis = 0; axis < 3u; ++axis)
        if (!isfinite(room_runtime.player_state.position[axis])) result = RECVX_ROOM_BAD_MODEL;
    if (result && error && error_size) snprintf(error, error_size, "invalid retained door player (%d)", result);
    return result;
}

static int monitor_destination_preflight(unsigned stage, unsigned room, unsigned room_case,
    unsigned position, int require_pos, char *error, size_t error_size)
{
    unsigned index = 0;
    const char *name = NULL;
    unsigned char *expanded = NULL;
    size_t expanded_size = 0;
    unsigned compressed_size = 0;
    RecvxRoomResourceView view = {0};
    RecvxRoomRuntimeView *runtime = calloc(1, sizeof(*runtime));
    RecvxRoomGeometry *scratch_geometry = NULL;
    unsigned char *scratch_model = NULL;
    float ground[3];
    int accepted = 0;
    if (error && error_size) error[0] = 0;
    if (!runtime) goto done;
    if (!recvx_room_catalog_find(stage, room, room_case, &index, &name)) goto done;
    if (!recvx_room_prefetch_read(room_prefetch, index, &expanded, &expanded_size,
            &compressed_size, error, error_size)) goto done;
    if (recvx_room_parse(expanded, expanded_size, &view, error, error_size)) goto done;
    if (recvx_room_build_runtime(&view, runtime, error, error_size)) goto done;
    if (require_pos) {
        /* Use the same root geometry as monitor_load_room and room_ready.
         * FlatOff writes its MLD, so use the private preflight allocation.
         * No live arena, model demand, GPU slot or sound request is touched. */
        RecvxRoomModelSummary model = {0};
        if (!runtime->state.position_count || !view.model_size) goto done;
        scratch_model = malloc(view.model_size);
        scratch_geometry = malloc(sizeof(*scratch_geometry));
        if (!scratch_model || !scratch_geometry) {
            if (error && error_size) snprintf(error, error_size, "room geometry allocation failed");
            goto done;
        }
        memcpy(scratch_model, view.model.data, view.model_size);
        if (recvx_room_model_flat_off(scratch_model, view.model_size, &view.model, error, error_size) ||
            recvx_room_summarize_model(&view, &model, error, error_size) ||
            recvx_room_decode_geometry(&view, 0u, scratch_geometry, error, error_size)) goto done;
        if (model.invalid_links || !model.model_count ||
            !scratch_geometry->vertex_count || !scratch_geometry->index_count) {
            if (error && error_size) snprintf(error, error_size, "missing or invalid room geometry");
            goto done;
        }
    }
    if (monitor_door_placement(&runtime->state, position, ground, error, error_size)) goto done;
    accepted = 1;
done:
    free(scratch_geometry);
    free(scratch_model);
    free(runtime);
    recvx_expand_free(expanded);
    return accepted;
}

static int monitor_preflight_door_position(void)
{
    char error[160] = {0};
    const int accepted = monitor_destination_preflight(sys->door_stage, sys->door_room,
        (uint8_t)sys->rcase, sys->door_position, 0, error, sizeof(error));
    if (!accepted) {
        monitor_failure = "bhStartDoorDemo destination/POS preflight";
        fprintf(stderr, "Door departure rejected: target=%u/%u/%u reason=%s audio=untouched gates=untouched\n",
            sys->door_stage, sys->door_room, sys->door_position, error[0] ? error : "resource-unavailable");
    }
    return accepted;
}

static void monitor_door_pending_destroy(void)
{
    recvx_game_sound_discard_door(door_resource_pending.sound);
    recvx_door_resource_destroy(door_resource_pending.resource);
    memset(&door_resource_pending, 0, sizeof(door_resource_pending));
}

static int monitor_door_pending_matches(void)
{
    return door_resource_pending.active && door_resource_pending.disc == source &&
        door_resource_pending.room_generation == room_resource_generation &&
        door_resource_pending.stage == (unsigned)(uint8_t)sys->door_stage &&
        door_resource_pending.room == (unsigned)(uint8_t)sys->door_room &&
        door_resource_pending.type == (unsigned)(uint8_t)sys->door_type &&
        door_resource_pending.attributes == (unsigned)sys->door_attributes &&
        door_resource_pending.source_ss_flg == sys->ss_flg;
}

static int monitor_door_pending_publish(void)
{
    if (door_gpu_borrow.resource) {
        monitor_failure="Monitor door replacement requires accepted GPU retirement";return 0;
    }
    if (!monitor_door_pending_matches() || !door_resource_pending.resource) {
        monitor_sound_request_result(-2, "bhReadDoorData pending owner identity/resource");
        monitor_door_pending_destroy();
        return 0;
    }
    recvx_game_sound_discard_door(door_sound_stage);
    door_sound_stage = door_resource_pending.sound;
    door_resource_pending.sound = NULL;
    RecvxDoorResource *previous = door_resource;
    RecvxDoorProcedures previous_procedures = door_procedures;
    door_resource = door_resource_pending.resource;
    door_procedures = door_resource_pending.procedures;
    door_resource_pending.resource = NULL;
    door_frame_valid = door_cinematic_complete = 0;
    door_skipped = 0;
    door_skip_close_list = 0;
    door_skip_close_fade_pending = 0;
    recvx_door_resource_destroy(door_previous_resource);
    door_previous_resource = previous;
    door_previous_procedures = previous_procedures;
    fprintf(stderr, "Door MPAC accepted: type=%u entry=%u nodes=%u textures=%u bank=%u case=%u owner=monitor-pending\n",
        door_resource_pending.type, door_resource_pending.type + 71u,
        door_resource->model.object_count, door_resource->texture_count,
        door_resource->sound_bank, door_resource->parameters.selected_case);
    door_resource_pending.active = 0;
    memset(&door_resource_pending.procedures, 0, sizeof(door_resource_pending.procedures));
    return 1;
}

static int monitor_prepare_door_resource(void)
{
    RecvxRange archive_range, entry;
    RecvxAfs archive;
    unsigned char *bytes = NULL;
    char error[192] = {0};
    const unsigned type = (unsigned)(uint8_t)sys->door_type;
    if (door_gpu_borrow.resource) {
        monitor_failure="Monitor door prepare requires accepted GPU retirement";return 0;
    }
    if (door_resource_pending.active) {
        if (!monitor_door_pending_matches()) {
            monitor_sound_request_result(-2, "bhReadDoorData pending door identity drift");
            monitor_door_pending_destroy();
            return 0;
        }
        const int sound_result = monitor_sound_prepare_door(
            &door_resource_pending.sound, door_resource_pending.stage,
            door_resource_pending.room, door_resource_pending.resource->sound_bank);
        if (sound_result == RECVX_GAME_SOUND_WAITING) return 2;
        if (sound_result) {
            fprintf(stderr, "Door MPAC sound retained: type=%u result=%d source_prefix=retained replay=refused\n",
                type, sound_result);
            monitor_sound_request_result(sound_result, "RequestDoorSoundBank pending owner");
            monitor_door_pending_destroy();
            return 0;
        }
        return monitor_door_pending_publish();
    }
    if (type == 255u) {
        monitor_door_pending_destroy();
        recvx_game_sound_discard_door(door_sound_stage);
        door_sound_stage = NULL;
        door_skipped = door_skip_close_fade_pending = 0;
        door_skip_close_list = 0;
        return 1;
    }
    if (!source || type >= 255u ||
        !recvx_disc_find(source, "MRY.AFS", &archive_range) ||
        !recvx_afs_open(source, archive_range, &archive) ||
        !recvx_afs_entry(source, &archive, type + 71u, &entry) ||
        !entry.size || entry.size > 16u * 1024u * 1024u) {
        monitor_failure = "bhReadDoorData MRY.AFS entry";
        return 0;
    }
    bytes = (unsigned char *)malloc((size_t)entry.size);
    if (!bytes || !recvx_disc_read(source, entry, 0, bytes, (size_t)entry.size)) {
        free(bytes);
        monitor_failure = "bhReadDoorData MRY.AFS read";
        return 0;
    }
    RecvxDoorResource *staged = NULL;
    if (recvx_door_resource_create(bytes, (size_t)entry.size,
                                   (uint32_t)sys->door_attributes,
                                   &staged, error, sizeof(error))) {
        free(bytes);
        fprintf(stderr, "Door MPAC rejected: type=%u entry=%u reason=%s\n",
                type, type + 71u, error[0] ? error : "unsupported");
        monitor_failure = "bhReadDoorData door MPAC";
        return 0;
    }
    free(bytes);
    RecvxDoorProcedures procedures = {0};
    /* MRY was resolved above; source SoundAfsPatDef/MountSoundAfs binds it
     * to partition5. Use the selected initial PMB view, not a live phase. */
    if (recvx_door_procedures_init(type, RECVX_DOOR_MRY_PARTITION,
            staged->parameters.view_number, (uint32_t)sys->door_attributes,
            staged->model.object_count, &procedures)) {
        recvx_door_resource_destroy(staged);
        monitor_failure = "bhSetDoor source state initialization";
        return 0;
    }
    RecvxDoorFrame preflight;
    if (recvx_door_frame_prepare(staged, &procedures, &preflight, error, sizeof(error))) {
        recvx_door_resource_destroy(staged);
        fprintf(stderr, "Door MPAC procedure rejected: type=%u reason=%s owner=unchanged\n",
                type, error[0] ? error : "unsupported");
        monitor_failure = "bhControlDoor source procedure";
        return 0;
    }
    door_resource_pending.active = 1;
    door_resource_pending.stage = (unsigned)(uint8_t)sys->door_stage;
    door_resource_pending.room = (unsigned)(uint8_t)sys->door_room;
    door_resource_pending.type = type;
    door_resource_pending.attributes = sys->door_attributes;
    door_resource_pending.source_ss_flg = sys->ss_flg;
    door_resource_pending.room_generation = room_resource_generation;
    door_resource_pending.disc = source;
    door_resource_pending.resource = staged;
    door_resource_pending.procedures = procedures;
    int sound_result = recvx_game_sound_stage_door(source, sys->ss_flg,
        staged->sound_bank, &door_resource_pending.sound);
    if (!sound_result)
        sound_result = monitor_sound_prepare_door(&door_resource_pending.sound,
            door_resource_pending.stage, door_resource_pending.room, staged->sound_bank);
    if (sound_result == RECVX_GAME_SOUND_WAITING) {
        fprintf(stderr, "Door MPAC staged: type=%u bank=%u owner=monitor-pending sound=WAITING\n",
            type, staged->sound_bank);
        return 2;
    }
    if (sound_result) {
        fprintf(stderr, "Door MPAC sound rejected: type=%u result=%d owner=retained\n", type, sound_result);
        monitor_sound_request_result(sound_result, "RequestDoorSoundBank MPAC bank1 preflight");
        monitor_door_pending_destroy();
        return 0;
    }
    return monitor_door_pending_publish();
}

/* Distinct original Player ATR and Event door prefixes share scalar publication.
 * Locals are borrowed source-field mappings, never a retained controller. */
static void monitor_apply_door_request(const RecvxDoorRequest *request,
                                       uint32_t *player_status, uint32_t *state, int interaction)
{
    RecvxDoorRequestState next = {0};
    next.special=sys->sp_flg; next.player_status=*player_status;
    next.callback=sys->cb_flg; next.state=*state;
    next.game=sys->gm_flg; next.point=sys->pt_flg;
    if (interaction) (void)recvx_door_interaction_apply(&next,request);
    else (void)recvx_door_request_apply(&next,request);
    sys->sp_flg=next.special; *player_status=next.player_status;
    room_runtime.player_state.status_flags=next.player_status;
    sys->cb_flg=next.callback; *state=next.state;
    sys->gm_flg=next.game; sys->pt_flg=next.point;
    sys->door_attributes=(uint16_t)next.request.attributes;
    sys->door_stage=next.request.stage; sys->door_room=next.request.room;
    sys->door_position=next.request.position; sys->door_type=next.request.type;
    sys->door_mode=0; sys->door_demo_mode=next.demo_mode;
}

static void monitor_event_set_door(unsigned attributes,int stage,int room,unsigned position,unsigned type)
{
    const RecvxDoorRequest request={attributes,(uint8_t)stage,(uint8_t)room,(uint8_t)position,(uint8_t)type};
    monitor_apply_door_request(&request,&player_stflg,&sys->state_flags,0);
    /* RM5001 script, after both save and decline paths. The script can
     * already have changed the live case for the destination. */
    if (room_view.text_archive_entry == 86u && sys->stg_no == 5 && sys->rom_no == 0 &&
        sys->ply_id == 0 && stage == 6 && room == 0 && position == 0 && type == 255u)
        story_midpoint_prompt = 1;
    player_action_work.status=player_stflg;
    fprintf(stderr,"Event bhSetDoorCall accepted: source=%d/%d/%d target=%u/%u/%u type=%u attributes=0x%x owner=bhSetDoorDemo\n",
        (int)sys->stg_no,(int)sys->rom_no,(int)sys->pos_no,request.stage,request.room,request.position,
        request.type,request.attributes);
}

static void monitor_room_demand_cancel(void)
{
    monitor_door_decode_release();
    free(room_main_model_pending.data);
    memset(&room_main_model_pending,0,sizeof(room_main_model_pending));
    recvx_room_demand_destroy(room_demand);
    room_demand = NULL;
    room_demand_entry = 0;
    memset(&room_request_operand,0,sizeof(room_request_operand));
    memset(&door_arena_request,0,sizeof(door_arena_request));
    memset(&room_request_rejection,0,sizeof(room_request_rejection));
}
static int monitor_room_request_matches(void);
static int monitor_room_demand_expand(void)
{
    if (monitor_room_request_rejected()) return 0;
    if (monitor_room_demand_status() != 0) return 0;
    unsigned char *bytes = NULL;
    size_t size = 0;
    unsigned compressed = 0;
    char error[192] = {0};
    if (!recvx_room_demand_expand(room_demand, &bytes, &size, &compressed, error, sizeof(error))) {
        fprintf(stderr,"Monitor boundary=room.demand.expand caller=bhSysCallMonitor mode=0x%08x entry=%u room_generation=%llu reason=%s owner=retained\n",
            sys->mn_md,room_demand_entry,(unsigned long long)room_resource_generation,error);
        monitor_failure = "Monitor room demand expansion required";
        monitor_room_request_reject(monitor_failure);
        return 0;
    }
    return 1;
}
static int monitor_room_demand_status(void)
{
    char error[192] = {0};
    if (monitor_room_request_rejected() || !monitor_room_request_matches()) return -1;
    const int status = recvx_room_demand_read_status(room_demand,error,sizeof(error));
    if (status < 0) {
        fprintf(stderr,"Monitor boundary=room.demand.read caller=bhSysCallMonitor entry=%u generation=%llu reason=%s owner=retained replay=refused\n",
            room_request_operand.entry,(unsigned long long)room_resource_generation,error);
        monitor_failure = "Monitor room demand ADXF completion required";
        monitor_room_request_reject(monitor_failure);
        return -1;
    }
    if (status) return 1;
    return GetReadFileStatus();
}
static int monitor_room_request_matches(void)
{
    const unsigned stage = door_room_load_pending ? door_room_load_stage : (unsigned)(uint8_t)sys->stg_no;
    const unsigned room = door_room_load_pending ? door_room_load_room : (unsigned)(uint8_t)sys->rom_no;
    if (door_room_load_pending &&
        (!monitor_door_arena_matches() || door_arena_request.valid != 2u)) {
        if (!monitor_failure) monitor_failure = "Monitor kind2 room demand lost handoff operand";
        return 0;
    }
    if (!room_request_operand.valid || room_request_operand.disc != source || room_request_operand.stage != stage ||
        room_request_operand.room != room || room_request_operand.room_case != (unsigned)(uint8_t)sys->rcase ||
        room_request_operand.departure_generation != room_resource_generation) {
        fprintf(stderr,"Monitor boundary=room.request.identity caller=bhSysCallMonitor mode=0x%08x generation=%llu requested=%u/%u/%u current=%u/%u/%u entry=%u pending=%u departure_generation=%llu owner=retained\n",
            sys->mn_md,(unsigned long long)room_resource_generation,
            room_request_operand.stage,room_request_operand.room,room_request_operand.room_case,
            stage,room,(unsigned)(uint8_t)sys->rcase,room_request_operand.entry,(unsigned)(room_demand != NULL),
            (unsigned long long)room_request_operand.departure_generation);
        monitor_failure = "Monitor room request identity required";
        return 0;
    }
    return 1;
}

static int monitor_room_request_rejected(void)
{
    if (!room_request_rejection.reason) return 0;
    const unsigned stage = door_room_load_pending ? door_room_load_stage : (unsigned)(uint8_t)sys->stg_no;
    const unsigned room = door_room_load_pending ? door_room_load_room : (unsigned)(uint8_t)sys->rom_no;
    if (room_request_rejection.stage != stage || room_request_rejection.room != room ||
        room_request_rejection.room_case != (unsigned)(uint8_t)sys->rcase ||
        room_request_rejection.entry != (room_request_operand.valid ? room_request_operand.entry : UINT_MAX) ||
        room_request_rejection.departure_generation != room_resource_generation) return 0;
    monitor_failure = room_request_rejection.reason;
    return 1;
}

static void monitor_room_request_reject(const char *reason)
{
    if (!reason) reason = "Monitor room demand rejection requires cancellation";
    const unsigned stage = door_room_load_pending ? door_room_load_stage :
        (unsigned)(uint8_t)sys->stg_no;
    const unsigned room = door_room_load_pending ? door_room_load_room :
        (unsigned)(uint8_t)sys->rom_no;
    const unsigned room_case = (unsigned)(uint8_t)sys->rcase;
    room_request_rejection.stage = stage;
    room_request_rejection.room = room;
    room_request_rejection.room_case = room_case;
    room_request_rejection.departure_generation = room_resource_generation;
    room_request_rejection.entry = (room_request_operand.valid &&
        room_request_operand.stage == stage && room_request_operand.room == room &&
        room_request_operand.room_case == room_case &&
        room_request_operand.departure_generation == room_resource_generation) ?
        room_request_operand.entry : UINT_MAX;
    room_request_rejection.reason = reason;
    fprintf(stderr,"Monitor boundary=room.request-rejection caller=bhSysCallMonitor target=%u/%u/%u entry=%u generation=%llu replay=refused retirement=cancellation reason=%s\n",
        room_request_rejection.stage,room_request_rejection.room,room_request_rejection.room_case,
        room_request_rejection.entry,(unsigned long long)room_request_rejection.departure_generation,reason);
}

static int monitor_room_request_resolve(unsigned *bytes)
{
    if (monitor_room_request_rejected()) return 0;
    const unsigned stage = door_room_load_pending ? door_room_load_stage : (unsigned)(uint8_t)sys->stg_no;
    const unsigned room = door_room_load_pending ? door_room_load_room : (unsigned)(uint8_t)sys->rom_no;
    const unsigned room_case = (unsigned)(uint8_t)sys->rcase;
    unsigned entry = 0, compressed = 0;
    const char *name = NULL;
    char error[192] = {0};
    if (!bytes || room_demand || !monitor_room_archive_entry(stage,room,&entry,&name) ||
        !recvx_room_prefetch_entry_size(room_prefetch,entry,&compressed,error,sizeof(error))) {
        fprintf(stderr,"Monitor boundary=room.request.extent caller=bhSysCallMonitor mode=0x%08x generation=%llu target=%u/%u/%u reason=%s\n",
            sys->mn_md,(unsigned long long)room_resource_generation,stage,room,room_case,error);
        monitor_failure = "Monitor room demand archive extent required";
        monitor_room_request_reject(monitor_failure);
        return 0;
    }
    if (door_room_load_pending &&
        (!monitor_door_arena_matches() || door_arena_request.valid != 2u)) {
        if (!monitor_failure) monitor_failure = "Monitor kind2 room handoff operand required";
        monitor_room_request_reject(monitor_failure);
        return 0;
    }
    room_request_operand.stage = stage; room_request_operand.room = room;
    room_request_operand.room_case = room_case; room_request_operand.entry = entry;
    room_request_operand.compressed = compressed; room_request_operand.name = name;
    room_request_operand.departure_generation = room_resource_generation;
    room_request_operand.checkpoint = room_memory_base ? room_memory_base : sys->memp;
    room_request_operand.disc = source;
    room_request_operand.valid = 1;
    *bytes = compressed;
    return 1;
}

static int monitor_room_request_preflight(void)
{
    unsigned char *prepared = NULL;
    if (!monitor_room_request_matches() || recvx_title_state_prepare_rewind(
            room_request_operand.checkpoint,&prepared)) {
        if (!monitor_failure) monitor_failure = "Monitor room request arena checkpoint required";
        return 0;
    }
    /* This is the non-destructive part of bhInitReadRDT admission. The real
     * borrower retirement/flags/camera/effects stay at accepted replacement
     * after target/POS/audio validation; no initializer success is fabricated. */
    return 1;
}

static int monitor_room_demand_request(void)
{
    char error[192] = {0};
    if (monitor_room_request_rejected()) return 0;
    if (room_demand || !monitor_room_request_matches()) return 0;
    room_demand = monitor_checkpoint_bulk_read() ?
        recvx_room_demand_request_checkpoint(room_prefetch, room_request_operand.entry, error, sizeof(error)) :
        recvx_room_demand_request_async(room_prefetch, room_request_operand.entry, error, sizeof(error));
    if (!room_demand || recvx_room_demand_source_size(room_demand) != room_request_operand.compressed) {
        fprintf(stderr,"Monitor boundary=room.demand.request caller=bhSysCallMonitor mode=0x%08x target=%u/%u/%u entry=%u expected_bytes=%u actual_bytes=%u room_generation=%llu reason=%s\n",
            sys->mn_md,room_request_operand.stage,room_request_operand.room,room_request_operand.room_case,
            room_request_operand.entry,room_request_operand.compressed,recvx_room_demand_source_size(room_demand),
            (unsigned long long)room_resource_generation,error);
        /* Retain an acquired demand on identity/extent rejection for cancellation. */
        monitor_failure = "Monitor room demand request/extent required";
        monitor_room_request_reject(monitor_failure);
        return 0;
    }
    room_demand_entry = room_request_operand.entry;
    if (recvx_room_demand_read_status(room_demand,error,sizeof(error)) < 0) {
        monitor_failure = "Monitor room demand ADXF submission required";
        monitor_room_request_reject(monitor_failure);
        return 0;
    }
    return 1;
}

/* The original work array spans all these native projections. Retire
 * them only after actor-owned effects relinquish their reservations. */
static void monitor_clear_native_effect_work(void)
{
    monitor_effect_image_retire();
    recvx_weather_destroy(weather_state); weather_state = NULL;
    recvx_weapon_fire_destroy(weapon_fire_state); weapon_fire_state = NULL;
    effect_instances.bg_opaque_count=0;effect_instances.bg_opaque_generation=0;
    memset(effect_instances.bg_opaque_slots,0,sizeof(effect_instances.bg_opaque_slots));
    effect_instances.trs2d_count=0;effect_instances.trs2d_generation=0;
    memset(effect_instances.trs2d_slots,0,sizeof(effect_instances.trs2d_slots));
    effect_instances.trs3d_count=0;effect_instances.trs3d_generation=0;
    memset(effect_instances.trs3d_slots,0,sizeof(effect_instances.trs3d_slots));
    memset(effect_instances.instances, 0, sizeof(effect_instances.instances));
    memset(&screen_effects,0,sizeof(screen_effects));
    memset(&gun_sparks, 0, sizeof(gun_sparks));
}

/* Native ROM_WORK projections own no allocations here. Graph/effect borrows
 * and GPU lists must retire before these views and arena references are reset. */
static int monitor_room_work_initialize(void *context)
{
    (void)context;
    if (room_runtime.actor_graph_owner || room_actor_graph_active ||
        room_actor_graph_candidate || room_publication_generation || room_main_gpu_count ||
        effect_instances.actor_slot_owner || effect_instances.actor_slot_generation) {
        monitor_failure = "room initializer requires retired graph/publication/effect borrowers";
        return 0;
    }
    for (unsigned i = 0; i < RECVX_EFFECT_INSTANCE_CAPACITY; ++i) {
        const unsigned owner = effect_instances.instances[i].native_owner;
        if (owner == RECVX_EFFECT_NATIVE_OWNER_ACTOR || owner == RECVX_EFFECT_NATIVE_OWNER_SOURCE_FIRE) {
            fprintf(stderr, "Monitor boundary=room.init-work caller=bhInitReadRDT generation=%llu "
                "slot=%u reason=orphan-actor-reservation partial_writes=retained\n",
                (unsigned long long)room_resource_generation, i);
            monitor_failure = "room initializer requires checked actor effect retirement";
            return 0;
        }
    }
    /* bhInitRoom clears the live room before bhClearEffect. Keep the expanded
     * byte owner until replacement commits; these are only its derived views. */
    memset(&room_view, 0, sizeof(room_view));
    memset(&room_model_summary, 0, sizeof(room_model_summary));
    memset(&room_record_summary, 0, sizeof(room_record_summary));
    memset(&room_geometry, 0, sizeof(room_geometry));
    /* plp is session-owned: bhInitRoom retires room entities, not its root.
     * Carry only the derived player view across the room projection reset. */
    const RecvxRoomEntityState session_player = room_runtime.player_state;
    memset(&room_runtime, 0, sizeof(room_runtime));
    room_runtime.player_state = session_player;
    /* This checked projection executes between original bhInitRoom and
     * bhClearEffect. Native backing/extra slots have no surviving source borrows. */
    monitor_clear_native_effect_work();
    return 1;
}

/* Checked services called by the complete original request scheduler. System
 * and camera run before source entry; room projection runs while entered. */
static int monitor_room_system_initialize(void *context)
{
    (void)context;
    room_initializer_prefix.step = "room-change-system";
    return fv_RoomChangeSystem();
}

static int monitor_room_camera_initialize(void *context)
{
    (void)context;
    room_initializer_prefix.step = "camera-initialization";
    recvx_camera_reset_production();
    if (!recvx_camera_initialize_production()) {
        fprintf(stderr,"Monitor boundary=room.control-retirement caller=bhInitReadRDT room=%u/%u generation=%llu camera=required partial_writes=retained departure_resume=retired\n",
            room_initializer_prefix.stage,room_initializer_prefix.room,
            (unsigned long long)room_resource_generation);
        monitor_failure = "Monitor room bhInitCamera reinitialization required";
        return 0;
    }
    room_initializer_prefix.step = "enemy-room-work";
    return 1;
}

static int monitor_initialize_room_owner(void)
{
    RecvxActorGraphRoomOwner *owner = enemy_work_owner ?
        enemy_work_owner : room_actor_graph_slots[0];
    if (owner && owner != room_actor_graph_slots[0] && owner != room_actor_graph_slots[1]) {
        monitor_failure = "room initializer source workspace slot required";
        return 0;
    }
    if (!owner) owner = room_actor_graph_slots[0] = recvx_room_actor_graph_create();
    room_initializer_prefix.step = "room-change-system";
    const RecvxActorRoomInitialization initialization = {
        &sys->gm_flg, monitor_room_system_initialize, monitor_room_camera_initialize,
        monitor_room_work_initialize, NULL
    };
    if (!owner || recvx_room_actor_graph_initialize_room(owner, &initialization)) {
        if (!monitor_failure) monitor_failure = "bhInitReadRDT source room initialization required";
        return 0;
    }
    return monitor_enemy_work_publish(owner);
}

/* Adjust only the first playable lineup. FinishRoom consumes the decoded
 * pose, then bhSetEnemy consumes the matching entry. Neither the movie
 * double nor the special fifth zombie is part of this layout. */
static void monitor_hard_graveyard(RecvxRoomRuntimeView *room)
{
    static const struct {
        unsigned record;
        float x, z;
        int16_t yaw;
    } lineup[] = {
        {0,  98.0f,  86.0f, -16380},
        {1, 163.0f, 108.0f,   9100},
        {2,  93.0f, 131.0f,  16380},
        {5,  52.0f,  85.0f,  16380}
    };
    int seen;
    if (room->enemy_count != 6u || room->enemy_pool_count != 6u ||
        room->enemies[3].id != 1u || room->enemies[3].model_version != 32u ||
        room->enemies[4].id != 91u ||
        recvx_game_bit_flag_check(sys->event_flags,
            sizeof(sys->event_flags)/sizeof(sys->event_flags[0]), 104u, &seen) || seen)
        return;
    for (size_t i = 0; i < sizeof(lineup)/sizeof(lineup[0]); ++i) {
        const unsigned record = lineup[i].record;
        const RecvxRoomEntityView *entry = &room->enemies[record];
        if (entry->id != 1u || entry->type || entry->floor || entry->model_version != 9u ||
            entry->work_number != record || room->enemy_pool_slot[record] != record)
            return;
    }
    for (size_t i = 0; i < sizeof(lineup)/sizeof(lineup[0]); ++i) {
        const unsigned record = lineup[i].record;
        RecvxRoomEntityView *entry = &room->enemies[record];
        RecvxRoomEntityState *state = &room->enemy_state[room->enemy_pool_slot[record]];
        state->position[0] = entry->x = lineup[i].x;
        state->position[2] = entry->z = lineup[i].z;
        state->angles[1] = entry->ay = lineup[i].yaw;
    }
    fprintf(stderr, "Hard graveyard: room=0020 generation=%llu records=0,1,2,5 ev104=0\n",
        (unsigned long long)room_resource_generation);
}

static int monitor_load_room(void)
{
    if (!monitor_room_initializer_ready()) return 0;
    if (!monitor_room_request_matches()) return 0;
    const clock_t load_start=clock();
    unsigned char *saved_memory = sys->memp;
    unsigned char *new_room_expanded = NULL;
    size_t new_room_expanded_size = 0;
    unsigned new_room_compressed_size=0;
    char error[160] = {};
    RecvxRoomResourceView staged_view = {};
    RecvxRoomModelSummary staged_model_summary = {};
    RecvxRoomRecordSummary staged_record_summary = {};
    RecvxRoomGeometry *staged_geometry = NULL;
    RecvxRoomRuntimeView *staged_runtime = NULL;
    unsigned decode_waits = 0;
    unsigned entry_index = 0;
    const char *room_name = "RM_0000.RDX";
    const unsigned stage = door_room_load_pending ? door_room_load_stage : (unsigned)(uint8_t)sys->stg_no;
    const unsigned room = door_room_load_pending ? door_room_load_room : (unsigned)(uint8_t)sys->rom_no;
    entry_index = room_request_operand.entry;
    room_name = room_request_operand.name;
    if (!source || !room_demand || room_demand_entry != entry_index ||
        !recvx_room_demand_expand(room_demand,&new_room_expanded,
        &new_room_expanded_size,&new_room_compressed_size,error,sizeof(error)))
    {
        sys->memp = saved_memory;
        free(staged_geometry);
        free(staged_runtime);
        return 0;
    }
    const clock_t resource_done=clock();
    if (new_room_expanded_size >= sizeof(float)) {
        float version;
        memcpy(&version, new_room_expanded, sizeof(version));
        if (version < 1.72f) {
            /* bhSetRoom's real source error prefix. The host demand remains
             * retained; no PS2 arena cursor advance is applied to heap bytes. */
            sys->error |= 0x1u;
            free(staged_geometry); free(staged_runtime);
            return 3;
        }
    }
    if (door_decode.runtime) {
        /* monitor_room_request_matches already checked disc, stage, room,
         * case and departure generation. Verify both borrowed byte owners. */
        if (!door_room_load_pending || door_decode.demand != room_demand ||
            door_decode.view.data != new_room_expanded || door_decode.size != new_room_expanded_size ||
            !room_main_model_pending.ready || door_decode.view.model.data != room_main_model_pending.data) {
            monitor_door_decode_release();
            monitor_failure = "Monitor staged door decode owner changed";
            sys->memp = saved_memory;
            return 0;
        }
        staged_view = door_decode.view;
        staged_model_summary = door_decode.model;
        staged_record_summary = door_decode.records;
        staged_geometry = door_decode.geometry;
        staged_runtime = door_decode.runtime;
        staged_runtime->resource = &staged_view;
        decode_waits = door_decode.waits;
        memset(&door_decode,0,sizeof(door_decode));
    } else {
        staged_geometry = calloc(1, sizeof(*staged_geometry));
        staged_runtime = calloc(1, sizeof(*staged_runtime));
        if (!staged_geometry || !staged_runtime) {
            free(staged_geometry);
            free(staged_runtime);
            return 0;
        }
        if (recvx_room_parse(new_room_expanded, new_room_expanded_size, &staged_view, error, sizeof(error)) !=
                RECVX_ROOM_OK ||
            !monitor_room_main_model_prepare(&staged_view, error, sizeof(error)) ||
            recvx_room_summarize_model(&staged_view, &staged_model_summary, error, sizeof(error)) !=
                RECVX_ROOM_OK ||
            recvx_room_summarize_records(&staged_view, &staged_record_summary, error, sizeof(error)) !=
                RECVX_ROOM_OK ||
            recvx_room_decode_geometry(&staged_view, 0, staged_geometry, error, sizeof(error)) !=
                RECVX_ROOM_OK ||
            recvx_room_build_runtime_pending(&staged_view, staged_runtime, error, sizeof(error)) !=
                RECVX_ROOM_OK)
        {
            /* Demand retains staged bytes for retry/cancellation. */
            free(staged_geometry);
            free(staged_runtime);
            fprintf(stderr, "Monitor room parse failed: %s\n", error[0] ? error : "unknown");
            sys->memp = saved_memory;
            return 0;
        }
    }
    const clock_t decode_done=clock();
    if (room_resource_generation == UINT64_MAX) {
        /* Demand retains staged bytes for retry/cancellation. */
        free(staged_geometry);
        free(staged_runtime);
        monitor_failure = "room resource generation exhausted";
        sys->memp = saved_memory;
        return 0;
    }
    float retained_ground[3] = {0};
    const int retain_player = door_room_load_pending && !staged_runtime->state.position_count &&
        !monitor_saved_start();
    if (door_room_load_pending) {
        if (monitor_door_placement(&staged_runtime->state, sys->door_position,
                                   retained_ground, error, sizeof(error))) {
            /* Demand retains staged bytes for retry/cancellation. */
            free(staged_geometry);
            free(staged_runtime);
            fprintf(stderr, "Door target placement rejected: target=%u/%u/%u reason=%s room_owner=retained sound_owner=untouched\n",
                    stage, room, sys->door_position, error);
            sys->memp = saved_memory;
            return 0;
        }
        /* prepare_room replaces the live sound bank. Validate RDX and POS
           before this operation, and publish the parsed room only on success. */
        RecvxGameSoundContext target_sound = game_sound_context;
        target_sound.disc = source;
        target_sound.source_ss_flg = sys->ss_flg;
        target_sound.room_bank_state = NULL;
        /* Once accepted, the source request may finish on Vsync before a
         * later resource-admission retry. Do not consume another room case. */
        const unsigned sound_accepted = door_loading_gate.sound_prefix == 2u;
        const int sound_ready = sound_accepted ? 0 :
            monitor_sound_prepare_room(&target_sound, stage, room);
        if (sound_bank_owner.active && sound_bank_owner.kind == RECVX_MONITOR_SOUND_ROOM &&
            sound_bank_owner.disc == source && sound_bank_owner.generation == room_resource_generation &&
            sound_bank_owner.stage == stage && sound_bank_owner.room == room)
            door_loading_gate.sound_prefix = sound_ready ? 1u : 2u;
        if (sound_ready) {
            if (sound_ready == RECVX_GAME_SOUND_WAITING) {
                door_decode.demand = room_demand;
                door_decode.view = staged_view;
                door_decode.model = staged_model_summary;
                door_decode.records = staged_record_summary;
                door_decode.geometry = staged_geometry;
                door_decode.runtime = staged_runtime;
                staged_runtime->resource = &door_decode.view;
                door_decode.size = new_room_expanded_size;
                door_decode.waits = decode_waits + 1u;
                if (!decode_waits)
                    fprintf(stderr,"Door target sound waiting: target=%u/%u/%u decode_ms=%.3f room_owner=retained\n",
                        stage,room,sys->door_position,1000.0*(decode_done-resource_done)/CLOCKS_PER_SEC);
                sys->memp = saved_memory;
                return 2;
            }
            free(staged_geometry);
            free(staged_runtime);
            fprintf(stderr, "Door target sound rejected: target=%u/%u/%u result=%d room_owner=retained\n",
                    stage, room, sys->door_position, sound_ready);
            fprintf(stderr,"Room load stages: room=%u/%u result=audio-wait demand_borrow_ms=%.3f decode_ms=%.3f total_ms=%.3f\n",
                stage,room,1000.0*(resource_done-load_start)/CLOCKS_PER_SEC,
                1000.0*(decode_done-resource_done)/CLOCKS_PER_SEC,1000.0*(clock()-load_start)/CLOCKS_PER_SEC);
            sys->memp = saved_memory;
            return 0;
        }
        if (decode_waits)
            fprintf(stderr,"Door target sound ready: target=%u/%u/%u reused_decodes=%u\n",
                stage,room,sys->door_position,decode_waits);
        if (!sound_accepted) door_room_sound_key = target_sound.room_sound_key;
    }
    const clock_t sound_done=clock();
    unsigned char *prepared_memory = NULL;
    if (door_room_load_pending &&
        (!monitor_door_arena_matches() || door_arena_request.valid != 2u ||
         door_arena_request.checkpoint != room_request_operand.checkpoint)) {
        free(staged_geometry); free(staged_runtime);
        if (!monitor_failure) monitor_failure = "Monitor kind2 arena consumption required";
        return 0;
    }
    if (!room_memory_base) room_memory_base = room_request_operand.checkpoint;
    if (room_request_operand.checkpoint != room_memory_base ||
        recvx_title_state_prepare_rewind(room_memory_base, &prepared_memory)) {
        /* Demand retains staged bytes for retry/cancellation. */
        free(staged_geometry); free(staged_runtime);
        monitor_failure = "room arena checkpoint invalid";
        return 0;
    }
    /* Source Monitor case2/0 restores mempb. The host checkpoint is later:
     * it also retains native startup, player, enemy-pool and weapon adapters.
     * Retire old source borrowers before overwriting their room work. */
    /* A live modal has not attempted resource retirement; keep the existing
     * departure recovery/retry path for this pure admission refusal. */
    if (!sp_room_retirement_ready()) {
        free(staged_geometry); free(staged_runtime);
        return 0;
    }
    /* A retirement callback can already have accepted device/resource work
     * when it refuses. From the first attempted retirement the departure is
     * no longer resumable, and this source prefix must never replay. */
    room_initializer_prefix.incomplete = 1;
    room_initializer_prefix.stage = room_request_operand.stage;
    room_initializer_prefix.room = room_request_operand.room;
    room_initializer_prefix.room_case = room_request_operand.room_case;
    room_initializer_prefix.entry = room_request_operand.entry;
    room_initializer_prefix.departure_generation = room_request_operand.departure_generation;
    room_initializer_prefix.failure = NULL;
    room_initializer_prefix.step = "computer-retirement";
    door_loading_gate.valid = 0;
    if (!sp_room_retire()) {
        free(staged_geometry); free(staged_runtime);
        monitor_room_initializer_refuse();
        return 0;
    }
    const size_t previous_heap = recvx_title_state_heap_used();
    room_initializer_prefix.step = "item-retirement";
    if(!item_load_retire()) {
        /* Demand retains staged bytes for retry/cancellation. */
        free(staged_geometry);free(staged_runtime);
        monitor_room_initializer_refuse();
        return 0;
    }
    item_load_reset();
    room_initializer_prefix.step = "actor-retirement";
    if (!monitor_actor_graph_reset(1)) {
        /* Retain pending room bytes and all still-live graph borrowers. */
        free(staged_geometry); free(staged_runtime);
        monitor_room_initializer_refuse();
        return 0;
    }
    monitor_room_borrows_retire();
    /* No destination frame may borrow the departure room's selected lights.
     * Its first complete Game scan will publish camera/pose/light together. */
    room_initializer_prefix.step = "texture-retirement";
    if (!monitor_room_textures_retire()) {
        free(staged_geometry); free(staged_runtime);
        monitor_room_initializer_refuse();
        return 0;
    }
    monitor_draw_view_retire();
    room_frame_generation = 0;
    memset(&light_frame, 0, sizeof(light_frame));
    /* The complete bhInitReadRDT owns source scheduling on live SYS/work.
     * Keep native wait/admission and checked retirement at this boundary. */
    if (!monitor_initialize_room_owner()) {
        free(staged_geometry); free(staged_runtime);
        fprintf(stderr, "Monitor boundary=room.init-work caller=bhInitReadRDT room=%u/%u "
            "generation=%llu enemy=%s partial_writes=retained departure_resume=retired\n",
            stage, room, (unsigned long long)room_resource_generation,
            enemy_work_owner ? "prepared" : "required");
        monitor_room_initializer_refuse();
        return 0;
    }
    if (retain_player) {
        /* bhInitRoom preserved the session entity. Restore only the scalar
         * fields lost with the old graph, never its model or room pointers.
         * Live EXP0 is rebound by FinishRoom, which publishes placement. */
        BH_PWORK *player = &enemy_work_owner->source.player;
        memcpy(&player->px, room_runtime.player_state.position, sizeof(retained_ground));
        memcpy(&player->gpx, retained_ground, sizeof(retained_ground));
        player->ax = room_runtime.player_state.angles[0];
        player->ay = room_runtime.player_state.angles[1];
        player->az = room_runtime.player_state.angles[2];
        enemy_work_owner->player_position_retained = 1;
        fprintf(stderr, "Door player retained: target=%u/%u departure_generation=%llu source=bhFinishRoom pos_n=0\n",
            stage, room, (unsigned long long)room_resource_generation);
    }
    sys->memp = prepared_memory;
    memset(&door_arena_request, 0, sizeof(door_arena_request));
    fprintf(stderr,"Monitor room arena reclaimed: generation=%llu before=%zu base=%zu reclaimed=%zu\n",
        (unsigned long long)room_resource_generation, previous_heap,
        recvx_title_state_heap_used(),previous_heap-recvx_title_state_heap_used());
    /* Publish the complete parsed projection only after every parse, summary,
     * geometry and runtime validation has succeeded.  The runtime stores a
     * borrowed resource view, so rebind that pointer after copying the staged
     * value into the long-lived owner. */
    /* All previous GPU/actor/arena borrowers have retired above. Transfer the
     * prepared source byte owner, then publish every derived main-model view. */
    free(room_main_model);
    room_main_model = room_main_model_pending.data;
    room_main_model_pending.data = NULL;
    room_view = staged_view;
    room_view.text_archive_entry = entry_index + 1u;
    room_model_summary = staged_model_summary;
    room_record_summary = staged_record_summary;
    room_geometry = *staged_geometry;
    const RecvxRoomEntityState session_player = room_runtime.player_state;
    room_runtime = *staged_runtime;
    room_runtime.player_state = session_player;
    room_runtime.resource = &room_view;
    room_runtime.effect_pool = &effect_instances;
    free(staged_geometry);
    free(staged_runtime);
    /* Room expansion is a heap-owned host resource.  Keep the old room alive
     * until the replacement has passed every parse/runtime validation, then
     * transfer the accepted replacement. Failures retain source partial writes;
     * parsing/audio waits still preserve the departure. This prevents
     * repeated transitions from orphaning expanded room buffers. */
    recvx_expand_free(room_expanded);
    room_compressed_size = new_room_compressed_size;
    const int installed_duel = recvx_room_demand_is_duel(room_demand);
    room_expanded = recvx_room_demand_take(room_demand);
    monitor_room_demand_cancel();
    room_expanded_size = new_room_expanded_size;
    sys->rdtp = room_expanded;
    sys->rdtsz = room_expanded_size;
    player_lighter_light_installed = 0;
    memset(&player_lighter_saved_light, 0, sizeof(player_lighter_saved_light));
    player_lighter_saved_light_valid = 0;
    player_lighter_effect_slot = -1;
    ++room_resource_generation;
    if (sys->hard_story && !sys->gm_mode && !merc_title_session &&
        !stage && room == 2u && !room_initializer_prefix.room_case)
        monitor_hard_graveyard(&room_runtime);
    if (installed_duel) {
        duel_generation = room_resource_generation;
        fprintf(stderr, "Native extras: RM9321 DC-US entry=%u generation=%llu EVT=%u bytes=%zu\n",
            entry_index, (unsigned long long)duel_generation, room_view.event_offset, room_expanded_size);
    }
    source_palette_generation = 0;
    source_palette_published_generation = 0;
    source_palette_publish_pending = 0;
    /* Complete installation alone releases admission for phase8/next request.
     * Neither an intermediate borrower reset nor demand cancellation does. */
    room_initializer_prefix.incomplete = 0;
    fprintf(stderr,
            "Monitor room parsed: %s archive_entry=%u compressed=%u expanded=%zu version=%.1f "
            "model_objects=%u geometry_vertices=%u geometry_indices=%u\n",
            room_name, entry_index, room_compressed_size, room_expanded_size, room_view.version,
            room_model_summary.object_count, room_geometry.vertex_count,
            room_geometry.index_count);
    fprintf(stderr,
            "Monitor room runtime prepared: models=%u enemies=%u objects=%u items=%u lights=%u "
            "event_valid=%u textures=%u object_links=%u item_links=%u\n",
            room_runtime.model_count, room_runtime.enemy_count, room_runtime.object_count,
            room_runtime.item_count, room_runtime.light_count, room_runtime.event_pointer_valid,
            room_runtime.registered_texture_count, room_runtime.object_link_count,
            room_runtime.item_link_count);
    fprintf(stderr,
            "Monitor room model work: main=%u enemy=%u object=%u item=%u total=%u "
            "mld_valid=%u mld_invalid=%u\n",
            room_runtime.model_work_bytes, room_runtime.enemy_model_work_bytes,
            room_runtime.object_model_work_bytes, room_runtime.item_model_work_bytes,
            room_runtime.total_model_work_bytes, room_runtime.mld_valid_count,
            room_runtime.mld_invalid_count);
    for (uint32_t i = 0; i < room_runtime.object_count; ++i) {
        const RecvxRoomEntityView *object = &room_runtime.objects[i];
        fprintf(stderr,
                "Monitor room object resource: index=%u id=%u flags=0x%08x model_offset=0x%08x "
                "model_nodes=%u status=%u header=%u position=%.3f,%.3f,%.3f type=%u speed=%d parameter1=%u\n",
                i, object->id, object->flags, object->model_data_offset,
                object->model_object_count, object->model_status,
                object->model_header_valid, object->x, object->y, object->z,
                object->type, object->speed, object->parameter1);
    }
    for (uint32_t i = 0; i < room_runtime.item_count; ++i) {
        const RecvxRoomEntityView *item = &room_runtime.items[i];
        fprintf(stderr,
                "Monitor room item resource: index=%u id=%u flags=0x%08x model_offset=0x%08x "
                "model_nodes=%u status=%u header=%u position=%.3f,%.3f,%.3f\n",
                i, item->id, item->flags, item->model_data_offset,
                item->model_object_count, item->model_status,
                item->model_header_valid, item->x, item->y, item->z);
    }
    fprintf(stderr,"Room load stages: room=%u/%u result=accepted demand_borrow_ms=%.3f decode_ms=%.3f sound_ms=%.3f install_ms=%.3f total_ms=%.3f\n",
        stage,room,1000.0*(resource_done-load_start)/CLOCKS_PER_SEC,
        1000.0*(decode_done-resource_done)/CLOCKS_PER_SEC,1000.0*(sound_done-decode_done)/CLOCKS_PER_SEC,
        1000.0*(clock()-sound_done)/CLOCKS_PER_SEC,1000.0*(clock()-load_start)/CLOCKS_PER_SEC);
    return 1;
}

/* Native representations of FinishRoom motion/model/effect work. Original
 * source bodies remain separate migration work; this service owns no scheduler. */
static int monitor_finish_model_step(void *context, uint32_t i, uint32_t j,
    char *error, size_t error_size)
{
    (void)context;
    RecvxRoomEnemyContainer *enemy = &room_runtime.enemy_models[i];
    const RecvxRoomEntityView *entity = &room_runtime.enemies[i];
    {
                RecvxRoomEnemyModel *model = &enemy->models[j];
                RecvxMldBlockView block;
                /* Keep the existing nonempty allocation prefix. Texture-only
                 * descriptors retain their ordinal and NULL pose; the active-
                 * model0 callback below still executes for every j. */
                if (model->object_count) model->pose = (RecvxRoomObjectPose *)bhGetFreeMemory(
                    model->object_count * sizeof(RecvxRoomObjectPose), 32);
                if (recvx_effect_parse_mld(room_view.data + model->offset, model->size, &block) ||
                    block.object_count != model->object_count ||
                    (!block.object_count && (block.object_offset != UINT32_MAX || model->skin_size)) ||
                    (model->object_count && recvx_room_model_pose(&block, model->pose,
                        model->object_count, error, error_size))) {
                    fprintf(stderr, "Monitor enemy pose failed: %s\n", error);
                    return 0;
                }
                int skin_bytes = 0;
                if (model->skin_size) {
                    model->skin = (RecvxRoomSkinView *)bhGetFreeMemory(sizeof(*model->skin), 32);
                    if (recvx_room_skin_parse(&block, room_view.data + model->skin_offset, model->skin_size,
                                               model->skin, error, error_size)) {
                        fprintf(stderr, "Monitor enemy SKIN parse failed: %s\n", error);
                        return 0;
                    }
                    if (model->skin->vertex_count > INT_MAX / sizeof(*model->skin_vertices)) {
                        fprintf(stderr, "Monitor enemy SKIN size invalid: slot=%u model=%u vertices=%u\n",
                                i, j, model->skin->vertex_count);
                        return 0;
                    }
                    skin_bytes = (int)(model->skin->vertex_count * sizeof(*model->skin_vertices));
                    model->skin_vertices = (RecvxRoomSkinVertex *)bhGetFreeMemory(skin_bytes, 32);
                    if (recvx_room_skin_convert(&block, model->skin, model->skin_vertices,
                                                 model->skin->vertex_count, error, error_size)) {
                        fprintf(stderr, "Monitor enemy SKIN conversion failed: %s\n", error);
                        return 0;
                    }
                    fprintf(stderr, "Monitor enemy SKIN converted: slot=%u model=%u bones=%u groups=%u vertices=%u host_bytes=%zu dynamic_skin_pending=true\n",
                            i, j, model->skin->bone_count, model->skin->group_count, model->skin->vertex_count,
                            model->skin->vertex_count * sizeof(*model->skin_vertices));
                    fprintf(stderr, "Monitor enemy SKIN first vertex: slot=%u position=%.6f,%.6f,%.6f bone=%u\n",
                            i, model->skin_vertices[0].position[0], model->skin_vertices[0].position[1],
                            model->skin_vertices[0].position[2], model->skin_vertices[0].packed_weight >> 24);
                }
                /* bhSetEnemy initializes ax/az=0 and copies only EGG ay.
                 * bhFinishRoom calls bhCalcModel on the active mlwP (model 0),
                 * even while it allocates work for the other model variants. */
                const uint32_t pool_slot = room_runtime.enemy_pool_slot[i];
                if (pool_slot >= room_runtime.enemy_pool_count) return 0;
                RecvxRoomEntityState *entity_state = &room_runtime.enemy_state[pool_slot];
                RecvxRoomEnemyModel *active = &enemy->models[0];
                if ((entity->flags & 0x1080u) ||
                    recvx_room_actor_graph_finish_model(enemy_work_owner, entity_state,
                        active, &room_view, error, error_size)) {
                    fprintf(stderr, "Monitor enemy matrix failed: record=%u slot=%u id=%u model=0 nodes=%u: linked/preserved base or %s\n",
                        i, pool_slot, entity->id, active->object_count, error);
                    return 0;
                }
                const float *root = active->object_count ? active->object_work[0].matrix : entity_state->matrix;
                fprintf(stderr, "Monitor enemy pose initialized: slot=%u models=%u active=0 matrices=%u root=%.6f,%.6f,%.6f animation_applied=false mask_pending=true\n",
                        i, enemy->model_count, active->object_count, root[12], root[13], root[14]);
                if (active->object_count) {
                    const uint32_t last = active->object_count - 1u;
                    fprintf(stderr, "Monitor enemy matrix tip: slot=%u node=%u position=%.6f,%.6f,%.6f\n",
                        i, last, active->object_work[last].matrix[12],
                        active->object_work[last].matrix[13],
                        active->object_work[last].matrix[14]);
                }
                /* mlwP can switch after spawn. Reserve output per SKIN, but
                 * evaluate only the model whose matrices FinishRoom just set. */
                if (skin_bytes)
                    model->skinned_vertices = (RecvxRoomSkinVertex *)bhGetFreeMemory(skin_bytes, 32);
                if (active->skin) {
                    const float position[3] = {entity->x, entity->y, entity->z};
                    if (recvx_room_skin_evaluate(active->skin, active->skin_vertices, active->pose,
                                                  active->object_work, active->object_count, 0, position,
                                                  active->skinned_vertices, active->skin->vertex_count,
                                                  error, error_size)) {
                        fprintf(stderr, "Monitor enemy skin evaluation failed: %s\n", error);
                        return 0;
                    }
                    memcpy(active->skinned_origin, position, sizeof(active->skinned_origin));
                    fprintf(stderr, "Monitor enemy skin evaluated: slot=%u vertices=%u first=%.6f,%.6f,%.6f pose=initial model=0 face_mode=false render_pending=true\n",
                            i, active->skin->vertex_count, active->skinned_vertices[0].position[0],
                            active->skinned_vertices[0].position[1], active->skinned_vertices[0].position[2]);
                }
    }
    return 1;
}

typedef struct MonitorMaskJawContext {
    RecvxRoomEnemyModel *model;
    const RecvxMldBlockView *block;
    const RecvxRoomSkinGroup *face_group;
    uint32_t record;
} MonitorMaskJawContext;

static int monitor_finish_mask_resource_step(void *context, RecvxRoomFaceHierarchy *face,
    uint32_t node, RecvxRoomFaceResourcePart part, char *error, size_t error_size)
{
    MonitorMaskJawContext *jaw = (MonitorMaskJawContext *)context;
    RecvxRoomEnemyModel *model = jaw->model;
    if (part == RECVX_ROOM_FACE_RESOURCE) {
        const RecvxRoomSkinGroup *group = NULL;
        /* SKIN groups use disk node IDs; this tree has not been reordered yet. */
        if (model->skin) for (unsigned g = 0; g < 128u; ++g) {
            if (model->skin->groups[g].vertex_count &&
                model->skin->groups[g].owner_node == face->source_nodes[face->face_node])
                group = &model->skin->groups[g];
        }
        if (!group || !model->skin_vertices || group->first_vertex > model->skin->vertex_count ||
            group->vertex_count > model->skin->vertex_count - group->first_vertex ||
            model->skin->vertex_count > INT_MAX / sizeof(*model->face_vertices)) {
            monitor_failure = "MASK face source group required before parts";
            if (error && error_size) snprintf(error, error_size, "%s", monitor_failure);
            return RECVX_ROOM_REQUIRED;
        }
        jaw->face_group = group;
        const int prepare_result = recvx_room_face_construct_buffers(jaw->block, face, node, model->skin,
            model->skin_vertices, model->skin->vertex_count, group->first_vertex, group->vertex_count,
            &model->face_vertices, bhGetFreeMemory, error, error_size);
        if (prepare_result) {
            fprintf(stderr, "Monitor face buffer binding failed: %s\n", error);
            return prepare_result;
        }
        fprintf(stderr, "Monitor face buffers bound: slot=%u vertices=%u mode=%u independent=true control=pending\n",
                jaw->record, face->buffers->count, face->buffers->mode);
        return RECVX_ROOM_OK;
    }
    if (part != RECVX_ROOM_TONGUE_RESOURCE || node >= face->count) return RECVX_ROOM_BAD_ARGUMENT;
    const int tongue_result = recvx_room_face_construct_tongue(jaw->block, face, node,
        model->skin, model->skin_vertices, model->skin ? model->skin->vertex_count : 0u,
        bhGetFreeMemory, error, error_size);
    if (tongue_result) return tongue_result;
    fprintf(stderr, "Monitor tongue buffers bound: slot=%u vertices=%u independent=true deformation=pending\n",
        jaw->record, face->tongue_buffers->count);
    return RECVX_ROOM_OK;
}

static int monitor_finish_mask_jaw_step(void *context, RecvxRoomFaceHierarchy *face,
    char *error, size_t error_size)
{
    MonitorMaskJawContext *jaw = (MonitorMaskJawContext *)context;
    RecvxRoomEnemyModel *model = jaw->model;
    const RecvxRoomSkinGroup *group = jaw->face_group;
    if (!group || !face->buffers || !model->face_vertices ||
        (face->tongue_node != UINT32_MAX && !face->tongue_buffers)) {
        if (error && error_size) snprintf(error, error_size, "MASK resources incomplete before jaw");
        return RECVX_ROOM_REQUIRED;
    }
    if (!face->face_model || face->face_node >= face->count ||
        face->node_models[face->face_node] != face->face_model ||
        face->buffers != &face->face_model->vertices) return RECVX_ROOM_REQUIRED;
    const int result = recvx_room_face_init_jaw(face, face->face_model->vertices.source,
        face->face_model->vertices.count, error, error_size);
    if (result) {
        fprintf(stderr, "Monitor enemy jaw initialization failed before copy: %s\n", error);
        return result;
    }
    fprintf(stderr, "Monitor enemy jaw initialized: slot=%u vertices=%u/%u angles_yz=%d/%d source=converted_bind before_copy=true deformation=pending\n",
        jaw->record, face->mask.jaw_vertices[0], face->mask.jaw_vertices[1],
        face->jaw_rotation_y, face->jaw_rotation_z);
    return RECVX_ROOM_OK;
}

static int monitor_finish_mask_step(void *context, uint32_t i,
    char *error, size_t error_size)
{
    (void)context;
    RecvxRoomEnemyContainer *enemy = &room_runtime.enemy_models[i];
    const RecvxRoomEntityView *entity = &room_runtime.enemies[i];
    if (recvx_room_allocate_mask_work(&room_runtime, i, bhGetFreeMemory, error, error_size)) {
        monitor_failure = "bhInitMask expansion work required";
        return 0;
    }
    if (!enemy->mask_count) {
        const int result = recvx_room_initialize_mask_absent(&room_runtime, i, error, error_size);
        if (result) {
            monitor_failure = "bhInitMask absent-data work required";
            return 0;
        }
        return 1; /* Source absent branch accepted; no active face geometry. */
    }
    if (recvx_room_begin_mask_context(&room_runtime, i, error, error_size)) {
        monitor_failure = "bhInitMask pre-context work required";
        return 0;
    }
                if (entity->id > 90u && enemy->mask_count) {
                    RecvxRoomMaskView mask;
                    RecvxMldBlockView block;
                    RecvxRoomEnemyModel *active_model = &enemy->models[0];
                    RecvxRoomFaceHierarchy *face = active_model->mask_workspace;
                    MonitorMaskJawContext jaw = {active_model, &block, NULL, i};
                    if (recvx_room_mask_parse(room_view.data + enemy->mask_offset, enemy->mask_size,
                                               &mask, error, error_size) ||
                        recvx_effect_parse_mld(room_view.data + active_model->offset, active_model->size, &block) ||
                        recvx_room_face_hierarchy_ordered(&block, &mask, face, bhGetFreeMemory,
                            monitor_finish_mask_resource_step, monitor_finish_mask_jaw_step, &jaw, error, error_size)) {
                        fprintf(stderr, "Monitor enemy face hierarchy failed: %s\n", error);
                        return 0;
                    }
                    if (recvx_room_face_set_mode(face->buffers, error, error_size)) return 0;
                    active_model->face_hierarchy = face;
                    if (recvx_room_initialize_mask(&room_runtime, i, error, error_size)) {
                        fprintf(stderr, "Monitor MASK initialization failed: %s\n", error);
                        return 0;
                    }
                    fprintf(stderr, "Monitor MASK initialized: slot=%u active_nodes=%u mode=%u lip_bytes=%zu frame=%d control_execution=pending\n",
                            i, active_model->mask_nodes.count, active_model->mask_control->mode,
                            active_model->mask_control->lip_size, active_model->mask_control->frame);
                    fprintf(stderr, "Monitor enemy face hierarchy: slot=%u nodes=%u inserted=%u body_channels=%u face=%u tooth=%u tongue=%u eyes=%u/%u deformation_pending=true\n",
                            i, face->count, face->inserted_count, face->body_channels,
                            face->face_node, face->tooth_node, face->tongue_node,
                            face->eye_nodes[0], face->eye_nodes[1]);
                    fprintf(stderr, "Monitor enemy MASK tables: slot=%u vertices=%u lists=%u references=%u connections=%u jaw=%u tongue=%u expressions=%u\n",
                            i, mask.vertex_count, mask.list_count, mask.references_count,
                            mask.connection_count, mask.jaw_count, mask.tongue_count, mask.face_count);
                }
    return 1;
}

static int monitor_finish_entity_materials(char *error, size_t error_size)
{
    /* Host-owned byte copies preserve source MLD aliases without consuming
     * the fixed game arena. No primitive preflight moves late alpha failures. */
    for (unsigned item = 0; item < 2u; ++item) {
        const unsigned count = item ? room_runtime.item_count : room_runtime.object_count;
        for (unsigned index = item ? 0u : 4u; index < count; ++index) {
            RecvxRoomEntityView *entity = item ? &room_runtime.items[index] : &room_runtime.objects[index];
            if (entity->model_data_offset == 0u || entity->model_data_offset == UINT32_MAX) continue;
            RecvxMldBlockView accepted;
            int root_present;
            if (recvx_room_entity_model_view(&room_runtime, (int)item, index,
                &accepted, &root_present, error, error_size)) return 0;
            (void)root_present;
            if (entity->material_data) {
                snprintf(error, error_size, "entity material owner already initialized");
                return 0;
            }
            MonitorRoomMaterial *owner = room_materials;
            while (owner && (owner->source_offset != entity->model_data_offset ||
                    owner->size != accepted.size || owner->generation != room_resource_generation))
                owner = owner->next;
            if (!owner) {
                owner = (MonitorRoomMaterial *)calloc(1, sizeof(*owner));
                if (!owner) {
                    snprintf(error, error_size, "entity material heap record required");
                    return 0;
                }
                owner->data = (unsigned char *)malloc(accepted.size);
                if (!owner->data) {
                    free(owner);
                    snprintf(error, error_size, "entity material heap bytes required");
                    return 0;
                }
                memcpy(owner->data, accepted.data, accepted.size);
                owner->source_offset = entity->model_data_offset;
                owner->size = accepted.size;
                owner->generation = room_resource_generation;
                owner->next = room_materials;
                room_materials = owner;
            }
            entity->material_data = owner->data;
            entity->material_size = owner->size;
            if (entity->skin_size) {
                if (item || !entity->skin_data_offset ||
                    entity->skin_data_offset > room_view.size ||
                    entity->skin_size > room_view.size-entity->skin_data_offset) {
                    snprintf(error,error_size,"object SKIN accepted extent required"); return 0;
                }
                if (!owner->skin) {
                    owner->skin = (RecvxRoomSkinView *)calloc(1,sizeof(*owner->skin));
                    if (!owner->skin || recvx_room_skin_parse(&accepted,
                        room_view.data+entity->skin_data_offset,entity->skin_size,
                        owner->skin,error,error_size)) return 0;
                    if (!owner->skin->vertex_count || owner->skin->vertex_count > 128u*8190u) {
                        snprintf(error,error_size,"object SKIN vertex owner required"); return 0;
                    }
                    owner->skin_vertices = (RecvxRoomSkinVertex *)calloc(
                        owner->skin->vertex_count,sizeof(*owner->skin_vertices));
                    if (!owner->skin_vertices || recvx_room_skin_convert(&accepted,owner->skin,
                        owner->skin_vertices,owner->skin->vertex_count,error,error_size)) return 0;
                    fprintf(stderr,"Monitor object SKIN converted: object=%u id=%u container=0x%08x mdl=0x%08x nodes=%u groups=%u vertices=%u generation=%llu owner=room-material\n",
                        index,(unsigned)entity->id,entity->model_container_offset,entity->model_data_offset,
                        owner->skin->node_count,owner->skin->group_count,owner->skin->vertex_count,
                        (unsigned long long)room_resource_generation);
                } else if (owner->skin->data != room_view.data+entity->skin_data_offset ||
                    owner->skin->size != entity->skin_size || !owner->skin_vertices) {
                    snprintf(error,error_size,"object SKIN alias witness differs"); return 0;
                }
                entity->skin = owner->skin; entity->skin_vertices = owner->skin_vertices;
                /* npSkinConvSub publishes the converted-owner node bit. */
                for (uint32_t node=0;node<owner->skin->node_count;++node) {
                    if (!(owner->skin->flags[node]&2u)) continue;
                    if (!entity->node_flags.values || node>=entity->node_flags.count) {
                        snprintf(error,error_size,"object SKIN node flag owner required"); return 0;
                    }
                    entity->node_flags.values[node] |= 0x80000000u;
                    const size_t at=16u+(size_t)accepted.object_offset+(size_t)node*52u;
                    if (at>owner->size || owner->size-at<4u) {
                        snprintf(error,error_size,"object SKIN material node extent invalid"); return 0;
                    }
                    uint32_t bits; memcpy(&bits,owner->data+at,4u);bits|=0x80000000u;
                    memcpy(owner->data+at,&bits,4u);
                }
            }
        }
    }
    return 1;
}

static int monitor_finish_room_work_apply(void)
{
    char error[160] = {0};
    {
        if (!source_bhFinishRoomMotion()) return 0;
        const unsigned allocated = finish_motion_allocated - 1u;
    for (unsigned i = 0; i < room_runtime.item_count; ++i) {
        const RecvxRoomEntityView *item = &room_runtime.items[i];
        if (i != 1 || !room_runtime.motion.room_bank)
            continue;
        fprintf(stderr, "Monitor item motion resource: item=%u id=%u nodes=%u work_flags=",
                i, item->id, item->model_object_count);
        for (unsigned node = 0; node < item->model_object_count; ++node)
            fprintf(stderr, "%s%u:0x%08x", node ? "," : "", node,
                    item->object_work ? item->object_work[node].flags : 0u);
        fputc('\n', stderr);
        for (unsigned slot = 0; slot <= 3u; ++slot) {
            const RecvxRoomMotionWork *motion = &room_runtime.motion.room_bank->slots[slot];
            fprintf(stderr, "Monitor item motion slot: item=%u slot=%u present=%u flags=0x%08x channels=%u frames=%u\n",
                    i, slot, motion->data ? 1u : 0u, motion->flags,
                    motion->object_count, motion->frame_count);
            if (motion->data && motion->size>=16u) {
                fprintf(stderr,"Monitor room motion immutable header: slot=%u bytes=%zu tracks=0x%x attributes=0x%x header=",
                    slot,motion->size,motion->tracks_offset,motion->attributes_offset);
                for(unsigned byte=0;byte<16u;++byte) fprintf(stderr,"%02x",motion->data[byte]);
                fputc('\n',stderr);
                if(slot==3u && motion->size>=16u && motion->tracks_offset<=motion->size-16u &&
                    motion->object_count<=(motion->size-16u-motion->tracks_offset)/8u) {
                    const unsigned char *tracks=motion->data+16u+motion->tracks_offset;
                    for(unsigned channel=0;channel<motion->object_count;++channel)
                        fprintf(stderr,"Monitor room motion track: slot=%u channel=%u position_offset=0x%x angle_offset=0x%x scope=resource-only\n",
                            slot,channel,monitor_u32(tracks+channel*8u),monitor_u32(tracks+channel*8u+4u));
                }
            }
        }
    }
        const RecvxRoomMotionBank *bank = room_runtime.motion.room_bank;
        fprintf(stderr, "Monitor room motion work: enemy_banks=%u room_slots=%u loaded=%u capacity=512 host_record_bytes=%zu\n",
                allocated, bank->slot_count, bank->loaded_count, sizeof(RecvxRoomMotionWork));
        for (uint32_t i = 0; i < bank->slot_count; ++i) {
            const RecvxRoomMotionWork *motion = &bank->slots[i];
            if (!motion->data) continue;
            fprintf(stderr, "Monitor room motion clip: slot=%u objects=%u frames=%u flags=0x%02x\n",
                    i, motion->object_count, motion->frame_count, motion->flags);
        }
    }
    {
        /* Node flags are host projection metadata. Source O_WORK is allocated
         * per model by the generated loop, interleaved with model/MASK work. */
        uint32_t *node_flags = room_runtime.object_work_count ? (uint32_t *)bhGetFreeMemory(
            (int)(room_runtime.object_work_count*sizeof(uint32_t)), 32) : NULL;
        if (recvx_room_bind_node_flags(&room_runtime, node_flags, room_runtime.object_work_count,
                                        error, sizeof(error))) {
            fprintf(stderr, "Monitor room node flags failed: %s\n", error);
            return 0;
        }
        if (recvx_room_bind_object_work_published(&room_runtime, &sys->memp,
                                         recvx_arena_available(sys->memp),
                                         monitor_finish_model_step, monitor_finish_mask_step, NULL,
                                         error, sizeof(error)) != RECVX_ROOM_OK) {
            fprintf(stderr, "Monitor room object work failed: %s\n", error);
            return 0;
        }
        size_t entity_pose_count = 0;
        for (uint32_t i = 4; i < room_runtime.object_count; ++i)
            entity_pose_count += room_runtime.objects[i].model_object_count;
        for (uint32_t i = 0; i < room_runtime.item_count; ++i)
            entity_pose_count += room_runtime.items[i].model_object_count;
        RecvxRoomObjectPose *entity_poses = entity_pose_count ? (RecvxRoomObjectPose *)bhGetFreeMemory(
            (int)(entity_pose_count * sizeof(*entity_poses)), 32) : NULL;
        if (recvx_room_bind_entity_poses(&room_runtime, entity_poses, entity_pose_count, error, sizeof(error))) {
            fprintf(stderr, "Monitor object/item pose import failed: %s\n", error);
            return 0;
        }
        if (!monitor_finish_entity_materials(error, sizeof(error))) {
            fprintf(stderr, "Monitor object/item material import failed: %s\n", error);
            return 0;
        }
        fprintf(stderr, "Monitor object/item poses owned: nodes=%zu evaluated=false\n", entity_pose_count);
        RecvxRoomActorState *object_motion = room_runtime.object_count ? (RecvxRoomActorState *)bhGetFreeMemory(
            (int)(room_runtime.object_count * sizeof(*object_motion)), 32) : NULL;
        if (recvx_room_bind_object_motion(&room_runtime, object_motion, room_runtime.object_count)) {
            fprintf(stderr, "Monitor object motion owner allocation failed\n");
            return 0;
        }
        for (uint32_t i = 0; i < room_runtime.enemy_count; ++i) {
            const RecvxRoomEnemyContainer *enemy = &room_runtime.enemy_models[i];
            fprintf(stderr, "Monitor room enemy container: slot=%u id=%u models=%u skin=%u mask=%u objects=%u\n",
                    i, room_runtime.enemies[i].id, enemy->model_count, enemy->skin_count,
                    enemy->mask_count, enemy->object_count);
        }
        fprintf(stderr, "Monitor room object work prepared: count=%u bytes=%zu source_enemy_calculation=complete object_item_evaluation=pending\n",
                room_runtime.object_work_count,
                (size_t)room_runtime.object_work_count * sizeof(RecvxRoomObjectWork));
    }

    /* Source FinishRoom initializes ordinary lights after model work
     * and before creating effects. Derived device selection is not persistent. */
    if (recvx_room_initialize_lights(&room_runtime)) {
        monitor_failure = "bhInitLight room owner required";
        return 0;
    }
    memset(&light_frame, 0, sizeof(light_frame));
    /* Source creates linked effects before destination placement. Borrow the
     * current session player here, preserving the departure root until the
     * later original placement/reset tail changes it. */
    if (!player_host || !player_host->model_count || !player_host->models[0].work ||
        !player_host->models[0].model.object_count) {
        monitor_failure = "FinishRoom effect session player model required";
        return 0;
    }
    room_runtime.player_model_work = player_host->models[0].work;
    room_runtime.player_model_work_count = player_host->models[0].model.object_count;
    room_runtime.player_state.flags = player_action_work.flags;
    if (room_runtime.player_state.matrix[15] == 0.0f &&
        recvx_room_entity_matrix(&room_runtime.player_state, NULL, 0, error, sizeof(error))) {
        monitor_failure = "FinishRoom effect session player root required";
        return 0;
    }
    const int effect_result = recvx_room_bind_effects_published(&room_runtime, &effect_instances, error, sizeof(error));
    if (effect_result) {
        fprintf(stderr, "Monitor boundary=room.finish-effect-table caller=bhFinishRoom room=%d/%d mode=0x%08x "
            "generation=%llu accepted_slots=%u records=%u attempted=%u result=%d reason=%s "
            "partial_writes=retained replay=refused\n", sys->stg_no, sys->rom_no, sys->mn_md,
            (unsigned long long)room_resource_generation, room_runtime.effect_count, room_view.counts[5],
            (unsigned)room_runtime.effects_attempted, effect_result, error);
        return 0;
    }
    {
        unsigned links = 0;
        for (unsigned i = 0; i < room_runtime.effect_count; ++i)
            if (effect_instances.instances[room_runtime.effects[i].slot].flags & 0x80u) ++links;
        fprintf(stderr, "Monitor room effects created: records=%u linked=%u shared_pool=true update/draw=pending\n",
                room_runtime.effect_count, links);
        for (unsigned i = 0; i < room_runtime.effect_count; ++i) {
            const RecvxRoomEffectRecord *record = &room_runtime.effects[i];
            fprintf(stderr, "Monitor room effect identity: record=%u id=%u type=%u parameter=%d texture_stream=%s%u\n",
                    i, (unsigned)record->spawn.id, (unsigned)record->spawn.type,
                    record->parameter,
                    record->texture_stream == UINT32_MAX ? "none/" : "", record->texture_stream);
        }
    }
    fprintf(stderr,
            "Monitor room motion table: offset=0x%08x entries=%u valid=%u zero=%u "
            "room=0x%08x msp=0x%08x lsp=0x%08x\n",
            room_runtime.motion.table_offset, room_runtime.motion.entry_count,
            room_runtime.motion.valid_entries, room_runtime.motion.zero_entries,
            room_runtime.motion.room_offset, room_runtime.motion.msp_offset,
            room_runtime.motion.lsp_offset);
    fprintf(stderr, "Monitor room lights initialized: count=%u first_mode=%u first_ct=%d/%d/%d/%d\n",
            room_runtime.light_count,
            room_runtime.light_count ? room_runtime.lights[0].mode : 0u,
            room_runtime.light_count ? room_runtime.lights[0].ct0 : 0,
            room_runtime.light_count ? room_runtime.lights[0].ct1 : 0,
            room_runtime.light_count ? room_runtime.lights[0].ct2 : 0,
            room_runtime.light_count ? room_runtime.lights[0].ct3 : 0);
    fprintf(stderr,
            "Monitor room state initialized: flags=0x%08x background=0x%08x fog=0x%08x "
            "fog_range=%.3f..%.3f size=%.3f,%.3f,%.3f positions=%u\n",
            room_runtime.state.flags, room_runtime.state.background_color,
            room_runtime.state.fog_color, room_runtime.state.fog_near,
            room_runtime.state.fog_far, room_runtime.state.width,
            room_runtime.state.height, room_runtime.state.depth,
            room_runtime.state.position_count);
    return 1;
}

static int monitor_finish_room_work(void)
{
    if (!room_resource_generation || room_runtime.resource != &room_view ||
        sys->rdtp != room_view.data || room_model_list_generation != room_resource_generation ||
        !sys->txr_n || sys->txr_ct != sys->txr_n ||
        room_main_texture_generation != room_resource_generation ||
        (!room_main_gpu_count && room_view.model.texture_offset != UINT32_MAX) ||
        sys->effect_textures.first_slot || !room_runtime.effect_texture_owner_map_valid ||
        room_runtime.effect_texture_accepted != room_effect_count) {
        monitor_failure = "FinishRoom work requires accepted room texture lists";
        return 0;
    }
    if (room_finish_work_committed == room_resource_generation) return 1;
    if (room_finish_work_attempted) {
        fprintf(stderr,"Monitor boundary=room.finish-work caller=bhFinishRoom generation=%llu attempted=%llu committed=%llu heap=%zu accepted_prefix=retained replay=refused\n",
            (unsigned long long)room_resource_generation,
            (unsigned long long)room_finish_work_attempted,
            (unsigned long long)room_finish_work_committed,recvx_title_state_heap_used());
        monitor_failure = "FinishRoom work prefix retained; room/session retirement required before replay";
        return 0;
    }
    room_finish_work_attempted = room_resource_generation;
    if (!monitor_finish_room_work_apply()) {
        fprintf(stderr,"Monitor boundary=room.finish-work caller=bhFinishRoom generation=%llu heap=%zu accepted_prefix=retained replay=refused\n",
            (unsigned long long)room_resource_generation,recvx_title_state_heap_used());
        if (!monitor_failure) monitor_failure = "FinishRoom motion/model/effect work required";
        return 0;
    }
    room_finish_work_committed = room_resource_generation;
    return 1;
}

/* Validate the actual publication consumed by original mode4 case2. */
static int monitor_room_rdt_registered(int registration_status)
{
    if (registration_status == 3 && (sys->error & 0x1u)) return 1;
    if (registration_status != 1 || !room_resource_generation ||
        !sys->rdtp || sys->rdtp != room_expanded || sys->rdtsz != room_expanded_size ||
        room_view.data != sys->rdtp || room_runtime.resource != &room_view) {
        monitor_failure = "Monitor RDT registration owner required";
        return 0;
    }
    return monitor_room_model_lists_prepare() && monitor_room_effect_lists_publish();
}

static int monitor_restore_door_loading_gate(void)
{
    if (!door_loading_gate.valid || !sys) return 1;
    if (!monitor_door_gpu_retire()) return 0;
    /* bhSetScreenFade only owns callback bit1; keep unrelated consumers. */
    sys->cb_flg = (sys->cb_flg & ~0x2u) | door_loading_gate.fade_callback;
    sys->fade_pbk = door_loading_gate.fade_pbk;
    sys->fade_ct = door_loading_gate.fade_ct;
    sys->fade_hkn = door_loading_gate.fade_hkn;
    sys->fade_an = door_loading_gate.fade_an;
    sys->fade_rn = door_loading_gate.fade_rn;
    sys->fade_gn = door_loading_gate.fade_gn;
    sys->fade_bn = door_loading_gate.fade_bn;
    sys->fade_ao = door_loading_gate.fade_ao;
    sys->fade_ro = door_loading_gate.fade_ro;
    sys->fade_go = door_loading_gate.fade_go;
    sys->fade_bo = door_loading_gate.fade_bo;
    sys->fade_ap = door_loading_gate.fade_ap;
    sys->fade_rp = door_loading_gate.fade_rp;
    sys->fade_gp = door_loading_gate.fade_gp;
    sys->fade_bp = door_loading_gate.fade_bp;
    monitor_door_pending_destroy();
    recvx_game_sound_discard_door(door_sound_stage);
    door_sound_stage = NULL;
    recvx_door_resource_destroy(door_resource);
    door_resource = door_previous_resource;
    door_procedures = door_previous_procedures;
    door_frame_valid=door_cinematic_complete=0;
    door_previous_resource = NULL;
    memset(&door_previous_procedures, 0, sizeof(door_previous_procedures));
    return 1;
}

static int32_t monitor_story_costume(unsigned player)
{
    /* The archive ships only Claire's second costume. A scripted change
     * can visit another profile before returning to Claire. */
    if (player != 0u) return sys->costume == 1 ? 0 : sys->costume;
    if (title_return_owner.active) return 0;
    if (sys->gm_mode == 3) return sys->costume;
    return claire_costume_override >= 0 ? claire_costume_override : sys->costume;
}

static int32_t monitor_player_costume(RecvxPlayerAppearance appearance)
{
    return recvx_player_appearance_costume(appearance, monitor_story_costume((unsigned char)sys->ply_id));
}

static size_t monitor_player_pack_size(unsigned player, unsigned costume);

static int monitor_install_claire_eggs(RecvxPlayerResource *alternate, unsigned profile, char *error, size_t error_size)
{
    RecvxRange archive_range, entry;
    RecvxAfs archive;
    if (!source || !recvx_disc_find(source, "SYSTEM.AFS", &archive_range) ||
        !recvx_afs_open(source, archive_range, &archive) ||
        !recvx_afs_entry(source, &archive, 10u, &entry) ||
        entry.size != monitor_player_pack_size(0u, 0u))
        return RECVX_ROOM_REQUIRED;
    const size_t size = (size_t)entry.size;
    unsigned char *data = malloc(size);
    if (!data) return RECVX_ROOM_REQUIRED;
    RecvxPlayerResource *donor = NULL;
    int result = recvx_disc_read(source, entry, 0, data, size) ?
        recvx_player_resource_create(data, size, &donor, error, error_size) : RECVX_ROOM_REQUIRED;
    free(data);
    if (!result) result = recvx_player_resource_install_claire_eggs(alternate, donor, profile);
    recvx_player_resource_destroy(donor);
    return result;
}

static int monitor_load_appearance_model(RecvxPlayerResource *staged,
    RecvxPlayerAppearance appearance, char *error, size_t error_size)
{
    static const struct {
        unsigned stage, room, record, id, joints;
    } models[] = {
        [RECVX_PLAYER_APPEARANCE_ALEXIA_FIRST_FORM] = {5, 82, 1, 12, 22},
        [RECVX_PLAYER_APPEARANCE_RODRIGO] = {0, 0, 1, 98, 27},
        [RECVX_PLAYER_APPEARANCE_ALFRED] = {1, 2, 1, 94, 27},
        [RECVX_PLAYER_APPEARANCE_ALEXIA_DRESS] = {9, 15, 2, 95, 27},
        [RECVX_PLAYER_APPEARANCE_ZOMBIE_PRISONER] = {5, 52, 0, 1, 18},
        [RECVX_PLAYER_APPEARANCE_ZOMBIE_02] = {0, 3, 3, 1, 18},
        [RECVX_PLAYER_APPEARANCE_ZOMBIE_04] = {6, 1, 2, 1, 18},
        [RECVX_PLAYER_APPEARANCE_ZOMBIE_06] = {5, 52, 3, 1, 18},
        [RECVX_PLAYER_APPEARANCE_ZOMBIE_09] = {0, 2, 0, 1, 18},
        [RECVX_PLAYER_APPEARANCE_ZOMBIE_31] = {5, 52, 1, 1, 18},
        [RECVX_PLAYER_APPEARANCE_ZOMBIE_32] = {0, 2, 3, 1, 18},
        [RECVX_PLAYER_APPEARANCE_ZOMBIE_35] = {6, 1, 3, 1, 18},
        [RECVX_PLAYER_APPEARANCE_ZOMBIE_36] = {6, 1, 0, 1, 18},
        [RECVX_PLAYER_APPEARANCE_ZOMBIE_01] = {0, 15, 0, 1, 18},
        [RECVX_PLAYER_APPEARANCE_ZOMBIE_03] = {1, 7, 1, 1, 18},
        [RECVX_PLAYER_APPEARANCE_ZOMBIE_05] = {3, 20, 0, 1, 18},
        [RECVX_PLAYER_APPEARANCE_ZOMBIE_07] = {3, 20, 2, 1, 18},
        [RECVX_PLAYER_APPEARANCE_ZOMBIE_08] = {1, 10, 2, 1, 18},
        [RECVX_PLAYER_APPEARANCE_ZOMBIE_10] = {3, 6, 0, 1, 18},
        [RECVX_PLAYER_APPEARANCE_ZOMBIE_21] = {9, 31, 1, 1, 18},
        [RECVX_PLAYER_APPEARANCE_ZOMBIE_33] = {5, 68, 0, 1, 18},
        [RECVX_PLAYER_APPEARANCE_ZOMBIE_34] = {9, 31, 0, 1, 18},
        [RECVX_PLAYER_APPEARANCE_ZOMBIE_37] = {9, 19, 1, 1, 18},
        [RECVX_PLAYER_APPEARANCE_ZOMBIE_38] = {9, 12, 0, 1, 18},
        [RECVX_PLAYER_APPEARANCE_ZOMBIE_39] = {3, 14, 7, 1, 18},
        [RECVX_PLAYER_APPEARANCE_ZOMBIE_40] = {5, 70, 0, 1, 18},
        [RECVX_PLAYER_APPEARANCE_ZOMBIE_41] = {8, 0, 3, 1, 18},
        [RECVX_PLAYER_APPEARANCE_ZOMBIE_42] = {5, 62, 1, 1, 18},
        [RECVX_PLAYER_APPEARANCE_ZOMBIE_ANATOMIST] = {0, 11, 4, 26, 20},
        [RECVX_PLAYER_APPEARANCE_ZOMBIE_SCRIPTED_PRISONER] = {3, 0, 2, 51, 18},
        [RECVX_PLAYER_APPEARANCE_CLAIRE] = {3, 15, 0, 91, 27},
        [RECVX_PLAYER_APPEARANCE_CHRIS] = {9, 18, 2, 92, 27},
        [RECVX_PLAYER_APPEARANCE_STEVE] = {0, 4, 0, 93, 27},
        [RECVX_PLAYER_APPEARANCE_WESKER] = {9, 36, 2, 97, 27}
    };
    const unsigned model = (unsigned)appearance;
    const int overlay = recvx_player_appearance_overlay(appearance);
    /* No authored racing double. Share SYSTEM model zero and its textures.
     * A failed read or malformed known donor must still reject the staging. */
    if (appearance == RECVX_PLAYER_APPEARANCE_CLAIRE_RACING) return RECVX_ROOM_OK;
    unsigned index, compressed_size;
    const char *name = NULL;
    unsigned char *expanded = NULL;
    size_t size = 0;
    if (!model || model >= sizeof(models) / sizeof(models[0]) ||
        !recvx_room_catalog_find(models[model].stage, models[model].room, 0u, &index, &name) ||
        !recvx_room_prefetch_read(room_prefetch, index, &expanded, &size, &compressed_size, error, error_size))
        return RECVX_ROOM_REQUIRED;
    const int result = recvx_player_resource_install_appearance(staged, expanded, size,
        models[model].record, models[model].id, models[model].joints, error, error_size);
    if (result) recvx_expand_free(expanded);
    else if (!overlay) {
        staged->cinematic_data = staged->appearance_data;
        staged->appearance_data = NULL;
        staged->appearance_skinned_hands = 0;
    }
    if (!result) fprintf(stderr, "Monitor player appearance prepared: model=%u source=%s entry=%u record=%u textures=%u\n",
        model, name, index, models[model].record, staged->appearance.texture_count);
    return result;
}

static int monitor_install_player_appearance(RecvxPlayerResource *staged,
    RecvxPlayerAppearance appearance, unsigned story, char *error, size_t error_size)
{
    const unsigned model = (unsigned)appearance;
    const int overlay = recvx_player_appearance_overlay(appearance);
    if (story >= 4u || model >= RECVX_PLAYER_APPEARANCE_COUNT) return RECVX_ROOM_BAD_ARGUMENT;
    staged->cinematic_story = 0;
    if (appearance == RECVX_PLAYER_APPEARANCE_ORIGINAL ||
        (!overlay && appearance != RECVX_PLAYER_APPEARANCE_CLAIRE_RACING &&
            recvx_player_appearance_profile(appearance, story) == story))
        return RECVX_ROOM_OK;
    staged->cinematic_story = (uint8_t)(story + 1u);
    return monitor_load_appearance_model(staged, appearance, error, error_size);
}

/* Both cold and live installs publish base textures followed by the optional
 * appearance. The backend stages the whole group before replacing any slots. */
static int monitor_collect_player_textures(const RecvxPlayerResource *resource,
    const RecvxModelTexture **textures, unsigned *published_count)
{
    unsigned count = 0;
    if (!model_textures_publish) return RECVX_ROOM_REQUIRED;
    for (unsigned i = 0; i < resource->model_count; ++i) {
        const RecvxPlayerModel *model = &resource->models[i];
        if (model->texture_count > RECVX_MONITOR_PLAYER_TEXTURE_COUNT - count) return RECVX_ROOM_BAD_MODEL;
        for (unsigned t = 0; t < model->texture_count; ++t)
            textures[count++] = &model->textures[t];
    }
    if (count != resource->texture_count || resource->appearance.texture_count > RECVX_MONITOR_PLAYER_TEXTURE_COUNT - count)
        return RECVX_ROOM_BAD_MODEL;
    for (unsigned t = 0; t < resource->appearance.texture_count; ++t)
        textures[count++] = &resource->appearance.textures[t];
    *published_count = count;
    return RECVX_ROOM_OK;
}

static int monitor_publish_player_model_textures(const RecvxPlayerResource *resource,
    unsigned *published_count)
{
    const RecvxModelTexture *textures[RECVX_MONITOR_PLAYER_TEXTURE_COUNT];
    unsigned count = 0;
    const int result = monitor_collect_player_textures(resource, textures, &count);
    if (result) return result;
    if (model_textures_publish(model_textures_context, 0, textures, count))
        return RECVX_ROOM_REQUIRED;
    *published_count = count;
    return RECVX_ROOM_OK;
}

/* Stack-local model/work stage. The original hand clocks, flags, parent
 * identities and texture ownership are borrowed only for this calculation. */
typedef struct MonitorAppearanceHands {
    RecvxWeaponHand hands[2];
    RecvxRoomObjectWork work[2][256];
    float matrices[2][16];
} MonitorAppearanceHands;

static int monitor_stage_appearance_hands(RecvxPlayerResource *staged,
    MonitorAppearanceHands *out, char *error, size_t error_size)
{
    if (!player_weapons.initialized ||
        room_runtime.player_model_work != player_host->models[0].work) return RECVX_ROOM_OK;
    if (player_weapons.control_failed) return RECVX_ROOM_REQUIRED;
    RecvxPlayerWeaponState preview = {0};
    preview.resource = player_weapons.resource;
    preview.initialized = 1;
    for (unsigned i = 0; i < 2u; ++i) {
        const RecvxPlayerWeaponObject *live = &player_weapons.hands[i];
        if ((live->flags & 0x81u) != 0x81u || live->enemy_room || live->object_room) continue;
        if (live->player != player_host || !live->hand || !live->hand->work ||
            !live->hand->model.object_count || live->hand->model.object_count > 256u)
            return RECVX_ROOM_REQUIRED;
        out->hands[i] = *live->hand;
        out->hands[i].work = out->work[i];
        memcpy(out->hands[i].work, live->hand->work,
            live->hand->model.object_count * sizeof(*live->hand->work));
        preview.hands[i] = *live;
        preview.hands[i].player = staged;
        preview.hands[i].hand = &out->hands[i];
        const int result = recvx_player_weapon_model(&preview, i, &room_runtime, error, error_size);
        if (result) return result;
        memcpy(out->matrices[i], preview.hands[i].matrix, sizeof(out->matrices[i]));
    }
    return RECVX_ROOM_OK;
}

/* Body and room setup bind both views. A live weapon install only extends
 * the saved player table when an enemy or room has borrowed mnwP. */
static void monitor_bind_player_resume_bank(const RecvxRoomMotionBank *bank)
{
    player_actor.previous_motion_bank = bank;
    if (event_runtime.player_actor == &player_actor)
        event_runtime.player_motion_bank = bank;
}

static void monitor_bind_player_motion_bank(const RecvxRoomMotionBank *bank)
{
    player_actor.motion_bank = bank;
    monitor_bind_player_resume_bank(bank);
}

/* Never modify ADXF arena input, its recorded hash, or an installed body. */
static int monitor_create_body(unsigned entry, const unsigned char *data, size_t size,
    RecvxPlayerResource **output, char *error, size_t error_size)
{
    if (entry != 12u || !recvx_dc_steve_enabled() || !data || size < 16u || size > 16u * 1024u * 1024u)
        return recvx_player_resource_create(data, size, output, error, error_size);
    unsigned char *copy = malloc(size);
    if (!copy) return RECVX_ROOM_REQUIRED;
    memcpy(copy, data, size);
    const int result = recvx_dc_player(entry, copy, size) ?
        recvx_player_resource_create(copy, size, output, error, error_size) : RECVX_ROOM_REQUIRED;
    free(copy);
    return result;
}

#include "player_live_profile.inc"

/* Detached donors use the original SYSTEM rig and the same checked RDX
 * install as a player swap. No equipment, audio or player publication. */
int recvx_monitor_create_npc_appearance(RecvxPlayerAppearance appearance,
    RecvxPlayerResource **output, char *error, size_t error_size)
{
    if (!output || *output || appearance <= RECVX_PLAYER_APPEARANCE_ORIGINAL ||
        appearance >= RECVX_PLAYER_APPEARANCE_COUNT) return RECVX_ROOM_BAD_ARGUMENT;
    RecvxRange range;
    RecvxAfs archive;
    if (!source || !recvx_disc_find(source, "SYSTEM.AFS", &range) ||
        !recvx_afs_open(source, range, &archive)) return RECVX_ROOM_REQUIRED;
    const unsigned profile = recvx_player_appearance_profile(appearance, 0u);
    const unsigned costume = (unsigned)recvx_player_appearance_costume(appearance, 0);
    const size_t bytes = monitor_player_pack_size(profile, costume);
    if (!bytes) return RECVX_ROOM_BAD_MODEL;
    RecvxPlayerResource *body = NULL;
    int result = monitor_live_player_pack(&archive, 10u + profile + 4u * costume,
        bytes, &body, NULL, error, error_size);
    if (!result) result = monitor_load_appearance_model(body, appearance, error, error_size);
    if (result) recvx_player_resource_destroy(body);
    else *output = body;
    return result;
}

RecvxStoryNpc recvx_monitor_story_npc(unsigned actor_id)
{
    if (!sys || !player_host || !player_read_owner.installed || merc_title_session ||
        (unsigned)sys->gm_mode >= 3u) return RECVX_NPC_COUNT;
    if (recvx_monitor_cinematic_player(actor_id, NULL, NULL)) return RECVX_NPC_COUNT;
    return recvx_story_npc(actor_id, player_read_owner.story_player);
}

int recvx_monitor_apply_player_appearance(RecvxPlayerAppearance appearance,
    char *error, size_t error_size)
{
    static struct {
        int valid;
        RecvxPlayerAppearance requested, current;
        uint64_t room_generation, frame_generation, player_generation, revision;
        unsigned phase, stage, room, room_case, player, read_player, read_selector;
        unsigned read_entry, read_attempted, read_complete, read_installed;
        int32_t read_costume;
        unsigned last_tick, ticks_since_log, last_logged_gate;
        int tick_valid;
    } waiting;
    if (error && error_size) error[0] = 0;
    if ((unsigned)appearance >= RECVX_PLAYER_APPEARANCE_COUNT) {
        waiting.valid = 0;
        if (error && error_size) snprintf(error, error_size, "invalid player appearance");
        return RECVX_ROOM_BAD_ARGUMENT;
    }
    if (appearance == player_appearance) {
        waiting.valid = 0;
        return RECVX_ROOM_OK;
    }
    if (!player_host) {
        waiting.valid = 0;
        if (player_read_owner.attempted || startup_read_handle || player_read_handle ||
            (startup_owner.begun && !startup_owner.initialized)) return RECVX_PLAYER_APPEARANCE_WAITING;
        player_appearance = appearance;
        return RECVX_ROOM_OK;
    }
    const unsigned next_profile = sys ?
        recvx_player_appearance_profile(appearance, (unsigned char)sys->ply_id) : UINT_MAX;
    const unsigned next_costume = sys ? (unsigned)monitor_player_costume(appearance) : UINT_MAX;
    /* Compare the installed pack too. Event costume writes can precede the
     * corresponding body read, so the two selections alone may agree. */
    const int change_profile = sys && (next_profile != monitor_player_profile() ||
        next_costume != (unsigned)monitor_player_costume(player_appearance) ||
        player_host->size != monitor_player_pack_size(next_profile, next_costume));
    /* Keep a loading or frozen room on the resource revision it already owns.
     * The next normal scan can derive all model, effect and mirror packets
     * from one appearance. The Game prefix may also be waiting on an item box. */
    unsigned blocked_gate = 0u;
    if (!sys) blocked_gate = 1u;
    else if (!player_gpu_count) blocked_gate = 2u;
    else if (!recvx_monitor_room_frame_ready()) blocked_gate = 3u;
    else if (effect_frame_attempt) blocked_gate = 4u;
    else if (!(sys->tk_flg & 0x80u)) blocked_gate = 5u;
    else if (sys->ts_flg & 0x80u) blocked_gate = 6u;
    else if (door_room_load_pending) blocked_gate = 7u;
    else if (sys->cb_flg & 0x81u) blocked_gate = 8u;
    else if (retry_loading) blocked_gate = 9u;
    else if (item_box_resume.active) blocked_gate = 10u;
    else if (inventory_active) blocked_gate = 11u;
    else if (recvx_monitor_typewriter_menu()) blocked_gate = 12u;
    else if (!(sys->sp_flg & 1u)) blocked_gate = 13u;
    else if (!player_host || !room_runtime.player_placement.valid || !(sys->pt_flg&1u) ||
             (player_stflg&0x01000000u) ||
             (room_runtime.player_state.model_flags&1u)) blocked_gate = 14u;
    else if (room_runtime.player_model_work != player_host->models[0].work) blocked_gate = 15u;
    else if (change_profile) {
        const int sound = recvx_monitor_sound_bank_pending();
        const int transport = recvx_game_sound_bank_pending();
        if (queued_weapon_failure || player_weapons.control_failed || player_read_owner.failure ||
            sound < 0 || transport < 0 || game_sound_context.source_sound_failed) {
            waiting.valid = 0;
            if (error && error_size) snprintf(error, error_size, "retained equipment or audio failure");
            return RECVX_ROOM_REQUIRED;
        }
        if (room_runtime.event_camera_active || !recvx_player_control_gate(sys->sp_flg, player_stflg) ||
            player_actor.mode[0] != 1u || player_actor.mode[1] || player_actor.mode[2] > 13u ||
            player_actor.model_number || player_action_work.stair_pending || player_action_work.door_pending ||
            (event_runtime.player_sleep_count && *event_runtime.player_sleep_count) ||
            monitor_live_action_pending(next_profile)) blocked_gate = 16u;
        else if (!player_weapons.initialized || player_actor.motion_bank != &player_weapons.motion ||
            queued_weapon_handle || queued_weapon_data || queued_weapon_host || player_read_handle ||
            !player_read_owner.installed || monitor_pending_word() || sys->mn_setct || sys->mn_md) blocked_gate = 17u;
        else if (sound || transport || sys->sdm_mode || (sys->sdm_flg & 1u)) blocked_gate = 18u;
        else if (player_hair.enemy_room && (player_hair.flags & 0x80u)) blocked_gate = 19u;
        for (unsigned i = 0; !blocked_gate && i < 2u; ++i) {
            const RecvxPlayerWeaponObject *hand = &player_weapons.hands[i];
            if ((hand->enemy_room || hand->object_room) && (hand->flags & 0x80u)) blocked_gate = 19u;
        }
        if (!blocked_gate) {
            const int ready = recvx_room_actor_graph_player_swap_ready(&room_runtime, player_host);
            if (ready < 0) {
                waiting.valid = 0;
                if (error && error_size) snprintf(error, error_size, "invalid player graph owner");
                return RECVX_ROOM_REQUIRED;
            }
            if (!ready) blocked_gate = 20u;
        }
    }
    if (blocked_gate) {
        static const char *const reasons[] = {
            "system-state", "player-textures", "room-frame", "effect-frame",
            "game-tick", "loading-task", "room-load", "callback",
            "retry-load", "item-box", "inventory", "typewriter-menu",
            "player-task", "player-body", "player-model-owner", "player-action",
            "player-transport", "player-sound", "equipment-link", "player-graph"
        };
        const unsigned stage = sys ? (unsigned)(uint8_t)sys->stg_no : UINT_MAX;
        const unsigned room = sys ? (unsigned)(uint8_t)sys->rom_no : UINT_MAX;
        const unsigned room_case = sys ? (unsigned)(uint8_t)sys->rcase : UINT_MAX;
        const unsigned player = sys ? (unsigned)(uint8_t)sys->ply_id : UINT_MAX;
        const unsigned tick = sys ? (unsigned)sys->eor_ct : UINT_MAX;
        const int have_tick = sys != NULL;
        const int key_changed = !waiting.valid || waiting.requested != appearance ||
            waiting.current != player_appearance || waiting.revision != player_appearance_revision ||
            waiting.room_generation != room_resource_generation ||
            waiting.frame_generation != room_frame_generation || waiting.phase != monitor_phase ||
            waiting.stage != stage || waiting.room != room || waiting.room_case != room_case ||
            waiting.player != player || waiting.player_generation != player_read_owner.generation ||
            waiting.read_player != player_read_owner.player ||
            waiting.read_costume != player_read_owner.costume ||
            waiting.read_selector != player_read_owner.selector ||
            waiting.read_entry != player_read_owner.entry ||
            waiting.read_attempted != player_read_owner.attempted ||
            waiting.read_complete != player_read_owner.complete ||
            waiting.read_installed != player_read_owner.installed;
        int report = key_changed;
        if (key_changed) {
            waiting.valid = 1;
            waiting.requested = appearance;
            waiting.current = player_appearance;
            waiting.revision = player_appearance_revision;
            waiting.room_generation = room_resource_generation;
            waiting.frame_generation = room_frame_generation;
            waiting.player_generation = player_read_owner.generation;
            waiting.phase = monitor_phase;
            waiting.stage = stage;
            waiting.room = room;
            waiting.room_case = room_case;
            waiting.player = player;
            waiting.read_player = player_read_owner.player;
            waiting.read_costume = player_read_owner.costume;
            waiting.read_selector = player_read_owner.selector;
            waiting.read_entry = player_read_owner.entry;
            waiting.read_attempted = player_read_owner.attempted;
            waiting.read_complete = player_read_owner.complete;
            waiting.read_installed = player_read_owner.installed;
            waiting.last_tick = tick;
            waiting.tick_valid = have_tick;
            waiting.ticks_since_log = 0u;
            waiting.last_logged_gate = 0u;
        } else if (have_tick && (!waiting.tick_valid || waiting.last_tick != tick)) {
            waiting.last_tick = tick;
            waiting.tick_valid = 1;
            if (waiting.ticks_since_log < UINT_MAX) ++waiting.ticks_since_log;
        }
        if (!report && blocked_gate != waiting.last_logged_gate &&
            waiting.ticks_since_log >= 30u) report = 1;
        if (!report && blocked_gate == waiting.last_logged_gate &&
            waiting.ticks_since_log >= 90u) report = 1;
        if (report) {
            fprintf(stderr, "Monitor player appearance waiting: requested=%s current=%s "
                "revision=%llu gate=%s room=%u/%u/%u phase=%u generation=%llu frame_generation=%llu "
                "player_generation=%llu player=%u player_read=%u/%d/%u/%u/%u/%u/%u tick=%u\n",
                recvx_player_appearance_name(appearance), recvx_player_appearance_name(player_appearance),
                (unsigned long long)player_appearance_revision, reasons[blocked_gate - 1u],
                stage, room, room_case, monitor_phase, (unsigned long long)room_resource_generation,
                (unsigned long long)room_frame_generation,
                (unsigned long long)player_read_owner.generation, player,
                player_read_owner.player, (int)player_read_owner.costume, player_read_owner.selector,
                player_read_owner.entry, player_read_owner.attempted, player_read_owner.complete,
                player_read_owner.installed, tick);
            waiting.last_logged_gate = blocked_gate;
            waiting.ticks_since_log = 0u;
        }
        return RECVX_PLAYER_APPEARANCE_WAITING;
    }
    waiting.valid = 0;
    if (player_appearance_revision == UINT64_MAX) {
        if (error && error_size) snprintf(error, error_size, "player appearance revision exhausted");
        return RECVX_ROOM_REQUIRED;
    }

    if (change_profile)
        return monitor_apply_live_profile(appearance, next_profile, next_costume, error, error_size);

    RecvxPlayerResource staged = *player_host;
    memset(&staged.appearance, 0, sizeof(staged.appearance));
    staged.appearance_data = NULL;
    staged.cinematic_data = NULL;
    staged.cinematic_face = NULL;
    staged.appearance_skinned_hands = 0;
    MonitorAppearanceHands hands = {0};
    unsigned count = 0;
    const char *reason = "player appearance resource unavailable";
    int result = monitor_install_player_appearance(&staged, appearance,
        (unsigned char)sys->ply_id, error, error_size);
    if (result) goto done;

    if (staged.appearance_data) {
        RecvxRoomObjectPose pose[RECVX_PLAYER_APPEARANCE_JOINTS];
        RecvxRoomObjectWork work[RECVX_PLAYER_APPEARANCE_JOINTS];
        reason = "player appearance pose could not be projected";
        result = recvx_player_appearance_pose(&staged, pose, work);
        if (result) goto done;
    }
    reason = "player equipment pose could not be projected";
    result = monitor_stage_appearance_hands(&staged, &hands, error, error_size);
    if (result) goto done;

    reason = "player appearance texture upload failed";
    result = monitor_publish_player_model_textures(&staged, &count);
    if (result) goto done;

    /* There are no fallible services after the GPU acceptance. Keep the
     * original resource pointer and every ordinary body and equipment owner. */
    recvx_player_resource_clear_appearance(player_host);
    player_host->appearance = staged.appearance;
    player_host->appearance_data = staged.appearance_data;
    player_host->cinematic_data = staged.cinematic_data;
    player_host->cinematic_face = staged.cinematic_face;
    player_host->cinematic_story = staged.cinematic_story;
    player_host->appearance_skinned_hands = staged.appearance_skinned_hands;
    memcpy(player_host->appearance_bone_offsets, staged.appearance_bone_offsets,
        sizeof(player_host->appearance_bone_offsets));
    memcpy(player_host->appearance_source_nodes, staged.appearance_source_nodes,
        sizeof(player_host->appearance_source_nodes));
    memcpy(player_host->appearance_target_nodes, staged.appearance_target_nodes,
        sizeof(player_host->appearance_target_nodes));
    memcpy(player_host->appearance_parents, staged.appearance_parents,
        sizeof(player_host->appearance_parents));
    for (unsigned i = 0; i < 2u; ++i) {
        if (!hands.hands[i].work) continue;
        RecvxPlayerWeaponObject *live = &player_weapons.hands[i];
        memcpy(live->matrix, hands.matrices[i], sizeof(live->matrix));
        memcpy(live->hand->work, hands.hands[i].work,
            live->hand->model.object_count * sizeof(*live->hand->work));
    }
    player_gpu_count = count;
    player_appearance = appearance;
    ++player_appearance_revision;
    if(room_actor_graph_active) {
        room_actor_graph_active->source.aim_primary=(RecvxActorSourceRef){0};
        room_actor_graph_active->source.aim_secondary=(RecvxActorSourceRef){0};
    }
    player_action_work.pickup_generation=0;
    fprintf(stderr, "Monitor player appearance applied: model=%u revision=%llu textures=%u\n",
        (unsigned)appearance, (unsigned long long)player_appearance_revision, count);
    return RECVX_ROOM_OK;
done:
    recvx_player_resource_clear_appearance(&staged);
    if (error && error_size && !error[0]) snprintf(error, error_size, "%s", reason);
    return result;
}

uint64_t recvx_monitor_player_appearance_revision(void)
{
    return player_appearance_revision;
}

static int monitor_parse_player_data(void)
{
    RecvxPlayerResource *staged = NULL;
    char error[192] = {0};
    const int result = monitor_create_body(player_read_entry, player_data, player_data_size,
        &staged, error, sizeof(error));
    if (result)
    {
        fprintf(stderr, "Monitor player CPU resource rejected: status=%d reason=%s\n", result, error);
        return 0;
    }
    if ((player_read_owner.costume == 1 ||
            (player_read_owner.story_player == 0u && player_read_owner.player != 0u)) &&
        monitor_install_claire_eggs(staged, player_read_owner.player, error, sizeof(error))) {
        recvx_player_resource_destroy(staged);
        fprintf(stderr, "Monitor campaign egg resources rejected: %s\n", error);
        return 0;
    }
    if (monitor_install_player_appearance(staged, player_appearance,
            player_read_owner.story_player, error, sizeof(error))) {
        recvx_player_resource_destroy(staged);
        monitor_failure = "player appearance model or texture preparation required";
        fprintf(stderr, "Native boundary failure: boundary=player.appearance.asset caller=bhReadPlayerData reason=%s\n",
            error[0] ? error : "appearance RDX resource unavailable");
        return 0;
    }
    RecvxPlayerHairObject staged_hair = {0};
    /* Initial entry stages hair with the resource. A player-change read has
     * no controller before reset; defer its original installation to that
     * reached source point instead of initializing the same owner twice. */
    const unsigned profile = monitor_player_profile();
    if (!player_change_generation && (profile == 0u || profile == 3u) &&
        recvx_player_hair_install(staged, profile, &staged_hair)) {
        recvx_player_resource_destroy(staged);
        monitor_failure = "player head attachment installation required";
        return 0;
    }
    unsigned count = 0;
    if (monitor_publish_player_model_textures(staged, &count))
    {
        recvx_player_resource_destroy(staged);
        fprintf(stderr, "Monitor player GPU texture batch failed; old state preserved\n");
        return 0;
    }
    room_runtime.player_model_work = NULL; room_runtime.player_model_work_count = 0;
    recvx_player_resource_destroy(player_host);
    player_host = staged;
    player_hair = staged_hair;
    if (!player_change_generation) {
        memset(&player_actor, 0, sizeof(player_actor));
        player_actor.motion_number = 42;
        player_actor.frame = 0;
        player_actor.interpolation_rate = 0;
        player_actor.interpolation_count = 0;
    }
    monitor_bind_player_motion_bank(&staged->motion);
    player_gpu_count = count;
    player_model_block_size = staged->model_bytes;
    player_motion_block_size = staged->motion_bytes;
    player_object_block_size = staged->auxiliary_bytes;
    /* Publish the accepted install receipts before any later borrow refusal. */
    if(enemy_work_owner && recvx_room_actor_graph_player_texture_bind(enemy_work_owner,player_host,1)) {
        monitor_failure="player install texture identity required; accepted GPU/CPU prefix retained";return 0;
    }
    fprintf(stderr,
            "Monitor player data parsed: model_block=%u model_entries=%u skin_entries=%u "
            "motion_block=%u object_block=%u object_offset=%u\n",
            staged->model_bytes, staged->model_count, staged->skin_count,
            staged->motion_bytes, staged->auxiliary_bytes, staged->auxiliary_offset);
    fprintf(stderr,
            "Monitor player CPU resource converted: nodes=%u skin_vertices=%u "
            "motion_slots=%u loaded=%u textures=decoded player_install=pending\n",
            staged->node_count, staged->vertex_count, staged->motion.slot_count,
            staged->motion.loaded_count);
    fprintf(stderr, "Monitor player GPU textures registered: count=%u rgba=%zu batch=atomic\n",
        count, staged->rgba_bytes);
    return 1;
}

static int monitor_player_read_reject(const char *reason)
{
    if (!player_read_owner.failure) {
        player_read_owner.failure = reason ? reason : "Monitor player read prefix required";
        fprintf(stderr,"Monitor boundary=monitor.player-read.source caller=bhSysCallMonitor.case6/7 "
            "mode=0x%08x room=%d/%d generation=%llu entry=%u player=%u costume=%d "
            "attempted=%u complete=%u installed=%u task=%d pc=0x%x disc=%p "
            "partial_writes=retained replay=refused reason=%s\n",
            sys ? sys->mn_md : 0u,sys ? sys->stg_no : -1,sys ? sys->rom_no : -1,
            (unsigned long long)player_read_owner.generation,player_read_owner.entry,
            player_read_owner.player,player_read_owner.costume,player_read_owner.attempted,
            player_read_owner.complete,player_read_owner.installed,event_runtime.task,event_runtime.pc,
            (void *)player_read_owner.disc,player_read_owner.failure);
    }
    monitor_failure = player_read_owner.failure;
    return 0;
}
static int monitor_player_read_matches(void)
{
    if (player_read_owner.failure)
        return monitor_player_read_reject(player_read_owner.failure);
    /* Finished resource owns a copy; the raw arena prefix remains allocated.
     * Ordinary room/generation changes no longer own this startup transport. */
    if (!player_read_owner.attempted || player_read_owner.installed) return 1;
    if (!sys || !source || player_read_owner.disc != source ||
        player_read_owner.generation != room_resource_generation ||
        player_read_owner.story_player != (unsigned char)sys->ply_id ||
        player_read_owner.player != monitor_player_profile() ||
        player_read_owner.costume != monitor_player_costume(player_appearance) ||
        player_read_owner.selector != (sys->ss_flg & 1u) ||
        player_read_entry != player_read_owner.entry)
        return monitor_player_read_reject("Monitor player read identity changed");
    return 1;
}
static size_t monitor_player_pack_size(unsigned player, unsigned costume)
{
    /* PS2 SYSTEM.AFS body extents in both regions. Entries 15-17 are dummy data. */
    static const size_t logical_sizes[] = {1294440u, 1058632u, 999496u, 1134056u, 1249352u};
    if (player >= 4u || costume > 1u || (costume && player != 0u))
        return 0;
    return logical_sizes[player + costume * 4u];
}

static size_t monitor_player_read_entry(unsigned *index)
{
    const unsigned player = monitor_player_profile();
    const unsigned costume = sys ? (unsigned)monitor_player_costume(player_appearance) : 0u;
    const size_t logical = monitor_player_pack_size(player, costume);
    if (!logical) {
        monitor_failure = "Monitor player profile/costume resource unsupported";
        return 0;
    }
    *index = 10u + player + costume * 4u;
    return logical;
}
static size_t monitor_player_read_size(void)
{
    RecvxRange archive_range, entry;
    RecvxAfs archive;
    unsigned index;
    if (!monitor_player_read_matches()) return 0;
    const size_t logical = monitor_player_read_entry(&index);
    if (!logical) return 0;
    if (player_read_owner.attempted || !source ||
        !recvx_disc_find(source, "SYSTEM.AFS", &archive_range) ||
        !recvx_afs_open(source, archive_range, &archive) ||
        !recvx_afs_entry(source, &archive, index, &entry) || entry.size != logical) {
        monitor_failure = "Monitor player resource missing/unsupported size or replay";
        return 0;
    }
    return (size_t)entry.size;
}
static int monitor_player_read_submit(void)
{
    RecvxRange archive_range, entry;
    RecvxAfs archive;
    unsigned index;
    if (!monitor_player_read_matches()) return 0;
    if (player_read_owner.attempted || player_data || player_read_handle ||
        startup_read_handle || queued_weapon_handle || GetReadFileStatus() != 0)
        return monitor_player_read_reject("Monitor player read owner busy or replayed");
    const size_t logical = monitor_player_read_entry(&index);
    if (!logical || !source ||
        !recvx_disc_find(source, "SYSTEM.AFS", &archive_range) ||
        !recvx_afs_open(source, archive_range, &archive) ||
        !recvx_afs_entry(source, &archive, index, &entry) || entry.size != logical)
        return monitor_player_read_reject("Monitor player read resource identity/extent required");
    player_read_owner.disc = source;
    player_read_owner.range = entry;
    player_read_owner.generation = room_resource_generation;
    player_read_owner.entry = player_read_entry = index;
    player_read_owner.story_player = (unsigned char)sys->ply_id;
    player_read_owner.story_costume = monitor_story_costume(player_read_owner.story_player);
    player_read_owner.player = monitor_player_profile();
    player_read_owner.costume = monitor_player_costume(player_appearance);
    player_read_owner.selector = sys->ss_flg & 1u;
    player_read_owner.attempted = 1;
    player_read_handle = ADXF_OpenRange(entry);
    if (!player_read_handle)
        return monitor_player_read_reject("Monitor player ADXF open");
    const int sectors = ADXF_GetFsizeSct(player_read_handle);
    const size_t bytes = sectors > 0 ? (size_t)sectors * 2048u : 0;
    if (!bytes || bytes > INT_MAX || bytes < entry.size)
        return monitor_player_read_reject("Monitor player sector span malformed");
    player_data = bhGetFreeMemory((int)bytes, 32);
    player_data_size = (unsigned)entry.size;
    if (!player_data || recvx_adxf_read_asset(player_read_handle, sectors, player_data, bytes,
            monitor_checkpoint_bulk_read()) != sectors)
        return monitor_player_read_reject("Monitor player ADXF submit");
    return 1;
}
static int monitor_player_read_status(void)
{
    if (!monitor_player_read_matches()) return -1;
    if (!player_read_owner.attempted || player_read_owner.complete) return GetReadFileStatus();
    if (!player_read_handle) {
        monitor_player_read_reject("Monitor player completion transport unowned");
        return -1;
    }
    const int status = ADXF_GetStat(player_read_handle);
    if (status == ADXF_STAT_READING) return 1;
    if (status != ADXF_STAT_READEND) {
        monitor_player_read_reject("Monitor player ADXF completion");
        return -1;
    }
    if (!player_data || player_data_size != player_read_owner.range.size ||
        !recvx_sha256_bytes(player_data, player_data_size, player_data_hash)) {
        monitor_player_read_reject("Monitor player completed resource hash/extent");
        return -1;
    }
    player_read_owner.complete = 1;
    ADXF_Close(player_read_handle);
    player_read_handle = NULL;
    return GetReadFileStatus();
}
static int monitor_player_read_install(void)
{
    unsigned index;
    if (!monitor_player_read_matches()) return 0;
    const size_t logical = monitor_player_read_entry(&index);
    if (!logical || !player_read_owner.attempted ||
        !player_read_owner.complete || player_read_owner.installed || player_read_handle ||
        !player_data || player_read_entry != index || player_data_size != logical ||
        player_data_size != player_read_owner.range.size)
        return monitor_player_read_reject("Monitor player completed resource owner required");
    if (!monitor_parse_player_data())
        return monitor_player_read_reject("bhReadPlayerData x64 runtime parser/GPU required");
    player_read_owner.installed = 1;
    fprintf(stderr, "Monitor player read installed: SYSTEM.AFS[%u] logical=%u sha256=%s player=%u costume=%d\n",
        player_read_entry, player_data_size, player_data_hash,
        player_read_owner.player, player_read_owner.costume);
    return 1;
}

static int monitor_publish_weapon(void *context, const RecvxModelTexture *const *textures, unsigned count)
{
    (void)context;
    if (!model_textures_publish) return -1;
    return model_textures_publish(model_textures_context, 1, textures, count);
}

static int monitor_install_weapon(RecvxWeaponResource **resource, unsigned weapon)
{
    if (!sys || !sys->plexwp) return 0;
    char error[192] = {0};
    const int8_t floor = room_runtime.player_placement.valid ? player_actor.floor : 0;
    const int result = recvx_player_weapon_install(&player_weapons, player_host,
        &sys->player_flags, floor, weapon, resource, monitor_publish_weapon, NULL, error, sizeof(error));
    if (result)
    {
        fprintf(stderr, "Monitor weapon installation rejected: status=%d reason=%s\n", result, error);
        return 0;
    }
    weapon_gpu_count = player_weapons.resource->hands[0].texture_count +
        player_weapons.resource->hands[1].texture_count +
        (player_weapons.resource->scope_atlas.rgba ? 1u : 0u);
    /* A grab can start after WeaponSet submits the read. Inspect the live
     * binding at completion, never a snapshot taken at the shortcut edge.
     * The original controller restores mnwP from mnwPb on its own frame. */
    const RecvxRoomMotionBank *saved = player_actor.previous_motion_bank;
    if (room_resource_generation && room_player_committed == room_resource_generation &&
        (saved == &player_weapons.motion || saved == &player_host->motion) &&
        player_actor.motion_bank && player_actor.motion_bank != saved) {
        monitor_bind_player_resume_bank(&player_weapons.motion);
        fprintf(stderr, "Monitor weapon retained borrowed motion: generation=%llu frame=%d "
            "weapon=%u mode=%u/%u/%u/%u motion=%u resume_slots=%u\n",
            (unsigned long long)room_resource_generation, sys->eor_ct, weapon,
            (unsigned)player_actor.mode[0], (unsigned)player_actor.mode[1],
            (unsigned)player_actor.mode[2], (unsigned)player_actor.mode[3],
            (unsigned)player_actor.motion_number, (unsigned)player_weapons.motion.slot_count);
    } else {
        monitor_bind_player_motion_bank(&player_weapons.motion);
    }
    memcpy(sys->plexwp, &player_weapons.exp0_weapon_class, sizeof(uint32_t));
    /* BH_PWORK.wpnr_no is player_weapon. ActionWork only derives its dispatch
     * view; publish it with the installed bank, including event/room callers.
     * Otherwise a previous lighter still selects its pose and bypasses firearm
     * entry after a successful menu equipment change. */
    player_action_work.weapon_number = (uint8_t)weapon;
    player_action_work.weapon_type = (uint8_t)player_weapons.exp0_weapon_class;
    /* 快捷换装不经过关包时的站立同步。下一帧会从动作状态回写玩家标志，
     * 这里只同步 bhSetWeapon 实际提交的持械位，保留其余动作和事件标志。 */
    const uint32_t weapon_flag = 0x20000u;
    player_action_work.flags = (player_action_work.flags & ~weapon_flag) |
        (sys->player_flags & weapon_flag);
    fprintf(stderr, "Monitor weapon installed: weapon=%u hands=9/13 textures=%u "
        "flags=0x%08x motion_slots=%u loaded=%u atomic=true floor=%d floor_owner=%s "
        "action_weapon=%u action_type=%u\n", weapon,
        weapon_gpu_count, sys->player_flags, player_weapons.motion.slot_count,
        player_weapons.motion.loaded_count, floor,
        room_runtime.player_placement.valid ? "live-player" : "cold-player-bss",
        (unsigned)player_action_work.weapon_number, (unsigned)player_action_work.weapon_type);
    return 1;
}

static int monitor_player_event_reset(void *context, char *error, size_t error_size)
{
    (void)context;
    if (!player_host || !sys) return RECVX_ROOM_REQUIRED;
    const RecvxRoomMotionBank *bank = player_weapons.initialized ?
        &player_weapons.motion : &player_host->motion;
    RecvxActorGraphFrameInput input;
    if (!monitor_actor_graph_input(&input)) return RECVX_ROOM_REQUIRED;
    return recvx_room_actor_graph_player_event_reset(&room_runtime,&input,bank,
        &sys->player_flags,error,error_size);
}

/* bhObjLinkSet and bhObjLinkSetPly write obwp[2] even when bhSetPlayer
 * did not install a head model. The reserved slot still owns its link and
 * sleep bit. Only Claire and Wesker require an installed attachment. */
static int monitor_head_link_ready(void)
{
    if (!player_host || !player_host->model_count || player_host->model_count > RECVX_PLAYER_MODELS)
        return 0;
    if (player_hair.installed) return player_host->model_count > 4u;
    const unsigned profile = monitor_player_profile();
    return sys && sys->obwp && object_pool_initialized && (profile == 1u || profile == 2u) &&
        !(player_hair.flags & 1u);
}

static int monitor_enemy_object_link(void *context, unsigned index, unsigned record,
    unsigned slot, uint32_t **flags, uint32_t **node, float **offset)
{
    (void)context;
    if (!flags || !node || !offset) return -1;
    *flags = NULL; *node = NULL; *offset = NULL;
    if (record >= room_runtime.enemy_count || record >= RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        slot >= room_runtime.enemy_pool_count || room_runtime.enemy_pool_slot[record] != slot)
        return -1;
    RecvxRoomActorSourceIdentity identity = {0};
    unsigned char identity_valid = 0;
    if (room_runtime.actor_graph_owner) {
        if (!room_runtime.actor_source_valid[record] ||
            !recvx_room_actor_graph_link_parent_valid(&room_runtime,
                room_runtime.actor_source_identity[record], slot)) return -2;
        identity = room_runtime.actor_source_identity[record];
        identity_valid = 1;
    }
    if (index == 2u) {
        if (!monitor_head_link_ready()) return -2;
        player_hair.enemy_room = &room_runtime;
        player_hair.enemy_slot = slot;
        player_hair.enemy_identity = identity;
        player_hair.enemy_identity_valid = identity_valid;
        *flags = &player_hair.flags; *node = &player_hair.link_node; *offset = player_hair.link_offset;
    } else {
        if (index >= 2u || !player_weapons.initialized || !player_weapons.resource) return -2;
        RecvxPlayerWeaponObject *object = &player_weapons.hands[index];
        object->enemy_room = &room_runtime;
        object->enemy_slot = slot;
        object->enemy_identity = identity;
        object->enemy_identity_valid = identity_valid;
        object->object_room = NULL;
        *flags = &object->flags; *node = &object->link_node; *offset = object->link_offset;
    }
    return 0;
}

static int monitor_player_object_link(void *context, unsigned index, uint32_t **flags,
                                      uint32_t **node, float **offset)
{
    (void)context;
    if (!flags || !node || !offset) return -1;
    *flags = NULL; *node = NULL; *offset = NULL;
    if (index == 2u) {
        if (!monitor_head_link_ready()) return -2;
        monitor_head_release_enemy();
        *flags = &player_hair.flags;
        *node = &player_hair.link_node;
        *offset = player_hair.link_offset;
    } else {
        if (index >= 2u || !player_weapons.initialized || !player_weapons.resource) return -2;
        RecvxPlayerWeaponObject *object = &player_weapons.hands[index];
        object->enemy_room = NULL;
        object->enemy_slot = 0;
        memset(&object->enemy_identity, 0, sizeof(object->enemy_identity));
        object->enemy_identity_valid = 0;
        object->object_room = NULL;
        *flags = &object->flags;
        *node = &object->link_node;
        *offset = object->link_offset;
    }
    return 0;
}

/* 玩家和剧情替身共用槽 2。仅校正跨角色替换中已确认的马尾挂点，
 * 保留脚本刚写入的父身份、节点和标志。外观蒙皮不显示底层头饰。 */
static int monitor_player_head_link_applied(uint32_t opcode_pc)
{
    if (!player_host || !player_host->cinematic_story || player_host->appearance_data ||
        !player_hair.installed || !(player_hair.flags & 0x80u) || player_hair.link_node != 5u ||
        player_hair.link_offset[0] != 0.0f || player_hair.link_offset[2] != 0.77f) return 0;
    const int glasses = player_hair.id == 1212u;
    const int low = player_hair.link_offset[1] == 0.58f && !player_hair.enemy_room;
    if (!low && player_hair.link_offset[1] != 1.58f) return 0;
    /* 标准马尾保留原脚本的量化值。原 Claire 换赛车服也保留剧情高度。 */
    if (!glasses && (player_hair.id != 1211u || !low || player_host->cinematic_story == 1u))
        return 0;
    if (player_hair.enemy_room) {
        /* 父槽及代次已由 monitor_enemy_object_link 核过。只跟随剧情主角的替身。 */
        const unsigned slot = player_hair.enemy_slot;
        if (player_hair.enemy_room != &room_runtime || slot >= room_runtime.enemy_pool_count ||
            slot >= RECVX_ROOM_RUNTIME_MAX_ENEMIES) return -2;
        const int replaced = recvx_monitor_cinematic_player(room_runtime.actor_state[slot].id, NULL, NULL);
        if (replaced < 0) return -2;
        if (!replaced) return 0;
    }

    RecvxPlayerHairObject placement;
    if (recvx_player_hair_install(player_host, glasses ? 3u : 0u, &placement) ||
        placement.id != player_hair.id || placement.link_node != player_hair.link_node) return -2;
    memcpy(player_hair.link_offset, placement.link_offset, sizeof(player_hair.link_offset));
    fprintf(stderr, "Monitor player head relinked: generation=%llu pc=0x%x task=%d timer=%u "
        "id=%u parent=%s slot_generation=%llu node=5 offset=%.4f,%.4f,%.4f\n",
        (unsigned long long)room_resource_generation, opcode_pc, event_runtime.task, event_runtime.timer,
        (unsigned)player_hair.id, player_hair.enemy_room ? "cinematic" : "player",
        (unsigned long long)player_hair.enemy_identity.slot_generation,
        placement.link_offset[0], placement.link_offset[1], placement.link_offset[2]);
    return 0;
}

static int monitor_room_object_link(void *context, unsigned index, unsigned parent,
    uint32_t **flags, uint32_t **node, float **offset)
{
    (void)context;
    if (index >= 2u || parent < 4u || parent >= room_runtime.object_count) return -1;
    if (!player_weapons.initialized || !player_weapons.resource || !room_resource_generation ||
        room_runtime.equipment_parent_generation != room_resource_generation ||
        room_runtime.resource != &room_view || !room_view.data) return -2;
    RecvxPlayerWeaponObject *hand = &player_weapons.hands[index];
    hand->enemy_room = NULL;
    hand->enemy_slot = 0;
    memset(&hand->enemy_identity, 0, sizeof(hand->enemy_identity));
    hand->enemy_identity_valid = 0;
    hand->object_room = &room_runtime;
    hand->object_room_generation = room_resource_generation;
    hand->object_parent = parent;
    *flags = &hand->flags;
    *node = &hand->link_node;
    *offset = hand->link_offset;
    return 0;
}

static int monitor_event_object_nodes(void *context, unsigned index,
    RecvxRoomNodeFlags **nodes)
{
    (void)context;
    if (!nodes || index >= 3u) return -1;
    *nodes = NULL;
    if (index == 2u) {
        if (!player_host || !player_hair.installed || player_host->model_count <= 4u) return -2;
        RecvxPlayerModel *hair = &player_host->models[4];
        if (!hair->node_flags.values || hair->node_flags.count != hair->model.object_count) return -2;
        *nodes = &hair->node_flags;
        return 0;
    }
    if (!player_weapons.initialized || !player_weapons.resource) return -2;
    RecvxWeaponHand *hand = player_weapons.hands[index].hand;
    if (!hand || hand != &player_weapons.resource->hands[index] ||
        !hand->model.object_count || hand->model.object_count > 256u ||
        hand->node_flags.count != hand->model.object_count || !hand->node_flags.values)
        return -2;
    *nodes = &hand->node_flags;
    return 0;
}

static int monitor_event_object_root(void *context, unsigned index,
    RecvxEventObjectRoot *root)
{
    (void)context;
    if (!root || index >= 3u) return -1;
    if (index == 2u) {
        if (!player_host || !player_hair.installed) return -2;
        root->position = player_hair.position;
        root->previous_position = player_hair.previous_position;
        root->floor = &player_hair.floor;
        root->type = &player_hair.type;
        root->angles = player_hair.angles;
        root->previous_angles = player_hair.previous_angles;
        return 0;
    }
    if (!player_weapons.initialized) return -2;
    RecvxPlayerWeaponObject *object = &player_weapons.hands[index];
    root->position = object->position;
    root->previous_position = object->previous_position;
    root->floor = &object->floor;
    root->type = &object->type;
    root->angles = object->angles;
    root->previous_angles = object->previous_angles;
    return 0;
}

static int monitor_event_object_pose(void *context, unsigned index,
    RecvxRoomObjectPose **pose, uint32_t *count)
{
    (void)context;
    if (!pose || !count || index >= 3u) return -1;
    *pose = NULL; *count = 0;
    if (index == 2u) {
        if (!player_host || !player_hair.installed || player_host->model_count <= 4u) return -2;
        if (!player_host->models[4].pose || player_host->models[4].model.object_count != 4u) return -2;
        *pose = player_host->models[4].pose;
        *count = player_host->models[4].model.object_count;
        return 0;
    }
    if (!player_weapons.initialized || !player_weapons.resource) return -2;
    RecvxWeaponHand *hand = player_weapons.hands[index].hand;
    if (!hand || hand != &player_weapons.resource->hands[index] ||
        !hand->pose || !hand->model.object_count || hand->model.object_count > 256u)
        return -2;
    *pose = hand->pose; *count = hand->model.object_count;
    return 0;
}

static int monitor_event_object_work(void *context, unsigned index,
    const RecvxRoomObjectWork **work, uint32_t *count)
{
    (void)context;
    if (!work || !count || index >= 3u) return -1;
    *work = NULL; *count = 0;
    if (index == 2u) {
        if (!player_host || !player_hair.installed || player_host->model_count <= 4u) return -2;
        const RecvxPlayerModel *hair = &player_host->models[4];
        if (!hair->work || hair->model.object_count != 4u) return -2;
        *work = hair->work; *count = hair->model.object_count;
        return 0;
    }
    if (!player_weapons.initialized || !player_weapons.resource) return -2;
    const RecvxWeaponHand *hand = player_weapons.hands[index].hand;
    if (!hand || hand != &player_weapons.resource->hands[index] ||
        !hand->work || !hand->model.object_count || hand->model.object_count > 256u)
        return -2;
    *work = hand->work; *count = hand->model.object_count;
    return 0;
}

static int monitor_event_object_motion_fields(void *context, unsigned index,
    RecvxRoomActorState **motion, uint8_t **mode0)
{
    (void)context;
    if (!motion || index >= 3u) return -1;
    *motion = NULL;
    if (mode0) *mode0 = NULL;
    if (index == 2u) {
        if (!player_host || !player_hair.installed) return -2;
        *motion = &player_hair.animation;
        if (mode0) *mode0 = &player_hair.mode;
        return 0;
    }
    if (!player_weapons.initialized) return -2;
    *motion = &player_weapons.hands[index].motion;
    if (mode0) *mode0 = &player_weapons.hands[index].mode0;
    return 0;
}

static int monitor_event_object_motion_sample(void *context, unsigned index,
    int32_t add, uint32_t mode, char *error, size_t error_size)
{
    (void)context;
    const int result = index == 2u ?
        recvx_player_hair_sample(player_host, &player_hair, add, mode, error, error_size) :
        recvx_player_weapon_motion(&player_weapons, index, add, mode, error, error_size);
    return result ? result == RECVX_ROOM_REQUIRED ? -2 : -1 : 0;
}

static int monitor_event_object_mutable_work(void *context, unsigned index,
    RecvxRoomObjectWork **work, uint32_t *count)
{
    (void)context;
    if (!work || !count || index >= 3u) return -1;
    *work = NULL; *count = 0;
    if (index == 2u) {
        if (!player_host || !player_hair.installed || player_host->model_count <= 4u) return -2;
        RecvxPlayerModel *hair = &player_host->models[4];
        if (!hair->work || hair->model.object_count != 4u) return -2;
        *work = hair->work; *count = hair->model.object_count;
        return 0;
    }
    if (!player_weapons.initialized || !player_weapons.resource) return -2;
    RecvxWeaponHand *hand = player_weapons.hands[index].hand;
    if (!hand || hand != &player_weapons.resource->hands[index] ||
        !hand->work || !hand->model.object_count || hand->model.object_count > 256u)
        return -2;
    *work = hand->work; *count = hand->model.object_count;
    return 0;
}

static int monitor_event_object_alpha(void *context, unsigned index,
    unsigned first, unsigned count, unsigned alpha, unsigned frames)
{
    (void)context;
    if (index >= 3u) return -1;
    if (index == 2u) {
        if (!player_host || !player_hair.installed) return -2;
        player_hair.flags |= 0x200000u;
        const int32_t source_first = (int32_t)first, source_count = (int32_t)count;
        memcpy(&player_hair.chain.control_position[0][0], &source_first, sizeof(source_first));
        memcpy(&player_hair.chain.control_position[0][1], &source_count, sizeof(source_count));
        player_hair.chain.control_position[1][0] = (float)alpha;
        player_hair.chain.control_position[1][1] = (float)frames;
        return 0;
    }
    if (!player_weapons.initialized) return -2;
    RecvxPlayerWeaponObject *object = &player_weapons.hands[index];
    /* bhSetAlphaFadeObject writes these scalars without reading the model. */
    object->flags |= 0x200000u;
    object->alpha_first = (int32_t)first;
    object->alpha_count = (int32_t)count;
    object->alpha_target = (float)alpha;
    object->alpha_remaining = (float)frames;
    return 0;
}

static int monitor_event_object_model(void *context, unsigned index,
    char *error, size_t error_size)
{
    (void)context;
    if (index == 2u) {
        if (!player_host || !player_hair.installed) return RECVX_ROOM_REQUIRED;
        return recvx_player_hair_model(player_host, &player_hair, error, error_size);
    }
    return recvx_player_weapon_model(&player_weapons, index, &room_runtime, error, error_size);
}

static int monitor_event_object_scalar(void *context, unsigned index,
    enum RecvxEventObjectScalar field, uint32_t **value)
{
    (void)context;
    if (!value || index >= 3u) return -1;
    *value = NULL;
    if (index == 2u) {
        if (!player_host || !player_hair.installed) return -2;
        switch (field) {
        case RECVX_EVENT_OBJECT_FLAGS: *value = &player_hair.flags; break;
        case RECVX_EVENT_OBJECT_STATUS: *value = &player_hair.status_flags; break;
        case RECVX_EVENT_OBJECT_MODEL_FLAGS: *value = &player_hair.model_flags; break;
        default: return -1;
        }
        return 0;
    }
    if (!player_weapons.initialized) return -2;
    RecvxPlayerWeaponObject *object = &player_weapons.hands[index];
    switch (field) {
    case RECVX_EVENT_OBJECT_FLAGS: *value = &object->flags; break;
    case RECVX_EVENT_OBJECT_STATUS: *value = &object->status_flags; break;
    case RECVX_EVENT_OBJECT_MODEL_FLAGS: *value = &object->model_flags; break;
    default: return -1;
    }
    return 0;
}

/* Synchronous room-parent reads share Event's actual session owners. No
 * pointer is cached across an equipment replacement or room retirement. */
static int monitor_particle_fields(void *context,RecvxRoomEquipmentEffectFields *fields)
{
    (void)context;
    if(recvx_room_actor_graph_event_effect_pool(&room_runtime,&effect_instances))return -2;
    return recvx_room_actor_graph_equipment_effect_fields(&room_runtime,fields);
}

static int monitor_effect_parent(void *context,uint64_t generation,
    const RecvxEffectInstance *instance,unsigned matrix_read,uint32_t *flags,float matrix[16])
{
    (void)context;
    if(!generation || generation!=room_resource_generation ||
       room_runtime.resource!=&room_view || !room_view.data)return RECVX_ROOM_REQUIRED;
    if(instance && instance->link_kind==1u &&
       (!player_host || !player_host->model_count ||
        room_runtime.player_model_work!=player_host->models[0].work ||
        room_runtime.player_model_work_count!=player_host->models[0].model.object_count))
        return RECVX_ROOM_REQUIRED;
    return recvx_room_effect_parent(&room_runtime,instance,matrix_read,flags,matrix);
}

static int monitor_equipment_parent_scalar(const RecvxRoomRuntimeView *room,
    uint64_t generation,unsigned index,unsigned status,uint32_t *value)
{
    if(room!=&room_runtime || !generation || generation!=room_resource_generation ||
       room->resource!=&room_view || !room_view.data || !value || status>1u)
        return RECVX_ROOM_REQUIRED;
    uint32_t *field=NULL;
    const int result=monitor_event_object_scalar(NULL,index,
        status?RECVX_EVENT_OBJECT_STATUS:RECVX_EVENT_OBJECT_FLAGS,&field);
    if(result || !field)return RECVX_ROOM_REQUIRED;
    *value=*field;
    return RECVX_ROOM_OK;
}

static int monitor_equipment_parent_work(const RecvxRoomRuntimeView *room,
    uint64_t generation,unsigned index,RecvxRoomObjectWork **work,uint32_t *count)
{
    if(room!=&room_runtime || !generation || generation!=room_resource_generation ||
       room->resource!=&room_view || !room_view.data)return RECVX_ROOM_REQUIRED;
    return monitor_event_object_mutable_work(NULL,index,work,count)?
        RECVX_ROOM_REQUIRED:RECVX_ROOM_OK;
}

/* Original player entry/return and StatusMain share SYS.gm_flg as the one
 * capacity owner. Call at source boundaries, never from snapshot readers. */
static int monitor_check_subpack(const char *caller,int menu_entry)
{
    if(!sys)return 0;
    const unsigned player=(unsigned char)sys->ply_id;
    const uint32_t before=sys->gm_flg;
    const int forced=menu_entry && sys->gm_mode==3;
    if(forced)sys->gm_flg|=0x8000000u;
    else if(recvx_player_subpack(player,sys->event_flags,
                (unsigned)(sizeof(sys->event_flags)/sizeof(sys->event_flags[0])),&sys->gm_flg)) {
        monitor_failure="bhCheckSubPack live SYS owner malformed";
        fprintf(stderr,"Native boundary failure: boundary=inventory.capacity.source caller=%s "
            "room=%d/%d frame=%d tick=%u task=%d script_pc=0x%x generation=%llu "
            "player=%u game_mode=%d game=0x%08x events0=0x%08x reason=%s\n",
            caller,sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,
            event_runtime.pc,(unsigned long long)room_resource_generation,player,sys->gm_mode,
            sys->gm_flg,sys->event_flags[0],monitor_failure);
        return 0;
    }
    fprintf(stderr,"Inventory capacity source: caller=%s player=%u game_mode=%d forced=%d "
        "game=0x%08x/0x%08x events0=0x%08x slots=%u generation=%llu\n",
        caller,player,sys->gm_mode,forced,before,sys->gm_flg,sys->event_flags[0],
        (sys->gm_flg&0x8000000u)?10u:8u,(unsigned long long)room_resource_generation);
    return 1;
}

static int monitor_player_event_stand_live(char *error,size_t error_size)
{
    if (!player_host || !sys->plexwp || sys->plexwp != player_workspace[8]) return RECVX_ROOM_REQUIRED;
    const RecvxRoomMotionBank *saved_bank=player_weapons.initialized ?
        &player_weapons.motion : &player_host->motion;
    const int result=recvx_player_stand_live(player_host,&player_actor,&room_runtime.player_state,
        &player_action_work,saved_bank,player_hp,&sys->player_flags,&player_stflg,
        sys->plexwp,124,error,error_size);
    return result;
}

/* Source mode4 case3 owns the old-profile retirement point. Accepted GPU
 * lanes alone clear their receipt; CPU/source survive any later refusal. */
static int monitor_player_change_retire(void)
{
    if (!sys || !sys->obwp || !player_host || room_runtime.actor_graph_owner ||
        player_change_generation != room_resource_generation || !sys->room_finish_committed ||
        player_read_handle || queued_weapon_handle || queued_weapon_data || queued_weapon_host) {
        monitor_failure = "Monitor player-change FinishRoom/transport owner required"; return 0;
    }
    if (player_gpu_count) {
        if (!model_textures_publish || model_textures_publish(model_textures_context,0,NULL,0)) {
            monitor_failure = "Monitor player-change body GPU retirement required"; return 0;
        }
        player_gpu_count = 0;
    }
    if (!monitor_weapon_cold_retire()) return 0;
    if (!recvx_texture_registry_collect(texture_registry)) {
        monitor_failure = "Monitor player-change source texture collection required"; return 0;
    }
    if(enemy_work_owner && recvx_room_actor_graph_player_texture_unbind(enemy_work_owner,player_host)) {
        monitor_failure="Monitor player-change texture borrow retirement required";return 0;
    }
    sys->obwp[0].flg = sys->obwp[1].flg = sys->obwp[2].flg = sys->obwp[3].flg = 0;
    /* Prepared graph is the adopted source object owner; synchronize only
     * the authored equipment flags, retaining every unrelated field. */
    if (enemy_work_owner)
        for (unsigned i=0;i<4u;++i) enemy_work_owner->source.objects[i].flg=0;
    /* Native hands/hair are derived resource borrows. Revoke them only after
     * the two GPU lanes accepted retirement; session EXP work stays live. */
    recvx_player_weapon_destroy(&player_weapons);
    memset(&player_hair,0,sizeof(player_hair));
    monitor_weapon_read_cancel();
    monitor_player_read_cancel();
    player_data = NULL; player_data_size = 0; player_data_hash[0] = 0;
    room_runtime.player_model_work = NULL; room_runtime.player_model_work_count = 0;
    fprintf(stderr,"Monitor player-change retired: room=%d/%d generation=%llu old=%u next=%d body_gpu=0 weapon_gpu=0 CPU=retained EXP=retained\n",
        sys->stg_no,sys->rom_no,(unsigned long long)room_resource_generation,
        (unsigned char)sys->ply_id,sys->cng_pid);
    return 1;
}

static int monitor_player_change_read_status(void)
{
    return ((sys->mn_md >> 8) & 255u) == 7u ?
        monitor_weapon_read_status() : monitor_player_read_status();
}

static int monitor_player_change_subpack(void *context)
{
    (void)context;
    return monitor_check_subpack("bhResetPlayer/bhCheckSubPack",0) ? 0 : -1;
}
static int monitor_player_change_reset(void)
{
    char error[192] = {0};
    const int result = recvx_room_actor_graph_reset_player(enemy_work_owner,player_host,&player_hair,
        &player_actor,&player_action_work,&room_runtime.player_state,monitor_player_profile(),(unsigned char)sys->ply_id,
        sys->gm_mode,sys->ply_stflg,sys->ply_hp,4u,&player_hp,&player_stflg,
        monitor_player_change_subpack,NULL,error,sizeof(error));
    sys->player_status_flags = player_stflg;
    if (result) {
        fprintf(stderr,"Monitor player-change reset rejected: status=%d player=%u reason=%s partial_writes=retained replay=refused\n",
            result,(unsigned char)sys->ply_id,error);
        monitor_failure = "Monitor player-change bhResetPlayer owner required"; return 0;
    }
    enemy_work_owner->source.aim_primary=(RecvxActorSourceRef){0};
    enemy_work_owner->source.aim_secondary=(RecvxActorSourceRef){0};
    player_action_work.pickup_generation=0;
    fprintf(stderr,"Monitor player-change reset accepted: player=%u hp=%d status=0x%08x damage=%u source=prepared-BH_PWORK/EXP0\n",
        (unsigned char)sys->ply_id,player_hp,player_stflg,(unsigned)player_action_work.damage_level);
    return 1;
}

static int monitor_player_change_stand(void)
{
    char error[192] = {0};
    if (monitor_player_event_stand_live(error,sizeof(error))) {
        fprintf(stderr,"Monitor player-change stand rejected: %s\n",error);
        monitor_failure = "Monitor player-change bhStandPlayerMotion owner required"; return 0;
    }
    fprintf(stderr,"Monitor player-change stand accepted: player=%u hp=%d status=0x%08x motion=%u frame=%d floor=%d xyz=%.6f,%.6f,%.6f\n",
        (unsigned char)sys->ply_id,player_hp,player_stflg,player_actor.motion_number,
        player_actor.frame,player_actor.floor,room_runtime.player_state.position[0],
        room_runtime.player_state.position[1],room_runtime.player_state.position[2]);
    return 1;
}

static int monitor_player_event_stand(void *context, char *error, size_t error_size)
{
    (void)context;
    if (!player_host || !sys->plexwp || sys->plexwp != player_workspace[8]) return RECVX_ROOM_REQUIRED;
    const RecvxRoomMotionBank *saved_bank = player_weapons.initialized ?
        &player_weapons.motion : &player_host->motion;
    return recvx_room_actor_graph_player_stand_event(&room_runtime,player_host,
        &player_actor,&room_runtime.player_state,&player_action_work,saved_bank,
        player_hp,&sys->player_flags,&player_stflg,sys->plexwp,124u,error,error_size);
}

static int monitor_player_event_model(void *context, char *error, size_t error_size)
{
    (void)context;
    return recvx_player_event_model(player_host, &player_actor,
        &room_runtime.player_state, error, error_size);
}

static int monitor_player_event_motion(void *context, const RecvxRoomActorState *proposed,
                                       char *error, size_t error_size)
{
    (void)context;
    return recvx_player_event_motion(player_host, &player_actor,
        &room_runtime.player_state, proposed, &room_runtime, &effect_instances, error, error_size);
}

/* Each original allocation publishes its SYS pointer before the next request.
 * This service owns only native allocation accounting, not initialization flow. */
static unsigned char *monitor_player_workspace_allocate(unsigned index, int size, int alignment)
{
    if (index >= 11u || size <= 0 || alignment != 32 || player_workspace[index]) {
        monitor_failure = "bhInitPlayer workspace identity invalid";
        return NULL;
    }
    unsigned char *memory = bhGetFreeMemory(size, alignment);
    if (!memory) {
        monitor_failure = "bhInitPlayer workspace allocation";
        return NULL;
    }
    player_workspace[index] = memory;
    player_workspace_bytes += (unsigned)size;
    if ((uintptr_t)memory % sizeof(uint32_t)) {
        monitor_failure = "bhInitPlayer native workspace alignment";
        return NULL;
    }
    return memory;
}

static int monitor_initialize_player(void)
{
    if (player_initialized) return 1;
    if (player_startup_attempted) {
        fprintf(stderr, "Monitor boundary=player.startup caller=bhInitPlayer bytes=%u "
            "partial_writes=retained replay=refused room=%d/%d\n",
            player_workspace_bytes, sys->stg_no, sys->rom_no);
        monitor_failure = "bhInitPlayer prefix retained; session retirement required";
        return 0;
    }
    if ((unsigned char)sys->ply_id >= 4u) {
        monitor_failure = "Monitor player initialization identity malformed";
        return 0;
    }
    /* Native load validation must agree with the source branch before any
     * allocation. The saved operand survives source ss_flg0x200 retirement. */
    if (((sys->ss_flg & 0x200u) != 0u) != monitor_saved_start()) {
        monitor_failure = "bhInitPlayer saved operand/source branch mismatch";
        return 0;
    }
    /* Materialize the actual destination player before the later case4 bhInitEnemy.
     * All SYS fields are references; there is no temporary initializer owner. */
    RecvxActorGraphRoomOwner *owner = room_actor_graph_slots[0];
    if (!owner) owner = room_actor_graph_slots[0] = recvx_room_actor_graph_create();
    if (!owner || room_actor_graph_active || room_runtime.actor_graph_owner ||
        room_actor_graph_candidate || enemy_work_owner) {
        monitor_failure = "bhInitPlayer fresh destination graph required";
        return 0;
    }
    const RecvxPlayerStartupBindings startup = {
        { &sys->plmdlp, &sys->lmmdlp, &sys->wrmdlp, &sys->wlmdlp,
          &sys->plmthp, &sys->plbmtp, &sys->plwmtp, &sys->plzmtp,
          &sys->plexwp, &sys->plhdwp, &sys->pletcp },
        &sys->mempb, &sys->memp, &sys->ss_flg, &sys->gm_mode, &sys->ply_id,
        sys->ply_stflg, sys->ply_hp, sys->ply_wno, 4u, &sys->cb_flg,
        monitor_player_workspace_allocate
    };
    char error[160] = {0};
    player_startup_attempted = 1;
    const int initialized = recvx_room_actor_graph_initialize_player(owner, &startup, error, sizeof(error));
    if (initialized || recvx_room_actor_graph_player_startup_view(owner,
            &player_hp, &player_stflg, &player_weapon)) {
        fprintf(stderr, "Monitor boundary=player.startup caller=bhInitPlayer reason=%s partial_writes=retained replay=refused\n",
            error[0] ? error : "source view required");
        monitor_failure = "bhInitPlayer original source initialization required";
        return 0;
    }
    player_initialized = 1;
    fprintf(stderr,
        "Monitor player initialized: workspace_bytes=%u hp=%d stflg=0x%08x weapon=%d "
        "state_source=%s saved_marker=%u mempb_offset=%zu\n",
        player_workspace_bytes, player_hp, player_stflg, player_weapon,
        native_load_requested ? "SAVEFILE" : title_return_owner.active ? "PDM" : "NewGame", (sys->cb_flg & 0x800000u) ? 1u : 0u,
        recvx_title_state_heap_used());
    return 1;
}

static int monitor_initialize_enemy(void)
{
    if (enemy_work_owner) {
        if (enemy_work_owner != room_actor_graph_slots[0] &&
            enemy_work_owner != room_actor_graph_slots[1]) {
            monitor_failure = "bhInitEnemy source workspace slot required";
            return 0;
        }
        return monitor_enemy_work_publish(enemy_work_owner);
    }
    RecvxActorGraphRoomOwner *owner = room_actor_graph_slots[0];
    if (!owner) owner = room_actor_graph_slots[0] = recvx_room_actor_graph_create();
    if (!owner || recvx_room_actor_graph_prepare_enemy(owner)) {
        monitor_failure = "bhInitEnemy source workspace initialization required";
        return 0;
    }
    if (!monitor_enemy_work_publish(owner)) return 0;
    fprintf(stderr, "Monitor enemy source initialized: slots=%u native_bytes=%u slot_bytes=%u owner=actor-graph\n",
        enemy_slot_count, enemy_work_bytes, enemy_work_bytes / enemy_slot_count);
    return 1;
}

static int monitor_initialize_items(void)
{
        /* Original Monitor case5 calls complete AllItemInit only for New
         * Game. Native load has already restored the live inventory words.
         * Other startup profiles still require their player/resource family. */
        if (!native_load_requested) {
            if ((unsigned)sys->gm_mode > 3u)
            {
                monitor_failure = "AllItemInit gm_mode";
                fprintf(stderr,"Native boundary failure: boundary=inventory.init.source caller=bhSysCallMonitor.case5/AllItemInit "
                    "room=%d/%d frame=%d tick=%u task=%d script_pc=0x%x generation=%llu "
                    "monitor_phase=%u gm_mode=%d saved=0 reason=startup-profile-required writes=not-entered\n",
                    sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
                    (unsigned long long)room_resource_generation,monitor_phase,sys->gm_mode);
                return 0;
            }
            fv_AllItemInit();
            if (merc_title_session && !merc_title_loadout()) {
                monitor_failure = "merc.entry.loadout after AllItemInit";
                return 0;
            }
        }
        item_initialized_words = 384;
        sys->item_initialized_words = item_initialized_words;
        fprintf(stderr, "Monitor items initialized: gm_mode=%d words=%u sentinel=0x%08x state_source=%s\n",
                sys->gm_mode, item_initialized_words, sys->itm[383],
                native_load_requested ? "SAVEFILE-retained" : "AllItemInit-source");
    return 1;
}

/* Only the accepted RM9321 event owns these callbacks. Arrival BGM, system
 * voices and unrelated rooms retain their disc callbacks even for equal IDs.
 * event_voice_play and event_bgmex_play have consumed the full instruction. */
static const unsigned char *monitor_duel_audio(int voice, unsigned number, size_t *size)
{
    if (!duel_generation || duel_generation != room_resource_generation || !room_expanded ||
        event_runtime.room != &room_runtime || room_runtime.resource != &room_view ||
        room_view.data != room_expanded || room_view.text_archive_entry != 201u ||
        event_runtime.data != room_expanded + room_view.event_offset)
        return NULL;
    const unsigned char *data = recvx_dc_duel_adx(voice, number, event_runtime.pc, size);
    if (!data)
        fprintf(stderr, "Monitor boundary=room.dc-duel.audio caller=%s generation=%llu task=%d "
            "next_pc=0x%x number=%u owner=RM9321\n", voice ? "bhVoiceOn" : "bhBgmOnEx",
            (unsigned long long)duel_generation, event_runtime.task, event_runtime.pc, number);
    return data;
}

static int monitor_duel_voice(void *context, uint8_t kind, uint8_t index, uint16_t number,
                              uint8_t mode, uint16_t rate)
{
    (void)context;
    size_t size = 0;
    const unsigned char *data = monitor_duel_audio(1, number, &size);
    if (!data || kind != 1u || index != 2u) return -2;
    return recvx_voice_runtime_on_bytes(number, mode, rate, data, size);
}

static int monitor_duel_bgm(void *context, int number, int fade, int volume)
{
    size_t size = 0;
    const unsigned char *data = monitor_duel_audio(0, (unsigned)number, &size);
    if (!data) return -2;
    return recvx_game_sound_play_bgm_bytes(context, number, fade, volume, data, size);
}

static int monitor_initialization_tick(uint32_t *mode)
{
    monitor_failure = NULL;
    if (!monitor_room_initializer_ready()) return 0;
    /* Original mode4 preamble runs every accepted non-cross-disc scan. The
     * native door loader retains the destination until the room is installed. */
    if (mode && (((*mode & 255u) == 4u) ||
        ((*mode & 255u) == 0u && monitor_phase >= 7u && monitor_phase <= 8u))) {
        const unsigned stage = door_room_load_pending ? door_room_load_stage : (unsigned)(uint8_t)sys->stg_no;
        const unsigned room = door_room_load_pending ? door_room_load_room : (unsigned)(uint8_t)sys->rom_no;
        fv_MonitorRoomWindReset(stage, room);
    }
    if (monitor_phase == 8 && event_init_attempted) {
        monitor_failure = "room.event-init retained prefix; room/session retirement required";
        return 0;
    }
    if (monitor_phase == 7 && mode && ((*mode >> 8) & 255u) == 20u) {
        fprintf(stderr,"Monitor boundary=room.rdt.version caller=bhSysCallMonitor mode=0x%08x error=0x%08x entry=%u generation=%llu recovery=required owner=retained\n",
            *mode,sys->error,room_demand_entry,(unsigned long long)room_resource_generation);
        monitor_failure = "Monitor mode4 case20 RDT version recovery required";
        return 0;
    }
    if (monitor_phase == 0 && (sys->ss_flg & 0x400200u) == 0x200u && !native_load_requested) {
        const unsigned slot = recvx_save_store_selected_slot();
        fprintf(stderr, "Monitor title load requested: slot=%u source=native-save-store\n", slot);
        if (!monitor_load_native_slot(slot))
            return 0;
    }
    /* Source mode1 case0 selects20; case20 submits once and case21 waits.
     * Only the shared Vsync/explicit file service advances the ADXF handle. */
    if ((recvx_opening_title_return() && (sys->ts_flg & 0x40u)) ||
        (title_return_owner.attempted && !title_return_data_loaded)) {
        unsigned entry;
        if (!monitor_title_return_identity(&entry)) return 0;
        const unsigned submode = (*mode >> 8) & 255u;
        int result;
        if (submode == 0u) result = fv_MonitorStartup(mode);
        else if (submode == 20u || submode == 21u) result = fv_MonitorTitleReturn(mode);
        else return monitor_title_return_reject("Monitor title-return submode malformed");
        return result ? 1 : monitor_title_return_reject(monitor_failure ? monitor_failure :
            "Monitor title-return source prefix required");
    }
    /* Source case21 resumes the same case1..10 initialization used by other
     * mode1 requests. PDM supplies saved SYS fields, but ss_flg still selects
     * the original bhInitPlayer/AllItemInit branches; never manufacture a native
     * slot-load request or declare completion before room publication. */
    if (monitor_phase >= 4)
    {
        if (monitor_phase == 4)
        {
            /* Isolated kind0 entry shares the same source switch and transport;
             * its explicit submode never manufactures a production queue kind. */
            if ((*mode & 255u) == 0u && ((*mode >> 8) & 255u) == 0u)
                *mode = 0x600u;
            const unsigned submode = (*mode >> 8) & 255u;
            if (submode != 6u && submode != 7u) {
                monitor_failure = "Monitor player read submode malformed";
                return 0;
            }
            if (!fv_MonitorPlayerRead(mode)) return 0;
            if (((*mode >> 8) & 255u) == 8u) monitor_phase = 6;
            return 1;
        }
        if (monitor_phase == 6)
        {
            if (!mode || ((*mode & 255u) != 1u && (*mode & 255u) != 0u)) {
                monitor_failure = "Monitor initial weapon execution owner required";
                return 0;
            }
            /* Legacy isolated kind0 entry has no queue word. Production kind1
             * was advanced to case8 when the preceding player load completed. */
            if ((*mode & 255u) == 0u && ((*mode >> 8) & 255u) == 0u)
                *mode = 0x800u;
            if (((*mode >> 8) & 255u) == 8u || ((*mode >> 8) & 255u) == 9u) {
                if (!fv_MonitorInitialWeapon(mode)) return 0;
                return 1;
            }
            if (((*mode >> 8) & 255u) != 10u) {
                monitor_failure = "Monitor initial weapon submode malformed";
                return 0;
            }
            if (!fv_MonitorRoomHandoff(mode)) return 0;
            monitor_phase = 7;
            return 1;
        }
        if (monitor_phase == 7)
        {
            /* bhSysCallDoordemo mode2 waits for the source screen-fade
             * callback before releasing the departure room. Game (or the
             * existing unscheduled-Game fallback) owns fade advancement. */
            if (door_room_load_pending && ((sys->cb_flg & 0x2u) ||
                (door_resource && !door_cinematic_complete)))
                return 1;
            if (room_rdt_registration_pending.generation) {
                const unsigned stage = door_room_load_pending ? door_room_load_stage :
                    (unsigned)(uint8_t)sys->stg_no;
                const unsigned room = door_room_load_pending ? door_room_load_room :
                    (unsigned)(uint8_t)sys->rom_no;
                if (room_rdt_registration_pending.generation != room_resource_generation ||
                    room_rdt_registration_pending.stage != stage ||
                    room_rdt_registration_pending.room != room ||
                    room_rdt_registration_pending.room_case != (unsigned)(uint8_t)sys->rcase ||
                    room_rdt_registration_pending.entry != room_view.text_archive_entry - 1u ||
                    ((*mode >> 8) & 255u) != 2u) {
                    monitor_failure = "Monitor accepted RDT registration identity malformed";
                    return 0;
                }
                if (!fv_MonitorRoomRegister(mode,1)) return 0;
                memset(&room_rdt_registration_pending, 0, sizeof(room_rdt_registration_pending));
                monitor_phase = 8;
                return 1;
            }
            /* SYS owns request -> vibration/READEND gate -> expansion.
             * Only shared ADXF service advances the persistent demand; accepted
             * immutable bytes survive subsequent audio/parse waits. */
            if (!room_demand) {
                if (((*mode >> 8) & 255u) != 0u) {
                    monitor_failure = "Monitor room demand execution owner lost";
                    return 0;
                }
                return fv_MonitorRoomRequest(mode);
            }
            if (((*mode >> 8) & 255u) == 1u) {
                if (!fv_MonitorRoomExpand(mode)) return 0;
                return 1;
            }
            if (((*mode >> 8) & 255u) != 2u) {
                monitor_failure = "Monitor room demand submode malformed";
                return 0;
            }
            const int loaded = monitor_load_room();
            if (loaded == 2) {
                /* Fade/queued Stop/synth release still owns the old audio
                 * bank. Keep the accepted departure gate and retry naturally
                 * while Vsync services it; never reset a shared device. */
                return 1;
            }
            if (!loaded)
            {
                /* A target room request owns destructive GetRoomSoundCaseNo,
                 * environment, read and bank prefixes before room publication.
                 * Restoring the departure gate cannot undo them. Retain the
                 * resource/demand and common failure receipt until cold retire. */
                if (door_room_load_pending && door_loading_gate.sound_prefix) {
                    if (sound_bank_owner.phase != RECVX_MONITOR_SOUND_FAILED)
                        monitor_sound_request_result(-1,
                            monitor_failure ? monitor_failure : "Monitor target room sound prefix retained");
                    door_loading_gate.valid = 0;
                }
                if (door_room_load_pending && door_loading_gate.valid) {
                    if (!monitor_restore_door_loading_gate()) return 0;
                    sys->tk_flg = door_loading_gate.tasks;
                    sys->ts_flg = door_loading_gate.suppressed;
                    sys->sp_flg = door_loading_gate.special;
                    sys->pad_on = door_loading_gate.pad_on;
                    sys->pad_ps = door_loading_gate.pad_press;
                    sys->door_mode = door_loading_gate.mode;
                    sys->door_demo_mode = door_loading_gate.demo_mode;
                    monitor_phase = door_loading_gate.phase;
                    door_room_load_pending = 0;
                    monitor_room_demand_cancel();
                    /* kind0 is the existing isolated door adapter; retire its
                     * resource operand when restoring the departure gate. */
                    if ((*mode & 255u) == 0u) *mode &= ~0xff00u;
                    door_loading_gate.valid = 0;
                    fputs("Door resource rejection: loading-gate=restored source-request=retained completion=unpublished\n", stderr);
                }
                /* A checked initializer may already have published a more
                 * specific boundary. Preserve it and its accepted prefix. */
                if (!monitor_failure)
                    monitor_failure = "bhSysCallMonitor room resource RM_0000.RDX";
                return 0;
            }
            if (loaded == 3) {
                /* Source case20 has no native recovery service. Preserve
                 * pending demand and departure resources at this error edge. */
                if (!fv_MonitorRoomRegister(mode, loaded)) return 0;
                return 1;
            }
            door_loading_gate.valid = 0;
            recvx_door_resource_destroy(door_previous_resource);
            door_previous_resource = NULL;
            memset(&door_previous_procedures, 0, sizeof(door_previous_procedures));
            room_rdt_registration_pending.generation = room_resource_generation;
            room_rdt_registration_pending.stage = door_room_load_pending ? door_room_load_stage :
                (unsigned)(uint8_t)sys->stg_no;
            room_rdt_registration_pending.room = door_room_load_pending ? door_room_load_room :
                (unsigned)(uint8_t)sys->rom_no;
            room_rdt_registration_pending.room_case = (unsigned)(uint8_t)sys->rcase;
            room_rdt_registration_pending.entry = room_view.text_archive_entry ?
                room_view.text_archive_entry - 1u : UINT_MAX;
            if (!fv_MonitorRoomRegister(mode, loaded)) return 0;
            memset(&room_rdt_registration_pending, 0, sizeof(room_rdt_registration_pending));
            if (((*mode >> 8) & 255u) == 3u) monitor_phase = 8;
            return 1;
        }
        if (monitor_phase == 8)
        {
            const unsigned submode = (*mode >> 8) & 255u;
            if ((submode != 3u && (submode < 4u || submode > 7u) && submode != 10u) ||
                !monitor_room_rdt_registered(1)) {
                monitor_failure = "Monitor room publication submode/owner required";
                return 0;
            }
            if (player_change_failure) { monitor_failure = player_change_failure; return 0; }
            if (submode >= 4u && submode <= 7u) {
                if (player_change_generation != room_resource_generation || !(sys->cb_flg & 0x80u)) {
                    monitor_failure = "Monitor deferred player-change generation/request required"; return 0;
                }
                if (!fv_MonitorPlayerChangeRead(mode)) {
                    player_change_failure = monitor_failure ? monitor_failure : "Monitor player-change read prefix retained";
                    return 0;
                }
                return 1; /* Original switch breaks after each accepted case. */
            }
            if (submode == 3u) {
            /* Doordemo runs before Monitor in the generated task order.  The
             * target ids therefore must be published before placement,
             * camera clipping and event binding consume sys->stg_no/rom_no/
             * pos_no; waiting for the next door tick leaves the new room
             * attached with the previous room's entry position. */
            if (door_room_load_pending) {
                sys->stg_no = (char)door_room_load_stage;
                sys->rom_no = (char)door_room_load_room;
                sys->pos_no = sys->door_position;
                fprintf(stderr, "Monitor door target published for attach: stage=%u room=%u position=%u\n",
                        door_room_load_stage, door_room_load_room, (unsigned)sys->door_position);
            }
            /* Narrow bhSetRoom seam: attach the validated host projection.
             * New Game and Title-return paths share this representation; no
             * PS2 RDT/ROM_WORK pointer overlay is performed on x64. */
            if (!room_view.data || !room_runtime.resource ||
                !room_runtime.model_count || !room_runtime.event_pointer_valid ||
                ((!room_runtime.light_count || (!monitor_saved_start() && !room_runtime.state.position_count &&
                    !(door_room_load_pending && enemy_work_owner && enemy_work_owner->player_position_retained))) &&
                 !(sys->gm_mode == 3 && sys->stg_no == 5 && sys->rom_no == 50 && !sys->rcase &&
                   !door_room_load_pending && !room_runtime.light_count && !room_runtime.state.position_count)) ||
                !room_runtime.motion.table_offset ||
                !room_geometry.vertex_count || !room_geometry.index_count)
            {
                monitor_failure = "bhSetRoom x64 runtime room view";
                return 0;
            }
            if (!monitor_checkpoint_accept_room()) return 0;
            /* Source case3 publishes one registered model list per task scan.
             * Effects were registered separately by the room adapter. */
            int texture_pending = 0;
            if (!fv_MonitorRoomTextureStep(&texture_pending)) return 0;
            if (texture_pending) return 1;
            /* Original case3 enters FinishRoom only after every queued list
             * has been accepted. Reuse committed work on later attach retry. */
            if (!monitor_finish_room_work()) return 0;
            /* Source FinishRoom clears game/direction bits before resetting
             * collision. Later attach refusal reuses this generation's records. */
            if (!monitor_finish_collision()) return 0;
            {
                char camera_error[192];
                /* Source placement follows collision reset. Saved placement
                 * and room-change player control remain separate services. */
                if ((sys->cb_flg & 0x800000u) && !monitor_saved_start()) {
                    monitor_failure = "bhFinishRoom saved placement operand required";
                    return 0;
                }
                RecvxRoomPlayerPlacement *placement = &room_runtime.player_placement;
                if (room_player_attempted && room_player_committed != room_resource_generation) {
                    fprintf(stderr, "Monitor boundary=room.finish-player caller=%s generation=%llu "
                        "attempted=%llu committed=%llu partial_writes=retained replay=refused\n",
                        door_room_load_pending ? "bhInitRoomChangePlayer" : "bhSetPlayer",
                        (unsigned long long)room_resource_generation, (unsigned long long)room_player_attempted,
                        (unsigned long long)room_player_committed);
                    monitor_failure = "FinishRoom player prefix retained; retirement required before replay";
                    return 0;
                }
                if (room_player_committed != room_resource_generation) {
                room_player_attempted = room_resource_generation;
                /* Original saved/POS branch writes the prepared source player
                 * and actual SYS.plexwp before deriving native consumers. */
                if (monitor_saved_start() && !(sys->cb_flg & 0x800000u)) {
                    monitor_failure = "bhFinishRoom saved placement marker required";
                    return 0;
                }
                const RecvxPlayerPlacementBindings placement_binding = {
                    &room_runtime.state, &sys->cb_flg, &sys->ply_id, &sys->pos_no,
                    &sys->flr_no, sys->ply_pos, &sys->ply_ang,
                    sys->ply_stflg, sys->ply_wno, 4u,
                    sys->plexwp, sys->plhdwp, sys->pletcp, 124u, 32768u,
                    &player_actor.floor, &player_actor.previous_floor, &player_stflg, &player_weapon,
                    &player_collision_probe.radius_current, &player_collision_probe.radius_target
                };
                const int placed = recvx_room_actor_graph_place_player(enemy_work_owner,
                    &placement_binding, placement, camera_error, sizeof(camera_error));
                if (placed) {
                    fprintf(stderr, "Monitor boundary=room.finish-player-placement caller=bhFinishRoom room=%d/%d generation=%llu result=%d partial_writes=retained replay=refused reason=%s\n",
                        sys->stg_no, sys->rom_no, (unsigned long long)room_resource_generation,
                        placed, camera_error);
                    monitor_failure = "bhFinishRoom source player placement required";
                    return 0;
                }
                if (native_load_requested) {
                    native_load_applied = 1;
                    fprintf(stderr, "Monitor native saved player placement applied: xyz=%.6f,%.6f,%.6f angle=%d floor=%d source=SAVEFILE\n",
                        placement->position[0], placement->position[1], placement->position[2],
                        placement->angle_y, placement->floor);
                }
                /* Saved/POS placement resets the body probes and radii.
                 * Without POS the same session EXP0 still owns them. */
                memcpy(player_collision_probe.probe, placement->body_position,
                       sizeof(player_collision_probe.probe));
                memcpy(player_collision_probe.previous_probe, placement->previous_body_position,
                       sizeof(player_collision_probe.previous_probe));
                if (enemy_work_owner->player_position_retained) {
                    /* bhCheckFloorP reads EXP0.fpx/fpz before the motion reset. */
                    memcpy(player_collision_probe.forward_position, &enemy_work_owner->player_expansion->fpx,
                           sizeof(player_collision_probe.forward_position));
                } else {
                    memcpy(player_collision_probe.forward_position, placement->position,
                           sizeof(player_collision_probe.forward_position));
                }
                memcpy(player_collision_probe.stop_position, placement->start_position,
                       sizeof(player_collision_probe.stop_position));
                player_action_work.radius_padding = player_collision_probe.radius_target;
                /* Source placement owns EXP_WORK sp/pl before the return
                 * initializer; these are consumed by standing and camera. */
                memcpy(player_action_work.stop_position, placement->start_position,
                    sizeof(placement->start_position));
                player_action_work.camera_target_x = placement->exp_player_position[0];
                player_action_work.camera_target_z = placement->exp_player_position[2];
                player_action_work.camera_target_valid = 1;
                memset(&room_runtime.player_state, 0, sizeof(room_runtime.player_state));
                memcpy(room_runtime.player_state.position, placement->position,
                       sizeof(placement->position));
                room_runtime.player_state.angles[1] = placement->angle_y;
                if (enemy_work_owner->player_position_retained) {
                    room_runtime.player_state.angles[0] = enemy_work_owner->source.player.ax;
                    room_runtime.player_state.angles[2] = enemy_work_owner->source.player.az;
                }
                room_runtime.player_state.matrix[0] = room_runtime.player_state.matrix[5] =
                    room_runtime.player_state.matrix[10] = room_runtime.player_state.matrix[15] = 1.0f;
                room_runtime.player_state.matrix[12] = placement->position[0];
                room_runtime.player_state.matrix[13] = placement->position[1];
                room_runtime.player_state.matrix[14] = placement->position[2];
                if (recvx_room_entity_matrix(&room_runtime.player_state, NULL, 0,
                        camera_error, sizeof(camera_error))) {
                    fprintf(stderr, "Monitor room player matrix placement failed: %s\n", camera_error);
                    monitor_failure = "bhFinishRoom player matrix placement";
                    return 0;
                }
                monitor_bind_player_motion_bank(player_weapons.initialized ?
                    &player_weapons.motion : player_host ? &player_host->motion : NULL);
                player_actor.floor = placement->floor;
                player_actor.previous_floor = placement->previous_floor;
                /* Bind the host-owned EXP_WORK subset at the same room
                 * boundary as the source player placement.  This is state
                 * preparation only; the live control call remains gated by
                 * sp_flg/stflg in bhMainSequence. */
                player_action_work.status = player_stflg;
                player_floor_state.callback_flags = sys->cb_flg;
                const int player_setup = door_room_load_pending ?
                    recvx_player_room_attach_published(player_host, &player_actor, &player_action_work,
                        &room_runtime.player_state, player_workspace[9], 124,
                        &room_runtime.collision, &player_collision_probe, &player_floor_state,
                        &player_knife_work.attack_flags, camera_error, sizeof(camera_error)) :
                    recvx_player_initial_state_published(&player_actor, &player_action_work,
                        &room_runtime.player_state, room_runtime.state.grand,
                        32, player_hp, monitor_player_profile(),
                        (unsigned)(uint8_t)player_weapon, player_workspace[9], 124,
                        &player_knife_work.attack_flags, recvx_room_actor_graph_initial_player_floor,
                        enemy_work_owner, camera_error, sizeof(camera_error));
                if (door_room_load_pending) {
                    sys->cb_flg = (sys->cb_flg & ~0x08000200u) |
                        (player_floor_state.callback_flags & 0x08000200u);
                }
                /* Scalar projections consume the live owner even on refusal. */
                sys->player_flags2 = player_actor.flags2;
                sys->player_flags = player_action_work.flags;
                player_stflg = player_action_work.status;
                if (player_setup) {
                    fprintf(stderr, "Monitor boundary=room.finish-player caller=%s room=%d/%d "
                        "generation=%llu result=%d room_change=%u attack=0x%08x flags=0x%08x floor=%d "
                        "partial_writes=retained replay=refused reason=%s\n",
                        door_room_load_pending ? "bhInitRoomChangePlayer" : "bhSetPlayer",
                        sys->stg_no, sys->rom_no, (unsigned long long)room_resource_generation,
                        player_setup, door_room_load_pending ? 1u : 0u, player_knife_work.attack_flags,
                        player_action_work.flags, player_floor_state.floor_index, camera_error);
                    monitor_failure = "bhSetPlayer action owner";
                    return 0;
                }
                if(recvx_room_actor_graph_player_texture_bind(enemy_work_owner,player_host,1)) {
                    monitor_failure="FinishRoom player texture identity required";return 0;
                }
                if (monitor_saved_start()) {
                    /* Source bhFinishRoom applies saved placement before mode0
                     * dispatch. Keep the existing native final-POS bridge here;
                     * the partial initial scalar adapter snaps to grand, so
                     * restore authoritative SAVEFILE POS before body/camera/Event.
                     * Do not re-run initial_state after this final publication. */
                    memcpy(room_runtime.player_state.position, placement->position,
                        sizeof(placement->position));
                    room_runtime.player_state.angles[1] = placement->angle_y;
                    player_actor.floor = placement->floor;
                    player_actor.previous_floor = placement->previous_floor;
                    player_action_work.status =
                        sys->ply_stflg[(unsigned)(uint8_t)sys->ply_id] | 0x40000000u;
                    if(player_hp>=0 && recvx_actor_player_full_hp())
                        player_action_work.status &= ~(unsigned)RECVX_POISON_MASK;
                    room_runtime.player_state.status_flags = player_action_work.status;
                    memcpy(player_action_work.stop_position, placement->start_position,
                        sizeof(placement->start_position));
                    player_action_work.camera_target_x = placement->global_position[0];
                    player_action_work.camera_target_z = placement->global_position[2];
                    player_action_work.camera_target_valid = 1;
                    if (recvx_room_actor_graph_restore_saved_player_floor(enemy_work_owner,
                            placement, camera_error, sizeof(camera_error))) {
                        monitor_failure = "saved player final placement source floor";
                        return 0;
                    }
                    if (recvx_room_entity_matrix(&room_runtime.player_state, NULL, 0,
                            camera_error, sizeof(camera_error))) {
                        monitor_failure = "saved player final placement matrix";
                        return 0;
                    }
                }
                if (door_room_load_pending) {
                    /* Publish the source floor scan before binding/initializing
                     * the destination Event, not on the first movable frame. */
                    sys->cb_flg = (sys->cb_flg & ~0x08000200u) |
                        (player_floor_state.callback_flags & 0x08000200u);
                    sys->player_flags2 = player_actor.flags2;
                }
                sys->player_flags = player_action_work.flags;
                if (door_room_load_pending)
                    fprintf(stderr, "Monitor room-change EXP1 reset: bytes=124 source=bhInitRoomChangePlayer unrelated_bytes=retained partial_writes=retained ancillary_tail=pending\n");
                player_stflg = player_action_work.status;
                fprintf(stderr, "Monitor player action owner bound: flags=0x%08x weapon_type=%u "
                        "weapon=%u damage=%u floor=%d workspace8=124 workspace9=124\n",
                        player_action_work.flags, (unsigned)player_action_work.weapon_type,
                        (unsigned)player_action_work.weapon_number,
                        (unsigned)player_action_work.damage_level, player_actor.floor);
                /* bhSetPlayer advances its first motion by mtn_add before
                 * calculating the body. Saved final POS is already published. */
                if (!door_room_load_pending && recvx_player_body_step(player_host,
                        &player_actor, player_actor.motion_add, room_runtime.player_state.matrix,
                        camera_error, sizeof(camera_error))) {
                    fprintf(stderr, "Monitor initial player pose rejected: %s\n", camera_error);
                    monitor_failure = "room player initial body pose required";
                    return 0;
                }
                /* The room camera is prepared after the source body/model
                 * prefix and before bhCheckCut(1), using the live source floor. */
                if (!door_room_load_pending &&
                    !monitor_prepare_room_player_camera(placement, camera_error, sizeof(camera_error)))
                    return 0;
                /* PS2 bhSetPlayer executes bhCalcModel -> bhCheckCut(1)
                 * before MothEgg/SubPack/PlyPchInit.  Keep the forced CUT
                 * caller on the prepared player/camera owners; the door
                 * return initializer has a distinct source order and does
                 * not call bhCheckCut here. */
                if (!door_room_load_pending) {
                    if (recvx_camera_check_player_cut_forced(&room_runtime,
                            placement->global_position, placement->floor,
                            &player_action_work, camera_error, sizeof(camera_error))) {
                        fprintf(stderr, "Monitor initial player CUT rejected: caller=bhSetPlayer(1) reason=%s\n",
                                camera_error);
                        monitor_failure = "bhSetPlayer forced CUT owner";
                        return 0;
                    }
                }
                if (player_weapons.control_failed) {
                    monitor_failure="room entry equipment hands retained source prefix";
                    return 0;
                }
                if (player_weapons.initialized && recvx_player_weapon_pose(
                        &player_weapons, camera_error, sizeof(camera_error))) {
                    fprintf(stderr, "Monitor initial player hand pose rejected: %s\n", camera_error);
                    monitor_failure = "room player initial hand pose required";
                    return 0;
                }
                if (recvx_room_actor_graph_prepare_moth_eggs(enemy_work_owner,
                        room_resource_generation, player_stflg, camera_error, sizeof(camera_error))) {
                    fprintf(stderr,"Native boundary failure: boundary=moth.egg.entry-request caller=bhCheckMothEgg "
                        "room=%d/%d generation=%llu frame=%d status=0x%08x reason=%s\n",
                        sys->stg_no,sys->rom_no,(unsigned long long)room_resource_generation,
                        sys->eor_ct,player_stflg,camera_error);
                    monitor_failure="FinishRoom moth egg request owner required";
                    return 0;
                }
                if(!monitor_check_subpack(door_room_load_pending ?
                        "bhInitRoomChangePlayer/bhCheckSubPack" : "bhSetPlayer/bhCheckSubPack",0))return 0;
                /* bhInitRoomChangePlayer restores obwp[2].lkwkp to plp.
                 * The player object persists across room overwrite, so an enemy
                 * link must not resolve the same slot in the destination room.
                 * Source leaves node/offset/flags/motion/history untouched. */
                if (door_room_load_pending && player_hair.installed)
                    monitor_head_release_enemy();
                /* Both original bhSetPlayer and bhInitRoomChangePlayer reserve
                 * PP_WORK here. The prepared destination owner survives attach;
                 * continuous consumers borrow this accepted work, never reset it. */
                if (recvx_room_actor_graph_initialize_player_pouch(enemy_work_owner,
                        room_resource_generation, bhGetFreeMemory, &player_pouch_state,
                        camera_error, sizeof(camera_error))) {
                    fprintf(stderr, "Monitor boundary=room.player-pouch caller=PlyPchInit generation=%llu reason=%s partial_writes=retained replay=refused\n",
                        (unsigned long long)room_resource_generation, camera_error);
                    monitor_failure = "FinishRoom player pouch owner initialization required";
                    return 0;
                }
                if (!door_room_load_pending && !monitor_room_checkpoint()) return 0;
                /* bhSetPlayer tail: arm O_WORK flags select alternate Hokan
                 * angle order, independently of model visibility flags. */
                if (!player_host->model_count ||
                    player_host->models[0].model.object_count <= 11u ||
                    !player_host->models[0].work) {
                    monitor_failure = "bhSetPlayer arm Hokan work owner";
                    return 0;
                }
                player_host->models[0].work[7].flags |= 8u;
                player_host->models[0].work[11].flags |= 8u;
                if (door_room_load_pending &&
                    !monitor_prepare_room_player_camera(placement, camera_error, sizeof(camera_error)))
                    return 0;
                fprintf(stderr, "Monitor room player placed: position=%u xyz=%.6f,%.6f,%.6f angle=%d floor=%d previous_floor=%d finish_room=pending\n",
                        sys->pos_no, placement->position[0], placement->position[1], placement->position[2],
                        placement->angle_y, placement->floor, placement->previous_floor);
                room_player_committed = room_resource_generation;
                } /* Accepted attachment is reused by later camera/Event retries. */
                fprintf(stderr,
                        "Monitor room camera: cut=%u position=%u floor=%d eye=%.5f,%.5f,%.5f "
                        "angles=%d/%d/%d perspective=%d snapshot=true\n",
                        room_runtime.camera.cut_index, sys->pos_no, placement->floor, room_runtime.camera.px,
                        room_runtime.camera.py, room_runtime.camera.pz,
                        room_runtime.camera.ax, room_runtime.camera.ay,
                        room_runtime.camera.az, room_runtime.camera.perspective);
            }
            /* Capture the source New Game branch before bhFinishRoom clears
             * ss_flg bit 0x100. The marker is host-owned and remains valid
             * for the immediately following bhInitEvent prelude. */
            if (!sys->room_finish_committed)
                sys->room_finish_new_game = (sys->ss_flg & 0x100u) ? 1u : 0u;
            if (sys->room_finish_new_game && !sys->room_finish_committed) {
                if (!recvx_monitor_finish_room_new_game()) {
                    monitor_failure = "bhFinishRoom New Game tail";
                    return 0;
                }
                fprintf(stderr, "Monitor room fade requested: alpha=%.0f target=%.0f duration=10 counter=%.0f cb=0x%08x advancement=pending Game-task\n",
                        sys->fade_an, sys->fade_ap, sys->fade_ct, sys->cb_flg);
            }
            if (door_room_load_pending && !sys->room_finish_committed && !monitor_finish_room_change()) {
                monitor_failure = "bhFinishRoom room-change tail"; return 0;
            }
            if (sys->cb_flg & 0x80u) {
                if ((unsigned char)sys->ply_id >= 4u || sys->cng_pid < 0 || sys->cng_pid >= 4 ||
                    player_change_generation) {
                    monitor_failure = "Monitor player-change profile/attempt owner required"; return 0;
                }
                player_change_generation = room_resource_generation;
            }
            if (!fv_MonitorPlayerChangeBegin(mode)) {
                player_change_failure = monitor_failure ? monitor_failure : "Monitor player-change retirement prefix retained";
                return 0;
            }
            if (((*mode >> 8) & 255u) == 4u) return 1;
            } /* case3 FinishRoom and optional deferred profile handoff */
            /* Yield before Event binding: shared file/Vsync services resume the
             * same room request without replaying the committed player tail. */
            game_sound_context.disc = source;
            game_sound_context.random_state = &sys->random_state;
            game_sound_context.source_ss_flg = sys->ss_flg;
            game_sound_context.player_id = monitor_player_profile();
            if (room_sound_resume.bank_accepted &&
                room_sound_resume.bank_generation != room_resource_generation) {
                monitor_sound_request_result(-2, "FinishRoom sound bank generation changed");
                return 0;
            }
            game_sound_context.room_sound_key = room_sound_resume.bank_accepted ?
                room_sound_resume.bank_key : native_load_sound_valid ? native_load_sound_key : door_room_sound_key;
            game_sound_context.room_bank_state = NULL;
            /* FinishRoom can yield after bank acceptance and Vsync can finish
             * its request before the next attachment attempt. Rebind the same
             * key; only the first initial binding may consume the room case. */
            const int room_sound_ready = door_room_load_pending || room_sound_resume.bank_accepted || native_load_sound_valid ?
                recvx_game_sound_prepare_room(&game_sound_context) :
                monitor_sound_prepare_room(&game_sound_context,
                    (unsigned)(uint8_t)sys->stg_no, (unsigned)(uint8_t)sys->rom_no);
            if (room_sound_ready == RECVX_GAME_SOUND_WAITING) return 1;
            if (room_sound_ready != 0) {
                monitor_sound_request_result(room_sound_ready, "room MIDI bank binding");
                fprintf(stderr, "Monitor room MIDI bank required: key=%u result=%d\n",
                        game_sound_context.room_sound_key, room_sound_ready);
                return 0;
            }
            /* Pin the accepted target across donor read yields. Task 21
             * must rebind that key without consuming another room case. */
            room_sound_resume.bank_key = game_sound_context.room_sound_key;
            room_sound_resume.bank_generation = room_resource_generation;
            room_sound_resume.bank_accepted = 1u;
            if (native_load_enemy_shot.archive) {
                const int restored = recvx_game_sound_restore_shot(&game_sound_context, &native_load_enemy_shot);
                if (restored == RECVX_GAME_SOUND_WAITING) return 1;
                if (restored) {
                    monitor_sound_request_result(restored, "room.checkpoint.enemy-shot");
                    return 0;
                }
                fprintf(stderr, "Monitor boundary=room.checkpoint.enemy-shot generation=%llu "
                    "room_key=%u source=%u/%u result=accepted\n",
                    (unsigned long long)room_resource_generation, game_sound_context.room_sound_key,
                    native_load_enemy_shot.archive, native_load_enemy_shot.key);
                memset(&native_load_enemy_shot, 0, sizeof(native_load_enemy_shot));
            }
            room_sound_resume.enemy_shot = recvx_game_sound_inherited_shot();
            native_load_sound_valid=0;
            /* bhPushGameData runs before this bank is accepted. Complete its
             * sound sidecar now, at the actual same-room acceptance boundary;
             * a retry must not consume the default case0 for this room. */
            if(retry_checkpoint.valid && retry_checkpoint.generation==room_resource_generation) {
                retry_checkpoint.sound_key=room_sound_resume.bank_key;
                retry_checkpoint.enemy_shot = room_sound_resume.enemy_shot;
                retry_checkpoint.sound_valid=1u;
            }
            if (recvx_event_bind(&room_view, &event_runtime) != RECVX_EVENT_DONE) {
                fprintf(stderr, "Monitor event binding failed: %s\n", event_runtime.error);
                monitor_failure = "room event runtime binding";
                return 0;
            }
            /* The marker belongs to the newly bound room, not the previous
             * scenario. Monitor case 10 initializes events after every load. */
            event_initialized = 0;
            event_runtime.room = &room_runtime;
            event_runtime.event_vibration_mode = &EventVibrationMode;
            event_runtime.start_vibration = recvx_title_event_vibration;
            event_runtime.random_state = &sys->random_state;
            event_runtime.trace_arms_check = recvx_system_frame_diagnostics() != 0;
            event_runtime.diagnostic_screen_saver_mode = &sys->ssv_md0;
            event_runtime.player_state = &room_runtime.player_state;
            event_runtime.player_actor = &player_actor;
            event_runtime.player_pose = player_host && player_host->model_count ?
                player_host->models[0].pose : NULL;
            event_runtime.player_work = player_host && player_host->model_count ?
                player_host->models[0].work : NULL;
            event_runtime.player_work_count = player_host && player_host->model_count ?
                player_host->models[0].model.object_count : 0u;
            room_runtime.player_model_work = player_host && player_host->model_count ?
                player_host->models[0].work : NULL;
            room_runtime.player_model_work_count = event_runtime.player_work_count;
            room_runtime.equipment_parent_generation = room_resource_generation;
            room_runtime.equipment_parent_scalar = monitor_equipment_parent_scalar;
            room_runtime.equipment_parent_work = monitor_equipment_parent_work;
            room_runtime.equipment_parent_bound = 1u;
            event_runtime.player_stop_position = player_action_work.stop_position;
            event_runtime.player_head_workspace = sys->plhdwp;
            event_runtime.player_action_workspace = sys->plexwp;
            event_runtime.player_action_workspace_size = 124u;
            event_runtime.player_motion_bank = player_weapons.initialized ?
                &player_weapons.motion : &player_host->motion;
            event_runtime.player_motion_model_links = monitor_player_event_motion;
            event_runtime.player_model = monitor_player_event_model;
            event_runtime.player_stand = monitor_player_event_stand;
            event_runtime.player_reset = monitor_player_event_reset;
            event_runtime.player_object_link = monitor_player_object_link;
            event_runtime.enemy_object_link = monitor_enemy_object_link;
            event_runtime.player_head_link_applied = monitor_player_head_link_applied;
            event_runtime.room_object_link = monitor_room_object_link;
            event_runtime.object_scalar_field = monitor_event_object_scalar;
            event_runtime.object_nodes = monitor_event_object_nodes;
            event_runtime.object_root = monitor_event_object_root;
            event_runtime.object_pose = monitor_event_object_pose;
            event_runtime.object_work = monitor_event_object_work;
            event_runtime.object_alpha = monitor_event_object_alpha;
            event_runtime.object_model = monitor_event_object_model;
            event_runtime.object_motion_fields = monitor_event_object_motion_fields;
            event_runtime.object_motion_sample = monitor_event_object_motion_sample;
            event_runtime.object_mutable_work = monitor_event_object_mutable_work;
            event_runtime.effects = &effect_instances;
            event_runtime.effect_work_snapshot=monitor_event_effect_snapshot;
            event_runtime.effect_work_snapshot_context=NULL;
            event_runtime.player_status_flags = &player_stflg;
            event_runtime.claire_saved_status = &sys->ply_stflg[0];
            event_runtime.player_action_flags = &player_action_work.flags;
            event_runtime.player_flags2 = &player_actor.flags2;
            /* bhSetDispObj writes the live player model flags consumed by
             * the native body/ponytail presentation gate. */
            event_runtime.player_model_flags = &room_runtime.player_state.model_flags;
            event_runtime.player_items = &sys->itm[(unsigned char)sys->ply_id * 16u];
            event_runtime.inventory_items = sys->itm;
            event_runtime.inventory_item_count = sizeof(sys->itm) / sizeof(sys->itm[0]);
            event_runtime.interaction_item_id = &player_interaction_item_id;
            inventory_work.pip = &sys->itm[(unsigned char)sys->ply_id * 16u];
            event_runtime.player_weapon_number = (uint8_t *)&player_weapon;
            event_runtime.player_saved_weapon_number =
                (uint8_t *)&sys->ply_wno[(unsigned char)sys->ply_id];
            event_runtime.player_action_weapon_number = &player_action_work.weapon_number;
            event_runtime.player_sleep_count = &player_sleep_tail;
            event_runtime.hand_change_saved_weapon = &event_hand_change_saved_weapon;
            event_runtime.player_menu_modes[0] = &sys->mn_mode0;
            event_runtime.player_menu_modes[1] = &sys->mn_mode1;
            event_runtime.player_menu_modes[2] = &sys->mn_mode2;
            event_runtime.player_menu_modes[3] = &sys->mn_mode3;
            event_runtime.stage = (uint8_t)sys->stg_no;
            event_runtime.room_number = (uint8_t)sys->rom_no;
            event_runtime.room_case = (uint8_t)sys->rcase;
            event_runtime.room_case_owner = (uint8_t *)&sys->rcase;
            event_runtime.set_room_sound_case = recvx_game_sound_set_room_case;
            event_runtime.set_door = monitor_event_set_door;
            event_runtime.position_number = sys->pos_no;
            event_runtime.saved_event_positions = sys->evt_posno;
            event_runtime.saved_event_position_count = sizeof(sys->evt_posno);
            event_runtime.player_id = (uint8_t)sys->ply_id;
            event_runtime.player_change_owner = &sys->cng_pid;
            event_runtime.costume_owner = &sys->costume;
            event_runtime.game_mode = sys->gm_mode;
            event_runtime.hard_story = (uint8_t)(sys->hard_story && !sys->gm_mode && !merc_title_session);
            if (sys->gm_mode == 3) event_runtime.battle_service = monitor_battle_service;
            event_runtime.effect_slow = &sys->ef_slow;
            event_runtime.stage_timer = &sys->standby_time;
            event_runtime.set_countdown = monitor_countdown_set;
            event_runtime.player_hp = &player_hp;
            event_runtime.play_bgm_ex = duel_generation ? monitor_duel_bgm : recvx_game_sound_play_bgm_ex;
            event_runtime.play_bgm2 = recvx_game_sound_play_bgm2;
            event_runtime.background_se_on2 = recvx_game_sound_background_se_on2;
            event_runtime.background_se_on2_context = &game_sound_context;
            event_runtime.background_se_off2 = recvx_game_sound_background_se_off2;
            event_runtime.background_se_off2_context = &game_sound_context;
            event_runtime.retry_point = monitor_event_retry_point;
            event_runtime.retry_point_context = NULL;
            event_runtime.stop_bgm = recvx_game_sound_stop_bgm;
            event_runtime.stop_bgm2 = recvx_game_sound_stop_bgm2;
            event_runtime.background_se_off = recvx_game_sound_background_se_off;
            event_runtime.background_se_on = recvx_game_sound_background_se_on;
            event_runtime.play_bgm_context = &game_sound_context;
            event_runtime.set_fade = monitor_set_fade;
            event_runtime.set_fade_context = NULL;
            event_runtime.call_sys_se = recvx_system_sound_call_sys_se;
            event_runtime.call_sys_se_context = NULL;
            event_runtime.voice_wait = recvx_voice_runtime_wait;
            event_runtime.voice_wait_context = NULL;
            event_runtime.voice_on = duel_generation ? monitor_duel_voice : recvx_voice_runtime_on;
            event_runtime.voice_on_context = NULL;
            event_runtime.voice_start = recvx_voice_runtime_start;
            event_runtime.voice_start_context = NULL;
            event_runtime.voice_snapshot = monitor_event_voice_snapshot;
            event_runtime.voice_snapshot_context = NULL;
            event_runtime.adx_play_flag = monitor_event_adx_play_flag;
            event_runtime.adx_play_flag_context = NULL;
            event_runtime.voice_off = recvx_voice_runtime_off;
            event_runtime.voice_off_context = NULL;
            event_runtime.play_native_se = recvx_game_sound_native_event;
            event_runtime.play_game_se = recvx_game_sound_play_event;
            event_runtime.play_game_se_context = &game_sound_context;
            event_runtime.call_foot_se = monitor_event_foot_se;
            event_runtime.call_foot_se_context = &game_sound_context;
            event_runtime.midi_slot_set = monitor_event_midi_slot_set;
            event_runtime.midi_slot_set_context = NULL;
            event_runtime.register_object_se = monitor_event_register_object_se;
            event_runtime.register_object_se_context = &game_sound_context;
            event_runtime.release_object_se = recvx_game_sound_release_object;
            event_runtime.release_object_se_context = &game_sound_context;
            event_runtime.stop_game_se = recvx_game_sound_stop_event;
            event_runtime.stop_game_se_context = &game_sound_context;
            event_runtime.play_enemy_se = recvx_game_sound_play_enemy_event;
            event_runtime.play_enemy_se_context = &game_sound_context;
            event_runtime.stop_enemy_se = recvx_game_sound_stop_enemy_event;
            event_runtime.stop_enemy_se_context = &game_sound_context;
            event_runtime.sound_control = recvx_game_sound_user_control;
            event_runtime.sound_control_context = &game_sound_context;
            event_runtime.message = &message_runtime;
            event_runtime.source_camera_flags = &cam.flg;
            event_runtime.source_camera_number = &cam.evc_no;
            event_runtime.source_camera_keyframe = &cam.keyf_no;
            event_runtime.source_camera_pe_ax = &cam.pe_ax;
            event_runtime.source_camera_pe_pers = &cam.pe_pers;
            event_runtime.source_camera_axp = &cam.axp;
            event_runtime.source_camera_ax = &cam.ax;
            event_runtime.source_fixed_camera_number = &sys->fixcno;
            event_runtime.set_camera = monitor_set_camera;
            event_runtime.init_camera = monitor_init_camera;
            event_runtime.camera_offset = monitor_camera_offset;
            event_runtime.pause_camera = monitor_pause_camera;
            event_runtime.set_fixed_camera = monitor_set_fixed_camera;
            event_runtime.player_kaidan_motion = monitor_player_kaidan_motion;
            event_runtime.player_kaidan_motion_context = NULL;
            event_runtime.explosion_effect = monitor_event_explosion;
            event_runtime.explosion_effect_context = NULL;
            event_runtime.weapon_fire = monitor_event_weapon_fire;
            event_runtime.weapon_casing = monitor_event_weapon_casing;
            event_runtime.clear_casings = monitor_clear_casings;
            event_runtime.clear_weapon_effect_expansion = monitor_clear_weapon_effect_expansion;
            event_runtime.procedural_effect = monitor_procedural_effect;
            event_runtime.procedural_effect_context = NULL;
            event_runtime.hit_particle=monitor_hit_particle;
            event_runtime.hit_particle_context=NULL;
            event_runtime.weapon_fire_context = NULL;
#ifdef RECVX_MOVIE_DECODER
            event_runtime.movie_check = recvx_movie_runtime_active;
            event_runtime.movie_time = recvx_movie_runtime_time;
#endif
            /* bhCk reads the hit record index published by bhCheckFloorP,
             * independently of the actor's floor/ground-table index. */
            event_runtime.floor_index = (uint32_t)player_floor_state.floor_index;
            event_runtime.flags[1] = (RecvxEventFlags){sys->event_flags, 32};
            event_runtime.flags[2] = (RecvxEventFlags){sys->key_flags, 32};
            event_runtime.flags[3] = (RecvxEventFlags){sys->edit_flags, 32};
            event_runtime.flags[4] = (RecvxEventFlags){&sys->room_flags, 1};
            event_runtime.flag_word_read = monitor_flag_word_read;
            event_runtime.flag_word_context = NULL;
            event_runtime.flags[5] = (RecvxEventFlags){&sys->state_flags, 1};
            event_runtime.flags[6] = (RecvxEventFlags){&sys->sp_flg, 1};
            event_runtime.flags[7] = (RecvxEventFlags){sys->item_flags, 32};
            event_runtime.flags[8] = (RecvxEventFlags){sys->map_flags, 32};
            event_runtime.flags[9] = (RecvxEventFlags){sys->ic_flg, 16};
            event_runtime.flags[10] = (RecvxEventFlags){&sys->cb_flg, 1};
            event_runtime.map_parameters = sys->mp_prm;
            event_runtime.cinema_target = &sys->cine_ap;
            event_runtime.cinema_current = &sys->cine_an;
            event_runtime.flags[11] = (RecvxEventFlags){&sys->gm_flg, 1};
            event_runtime.background_count = &sys->bcl_ct;
            event_runtime.fog_color = &sys->fog_color;
            event_runtime.flags[12] = (RecvxEventFlags){&sys->ts_flg, 1};
            _Static_assert(offsetof(RecvxTitleSystem, gov_md3) ==
                offsetof(RecvxTitleSystem, gov_md0) + 3u, "Game Over mode bytes must be contiguous");
            event_runtime.gameover_modes = &sys->gov_md0;
            event_runtime.flags[13] = (RecvxEventFlags){&sys->player_flags, 1};
            event_runtime.flags[14] = (RecvxEventFlags){&player_stflg, 1};
            event_runtime.flags[15] = (RecvxEventFlags){&player_actor.flags2, 1};
            event_runtime.flags[16] = (RecvxEventFlags){&sys->ssd_flg, 1};
            /* Apply availability only to bhCk. Writes always target live SYS. */
            if (sys->gm_mode == 3 && sys->stg_no == 5 && sys->rom_no == 50 && !sys->rcase) {
                event_runtime.battle_selection_mask = 0x7cu;
                battle_card=0;
                crossbow_triple=0;fire_mode_notice=fire_mode_request=0;
                battle_view=-1;
                recvx_monitor_set_shoulder_view(0);
                battle_confirm=BattleBrowsing;
            }
            /* Production New Game reaches bhInitEvent in this same Monitor
             * state after bhFinishRoom, before the next task scan. */
            if (door_room_load_pending && !sys->room_finish_committed && !monitor_finish_room_change()) {
                monitor_failure = "bhFinishRoom room-change tail";
                return 0;
            }
            if (door_room_load_pending ||
                (sys->room_finish_new_game && sys->room_finish_committed)) {
                if (!room_runtime.actor_graph_owner && !monitor_attach_actor_graph()) {
                    monitor_failure = "bhInitEvent actor graph binding";
                    return 0;
                }
                /* bhInitEvent's command-3 prefix immediately runs the source
                 * enemy controller.  The destination room is fully attached
                 * at this point, but publication is intentionally delayed
                 * until the initializer succeeds.  Prepare the same shared
                 * camera/occlusion owner before entering the source family;
                 * otherwise RequestEnemySe observes the previous room's
                 * camera_valid=0 and turns an ordinary door arrival into a
                 * required-service failure. */
                if (!recvx_monitor_sound_camera_tick()) {
                    monitor_failure = "bhInitEvent sound camera owner";
                    return 0;
                }
                if (!recvx_monitor_init_event()) {
                    /* Original FinishRoom and init-event writes stay committed.
                     * Actor/effect/audio owners cannot be restored independently. */
                    monitor_failure = "bhInitEvent production prelude";
                    return 0;
                }
                room_sound_resume.generation = room_resource_generation;
                room_sound_resume.door = door_room_load_pending != 0;
                sys->sdm_flg |= 1u;
                sys->effect_flags |= 1u;
                sys->ts_flg |= 0x180u;
                *mode = (*mode & ~0xff00u) | 0xb00u;
                /* Initial entry uses the no-door task11 completion seam too. */
                if (!door_room_load_pending) {
                    sys->door_mode = 10;
                    sys->ts_flg &= ~0x800u;
                    sys->tk_flg |= 0x800u;
                }
            }
            fprintf(stderr,
                    "Monitor event runtime bound: base=0x%x scd0=0x%x scd1=0x%x event_slots=%u execution=%s prerequisites=%s\n",
                    event_runtime.room_offset, event_runtime.scenario[0],
                    event_runtime.scenario[1], event_runtime.table_words-2u,
                    event_initialized ? "initialized" : "pending",
                    event_initialized ? "complete" : "bhFinishRoom/bhControlEnemy");
            if (!room_runtime.actor_graph_owner && !monitor_attach_actor_graph())
                return 0;
            fprintf(stderr,
                    "Monitor room attached: model_objects=%u geometry_vertices=%u "
                    "geometry_indices=%u runtime_models=%u textures=%u "
                    "event_valid=%u host_view=true\n",
                    room_model_summary.object_count, room_geometry.vertex_count,
                    room_geometry.index_count, room_runtime.model_count,
                    room_runtime.registered_texture_count, room_runtime.event_pointer_valid);
            /* Publish pointers and room scalar mirrors only after collision,
             * placement, camera and event binding have all succeeded. */
            sys->room_view = &room_view;
            sys->room_geometry = &room_geometry;
            sys->room_runtime = &room_runtime;
            sys->room_player_placement = &room_runtime.player_placement;
            sys->room_model_objects = room_model_summary.object_count;
            sys->room_geometry_vertices = room_geometry.vertex_count;
            sys->room_geometry_indices = room_geometry.index_count;
            room_publication_generation = room_resource_generation;
            recvx_room_prefetch_seed(room_prefetch,&room_view,(unsigned)(uint8_t)sys->stg_no,
                (unsigned)(uint8_t)sys->rom_no,(unsigned)(uint8_t)sys->rcase);
            if (door_room_load_pending) {
                /* Attach is accepted, but bhExitDoor still owns fallible GPU
                   retirement. Keep Game/Event/input closed until that owner
                   permits the source reveal callback to retire. */
                sys->sp_flg=0x48u|(sys->sp_flg&0x200u);
                sys->ts_flg|=0x180u;
            }
            /* Original case10 already retired ss_flg0x200. Keep the host
             * SAVEFILE placement request until the room consumer accepts it. */
            if (title_return_owner.active) title_return_owner.placed = 1;
            if (native_load_requested && native_load_applied) {
                room_sound_resume.saved_entry = !room_sound_resume.door;
                sys->countdown_reloading = 0;
                native_load_requested = 0;
            }
            if (merc_title_session && recvx_monitor_merc_view() == RECVX_MERC_FIRST_PERSON) {
                if (recvx_event_select_player_eye(&event_runtime) != 1) {
                    monitor_failure = "merc.entry.player-eye";
                    return 0;
                }
                recvx_camera_set_persistent_eye(1);
            }
            monitor_phase = 9;
            door_room_load_pending = 0;
            return 1;
        }
        /* The original scheduler continues with room-bound tasks after the
         * attachment. Keep this host seam live while later task services are
         * added, rather than converting a valid room state into a false
         * required-service failure on the next frame. */
        if (monitor_phase >= 9)
            return 1;
        monitor_failure = "bhReadWeaponData x64 runtime parser";
        return 0;
    }
    if ((*mode & 255u) == 1u || (*mode & 255u) == 0u) {
        const unsigned submode = (*mode >> 8) & 255u;
        if (submode <= 3u) return fv_MonitorStartup(mode);
        if (submode == 4u || submode == 5u) {
            if (!fv_MonitorInitialize(mode)) return 0;
            if (((*mode >> 8) & 255u) == 6u) {
                /* Source skips AllItemInit after native SAVEFILE restoration. */
                if (monitor_saved_start()) sys->item_initialized_words = item_initialized_words = 384;
                startup_owner.initialized = 1;
                monitor_player_boundary = 1;
                monitor_phase = 4; /* Remaining case6/7 player read adapter. */
            }
            return 1;
        }
        monitor_failure = "Monitor startup submode/title-return consumer required";
        return 0;
    }
    monitor_failure = "Monitor startup execution kind malformed";
    return 0;
}

#include "item_load_host.inc"

static int monitor_inventory_task_tick(void);
static int monitor_inventory_status_tick(void);
static int monitor_itemselect_task(void);
static int monitor_itemselect_status(void);
static int monitor_itemselect_casings(void);
static int monitor_itemselect_fade(void);
static unsigned inventory_close_pending;
/* Pinned njPrintSize is empty. Preserve that original empty behavior; no
 * debug font/device state is fabricated or counted as an adopted body. */
static void monitor_itemselect_print_size(unsigned size) {(void)size;}
static void monitor_itemselect_fog(int enabled) {movie_fog=enabled;}

static int monitor_inventory_enter(void)
{
    if (!sys || !inventory_palettes.active || !inventory_texture_count ||
        !inventory_work.pip || !sys->memp || !(sys->ts_flg & 0x200u) ||
        inventory_work.subscreenmode || !recvx_system_sound_healthy()) return 0;
    if ((sys->cb_flg & 0x180000u)==0x180000u ||
        ((sys->cb_flg&0x180000u) && !(sys->cb_flg&0x40000u))) {
        monitor_failure = "ItemTaskCheck ambiguous special box selector";
        return 0;
    }
    return monitor_inventory_task_tick();
}

static int monitor_inventory_prepare_close(float centers[12][6])
{
    for (unsigned i=0; i<12u; ++i)
        for (unsigned j=0; j<6u; ++j)
            if (!isfinite(cen_pos[i][j])) {
                monitor_failure="StatusCancel current center malformed";return 0;
            }
    memcpy(centers,cen_pos,sizeof(cen_pos));
    return 1;
}

static int monitor_inventory_room_backup(void);
static size_t monitor_inventory_package_size(void);
static int monitor_inventory_package_prepare(void);
static int monitor_inventory_room_release(void);
static int monitor_inventory_sbs_initialize(void);
/* Generated mode7 control precedes the computer service definitions. */
static int sp_monitor_healthy(void);
static int sp_monitor_file_status(void);
static int sp_monitor_backup(void);
static size_t sp_monitor_package_size(void);
static int sp_read_submit(void);
static int sp_monitor_has_room_texture(void);
static int sp_monitor_release_room(void);
static int sp_monitor_collect(void);
static void sp_monitor_clear_ot(void);
static int sp_monitor_draw_fade(void);
static void sp_monitor_ready(void);
/* Manual retirement and last-ribbon consumption can run outside the normal
 * menu refresh. Track the equipped record by its stable ItemSort rank.
 * Even two identical guns can occupy different slots. */
static int monitor_erase_bag_item(uint32_t *bag, unsigned slot, uint8_t check, uint16_t *boundary)
{
    if (!bag || !boundary || !slot || slot >= 12u || bag[0] >= 12u || bag[0] == slot)
        return 0;
    const unsigned equipped = bag[0];
    if (slot == 1u) {
        /* The fixed item is outside both passes of ItemSort. */
        bag[1] = 0;
        return 1;
    }
    unsigned destination = equipped;
    if (equipped >= 2u) {
        const unsigned id = (bag[equipped] >> 16) & 255u;
        if (!id || id >= 156u) return 0;
        const unsigned priority = recvx_source_inventory_item_types[id] & 0x100u;
        destination = 2u;
        for (unsigned i = 2u; i < 12u; ++i) {
            const unsigned other = (bag[i] >> 16) & 255u;
            if (i == slot || !other || other >= 156u) continue;
            const unsigned group = recvx_source_inventory_item_types[other] & 0x100u;
            if (group > priority || (group == priority && i < equipped)) ++destination;
        }
    }
    /* EraseItem sorts only for an earlier slot. Finish the other case here
     * before returning the bag to a different owner. Keep any failure prefix. */
    if (recvx_source_inventory_erase_live(bag, slot, check, boundary)) return 0;
    if (slot >= equipped && recvx_source_inventory_sort_live(bag, check, boundary)) return 0;
    bag[0] = destination;
    return 1;
}

#include "file_view_host.inc"

static void monitor_encode_system(unsigned char *config)
{
    memset(config, 0, RECVX_PS2_CONFIG_PAYLOAD_SIZE);
    memcpy(config + 0x00, &sys->ssd_ver, 4);
    memcpy(config + 0x04, &sys->ssd_flg, 4);
    memcpy(config + 0x08, &sys->ssd_reserve, 4);
    config[0x0c] = (unsigned char)sys->keytype;
    config[0x0d] = (unsigned char)sys->adjust_x;
    config[0x0e] = (unsigned char)sys->adjust_y;
    config[0x0f] = (unsigned char)sys->vibration;
    memcpy(config + 0x10, sys->best_tm, sizeof(sys->best_tm));
    const uint32_t checksum = recvx_ps2_payload_checksum(config, RECVX_PS2_CONFIG_PAYLOAD_SIZE);
    memcpy(config + 0x30, &checksum, 4);
}

/* Battle view selection, bhExGameItemInit and terminal task requests.
 * Keep the room alive until recvx_event_schedule has returned. */
static int monitor_battle_service(unsigned opcode, unsigned operand)
{
    if (!sys || sys->gm_mode != 3) return -2;
    switch (opcode) {
    case 0xce:
        if(event_runtime.battle_selection_mask && event_runtime.task>=0 &&
           event_runtime.task<16 && event_runtime.tasks[event_runtime.task].event_id==24u) {
            battle_view=!operand ? RECVX_BATTLE_FIRST :
                battle_modes[battle_card]==RECVX_BATTLE_MODERN ? RECVX_BATTLE_MODERN : RECVX_BATTLE_CLASSIC;
            battle_confirm=BattleBrowsing;
            recvx_monitor_set_shoulder_view(battle_view==RECVX_BATTLE_MODERN);
        }
        return 0;
    case 0xcf:
        if ((unsigned)sys->cng_pid >= 4u || (unsigned)sys->costume > 1u ||
            (sys->costume && sys->cng_pid)) return -1;
        fv_ExtraGameItemInit();
        run_events.contestant=sys->costume ? 4 : (int)sys->cng_pid;
        ++run_events.battle_starts;
        fprintf(stderr,"Battle loadout: room=%d/%d/%d generation=%llu tick=%u task=%d pc=0x%x "
            "profile=%d costume=%d eye=%u bonus=%u\n",
            sys->stg_no,sys->rom_no,sys->rcase,(unsigned long long)room_resource_generation,
            event_runtime.timer,event_runtime.task,event_runtime.pc,sys->cng_pid,sys->costume,
            (sys->gm_flg >> 24) & 1u,sys->ssd_flg >> 31);
        return 0;
    default: return -2;
    }
}

static int monitor_battle_return_title(void)
{
    if (!monitor_source_sound_task_result(1)) return 0;
    RequestAllStopSoundEx(1,1,0);
    bhReturnTitle();
    return recvx_monitor_title_handoff_ready();
}
#include "map_event_host.inc"
#include "sp_evt_host.inc"
#include "options_host.inc"

static int subtask_typewriter_begin(void) {
    typewriter_tasks_before=sys->tk_flg;
    typewriter_suppressed_before=sys->ts_flg;
    typewriter_load_mode=(sys->ss_flg&0x200u)!=0;
    typewriter_active=typewriter_committed=typewriter_menu_started=0;
    typewriter_saved_memory=NULL;
    sys->typ_md0=sys->typ_md1=0;return 1;
}
static int subtask_stop_enemies(void) {
    const int result=recvx_game_sound_stop_enemies(&game_sound_context);
    if(result) {
        monitor_failure=result== -2 ? "bhCheckSubTask native SE ownership invalid" :
            "bhCheckSubTask shared enemy sound prefix required";
        return 0;
    }
    return 1;
}


/* Keep pickup transitions in the existing scalar crash-report vocabulary.
 * Use only live SYS and task scalars, including before model publication
 * and after the inventory arena has been released. */
static void monitor_pickup_context(const char *caller, const char *phase)
{
    fprintf(stderr, "Native boundary context: boundary=inventory.pickup caller=%s reason=%s "
        "room=%d/%d/%d generation=%llu frame=%d tick=%u task=%d script_pc=0x%x "
        "item=%u index=%u mode=%u/%u status=0x%08x flags=0x%08x\n",
        caller, phase, sys->stg_no, sys->rom_no, sys->rcase,
        (unsigned long long)room_resource_generation, sys->eor_ct,
        event_runtime.timer, event_runtime.task, event_runtime.pc,
        (unsigned)player_interaction_item_id, event_runtime.etc_index,
        (unsigned)inventory_work.mode, (unsigned)inventory_work.testmode,
        inventory_work.statusflg, sys->cb_flg);
}

static int monitor_inventory_room_backup(void)
{
    if(inventory_room_save || !room_model_lists || !room_model_lists[0].registrations ||
       room_model_list_generation!=room_resource_generation || room_model_gpu_retired ||
       monitor_backup_inventory_room()) {
        monitor_failure="Monitor mode5 room source backup owner required";return 0;
    }
    inventory_room_save_generation=room_resource_generation;inventory_room_save_restored=0;
    inventory_room_save=recvx_texture_registry_save(room_model_lists[0].registrations);
    if(!recvx_texture_registry_save_ready(inventory_room_save)) {
        monitor_failure="Monitor mode5 room source surface backup prefix retained";return 0;
    }
    if(!recvx_texture_registry_collect(texture_registry)) {
        monitor_failure="Monitor mode5 backup source collection required";return 0;
    }
    return 1;
}
static int monitor_inventory_source_restore(void)
{
    if(inventory_failure.active || !inventory_room_save || !room_model_lists ||
       !room_model_lists[0].registrations || room_model_gpu_retired ||
       inventory_room_save_generation!=room_resource_generation ||
       room_model_list_generation!=room_resource_generation ||
       !recvx_texture_registry_restore(inventory_room_save)) {
        monitor_failure="ItemTaskCheck room source restore prefix retained; cold retirement required";
        return 0;
    }
    return 1;
}
static size_t monitor_inventory_package_size(void)
{
    char archive_name[20];
    RecvxRange archive_range, entry;
    RecvxAfs archive;
    snprintf(archive_name, sizeof(archive_name), "ITEM%u.AFS", (sys->ss_flg & 1u) ? 2u : 1u);
    if (!source || !recvx_disc_find(source, archive_name, &archive_range) ||
        !recvx_afs_open(source, archive_range, &archive) ||
        !recvx_afs_entry(source, &archive, 145, &entry) || !entry.size ||
        entry.size > 16u * 1024u * 1024u) {
        monitor_failure = "Monitor mode 5 ITEM145 missing/malformed";
        return 0;
    }
    return (size_t)entry.size;
}
static int monitor_inventory_raw_prepare(const unsigned char *bytes,size_t size)
{
    if(!bytes || size<4u || size>16u*1024u*1024u || inventory_gpu_count ||
       inventory_registrations || inventory_registry_collect_pending) {
        monitor_failure="Inventory raw source owner required";return 0;
    }
    RecvxInventoryResource *prepared=calloc(1,sizeof(*prepared));
    if(!prepared) {monitor_failure="Inventory raw source allocation required";return 0;}
    RecvxInventoryResource *previous=inventory_resource;inventory_resource=prepared;
    inventory_resource_source_owned=1;
    recvx_inventory_resource_destroy(previous);
    prepared->size=size;prepared->data=malloc(size);
    if(!prepared->data) {monitor_failure="Inventory raw source bytes required";return 0;}
    memcpy(prepared->data,bytes,size);return 1;
}
static int monitor_inventory_source_bind(void)
{
    RecvxInventoryResource *r=inventory_resource;
    if(inventory_failure.active || !sys || !r || !r->data || !texture_registry ||
       !inventory_room_save || inventory_room_save_generation!=room_resource_generation ||
       !inventory_palettes.active || inventory_registrations || inventory_registry_collect_pending ||
       inventory_gpu_count) {
        file_source_failure="Inventory source TEXLIST bind owner required";return 0;
    }
    inventory_registration_generation=room_resource_generation;
    inventory_registrations=recvx_texture_registry_model_list_create(texture_registry,5u);
    if(!inventory_registrations) {file_source_failure="Inventory source TEXLIST allocation required";return 0;}
    inventory_registry_collect_pending=1;
    RecvxEffectPaletteOwner live={&sys->ef_pbnk,inventory_palettes.words,
        inventory_palettes.known,&sys->gm_flg,inventory_registrations};
    const int result=recvx_effect_append_texture_stream_live(r->data,r->size,0,&r->manifest,&live);
    if(result || r->manifest.texture_slot_count!=5u ||
       recvx_texture_registry_list_count(inventory_registrations)!=5u) {
        file_source_failure="Inventory source palette/registration prefix retained";return 0;
    }
    for(unsigned i=0;i<5u;++i) {
        uint32_t width=0,height=0;
        if(!recvx_texture_registry_decode(inventory_registrations,i,inventory_palettes.words,
           inventory_palettes.known,NULL,0,&width,&height)) {
            file_source_failure="Inventory live source surface required";return 0;
        }
        const uint64_t bytes=(uint64_t)width*height*4u;
        if(!bytes || bytes>16u*1024u*1024u || width>UINT16_MAX || height>UINT16_MAX) {
            file_source_failure="Inventory live source extent required";return 0;
        }
        RecvxModelTexture *t = &r->textures[i];
        RecvxTextureAddressMode mode;
        if (!recvx_texture_registry_address_mode(inventory_registrations, i, &mode) ||
            !recvx_texture_registry_global_index(inventory_registrations, i, &t->info.global_index)) {
            file_source_failure = "Inventory live source texture identity required";
            return 0;
        }
        t->address_mode = (uint8_t)mode;
        t->info.width = (uint16_t)width;
        t->info.height = (uint16_t)height;
        t->rgba_size = (size_t)bytes;
        t->rgba = malloc(t->rgba_size);
        if(!t->rgba || !recvx_texture_registry_decode(inventory_registrations,i,
           inventory_palettes.words,inventory_palettes.known,t->rgba,t->rgba_size,&width,&height)) {
            file_source_failure="Inventory live source decode prefix retained";return 0;
        }
        ++r->count;
    }
    /* Existing quantity atlas views are native derived alternate-palette
     * copies. Their isolated metadata staging never writes source palbuf. */
    if(recvx_effect_runtime_stage_source_palettes(r->data,r->size,&r->manifest,&r->palettes)) {
        file_source_failure="Inventory quantity palette metadata required";return 0;
    }
    static const unsigned banks[4]={6,7,9,10};
    for(unsigned i=0;i<4u;++i) {
        if(recvx_inventory_quantity_texture(r,banks[i],&r->quantity_textures[i])) {
            file_source_failure="Inventory quantity palette view required";return 0;
        }
        ++r->quantity_count;
    }
    if(monitor_publish_inventory_resource(r)) {
        file_source_failure="Inventory live source GPU publication required";return 0;
    }
    inventory_gpu_count=r->count;return 1;
}
static int monitor_inventory_source_retire(void)
{
    /* Device acceptance always precedes any source decrement. The common
     * list receipt refuses partial decrement replay; collection can retry. */
    if(inventory_gpu_count && recvx_monitor_release_inventory_gpu()) {
        monitor_failure="Inventory GPU retirement prefix retained";return 0;
    }
    if(inventory_registrations && !recvx_texture_registry_list_release(inventory_registrations)) {
        monitor_failure="Inventory source release prefix retained";return 0;
    }
    inventory_registrations=NULL;
    if(inventory_registry_collect_pending && !recvx_texture_registry_collect(texture_registry)) {
        monitor_failure="Inventory source collection required";return 0;
    }
    inventory_registry_collect_pending=0;inventory_registration_generation=0;return 1;
}
static int monitor_inventory_package_prepare(void)
{
    char name[20];RecvxRange archive_range,entry;RecvxAfs archive;
    if(!sys || !source || inventory_read.data || inventory_read.handle ||
       inventory_failure.active || GetReadFileStatus()!=0) {
        monitor_failure="Monitor mode5 read owner occupied/required";return 0;
    }
    snprintf(name,sizeof(name),"ITEM%u.AFS",(sys->ss_flg&1u)?2u:1u);
    if(!recvx_disc_find(source,name,&archive_range) || !recvx_afs_open(source,archive_range,&archive) ||
       !recvx_afs_entry(source,&archive,145,&entry) || !entry.size || entry.size>16u*1024u*1024u) {
        monitor_failure="Monitor mode5 ITEM145 read identity required";return 0;
    }
    inventory_read.range=entry;inventory_read.size=(size_t)entry.size;
    inventory_read.generation=room_resource_generation;inventory_read.disc=sys->ss_flg&1u;
    inventory_read.handle=ADXF_OpenRange(entry);
    if(!inventory_read.handle) {monitor_failure="Monitor mode5 ADXF open required";return 0;}
    const int sectors=ADXF_GetFsizeSct(inventory_read.handle);
    if(sectors<=0 || (size_t)sectors>SIZE_MAX/2048u ||
       (size_t)sectors*2048u<inventory_read.size) {
        monitor_failure="Monitor mode5 ADXF sector span malformed";return 0;
    }
    inventory_read.capacity=(size_t)sectors*2048u;
    inventory_read.data=malloc(inventory_read.capacity);
    if(!inventory_read.data || ADXF_ReadNw32Host(inventory_read.handle,sectors,
       inventory_read.data,inventory_read.capacity)!=sectors) {
        monitor_failure="Monitor mode5 ADXF submit required";return 0;
    }
    fprintf(stderr,"Monitor boundary=inventory.read-submit caller=bhSysCallMonitor.mode5 "
        "room=%d/%d generation=%llu disc=%u entry=145 offset=%llu logical=%zu capacity=%zu owner=ADXF\n",
        sys->stg_no,sys->rom_no,(unsigned long long)inventory_read.generation,
        inventory_read.disc,(unsigned long long)entry.offset,inventory_read.size,inventory_read.capacity);
    return 1;
}
static int monitor_inventory_read_status(void)
{
    if(inventory_failure.active) {monitor_failure=inventory_failure.reason;return -1;}
    if(!inventory_read.data && !inventory_read.handle)return GetReadFileStatus();
    if(!sys || !inventory_read.data || !inventory_read.handle ||
       inventory_read.generation!=room_resource_generation || inventory_read.disc!=(sys->ss_flg&1u)) {
        monitor_failure="Monitor mode5 retained read identity required";return -1;
    }
    const int status=ADXF_GetStat(inventory_read.handle);
    if(status==ADXF_STAT_READING)return 1;
    if(status!=ADXF_STAT_READEND) {monitor_failure="Monitor mode5 ADXF completion required";return -1;}
    inventory_read.complete=1;
    return GetReadFileStatus();
}
static int monitor_inventory_read_prepare(void)
{
    if(monitor_inventory_read_status()!=0 || !inventory_read.complete || inventory_gpu_count) {
        if(!monitor_failure)monitor_failure="Monitor mode5 completed input/publication owner required";
        return 0;
    }
    return monitor_inventory_raw_prepare(inventory_read.data,inventory_read.size);
}
static int monitor_inventory_bind_read(void)
{
    if(!sys || (sys->mn_md&0xffffu)!=0x305u || !inventory_read.complete ||
       inventory_read.generation!=room_resource_generation || !inventory_resource ||
       inventory_gpu_count || !monitor_inventory_source_bind()) {
        if(!file_source_failure)file_source_failure="Monitor mode5 inventory source/GPU publication required";
        return 0;
    }
    return 1;
}
static int monitor_inventory_room_release(void)
{
    if (!inventory_saved_memory || !inventory_room_backup || !inventory_read.complete ||
        !inventory_room_save || inventory_room_save_generation!=room_resource_generation ||
        !model_textures_publish || model_textures_publish(model_textures_context, 3, NULL, 0)) {
        monitor_failure = "Monitor mode 5 room texture release required";
        return 0;
    }
    /* Native captured frame lists own submission; the ordinary presenter
     * consumes the existing fade snapshot after Monitor dispatch. No PS2 OT
     * pointer or second fade controller is maintained here. */
    room_main_gpu_count = 0;
    if(!recvx_texture_registry_suspend(inventory_room_save) ||
       !recvx_texture_registry_collect(texture_registry)) {
        monitor_failure="Monitor mode5 room source suspend/collection prefix retained";return 0;
    }
    return 1;
}
static int monitor_inventory_sbs_initialize(void)
{
    if(!monitor_inventory_read_prepare())return 0;
    file_source_failure = NULL;
    fv_SbsTextureInit();
    if (file_source_failure) {
        monitor_failure = file_source_failure;
        fprintf(stderr,"Native boundary failure: boundary=inventory.sbs-texture.source caller=bhSysCallMonitor/SbsTextureInit "
            "room=%d/%d frame=%d tick=%u task=%d script_pc=0x%x generation=%llu "
            "load_serial=%llu afsmode=0x%x tex_flg=0x%x partial_writes=retained reason=%s\n",
            sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
            (unsigned long long)room_resource_generation,(unsigned long long)item_display_load_serial,
            fvwork.afsmode,fvwork.tex_flg,file_source_failure);
        return 0;
    }
    monitor_inventory_read_retire();
    inventory_texture_count = inventory_resource->count;
    sys->gm_flg |= 4u;
    return 1;
}



static int monitor_inventory_task_tick(void)
{
    if(!sys || !inventory_palettes.active || !inventory_room_backup ||
       !inventory_saved_memory) {
        monitor_failure="ItemTaskCheck session resource owner required";return 0;
    }
    const int returning_map=!!(inventory_work.subscreenmode&0x40u);
    const int entering=(sys->ts_flg&0x200u) || returning_map;
    unsigned char *const menu_base=inventory_work.subp;
    const uint32_t pending=(uint32_t)sys->mn_mode0 | ((uint32_t)sys->mn_mode1<<8) |
        ((uint32_t)sys->mn_mode2<<16) | ((uint32_t)sys->mn_mode3<<24);
    /* Read the same execution word as StatusMain; pending is diagnostic only. */
    const uint32_t active_mode=sys->mn_md;
    file_source_failure=NULL;
    if(!fv_ItemTaskCheck(active_mode)) {
        monitor_failure=file_source_failure?file_source_failure:"ItemTaskCheck native service required";
        fprintf(stderr,"Native boundary failure: boundary=inventory.task.source caller=ItemTaskCheck "
            "room=%d/%d frame=%d tick=%u task=%d script_pc=0x%x generation=%llu "
            "load_serial=%llu status=0x%08x tasks=0x%08x callback=0x%08x "
            "screen=0x%x check=0x%x taskloop=%u menu=0x%08x queue=0x%08x "
            "afsmode=0x%x gpu=%u/%u player=%u costume=%u weapon=%u gm=0x%08x state=0x%08x "
            "partial_writes=retained reason=%s\n",
            sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
            (unsigned long long)room_resource_generation,(unsigned long long)item_display_load_serial,
            inventory_work.statusflg,sys->ts_flg,sys->cb_flg,inventory_work.subscreenmode,
            inventory_work.flgchk,inventory_work.taskloop,pending,sys->mn_md,
            fvwork.afsmode,inventory_gpu_count,pickup_display_gpu_count,
            (unsigned)(uint8_t)sys->ply_id,(unsigned)(uint8_t)sys->costume,(unsigned)(uint8_t)player_weapon,
            (unsigned)sys->gm_flg,(unsigned)sys->state_flags,monitor_failure);
        return 0;
    }
    if(entering) {
        /* On MAP return the display arena is reused. Keep the pre-arena
         * cursor for a later ItemTaskCheck box/ordinary reinitialization. */
        if(returning_map) inventory_work.subp=menu_base;
        inventory_work.pointer_moved=0;
        inventory_work.inspect_pointer_valid=0;
        inventory_work.status_initialized=0;
        fprintf(stderr,"Monitor ItemTaskCheck first entry: mode=%u status=0x%08x tasks=0x%08x owner=source\n",
            inventory_work.subscreenmode,inventory_work.statusflg,sys->ts_flg);
    } else if(sys->ts_flg&0x200u) {
        if(inventory_work.subscreenmode==0x40u && monitor_map.origin==MAP_FROM_INVENTORY &&
           monitor_map.phase && monitor_map.room_generation==room_resource_generation) {
            inventory_work.status_initialized=0;
            return 1;
        }
        if(inventory_room_save && !inventory_room_save_restored) {
            monitor_failure="ItemTaskCheck pending room source handoff required";return 0;
        }
        inventory_close_pending=1;
    }
    return 1;
}

/* Temporary StatusInit projection at the selected status initializer, not
 * ItemTaskCheck entry. Full PARTS/Ninja initializer adoption remains open. */
static int monitor_inventory_status_projection(const RecvxInventoryNavigation *navigation)
{
    fv_StatusPartsInit();
    /* Caller validates the live player slice before the original pip bind.
     * This helper owns every source scalar/health write in its named block. */
    fv_StatusWorkInit(&inventory_work,player_hp,player_stflg);
    inspection_transition=0;
    inventory_work.wn_num=0;

    inventory_work.combine_first_slot = 0;
    inventory_work.combine_animation = (MonitorCursorAnimation){0};
    inventory_work.combine_first_screen = 0;
    inventory_work.sakai = navigation->sakai;
    monitor_inventory_motion_init();
    inventory_work.healing_draw = (RecvxInventoryPulseDraw){0};
    inventory_work.pulse_frame = (RecvxInventoryPulseFrame){0};
    inventory_work.decoration_frame = (RecvxInventoryDecorationFrame){0};
    return 1;
}

/* Real initializer services for the complete original StatusMain case1 arm.
 * StatusInit is still a declared partial projection; source branch/tail order
 * is owned by the generated caller rather than duplicated here. */
static int file_status_initialize(void)
{
    RecvxInventoryNavigation navigation;
    /* The source block binds pip from ply_id. Reject a stale/native alias
     * before indexing it; source work is never copied to a parallel object. */
    if(!sys || (unsigned char)sys->ply_id>=4u ||
       inventory_work.pip!=sys->itm+(unsigned char)sys->ply_id*16u ||
       inventory_work.listcsr_0>=16u) {
        file_source_failure="StatusInit live player inventory owner malformed";return 0;
    }
    size_t count=0;
    const uint16_t *types=recvx_ps2_us_inventory_item_types(&count);
    if((sys->cb_flg&0x10u) && (!player_interaction_item_id || player_interaction_item_id>=156u)) {
        file_source_failure="StatusMain pickup identity malformed";return 0;
    }
    if(recvx_inventory_navigation_compute(inventory_work.pip,16,types,count,&navigation)!=RECVX_INVENTORY_NAVIGATION_OK) {
        file_source_failure="StatusMain inventory item type malformed";return 0;
    }
    fv_StatusDepthInit();
    inventory_model_depth[0]=fVu1NearClip;inventory_model_depth[1]=fVu1FarClip;
    inventory_model_depth[2]=Ps2_zbuff_a;inventory_model_depth[3]=Ps2_zbuff_b;
    if(!monitor_inventory_status_projection(&navigation)) {
        file_source_failure=monitor_failure;return 0;
    }
    /* StatusWorkInit clears bit 9. A returning map has kept the same
     * reservation, so ItemArenaInit must not allocate it again. */
    if(inventory_work.subscreenmode&0x40u) inventory_work.statusflg|=0x200u;
    if(!fv_StatusResourceInit(&inventory_work)) {
        monitor_failure=file_source_failure;return 0;
    }
    if(!fv_StatusInitTail(&inventory_work)) {
        monitor_failure=file_source_failure;return 0;
    }
    return 1;
}
static int file_status_box_initialize(void)
{
    fv_ItemBoxInit(&inventory_work);
    if(file_source_failure)return 0;
    /* Shutter counters are unused in source box case4, which calls SpriteH
     * without SpriteUV. Retain bounded native view defaults only. */
    inventory_work.open1=inventory_work.open2=0;
    return 1;
}
static int file_status_display_id(unsigned id)
{
    if(!item_load_arena_valid() || !id || id>=160u ||
       item_display_load.flags || item_display_load.bytes || pickup_display_resource || pickup_display_gpu_count) {
        file_source_failure="StatusMain display-id arena/borrower owner required";return 0;
    }
    item_display_load.resource_id=(uint16_t)id;
    return 1;
}
static int file_status_display_request(void)
{
    if(!item_load_arena_valid() || !item_display_load.resource_id ||
       item_display_load.flags || item_display_load.bytes || pickup_display_resource ||
       pickup_display_gpu_count || monitor_item_read_pending()) {
        file_source_failure="StatusMain pickup read request owner required";return 0;
    }
    item_display_load.item_id=inventory_work.itemid;
    item_display_load.flags|=1u;++item_display_load_serial;
    fprintf(stderr,"Item display read requested: item=%u resource=%u serial=%llu owner=StatusMain/case1 GPU=unpublished\n",
        item_display_load.item_id,item_display_load.resource_id,(unsigned long long)item_display_load_serial);
    return 1;
}
static int file_status_subpack(void)
{
    if(!monitor_check_subpack("StatusMain/case1/bhCheckSubPack",0)) {
        file_source_failure=monitor_failure;return 0;
    }
    return 1;
}


static int monitor_pickup_confirmation_tick(void)
{
    file_source_failure=NULL;
    if(!sys) {monitor_failure="GetItem SYS owner required";return 0;}
    const unsigned player=(unsigned char)sys->ply_id;
    const unsigned id=player_interaction_item_id;
    const unsigned previous_mode=inventory_work.testmode;
    const uint32_t previous_status=inventory_work.statusflg;
    if(player>=4u || inventory_work.pip!=sys->itm+player*16u || !id || id>=156u ||
       (inventory_work.itemid!=id && !(inventory_work.itemid==130u && id==35u)) ||
       previous_mode>5u || (unsigned)sys->gm_mode>3u ||
       (unsigned char)sys->stg_no>9u || (unsigned char)sys->rom_no>127u ||
       inventory_work.pip[0]>11u) {
        file_source_failure="GetItem live owner malformed";
    } else {
        const unsigned capacity=(sys->gm_flg&0x8000000u)?10u:8u;
        unsigned occupied=0;
        for(unsigned slot=1;slot<12u;++slot) {
            if(!file_pickup_slot(&inventory_work,slot))break;
            const unsigned resident=(inventory_work.pip[slot]>>16)&255u;
            if(slot>=2u && slot<capacity+2u)
                occupied+=(recvx_source_inventory_item_types[resident]&0x100u)?2u:resident!=0u;
        }
        if(!file_source_failure && occupied>capacity)
            file_source_failure="GetItem resident capacity malformed";
        if(!file_source_failure) {
            /* Record the edge before GetItem, which alone accepts or rejects it. */
            if (previous_mode == 1u && (sys->pad_ps & 0x800u))
                monitor_pickup_context("GetItem", message_runtime.selection == 100 ? "input-yes" :
                    message_runtime.selection == 101 ? "input-no" : "input-other");
            fv_GetItem(&inventory_work);
        }
        if(axe_pickup && id==8u && !(previous_status&0x100u) && (inventory_work.statusflg&0x100u) &&
           !recvx_room_axe_drop(&room_runtime,NULL,1))file_source_failure="axe pickup lost defeat owner";
    }
    if(file_source_failure) {
        monitor_failure=file_source_failure;
        fprintf(stderr,"Native boundary failure: boundary=inventory.pickup.source caller=StatusMain/GetItem "
            "room=%d/%d frame=%d tick=%u task=%d script_pc=0x%x generation=%llu "
            "item=%u interaction=%u mode=%u/%u hp=%d player_status=0x%08x status=0x%08x "
            "callback=0x%08x state=0x%08x pad_ps=0x%08x selection=%u load_serial=%llu "
            "partial_writes=retained reason=%s\n",
            sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
            (unsigned long long)room_resource_generation,inventory_work.itemid,
            player_interaction_item_id,previous_mode,inventory_work.testmode,player_hp,player_stflg,
            inventory_work.statusflg,sys->cb_flg,sys->state_flags,sys->pad_ps,message_runtime.selection,
            (unsigned long long)item_display_load_serial,file_source_failure);
        return 0;
    }
    if(!(previous_status&0x100u) && (inventory_work.statusflg&0x100u)) {
        monitor_pickup_context("GetItem", "committed");
        run_events.pickup_id=id;
        ++run_events.pickups;
    }
    fprintf(stderr,"Monitor GetItem source: item=%u interaction=%u mode=%u/%u status=0x%08x "
        "callback=0x%08x inventory_committed=%u hp=%d owner=live-GetItem/Use_00\n",
        inventory_work.itemid,player_interaction_item_id,previous_mode,inventory_work.testmode,
        inventory_work.statusflg,sys->cb_flg,!(previous_status&0x100u) && !!(inventory_work.statusflg&0x100u),player_hp);
    return 1;
}

static int monitor_inventory_sort_tick(void)
{
        if (recvx_source_inventory_sort_live(inventory_work.pip,
                inventory_work.flgchk, &inventory_work.sakai)) {
            monitor_failure = "SpriteOnOff ItemSort rejected";
            fprintf(stderr,"Native boundary failure: boundary=inventory.sort.source caller=SpriteOnOff/ItemSort "
                "room=%d/%d frame=%d tick=%u task=%d script_pc=0x%x generation=%llu "
                "load_serial=%llu mode=%u/%u subcsr=%u equipped=%u sakai=%u check=0x%02x "
                "status=0x%08x partial_writes=retained reason=%s\n",
                sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
                (unsigned long long)room_resource_generation,(unsigned long long)item_display_load_serial,
                inventory_work.mode,inventory_work.testmode,inventory_work.subcsr,inventory_work.pip?inventory_work.pip[0]:0u,
                inventory_work.sakai,inventory_work.flgchk,inventory_work.statusflg,monitor_failure);
            return 0;
        }
    return 1;
}

static int monitor_inventory_refresh(void)
{
    /* The generated source prefix owns visibility/scan/sort and shared layout.
     * FILE folder attachment does not suppress the source subcsr gate. */
    if (!fv_SpriteRefreshPrefix(&inventory_work)) return 0;
    if ((inventory_work.subscreenmode&4u) && inventory_work.status_initialized &&
        !monitor_box_refresh()) return 0;
    /* Supported quantity/arms tail follows the shared original layout prefix. */
    if (!(inventory_work.subscreenmode&4u) && inventory_work.status_initialized) {
        if(!monitor_inventory_quantity_arms_tick())return 0;
    }
    /* Quantity/arms precede original selected-id and cursor dispatch. Source
     * bit8/subcsr3 predicates own scheduling for ordinary, CHECK, FILE and box. */
    if (!fv_SpriteIdentityCursor(&inventory_work)) return 0;
    return 1;
}

static int monitor_inventory_pulse_service(void)
{
    const int was_healing = (inventory_work.statusflg & 0x20u) != 0;
    unsigned health = inventory_work.previous_health;
    if (!was_healing && recvx_ps2_us_inventory_health(player_hp, player_stflg, &health)) {
        monitor_failure = "PulseMain health malformed";
        return 0;
    }
    const int pulse_result = monitor_inventory_pulse_tick(health);
    if (pulse_result) {
        monitor_failure = pulse_result == 2 ? "PulseMain state malformed" :
            "PulseMain source state/draw owner required";
        fprintf(stderr, "Native boundary failure: boundary=inventory.pulse.main dependency=PulseMain-owner "
            "caller=StatusMain/PulseMain room=%u/%u frame=%d tick=%u task=%d script_pc=0x%x "
            "generation=%llu result=%d health=%u status=0x%08x pulse_flags=0x%08x "
            "load_serial=%llu partial_writes=retained reason=%s\n",
            (unsigned)sys->stg_no, (unsigned)sys->rom_no, sys->eor_ct, event_runtime.timer,
            event_runtime.task, event_runtime.pc, (unsigned long long)room_resource_generation,
            pulse_result, health, inventory_work.statusflg, inventory_work.pulse_work.pulseflg,
            (unsigned long long)item_display_load_serial,
            file_source_failure?file_source_failure:monitor_failure);
        return 0;
    }
    /* Compatibility diagnostic view only; simulation and rendering use
     * the same source frame and never tick while reading snapshots. */
    inventory_work.healing_draw.count = 0;
    if (was_healing) {
        inventory_work.healing_draw = inventory_work.pulse_frame.strips[0];
        if (!(inventory_work.statusflg & 0x20u)) {
            inventory_work.healing_draw.count = 0;
            fprintf(stderr, "Monitor PulseMain healing completed: hp=%d status=0x%08x owner=source\n",
                (int)player_hp, player_stflg);
        }
    } else {
        inventory_work.health = inventory_work.previous_health = (uint8_t)health;
    }
    return 1;
}

static int monitor_inventory_window_tick(void)
{
    if (!fv_MultiWindowBack(&inventory_work,&inventory_work.window_back)) {
        monitor_failure="MultiWindowBack source capture malformed or required";
        fprintf(stderr,"Native boundary failure: boundary=inventory.window.source caller=StatusMain/MultiWindowBack "
            "room=%d/%d frame=%d tick=%u task=%d script_pc=0x%x generation=%llu load_serial=%llu "
            "screen=0x%x mode=%u/%u status=0x%08x count=%u partial_writes=retained reason=%s\n",
            sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
            (unsigned long long)room_resource_generation,(unsigned long long)item_display_load_serial,
            inventory_work.subscreenmode,inventory_work.mode,inventory_work.testmode,
            inventory_work.statusflg,inventory_work.window_back.count,monitor_failure);
        return 0;
    }
    return 1;
}

static int monitor_inventory_decoration_service(void)
{
    const int decoration_result = monitor_inventory_decoration_tick();
    if (decoration_result) {
        monitor_failure = decoration_result == 2 ? "KazariAnim state malformed" :
            "KazariAnim draw owner required";
        fprintf(stderr, "Native boundary failure: boundary=inventory.decoration.main dependency=KazariAnim-owner "
            "caller=StatusMain/KazariAnim room=%u/%u frame=%d tick=%u task=%d script_pc=0x%x "
            "generation=%llu result=%d counters=%u/%u/%u load_serial=%llu "
            "partial_writes=retained reason=%s\n",
            (unsigned)sys->stg_no, (unsigned)sys->rom_no, sys->eor_ct, event_runtime.timer,
            event_runtime.task, event_runtime.pc, (unsigned long long)room_resource_generation,
            decoration_result, (unsigned)inventory_work.decoration.tick,
            (unsigned)inventory_work.decoration.frame, (unsigned)inventory_work.decoration.cycle,
            (unsigned long long)item_display_load_serial,file_source_failure?file_source_failure:monitor_failure);
        return 0;
    }
    return 1;
}

/* Both ordinary menus and folder selection execute the same case2 sequence.
 * A controller may attach FILE, but that does not select another arm this tick. */
static int monitor_inventory_ordinary_tick(void)
{
    /* Source mode0x20 has no dispatch arm; task drain and common tails own it.
     * Reject other unsupported values before the source switch. */
    if (inventory_work.mode!=1u && inventory_work.mode!=2u && inventory_work.mode!=4u &&
        inventory_work.mode!=8u && inventory_work.mode!=0x20u) {
        monitor_failure="StatusMain ordinary mode owner required";return 0;
    }
    return fv_StatusMainOrdinary(&inventory_work);
}

static int monitor_inventory_animation_tick(int status_was_initialized)
{
    if (!sys || !inventory_work.subscreenmode || !inventory_palettes.active) {
        monitor_failure = "bhSysCallItemselect unowned inventory state";
        return 0;
    }
    /* case1 ends with break even when it attaches FILE. Only the common
     * StatusMain tail runs on that initialization tick, for every entry kind. */
    if (!status_was_initialized) return 1;
    /* FILE is the source case arm, then StatusMain continues through its
     * shared motion/common/model/SpriteOnOff/PARTS tail in the same tick. */
    if (file_view_active || file_selection_active) {
        if (!monitor_file_tick()) return 0;
    } else if (status_was_initialized && inventory_work.status_initialized) {
        file_source_failure=NULL;
        /* FILE requires its attachment service; the source switch is shared
         * after that service has admitted reader/folder ownership. */
        if ((inventory_work.subscreenmode&0xbfu)==0x80u) {
            monitor_failure="StatusMain FILE attachment owner required";return 0;
        }
        if (!fv_StatusMainContinuous(&inventory_work,&fvwork)) return 0;
    }
    if (inspection_transition) {
        fprintf(stderr,"Monitor ItemView transition: mode=%u shutter=%d/%d status=0x%08x command=%u\n",
            inventory_work.mode,inventory_work.open1,inventory_work.open2,inventory_work.statusflg,inventory_work.number_);
        if(!(inventory_work.statusflg&0x30000u) &&
            (inventory_work.mode==8u || !(inventory_work.statusflg&0x10u)))inspection_transition=0;
    }
    /* Existing full-bag pickup healing continuation remains an explicit
     * adaptation outside ordinary case2, whose source tail owns its calls. */
    if ((inventory_work.subscreenmode&0xbfu)!=2u &&
        (inventory_work.statusflg&0x20u) && (inventory_work.pulse_work.pulseflg&0xc0u) &&
        !monitor_inventory_pulse_service()) return 0;
    return 1;
}

static int monitor_inventory_item_view_tick(void)
{
    if (!(inventory_work.statusflg&0x10u)) return 1;
    RecvxItemDisplayResource *r=pickup_display_resource;
    /* After a source transformation the inventory item id intentionally
     * differs from the retained realized resource id (itemidtbl/idsettbl). */
    if (!r || !r->pose || !r->model.object_count || r->model.object_count>256u ||
        !pickup_display_id || pickup_display_gpu_count!=r->texture_count) {
        monitor_failure="ItemView display owner unavailable";return 0;
    }
    const unsigned phase=inventory_work.testmode;
    if (file_selection_active || phase==8u || phase==9u) {
        unsigned indices[4]={0};
        if((phase!=8u && phase!=9u) || !file_book_nodes(r,indices)) {
            monitor_failure=file_source_failure?file_source_failure:"FileSelect dispatch mode malformed";
            fprintf(stderr,"Native boundary failure: boundary=inventory.file-select.book caller=StatusMain/ItemView/SelectFile/SelectTag "
                "room=%d/%d frame=%d tick=%u task=%d script_pc=0x%x generation=%llu mode=%u/%u "
                "status=0x%08x item=%u display=%u resource=%u nodes=%u gpu=%u file=%d page=%u z=%d "
                "load_serial=%llu partial_writes=retained reason=%s\n",
                sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
                (unsigned long long)room_resource_generation,inventory_work.mode,inventory_work.testmode,
                inventory_work.statusflg,inventory_work.itemid,pickup_display_id,
                pickup_display_resource?pickup_display_resource->display_resource_id:0u,
                pickup_display_resource?pickup_display_resource->model.object_count:0u,
                pickup_display_gpu_count,fvwork.filenum,fvwork.page,fvwork.z,
                (unsigned long long)item_display_load_serial,monitor_failure);
            return 0;
        }
    } else {
        if (!inventory_work.pip || inventory_work.listcsr_0<1u ||
            inventory_work.listcsr_0>=12u || inventory_work.itemid>=156u) {
            monitor_failure="ItemView source inventory owner malformed";return 0;
        }
        const unsigned hide=recvx_source_dsptbl[inventory_work.itemid].hide;
        if (hide>=41u || recvx_source_itemflg[hide][2]>=10u ||
            (phase!=0u && phase!=1u && phase!=2u && phase!=4u && phase!=5u && phase!=6u && phase!=7u)) {
            monitor_failure="ItemView source dispatch malformed";return 0;
        }
        if ((phase==1u || phase==5u) &&
            (inventory_work.actioncount<1 || inventory_work.actioncount>32 ||
             (phase==1u && (inventory_work.inspect_slot<1u || inventory_work.inspect_slot>=12u ||
                           inventory_work.ips1<0 || inventory_work.ips1>=156 || inventory_work.mesid>=16u)))) {
            monitor_failure="ItemView transform counter/slot malformed";return 0;
        }
        if (phase==5u) {
            if (inventory_work.mesid>=156u ||
                recvx_source_dsptbl[inventory_work.mesid].hide>=41u ||
                recvx_source_itemflg[recvx_source_dsptbl[inventory_work.mesid].hide][6]>=16u) {
                monitor_failure="ItemView transform table malformed";return 0;
            }
            const unsigned target=recvx_source_idsettbl[
                recvx_source_itemflg[recvx_source_dsptbl[inventory_work.mesid].hide][6]];
            if (!target || target>=156u || recvx_source_dsptbl[target].hide>=41u ||
                recvx_source_itemflg[recvx_source_dsptbl[target].hide][2]>=10u) {
                monitor_failure="ItemView transform target malformed";return 0;
            }
        }
    }
    int angles[3]={0};
    if (phase==2u && !(sys->state_flags&0x200u) && !(inventory_work.statusflg&0x40u) &&
        (sys->pad_ps&0x800u) && recvx_item_display_check_angles(r,angles)) {
        monitor_failure="ItemModelCheck DrawSubItem angles malformed";return 0;
    }
    const unsigned before_mode=inventory_work.mode;
    if (phase==7u && !(sys->state_flags&0x200u))
        monitor_file_reset_reader_parts();
    file_source_failure=NULL;
    fv_ItemView(&inventory_work,r,message_runtime.selection,angles);
    if (file_source_failure) {
        monitor_failure=file_source_failure;
        fprintf(stderr,"Native boundary failure: boundary=inventory.item-view.source "
            "caller=ItemView phase=%u item=%u resource=%u result_phase=%u mesid=%u "
            "action=%d slot=%u room=%d/%d frame=%d tick=%u task=%d script_pc=0x%x "
            "generation=%llu status=0x%08x callback=0x%08x partial_writes=retained reason=%s\n",
            phase,inventory_work.itemid,r->display_resource_id,inventory_work.testmode,
            inventory_work.mesid,inventory_work.actioncount,inventory_work.inspect_slot,
            sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,
            event_runtime.pc,(unsigned long long)room_resource_generation,
            inventory_work.statusflg,sys->cb_flg,file_source_failure);
        return 0;
    }
    if (phase==7u && inventory_work.subscreenmode==0x80u) {
        /* Source ItemView already called FileFlagInit/StatusToFileView/
         * GetFile. Attach existing file resources without resetting those
         * source writes or switching through item139 folder selection. */
        inventory_work.sspb=sys->memp;
        file_view_active=1;file_selection_active=0;file_page_visible=0;
        inventory_work.statusflg|=0x40000u;cnt=0;
    }
    if (inventory_work.mode!=before_mode)inspection_transition=1;
    if (phase!=inventory_work.testmode || inventory_work.mode!=before_mode)
        fprintf(stderr,"Monitor ItemView source transition: phase=%u->%u mode=%u item=%u resource=%u "
            "mesid=%u action=%d slot=%u callback=0x%08x status=0x%08x\n",
            phase,inventory_work.testmode,inventory_work.mode,inventory_work.itemid,r->display_resource_id,
            inventory_work.mesid,inventory_work.actioncount,inventory_work.inspect_slot,sys->cb_flg,inventory_work.statusflg);
    return 1;
}

static int monitor_inventory_input_tick(void)
{
    if (!sys || !inventory_work.subscreenmode || !inventory_palettes.active) {
        monitor_failure = "bhSysCallItemselect unowned inventory state";
        return 0;
    }
    /* Original bhSysCallItemselect calls StatusMain only after ItemTaskCheck
     * releases bit0x200. StatusMain retires the previous ItemUse request before
     * every dispatch, including pickup, opening and file-view frames. A USE
     * produced later in this call remains visible to the next Event task. */
    if (!(sys->ts_flg & 0x200u)) sys->cb_flg &= ~0x400u;
    /* Reader input/progression runs in the following animation slot. */
    if (file_view_active || file_selection_active) return 1;
    if (!inventory_work.status_initialized) {
        file_source_failure=NULL;
        if(!inventory_work.pip || (unsigned char)sys->ply_id>=4u ||
           inventory_work.pip!=sys->itm+(unsigned char)sys->ply_id*16u ||
           inventory_work.listcsr_0>=12u || inventory_work.flgtest>1u ||
           ((inventory_work.pip[2]>>16)&255u)>=156u) {
            monitor_failure="StatusMain entry live work malformed";return 0;
        }
        if ((sys->cb_flg & 0x20010u) == 0x10u) monitor_pickup_context("StatusMain", "entry");
        if(!fv_StatusMainEntry()) {
            monitor_failure=file_source_failure?file_source_failure:"StatusMain entry service required";
            fprintf(stderr,"Native boundary failure: boundary=inventory.status.entry caller=StatusMain/case1 "
                "room=%d/%d frame=%d tick=%u task=%d script_pc=0x%x generation=%llu "
                "load_serial=%llu screen=0x%x mode=%u/%u status=0x%08x callback=0x%08x "
                "flgtest=%u check=0x%x item=%u partial_writes=retained reason=%s\n",
                sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
                (unsigned long long)room_resource_generation,(unsigned long long)item_display_load_serial,
                inventory_work.subscreenmode,inventory_work.mode,inventory_work.testmode,
                inventory_work.statusflg,sys->cb_flg,inventory_work.flgtest,inventory_work.flgchk,
                inventory_work.itemid,monitor_failure);
            return 0;
        }
        /* Only derived native views attach after the original arm succeeds.
         * FILE/PARTS/source flags and inherited item selection are not reset. */
        inventory_work.status_initialized=1;
        if(inventory_work.subscreenmode==0x80u) {
            file_view_active=1;file_selection_active=0;
            file_page_visible=0;file_draw_message=0;file_title_draws.count=0;
        }
        fprintf(stderr,"Monitor StatusMain entry: screen=0x%x mode=%u/%u item=%u flgtest=%u check=0x%x owner=source-case1\n",
            inventory_work.subscreenmode,inventory_work.mode,inventory_work.testmode,
            inventory_work.itemid,inventory_work.flgtest,inventory_work.flgchk);
        return 1;
    }
    if(inventory_work.subscreenmode&4u)return 1; /* Original ItemBox runs after SpriteH below. */
    /* Pickup dispatch belongs after SpriteH/UV in the animation slot. */
    if ((inventory_work.subscreenmode&0xbfu)==8u) return 1;
    if ((inventory_work.subscreenmode&0xbfu)!=2u) {
        monitor_failure="StatusMain ordinary screen owner required";return 0;
    }
    /* Continuous ordinary control and motion share one dispatch below. */
    return 1;
}

int recvx_monitor_player_body_visible(void)
{
    const RecvxMonitorDrawViewContext *view = recvx_monitor_model_draw_view_context();
    const uint32_t point_flags = view ? view->part_flags : sys ? sys->pt_flg : 0u;
    const uint32_t status = view ? view->player_draw_status : player_stflg;
    const uint32_t model = view ? view->player_draw_model_flags : room_runtime.player_state.model_flags;
    return player_host && room_runtime.player_placement.valid &&
        (point_flags & 1u) && !(status & 0x01000000u) && !(model & 1u);
}

unsigned recvx_monitor_player_draw_status(void)
{
    const RecvxMonitorDrawViewContext *view = recvx_monitor_model_draw_view_context();
    return view ? view->player_draw_status : player_stflg;
}

static int monitor_inventory_status_tick(void)
{
    if(!inventory_work.subscreenmode && !inventory_work.status_initialized && !inventory_palettes.active)return 1;
    /* Draw submissions belong to this tick; stale frames must not reappear. */
    inventory_work.window_back=(RecvxInventoryPulseDraw){0};
    inventory_work.healing_draw=(RecvxInventoryPulseDraw){0};
    inventory_work.pulse_frame=(RecvxInventoryPulseFrame){0};
    inventory_work.decoration_frame=(RecvxInventoryDecorationFrame){0};
    const int status_was_initialized = inventory_work.status_initialized;
    if (!monitor_inventory_input_tick()) {
        if (sys) {
            fprintf(stderr, "Monitor inventory input rejected: closing=%u step=%u taskloop=%u "
                "item=%u live_weapon=%u saved_weapon=%u status=0x%08x tasks=0x%08x "
                "callback=0x%08x palette_active=%u queue=0x%08x motion=%u "
                "screen=0x%x mode=%u/%u subcsr=%u cursor=%u/%u sakai=%u first_cursor=%u/%u "
                "pad_on=0x%08x pad_ps=0x%08x generation=%llu reason=%s\n",
                (unsigned)(inventory_work.mode==0x20u), (unsigned)cnt,
                (unsigned)inventory_work.taskloop, (unsigned)inventory_work.itemid,
                (unsigned)(uint8_t)player_weapon,
                (unsigned char)sys->ply_id < 4u ?
                    (unsigned)(uint8_t)sys->ply_wno[(unsigned char)sys->ply_id] : 255u,
                inventory_work.statusflg, sys->ts_flg, sys->cb_flg,
                inventory_palettes.active, sys->mn_md,
                (unsigned)player_actor.motion_number,
                (unsigned)inventory_work.subscreenmode,
                (unsigned)inventory_work.mode, (unsigned)inventory_work.testmode,
                (unsigned)inventory_work.subcsr, (unsigned)inventory_work.listcsr_0,
                (unsigned)inventory_work.listcsr_2, (unsigned)inventory_work.sakai,
                (unsigned)inventory_work.combine_first_slot,
                (unsigned)inventory_work.combine_first_screen,
                sys->pad_on, sys->pad_ps, (unsigned long long)room_resource_generation,
                monitor_failure ? monitor_failure : "unreported");
        }
        monitor_inventory_failure_latch(monitor_failure);
        return 0;
    }
    if (sys->ts_flg & 0x200u)
        return 1;
    if (!monitor_inventory_animation_tick(status_was_initialized)) { monitor_inventory_failure_latch(monitor_failure); return 0; }
    /* StatusMain calls both background fades after mode dispatch and
     * WindowJyoutai, including FILE, pickup, inspection and healing frames.
     * Task retirement above suppresses the entire StatusMain tail. */
    if (!inventory_work.subscreenmode || (sys->ts_flg & 0x200u)) return 1;
    if (!fv_StatusMainCommonPrefix(&inventory_work)) { monitor_inventory_failure_latch(monitor_failure); return 0; }
    const int pickup_model = (inventory_work.subscreenmode & 0xbfu) == 8u &&
        inventory_work.status_initialized && !sys->mn_md && (item_display_load.flags & 3u) == 2u &&
        item_display_load.read_texture != NULL;
    if (pickup_model) monitor_pickup_context("Model_Read_Set", "read-complete");
    if (!monitor_inventory_display_tick()) { monitor_inventory_failure_latch(monitor_failure); return 0; }
    if (pickup_model) monitor_pickup_context("DrawSubItem", "draw-ready");
    if (!monitor_inventory_refresh()) { monitor_inventory_failure_latch(monitor_failure); return 0; }
    if (!monitor_inventory_names_tick()) { monitor_inventory_failure_latch(monitor_failure); return 0; }
    /* StatusMain calls SpriteOnOff after command erasure and model
     * publication/retirement. Its terminal message tail runs once here,
     * after input consumers, including CHECK and combination wait frames. */
    if (recvx_message_inventory_tick(&sys->state_flags,
            inventory_work.subscreenmode, sys->pad_ps)) {
        monitor_failure = "SpriteOnOff common message tail malformed";
        monitor_inventory_failure_latch(monitor_failure);
        return 0;
    }
    if (!(sys->state_flags & 0x200u)) message_draws.count = 0;
    /* Original StatusMain consumes ViewCnt in its gated group traversal after
     * SpriteOnOff, including first entry and FILE return, never in the reader. */
    fv_StatusViewDelay(&inventory_work);
    if (!monitor_file_parts_tick()) return 0;
    return 1;
}

static int monitor_itemselect_task(void)
{
    if(!inventory_work.subscreenmode && !inventory_work.status_initialized &&
       !inventory_palettes.active && !(sys->ts_flg&0x200u))return 1;
    return monitor_inventory_task_tick();
}
/* The window supplies one logical menu sample. ItemTaskCheck still owns
 * entry/exit and only the active StatusMain dispatch may consume a click. */
void recvx_monitor_inventory_wheel(int steps)
{
    if(inventory_work.pointer_moved)inventory_work.pointer_wheel=steps;
}

/* Derive each group from the live SpriteH center. Preserve source travel
 * outside the expanded viewport at rest, and the local command/combination
 * motions relative to their parent. No writes to cen_pos or PARTS. */
float recvx_monitor_inventory_offset(unsigned center,float side)
{
    if(!(side>0.0f) || center==0u || center>=12u)return 0.0f;
    const int left=center==1u || center==2u || center==6u || center==8u || center==10u;
    const unsigned driver=center==11u?5u:center;
    const float start=cen_pos99[driver][0],end=cen_pos99[driver][2];
    const float t=start==end?0.0f:fminf(1.0f,fmaxf(0.0f,(cen_pos[driver][0]-end)/(start-end)));
    /* At 16:9, command x356 minus panel end x424 needs 68 + 12 clearance.
     * Keep ItemBox (10) aligned with its name rows (6) and preserve exit travel. */
    const float amount=roundf(side*(0.375f+0.625f*t));
    return left?-amount:amount;
}

void recvx_monitor_inventory_mouse(float x,float y,int moved,int click)
{
    recvx_monitor_inventory_mouse_view(x,y,moved,click,0.0f);
}

void recvx_monitor_inventory_mouse_view(float x,float y,int moved,int click,float side)
{
    inventory_work.pointer_wheel=0;
    inventory_work.pointer_moved=0;
    inventory_work.inspect_pitch=inventory_work.inspect_yaw=0;
    const int inspecting=recvx_monitor_inventory_controls()==RECVX_INVENTORY_INSPECT &&
        inventory_work.testmode==2u && !(inventory_work.statusflg&0x40u) &&
        sys && !(sys->state_flags&0x200u);
    if(!inspecting)inventory_work.inspect_pointer_valid=0;
    inventory_work.pointer_pickup=0;
    if(!moved)return; /* Keep the last valid anchor across idle scans. */
    if(!recvx_monitor_inventory_ui_active() || !(side>=0 && side<=107.0f) ||
       !(x>=-side && x<640+side && y>=0 && y<480)) {
        inventory_work.inspect_pointer_valid=0;
        return;
    }
    if(inspecting) {
        if(inventory_work.inspect_pointer_valid && !click) {
            /* One full turn per 256 logical pixels, independent of scan rate. */
            inventory_work.inspect_yaw=(int)roundf((x-inventory_work.pointer_x)*256.0f);
            inventory_work.inspect_pitch=(int)roundf((inventory_work.pointer_y-y)*256.0f);
        }
        inventory_work.inspect_pointer_valid=1;
    }
    inventory_work.pointer_side=side;
    inventory_work.pointer_x=x;
    inventory_work.pointer_y=y;
    inventory_work.pointer_click=click;
    inventory_work.pointer_moved=1;
}

/* A pointer edge belongs to the previously published modal, for one
 * scheduler scan only. Never convert it into a device packet. */
static enum MenuMouseOwner monitor_mouse_owner(void)
{
    if(!sys)return MouseNone;
    const RecvxGameOverDraw *death=recvx_monitor_gameover_draw();
    const RecvxComputerFrame *computer=NULL;
    if(recvx_monitor_typewriter_menu())return MouseSave;
    if(death && death->retry_prompt && death->retry_cursor)return MouseRetry;
    if(recvx_monitor_ranking_frame(NULL))return MouseRank;
    if(recvx_monitor_computer_frame(&computer))return MouseComputer;
    if(monitor_message_active() && message_draws.count &&
       (sys->state_flags&0x9000u) && !recvx_monitor_inventory_ui_active())
        return MouseDialog;
    if(event_runtime.battle_selection_mask && sys->gm_mode==3 && sys->stg_no==5 &&
       sys->rom_no==50 && !sys->rcase && !(sys->ts_flg&0x80u))return MouseBattle;
    return MouseNone;
}

int recvx_monitor_battle_card(void)
{
    /* bhCk uses MSB-first bit numbering: sp 26, rm 10 and 31. */
    if(!event_runtime.battle_selection_mask || monitor_mouse_owner()!=MouseBattle ||
       !(sys->sp_flg&0x20u) || battle_view>=0 || !(sys->room_flags&1u))return -1;
    /* Cancel clears rm10 before event 25 restores the portraits. Keep
     * the opaque menu until its task has retired the old two-panel art. */
    if(!(sys->room_flags&0x200000u) &&
       !(event_runtime.tasks[0].active && event_runtime.tasks[0].event_id==25u))return -1;
    return battle_card;
}

static unsigned battle_portrait_pointer_edge(void)
{
    /* RM5500 scene 1: sp26 ready, rm31 active, rm10 perspective, rm2 busy.
     * Consume clicks during transitions without queuing a turn or confirm. */
    if(!(sys->sp_flg&0x20u) || !(sys->room_flags&1u) ||
       (sys->room_flags&(0x200000u|0x20000000u)) || battle_view>=0)return 0u;
    if(menu_mouse.click==2)return 0x1000u;
    if(menu_mouse.click==1) {
        /* Scripts 28/29 move the 40x40 arrows (effects 7/9) two pixels
         * inward. Cover both poses plus four pixels on the 640x480 canvas. */
        const int x=menu_mouse.x,y=menu_mouse.y;
        if(y>=228 && y<276) {
            if(x>=40 && x<90)return 4u;
            if(x>=550 && x<600)return 8u;
        }
        return 0x800u;
    }
    return menu_mouse.wheel>0?4u:menu_mouse.wheel<0?8u:0u;
}

static void battle_card_input(void)
{
    const unsigned press=event_runtime.pad_press;
    const int mouse=menu_mouse.owner==MouseBattle && !press && !(event_runtime.pad_on&0x180fu);
    menu_mouse.owner=MouseNone;
    /* Selector 2 accepts held directions. Suppress them between card edges.
     * Only send a turn to the RDX when crossing its perspective boundary. */
    event_runtime.pad_on&=~12u;
    event_runtime.pad_press&=~0x180cu;
    if((press&0xe000u) || battle_confirm==BattleCommitted)return;
    if((press&0x1000u) || (mouse && menu_mouse.click==2)) {
        battle_confirm=BattleBrowsing;
        if(!(sys->room_flags&0x20000000u)) {
            event_runtime.pad_press|=0x1000u;
            battle_card=0;
        }
        return;
    }
    if(!battle_confirm) {
        const int previous_card=battle_card;
        const int wheel=mouse?menu_mouse.wheel:0;
        if((press&4u) || wheel>0)battle_card=(battle_card+2)%3;
        else if((press&8u) || wheel<0)battle_card=(battle_card+1)%3;
        else if(mouse && menu_mouse.y>=RECVX_CARD_TOP &&
                menu_mouse.y<RECVX_CARD_TOP+RECVX_CARD_HEIGHT) {
            const int x=menu_mouse.x-RECVX_CARD_LEFT;
            if(x>=0 && x<3*RECVX_CARD_PITCH && x%RECVX_CARD_PITCH<RECVX_CARD_WIDTH) {
                battle_card=x/RECVX_CARD_PITCH;
                if(menu_mouse.click==1)battle_confirm=BattleQueued;
            }
        }
        /* The two third-person cards share one RDX selection. No source
         * perspective change occurs to provide a cursor sound between them. */
        if(previous_card!=battle_card && battle_modes[previous_card]!=RECVX_BATTLE_FIRST &&
           battle_modes[battle_card]!=RECVX_BATTLE_FIRST && !battle_confirm)CallSystemSe(0,2);
        if(press&0x800u)battle_confirm=BattleQueued;
    }
    if(sys->room_flags&0x20000000u)return; /* rm 2: source animation */
    const int first=(sys->room_flags&0x80000000u)!=0;
    if(first!=(battle_modes[battle_card]==RECVX_BATTLE_FIRST))
        event_runtime.pad_press|=first?8u:4u; /* events 20/21 */
    else if(battle_confirm) {
        event_runtime.pad_press|=0x800u; /* event 24 */
        battle_confirm=BattleCommitted; /* retain until SyukanModeSet */
    }
}

int recvx_monitor_pointer_modal(void) {return monitor_mouse_owner()!=MouseNone;}

int recvx_monitor_run_dialog(void)
{
    const enum MenuMouseOwner owner=monitor_mouse_owner();
    return owner==MouseDialog || (owner==MouseNone && recvx_monitor_message_input());
}

void recvx_monitor_save_scroll(unsigned top)
{
    if(top>RECVX_TYPEWRITER_SLOTS-RECVX_TYPEWRITER_ROWS || monitor_mouse_owner()!=MouseSave)return;
    menu_mouse.owner=MouseSave;
    menu_mouse.x=menu_mouse.y=-1;
    menu_mouse.click=menu_mouse.wheel=0;
    menu_mouse.save_top_plus_one=top+1u;
}

void recvx_monitor_menu_mouse(float x,float y,int moved,int click,int steps)
{
    menu_mouse.save_top_plus_one=0;
    menu_mouse.owner=MouseNone;
    if(!sys || (!moved && !steps) || !(x>=0 && x<640 && y>=0 && y<480))return;
    menu_mouse.owner=monitor_mouse_owner();
    menu_mouse.x=(int)x;menu_mouse.y=(int)y;menu_mouse.click=click;menu_mouse.wheel=steps;
}

static unsigned dialog_pointer_edge(void)
{
    if(menu_mouse.owner!=MouseDialog)return 0;
    menu_mouse.owner=MouseNone;
    if(!monitor_message_active() || !message_draws.count || message_runtime.timer ||
       ((sys->pad_on|sys->pad_ps)&0x180fu))return 0;
    if(sys->state_flags&0x400000u)return 0;
    if(!(sys->state_flags&0x8000u))
        return menu_mouse.click==1 && (sys->state_flags&0x5000u)==0x1000u?0x800u:0;
    const int count=message_runtime.selection_count;
    if(count<1 || count>16 || count!=message_draws.choice_count ||
       message_runtime.selection<0 || message_runtime.selection>=count)return 0;
    if(menu_mouse.wheel)return menu_mouse.wheel>0?4u:8u;
    int target=-1;
    float best=200.0f;
    for(int i=0;i<count;++i) {
        const float dx=(float)menu_mouse.x-message_draws.choice_x[i];
        const float dy=(float)menu_mouse.y-message_draws.choice_y[i];
        if(dx>=0 && dx<160 && dy>=-5 && dy<26 && dx+fabsf(dy)<best) {
            best=dx+fabsf(dy);
            target=i;
        }
    }
    if(target<0 || menu_mouse.click==2)return 0;
    if(message_runtime.selection!=target)message_runtime.flash=0;
    message_runtime.selection=target;
    return menu_mouse.click==1?0x800u:0;
}

static int inventory_pointer_hit(const RecvxFilePart *part,const RecvxInventoryMenuAtlas *cell)
{
    if(!(part->atr&0x20u) || part->cen_no>=12u)return 0;
    const float dx=inventory_work.pointer_x-recvx_monitor_inventory_offset(part->cen_no,inventory_work.pointer_side)-
        floorf(part->pos[0]+cen_pos[part->cen_no][0]);
    const float dy=inventory_work.pointer_y-floorf(part->pos[1]+cen_pos[part->cen_no][1]);
    return dx>=0 && dx<(float)cell->sx && dy>=0 && dy<(float)cell->sy;
}

#include "inventory_mouse.inc"

static unsigned inventory_pointer_edge(MonitorInventoryWork *st)
{
    if((sys->ts_flg&0x200u) || (st->statusflg&0x40u) ||
       ((sys->pad_on|sys->pad_ps)&0x589fu))return 0;
    const unsigned click=st->pointer_click==1 ? 0x800u : st->pointer_click==2 ? 0x1000u : 0u;
    if(st->pointer_wheel) {
        const int up=st->pointer_wheel>0;
        if(file_selection_active && fvwork.mode_01==2)return up?1u:2u;
        if((st->subscreenmode&0xbfu)==2u && st->mode==4u && st->testmode==1u &&
           !(st->statusflg&0x802020u) && parts_06b[9].setnum>=2u &&
           parts_06b[9].setnum<=4u && st->maincsr<=parts_06b[9].setnum &&
           st->itemid<156u)return up?1u:2u;
        if(file_view_active || (file_selection_active && fvwork.mode_01==1))return up?4u:8u;
        if((st->subscreenmode&0xbfu)==4u && st->testmode==2u && !st->number && !st->wait &&
           !(sys->state_flags&0x200u) && st->ips1==st->ipsdisp &&
           (unsigned)st->ips1<monitor_box_capacity())return up?1u:2u;
        return 0;
    }
    if(file_selection_active || file_view_active)return inventory_pointer_file(st,click);
    const unsigned screen_mode=st->subscreenmode&0xbfu;
    if(screen_mode==8u) {
        if(st->testmode==1u || st->testmode==4u)
            return (sys->cb_flg&0x1000u) && (sys->state_flags&0x4000u) ? st->pointer_pickup : 0u;
        return (sys->state_flags&0x8000u) ? 0u : click;
    }
    const int box=screen_mode==4u;
    if((!box && screen_mode!=2u) || (st->statusflg&0x20u) ||
       (unsigned char)sys->ply_id>=4u || st->pip!=sys->itm+(unsigned char)sys->ply_id*16u ||
       st->listcsr_0<1u || st->listcsr_0>=12u || st->listcsr_2<1u || st->listcsr_2>=12u ||
       ((st->pip[st->listcsr_0]>>16)&255u)>=156u)return 0;
    /* A terminal message consumes the edge in SpriteOnOff, after the
     * command has blocked further actions for this tick. */
    if((sys->state_flags&0xd200u)==0x5200u &&
       ((box && st->testmode==2u) || (!box && st->mode==4u && st->testmode==3u) ||
        (!box && monitor_inventory_combining() && st->subcsr==1u && monitor_item_prompt_active())))return click;
    if(box && st->testmode!=1u)return inventory_pointer_box(st,click);
    if(box && click==0x800u && inventory_pointer_hit(&parts_15b[22],&parts_10[0]))return 0x1000u;
    if(!box && st->mode==8u) {
        if(click)return click;
        const unsigned direction=(st->inspect_yaw>0?8u:st->inspect_yaw<0?4u:0u) |
            (st->inspect_pitch>0?1u:st->inspect_pitch<0?2u:0u);
        st->inspect_mouse_turn=direction!=0u;
        return direction;
    }
    const int combining=!box && monitor_inventory_combining();
    if(combining) {
        if(st->subcsr==5u)return click;
        if(st->subcsr!=1u || (sys->state_flags&0x200u))return 0;
    } else if(st->testmode!=1u)return 0;
    if(!box && st->mode==1u && st->pointer_click==1) {
        /* Adopt CursorMove's switch of focus. MainCommand still owns the
         * prompt, command admission and four-tick activation animation. */
        for(unsigned i=0;i<4u;++i) {
            if(!inventory_pointer_hit(&parts_00b[i],&parts_00[0]))continue;
            parts_09b[0].atr&=0xdfu;
            st->mode=2;
            st->testmode=0;
            st->maincsr=(uint16_t)i;
            sys->state_flags&=~0x200u;
            return click;
        }
    }
    const unsigned confirm=st->pointer_click==1 ? 0x800u : 0u;
    if(box || combining || (st->mode==1u && (parts_09b[0].atr&0x20u))) {
        if(st->pointer_click==2)return 0x1000u;
        /* ItemSet emits one PARTS per storage slot. A wide item occupies
         * two screen cells and retains the side for vertical navigation. */
        unsigned screen=1;
        for(unsigned slot=1;slot<12u;++slot) {
            const RecvxFilePart *part=&parts_14b[slot];
            const RecvxInventoryMenuAtlas *cell=&parts_18[slot];
            if(box && slot==1u && !(sys->cb_flg&0x180000u)) { ++screen;continue; }
            if(part->anim!=(int)slot || part->parts_num!=18u ||
               (cell->sx!=68 && cell->sx!=136) || cell->sy!=48)return 0;
            if(inventory_pointer_hit(part,cell)) {
                if(cell->sx==136 && st->pointer_x-recvx_monitor_inventory_offset(part->cen_no,st->pointer_side)>=
                   floorf(part->pos[0]+cen_pos[part->cen_no][0])+68.0f)
                    ++screen;
                if(screen>((sys->gm_flg&0x8000000u)?11u:9u))return 0;
                st->listcsr_0=(uint16_t)slot;
                st->listcsr_2=(uint16_t)screen;
                return confirm;
            }
            screen+=cell->sx==136 ? 2u : 1u;
        }
    } else if(st->mode==2u && !st->wait && st->number!=2 && st->maincsr<4u) {
        if(st->pointer_click==2)return 0x1000u;
        for(unsigned i=0;i<4u;++i) {
            if(!inventory_pointer_hit(&parts_00b[i],&parts_00[0]))continue;
            if(i!=st->maincsr)sys->state_flags&=~0x200u;
            st->maincsr=(uint16_t)i;
            return confirm;
        }
        /* A grid click here means Return. MainCommand owns its wait
         * and CursorInit. Never carry a click into the next command. */
        if(confirm && (sys->state_flags&0x4000u))for(unsigned slot=1;slot<12u;++slot) {
            if(parts_14b[slot].parts_num!=18u ||
               !inventory_pointer_hit(&parts_14b[slot],&parts_18[slot]))continue;
            st->maincsr=3;
            return confirm;
        }
    } else if(st->mode==4u && !(st->statusflg&0x802000u)) {
        /* TrigerSet publishes the last command row. Leave malformed
         * cursors untouched for the original ItemCommand admission. */
        const unsigned last=parts_06b[9].setnum;
        if(last<2u || last>4u || st->maincsr>last || st->itemid>=156u)return 0;
        if(st->pointer_click==2)return 0x1000u;
        for(unsigned i=0;i<=last;++i) {
            const RecvxFilePart *part=&parts_06b[13u+i];
            if(part->anim<7 || part->anim>12 ||
               !inventory_pointer_hit(part,&parts_10[(unsigned)part->anim]))continue;
            st->maincsr=(uint16_t)i;
            return confirm;
        }
        return confirm; /* Also accept a second click on the original item. */
    }
    return 0;
}

static int monitor_itemselect_status(void)
{
    const int moved=inventory_work.pointer_moved;
    inventory_work.pointer_moved=0;
    const int pointer=moved && recvx_monitor_inventory_ui_active();
    const unsigned before_slot=inventory_work.listcsr_0,before_command=inventory_work.maincsr;
    /* Hit-test the displayed FILE parts before StatusMain rebuilds them.
     * Clear even on idle ticks and early exits to retire hidden buttons. */
    const unsigned edge=pointer?inventory_pointer_edge(&inventory_work):0u;
    memset(&file_parts_frame,0,sizeof(file_parts_frame));
    if(!pointer)return monitor_inventory_status_tick();
    if(!edge && !inventory_work.pointer_click && !inventory_work.pointer_wheel &&
       (before_slot!=inventory_work.listcsr_0 || before_command!=inventory_work.maincsr) &&
       recvx_system_sound_play_menu(2)) {
        monitor_failure="inventory pointer navigation sound rejected";
        return 0;
    }
    /* ItemCommand reads pad_on before pad_ps. These bits were free on
     * admission. Remove just the borrowed edge even on a rejected tick. */
    sys->pad_on|=edge;
    sys->pad_ps|=edge;
    const int accepted=monitor_inventory_status_tick();
    inventory_work.inspect_mouse_turn=0;
    sys->pad_on&=~edge;
    sys->pad_ps&=~edge;
    return accepted;
}
static int monitor_itemselect_casings(void)
{
    /* ItemTaskCheck retired the menu without entering StatusMain. */
    memset(&file_parts_frame,0,sizeof(file_parts_frame));
    if(monitor_clear_casings(NULL)) {
        monitor_failure="bhSysCallItemselect bhDeleteYakkyou owner required";return 0;
    }
    return 1;
}
static int monitor_itemselect_fade(void)
{
    /* The existing presenter consumes the same SYS fade once after task
     * dispatch. Validate that derived command here, without a second draw. */
    uint32_t argb=0;
    if(recvx_screen_fade_color(&argb)<0) {
        monitor_failure="bhSysCallItemselect screen fade malformed";return 0;
    }
    return 1;
}

/* An early examine press can retire the saved Pad while bhFixEventCamPly
 * still holds the shot. Some scripts later request the same exit (st bit 10)
 * during GetItem. A live examination consumes it in Game as usual. */
static int monitor_declined_pickup_camera(void)
{
    const RecvxRoomEventCameraSelection *shot=&room_runtime.event_camera;
    const RecvxRoomEventCameraController *controller=&room_runtime.event_camera_controller;
    /* GetItem message 157, second choice, StatusCancel complete. Never infer
     * refusal from a missing callback: Event can consume a successful pickup. */
    if(inventory_work.subscreenmode!=8u || inventory_work.testmode!=5u ||
       (inventory_work.statusflg&0x100u) || !message_runtime.valid ||
       !message_runtime.system_table || message_runtime.index!=157u+1u ||
       message_runtime.selection!=101 || inventory_work.itemid!=player_interaction_item_id)
        return 1;

    /* Only finish an outstanding exit after the original examine owner is
     * gone. Leave live messages, cinematics, door transfers and eye views alone. */
    const uint32_t exit_request=0x200000u;
    if(!(sys->state_flags&exit_request) || !(sys->state_flags&1u) ||
       (sys->state_flags&(4u|8u|0x80u|0x200u|0x2000u|0x400000u|0x800000u)) ||
       message_pad.valid || player_action_work.examine_pending || !(sys->exm_attr&8u) ||
       (sys->gm_flg&(0x40u|0x1000u|0x2000u|0x20000u)) || !(sys->sp_flg&0x40u) ||
       (sys->cb_flg&(1u|4u|8u|0x10u|0x800u)) || door_room_load_pending ||
       !inventory_room_save_restored || inventory_room_save_generation!=room_resource_generation)
        return 1;

    /* CamSet resets the controller even for the same key. CamPauseSet also
     * pauses CAM_WORK, while camera_fixed_examine parks only the host controller. */
    if(!room_runtime.event_camera_active || !shot->valid || shot->mode ||
       controller->active || controller->mode!=3u || cam.mode0 ||
       controller->camera_number!=sys->fixcno || controller->keyframe_number!=sys->fixkno ||
       cam.evc_no!=sys->fixcno || cam.keyf_no!=sys->fixkno ||
       shot->camera_number!=sys->fixcno || shot->keyframe_number!=sys->fixkno)
        return 1;

    char error[192]={0};
    const int result=monitor_event_camera_apply(1u,NULL,0,error,sizeof(error));
    fprintf(stderr,"Monitor boundary=camera.examine.declined-pickup caller=bhSysCallItemselect "
        "room=%d/%d/%d generation=%llu frame=%d tick=%u task=%d script_pc=0x%x "
        "item=%u camera=%u key=%u result=%d reason=%s\n",
        sys->stg_no,sys->rom_no,sys->rcase,(unsigned long long)room_resource_generation,
        sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
        (unsigned)inventory_work.itemid,(unsigned)sys->fixcno,(unsigned)sys->fixkno,
        result,result?error:"released");
    if(result) {
        monitor_failure="Declined pickup fixed camera restoration required";
        return 0;
    }
    sys->state_flags&=~exit_request;
    njClipZ(room_game_clip.near_z,room_game_clip.far_z);
    return 1;
}

int recvx_monitor_inventory_tick(void)
{
    if(inventory_failure.active) {monitor_failure=inventory_failure.reason;return 0;}
    if(!sys) {monitor_failure="bhSysCallItemselect SYS owner required";return 0;}
    inventory_name_ready=0;inventory_name_draws.count=0;
    inventory_close_pending=0;
    if(!fv_bhSysCallItemselect()) {
        monitor_inventory_failure_latch(monitor_failure);return 0;
    }
    if(inventory_close_pending) {
        if (inventory_work.subscreenmode == 8u)
            monitor_pickup_context("ItemTaskCheck", "room-restored");
        if(!monitor_declined_pickup_camera()) {
            monitor_inventory_failure_latch(monitor_failure);return 0;
        }
        /* Native views retire only after every source service accepted. Source
         * task/callback/status writes have already executed in their order. */
        if(message_runtime.valid) {
            memset(&message_runtime,0,sizeof(message_runtime));
            sys->state_flags&=~0x8dc00u;sys->cb_flg&=~0x20003000u;
            message_draws.count=0;
        }
        inventory_work.subscreenmode=0;inventory_work.status_initialized=0;
        inventory_work.pointer_moved=0;
        inventory_work.inspect_pointer_valid=0;
        inventory_work.bxp=NULL;
        inventory_work.combine_first_slot=0;inventory_work.combine_first_screen=0;
        inventory_work.combine_animation=(MonitorCursorAnimation){0};
        for(unsigned i=0;i<3u;++i)parts_09b[i].atr&=0xdfu;
        recvx_model_textures_destroy(inventory_room_backup,inventory_room_count);
        inventory_room_backup=NULL;inventory_room_count=inventory_active=0;
        memset(inventory_model_depth,0,sizeof(inventory_model_depth));
        /* Dynamic loot has no bhItmSetCk caller to consume the confirmation.
         * Retire it before the next authored ATR can see a stale result. */
        if(axe_pickup)sys->cb_flg&=~0x800u;
        axe_pickup=0;
        inventory_saved_memory=NULL;
        inventory_room_save=NULL;inventory_room_save_generation=0;inventory_room_save_restored=0;
        inventory_close_pending=0;
        fprintf(stderr,"Monitor inventory close committed: owner=bhSysCallItemselect room=%d/%d generation=%llu "
            "player=%u costume=%u weapon=%u eye=%u scope=%u clip=%.1f/%.1f\n",
            sys->stg_no,sys->rom_no,(unsigned long long)room_resource_generation,
            (unsigned)(uint8_t)sys->ply_id,(unsigned)(uint8_t)sys->costume,(unsigned)(uint8_t)player_weapon,
            (unsigned)((sys->gm_flg >> 6) & 1u),(unsigned)((sys->state_flags >> 23) & 1u),
            room_runtime.camera.clip_near,room_runtime.camera.clip_far);
    }
    return 1;
}

#include "room_sound_finish.inc"

/* mcWriteStartSaveFile projects the destination before both SAVEFILE and
 * bhPushGameData. Keep the live room installed until its scripted door. */
static void monitor_project_midpoint(uint8_t payload[RECVX_PS2_SAVE_PAYLOAD_SIZE])
{
    payload[0x09] = 6u; payload[0x0a] = 0u;
    payload[0x0b] = 0u; payload[0x0c] = 0u;
    const uint32_t events = monitor_u32(payload + 0x18) & ~0x80u;
    memcpy(payload + 0x18, &events, sizeof(events));
    const uint32_t checksum = recvx_ps2_payload_checksum(payload, RECVX_PS2_SAVE_PAYLOAD_SIZE);
    memcpy(payload + 0x834, &checksum, sizeof(checksum));
}

static int monitor_publish_retry_checkpoint(int midpoint)
{
    uint8_t payload[RECVX_PS2_SAVE_PAYLOAD_SIZE];
    if (!monitor_capture_save_span(payload, sys->itm, sys->save_ct, 1) ||
        !monitor_apply_save_span(payload, MONITOR_TITLE_RETURN_COPY_BYTES)) {
        monitor_failure = "bhPushGameData live save-span owner required";
        return 0;
    }
    if (midpoint) monitor_project_midpoint(payload);
    memcpy(retry_checkpoint.bytes, payload, sizeof(payload));
    retry_checkpoint.triple = crossbow_triple;
    retry_checkpoint.valid = 1u;
    /* A midpoint retry loads the next stage. No originating bank, including
     * late acceptance by this generation, may follow it across the handoff. */
    retry_checkpoint.generation = midpoint ? 0 : room_resource_generation;
    retry_checkpoint.sound_key = midpoint ? 0u : game_sound_context.room_sound_key;
    retry_checkpoint.sound_valid = !midpoint && room_sound_resume.bank_accepted &&
        room_sound_resume.bank_generation == room_resource_generation;
    if (retry_checkpoint.sound_valid) retry_checkpoint.enemy_shot = room_sound_resume.enemy_shot;
    else memset(&retry_checkpoint.enemy_shot, 0, sizeof(retry_checkpoint.enemy_shot));
    fprintf(stderr,"Monitor boundary=retry.checkpoint caller=bhPushGameData room=%d/%d/%d "
        "generation=%llu hp=%d owner=source-freemem midpoint=%d sound_valid=%u\n",
        (int)payload[0x09], (int)payload[0x0a], (int)payload[0x0b],
        (unsigned long long)room_resource_generation, player_hp, midpoint, retry_checkpoint.sound_valid);
    return 1;
}

static int monitor_room_checkpoint(void)
{
    return monitor_publish_retry_checkpoint(0);
}

/* All bhPushGameData callers share this session checkpoint; no task-local
 * snapshot or second retry state. Preserve the accepted source save prefix
 * and propagate capture failures instead of allowing the script to continue. */
static int monitor_event_retry_point(void *context)
{
    (void)context;
    return monitor_room_checkpoint() ? 0 : -1;
}

/* RM3140 event 2 starts the looping cue once at EVT+0x72e. SAVEFILE
 * retains the pickup and gas timer, but not the ADX stream inherited by
 * the preparation room and corridor. Never replay the event or its clock. */
static int monitor_restore_escape_bgm(int arrival_request)
{
    if (!room_sound_resume.saved_entry || sys->gm_mode == 3 || merc_title_session ||
        sys->stg_no != 3 || sys->rcase != 0 || (game_sound_context.source_ss_flg & 1u) ||
        (sys->rom_no != 14 && sys->rom_no != 13 && sys->rom_no != 8) ||
        sys->evt_tmd != 1 || sys->evt_tim <= 0 ||
        !(sys->event_flags[2] & 0x04000000u) || /* ev69: gas active */
        !(sys->item_flags[0] & 0x40u) ||        /* it25: painting taken */
        !(sys->event_flags[7] & 0x20000000u) || /* ev226: outbreak triggered */
        (sys->event_flags[6] & 0x4000u))        /* ev209: corridor scene started */
        return 0;

    /* Com_ExecRoomFadeIn consumes even a deferred stop. Respect that
     * request as well as any stream already owned by the new session. */
    if (arrival_request || CurrentBgmNo != -1) return 0;
    unsigned playing = 0;
    int result = recvx_adx_runtime_play_flag(0u, &playing);
    if (!result && playing) return 0;
    if (!result) result = recvx_game_sound_play_bgm_ex(&game_sound_context, 117, 0, -20);
    fprintf(stderr, "Monitor boundary=countdown.restore-bgm caller=case16 "
        "room=%d/%d/%d entry=%u generation=%llu units=%d track=117 result=%d "
        "arrival=accepted replay=refused\n",
        sys->stg_no, sys->rom_no, sys->rcase, (unsigned)sys->pos_no,
        (unsigned long long)room_resource_generation, sys->evt_tim, result);
    return result;
}

static int monitor_room_sound_resume_tick(uint32_t *mode)
{
    if (!monitor_room_publication_matches() ||
        room_sound_resume.generation != room_resource_generation || !event_initialized ||
        room_sound_resume.failure || monitor_sound_bank_status()) {
        monitor_failure = "Monitor post-InitEvent sound receipt required; replay refused";
        return 0;
    }
    const unsigned submode = (*mode >> 8) & 255u;
    if (submode == 11u) {
        if (!(sys->sdm_flg & 1u) && (sys->ts_flg & 0x800u))
            *mode = (*mode & ~0xff00u) | 0x1000u;
        return 1;
    }
    if (submode != 16u || room_sound_resume.arrival_attempted) {
        monitor_failure = "Monitor room arrival prefix cannot be replayed";
        return 0;
    }
    room_sound_resume.arrival_attempted = 1u;
    /* SendSoundCommand1 is the shared Com_ExecRoomFadeIn consumer. */
    const int arrival_request = ReqFadeBgmNo;
    room_sound_resume.failure = recvx_game_sound_room_arrival(&game_sound_context);
    if (room_sound_resume.failure) {
        monitor_failure = "Monitor case16 room arrival source consumer required";
        return 0;
    }
    room_sound_resume.failure = monitor_restore_escape_bgm(arrival_request);
    if (room_sound_resume.failure) {
        monitor_failure = "Monitor case16 saved escape BGM required";
        return 0;
    }
    source_room_sound_finish_flags();
    if (!fv_MonitorRoomArrivalTail(mode)) {
        room_sound_resume.failure = -1;
        return 0;
    }
    room_sound_resume.complete = 1u;
    /* Loaded rooms have no bhStartDoorDemo case 1 to reopen Event after
     * bhInitEvent clears its scheduler bit. Restore that bit when the
     * loaded room is ready to resume Game and Event. */
    if (!room_sound_resume.door && (native_load_applied || title_return_owner.placed))
        sys->sp_flg |= 0x10u;
    fprintf(stderr, "Monitor room sound complete: generation=%llu door=%u "
        "sdm=%u flags=0x%08x publication=bound reveal=owner-pending\n",
        (unsigned long long)room_resource_generation, room_sound_resume.door,
        sys->sdm_mode, sys->sdm_flg);
    return monitor_source_sound_task_result(1);
}

/* Native equivalent of Adv_ChangeDiscScreen's archive remount. The DVD
 * contains both sets: immutable range lookup replaces CRI partition tables.
 * Keep SYS.ss_flg as the only selector; do not replace the content device,
 * stop resident audio, rewind the departure arena or publish the target early.
 * Preflight all selector-dependent mounts before the source flag writes, so
 * refusal/waiting retains the old selector and an accepted switch cannot replay.
 */
static int monitor_change_disc_archives(unsigned stage)
{
    static const char *const stems[] = {"BGM", "VOICE", "MULTSPQ", "ITEM"};
    const unsigned archive_number = (sys->ss_flg & 1u) ? 1u : 2u;
    const int pending = recvx_monitor_sound_bank_pending();
    const int transport = recvx_game_sound_bank_pending();
    const int file_status = GetReadFileStatus();
    if (pending < 0 || transport < 0 || file_status < 0) {
        monitor_failure = "Monitor disc-change retained sound/file failure";
        return 0;
    }
    /* Vsync/file service, not this observer, completes existing transports. */
    if (pending || transport || file_status || startup_read_handle || player_read_handle ||
        queued_weapon_handle || inventory_read.handle || file_read_pending ||
        title_return_owner.handle || sys->sdm_mode || (sys->sdm_flg & 1u)) return 1;
    if (door_resource_pending.active || inventory_active || file_view_active ||
        monitor_item_read_pending() ||
        (startup_owner.begun && !startup_owner.initialized) ||
        (player_read_owner.attempted && !player_read_owner.installed) ||
        (title_return_owner.attempted && !title_return_data_loaded)) {
        monitor_failure = "Monitor disc-change live departure resource borrower";
        return 0;
    }
    for (unsigned i = 0; i < sizeof(stems) / sizeof(stems[0]); ++i) {
        char name[32]; RecvxRange range; RecvxAfs archive;
        snprintf(name, sizeof(name), "%s%u.AFS", stems[i], archive_number);
        if (!recvx_disc_find(source, name, &range) ||
            !recvx_afs_open(source, range, &archive) || !archive.count) {
            fprintf(stderr, "Monitor boundary=disc.archives caller=Adv_ChangeDiscScreen "
                "target=%u archive=%s generation=%llu selector=retained reason=%s\n",
                stage, name, (unsigned long long)room_resource_generation, source->error);
            monitor_failure = "Monitor disc-change target archive mount required";
            return 0;
        }
    }
    char index_name[32]; RecvxRange index;
    snprintf(index_name, sizeof(index_name), "MULTSPQ%u.IDX", archive_number);
    if (!recvx_disc_find(source, index_name, &index) || index.size < 2u ||
        index.size > 4096u || (index.size & 1u)) {
        monitor_failure = "Monitor disc-change target MULTSPQ index required";
        return 0;
    }
    /* adv.c: Adv_ChangeDiscScreen, source order. Mount metadata has no native
     * mutable owner: each later consumer resolves its own validated range. The
     * ADV screen/task handoff is synchronous here; preserve the current queue
     * and scheduler, then resume this same mode4 on its next scan. */
    sys->ss_flg &= ~0x40000u;
    sys->ss_flg &= ~0x10000u;
    sys->ss_flg ^= 1u;
    sys->ss_flg &= ~0x20000u;
    sys->ss_flg &= ~0x10000u;
    fprintf(stderr, "Monitor disc archives switched: target=%u archive=%u "
        "flags=0x%08x generation=%llu mode=0x%08x owner=SYS.ss_flg "
        "device=retained room=departure-retained resume=next-monitor-scan\n",
        stage, archive_number, sys->ss_flg,
        (unsigned long long)room_resource_generation, sys->mn_md);
    return 1;
}

static int monitor_queue_tick(int isolated_startup)
{
    monitor_failure = NULL;
    /* A computer failure can have accepted arena/device/source writes before
     * task20. Reject before queue-begin can accept another pending word. */
    if(subtask_failure) {monitor_failure=subtask_failure;return 0;}
    if(options_failure) {monitor_failure=options_failure;return 0;}
    if(sp_failure) {monitor_failure=sp_failure;return 0;}
    if (inventory_failure.active) {
        monitor_failure = inventory_failure.reason;
        return 0;
    }
    if (room_sound_resume.failure) {
        monitor_failure = "Monitor room arrival prefix retained; session retirement required";
        return 0;
    }
    if (room_request_rejection.reason) { monitor_failure = room_request_rejection.reason; return 0; }
    if (room_demand && room_request_operand.valid && !monitor_room_request_matches()) {
        monitor_room_request_reject(monitor_failure);
        return 0;
    }
    if (!monitor_startup_matches() || !monitor_player_read_matches()) return 0;
    if (queued_weapon_failure) {
        monitor_failure = queued_weapon_reason ? queued_weapon_reason : "Monitor retained weapon read prefix";
        return 0;
    }
    if (title_return_owner.failure) { monitor_failure = title_return_owner.failure; return 0; }
    if (title_return_owner.attempted && !title_return_data_loaded) {
        unsigned entry;
        if (!monitor_title_return_identity(&entry)) return 0;
    }
    if (monitor_sound_bank_status()) {
        monitor_failure = "Monitor retained sound bank/control prefix; session retirement required";
        return 0;
    }
    if (!sys || !source) {
        monitor_failure = "Monitor queue without host session";
        return 0;
    }
    if (!monitor_room_initializer_ready()) return 0;
    /* Task15 can enable task4 after the scheduler has passed that slot.
     * Opening still rewinds the source arena on the next scan. Do not publish
     * persistent message/font pointers before that allocator owner runs. */
    if (monitor_phase == 0 && (sys->tk_flg & 0x30u)) {
        fprintf(stderr, "Monitor initialization deferred: pending_tasks=0x%08x owner=Title/Opening arena=unpublished\n",
                sys->tk_flg & 0x30u);
        return 1;
    }
    if (queued_weapon_handle && (queued_weapon_disc != source ||
        queued_weapon_generation != room_resource_generation ||
        queued_weapon_player != monitor_player_profile() ||
        queued_weapon_number != (unsigned char)player_weapon ||
        queued_weapon_selector != (sys->ss_flg & 1u))) {
        queued_weapon_failure = 1;
        queued_weapon_reason = monitor_failure = "Monitor pending weapon transport identity changed";
        return 0;
    }
    const uint32_t before = monitor_pending_word();
    if (sys->mn_setct<0 || sys->mn_setct>8 || monitor_dispatching) {
        monitor_failure = "Monitor queue invalid count or unfinished dispatch";
        return 0;
    }
    monitor_dispatching=1;
    fv_MonitorQueueBegin();
    if (before != monitor_pending_word())
        fprintf(stderr, "Monitor queue accepted: word=0x%08x count=%d active=0x%08x\n",
                before, sys->mn_setct, sys->mn_md);

    uint32_t mode = sys->mn_md;
    const unsigned kind = mode & 0xffu;
    const unsigned weapon_submode = (mode >> 8) & 255u;
    const int weapon_dispatch = kind == 3u || (monitor_phase == 6u &&
        (kind == 1u || (kind == 0u && isolated_startup)) &&
        (weapon_submode == 8u || weapon_submode == 9u || (kind == 0u && weapon_submode == 0u)));
    const int startup_dispatch = monitor_phase < 4u &&
        (kind == 1u || (kind == 0u && isolated_startup));
    const int player_dispatch = monitor_phase == 4u &&
        (kind == 1u || (kind == 0u && isolated_startup));
    int result = 1;
    /* Original task20 leaves an empty queue idle. Standalone room/door
     * diagnostics retain their explicit kind0 startup entry. */
    if (monitor_phase == 9u && room_sound_resume.generation &&
        !room_sound_resume.complete && (kind == 4u || (kind == 0u && isolated_startup))) {
        result = monitor_room_sound_resume_tick(&sys->mn_md);
        mode = sys->mn_md;
    } else if (monitor_phase < 9 && (kind == 1 || (kind == 0 && isolated_startup))) {
        result = monitor_initialization_tick(&sys->mn_md);
        mode = sys->mn_md;
        if (result && monitor_phase >= 9 && !room_sound_resume.generation)
            mode = 0;
    } else if (kind == 4) {
        /* Source bhStartDoorDemo publishes the destination before mode4.
         * Native departure recovery retains SYS until attachment, so every
         * request gate must read the same pending destination operand. */
        const unsigned stage = door_room_load_pending ? door_room_load_stage : (unsigned)(uint8_t)sys->stg_no;
        const int cross_disc = !(sys->ss_flg & 0x400000u) &&
            ((!(sys->ss_flg & 1u) && stage >= 6u) ||
             ((sys->ss_flg & 1u) && stage < 6u));
        if ((mode & 0xffff0000u) != 0u || (((mode >> 8) & 255u) > 7u && ((mode >> 8) & 255u) != 10u && ((mode >> 8) & 255u) != 20u) || monitor_phase < 7u || monitor_phase > 8u) {
            monitor_failure = "Monitor mode4 room/disc lifecycle required";
            result = 0;
        } else if (cross_disc) {
            result = monitor_change_disc_archives(stage);
        } else {
            result = monitor_initialization_tick(&sys->mn_md);
            mode = sys->mn_md;
            if (result && monitor_phase >= 9u && !room_sound_resume.generation) mode = 0;
        }
    } else if (kind == 2) {
        if ((mode & 0xffff0000u) != 0u || ((mode >> 8) & 255u) > 3u ||
            monitor_phase != 7u || !door_room_load_pending ||
            (((mode >> 8) & 255u) != 0u && !monitor_door_arena_matches())) {
            if (!monitor_failure) monitor_failure = "Monitor kind2 door lifecycle malformed/required";
            result = 0;
        } else {
            result = fv_MonitorDoorMode(&sys->mn_md);
            mode = sys->mn_md;
        }
    } else if (kind == 3) {
        if (((mode >> 8) & 255u) > 3u) {
            monitor_failure = "Monitor mode3 submode malformed";
            result = 0;
        } else {
            result = fv_MonitorWeaponMode(&sys->mn_md);
            mode = sys->mn_md;
        }
    } else if (kind == 5) {
        if (((mode >> 8) & 255u) > 4u) {
            monitor_failure = "Monitor mode 5 ItemTaskCheck lifecycle required";
            result = 0;
        } else {
            result = fv_MonitorInventoryMode(&sys->mn_md);
            mode = sys->mn_md;
            if (!result) monitor_inventory_failure_latch(monitor_failure);
        }
    } else if (kind == 6) {
        /* Mode6 mutates the authoritative word at the original write sites,
         * including partial writes when a checked resource service rejects. */
        result=monitor_item_load_tick(&sys->mn_md);
        mode=sys->mn_md;
        if(!result)monitor_inventory_failure_latch(monitor_failure);
    } else if (kind == 7) {
        result=sp_monitor_tick(&sys->mn_md);
        mode=sys->mn_md;
    } else if (kind != 0) {
        monitor_failure = kind == 5 ? "Monitor mode 5 subscreen resource lifecycle required" :
                                      "Monitor queued mode lifecycle required";
        result = 0;
    }
    if (!result && startup_dispatch)
        monitor_startup_reject(monitor_failure);
    if (!result && player_dispatch)
        monitor_player_read_reject(monitor_failure);
    if (!result && weapon_dispatch) {
        queued_weapon_failure = 1;
        if (!queued_weapon_reason) {
            queued_weapon_reason = monitor_failure ? monitor_failure : "Monitor weapon source service required";
            fprintf(stderr,"Native boundary failure: boundary=monitor.weapon-read.source caller=bhSysCallMonitor "
                "mode=0x%08x entry=%u player=%u weapon=%u generation=%llu room=%d/%d task=%d pc=0x%x "
                "logical=%u capacity=%zu disc=%p status=%d partial_writes=retained replay=refused reason=%s\n",
                sys->mn_md,queued_weapon_entry,queued_weapon_player,queued_weapon_number,
                (unsigned long long)queued_weapon_generation,sys->stg_no,sys->rom_no,event_runtime.task,event_runtime.pc,
                queued_weapon_size,queued_weapon_capacity,(void *)queued_weapon_disc,
                queued_weapon_handle ? ADXF_GetStat(queued_weapon_handle) : 0,queued_weapon_reason);
        }
    }
    /* PDM startup shares all later source consumers, including mode4. A late
     * refusal must not replay already accepted object/player/arena/room writes.
     * The existing PDM receipt is retired only with the cold session. */
    if (!result && title_return_owner.attempted)
        monitor_title_return_reject(monitor_failure ? monitor_failure :
            "Monitor PDM source initialization prefix required");
    /* Required dispatches retain accepted partial state; source completion
     * writes the head before shifting and leaves mn_md zero after a pop. */
    sys->mn_md=mode;
    fv_MonitorQueueFinish();
    if(result && quick_generation && kind==3u && !mode)quick_generation=0;
    monitor_dispatching=0;
    return result;
}

int recvx_monitor_task_tick(void) { return monitor_queue_tick(0); }
int recvx_monitor_tick(void) { return monitor_queue_tick(1); }

int recvx_monitor_arms_sound_tick(void)
{
    const int refused = monitor_sound_bank_status();
    if (refused) return refused;
    const int result = recvx_arms_sound_bank_tick_live(&arms_sound_bank, source);
    if (result) {
        sound_bank_owner.phase = RECVX_MONITOR_SOUND_FAILED;
        sound_bank_owner.result = result;
        fprintf(stderr,"Monitor boundary=arms.spq-read.source caller=VsyncFunc/LoadSoundPackFile "
            "room=%u:%u task=Vsync monitor_mode=%u generation=%llu owner_generation=%llu "
            "key=0x%04x entry=%u read_mode=%u result=%d replay=refused\n",
            (unsigned)(uint8_t)sys->stg_no,(unsigned)(uint8_t)sys->rom_no,sys->mn_md,
            (unsigned long long)room_resource_generation,(unsigned long long)sound_bank_owner.generation,
            arms_sound_bank.key,arms_sound_bank.entry,arms_sound_bank.read_mode,result);
    }
    if (result)
        monitor_failure = result == -2 ? "VsyncFunc arms sound pack malformed" :
            arms_sound_bank.read_mode == 3 ? "VsyncFunc arms SetRoomSoundFxLevelEx required" :
            "VsyncFunc arms SetSoundData SHOT_BANK native installation required";
    return result;
}

static int monitor_init_event_enemies(void)
{
    char error[192] = {0};
    const int last_loop = sys->loop_ct != 0 && sys->loop_now == sys->loop_ct - 1;
    /* bhInitEvent runs from the source game loop.  The final-loop gate is
     * derived from host loop state initialized by the system boundary. */
    const int enemy_frame_ok = room_runtime.actor_graph_owner ?
        monitor_actor_graph_frame(NULL) :
        recvx_room_control_enemies(&room_runtime, sys->sp_flg, sys->gm_flg, last_loop,
                                   error, sizeof(error)) == RECVX_ROOM_OK;
    if (!enemy_frame_ok) {
        fprintf(stderr, "Monitor bhControlEnemy required: %s\n",
                error[0] ? error : "unsupported actor state");
        for (unsigned record = 0; record < room_runtime.enemy_count; ++record) {
            const unsigned slot = room_runtime.enemy_pool_slot[record];
            if (slot >= room_runtime.enemy_pool_count) continue;
            const RecvxRoomActorState *actor = &room_runtime.actor_state[slot];
            const RecvxRoomEntityState *entity = &room_runtime.enemy_state[slot];
            fprintf(stderr,
                    "Monitor bhControlEnemy failure actor: record=%u pool=%u id=%u mode=%u/%u/%u/%u counters=%d/%d/%d/%d flags=0x%08x status=0x%08x model=%u\n",
                    record, slot, actor->id, actor->mode[0], actor->mode[1],
                    actor->mode[2], actor->mode[3], actor->counters[0],
                    actor->counters[1], actor->counters[2], actor->counters[3],
                    entity->flags, entity->status_flags, actor->model_number);
        }
        return 0;
    }
    recvx_system_frame_log("Monitor bhControlEnemy host control committed: enemies=%u last_loop=%s loop=%u/%u\n",
            room_runtime.enemy_pool_count, last_loop ? "true" : "false",
            sys->loop_now, sys->loop_ct);
    return 1;
}

static uint8_t monitor_shoulder_gameplay(void)
{
    return (uint8_t)(shoulder_enabled && (unsigned)sys->gm_mode < 3u &&
        !(sys->ss_flg & 0xc00000u) && !room_runtime.event_camera_active && !recvx_monitor_cinematic_input());
}

#include "mercenaries_scenario.inc"

static int monitor_init_event_scenario(RecvxEventRuntime *r)
{
    if (recvx_event_begin_scenario(r, 0) != RECVX_EVENT_DONE) return 0;
    r->shoulder_gameplay = monitor_shoulder_gameplay();
    /* Initial enemy control runs before scd0 applies death and visibility
     * flags. A dog may already have requested its frame-zero step. */
    RecvxRoomActorSourceIdentity dogs[RECVX_ROOM_RUNTIME_MAX_ENEMIES];
    unsigned dog_count=0;
    for(unsigned record=0;record<room_runtime.enemy_count;++record) {
        const unsigned slot=room_runtime.enemy_pool_slot[record];
        if(slot<room_runtime.enemy_pool_count && room_runtime.actor_source_valid[record] &&
           room_runtime.actor_state[slot].id==4u &&
           !(room_runtime.enemy_state[slot].status_flags&0x01000000u) &&
           recvx_room_actor_graph_link_parent_valid(&room_runtime,room_runtime.actor_source_identity[record],slot))
            dogs[dog_count++]=room_runtime.actor_source_identity[record];
    }
    /* Scenario Sleep ends this pass using current_work_task; it does not turn
     * scd0 into a scheduled continuation. Event_init creates the real tasks. */
    if(recvx_event_resume(r, 2048)!=RECVX_EVENT_DONE)return 0;
    for(unsigned i=0;i<dog_count;++i) {
        const unsigned slot=dogs[i].slot;
        if(recvx_room_actor_graph_link_parent_valid(&room_runtime,dogs[i],slot) &&
           room_runtime.actor_state[slot].id==4u &&
           (room_runtime.enemy_state[slot].status_flags&0x01000000u))
            recvx_game_sound_retire_dog_step(&game_sound_context,slot,room_resource_generation);
    }
    return 1;
}

#include "event_init.inc"

/* A script can reopen a fixed examination with bhMessageSet and bhSet
 * alone. Unlike bhCheckExmAtari this does not save Pad or consume a press.
 * The SYS backup words start at zero on attach and survive a restore.
 * valid tracks only the active borrow for Game, camera and bhControlMessage.
 * bhMessageSet advances serial on a successful room message selection,
 * independent of voice or display. A previous selection cannot start a borrow. */
static void monitor_event_examine_pad(uint32_t state_before, uint64_t serial_before)
{
    const uint32_t examine = 0x2000u | 0x80u;
    if ((state_before & examine) == examine ||
        (sys->state_flags & (examine | 0x200u)) != (examine | 0x200u) ||
        event_runtime.message_cue.serial == serial_before ||
        !message_runtime.valid || !message_runtime.index || message_runtime.system_table ||
        message_pad.valid)
        return;

    message_pad.valid = 1;
    fprintf(stderr, "Monitor Event examine Pad resumed: room=%d/%d/%d generation=%llu "
        "message=%u state=0x%08x->0x%08x callback=0x%08x backup=retained\n",
        sys->stg_no, sys->rom_no, sys->rcase, (unsigned long long)room_resource_generation,
        message_runtime.index - 1u, state_before, sys->state_flags, sys->cb_flg);
}

int recvx_monitor_init_event(void)
{
    RecvxRoomEventView event;
    /* bhControlEnemy iterates the prepared pool; zero authored enemies is
     * valid (RM_0100). Admission requires its real owner, not a live count. */
    if (!sys || !room_runtime.resource || !room_runtime.event_pointer_valid ||
        !room_runtime.actor_graph_owner || !event_runtime.data || event_initialized ||
        event_init_attempted || (unsigned char)sys->ply_id >= 4u ||
        event_runtime.flags[1].words == NULL)
        return 0;
    /* Validate the borrowed offset representation before the destructive source
     * prefix; no storage or host ABI overlay is introduced here. */
    if (recvx_room_event_view(room_runtime.resource, &event, event_runtime.error,
                             sizeof(event_runtime.error)) != RECVX_ROOM_OK)
        return 0;
    event_init_attempted = 1;
    if (merc_title_session && !merc_scenario_install(&event_runtime, &event)) {
        fprintf(stderr,"boundary=merc.scenario.bind caller=bhInitEvent room=%u generation=%llu entry=%u\n",
            merc_route.destination, (unsigned long long)room_resource_generation, event_runtime.text_archive_entry);
        monitor_failure = "merc.scenario.bind";
        return 0;
    }
    /* Source case10 seed belongs to the admitted initializer, not each
     * fallible room binding attempt. All consumers borrow this SYS stream. */
    fv_MonitorRoomEventSeed();
    recvx_game_sound_init_context(&game_sound_context,room_resource_generation);
    const uint32_t init_state_before = sys->state_flags;
    const uint64_t init_message_serial = event_runtime.message_cue.serial;
    if (!source_bhInitEvent(&event_runtime, &event)) {
        const uint32_t failed_pc = event_runtime.pc;
        fprintf(stderr, "Monitor boundary=room.event-init caller=bhInitEvent stage=%s "
                "room=%u/%u/%u phase=%u generation=%llu effects=%llu task=%d "
                "pc=0x%x opcode=0x%02x timer=%u sp=0x%08x sound_command=%u "
                "sound_count=%u accepted_prefix=retained replay=refused error=%s\n",
                event_init_stage, (unsigned)(uint8_t)sys->stg_no,
                (unsigned)(uint8_t)sys->rom_no, (unsigned)(uint8_t)sys->rcase,
                monitor_phase, (unsigned long long)room_resource_generation,
                (unsigned long long)effect_instances.actor_slot_generation,
                event_runtime.task, failed_pc, (unsigned)event_runtime.opcode, event_runtime.timer,
                sys->sp_flg, RecvxLastSoundCommand, RecvxSoundCommandCount,
                event_runtime.error[0] ? event_runtime.error : "service required");
        if (failed_pc != monitor_event_failure_dump_pc && failed_pc < event_runtime.size) {
            monitor_event_failure_dump_pc = failed_pc;
            fprintf(stderr, "Monitor event failure bytes: pc=0x%x bytes=", failed_pc);
            for (size_t byte = 0; byte < 16u && byte < event_runtime.size-failed_pc; ++byte)
                fprintf(stderr, "%02x ", (unsigned)event_runtime.data[failed_pc+byte]);
            fputc('\n', stderr);
        }
        recvx_game_sound_init_task_result(&game_sound_context,0);
        return monitor_source_sound_task_result(0);
    }
    monitor_event_examine_pad(init_state_before, init_message_serial);
    /* Only task8 may transfer ownership to task13. InitEvent still owns
     * scene attachment; never retire its partially published world. */
    if ((unsigned)sys->gm_mode <= 3u) event_runtime.begin_ranking = monitor_begin_ranking;
    event_initialized = 1;
    if ((sys->cb_flg & 0x80u) &&
        (player_change_generation != room_resource_generation ||
         (unsigned char)sys->ply_id != (unsigned)sys->cng_pid ||
         !player_read_owner.installed || !player_weapons.initialized)) {
        monitor_failure = "Monitor player-change request cannot retire without installed consumer";
        return 0;
    }
    if (sys->cb_flg & 0x80u) {
        sys->cb_flg &= ~0x80u;
        if (sys->gm_mode < 3 && !monitor_room_checkpoint()) return 0;
    }
    retry_loading = 0;
    if (!title_return_owner.active && !merc_title_session && sys->gm_mode != 3) monitor_checkpoint_prepare();
    fprintf(stderr, "Monitor bhInitEvent scenario completed: instructions=%u timer=%u\n",
            event_runtime.instructions, event_runtime.timer);
    /* Only the complete initializer may release its accepted sound prefix. */
    recvx_game_sound_init_task_result(&game_sound_context,1);
    if (!monitor_source_sound_task_result(1)) return 0;
    return 1;
}

/* Snapshot only the reached transition. The Event cursor in Game is
 * the last observed cursor, not necessarily the cause of a failure. */
static void monitor_interaction_trace(const char *boundary, const char *caller,
    const char *reason, unsigned message, int result)
{
    fprintf(stderr, "Native boundary %s: boundary=%s caller=%s reason=%s "
        "room=%d/%d/%d generation=%llu frame=%d tick=%u task=%d script_pc=0x%x opcode=0x%02x "
        "index=%u id=%u cut=%u mode=%u/%u/%u/%u flag=0x%08x flags=0x%08x status=0x%08x result=%d\n",
        result ? "failure" : "context", boundary, caller, reason,
        sys->stg_no, sys->rom_no, sys->rcase, (unsigned long long)room_resource_generation,
        sys->eor_ct, event_runtime.timer, event_runtime.task, event_runtime.pc, (unsigned)event_runtime.opcode,
        message ? message - 1u : UINT32_MAX, (unsigned)event_runtime.etc_index,
        (unsigned)room_runtime.camera.cut_index, (unsigned)message_pad.valid,
        (unsigned)message_runtime.valid, (unsigned)room_runtime.event_camera_active,
        (unsigned)player_action_work.examine_pending, sys->sp_flg, sys->state_flags, sys->cb_flg, result);
}

/* bhCamSet immediately publishes setup in Event. bhCheckCut then runs the
 * per-frame controller in Game, after enemy/player/effect work. */
static int recvx_monitor_step_event_camera(void)
{
    static char camera_error[192];
    static uint64_t subtitle_cinematic_generation;
    static unsigned subtitle_cinematic_camera = ~0u;
    static unsigned subtitle_cinematic_key = ~0u;
    camera_error[0] = 0;
    if (room_runtime.event_camera.mode == 0 && room_runtime.event_camera.valid) {
        /* Source mode3 has no controller case. In particular, a pause before
         * the first Game tick must not publish the uninitialized host cursor. */
        if (room_runtime.event_camera_controller.mode == 3u) {
            fprintf(stderr,"Monitor event camera paused: camera=%d key=%d ct0=%d "
                    "fraction=%.9g mode=3 pose=retained source_owner=retained\n",
                    cam.evc_no,cam.keyf_no,cam.ct0,cam.frm);
            return 1;
        }
        RecvxRoomCameraView base=room_runtime.static_camera;
        base.clip_near=room_runtime.camera.clip_near;
        base.clip_far=room_runtime.camera.clip_far;
        base.clip_volume_x=room_runtime.camera.clip_volume_x;
        base.clip_volume_y=room_runtime.camera.clip_volume_y;
        base.clip_display_width=room_runtime.camera.clip_display_width;
        base.clip_display_height=room_runtime.camera.clip_display_height;
        base.clip_volume_valid=room_runtime.camera.clip_volume_valid;
        base.clip_ice=room_runtime.camera.clip_ice;
        const RecvxRoomResourceView camera_resource = recvx_room_camera_resource(&room_runtime);
        const int camera_result = recvx_room_event_camera_step_runtime(&camera_resource,
                                         &room_runtime.event_camera,
                                         &base,
                                         &room_runtime,
                                         &room_runtime.event_camera_controller,
                                         &room_runtime.camera,
                                         (sys->state_flags & 0x80u) != 0,
                                         camera_error, sizeof(camera_error));
        if (camera_result != RECVX_ROOM_OK) {
            monitor_failure = camera_error[0] ? camera_error : "event camera apply";
            monitor_interaction_trace("camera.event.step", "bhCheckCut", "controller", message_runtime.index, camera_result);
            fprintf(stderr, "Monitor Game task event camera required: %s\n",
                    monitor_failure);
            return 0;
        }
        if (room_runtime.event_camera_controller.light_visibility_changed) {
            RecvxRoomEventCameraSelection light_selection = room_runtime.event_camera;
            uint32_t current_flags[RECVX_ROOM_RUNTIME_MAX_LIGHTS];
            for (unsigned i=0;i<room_runtime.event_light_count;++i)
                current_flags[i]=room_runtime.event_lights[i].flags;
            memcpy(light_selection.keyframe.hidden_lights,
                   room_runtime.event_camera_controller.hidden_lights,
                   sizeof(light_selection.keyframe.hidden_lights));
            const int light_result = recvx_room_apply_event_light_visibility(&light_selection,
                    current_flags, room_runtime.event_lights,
                    room_runtime.event_light_count, camera_error, sizeof(camera_error));
            if (light_result != RECVX_ROOM_OK) {
                monitor_failure = camera_error[0] ? camera_error : "event camera light visibility";
                monitor_interaction_trace("camera.event.light", "bhCheckCut", "visibility", message_runtime.index, light_result);
                fprintf(stderr, "Monitor Game task event light required: %s\n", monitor_failure);
                return 0;
            }
        }
        room_runtime.event_camera_active = 1;
        /* EOR consumes the current CAM_WORK pose/key, not the last setup key.
         * Keep its scalar view aligned with the committed host controller. */
        cam.evc_no=room_runtime.event_camera_controller.camera_number;
        cam.keyf_no=room_runtime.event_camera_controller.keyframe_number;
        cam.mode0=room_runtime.event_camera_controller.mode;
        cam.ct0=(int)room_runtime.event_camera_controller.ct0;
        cam.frm=room_runtime.event_camera_controller.frame_fraction;
        cam.px=room_runtime.camera.px; cam.py=room_runtime.camera.py; cam.pz=room_runtime.camera.pz;
        cam.ax=room_runtime.camera.ax; cam.ay=room_runtime.camera.ay; cam.az=room_runtime.camera.az;
        cam.pers=room_runtime.camera.perspective;
        cam.fog_col=room_runtime.camera.fog_color;
        cam.fog_nr=room_runtime.camera.fog_near; cam.fog_fr=room_runtime.camera.fog_far;
        recvx_system_frame_log(
                "Monitor Game task event camera applied: camera=%u key=%u position=%.5f,%.5f,%.5f "
                "angles=%d/%d/%d perspective=%d hidden0=0x%08x hidden1=0x%08x\n",
                room_runtime.event_camera.camera_number,
                room_runtime.event_camera.keyframe_number,
                room_runtime.camera.px, room_runtime.camera.py, room_runtime.camera.pz,
                room_runtime.camera.ax, room_runtime.camera.ay, room_runtime.camera.az,
                room_runtime.camera.perspective,
                room_runtime.camera.hidden_objects[0],
                room_runtime.camera.hidden_objects[1]);
        recvx_system_frame_log(
                "Monitor Game task event camera controller: camera=%u key=%u ct0=%u/%d fraction=%.3f mode=%u\n",
                room_runtime.event_camera_controller.camera_number,
                room_runtime.event_camera_controller.keyframe_number,
                room_runtime.event_camera_controller.ct0,
                room_runtime.event_camera.keyframe.frame,
                room_runtime.event_camera_controller.frame_fraction,
                (unsigned)room_runtime.event_camera_controller.mode);
        recvx_system_frame_log(
                "Monitor Game task event light visibility: count=%u hidden0=0x%08x flags0=0x%08x flags1=0x%08x\n",
                room_runtime.event_light_count,
                room_runtime.event_camera_controller.hidden_lights[0],
                room_runtime.event_light_count ? room_runtime.event_lights[0].flags : 0u,
                room_runtime.event_light_count > 1 ? room_runtime.event_lights[1].flags : 0u);
        {
            RecvxVoiceRuntimeSnapshot voice = {0};
            const int voice_result = recvx_voice_runtime_snapshot(&voice);
            if (voice_result == 0 && voice.active && event_runtime.voice_active &&
                (subtitle_cinematic_generation != voice.generation ||
                 subtitle_cinematic_camera != room_runtime.event_camera_controller.camera_number ||
                 subtitle_cinematic_key != room_runtime.event_camera_controller.keyframe_number)) {
                subtitle_cinematic_generation = voice.generation;
                subtitle_cinematic_camera = room_runtime.event_camera_controller.camera_number;
                subtitle_cinematic_key = room_runtime.event_camera_controller.keyframe_number;
                fprintf(stderr,
                    "Subtitle cinematic context: stage=%d room=%d event_id=0x%x task=%d "
                    "script_pc=0x%x camera=%u key=%u voice_number=%u voice_generation=%llu "
                    "played_samples=%llu presentation=separate-native-overlay reason=event-camera-path\n",
                    sys->stg_no, sys->rom_no,
                    event_runtime.task >= 0 && event_runtime.task < 16 ?
                        event_runtime.tasks[event_runtime.task].event_id : 0u,
                    event_runtime.task, event_runtime.pc,
                    room_runtime.event_camera_controller.camera_number,
                    room_runtime.event_camera_controller.keyframe_number,
                    (unsigned)voice.voice_number,
                    (unsigned long long)voice.generation,
                    (unsigned long long)voice.played_samples);
            }
        }
    } else if (room_runtime.event_camera.mode == 1 && room_runtime.event_camera_active) {
        room_runtime.camera = room_runtime.static_camera;
        for (unsigned i = 4; i < room_runtime.light_count; ++i)
            room_runtime.lights[i].flags = (room_runtime.lights[i].flags & ~2u) |
                ((room_runtime.static_camera.hidden_lights[i / 32u] &
                  (0x80000000u >> (i & 31u))) ? 0u : 2u);
        room_runtime.event_camera_active = 0;
        memset(&room_runtime.event_camera_controller, 0,
               sizeof(room_runtime.event_camera_controller));
        fprintf(stderr, "Monitor Game task event camera released: restored static camera cut=%u\n",
                room_runtime.camera.cut_index);
        fprintf(stderr,
                "Monitor Game task event light visibility released: count=%u flags0=0x%08x flags1=0x%08x\n",
                room_runtime.light_count,
                room_runtime.light_count ? room_runtime.lights[0].flags : 0u,
                room_runtime.light_count > 1 ? room_runtime.lights[1].flags : 0u);
    }
    return 1;
}

static int monitor_message_navigation_sound(void *context)
{
    (void)context;
    return recvx_system_sound_play_menu(2);
}

int recvx_monitor_control_event(void)
{
    if(game_sound_context.source_sound_failed) {
        monitor_failure="player.sound retained task prefix; room/session retirement required";
        return 0;
    }

    static uint64_t subtitle_missing_generation;
    static unsigned subtitle_missing_message;
    static unsigned subtitle_missing_frames;
    static int subtitle_missing_reported;
    static uint64_t subtitle_candidate_generation;
    static unsigned subtitle_candidate_message;
    static unsigned subtitle_candidate_frames;
    if (!recvx_monitor_room_ready() || !event_initialized || !event_runtime.data ||
        event_runtime.room != &room_runtime) {
        monitor_failure = "Event requires a published room/event owner";
        return monitor_source_sound_task_result(0);
    }
    const float event_position_before[3] = {
        room_runtime.player_state.position[0],
        room_runtime.player_state.position[1],
        room_runtime.player_state.position[2]};
    const int before_choice=message_runtime.selection;
    const unsigned pickup_edge=inventory_pointer_choice(&inventory_work);
    const unsigned dialog_edge=dialog_pointer_edge();
    /* FF02 pages advance in Event before ItemCommand. Reserve the left click
     * for this page only. Final dismissal still belongs to SpriteOnOff. */
    const unsigned item_page_edge=inventory_work.pointer_moved && inventory_work.pointer_click==1 &&
        recvx_monitor_inventory_ui_active() && !(inventory_work.statusflg&0x40u) &&
        !(sys->ts_flg&0x200u) && !((sys->pad_on|sys->pad_ps)&0x589fu) &&
        monitor_item_prompt_active() && !message_runtime.timer &&
        (sys->state_flags&0xd200u)==0x1200u ? 0x800u : 0u;
    if(item_page_edge)inventory_work.pointer_click=0;
    if(!pickup_edge && !dialog_edge && before_choice!=message_runtime.selection &&
       monitor_message_navigation_sound(NULL)) {
        monitor_failure="message pointer navigation sound rejected";
        return monitor_source_sound_task_result(0);
    }
    message_draws.count=0;
    message_draws.choice_count=0;
    /* Source bhSysCallEvent controls messages before scheduling scripts. */
    if (sys->state_flags & 0x200u) {
        char error[160];
        const unsigned mode=!(sys->ts_flg&0x200u) ? 1u : 0u;
        RecvxRoomResourceView message_view = room_view;
        RecvxSystemMessageTables item_tables;
        if (recvx_message_system_tables(message_data, message_size, &item_tables)) {
            monitor_failure = "bhControlMessage item-name resource malformed";
            return monitor_source_sound_task_result(0);
        }
        if (message_runtime.system_table) {
            message_view.data = item_tables.messages;
            message_view.size = item_tables.messages_size;
        }
        message_pad.on=sys->pad_on;message_pad.press=sys->pad_ps;message_pad.old=sys->pad_old;
        message_pad.press|=pickup_edge|dialog_edge|item_page_edge;
        const int modal_before=message_pad.valid;
        const unsigned modal_index = message_runtime.index;
        /* ItemModelCheck requests system message 8 for both blade variants.
         * Capture the selected slot before control can retire the page. */
        const int axe_description=message_runtime.system_table && message_runtime.index==8u+1u &&
            recvx_monitor_inventory_controls()==RECVX_INVENTORY_INSPECT && recvx_monitor_axe(0);
        const int result=recvx_message_control_source(&message_view,&message_runtime,&sys->state_flags,
            &sys->cb_flg,sys->gm_flg,sys->tk_flg,sys->ts_flg,mode,1024,&message_draws,
            &item_tables,player_interaction_item_id,monitor_message_navigation_sound,NULL,
            &sys->sp_flg,&message_pad,error,sizeof(error));
        message_pad.press&=~(pickup_edge|dialog_edge|item_page_edge);
        inventory_work.pointer_pickup=pickup_edge;
        if(axe_description || (message_draws.resolved_item_valid && message_draws.resolved_item_id==8u &&
           axe_pickup && (sys->cb_flg&0x10u)))message_draws.axe_variant=1;
        sys->pad_on=message_pad.on;sys->pad_ps=message_pad.press;sys->pad_old=message_pad.old;
        if (result!=RECVX_MESSAGE_OK) {
            fprintf(stderr,"Native boundary failure: boundary=message.control.source caller=bhControlMessage "
                "room=%d/%d frame=%d tick=%u task=%d script_pc=0x%x generation=%llu serial=%llu "
                "index=%u offset=0x%x count=%d timer=%d selection=%d/%d state=0x%08x callback=0x%08x "
                "special=0x%08x gm=0x%08x result=%d partial_writes=retained reason=%s\n",
                sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
                (unsigned long long)room_resource_generation,(unsigned long long)item_display_load_serial,
                message_runtime.index,message_runtime.offset,message_runtime.count,message_runtime.timer,
                message_runtime.selection,message_runtime.selection_count,sys->state_flags,sys->cb_flg,
                sys->sp_flg,sys->gm_flg,result,error);
            monitor_failure = result==RECVX_MESSAGE_MALFORMED ? "bhControlMessage malformed stream" :
                result==RECVX_MESSAGE_BUDGET ? "bhControlMessage word budget exhausted" :
                "bhControlMessage control/draw service required";
            return monitor_source_sound_task_result(0);
        }
        if(modal_before && !message_pad.valid) {
            monitor_interaction_trace("message.examine", "bhControlMessage", "retired", modal_index, 0);
            fprintf(stderr,"Monitor examine message retired: index=%u special=0x%08x pad=restored scope=production\n",
                message_runtime.index-1u,sys->sp_flg);
        }
        if(message_draws.count)
            recvx_system_frame_log("Monitor message glyphs queued: index=%u glyphs=%u first=0x%04x count=%d mode=%u\n",
                message_runtime.index-1,message_draws.count,message_draws.glyphs[0].code,message_runtime.count,mode);
        {
            RecvxVoiceRuntimeSnapshot voice = {0};
            const int voice_result = recvx_voice_runtime_snapshot(&voice);
            const unsigned message_index = message_runtime.index ? message_runtime.index - 1u : 0u;
            const uint64_t generation = voice.generation;
            if (voice_result == 0 && voice.active && event_runtime.voice_active &&
                !message_draws.count) {
                if (subtitle_missing_generation != generation ||
                    subtitle_missing_message != message_index) {
                    subtitle_missing_generation = generation;
                    subtitle_missing_message = message_index;
                    subtitle_missing_frames = 0;
                    subtitle_missing_reported = 0;
                }
                if (!subtitle_missing_reported || (++subtitle_missing_frames % 30u) == 0u) {
                    fprintf(stderr,
                        "Subtitle source glyphs absent: stage=%d room=%d case=%d event_id=0x%x "
                        "task=%d script_pc=0x%x message_index=%u voice_number=%u "
                        "voice_generation=%llu message_draws=0 played_samples=%llu "
                        "total_samples=%llu reason=message-runtime-no-glyphs overlay_status=see-native-subtitle-draw\n",
                        sys->stg_no, sys->rom_no, sys->rcase,
                        event_runtime.task >= 0 && event_runtime.task < 16 ?
                            event_runtime.tasks[event_runtime.task].event_id : 0u,
                        event_runtime.task, event_runtime.pc, message_index,
                        (unsigned)voice.voice_number,
                        (unsigned long long)voice.generation,
                        (unsigned long long)voice.played_samples,
                        (unsigned long long)voice.total_samples);
                    subtitle_missing_reported = 1;
                }
            } else if (voice_result == 0 && voice.active && event_runtime.voice_active &&
                       message_draws.count) {
                if (subtitle_candidate_generation != generation ||
                    subtitle_candidate_message != message_index) {
                    subtitle_candidate_generation = generation;
                    subtitle_candidate_message = message_index;
                    subtitle_candidate_frames = 0;
                }
                if ((subtitle_candidate_frames++ % 30u) == 0u)
                    fprintf(stderr,
                        "Subtitle draw candidate: stage=%d room=%d event_id=0x%x task=%d "
                        "script_pc=0x%x message_index=%u voice_number=%u voice_generation=%llu "
                        "glyphs=%u played_samples=%llu\n",
                        sys->stg_no, sys->rom_no,
                        event_runtime.task >= 0 && event_runtime.task < 16 ?
                            event_runtime.tasks[event_runtime.task].event_id : 0u,
                        event_runtime.task, event_runtime.pc, message_index,
                        (unsigned)voice.voice_number,
                        (unsigned long long)voice.generation, message_draws.count,
                        (unsigned long long)voice.played_samples);
            }
        }
        event_runtime.message_selection=message_runtime.selection;
        recvx_system_frame_log("Monitor message control: index=%u timer=%d count=%d state=0x%08x callback=0x%08x draw=%s\n",
            message_runtime.index-1,message_runtime.timer,message_runtime.count,sys->state_flags,sys->cb_flg,
            message_draws.count ? "queued" : "none");
    }
    event_runtime.trace_arms_check = recvx_system_frame_diagnostics() != 0;
    const uint32_t event_state_before = sys->state_flags;
    const uint64_t event_message_serial = event_runtime.message_cue.serial;
    const uint32_t event_callback_before = sys->cb_flg;
    const uint8_t weapon_before = (uint8_t)player_weapon;
    const uint8_t menu_mode_before = sys->mn_mode0;
    event_runtime.scene_pad_check=0;
    event_runtime.pad_on = sys->pad_on;
    event_runtime.pad_press = sys->pad_ps;
    /* RM_5500 PadCheck +4b74/+4c0c, +4ca4/+4cf6. Event owns all
     * selection gates, character changes, confirmation and cancellation. */
    if(recvx_monitor_battle_card()>=0)battle_card_input();
    else if(menu_mouse.owner==MouseBattle && monitor_mouse_owner()==MouseBattle &&
       !(sys->pad_ps || (sys->pad_on&0x180fu))) {
        event_runtime.pad_press=battle_portrait_pointer_edge();
        menu_mouse.owner=MouseNone;
    }
    event_runtime.ts_flags = sys->ts_flg;
    event_runtime.camera_flags = cam.flg;
    event_runtime.camera_number = (uint16_t)cam.evc_no;
    event_runtime.camera_keyframe = (uint16_t)cam.keyf_no;
    event_runtime.shoulder_gameplay = monitor_shoulder_gameplay();
    /* bhControlEvent first runs bhScenarioCheck on scd1 on every frame, then
     * schedules the event tasks that scenario check or earlier work created. */
    const int binding = recvx_event_begin_scenario(&event_runtime, 1);
    if (binding != RECVX_EVENT_DONE) {
        monitor_failure = event_runtime.error[0] ? event_runtime.error : "bhControlEvent scenario binding";
        monitor_interaction_trace("event.control", "bhControlEvent", "scenario-bind", message_runtime.index, binding);
        fprintf(stderr, "Monitor bhControlEvent scenario binding required: %s\n",
                event_runtime.error);
        return monitor_source_sound_task_result(0);
    }
    const int reinforcement = merc_wave_begin(&event_runtime);
    if (reinforcement < 0) {
        monitor_failure = "merc.wave.owner";
        return monitor_source_sound_task_result(0);
    }
    const int pickup_pending = inventory_work.subscreenmode == 8u && (sys->cb_flg & 0x800u);
    const int scenario = recvx_event_resume(&event_runtime, 2048);
    if (scenario != RECVX_EVENT_DONE) {
        monitor_failure = event_runtime.error[0] ? event_runtime.error : "bhControlEvent scenario";
        monitor_interaction_trace("event.control", "bhControlEvent", "scenario", message_runtime.index, scenario);
        fprintf(stderr, "Monitor bhControlEvent scenario required: %s pc=0x%x opcode=0x%02x\n",
                event_runtime.error, event_runtime.pc, event_runtime.opcode);
        return monitor_source_sound_task_result(0);
    }
    if (pickup_pending && !(sys->cb_flg & 0x800u))
        monitor_pickup_context("bhScenarioCheck", "confirmation-consumed");
    if (reinforcement) merc_wave_published();
    const unsigned scenario_instructions = event_runtime.instructions;
    const int scheduled = recvx_event_schedule(&event_runtime, (sys->sp_flg & 0x10u) != 0, 2048);
    if (scheduled != RECVX_EVENT_DONE) {
        monitor_failure = event_runtime.error[0] ? event_runtime.error : "bhControlEvent event runtime";
        monitor_interaction_trace("event.control", "bhControlEvent", "schedule", message_runtime.index, scheduled);
        fprintf(stderr, "Monitor bhControlEvent %s: %s pc=0x%x opcode=0x%02x\n",
                scheduled == RECVX_EVENT_REQUIRED ? "required" :
                scheduled == RECVX_EVENT_BUDGET ? "budget" : "malformed",
                event_runtime.error, event_runtime.pc, event_runtime.opcode);
        return monitor_source_sound_task_result(0);
    }
    monitor_event_examine_pad(event_state_before, event_message_serial);
    if (event_runtime.ranking_pending) return event_runtime.begin_ranking();
    if (event_runtime.battle_exit) return monitor_battle_return_title();
    /* bhPlCtr selector 7 publishes the authored player position and its
     * EXP_WORK camera target. Keep that host owner synchronized before the
     * first post-movie Game tick. */
    if (room_runtime.player_state.position[0] != event_position_before[0] ||
        room_runtime.player_state.position[1] != event_position_before[1] ||
        room_runtime.player_state.position[2] != event_position_before[2]) {
        const float x = room_runtime.player_state.position[0];
        const float z = room_runtime.player_state.position[2];
        if (!isfinite(x) || !isfinite(z)) {
            monitor_failure = "bhPlCtr event position nonfinite";
            return monitor_source_sound_task_result(0);
        }
        player_action_work.camera_target_x = x;
        player_action_work.camera_target_z = z;
        player_action_work.camera_target_valid = 1;
        player_action_work.stop_position[0] = x;
        player_action_work.stop_position[2] = z;
        fprintf(stderr, "Monitor event player target published: position=%.4f,%.4f,%.4f camera_target=%.4f,%.4f source=bhPlCtr\n",
            x, room_runtime.player_state.position[1], z, x, z);
    }
    /* system.c::bhSysCallEvent releases source player locks only on the
     * cinematic/interaction callback falling edge after bhControlEvent. */
    recvx_event_player_release(event_callback_before,&sys->cb_flg,
        &sys->player_flags,&player_stflg,&player_actor.mode[3]);
    if (!(sys->cb_flg & 4u) && (event_callback_before & 4u)) {
        player_action_work.flags &= ~0x10000u;
        player_action_work.status &= ~0x18000u;
        player_action_work.camera_target_x = room_runtime.player_state.position[0];
        player_action_work.camera_target_z = room_runtime.player_state.position[2];
        player_action_work.camera_target_valid = 1;
        player_action_work.stop_position[0] = room_runtime.player_state.position[0];
        player_action_work.stop_position[2] = room_runtime.player_state.position[2];
        cam.plx = room_runtime.player_state.position[0];
        cam.plz = room_runtime.player_state.position[2];
        fprintf(stderr,"Monitor cinematic release: callback=0x%08x->0x%08x player_flags=0x%08x status=0x%08x mode3=0\n",
                event_callback_before,sys->cb_flg,player_action_work.flags,player_stflg);
        fprintf(stderr,"Monitor cinematic camera target reseeded: position=%.4f,%.4f,%.4f source=player-state handoff\n",
                room_runtime.player_state.position[0], room_runtime.player_state.position[1],
                room_runtime.player_state.position[2]);
    }
    if (!(sys->cb_flg & 1u) && (event_callback_before & 1u)) {
        player_action_work.status &= ~0x80000000u;
    }
    if (sys->cb_flg & 0x04000000u) {
        recvx_movie_task_request(&movie_task, event_runtime.movie_number,
                                &sys->ts_flg, &sys->sp_flg, &sys->cb_flg);
        fprintf(stderr, "Monitor movie task scheduled: number=%u mode=%u saved_tasks=0x%08x saved_special=0x%08x tasks=0x%08x special=0x%08x callback=0x%08x decoder=required\n",
                movie_task.number, movie_task.mode, movie_task.saved_tasks,
                movie_task.saved_special, sys->ts_flg, sys->sp_flg, sys->cb_flg);
    }
    if (event_runtime.special_event_pending || (sys->cb_flg & 0x00400000u)) {
        if (event_runtime.special_event_pending)
            sys->com_num = event_runtime.special_event_number;
        /* bhCheckSubTask on the next Game pass owns admission and mode7.
         * Do not execute the computer twice from Event and task17. */
    }
    if (weapon_before != (uint8_t)player_weapon || menu_mode_before != sys->mn_mode0) {
        fprintf(stderr,
                "Monitor bhArmsItemChange production state: weapon=%u menu_mode0=%u\n",
                (unsigned)(uint8_t)player_weapon, (unsigned)sys->mn_mode0);
    }
    recvx_system_frame_log("Monitor bhControlEvent frame complete: scenario_instructions=%u instructions=%u timer=%u tasks=%u\n",
            scenario_instructions, event_runtime.instructions, event_runtime.timer,
            (unsigned)(event_runtime.tasks[0].active + event_runtime.tasks[1].active +
                       event_runtime.tasks[2].active + event_runtime.tasks[3].active +
                       event_runtime.tasks[4].active + event_runtime.tasks[5].active +
                       event_runtime.tasks[6].active + event_runtime.tasks[7].active +
                       event_runtime.tasks[8].active + event_runtime.tasks[9].active +
                       event_runtime.tasks[10].active + event_runtime.tasks[11].active +
                       event_runtime.tasks[12].active + event_runtime.tasks[13].active +
                       event_runtime.tasks[14].active + event_runtime.tasks[15].active));
    return monitor_source_sound_task_result(1);
}

/* Enabled by the interactive host only for the duration of a task scan.
 * The cinematic callback alone can also cover a puzzle or a choice. */
static int auto_skip_scene;
void recvx_monitor_auto_skip(int enabled) {auto_skip_scene=enabled!=0;}
int recvx_monitor_skipping_scene(void)
{
    return auto_skip_scene && sys && !(sys->ss_flg&0x80400000u) &&
        (sys->cb_flg&4u) && (sys->state_flags&4u) &&
        !(sys->state_flags&0x1c040008u) && !(sys->cb_flg&0x600001u) &&
        !movie_task.requested && !sp_active && !event_runtime.special_event_pending &&
        !event_runtime.scene_pad_check && !recvx_monitor_message_input() &&
        !recvx_monitor_pointer_modal() && !recvx_monitor_inventory_ui_active() &&
        !recvx_monitor_map_frame() && !recvx_monitor_options_active() &&
        !recvx_monitor_gameover_draw() && !recvx_monitor_door_active() &&
        !recvx_monitor_typewriter_menu() && !recvx_monitor_ranking_frame(NULL);
}

int recvx_monitor_movie_tick(void)
{
    if (!sys || !movie_task.requested) {
        monitor_failure = "bhSysCallMovie missing host request";
        return 0;
    }
    switch (movie_task.mode) {
    case 0: {
        const size_t available = recvx_arena_available(sys->memp);
        if (recvx_movie_task_prepare(&movie_task, &sys->memp, available) != 0) {
            monitor_failure = "bhSysCallMovie allocator cursor invalid/exhausted";
            return 0;
        }
        fprintf(stderr, "Monitor Movie mode 0 complete: number=%u texture_bytes=1048576 backup=0 memory_aligned=64 heap_used=%zu next=1\n",
                movie_task.number, recvx_title_state_heap_used());
        return 1;
    }
    case 1:
        /* US njCalcTexture selected no texture backup. Source performs no
         * texture copy/release or renderer calls on this branch. */
        if (movie_task.texture_backup || !movie_task.saved_memory) {
            monitor_failure = "bhSysCallMovie texture backup state unsupported";
            return 0;
        }
        movie_task.mode = 2;
        fprintf(stderr, "Monitor Movie mode 1 complete: backup=0 next=2\n");
        return 1;
    case 2:
#ifdef RECVX_MOVIE_DECODER
        if (recvx_movie_runtime_prepare(source, movie_task.number, sys->mvi_tp,
                                       recvx_game_sound_movie_handoff)!=0) {
            fprintf(stderr,"Monitor Movie mode 2 required: %s\n",recvx_movie_runtime_error());
            monitor_failure = "PlayStartMovieEx decoder/audio preparation failed";
            return 0;
        }
        movie_task.mode = 3;
        fprintf(stderr,"Monitor Movie mode 2 complete: number=%u pause=1 decoder=prepared audio_handoff=accepted next=3\n",
                movie_task.number);
        return 1;
    case 3:
        if (!recvx_movie_runtime_paused()) {
            monitor_failure = "WaitPrePlayMovie lost paused decoder/device";
            return 0;
        }
        if (OpenDriveTrayFlag || CheckSoftResetKeyFlag(-1)) {
            monitor_failure = "WaitPrePlayMovie cancel/reset restoration required";
            return 0;
        }
        if (CurrentPortId<0 || CurrentPortId>=4) {
            monitor_failure = "WaitPrePlayMovie controller ownership required";
            return 0;
        }
        /* Automatic cancellation waits for mode 4, which also retires
         * the playback callback after the decoder has started. */
        if (Pad[CurrentPortId].press & RECVX_MOVIE_SKIP_BUTTONS) {
            if (recvx_movie_runtime_cancel()!=0) {
                fprintf(stderr,"Monitor Movie cancel required: %s\n",recvx_movie_runtime_error());
                monitor_failure = "WaitPrePlayMovie cancel restoration required";
                return 0;
            }
            sys->ts_flg &= ~0x40u;
            movie_task.mode=5;
            fprintf(stderr,"Monitor Movie mode 3 cancel complete: next=5 tasks=0x%08x special=0x%08x\n",
                    sys->ts_flg,sys->sp_flg);
            return 1;
        }
        {
            const int result = recvx_movie_runtime_start();
            if (result<0) {
                fprintf(stderr,"Monitor Movie start required: %s\n",recvx_movie_runtime_error());
                monitor_failure = "WaitPrePlayMovie presentation/restart required";
                return 0;
            }
            if (result==1) return 1;
        }
        sys->ts_flg |= 0x80u;
        sys->ts_flg &= ~0x100u;
        sys->sp_flg |= 0x30u;
        movie_background = 0; movie_background_valid = 1;
        movie_task.mode=4;
        fprintf(stderr,"Monitor Movie mode 3 complete: next=4 tasks=0x%08x special=0x%08x event=enabled\n",
                sys->ts_flg,sys->sp_flg);
        return 1;
    case 4:
        /* Source njFogDisable/njSetBackColor before PlayMovieMain. The movie
         * pass is already fog-free/black; these values also reach room draws
         * after decoder release and before EOR restoration. */
        movie_fog = 0;
        movie_background = 0; movie_background_valid = 1;
        if (OpenDriveTrayFlag || CheckSoftResetKeyFlag(-1)) {
            monitor_failure = "PlayMovieMain cancel/reset restoration required";
            return 0;
        }
        if (CurrentPortId<0 || CurrentPortId>=4) {
            monitor_failure = "PlayMovieMain controller ownership required";
            return 0;
        }
        if ((auto_skip_scene && !(sys->ss_flg&0x400000u)) ||
            (Pad[CurrentPortId].press & RECVX_MOVIE_SKIP_BUTTONS)) {
            if (recvx_movie_runtime_cancel()!=0) {
                fprintf(stderr,"Monitor Movie cancel required: %s\n",recvx_movie_runtime_error());
                monitor_failure = "PlayMovieMain cancel restoration required";
                return 0;
            }
            sys->cb_flg &= ~0x2u;
            sys->ts_flg &= ~0x40u;
            movie_task.mode=5;
            fprintf(stderr,"Monitor Movie mode 4 cancel complete: next=5 tasks=0x%08x callback=0x%08x\n",
                    sys->ts_flg,sys->cb_flg);
            return 1;
        }
        {
            const int result=recvx_movie_runtime_tick();
            if (result==0) return 1;
            fprintf(stderr,"Monitor Movie playback stopped: result=%d error=%s\n",result,recvx_movie_runtime_error());
            if (result!=1) {
                monitor_failure="PlayMovieMain decoder/device/presentation required";
                return 0;
            }
            if (recvx_movie_runtime_finish()!=0) {
                fprintf(stderr,"Monitor Movie stop required: %s\n",recvx_movie_runtime_error());
                monitor_failure="PlayStopMovieEx ADX wakeup failed";
                return 0;
            }
            sys->cb_flg &= ~0x2u;
            sys->ts_flg &= ~0x40u;
            movie_task.mode=5;
            fprintf(stderr,"Monitor Movie mode 4 complete: eof=consumed callback=0x%08x tasks=0x%08x next=5\n",
                    sys->cb_flg,sys->ts_flg);
            return 1;
        }
    case 5: {
        /* US mvi_flg is zero (njCalcTexture returns 0x100000), so the
         * texture-copy branch is absent. Source still clears the movie
         * background and restores the aligned allocator cursor. Keep these
         * as host-owned state transitions; no renderer-global call is made
         * from this task boundary. */
        if (!movie_task.saved_memory || movie_task.texture_backup) {
            monitor_failure="bhSysCallMovie mode 5 texture restoration state";
            return 0;
        }
        unsigned char *validated_memory = NULL;
        if (recvx_title_state_prepare_rewind(movie_task.saved_memory, &validated_memory) ||
            recvx_movie_runtime_active(NULL)) {
            monitor_failure="bhSysCallMovie mode 5 allocator/movie ownership";
            return 0;
        }
        RecvxMovieTaskState restored_task = movie_task;
        restored_task.saved_memory = validated_memory;
        unsigned char *restored_memory = sys->memp;
        if (recvx_movie_task_restore_memory(&restored_task, &restored_memory) != 0) {
            monitor_failure="bhSysCallMovie mode 5 allocator/task restoration";
            return 0;
        }
        movie_fog = 0;
        movie_background = 0; movie_background_valid = 1;
        sys->memp = restored_memory;
        movie_task = restored_task;
        fprintf(stderr,"Monitor Movie mode 5 complete: texture_backup=0 background=0 "
                "memp_restored=true next=6\n");
        return 1;
    }
    case 6: {
        /* Source mode 6 is the final Movie task step. It restores the saved
         * task/special masks, sets the Game movie-return gate and conditionally
         * re-enables room fog from the host SYS flag view. */
        uint32_t restored_tasks = sys->ts_flg, restored_special = sys->sp_flg;
        if (recvx_movie_task_restore_flags(&movie_task, &restored_tasks, &restored_special) != 0) {
            monitor_failure="bhSysCallMovie mode 6 task restoration";
            return 0;
        }
        sys->bcl_ct = 1;
        sys->gm_flg |= 0x8000u;
        if (sys->state_flags & 0x2u) movie_fog = 1;
        sys->ts_flg = restored_tasks;
        sys->sp_flg = restored_special;
        fprintf(stderr,"Monitor Movie mode 6 complete: bcl_ct=%u gm=0x%08x "
                "fog=%s tasks=0x%08x special=0x%08x movie_suppressed=%s\n",
                (unsigned)sys->bcl_ct, sys->gm_flg, movie_fog ? "enabled" : "disabled",
                sys->ts_flg, sys->sp_flg, (sys->ts_flg & 0x1000u) ? "true" : "false");
        movie_task.requested = 0;
        return 1;
    }
#else
        monitor_failure = "PlayStartMovieEx paused decoder/audio handoff required";
        fprintf(stderr, "Monitor Movie mode 2 required: number=%u pause=1 decoder=unbound audio_handoff=unbound\n",
                movie_task.number);
        return 0;
#endif
    default:
        monitor_failure = "bhSysCallMovie unsupported host mode";
        return 0;
    }
}

const RecvxRoomActorState *recvx_monitor_player_actor(void) { return &player_actor; }

static int monitor_equipment_enqueue(void *context,unsigned index,char *error,size_t error_size)
{
    (void)context;
    if(!sys || index>=3u)return RECVX_ROOM_REQUIRED;
    if(index<2u) {
        if(!player_weapons.initialized)return RECVX_ROOM_REQUIRED;
        const RecvxPlayerWeaponObject *object=&player_weapons.hands[index];
        return recvx_room_equipment_list_enqueue(&room_runtime,index,object->model_flags,
            object->hand?&object->hand->model:NULL,object->id,sys->pt_flg,error,error_size);
    }
    const RecvxMldBlockView *model=player_host && player_host->model_count>4u &&
        player_host->model_count<=RECVX_PLAYER_MODELS?&player_host->models[4].model:NULL;
    return recvx_room_equipment_list_enqueue(&room_runtime,index,player_hair.model_flags,
        model,player_hair.id,sys->pt_flg,error,error_size);
}

#include "shoulder_view.inc"

/* BH_PWORK owns HP. Keep only a display history per allocation. Stage before
 * model capture and Event, then advance history only on a published Game. */
typedef struct EnemyHealthFrame {
    uint64_t generation, serial;
    int visible;
    RecvxEnemyHealth slots[RECVX_ROOM_RUNTIME_MAX_ENEMIES];
} EnemyHealthFrame;
static EnemyHealthFrame health_history, health_sample;

/* Event HP assignment and save restoration run outside this Game interval.
 * Retain the pre-control values across an item-box continuation. */
static struct {
    uint64_t generation;
    struct { uint64_t epoch; unsigned id; int32_t hp; } slots[RECVX_ROOM_RUNTIME_MAX_ENEMIES];
} health_before;

static void monitor_begin_enemy_health(void)
{
    const RecvxActorGraphRoomOwner *owner=room_runtime.actor_graph_owner;
    memset(&health_before,0,sizeof(health_before));
    if(!owner || !owner->attached || owner->room_binding!=&room_runtime ||
       owner->source.room_generation!=room_resource_generation ||
       owner->source.system.ewk_n>RECVX_ROOM_RUNTIME_MAX_ENEMIES)return;
    health_before.generation=room_resource_generation;
    for(unsigned i=0;i<owner->source.system.ewk_n;++i) {
        const BH_PWORK *actor=&owner->source.actors[i];
        if((actor->flg&3u)!=1u || actor->hp<=0 || !actor->mode0)continue;
        health_before.slots[i].epoch=owner->source.slot_generation[i];
        health_before.slots[i].id=actor->id;
        health_before.slots[i].hp=actor->hp;
    }
}

static int enemy_hud_enabled;
void recvx_monitor_enemy_hud_enabled(int enabled)
{
    enemy_hud_enabled=enabled;
}

static void monitor_sample_enemy_health(const RecvxMonitorDrawViewContext *view,int gameplay)
{
    const RecvxActorGraphRoomOwner *owner=room_runtime.actor_graph_owner;
    memset(&health_sample,0,sizeof(health_sample));
    if(!owner || !owner->attached || owner->room_binding!=&room_runtime ||
       owner->room_generation!=view->generation || owner->source.room_generation!=view->generation ||
       room_runtime.actor_graph_generation!=view->generation)return;
    const RecvxActorSourceState *actors=&owner->source;
    const unsigned count=actors->system.ewk_n;
    if(count>RECVX_ROOM_RUNTIME_MAX_ENEMIES)return;
    health_sample.generation=view->generation;
    health_sample.serial=view->view_serial;
    health_sample.visible=gameplay && enemy_hud_enabled;
    for(unsigned slot=0;slot<count;++slot) {
        const BH_PWORK *actor=&actors->actors[slot];
        const unsigned id=actor->id;
        const uint64_t epoch=actors->slot_generation[slot];
        /* Use the source enemy roster, independent of the handgun assist.
         * Flag 4 can signal a pending hit. Flag 2 retires the body. The
         * linked zombie upper body mirrors its parent's HP. */
        if(!epoch || !(actor->flg&1u) || id>=32u ||
           !(RECVX_HANDGUN_ENEMY_MASK&(1u<<id)) || (id==1u && (actor->flg&0x80u)))continue;
        /* bhEne13_Damage consumes the attached form's hits. Its own 400
         * points only participate once bhEne14_HitMark sees type 1. */
        if(id==14u && actor->type==0u)continue;
        const RecvxEnemyHealth *last=&health_history.slots[slot];
        RecvxEnemyHealth *now=&health_sample.slots[slot];
        now->slot_generation=epoch;
        now->id=id;
        now->slot=slot;
        now->dead=actor->hp<0 || (actor->flg&2u)!=0;
        now->hp=now->peak=now->dead?0:actor->hp;
        now->poisoned=(actor->stflg&RECVX_POISON_MASK)!=0;
        const int32_t before=health_before.generation==view->generation &&
            health_before.slots[slot].epoch==epoch && health_before.slots[slot].id==id ?
            health_before.slots[slot].hp : 0;
        if(before>now->peak)now->peak=before;
        if(health_history.generation==view->generation && last->slot_generation==epoch &&
           last->id==id && (!last->dead || now->dead)) {
            if(last->peak>now->peak)now->peak=last->peak;
            now->damage_ticks=last->damage_ticks;
            memcpy(now->hits,last->hits,sizeof(now->hits));
        }
        if(gameplay) {
            for(unsigned i=0;i<RECVX_ENEMY_HIT_COUNT;++i)
                if(now->hits[i].ticks)--now->hits[i].ticks;
            /* Aggregate one Game's accepted net loss. Never count overkill,
             * a negative death sentinel or merely retiring a positive HP body. */
            if(before>0 && actor->hp<before) {
                now->damage_ticks=90u;
                if(enemy_hud_enabled) {
                    memmove(now->hits+1,now->hits,(RECVX_ENEMY_HIT_COUNT-1u)*sizeof(*now->hits));
                    now->hits[0].loss=(unsigned)(before-(actor->hp>0?actor->hp:0));
                    now->hits[0].ticks=RECVX_ENEMY_HIT_TICKS;
                }
            } else if(now->damage_ticks)--now->damage_ticks;
        }
    }
}

const RecvxEnemyHealth *recvx_monitor_enemy_health(const RecvxMonitorDrawViewContext *view,
    unsigned slot,unsigned id)
{
    const RecvxActorGraphRoomOwner *owner=room_runtime.actor_graph_owner;
    if(!view || view->mirror_phase || !health_sample.visible ||
       health_sample.serial!=view->view_serial || health_sample.generation!=view->generation ||
       !owner || owner->room_generation!=view->generation || slot>=RECVX_ROOM_RUNTIME_MAX_ENEMIES)return NULL;
    /* Merge the linked zombie and attached Alexia head with the damage
     * owner. final_bind registers the same parent identity as bhSetEnemy. */
    if((id==1u && (owner->source.actors[slot].flg&0x80u)) ||
       (id==14u && owner->source.actors[slot].type==0u)) {
        const RecvxActorSourceRef parent=owner->source.linked_parent[slot];
        if(parent.room_generation!=view->generation || parent.slot>=RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
           parent.slot_generation!=owner->source.slot_generation[parent.slot] ||
           owner->source.actors[slot].lkwkp!=(const unsigned char *)&owner->source.actors[parent.slot])return NULL;
        slot=parent.slot;
        if(id==14u)id=13u;
    }
    const RecvxEnemyHealth *sample=&health_sample.slots[slot];
    if(sample->dead && !sample->hits[0].ticks)return NULL;
    return sample->peak>0 && sample->id==id && sample->slot_generation==owner->source.slot_generation[slot] ?
        sample : NULL;
}

/* Both host views borrow the live player span. Only shortcuts require modern controls. */
static int monitor_bag_owner(void)
{
    if(!sys || !source || !player_initialized ||
       !player_host || !player_weapons.initialized || !room_resource_generation ||
       monitor_phase!=9u || !event_initialized || !recvx_monitor_room_ready() ||
       (unsigned)sys->gm_mode>3u || (unsigned char)sys->ply_id>=4u ||
       inventory_work.pip!=sys->itm+16u*(unsigned char)sys->ply_id ||
       inventory_work.pip[0]>=12u || title_return_owner.active ||
       retry_loading || monitor_failure || (sys->ss_flg&0xc00000u))return 0;
    return 1;
}

int recvx_monitor_quick_bag(RecvxQuickBag *bag)
{
    if(!bag || !shoulder_enabled || inventory_active || options_active || !monitor_bag_owner())return 0;
    memset(bag,0,sizeof(*bag));
    bag->generation=room_resource_generation;
    /* Host shortcut file namespace only. SYS.gm_mode remains the source mode. */
    bag->mode=merc_title_session ? 5u : sys->hard_story ? 4u : (unsigned)sys->gm_mode;
    bag->actor=(merc_title_session || sys->gm_mode==3) && sys->costume ? 4u : (unsigned char)sys->ply_id;
    bag->equipped=inventory_work.pip[0];
    const unsigned capacity=(sys->gm_flg&0x8000000u)?10u:8u;
    unsigned occupied=0;
    for(unsigned i=1;i<capacity+2u;++i) {
        const unsigned word=inventory_work.pip[i],id=(word>>16)&255u;
        if(id>=156u)return 0;
        const unsigned flags=recvx_source_inventory_item_types[id];
        if(i>1u && id)occupied+=(flags&0x100u)?2u:1u;
        /* ItemCommand requires the equip bit. WeaponSet must also map the
         * packed item to a real hand model, excluding recipe-only rows. */
        uint8_t weapon=0;
        if((flags&1u) && recvx_inventory_weapon_number(word,0,&weapon)==RECVX_INVENTORY_NAVIGATION_OK &&
           weapon)bag->words[i]=word;
    }
    return occupied<=capacity;
}

static int monitor_bag_control(void)
{
    if(quick_generation || inventory_active || monitor_dispatching || file_source_failure ||
       sys->mn_md || sys->mn_setct ||
       room_runtime.event_camera_active || door_room_load_pending || door_arena_request.valid ||
       player_action_work.door_pending || (event_runtime.player_sleep_count && *event_runtime.player_sleep_count) ||
       item_box_resume.active || typewriter_active || room_sound_resume.failure || arms_sound_bank.request ||
       monitor_pending_word() || queued_weapon_failure || queued_weapon_handle ||
       queued_weapon_host || queued_weapon_data || player_read_handle ||
       !room_sound_resume.complete || room_sound_resume.generation!=room_resource_generation ||
       recvx_monitor_sound_bank_pending() || recvx_game_sound_bank_pending() ||
       (sys->sdm_flg&1u) || (sys->tk_flg&0x100080u)!=0x100080u ||
       (sys->ts_flg&0x100180u) || (sys->cb_flg&0x04000087u) ||
       monitor_teleport.state==2u || monitor_teleport.state==3u || options_active ||
       player_hp<=0 || !recvx_player_control_gate(sys->sp_flg,player_stflg) ||
       !player_gameplay_input_active() ||
       player_actor.mode[0]!=1u || player_actor.mode[1] || (player_stflg&0x10400u) ||
       (sys->player_flags&0x4000000u) || ((uint8_t)player_weapon>1u && !player_can_ready()) ||
       player_actor.mode[2]>13u || player_action_work.stair_pending || pending_reload_weapon ||
       fire_mode_request || rifle_toggle_pending || player_weapons.control_failed ||
       player_actor.motion_bank!=&player_weapons.motion ||
       player_actor.previous_motion_bank!=&player_weapons.motion ||
       player_weapons.installed_weapon!=(uint8_t)player_weapon ||
       player_action_work.weapon_number!=(uint8_t)player_weapon ||
       recvx_monitor_cinematic_input() ||
       recvx_monitor_message_input() || recvx_monitor_scope_active() ||
       recvx_monitor_pointer_modal() || recvx_monitor_map_frame() ||
       recvx_monitor_gameover_draw() || recvx_monitor_ranking_frame(NULL))return 0;
    return 1;
}

static int monitor_bag_weapon(unsigned command_slot)
{
    // 保留装备和事件状态，快捷操作不改变背包菜单的临时标志和射击模式图标。
    const uint32_t prior_status=inventory_work.statusflg;
    const signed char prior_tile=parts_06b[17].anim;
    if(!file_pickup_weapon(&inventory_work,command_slot)) {
        if(!monitor_failure)monitor_failure=file_source_failure;
        return -1; /* Preserve the original partial writes. */
    }
    inventory_work.statusflg=(inventory_work.statusflg&~0x4000000u)|(prior_status&0x4000000u);
    parts_06b[17].anim=prior_tile;
    quick_generation=room_resource_generation;
    return 1;
}

int recvx_monitor_quick_equip(const RecvxQuickBag *expected,unsigned slot)
{
    RecvxQuickBag live;
    // 请求槽 0 表示空手，不能把背包第 0 项（装备索引）当成武器读取。
    if(!expected || slot>=12u || !recvx_monitor_quick_bag(&live) ||
       (slot && !live.words[slot]) || live.equipped==slot ||
       expected->generation!=live.generation || expected->mode!=live.mode ||
       expected->actor!=live.actor || expected->equipped!=live.equipped ||
       memcmp(expected->words,live.words,sizeof(live.words)) ||
       local_controls_blocked || !monitor_bag_control() || shoulder_camera_mode()!=SHOULDER_FOLLOW)return 0;
    /* An empty shortcut reselects the equipped item to unequip it. */
    const unsigned command_slot=slot ? slot : live.equipped;
    if(!live.words[command_slot])return 0;
    return monitor_bag_weapon(command_slot);
}

#include "inventory_editor.inc"

float recvx_monitor_shoulder_hit(const RecvxMonitorDrawViewContext *view,
    const float origin[3], const float delta[3])
{
    const RecvxMonitorDrawViewContext *current=recvx_monitor_draw_view_context();
    if (!current || !view || !view->shoulder_view || !origin || !delta ||
        view->view_serial!=current->view_serial || view->generation!=current->generation ||
        shoulder_mesh.generation!=view->generation || !shoulder_mesh.count) return 1.0f;
    return shoulder_mesh_hit(origin,delta,1.0f);
}

int recvx_monitor_game_tick(void)
{
    if(!item_box_resume.active && recvx_room_actor_graph_player_head_pending(&room_runtime)) {
        recvx_room_actor_graph_player_head_result(&room_runtime,0);
        monitor_failure="player.head.incomplete-Game-prefix: retire room before retry";return monitor_source_sound_task_result(0);
    }
    monitor_draw_view_retire();
    if(subtask_failure) {monitor_failure=subtask_failure;return monitor_source_sound_task_result(0);}
    if(player_weapons.control_failed) {
        monitor_failure="Game equipment hands retained prefix; weapon/session retirement required";
        return monitor_source_sound_task_result(0);
    }
    if(room_item_prefix_failed) {
        monitor_failure="Game item source retained prefix; room/session retirement required";
        return monitor_source_sound_task_result(0);
    }
    if(room_object_prefix_failed) {
        monitor_failure="Game object tail retained prefix; room/session retirement required";
        return monitor_source_sound_task_result(0);
    }
    if(game_player_death_failed) {
        monitor_failure="player.normal-death.incomplete-Game-prefix: retire room before retry";
        return monitor_source_sound_task_result(0);
    }
    if(game_effect_prefix_failed) {
        monitor_failure="Game Effect retained source prefix; room/session retirement required";
        return monitor_source_sound_task_result(0);
    }
    if(effect_frame_failed) {
        monitor_failure="Game source draw retained failed attempt; room/session retirement required";
        return monitor_source_sound_task_result(0);
    }
    if(full_heat_failed) {
        monitor_failure="Game full heat retained failed invocation; room/session retirement required";
        return monitor_source_sound_task_result(0);
    }
    if(options_failure) {monitor_failure=options_failure;return monitor_source_sound_task_result(0);}
    if(game_sound_context.source_sound_failed) {
        monitor_failure="player.sound retained task prefix; room/session retirement required";
        return monitor_source_sound_task_result(0);
    }

#ifndef RECVX_DISTRIBUTION
    static int profile_enabled = -1;
    static double profile_sum[4];
    static double effect_profile_sum[5];
    clock_t effect_profile_marks[6]={0};
    static unsigned profile_samples;
    if (profile_enabled < 0) {
        const char *value = getenv("RECVX_GAME_TICK_PROFILE");
        profile_enabled = value && !strcmp(value, "1");
    }
    const clock_t profile_start = profile_enabled ? clock() : 0;
    clock_t profile_actor = profile_start, profile_player = profile_start;
    clock_t profile_effects = profile_start;
#endif
    if (!recvx_monitor_room_ready() || !event_initialized ||
        event_runtime.room != &room_runtime || !event_runtime.data) {
        monitor_failure = "Game requires a published room/event owner";
        fprintf(stderr, "Monitor Game entry rejected: sys=%u event_initialized=%u resource=%u "
                "tasks=0x%08x suppressed=0x%08x callback=0x%08x special=0x%08x room=%d/%d/%d "
                "generation=%llu\n",
                sys != NULL, event_initialized, room_runtime.resource != NULL,
                sys ? sys->tk_flg : 0u, sys ? sys->ts_flg : 0u,
                sys ? sys->cb_flg : 0u, sys ? sys->sp_flg : 0u,
                sys ? sys->stg_no : -1, sys ? sys->rom_no : -1,
                sys ? sys->pos_no : -1,
                (unsigned long long)recvx_monitor_room_generation());
        return monitor_source_sound_task_result(0);
    }
    char error[192] = {0};
    /* Apply live setting changes before the first actor import. Never revive
     * a committed death or rewrite the other story characters' save slots. */
    if(player_initialized && player_hp>=0 && player_actor.mode[0]!=3u && player_actor.mode[0]!=6u) {
        player_hp=recvx_actor_player_health(player_hp,sys->gm_mode);
        if(recvx_actor_player_full_hp()) {
            player_stflg &= ~(unsigned)RECVX_POISON_MASK;
            player_action_work.status &= ~(unsigned)RECVX_POISON_MASK;
            room_runtime.player_state.status_flags &= ~(unsigned)RECVX_POISON_MASK;
            sys->player_status_flags &= ~(unsigned)RECVX_POISON_MASK;
        }
    }
    /* Prepare the source room's slot2 before any Game/controller prefix.
     * Vsync owns pending command progress; a wait advances no gameplay.
     * This also covers load entry, not just the door transaction path. */
    if(crane_sound_generation!=room_resource_generation) {
        int crane_present=0,security_present=0,hydraulic_present=0;
        for(unsigned i=0;i<room_runtime.effect_count;++i) {
            if(room_runtime.effects[i].spawn.id==134u)crane_present=1;
            if(room_runtime.effects[i].spawn.id==137u)security_present=1;
            if(room_runtime.effects[i].spawn.id==138u)hydraulic_present=1;
        }
        if(security_present) {
            const int prepared=recvx_game_sound_prepare_security_monitor(&game_sound_context);
            if(prepared==RECVX_GAME_SOUND_WAITING)return monitor_source_sound_task_result(1);
            if(prepared) {monitor_failure="monitor137 bank2 preflight required";return monitor_source_sound_task_result(0);}
        }
        if(crane_present) {
            const int prepared=recvx_game_sound_prepare_crane(&game_sound_context);
            if(prepared==RECVX_GAME_SOUND_WAITING)return monitor_source_sound_task_result(1);
            if(prepared) {
                monitor_failure="crane bank2 slot2 preflight required";
                return monitor_source_sound_task_result(0);
            }
        }
        if(hydraulic_present) {
            const int prepared=recvx_game_sound_prepare_hydraulic(&game_sound_context);
            if(prepared==RECVX_GAME_SOUND_WAITING)return monitor_source_sound_task_result(1);
            if(prepared) {monitor_failure="hydraulic bank2 preflight required";return monitor_source_sound_task_result(0);}
        }
        /* The hydraulic range already covers the ceiling cues. Inspect room
         * records even before an initially sleeping trap is activated. */
        if(!hydraulic_present) {
            for(unsigned i=0;i<room_runtime.enemy_count;++i) {
                if(room_runtime.enemies[i].id!=25u)continue;
                const int prepared=recvx_game_sound_prepare_ceiling(&game_sound_context);
                if(prepared==RECVX_GAME_SOUND_WAITING)return monitor_source_sound_task_result(1);
                if(prepared) {
                    monitor_failure="ceiling25 bank2 slot2 preflight required";
                    return monitor_source_sound_task_result(0);
                }
                break;
            }
        }
        crane_sound_generation=room_resource_generation;
    }
    const int eye_camera_at_entry = (sys->gm_flg & 0x40u) != 0;
    const int resumed_game = item_box_resume.active != 0;
    int player_gate = item_box_player_gate;
    int player_control_executed = item_box_player_control_executed;
    unsigned player_passes = resumed_game ? item_box_player_passes : 0u;
    if(resumed_game && (item_box_resume.room_generation!=room_resource_generation ||
        item_box_resume.invocation_serial!=item_box_invocation_serial ||
        item_box_resume.loop_now!=sys->loop_now || item_box_resume.loop_count!=sys->loop_ct ||
        !(sys->sp_flg&4u) || !room_runtime.actor_graph_owner)) {
        room_object_prefix_failed=1;
        monitor_failure="Game item box continuation identity/owner required";
        return monitor_source_sound_task_result(0);
    }
    /* Resume the reached type100 caller, without replaying accepted Game,
     * Effect, equipment, RNG or sound prefixes. Only plain data survives. */
    if(!resumed_game) {
    sys->loop_ct = 1;
    sys->loop_now = 0;

    /* bhSysCallGame checks requests before bhMainSequence. Execute only
     * owned branch services; keep the next required boundary before Event
     * can erase a real request. */
    const uint32_t skip_before = sys->cb_flg;
    /* Slot 6 leaves pad_ps intact when bhSetPad is gated. A script can
     * consume the skip latch and request a door in the same Event pass.
     * Only use edges mapped by Pad for this scan, still masked by SYS. */
    const int skip_pad_enabled = (sys->tk_flg & ~sys->ts_flg & 0x40u) && (sys->sp_flg & 0x20u);
    uint32_t skip_press = skip_pad_enabled ? (sys->pad_ps & recvx_game_pad_mapped_press()) : 0u;
    /* Local request only. Never inject Start into the Pad, message or
     * inventory tasks. The source clears this latch on cinematic release. */
    if(!(skip_before&0x10000000u) && recvx_monitor_skipping_scene())skip_press|=0x10000u;
    if ((skip_before & 4u) && skip_pad_enabled &&
        !(sys->ss_flg & 0x400000u) && sys->p1per &&
        (sys->p1per->press & RECVX_MOVIE_SKIP_BUTTONS))
        skip_press |= 0x10000u;
    sys->cb_flg = recvx_game_skip_request(sys->ss_flg, sys->state_flags,
                                        sys->cb_flg, skip_press);
    if (sys->cb_flg != skip_before)
        fprintf(stderr, "Monitor Game cinematic skip requested: callback=0x%08x pad_press=0x%08x\n",
                sys->cb_flg, skip_press);
    else if (skip_press & 0x10000u)
        fprintf(stderr, "Monitor Game cinematic skip gated: system=0x%08x state=0x%08x "
                "callback=0x%08x pad_press=0x%08x timer=%u camera_event=%u\n",
                sys->ss_flg, sys->state_flags, sys->cb_flg, skip_press,
                event_runtime.timer, room_runtime.event_camera_active);
    if(!source_bhCheckSubTask()) {
        if(!monitor_failure)monitor_failure="bhCheckSubTask checked source service required";
        subtask_failure=monitor_failure;
        fprintf(stderr,"Native boundary failure: boundary=subtask.source caller=bhCheckSubTask "
            "room=%d/%d generation=%llu frame=%d callback=0x%08x state=0x%08x "
            "pending=0x%08x count=%d partial_writes=retained replay=refused reason=%s\n",
            sys->stg_no,sys->rom_no,(unsigned long long)room_resource_generation,sys->eor_ct,
            sys->cb_flg,sys->state_flags,monitor_pending_word(),sys->mn_setct,subtask_failure);
        return monitor_source_sound_task_result(0);
    }

    /* game.c::bhMainSequence starts the accepted door request before fade
     * control. Player publishes at the end of the preceding Game pass; the
     * door task may still be suppressed and cannot bootstrap itself. */
    if ((sys->cb_flg & 0x1u) && (!sys->door_demo_mode ||
        (sys->door_demo_mode == 1u && sys->door_mode == 11u && room_sound_resume.complete)) &&
        !recvx_monitor_door_tick())
        return monitor_source_sound_task_result(0);
    if(sys->evt_tmd && !monitor_countdown_check()) {
        room_object_prefix_failed=1;
        return monitor_source_sound_task_result(0);
    }
    player_control_executed = 0;
    static int player_gate_reported;
    player_gate = recvx_player_control_gate(sys->sp_flg, player_stflg);
    if (!player_gate && !player_gate_reported) {
        fprintf(stderr, "Monitor player control gate closed: sp=0x%08x stflg=0x%08x\n",
                sys->sp_flg, player_stflg);
        player_gate_reported = 1;
    } else if (player_gate && player_gate_reported) {
        fprintf(stderr, "Monitor player control gate open: sp=0x%08x stflg=0x%08x\n",
                sys->sp_flg, player_stflg);
        player_gate_reported = 0;
    }
    if (sys->cb_flg & 0x2u)
        bhControlScreenFade();
    int32_t actor_frames_before[RECVX_ROOM_RUNTIME_MAX_ENEMIES];
    for (unsigned slot = 0; slot < room_runtime.enemy_pool_count; ++slot)
        actor_frames_before[slot] = room_runtime.actor_state[slot].frame;
    /* Scripted player motion runs inside the actor graph. Its completed
     * pose drives the same ordinary CUT and active camera as manual motion. */
    monitor_begin_enemy_health();
    if (room_runtime.actor_graph_owner && !monitor_actor_graph_frame(&player_control_executed)) {
        return monitor_source_sound_task_result(0);
    }
    if (player_control_executed) player_passes |= PLAYER_PASS_SCRIPT;
    if(player_control_executed && room_actor_graph_active) {
        room_actor_graph_active->source.aim_primary=(RecvxActorSourceRef){0};
        room_actor_graph_active->source.aim_secondary=(RecvxActorSourceRef){0};
    }
    if (!room_runtime.actor_graph_owner &&
        recvx_room_control_enemies(&room_runtime, sys->sp_flg, sys->gm_flg,
                                   sys->loop_now == sys->loop_ct - 1,
                                   error, sizeof(error)) != RECVX_ROOM_OK) {
        fprintf(stderr, "Monitor bhSysCallGame enemy loop required: %s\n",
                error[0] ? error : "unsupported actor state");
        return monitor_source_sound_task_result(0);
    }
    if(!inventory_active)monitor_hunter_contact();
    /* Enemy control may publish freeze/status in this same Game pass.
     * bhControlPlayer admits against the values at its own player slot. */
    player_gate=recvx_player_control_gate(sys->sp_flg,player_stflg) ||
        ((player_stflg&0x01000000u) && player_sleep_tail);
    if(player_gate && player_sleep_tail)--player_sleep_tail;
    if(!player_gate || inventory_active || room_runtime.event_camera_active ||
       player_actor.mode[0]!=1u || player_control_executed)player_action_work.pickup_generation=0;
#ifndef RECVX_DISTRIBUTION
    if (profile_enabled) profile_actor = clock();
#endif
    if(player_gate && !inventory_active && (player_stflg&0x281000u) && !(player_stflg&0x40000u)) {
        if(!sys->plexwp || sys->plexwp!=player_workspace[8]) {
            monitor_failure="player periodic damage EXP_WORK owner required";return monitor_source_sound_task_result(0);
        }
        int count;memcpy(&count,sys->plexwp+0x18,4);
        if(count==INT_MAX) {monitor_failure="player periodic damage counter malformed";return monitor_source_sound_task_result(0);}
        int32_t periodic_hp=player_hp;
        source_screen_periodic_damage(player_stflg,&count,&periodic_hp);
        player_hp=recvx_actor_player_damage_hp(player_hp,periodic_hp,sys->gm_mode);
        memcpy(sys->plexwp+0x18,&count,4);
    }
    /* Original negative-HP entry follows periodic damage and precedes the
     * selected mode dispatch. The complete source die owns its one tail. */
    const int player_death_tick=player_gate && !inventory_active && room_runtime.player_placement.valid &&
        (player_actor.mode[0]==3u || (player_hp<0 && !(player_stflg&0x40000u)));
    if(player_death_tick) {
        const unsigned previous_step=room_runtime.actor_graph_owner?
            room_runtime.actor_graph_owner->source.steve_finish.crawl_steps:0u;
        const float previous_x=room_runtime.player_state.position[0];
        const float previous_z=room_runtime.player_state.position[2];
        game_player_death_prefix=1u;
        RecvxActorGraphFrameInput death_input;
        if(!monitor_actor_graph_input(&death_input) ||
           recvx_room_actor_graph_player_death(&room_runtime,&death_input,error,sizeof(error))) {
            fprintf(stderr,"Monitor player normal death required: %s\n",error);
            monitor_failure="bhControlPlayer normal death source family required";
            return monitor_source_sound_task_result(0);
        }
        monitor_steve_relaxed_hands();
        monitor_steve_contact(previous_step,previous_x,previous_z);
        sys->player_flags=player_action_work.flags;
        sys->player_status_flags=player_stflg;sys->player_flags2=player_actor.flags2;
        player_control_executed=1;
        player_passes |= PLAYER_PASS_DEATH;
    }
    /* bhKaidanPlayerMotion can start during an event camera. bhControlPlayer
     * still advances traversal while the source player gate is open. */
    const int player_stair_tick=player_gate && !player_death_tick && !inventory_active &&
        player_actor.mode[0]==1u && !player_actor.mode[1] &&
        ((player_actor.mode[2]>=14u && player_actor.mode[2]<=17u) ||
         player_actor.mode[2]==20u || player_actor.mode[2]==21u);
    /* bhCtrPly_mode0[1] = bhCPM0_action. Re-arm persistent eye on
     * action entry, before stair/basic dispatch. A reaction returning to
     * mode 1 later in this tick must finish its third-person frame first. */
    if (player_gate && !player_death_tick && !inventory_active &&
        !room_runtime.event_camera_active && player_host && room_runtime.player_placement.valid &&
        player_actor.mode[0]==1u && recvx_camera_persistent_eye() && (sys->gm_flg&0x1000000u) &&
        !(sys->gm_flg&0x40u)) {
        cam.pe_ax=0;
        cam.pe_pers=11832;
        sys->gm_flg|=0x2000u;
    }
    if(player_stair_tick) {
        if(monitor_player_staircase_tick()) {
            monitor_failure="bhControlPlayer original stair family required";return monitor_source_sound_task_result(0);
        }
        player_control_executed=1;
        player_passes |= PLAYER_PASS_STAIR;
        if (shoulder_enabled && !(player_passes&PLAYER_PASS_SCRIPT) &&
            shoulder_stair_tick(error,sizeof(error))) {
            fprintf(stderr,"Native boundary failure: boundary=player.shoulder.stair caller=bhControlPlayer "
                "room=%d/%d/%d generation=%llu frame=%d task=%u pc=%u mode=%u/%u reason=%s\n",
                sys->stg_no,sys->rom_no,sys->rcase,(unsigned long long)room_resource_generation,sys->eor_ct,
                (unsigned)event_runtime.task,(unsigned)event_runtime.pc,(unsigned)player_actor.mode[2],
                (unsigned)player_actor.mode[3],error[0]?error:"stair follow");
            monitor_failure="bhControlPlayer shoulder stair follow required";
            return monitor_source_sound_task_result(0);
        }
    }
    if (room_runtime.event_camera_active) {
        static unsigned motion_sample_count;
        static int64_t motion_frame_delta_sum;
        for (unsigned slot = 0; slot < room_runtime.enemy_pool_count; ++slot) {
            const RecvxRoomActorState *actor = &room_runtime.actor_state[slot];
            recvx_system_frame_log("Monitor cinematic motion tick: timer=%u pool=%u id=%u clip=%u before=%d after=%d add=%d mode=%u/%u/%u/%u hokan_count=%u hokan_rate=%d loop=%u/%u scope=cpu-publication\n",
                event_runtime.timer, slot, actor->id, actor->motion_number,
                actor_frames_before[slot], actor->frame, actor->motion_add,
                actor->mode[0], actor->mode[1], actor->mode[2], actor->mode[3],
                actor->interpolation_count, actor->interpolation_rate,
                sys->loop_now, sys->loop_ct);
            if (slot == 0) {
                motion_frame_delta_sum += (int64_t)actor->frame - actor_frames_before[slot];
                if (++motion_sample_count == 10) {
                    fprintf(stderr, "Monitor motion cadence: samples=10 frame_delta_sum=%lld frame_delta_avg=%.1f "
                        "logic_tick=1 actor_id=%u clip=%u scope=source-tick\n",
                        (long long)motion_frame_delta_sum,
                        (double)motion_frame_delta_sum / 10.0,
                        actor->id, actor->motion_number);
                    motion_sample_count = 0;
                    motion_frame_delta_sum = 0;
                }
            }
        }
    }
    if ((player_stflg & 0x1000000u) && monitor_player_lighter_equipped() &&
        !(sys->state_flags & 0x20000000u)) {
        if (room_runtime.light_count < 2) {
            monitor_failure = "bhControlPlayer frozen weapon1 light record required";
            return monitor_source_sound_task_result(0);
        }
        room_runtime.lights[1].flags &= ~2u;
    }
    /* bhMainSequence player slot: only the static first-room producer is
     * currently complete. Event cameras, inventory and dynamic collision
     * producers retain their source gate and are not silently approximated. */
    /* Modes 4..6 use the same original bhControlPlayer gate, selected scalar
     * dispatch and common motion/collision tail; never ordinary pad input. */
    const int player_non_action = !inventory_active &&
        room_runtime.player_placement.valid &&
        player_actor.mode[0] >= 4u && player_actor.mode[0] <= 6u;
    if (player_actor.mode[0] >= 3u && player_actor.mode[0] <= 6u) {
        recvx_system_frame_log(
            "Monitor player dispatch gate: non_action=%d gate=%d event_camera=%d inventory=%d placement=%d mode=%u/%u/%u/%u\n",
            player_non_action, player_gate, room_runtime.event_camera_active,
            inventory_active, room_runtime.player_placement.valid,
            player_actor.mode[0], player_actor.mode[1], player_actor.mode[2], player_actor.mode[3]);
    }
    if (player_non_action) {
        error[0]=0;
        if (!monitor_player_non_action_tick(error, sizeof(error))) {
            fprintf(stderr,"Native boundary failure: boundary=player.non-action caller=bhControlPlayer "
                "room=%d/%d/%d generation=%llu tick=%u mode=%u/%u/%u/%u weapon=%u reason=%s\n",
                sys->stg_no,sys->rom_no,sys->rcase,(unsigned long long)room_resource_generation,
                (unsigned)sys->eor_ct,(unsigned)player_actor.mode[0],(unsigned)player_actor.mode[1],
                (unsigned)player_actor.mode[2],(unsigned)player_actor.mode[3],(unsigned)(uint8_t)player_weapon,
                error[0]?error:"frame input unavailable");
            monitor_failure = "bhControlPlayer non-action branch required";
            return monitor_source_sound_task_result(0);
        }
        player_control_executed = 1;
        player_passes |= PLAYER_PASS_NON_ACTION;
    }
    /* Keep source mode-3..7 states out of the ordinary input seam even if a
     * producer changes another gate in the same tick.  The basic player
     * service rejects these owner-specific branches by design. */
    if (player_gate && !player_stair_tick && !player_death_tick && !room_runtime.event_camera_active && !inventory_active &&
        !(player_actor.mode[0] >= 3u && player_actor.mode[0] <= 7u) &&
        player_host && room_runtime.player_placement.valid) {
        RecvxRoomCollisionView empty_dynamic = {0};
        RecvxPlayerBasicFrameInput input = {0};
        input.knife=&player_knife_work;
        input.weapon_inventory=inventory_work.pip;
        input.inventory_check_flags=inventory_work.flgchk;
        input.weapon_head_workspace=sys->plhdwp;
        input.mutable_game_flags=&sys->gm_flg;
        input.event_flags=sys->event_flags;
        input.event_flag_count=sizeof(sys->event_flags)/sizeof(sys->event_flags[0]);
        input.action_sound=recvx_game_sound_play_action;
        input.action_sound_context=&game_sound_context;
        input.weapon_sound=monitor_player_weapon_sound;
        input.weapon_action_flags=monitor_player_hand_action_flags;
        input.weapon_action_mode=monitor_player_hand_action_mode;
        input.weapon_action_node_flags=monitor_player_hand_action_node_flags;
        input.weapon_emit=monitor_player_weapon_emit;
        input.weapon_emit_borrowed=monitor_player_weapon_emit_borrowed;
        input.weapon_effect=monitor_player_weapon_effect;
        input.retire_reload_casing=monitor_retire_reload_casing;
        input.weapon_sound_context=&game_sound_context;
        input.effects=&effect_instances;
        input.sparks=&gun_sparks;
        input.pouch = &player_pouch_state;
        input.point_flags=&sys->pt_flg;
        input.scope_effect_flags=&sys->effect_flags;
        input.game_mode=(uint32_t)sys->gm_mode;
        input.effect_frame=sys->eor_ct;
        input.scope_camera=&cam;
        input.scope_vibration=recvx_title_weapon_vibration;
        input.pad_dy=sys->pad_dy; input.pad_ay=sys->pad_ay;
        input.player_voice=recvx_game_sound_request_player_voice;
        input.player_voice_context=&game_sound_context;
        /* During a quick read the pose and action still use the installed weapon. */
        const unsigned action_weapon = quick_generation ? player_action_work.weapon_number : (uint8_t)player_weapon;
        if (recvx_player_weapon_flags(action_weapon, &input.weapon_flags)) {
            monitor_failure = "bhControlPlayer WpnTab flags required";
            return monitor_source_sound_task_result(0);
        }
        input.hp = player_hp;
        input.pad_on = sys->pad_on;
        input.pad_old = sys->pad_old;
        input.pad_dx = sys->pad_dx;
        input.pad_ax = sys->pad_ax;
        input.game_flags = sys->gm_flg;
        input.room_height = room_runtime.state.height;
        if (recvx_player_dimensions(monitor_player_profile(), &input.radius, &input.height)) {
            fprintf(stderr, "Monitor boundary=player.dimensions caller=bhControlPlayer generation=%llu player=%u source=PlyInfo reason=identity-required\n",
                (unsigned long long)room_resource_generation, monitor_player_profile());
            monitor_failure = "bhControlPlayer dimensions owner required";
            return monitor_source_sound_task_result(0);
        }
        input.ground = room_runtime.state.grand;
        input.ground_count = 32;
        input.walls = room_runtime.collision.records[0];
        input.wall_count = room_runtime.collision.counts[0];
        RecvxRoomCollisionRecord dynamic_walls[64];
        size_t dynamic_wall_count = 0;
        if (room_runtime.actor_graph_owner &&
            recvx_room_actor_graph_dynamic_walls(&room_runtime, dynamic_walls, 64,
                &dynamic_wall_count, error, sizeof(error))) {
            monitor_failure = "bhControlPlayer dynamic wall owner required";
            return monitor_source_sound_task_result(0);
        }
        input.dynamic_walls = dynamic_walls;
        input.dynamic_count = dynamic_wall_count;
        input.floor_records = &room_runtime.collision;
        RecvxRoomCollisionRecord box_misc[64],box_floors[64];
        if(recvx_room_actor_graph_dynamic_floors(&room_runtime,box_misc,box_floors,
            &empty_dynamic,error,sizeof(error))) {
            monitor_failure="player box floor projection required";return monitor_source_sound_task_result(0);
        }
        input.dynamic_floor_records = &empty_dynamic;
        RecvxPlayerFloorState staged_floor_state = player_floor_state;
        staged_floor_state.callback_flags = sys->cb_flg;
        input.floor_state = &staged_floor_state;
        input.footstep = monitor_player_footstep;
        input.footstep_context = &game_sound_context;
        MonitorFootstepEffectContext footstep_effect_context = {&game_sound_context, &effect_instances};
        input.footstep_effect = monitor_player_footstep_effect;
        input.footstep_effect_context = &footstep_effect_context;
        input.state_flags = &sys->state_flags;
        input.callback_flags = &sys->cb_flg;
        input.interaction_room = &room_runtime;
        input.pad_press = sys->pad_ps;
        input.game_flags = sys->gm_flg;
        input.interaction_index = &event_runtime.etc_index;
        input.interaction_item_id = &player_interaction_item_id;
        message_pad.on=sys->pad_on;message_pad.press=sys->pad_ps;message_pad.old=sys->pad_old;
        input.interaction_message=&message_runtime;
        input.interaction_pad=&message_pad;
        const float before_position[3] = {
            room_runtime.player_state.position[0], room_runtime.player_state.position[1],
            room_runtime.player_state.position[2]};
        const uint32_t before_motion = player_actor.motion_number;
        const int32_t before_frame = player_actor.frame;
        const int8_t before_floor = player_actor.floor;
        const uint32_t before_status = player_stflg;
        const uint32_t before_callback = sys->cb_flg;
        const int32_t before_turn_ticks=player_action_work.turn_ticks;
        const int32_t before_yaw=room_runtime.player_state.angles[1];
        float before_feet[2][3] = {{0}};
        const int feet_valid = player_host->models[0].work &&
            player_host->models[0].model.object_count > 21u;
        if (feet_valid)
            for (unsigned foot = 0; foot < 2; ++foot)
                memcpy(before_feet[foot],
                    player_host->models[0].work[foot ? 21u : 17u].matrix + 12,
                    sizeof(before_feet[foot]));
        const unsigned before_mode0 = player_actor.mode[0];
        const unsigned before_mode1 = player_actor.mode[1];
        const unsigned before_mode2 = player_actor.mode[2];
        const unsigned before_mode3 = player_actor.mode[3];
        const unsigned before_hokan = player_actor.interpolation_count;
        const unsigned trace_nodes[3] = {5u, 17u, 21u};
        int32_t before_angles[3][3] = {{0}};
        for (unsigned i = 0; i < 3; ++i)
            if (player_host->models[0].pose &&
                trace_nodes[i] < player_host->models[0].model.object_count)
                memcpy(before_angles[i], player_host->models[0].pose[trace_nodes[i]].angles,
                    sizeof(before_angles[i]));
        char player_error[192] = {0};
        RecvxPlayerActionWork staged_action_work = player_action_work;
        if ((unsigned)(uint8_t)player_weapon == 1u && room_runtime.light_count < 2u) {
            monitor_failure = "bhControlPlayer lighter light record required";
            return monitor_source_sound_task_result(0);
        }
        staged_action_work.flags = sys->player_flags;
        staged_action_work.status = player_stflg;
        recvx_system_frame_log(
            "Monitor player basic frame owners: item_count=%u etc0=%u item0=%p item1=%p "
            "player_items=%p weapon_ptr=%p room=%p resource=%p model0_work=%p model0_pose=%p\n",
            room_runtime.item_count, room_runtime.etc_item_index[0],
            (void *)(room_runtime.item_count > 0 ? &room_runtime.items[0] : NULL),
            (void *)(room_runtime.item_count > 1 ? &room_runtime.items[1] : NULL),
            (void *)event_runtime.player_items,
            (void *)event_runtime.player_weapon_number,
            (void *)sys->room_runtime, (void *)player_host,
            (void *)(player_host ? player_host->models[0].work : NULL),
            (void *)(player_host ? player_host->models[0].pose : NULL));
        /* bhControlPlayerPad clears st_flg bit2, never the independent
         * sp_flg item-motion gate. Stage this owner with interaction flags. */
        uint32_t staged_player_state=sys->state_flags;
        input.state_flags=&staged_player_state;
        int action_prefix_published=0;
        input.action_prefix_published=&action_prefix_published;
        const unsigned weapon = staged_action_work.weapon_number;
        const int automatic = weapon == 5u || weapon == 8u || weapon == 12u || weapon == 21u;
        const unsigned ammo_slot = automatic && recvx_inventory_weapon_matches(input.weapon_inventory, weapon) ?
            input.weapon_inventory[0] : 0u;
        const unsigned ammo_before = ammo_slot ?
            input.weapon_inventory[ammo_slot] & 0xffffu : 0u;
        const int crossbow=(weapon==10u || weapon==19u) && !(player_passes&PLAYER_PASS_SCRIPT);
        input.crossbow_triple=crossbow && crossbow_triple;
        const PlayerRunModes previous_run_modes=run_modes;
        if(!(player_passes&PLAYER_PASS_SCRIPT) && !local_controls_blocked && !quick_generation &&
           sys->p1per && (input.pad_on&0x110u)==0x110u && weapon>=2u &&
           weapon==recvx_monitor_aim_weapon())
            input.held_fire_weapon=weapon;
        const int scope_frame=!(player_passes&PLAYER_PASS_SCRIPT) && (input.weapon_flags&0x20u) &&
            player_actor.mode[0]==1u && !(sys->ss_flg&0x400000u);
        const int scope_input=scope_frame && !local_controls_blocked && player_gameplay_input_active();
        const int was_scope=scope_frame && recvx_monitor_scope_active();
        const int scope_zoom=was_scope ? cam.ppers : 11832;
        const int toggle_scope=scope_input && weapon==13u && shoulder_enabled &&
            weapon_input.scope && (input.pad_on&0x10u) && !(input.game_flags&0x1000000u) &&
            recvx_monitor_aim_weapon()==13u;
        if(was_scope && shoulder_enabled && scope_input)scope_look(&input);
        ClassicDirection staged_direction={0};
        if(!shoulder_enabled && !(player_passes&PLAYER_PASS_SCRIPT)) {
            staged_direction=classic_move(&input);
            player_run_input(&input,staged_direction.generation ? &run_modes.classic_3d : &run_modes.primary);
        }
        unsigned staged_reload=0;
        ShoulderView staged_shoulder=shoulder_view;
        if (shoulder_enabled && !(player_passes&PLAYER_PASS_SCRIPT) && shoulder_prepare(&staged_shoulder,&input,&staged_reload,player_error,sizeof(player_error))) {
            monitor_failure="bhControlPlayer shoulder controller required";
            return monitor_source_sound_task_result(0);
        }
        /* Scoped weapons own their view even in shoulder mode. */
        if(!(player_passes&PLAYER_PASS_SCRIPT) && (!shoulder_enabled || (input.weapon_flags&0x20u)))
            staged_reload=player_reload_input(&input,pending_reload_weapon,weapon_input.reload);
        /* Both original pistol handlers inspect bit 74. Keep the current
         * attack intact and commit a change only on an accepted ready frame. */
        const unsigned switch_item=!(player_passes&PLAYER_PASS_SCRIPT) && !staged_reload ?
            player_fire_mode_input(&input) : 0u;
        /* No story door, stair or puzzle may claim an arena press, even
         * during first control or a retry. Leave fire and motion intact. */
        input.mode_owns_examine = merc_title_session;
        const int local_gameplay=!(player_passes&PLAYER_PASS_SCRIPT) && !local_controls_blocked &&
            sys->p1per && player_gameplay_input_active() && !options_active && !retry_loading &&
            !title_return_owner.active && !(sys->ss_flg&0x400000u) && player_hp>=0 &&
            !recvx_monitor_cinematic_input();
        input.classic_auto_aim=local_gameplay && !shoulder_enabled && weapon>=3u &&
            battle_view!=RECVX_BATTLE_FIRST && !(input.weapon_flags&0x20u) &&
            (!merc_title_session || recvx_monitor_merc_view()!=RECVX_MERC_FIRST_PERSON);
        input.pickup_assist=local_gameplay && !merc_title_session && !input.shoulder.aim &&
            !(input.pad_on&0x10u);
        input.gameplay_frame=sys->gfrm_ct;
        const unsigned merc_action = merc_title_session && !(player_passes & PLAYER_PASS_SCRIPT) &&
            (input.pad_press & 0x200u) && !(input.pad_on & 0x10u) ? merc_title_examine() : 0u;
        if (merc_action) input.pad_press &= ~0x200u;
        /* Share this accepted forward sample with type 7 only. WallEx
         * counts ordinary movable faces instead, so let act_run hand those
         * to act_wlk without changing either run preference or the real Pad. */
        const int push_forward=!(player_passes&PLAYER_PASS_SCRIPT) && !local_controls_blocked &&
            sys->p1per && player_gameplay_input_active() && !options_active && !retry_loading &&
            !title_return_owner.active && !(sys->ss_flg&0x400000u) && player_actor.mode[0]==1u &&
            !player_actor.mode[1] && !input.shoulder.aim && (input.pad_on&0x11u)==1u &&
            (!shoulder_enabled || input.shoulder.steer);
        if(push_forward && player_push_count>0 && player_actor.mode[2]>=3u && player_actor.mode[2]<=6u) {
            input.push_walk=1;
            input.pad_on&=~0x400u;
        }
        const int player_result = recvx_player_basic_frame(player_host, &player_actor,
            &staged_action_work, &room_runtime.player_state, &player_collision_probe,
            &player_push_count, &staged_player_state, &input, player_error, sizeof(player_error));
        if (player_result == RECVX_PLAYER_WAITING) {
            /* Retry consumes the same edge, before the next accepted action. */
            run_modes=previous_run_modes;
            if(game_sound_context.source_sound_prefix) {
                monitor_failure="player.sound task cannot wait after source sound publication";
                return monitor_source_sound_task_result(0);
            }
            static unsigned footstep_wait_report_count;
            if ((footstep_wait_report_count++ & 31u) == 0u)
                fprintf(stderr, "Monitor player basic frame waiting: reason=footstep-device "
                    "publication=retained retry=next-game-tick\n");
            return 1;
        }
        if (player_result != RECVX_ROOM_OK) {
            if(player_actor.mode[0]==2u || action_prefix_published) {
                /* Damage, injury or firearm may write before a service failed.
                 * Publish that prefix; the required exit prevents replay. */
                player_action_work=staged_action_work;
                sys->player_flags=staged_action_work.flags;
                player_stflg=sys->player_status_flags=staged_action_work.status;
                sys->state_flags=staged_player_state;
            }
            if(recvx_room_actor_graph_player_head_pending(&room_runtime)) {
                player_floor_state=staged_floor_state;
                event_runtime.floor_index=(uint32_t)player_floor_state.floor_index;
                sys->player_flags2=player_actor.flags2;
                sys->pad_on=message_pad.on;sys->pad_ps=message_pad.press;sys->pad_old=message_pad.old;
            }
            monitor_attack_context(input.pad_on,input.pad_old,input.pad_press,weapon);
            fprintf(stderr, "Monitor player basic frame required: result=%d reason=%s\n",
                    player_result, player_error[0] ? player_error : "unreported");
            fprintf(stderr,"Native boundary context: boundary=player.basic-entry caller=bhControlPlayer "
                "mode=%u/%u/%u/%u motion=%u frame=%d flags=0x%x flag=0x%x\n",
                before_mode0,before_mode1,before_mode2,before_mode3,(unsigned)before_motion,before_frame,
                input.pad_on&0x40fu,input.pad_old&0x40fu);
            fprintf(stderr,"Native boundary failure: boundary=player.basic-frame caller=bhControlPlayer "
                "reason=%s result=%d mode=%u/%u/%u/%u motion=%u sample=%d "
                "room=%d/%d case=%d frame=%d tick=%u task=%d script_pc=0x%x generation=%llu "
                "flags2=0x%08x floor_flags2=0x%08x foot_effect=%d turn_ticks=%d\n",
                monitor_player_reason(player_error),player_result,(unsigned)player_actor.mode[0],
                (unsigned)player_actor.mode[1],(unsigned)player_actor.mode[2],(unsigned)player_actor.mode[3],
                (unsigned)player_actor.motion_number,player_actor.frame,
                sys->stg_no,sys->rom_no,sys->rcase,sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
                (unsigned long long)room_resource_generation,player_actor.flags2,
                player_floor_state.flags2,player_floor_state.foot_effect,player_action_work.turn_ticks);
            fprintf(stderr,
                "Monitor player basic frame context: pad_on=0x%08x pad_old=0x%08x "
                "weapon=%u action_weapon=%u action_type=%u actor_mode=%u/%u/%u/%u motion=%u frame=%d "
                "position=%.3f,%.3f,%.3f player_flags=0x%08x player_status=0x%08x "
                "etc_item_index_0=%u item0_flags=0x%08x item1_flags=0x%08x\n",
                input.pad_on, input.pad_old, (unsigned)(uint8_t)player_weapon,
                (unsigned)staged_action_work.weapon_number, (unsigned)staged_action_work.weapon_type,
                player_actor.mode[0], player_actor.mode[1], player_actor.mode[2], player_actor.mode[3],
                player_actor.motion_number, player_actor.frame,
                room_runtime.player_state.position[0], room_runtime.player_state.position[1],
                room_runtime.player_state.position[2], sys->player_flags, player_stflg,
                room_runtime.etc_item_index[0],
                room_runtime.item_count > 0 ? room_runtime.items[0].flags : 0u,
                room_runtime.item_count > 1 ? room_runtime.items[1].flags : 0u);
            fprintf(stderr, "Monitor player motion owner: shoulder_aim=%d installed=%u slots=%u "
                "current_equipped=%d saved_equipped=%d\n",
                input.shoulder.aim, (unsigned)player_weapons.installed_weapon,
                (unsigned)player_weapons.motion.slot_count,
                player_weapons.initialized && player_actor.motion_bank == &player_weapons.motion,
                player_weapons.initialized && player_actor.previous_motion_bank == &player_weapons.motion);
            snprintf(player_frame_failure, sizeof(player_frame_failure),
                "bhControlPlayer: %s (mode=%u/%u/%u/%u pad=0x%08x)",
                player_error[0] ? player_error : "unreported player boundary",
                player_actor.mode[0], player_actor.mode[1],
                player_actor.mode[2], player_actor.mode[3], input.pad_on);
            monitor_failure = player_frame_failure;
            return monitor_source_sound_task_result(0);
        }
        if (merc_action) {
            merc_pending = merc_action;
            message_pad.press &= ~0x200u;
        }
        player_action_work = staged_action_work;
        pending_reload_weapon=staged_reload;
        if(!scope_input || !(input.pad_on&0x10u) || weapon!=13u ||
           weapon!=staged_action_work.weapon_number)rifle_toggle_pending=0;
        if(scope_frame && weapon==staged_action_work.weapon_number)
            scope_commit(weapon,toggle_scope,was_scope,scope_zoom,scope_input?weapon_input.zoom:0,&staged_player_state);
        recvx_monitor_weapon_input(0,0,0,0,0,0);
        if(switch_item && weapon==staged_action_work.weapon_number && player_actor.mode[0]==1u &&
           !(player_actor.mode[1]==1u && (player_actor.mode[2]==69u || player_actor.mode[2]==169u))) {
            fire_mode_toggle(switch_item);
            fire_mode_notice=60u;
        } else if(!crossbow && weapon!=5u)fire_mode_notice=0;
        else if(fire_mode_notice)--fire_mode_notice;
        classic_direction=staged_direction;
        if (shoulder_enabled) shoulder_commit(&staged_shoulder);
        if (ammo_before && weapon == staged_action_work.weapon_number &&
            ammo_slot == input.weapon_inventory[0] && recvx_inventory_weapon_matches(input.weapon_inventory, weapon)) {
            const unsigned ammo_after = input.weapon_inventory[ammo_slot] & 0xffffu;
            if (ammo_after == ammo_before - 1u) {
                struct timespec wall;
                const double wall_ms = timespec_get(&wall, TIME_UTC) == TIME_UTC ?
                    (double)wall.tv_sec * 1000.0 + (double)wall.tv_nsec / 1000000.0 : 0.0;
                fprintf(stderr, "Native automatic weapon ammo: generation=%llu frame=%d "
                    "weapon=%u ammo=%u->%u pad=0x%08x ct0=%d mode=%u/%u wall_ms=%.3f\n",
                    (unsigned long long)room_resource_generation, sys->eor_ct,
                    weapon, ammo_before, ammo_after, input.pad_on, player_actor.counters[0],
                    (unsigned)player_actor.mode[2], (unsigned)player_actor.mode[3], wall_ms);
            }
        }
        if(player_action_work.item_box_pending) {
            RecvxActorGraphFrameInput box_input;
            if(!monitor_actor_graph_input(&box_input))return monitor_source_sound_task_result(0);
            /* The basic-frame state prefix is not published until below. */
            box_input.state_flags=staged_player_state;
            box_input.player_status_flags=&staged_action_work.status;
            if(recvx_room_actor_graph_item_box(&room_runtime,&box_input,&sys->cb_flg,0,1,
                player_action_work.item_box_index,monitor_item_box_sound,NULL,player_error,sizeof(player_error))) {
                fprintf(stderr,"Monitor item box entry required: %s\n",player_error);
                monitor_failure="bhCheckExmAtari item box source required";return monitor_source_sound_task_result(0);
            }
            staged_action_work=player_action_work;staged_player_state=sys->state_flags;
        }
        if(player_action_work.stair_pending) {
            RecvxActorGraphFrameInput stair_input;
            if (!monitor_actor_graph_input(&stair_input)) return monitor_source_sound_task_result(0);
            if(recvx_room_actor_graph_player_stair(&room_runtime,&stair_input,1,
                player_action_work.stair_index,0,&player_floor_state,player_error,sizeof(player_error))) {
                fprintf(stderr,"Monitor stair entry required: %s\n",player_error);
                monitor_failure="bhCheckExmAtari original stair entry required";return monitor_source_sound_task_result(0);
            }
            staged_action_work=player_action_work;
            staged_player_state|=4u;
        }
        if (player_action_work.door_pending) {
            const RecvxDoorRequest door_request = {player_action_work.door_attributes,
                player_action_work.door_stage, player_action_work.door_room,
                player_action_work.door_position, player_action_work.door_type};
            monitor_apply_door_request(&door_request,&staged_action_work.status,&staged_player_state,1);
            if (merc_route.game.phase == RECVX_MERC_ACTIVE && !merc_route.failure)
                merc_door_index = event_runtime.etc_index;
            player_action_work.status=staged_action_work.status;
            fprintf(stderr, "Door request accepted: source=%d/%d/%d target=%u/%u/%u attr=0x%04x type=%u\n",
                (int)sys->stg_no, (int)sys->rom_no, (int)sys->pos_no,
                (unsigned)sys->door_stage, (unsigned)sys->door_room,
                (unsigned)sys->door_position, (unsigned)sys->door_attributes,
                (unsigned)sys->door_type);
            player_action_work.door_pending = 0;
        }
        if(player_knife_work.attack_flags || player_actor.mode[1])
            fprintf(stderr,"Monitor player knife frame: timer=%u pad=0x%08x mode=%u/%u/%u/%u motion=%u frame=%d add=%d "
                "hokan=%u/%d attack=0x%08x wax=%d/%d position=%.6f,%.6f,%.6f scope=production-cpu-publication\n",
                event_runtime.timer,input.pad_on,player_actor.mode[0],player_actor.mode[1],player_actor.mode[2],player_actor.mode[3],
                player_actor.motion_number,player_actor.frame,player_actor.motion_add,player_actor.interpolation_count,
                player_actor.interpolation_rate,player_knife_work.attack_flags,player_knife_work.angle_x,player_knife_work.target_x,
                room_runtime.player_state.position[0],room_runtime.player_state.position[1],room_runtime.player_state.position[2]);
        sys->pad_on=message_pad.on;sys->pad_ps=message_pad.press;sys->pad_old=message_pad.old;
        if(!(before_callback&0x20u) && (sys->cb_flg&0x20u)) {
            monitor_interaction_trace("message.examine", "bhCheckExmAtari", "activated", message_runtime.index, 0);
            fprintf(stderr,"Monitor examine message activated: record=%u index=%u state=0x%08x callback=0x%08x pad_press=0 scope=production\n",
                event_runtime.etc_index,message_runtime.index-1u,sys->state_flags,sys->cb_flg);
        }
        sys->player_flags = staged_action_work.flags;
        player_stflg = staged_action_work.status;
        if(before_turn_ticks || player_action_work.turn_ticks)
            fprintf(stderr,"Monitor player timed turn: timer=%u pad=0x%08x yaw=%d->%d target=%d ticks=%d->%d motion=%u frame=%d flags=0x%08x position=%.4f,%.4f,%.4f scope=cpu-publication\n",
                event_runtime.timer,sys->pad_on,before_yaw,room_runtime.player_state.angles[1],
                player_action_work.turn_target_y,before_turn_ticks,player_action_work.turn_ticks,
                player_actor.motion_number,player_actor.frame,sys->player_flags,
                room_runtime.player_state.position[0],room_runtime.player_state.position[1],room_runtime.player_state.position[2]);
        player_control_executed = 1;
        player_passes |= PLAYER_PASS_BASIC;
        if(!shoulder_enabled && push_forward)player_passes |= PLAYER_PASS_PUSH_FORWARD;
        if (!(before_callback & 0x10u) && (sys->cb_flg & 0x10u)) {
            axe_pickup=player_interaction_item_id==RECVX_AXE_TYPE;
            if(axe_pickup)player_interaction_item_id=8u;
            monitor_pickup_context("bhControlPlayer", "action-complete");
            fprintf(stderr,
                "Monitor pickup action completed: callback=0x%08x->0x%08x "
                "etc_index=%u player_item0=%s item0=%u item1=%u player_mode=%u/%u/%u/%u "
                "motion=%u frame=%d\n",
                before_callback, sys->cb_flg, event_runtime.etc_index,
                event_runtime.player_items ? "present" : "missing",
                room_runtime.item_count > 0 ? room_runtime.items[0].id : 0u,
                room_runtime.item_count > 1 ? room_runtime.items[1].id : 0u,
                player_actor.mode[0], player_actor.mode[1], player_actor.mode[2], player_actor.mode[3],
                player_actor.motion_number, player_actor.frame);
        }
        if (before_motion != player_actor.motion_number || before_mode2 != player_actor.mode[2] ||
            player_actor.interpolation_count > before_hokan) {
            fprintf(stderr, "Monitor player pose transition: motion=%u->%u mode2=%u->%u "
                "hokan=%u->%u rate=%d frame=%d owner=basic-frame\n",
                before_motion, player_actor.motion_number, before_mode2,
                (unsigned)player_actor.mode[2], before_hokan,
                player_actor.interpolation_count, player_actor.interpolation_rate, player_actor.frame);
            for (unsigned i = 0; i < 3; ++i) {
                const unsigned node = trace_nodes[i];
                if (node >= player_host->models[0].model.object_count) continue;
                const RecvxRoomObjectPose *pose = &player_host->models[0].pose[node];
                fprintf(stderr, "Monitor player transition node: node=%u before=%d,%d,%d "
                    "published=%d,%d,%d flags=0x%08x\n", node,
                    before_angles[i][0], before_angles[i][1], before_angles[i][2],
                    pose->angles[0], pose->angles[1], pose->angles[2],
                    player_host->models[0].work[node].flags);
            }
        }
        sys->state_flags=staged_player_state;
        /* bhCheckFloorP owns only these callback bits. Publish its record
         * index and callbacks after the enclosing basic frame succeeds. */
        player_floor_state = staged_floor_state;
        event_runtime.floor_index = (uint32_t)player_floor_state.floor_index;
        sys->cb_flg = (sys->cb_flg & ~0x08000200u) |
            (player_floor_state.callback_flags & 0x08000200u);
        if (player_weapons.initialized && monitor_player_lighter_equipped()) {
            const RecvxRoomObjectWork *body_work = player_host && player_host->models[0].work
                ? player_host->models[0].work : NULL;
            const RecvxRoomObjectWork *left_hand = player_weapons.hands[0].hand
                ? player_weapons.hands[0].hand->work : NULL;
            const RecvxRoomObjectWork *right_hand = player_weapons.hands[1].hand
                ? player_weapons.hands[1].hand->work : NULL;
            if (body_work && left_hand && right_hand) {
                recvx_system_frame_log("Monitor lighter hand pose: body6=%.3f,%.3f,%.3f "
                        "body7=%.3f,%.3f,%.3f body8=%.3f,%.3f,%.3f "
                        "body9=%.3f,%.3f,%.3f body13=%.3f,%.3f,%.3f left0=%.3f,%.3f,%.3f "
                        "right0=%.3f,%.3f,%.3f flags=0x%08x/0x%08x\n",
                        body_work[6].matrix[12], body_work[6].matrix[13], body_work[6].matrix[14],
                        body_work[7].matrix[12], body_work[7].matrix[13], body_work[7].matrix[14],
                        body_work[8].matrix[12], body_work[8].matrix[13], body_work[8].matrix[14],
                        body_work[9].matrix[12], body_work[9].matrix[13], body_work[9].matrix[14],
                        body_work[13].matrix[12], body_work[13].matrix[13], body_work[13].matrix[14],
                        left_hand[0].matrix[12], left_hand[0].matrix[13], left_hand[0].matrix[14],
                        right_hand[0].matrix[12], right_hand[0].matrix[13], right_hand[0].matrix[14],
                        left_hand[0].flags, right_hand[0].flags);
            }
        }
        recvx_system_frame_log("Monitor player basic frame: pad_on=0x%08x pad_old=0x%08x "
                "pad_dx=%d pad_ax=%d mode2=%u mode3=%u flags=0x%08x stflg=0x%08x motion=%u frame=%d hokan_count=%u hokan_rate=%d position=%.4f,%.4f,%.4f "
                "delta=%.4f,%.4f,%.4f angle_y=%d floor=%d push=%d "
                "local_pad=0x%08x classic_3d=%u push_walk=%d\n",
                sys->pad_on, sys->pad_old, sys->pad_dx, sys->pad_ax,
                (unsigned)player_actor.mode[2], (unsigned)player_actor.mode[3],
                player_action_work.flags, player_stflg,
                player_actor.motion_number, player_actor.frame,
                player_actor.interpolation_count, player_actor.interpolation_rate,
                room_runtime.player_state.position[0], room_runtime.player_state.position[1],
                room_runtime.player_state.position[2],
                room_runtime.player_state.position[0] - before_position[0],
                room_runtime.player_state.position[1] - before_position[1],
                room_runtime.player_state.position[2] - before_position[2],
                room_runtime.player_state.angles[1],
                player_actor.floor, player_push_count, input.pad_on,
                (unsigned)(staged_direction.generation!=0), input.push_walk);
        if (player_actor.mode[2] == 3u || player_actor.mode[2] == 6u) {
            const int frame = before_frame / 65536;
            const int run = player_actor.mode[2] == 6u;
            const int foot = frame == (run ? 8 : 10) ? 0 :
                             frame == (run ? 18 : 28) ? 1 : -1;
            if (foot >= 0 && feet_valid) {
                const unsigned node = foot ? 21u : 17u;
                const float *position = before_feet[foot];
                int floor_sound = -1;
                const int floor_result = recvx_player_floor_sound(
                    room_runtime.collision.records[2], room_runtime.collision.counts[2],
                    NULL, 0, before_status, before_floor,
                    position[0], position[2], &floor_sound);
                fprintf(stderr, "Monitor player footstep candidate: mode2=%u mode3=%u "
                    "motion=%u frame=%d foot=%d node=%u floor=%d position=%.6f,%.6f,%.6f "
                    "next_frame=%d floor_lookup=%d floor_sound=%d status=0x%08x "
                    "phase=pre-motion-snapshot scope=diagnostic playback=see-basic-frame-callback\n",
                    (unsigned)player_actor.mode[2], (unsigned)player_actor.mode[3],
                    player_actor.motion_number, frame, foot, node, before_floor,
                    position[0], position[1], position[2], player_actor.frame / 65536,
                    floor_result, floor_sound, before_status);
            }
        }
        if (player_actor.mode[2] == 6u)
            fprintf(stderr, "Monitor player run frame: mode2=%u mode3=%u motion=%u frame=%d "
                    "delta=%.4f,%.4f,%.4f angle_y=%d\n",
                    (unsigned)player_actor.mode[2], (unsigned)player_actor.mode[3],
                    player_actor.motion_number, player_actor.frame,
                    room_runtime.player_state.position[0] - before_position[0],
                    room_runtime.player_state.position[1] - before_position[1],
                    room_runtime.player_state.position[2] - before_position[2],
                    room_runtime.player_state.angles[1]);
    }
    /* One linked effect/light owner for every accepted player tail. A
     * frozen non-action slot did not sample the arm or resume the light. */
    if((player_passes&(PLAYER_PASS_BASIC|PLAYER_PASS_SCRIPT|PLAYER_PASS_STAIR|PLAYER_PASS_DEATH)) ||
       ((player_passes&PLAYER_PASS_NON_ACTION) && recvx_player_control_gate(sys->sp_flg,player_stflg))) {
        /* Source weapon ownership creates the linked effect once. */
        const int lighter_equipped = monitor_player_lighter_equipped();
        if (lighter_equipped) {
            if (room_runtime.light_count < 2u) {
                monitor_failure = "bhControlPlayer lighter light record required";
                return monitor_source_sound_task_result(0);
            }
            if (!monitor_player_lighter_slot(player_lighter_effect_slot)) {
                /* Reuse the linked effect if the pool was restored. */
                int slot = 0;
                while (slot < RECVX_EFFECT_INSTANCE_CAPACITY && !monitor_player_lighter_slot(slot))
                    ++slot;
                if (slot == RECVX_EFFECT_INSTANCE_CAPACITY) {
                    const float offset[3] = {1.01f, 0.0f, -0.67f};
                    slot = recvx_effect_set_lighter(&effect_instances, offset);
                    if (slot < 0) {
                        monitor_failure = "bhSetEffectTb lighter allocation required";
                        return monitor_source_sound_task_result(0);
                    }
                    fprintf(stderr, "Monitor lighter effect allocated: slot=%d link=player/node9\n", slot);
                }
                player_lighter_effect_slot = slot;
            }
        }
        if (monitor_publish_player_lighter()) {
            monitor_failure = "bhControlPlayer lighter flag owner required";
            return monitor_source_sound_task_result(0);
        }
        if (lighter_equipped) {
            RecvxRoomLightView *light = &room_runtime.lights[1];
            if (!player_lighter_light_installed) {
                if (!player_lighter_saved_light_valid) {
                    player_lighter_saved_light = *light;
                    player_lighter_saved_light_valid = 1;
                }
                if(recvx_room_lighter_light_install(light)) {
                    monitor_failure="bhSetLightTab lighter scalar owner required";
                    return monitor_source_sound_task_result(0);
                }
                player_lighter_light_installed = 1;
                fprintf(stderr, "Monitor lighter light installed: slot=1 type=4 link=player/node9 "
                    "rgb=3.16,2.06,0.7 range=8/400 scope=source-owner pixel_acceptance=pending\n");
            } else if (!(light->flags & 2u)) {
                light->flags |= 2u;
                light->link_flags = 1; light->link_number = 0; light->link_object = 9;
            }
        } else {
            if (room_runtime.light_count > 1u && player_lighter_saved_light_valid) {
                room_runtime.lights[1] = player_lighter_saved_light;
                fprintf(stderr, "Monitor lighter light restored: slot=1 owner=room scope=source-owner\n");
            }
            player_lighter_light_installed = 0;
            memset(&player_lighter_saved_light, 0, sizeof(player_lighter_saved_light));
            player_lighter_saved_light_valid = 0;
        }
    }
#ifndef RECVX_DISTRIBUTION
    if (profile_enabled) profile_player = clock();
#endif
    if((sys->sp_flg&8u) || (sys->effect_flags&1u)) {
        if(effect_materialization_revision==UINT64_MAX) {
            monitor_failure="effect materialization revision exhausted";return monitor_source_sound_task_result(0);
        }
        ++effect_materialization_revision; /* Not rolled back by source image. */
        game_effect_prefix=1u; /* No rollback of reached controller writes/RNG. */
#ifndef RECVX_DISTRIBUTION
        if(profile_enabled) effect_profile_marks[0]=clock();
#endif
        if (room_runtime.actor_graph_owner) {
            const float direction[3] = {cam.vx, cam.vy, cam.vz};
            char fire_error[192] = {0};
            RecvxActorGraphFrameInput effect_input;
            if (!monitor_actor_graph_input(&effect_input)) return monitor_source_sound_task_result(0);
            if (recvx_room_actor_graph_fire_tick(&room_runtime, room_actor_graph_active,
                    &effect_instances, sys->sp_flg, &sys->effect_flags, sys->pt_flg,
                    direction, &sys->random_state, &effect_input, fire_error, sizeof(fire_error))) {
                fprintf(stderr, "Monitor linked fire update required: %s\n", fire_error);
                monitor_failure = "linked fire source effect update required";
                return monitor_source_sound_task_result(0);
            }
            sys->player_flags=player_action_work.flags;
            sys->player_status_flags=player_stflg;
            sys->player_flags2=player_actor.flags2;
        }
#ifndef RECVX_DISTRIBUTION
        if(profile_enabled) effect_profile_marks[1]=clock();
#endif
        if (!weather_state) weather_state=recvx_weather_create();
        /* Read-only source eye/direction at the existing weather task point.
         * Authored camera publication timing remains a separate boundary. */
        RecvxRoomCameraView weather_camera;
        if(recvx_camera_project_output(&room_runtime.camera,&weather_camera)) {
            monitor_failure="weather camera projection required";return monitor_source_sound_task_result(0);
        }
        float weather_position[3],weather_direction[3];
        const float weather_offset[3]={cam.ofx,cam.ofy,cam.ofz};
        if(recvx_camera_world_snapshot(&room_runtime.camera,weather_offset,weather_position,weather_direction)) {
            monitor_failure="weather camera world snapshot required";return monitor_source_sound_task_result(0);
        }
        if (!weather_state || recvx_weather_tick(weather_state,&effect_instances,
                recvx_monitor_room_generation(),sys->sp_flg,sys->effect_flags,&sys->wind,&sys->random_state,
                weather_position,weather_direction,&room_runtime.collision)) {
            monitor_failure="bhEff100/101/102/106/107/219 weather source owner required";return monitor_source_sound_task_result(0);
        }
        if(recvx_effect_screen_tick(&screen_effects,&effect_instances,recvx_monitor_room_generation(),
            &sys->gm_flg,sys->cb_flg,sys->effect_flags,cam.flg,monitor_screen_aspect,NULL)) {
            monitor_failure="screen render-target effect source owner invalid";return monitor_source_sound_task_result(0);
        }
#ifndef RECVX_DISTRIBUTION
        if(profile_enabled) effect_profile_marks[2]=clock();
#endif
        const RecvxEffectMirrorOwner mirror_owner={(unsigned char)sys->stg_no,&sys->mirror_plane,&sys->state_flags};
        if (recvx_effect_tick_room_animated_owned(&effect_instances,recvx_monitor_room_generation(),sys->sp_flg,
                sys->effect_flags, &sys->random_state, monitor_effect_2d_gidx, NULL, &sys->effect_textures,
                &sys->thunder,monitor_thunder_background,&game_sound_context,monitor_effect_parent,NULL,monitor_particle_fields,NULL,&mirror_owner)) {
            monitor_failure = "room animated effect update required";
            return monitor_source_sound_task_result(0);
        }
#ifndef RECVX_DISTRIBUTION
        if(profile_enabled) effect_profile_marks[3]=clock();
#endif
        if (recvx_effect_tick_footsteps(&effect_instances)) {
            monitor_failure = "bhControlEffect footstep handler required";
            return monitor_source_sound_task_result(0);
        }
#ifndef RECVX_DISTRIBUTION
        if(profile_enabled) effect_profile_marks[4]=clock();
#endif
        if (!weapon_fire_state) weapon_fire_state=recvx_weapon_fire_create();
        if (!weapon_fire_state || recvx_weapon_fire_tick(weapon_fire_state,&effect_instances,
                &room_runtime,recvx_monitor_room_generation(),sys->sp_flg,sys->effect_flags,
                &sys->random_state,event_runtime.player_work,event_runtime.player_work_count,player_host,
                sys->state_flags,sys->gm_flg,sys->cb_flg,sys->stg_no,sys->rom_no,weather_direction,
                &sys->ef_slow,monitor_casing_sound,monitor_player_weapon_sound,
                monitor_player_hand_action_node_flags,&game_sound_context)) {
            monitor_attack_context(sys->pad_on,sys->pad_old,sys->pad_ps,player_action_work.weapon_number);
            fprintf(stderr,"Native boundary failure: boundary=weapon.effect.owner caller=recvx_monitor_game_tick reason=%s "
                "room=%d/%d frame=%d tick=%u task=%d script_pc=0x%x generation=%llu\n",
                weapon_fire_state?"weapon-fire-tick":"weapon-fire-create",
                sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,
                event_runtime.pc,(unsigned long long)room_resource_generation);
            monitor_failure = "bhSetGunFire weapon effect owner required";
            return monitor_source_sound_task_result(0);
        }
#ifndef RECVX_DISTRIBUTION
        if(profile_enabled) effect_profile_marks[5]=clock();
#endif
        for(unsigned slot=0;slot<RECVX_EFFECT_INSTANCE_CAPACITY;++slot) {
            RecvxEffectInstance *instance=&effect_instances.instances[slot];
            if(!gun_sparks.slots[slot].active || !(instance->flags&1u) ||
               (instance->status_flags&0x1000000u))continue;
            /* bhEff102/rain and this bhEff308 consumer share SYS wind. */
            if(recvx_gun_spark_tick(&gun_sparks.slots[slot],
                instance,&sys->random_state,sys->wind.strength,sys->wind.angle)) {
                monitor_attack_context(sys->pad_on,sys->pad_old,sys->pad_ps,player_action_work.weapon_number);
                fprintf(stderr,"Native boundary failure: boundary=weapon.effect.spark caller=bhEff308 "
                    "room=%d/%d frame=%d tick=%u task=%d script_pc=0x%x generation=%llu slot=%u id=%u flags=0x%x\n",
                    sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,
                    event_runtime.pc,(unsigned long long)room_resource_generation,slot,
                    (unsigned)instance->id,(unsigned)instance->flags);
                monitor_failure="bhEff308 particle/wind owner required";return monitor_source_sound_task_result(0);
            }
            fprintf(stderr,"Monitor spark tick: slot=%u particles=%u active=%u seed=0x%08x phase=Effect GPU=pending\n",
                slot,gun_sparks.slots[slot].draw_count,gun_sparks.slots[slot].active,sys->random_state);
            if(!gun_sparks.slots[slot].active)
                fprintf(stderr,"Monitor spark retired: slot=%u reuse=available\n",slot);
        }
    }
    /* Original bhControlObjItm resets all stored counts before object0.
     * WAITING resumes below this scope, retaining its accepted list prefix. */
    if((sys->sp_flg&4u) && recvx_room_object_list_begin(&room_runtime,room_resource_generation)) {
        room_object_prefix_failed=1;
        monitor_failure="object stored-list generation required";
        return monitor_source_sound_task_result(0);
    }
    /* Original object indices0/1 precede object4 and run even when Player
     * control did not run; no pair pose update remains at the Player tail. */
    if (recvx_player_weapon_control_listed(&player_weapons, &room_runtime, sys->sp_flg,
            player_action_work.flags, player_stflg, player_actor.mode[0], player_actor.mode[1],
            monitor_player_profile(),
            event_runtime.player_sleep_count ? *event_runtime.player_sleep_count : 0,
            monitor_player_weapon_action_effect, NULL, monitor_equipment_enqueue, NULL, error, sizeof(error))) {
        monitor_failure="bhControlObjItm equipment hands source owner required";
        fprintf(stderr,"Monitor equipment hands source rejected: room=%u/%u/%u generation=%llu "
            "tick=%u event_tick=%u partial_writes=retained replay=refused reason=%s\n",
            (unsigned char)sys->stg_no,(unsigned char)sys->rom_no,(unsigned char)sys->pos_no,
            (unsigned long long)recvx_monitor_room_generation(),(unsigned)sys->eor_ct,
            event_runtime.timer,error[0]?error:"required source dependency");
        return monitor_source_sound_task_result(0);
    }
    if ((sys->sp_flg & 4u) && player_host && room_runtime.player_placement.valid &&
        (player_hair.installed || (player_hair.flags & 0x80u))) {
        /* Scalar borrow only here. The tick reads parent status before sleep/
         * active gates and borrows hierarchy only after the backup prefix. */
        /* bhCalcHair reads model4's previous O_WORK before this tail writes it. */
        const RecvxPlayerModel *hair_model = player_hair.installed ? &player_host->models[4] : NULL;
        const float *previous_root = hair_model && hair_model->work && hair_model->model.object_count ?
            hair_model->work[0].matrix : NULL;
        const int hair_result = recvx_player_hair_object_tick_listed(player_host, &room_runtime, room_runtime.player_state.angles,
                previous_root, sys->sp_flg, player_action_work.flags, player_stflg, &player_actor.flags2,
                event_runtime.player_sleep_count ? (unsigned)*event_runtime.player_sleep_count : 0u,
                &player_hair, player_actor.mode[0], player_actor.mode[1], monitor_player_profile(),
                monitor_player_weapon_action_effect, NULL, sys->pletcp, 32768u,
                bhGetFreeMemory, monitor_equipment_enqueue, NULL, error, sizeof(error));
        const int hair_entered = (sys->sp_flg & 4u) && (player_hair.flags & 1u) &&
            (!(player_hair.status_flags & 0x1000000u) ||
             (event_runtime.player_sleep_count && *event_runtime.player_sleep_count));
        const int hair_model_result = !hair_result && hair_entered ?
            recvx_player_hair_model(player_host, &player_hair, error, sizeof(error)) : 0;
        if (hair_result || hair_model_result) {
            room_object_prefix_failed = 1; /* No second hair tick after a partial failure. */
            monitor_failure = "bhObjClpn player hair update required";
            fprintf(stderr, "Monitor player hair rejected: %s\n", error);
            return monitor_source_sound_task_result(0);
        }
    }
    item_box_player_gate=player_gate;
    item_box_player_control_executed=player_control_executed;
    item_box_player_passes=player_passes;
    }
    /* Adopted ordinary controllers and alpha/model complete per index.
     * A type100 wait retains this cursor and skips all prior Game prefixes.
     * Complete source lists/link/ActionWeapon/wall remain separate boundaries. */
    if(sys->sp_flg&4u) {
        const int sleep_count=event_runtime.player_sleep_count?*event_runtime.player_sleep_count:0;
        if(!resumed_game) {
            object_control_count=(sys->cb_flg&0x40000000u) && room_runtime.object_count>4u ?
                4u:room_runtime.object_count;
            object_control_index=object_control_count<4u?object_control_count:4u;
            if(item_box_invocation_serial==UINT64_MAX) {
                room_object_prefix_failed=1;
                monitor_failure="Game object invocation serial exhausted";
                return monitor_source_sound_task_result(0);
            }
            ++item_box_invocation_serial;
            /* hands0/1 and hair2 already completed alpha on their session
             * material owners. Reserved room slots are not equipment aliases. */
        }
        if(object_control_count>room_runtime.object_count ||
           object_control_count>RECVX_ROOM_RUNTIME_MAX_OBJECTS ||
           (object_control_index<4u && object_control_index!=object_control_count) ||
           object_control_index>object_control_count ||
           (resumed_game && item_box_resume.object_index!=object_control_index)) {
            room_object_prefix_failed=1;
            monitor_failure="Game ordinary object cursor identity required";
            return monitor_source_sound_task_result(0);
        }
        for(;object_control_index<object_control_count;++object_control_index) {
            const unsigned index=object_control_index;
            unsigned type=0;
            int entered=1;
            /* A resumed type100 already passed the entry gate/backup. Later
             * indices still read their own current parent before dispatch. */
            int result=item_box_resume.active ? 0 : recvx_room_object_entry_gate(
                &room_runtime,index,sleep_count,&entered,error,sizeof(error));
            if(result) {
                room_object_prefix_failed=1;
                monitor_failure="object entry parent status owner required";
                return monitor_source_sound_task_result(0);
            }
            if(!entered)continue;
            result=recvx_room_object_control_type(&room_runtime,index,&type);
            if(result) {
                room_object_prefix_failed=1;
                monitor_failure="object live controller type owner required";
                return monitor_source_sound_task_result(0);
            }
            /* bhControlObjItm dispatches id>=1200 through bhJumpObject2
             * before reading type for the ordinary table. */
            if(room_runtime.objects[index].id>=1200u) {
                RecvxActorGraphFrameInput input;
                result=monitor_actor_graph_input(&input)?RECVX_ROOM_OK:RECVX_ROOM_REQUIRED;
                if(!result)result=recvx_room_actor_graph_live_object_index(&room_runtime,&input,index,
                    (unsigned)sleep_count,0,error,sizeof(error));
            } else if(type==100u || type==1u || type==8u || type==12u) {
                RecvxActorGraphFrameInput input;
                if(!monitor_actor_graph_input(&input)) {
                    room_object_prefix_failed=1;
                    return monitor_source_sound_task_result(0);
                }
                if(type==100u) {
                    result=recvx_room_actor_graph_item_box_index_resume(&room_runtime,&input,&sys->cb_flg,
                        (unsigned)sleep_count,&item_box_resume,item_box_invocation_serial,
                        sys->loop_now,sys->loop_ct,monitor_item_box_sound_reached,&item_box_resume,
                        index,error,sizeof(error));
                    if(result==RECVX_ROOM_ACTOR_WAITING)return RECVX_MONITOR_WAITING;
                    sys->player_flags=player_action_work.flags;sys->player_status_flags=player_stflg;
                } else {
                    result=recvx_room_actor_graph_box_index(&room_runtime,&input,0u,
                        (unsigned)sleep_count,index,error,sizeof(error));
                }
            } else if(type==9u) {
                RecvxActorGraphFrameInput input;
                result=monitor_actor_graph_input(&input)?RECVX_ROOM_OK:RECVX_ROOM_REQUIRED;
                if(!result)result=recvx_room_actor_graph_path_object_index(&room_runtime,&input,
                    index,(unsigned)sleep_count,error,sizeof(error));
            } else if(type==6u) {
                RecvxActorGraphFrameInput input;
                result=monitor_actor_graph_input(&input)?RECVX_ROOM_OK:RECVX_ROOM_REQUIRED;
                if(!result)result=recvx_room_actor_graph_live_object_index(&room_runtime,&input,index,
                    (unsigned)sleep_count,1,error,sizeof(error));
                float eye[3]={0};
                const float offset[3]={cam.ofx,cam.ofy,cam.ofz};
                if(!result)result=recvx_camera_world_snapshot(&room_runtime.camera,offset,eye,NULL);
                if(!result)result=recvx_room_spotlight_controller_index(&room_runtime,0u,
                    sleep_count,eye,index);
            } else {
                /* Original dummy entries still run backup. Unadopted real
                 * handlers reject at dispatch, never silently skip to tail. */
                RecvxActorGraphFrameInput input;
                result=monitor_actor_graph_input(&input)?RECVX_ROOM_OK:RECVX_ROOM_REQUIRED;
                if(!result && type==7u && (player_passes&PLAYER_PASS_PUSH_FORWARD) && input.game_mode<3u &&
                   player_actor.mode[0]==1u && !player_actor.mode[1]) {
                    /* Classic 3D uses the spare axes. SYS deliberately kept
                     * the physical Pad, including on item-box resumption. */
                    input.run_push=1;
                    if(classic_direction.generation && classic_direction.generation==room_resource_generation &&
                       classic_direction.forward)
                        input.pad_on|=1u;
                }
                if(!result)result=recvx_room_actor_graph_live_object_index(&room_runtime,&input,index,
                    (unsigned)sleep_count,0,error,sizeof(error));
            }
            const char *object_step="control";
            if(!result) {
                object_step="enqueue";
                result=recvx_room_object_list_enqueue(&room_runtime,index,sys->pt_flg,error,sizeof(error));
            }
            /* Original wall check follows enqueue, before alpha/model. The
             * enemy-only collision host cannot accept ordinary O_WRK yet. */
            if(!result && (room_runtime.object_state[index].flags&0x10000u)) {
                object_step="wall";
                snprintf(error,sizeof(error),"object.wall.source-work-owner required after stored enqueue");
                result=RECVX_ROOM_REQUIRED;
            }
            if(!result) {
                object_step="tail";
                result=recvx_room_tick_object_tail_entered(&room_runtime,index,error,sizeof(error));
            }
            if(result) {
                room_object_prefix_failed=1;
                monitor_failure="bhControlObjItm ordered controller/model required";
                fprintf(stderr,"Native boundary failure: boundary=object.ordered caller=bhControlObjItm "
                    "reason=%s object=%u id=%u type=%u generation=%llu result=%d\n",object_step,
                    index,(unsigned)room_runtime.objects[index].id,type,
                    (unsigned long long)room_resource_generation,result);
                fprintf(stderr,"Monitor ordered object rejected: index=%u type=%u generation=%llu "
                    "prefix=retained replay=refused reason=%s\n",index,type,
                    (unsigned long long)room_resource_generation,error[0]?error:"required source dependency");
                return monitor_source_sound_task_result(0);
            }
        }
    }
    /* Each original item completes backup -> pulse/RNG -> alpha -> model
     * before the next item. Object subpasses above no longer visit items. */
    if ((sys->sp_flg & 4u) && !(sys->cb_flg & 0x40000000u) &&
        recvx_room_actor_graph_items_ordered(&room_runtime,&sys->random_state,error,sizeof(error))) {
        room_item_prefix_failed = 1;
        monitor_failure = "bhControlObjItm ordered item source owner required";
        fprintf(stderr,"Monitor item source rejected: room=%u/%u/%u generation=%llu "
            "tick=%u event_tick=%u source_prefix=retained replay=refused reason=%s\n",
            (unsigned char)sys->stg_no,(unsigned char)sys->rom_no,(unsigned char)sys->pos_no,
            (unsigned long long)recvx_monitor_room_generation(),(unsigned)sys->eor_ct,
            event_runtime.timer,error[0]?error:"required source dependency");
        return monitor_source_sound_task_result(0);
    }
#ifndef RECVX_DISTRIBUTION
    if (profile_enabled) profile_effects = clock();
#endif
    if (!sys->stg_no && !sys->rom_no && room_runtime.effects_bound &&
        room_runtime.effect_count > 3u && ((sys->sp_flg & 8u) || (sys->effect_flags & 1u))) {
        const int slot = room_runtime.effects[3].slot;
        RecvxRoomObjectDrawContext context = {0};
        RecvxRoomLinkedObjectDraw draw = {0};
        RecvxRoomObjectWork work[256] = {0};
        if (slot < 0 || slot >= RECVX_EFFECT_INSTANCE_CAPACITY) {
            monitor_failure = "room lighter object owner required"; return monitor_source_sound_task_result(0);
        }
        RecvxEffectInstance *flame = &effect_instances.instances[slot];
        if (flame->id != 9u || flame->type != 1u || flame->link_kind != 3u ||
            flame->link_index != 6u || flame->link_node != 2u) {
            monitor_failure = "room lighter effect identity required"; return monitor_source_sound_task_result(0);
        }
        const float *matrix = NULL;
        uint32_t parent_flags = 0;
        if ((flame->flags & 1u) && !(flame->status_flags & 0x1000000u) &&
            (flame->flags & 0x80u)) {
            if (room_runtime.object_count <= 6u || !monitor_source_object_draw_context(&context)) {
                monitor_failure = "room lighter parent required"; return monitor_source_sound_task_result(0);
            }
            parent_flags = room_runtime.object_state[6].flags;
            if (parent_flags & 1u) {
                const RecvxRoomEntityView *object = &room_runtime.objects[6];
                if (object->model_object_count > 256u || object->model_object_count <= 2u ||
                    recvx_room_prepare_linked_object_draw(&room_runtime,6,&context,&draw,error,sizeof(error)) ||
                    !draw.visible ||
                    recvx_room_calc_tree(object->pose,object->model_object_count,work,
                        draw.state.matrix,error,sizeof(error))) {
                    monitor_failure = "room lighter linked update required"; return monitor_source_sound_task_result(0);
                }
                matrix = work[2].matrix;
            }
        }
        if (recvx_effect_room_lighter_frame(flame,matrix,parent_flags,sys->sp_flg,sys->effect_flags)) {
            monitor_failure = "room lighter frame required"; return monitor_source_sound_task_result(0);
        }
        if (room_runtime.event_camera_active &&
            room_runtime.event_camera_controller.camera_number == 33u) {
            fprintf(stderr, "Monitor flame link diagnostic: camera=%u key=%u object6_flags=0x%08x "
                "node2_matrix=%.4f,%.4f,%.4f effect_position=%.4f,%.4f,%.4f "
                "offset=%.4f,%.4f,%.4f camera_position=%.4f,%.4f,%.4f camera_angles=%d,%d,%d\n",
                room_runtime.event_camera_controller.camera_number,
                room_runtime.event_camera_controller.keyframe_number, parent_flags,
                matrix ? matrix[12] : 0.0f, matrix ? matrix[13] : 0.0f, matrix ? matrix[14] : 0.0f,
                flame->position[0], flame->position[1], flame->position[2],
                flame->link_offset[0], flame->link_offset[1], flame->link_offset[2],
                room_runtime.camera.px, room_runtime.camera.py, room_runtime.camera.pz,
                room_runtime.camera.ax, room_runtime.camera.ay, room_runtime.camera.az);
        }
        if (flame->draw_enabled)
            fprintf(stderr,"Monitor room lighter frame: record=3 slot=%d object=6 node=2 type=1 uv=%u position=%.4f,%.4f,%.4f gpu=pending\n",
                slot,flame->animation_index,flame->position[0],flame->position[1],flame->position[2]);
    }
    if (player_lighter_effect_slot >= 0 && ((sys->sp_flg & 8u) || (sys->effect_flags & 1u))) {
        /* Effect control can resume independently of the player slot. Let
         * bhEff009 retire the flame even after a late reaction writeback. */
        const uint32_t lighter_player_flags = monitor_player_lighter_flags(sys->player_flags);
        if (!player_host || !player_host->model_count || !player_host->models[0].work ||
            player_host->models[0].model.object_count <= 9u) {
            monitor_failure = "bhControlEffect lighter linked update required";
            return monitor_source_sound_task_result(0);
        }
        RecvxEffectInstance *flame=&effect_instances.instances[player_lighter_effect_slot];
        const RecvxPlayerModel *body=&player_host->models[0];
        const float *matrix=body->work[9].matrix;
        float wrist[16];
        if(player_host->appearance_data && (lighter_player_flags&1u) &&
            (flame->flags&1u) && !(flame->status_flags&0x1000000u)) {
            if(recvx_player_appearance_joint(player_host,body->work,body->model.object_count,9u,wrist)) {
                monitor_failure = "bhControlEffect lighter appearance joint invalid";
                return monitor_source_sound_task_result(0);
            }
            matrix=wrist;
        }
        if (recvx_effect_lighter_tick(flame,
                matrix, sys->sp_flg, sys->effect_flags, lighter_player_flags, player_stflg,
                room_runtime.player_state.model_flags, sys->pt_flg)) {
            monitor_failure = "bhControlEffect lighter linked update required";
            return monitor_source_sound_task_result(0);
        }
        const RecvxEffectInstance *effect = &effect_instances.instances[player_lighter_effect_slot];
        recvx_system_frame_log("Monitor lighter effect frame: slot=%d flags=0x%08x draw=%u uv_frame=%u position=%.4f,%.4f,%.4f gpu=pending\n",
            player_lighter_effect_slot, effect->flags, effect->draw_enabled, effect->animation_index,
            effect->position[0], effect->position[1], effect->position[2]);
        if (!(effect->flags & 3u)) {
            fprintf(stderr, "Monitor lighter effect retired: slot=%d weapon=%u generation=%llu frame=%d\n",
                player_lighter_effect_slot, (unsigned)(uint8_t)player_weapon,
                (unsigned long long)room_resource_generation, sys->eor_ct);
            player_lighter_effect_slot = -1;
        }
    }
    const float *eye_joint = player_host && player_host->model_count &&
        player_host->models[0].work && player_host->models[0].model.object_count > 5u ?
        player_host->models[0].work[5].matrix : NULL;
    if ((sys->gm_flg & 0x40u) && (sys->sp_flg & 0x40u) && !(sys->state_flags & 1u) &&
        recvx_camera_scope_update(player_actor.mode[0],player_actor.mode[1],
            player_knife_work.angle_x,room_runtime.player_state.angles[1],eye_joint)) {
        monitor_failure="bhSetPlEyeCamera player joint owner required";
        fprintf(stderr,"Native boundary failure: boundary=camera.scope.update caller=bhSetPlEyeCamera "
            "room=%d/%d generation=%llu frame=%d tick=%u reason=player-joint5-owner\n",
            sys->stg_no,sys->rom_no,(unsigned long long)room_resource_generation,sys->eor_ct,event_runtime.timer);
        return monitor_source_sound_task_result(0);
    }
    if(!(player_passes&PLAYER_PASS_BASIC)) {
        classic_direction.generation=0;
        pending_reload_weapon=0;
        rifle_toggle_pending=0;
    }
    RecvxRoomCameraView frame_camera={0};
    char camera_view_error[192]={0};
    if (shoulder_enabled) {
        const ShoulderCameraMode mode=shoulder_camera_mode();
        const int reaction=shoulder_damage_motion();
        /* A script can give the Pad back after the basic pass has been
         * scheduled. Publish a fresh room-local boom on that same frame. */
        const int returned=mode==SHOULDER_FOLLOW && player_gate &&
            player_actor.mode[0]==1u && player_gameplay_input_active() && !recvx_monitor_scope_active();
        if (mode==SHOULDER_OFF || (player_passes&PLAYER_PASS_DEATH) ||
            (!reaction && !returned && (player_passes&PLAYER_PASS_SCRIPT) && !(mode==SHOULDER_HOLD && shoulder_item_transition())) ||
            (!reaction && !player_gate && mode!=SHOULDER_HOLD))
            shoulder_retire();
        else if(mode==SHOULDER_FOLLOW && (reaction || returned) &&
                (!(player_passes&(PLAYER_PASS_BASIC|PLAYER_PASS_STAIR)) ||
                 (!shoulder_live(&shoulder_view) && !recvx_monitor_scope_active() &&
                  !(player_actor.mode[0]==1u && player_actor.mode[1]==1u && player_actor.mode[2]==71u && !rifle_without_scope())))) {
            if(shoulder_stair_tick(camera_view_error,sizeof(camera_view_error))) {
                monitor_failure="camera shoulder reaction follow required";
                return monitor_source_sound_task_result(0);
            }
        }
        else if (mode==SHOULDER_HOLD)
            recvx_monitor_release_shoulder_input();
    }
    const RecvxRoomCameraView *shoulder_pose_view=shoulder_enabled && shoulder_live(&shoulder_view) ?
        &shoulder_view.pose : NULL;
    if (recvx_camera_control_view_pose(&room_runtime,shoulder_pose_view,&frame_camera,
            camera_view_error,sizeof(camera_view_error))) {
        monitor_failure="bhControlCamera draw view publication required";
        fprintf(stderr,"Monitor camera view rejected: boundary=camera.draw-view.publication caller=bhControlCamera "
            "room=%u/%u/%u generation=%llu frame=%d tick=%u result=required reason=%s source_writes=retained\n",
            (unsigned char)sys->stg_no,(unsigned char)sys->rom_no,(unsigned char)sys->rcase,
            (unsigned long long)room_resource_generation,sys->eor_ct,event_runtime.timer,
            camera_view_error[0]?camera_view_error:"source camera producer rejected");
        return monitor_source_sound_task_result(0);
    }
    if (monitor_control_light(&frame_camera, &light_frame, 0, shoulder_pose_view!=NULL))
        return monitor_source_sound_task_result(0);
    RecvxMonitorDrawViewContext frame_context={0};
    RecvxMonitorFullHeatSnapshot full_heat_candidate={0};
    if (!monitor_draw_view_reserve_serial(&frame_context.view_serial)) {
        monitor_failure="Game draw view serial exhausted";
        fprintf(stderr,"Monitor draw view rejected: boundary=game.view-context.serial caller=bhSysCallGame "
            "room=%u/%u/%u generation=%llu frame=%d reason=serial-exhausted\n",
            (unsigned char)sys->stg_no,(unsigned char)sys->rom_no,(unsigned char)sys->rcase,
            (unsigned long long)room_resource_generation,sys->eor_ct);
        return monitor_source_sound_task_result(0);
    }
    frame_context.generation=room_resource_generation;
    frame_context.stage=(unsigned char)sys->stg_no;
    frame_context.room=(unsigned char)sys->rom_no;
    frame_context.room_case=(unsigned char)sys->rcase;
    frame_context.frame=sys->eor_ct;
    frame_context.game_frame=sys->gfrm_ct;
    frame_context.event_tick=event_runtime.timer;
    frame_context.task=event_runtime.task;
    frame_context.script_pc=event_runtime.pc;
    frame_context.event_camera_active=(uint8_t)(room_runtime.event_camera_active!=0);
    // 首次设置和固定镜头直接使用 CAM_WORK。插值和暂停镜头保留实际输出姿态的键。
    const RecvxRoomEventCameraController *controller=&room_runtime.event_camera_controller;
    frame_context.event_camera_number=!frame_context.event_camera_active ? UINT32_MAX :
        controller->active ? controller->pose_camera : (uint32_t)cam.evc_no;
    frame_context.event_camera_key=!frame_context.event_camera_active ? UINT32_MAX :
        controller->active ? controller->pose_key : (uint32_t)cam.keyf_no;
    frame_context.camera=frame_camera;
    const unsigned mode_item=player_fire_mode_item(player_action_work.weapon_number);
    if(mode_item && (shoulder_pose_view || fire_mode_notice) && player_gameplay_input_active() &&
       !frame_context.event_camera_active && player_hp>0 && player_actor.mode[0]==1u &&
       !(player_passes&PLAYER_PASS_SCRIPT)) {
        frame_context.fire_mode_count=(uint8_t)(fire_mode_single(mode_item) ? 1u : 3u);
        frame_context.fire_mode_bolts=(uint8_t)(mode_item==7u);
    }
    if (shoulder_pose_view) {
        shoulder_hud(&frame_context);
        if (player_host && player_host->model_count && player_host->models[0].work) {
            const RecvxPlayerModel *body=&player_host->models[0];
            static const unsigned joints[4]={3u,4u,7u,11u};
            float joint_matrix[16],sy,cy;
            recvx_player_sincos(room_runtime.player_state.angles[1],&sy,&cy);
            frame_context.chest_forward[0]=-sy;
            frame_context.chest_forward[2]=-cy;
            frame_context.chest_appearance=recvx_monitor_live_appearance();
            frame_context.chest_valid=1;
            for (unsigned j=0;j<4u;++j) {
                if (recvx_player_appearance_joint(player_host,body->work,body->model.object_count,joints[j],joint_matrix)) {
                    frame_context.chest_valid=0;
                    break;
                }
                memcpy(frame_context.chest_joints[j],joint_matrix+12,3u*sizeof(float));
            }
        }
    }
    frame_context.light=light_frame;
    frame_context.movie_fog=movie_fog;
    frame_context.fog=room_runtime.published_fog;
    frame_context.background_color=movie_background;
    frame_context.background_valid=(uint8_t)(movie_background_valid!=0);
    frame_context.screen_width=_nj_screen_.w;
    frame_context.screen_height=_nj_screen_.h;
    frame_context.aspect[0]=fNaViwAspectW;
    frame_context.aspect[1]=fNaViwAspectH;
    frame_context.offset[0]=fNaViwOffsetX;
    frame_context.offset[1]=fNaViwOffsetY;
    frame_context.depth_coefficients[0]=Ps2_zbuff_a;
    frame_context.depth_coefficients[1]=Ps2_zbuff_b;
    frame_context.heat_enabled=(uint8_t)((sys->gm_flg&0x100u) != 0 &&
        screen_effects.generation==room_resource_generation);
    frame_context.player_sleep_count=player_sleep_tail;
    frame_context.part_flags=sys->pt_flg;
    monitor_sample_enemy_health(&frame_context,player_gameplay_input_active() &&
        !frame_context.event_camera_active && player_hp>0 && !(player_passes&PLAYER_PASS_SCRIPT));
    // 主角与挂件共用当前视图的状态，避免读到后续事件任务刚写入的显隐位。
    frame_context.player_draw_status=player_stflg;
    frame_context.player_draw_model_flags=room_runtime.player_state.model_flags;
    frame_context.game_flags=sys->gm_flg;
    frame_context.special_flags=sys->sp_flg;
    frame_context.state_flags=sys->state_flags;
    frame_context.mirror_plane=sys->mirror_plane;
    frame_context.loop_now=sys->loop_now;frame_context.loop_count=sys->loop_ct;
    /* Full/mirror and Albinoid object-relative order retain their existing
     * special-scope path. Do not claim ordinary packets close those owners. */
    frame_context.effect_prepare_scope=!(sys->gm_flg&0x300u) &&
        !(((unsigned char)sys->stg_no==7u && (unsigned char)sys->rom_no==10u) ||
          ((unsigned char)sys->stg_no==3u && (unsigned char)sys->rom_no==6u));
    frame_context.camera_flags=cam.flg;
    frame_context.cut=frame_camera.cut_index;
    const int paired_fog=monitor_pair_draw_fog(&frame_context);
    const int shoulder_fog=paired_fog<0 ? 0 : monitor_shoulder_draw_fog(&frame_context);
    if(paired_fog<0 || shoulder_fog<0) {
        monitor_failure="camera draw fog generation required";
        return monitor_source_sound_task_result(0);
    }
    /* bhMainSequence reaches full independently of bhAllDrawModel's pt10.
     * This freezes only the bounded full main final-loop invocation. */
    frame_context.full_heat_scope=frame_context.loop_count &&
        frame_context.loop_now==frame_context.loop_count-1u &&
        (frame_context.game_flags&0x100u) && !(frame_context.game_flags&0x200u) &&
        !((frame_context.stage==7u && frame_context.room==10u) ||
          (frame_context.stage==3u && frame_context.room==6u));
    if(frame_context.full_heat_scope) {
        if(full_heat_draw_serial==UINT64_MAX) {
            monitor_failure="Game full heat draw serial exhausted";
            fprintf(stderr,"Monitor full heat rejected: boundary=screen.full.serial caller=bhDrawFullScreenRenderTexture "
                "room=%u/%u/%u generation=%llu view_serial=%llu frame=%d reason=serial-exhausted\n",
                frame_context.stage,frame_context.room,frame_context.room_case,
                (unsigned long long)frame_context.generation,(unsigned long long)frame_context.view_serial,
                frame_context.frame);
            return monitor_source_sound_task_result(0);
        }
        frame_context.full_draw_serial=++full_heat_draw_serial;
        frame_context.full_three_queue_scope=1;
        /* One common full draw camera for world, models, actors and effects.
         * Reuse C; do not rerun the camera producer or mutate its base/live
         * owner. Actual full NaView side effects and source-clear remain
         * separate from this bounded projection/three-queue capability. */
        if(frame_context.screen_width!=640.0f || frame_context.screen_height!=480.0f ||
           frame_context.offset[0]!=2048.0f || frame_context.offset[1]!=2048.0f ||
           recvx_camera_project_full_draw(&frame_context.camera,frame_context.aspect,&frame_context.camera)) {
            monitor_failure="Game full draw projection owner required";
            return monitor_source_sound_task_result(0);
        }
        frame_context.screen_width=512.0f;frame_context.screen_height=480.0f;
        frame_context.offset[0]=1984.0f;frame_context.offset[1]=2048.0f;
        full_heat_candidate.generation=frame_context.generation;
        full_heat_candidate.screen_generation=screen_effects.generation;
        full_heat_candidate.view_serial=frame_context.view_serial;
        full_heat_candidate.full_draw_serial=frame_context.full_draw_serial;
        full_heat_candidate.full_allocated=screen_effects.full_allocated;
        memcpy(full_heat_candidate.depth_coefficients,frame_context.depth_coefficients,
            sizeof(full_heat_candidate.depth_coefficients));
        /* Keep allocation/generation/grid validation at the reached H entry;
         * eager preflight here would erase earlier world/GPU failure prefixes. */
        memcpy(full_heat_candidate.grid,screen_effects.grid,sizeof(full_heat_candidate.grid));
    }
    if (!isfinite(frame_context.screen_width) || !isfinite(frame_context.screen_height) ||
        !isfinite(frame_context.aspect[0]) || !isfinite(frame_context.aspect[1]) ||
        !isfinite(frame_context.offset[0]) || !isfinite(frame_context.offset[1])) {
        monitor_failure="Game draw view context scalar required";
        fprintf(stderr,"Monitor draw view rejected: boundary=game.view-context.values caller=bhSysCallGame "
            "room=%u/%u/%u generation=%llu frame=%d reason=nonfinite-or-invalid\n",
            (unsigned char)sys->stg_no,(unsigned char)sys->rom_no,(unsigned char)sys->rcase,
            (unsigned long long)room_resource_generation,sys->eor_ct);
        return monitor_source_sound_task_result(0);
    }
    if((frame_context.state_flags&0x100u) && recvx_monitor_effect_packets_prepared(&frame_context)) {
        if(mirror_draw_serial>UINT64_MAX-4096u) {
            monitor_failure="Game mirror serial exhausted";return monitor_source_sound_task_result(0);
        }
        frame_context.model_snapshot_scope=1u;
        frame_context.mirror_serial_base=mirror_draw_serial;
        mirror_draw_serial+=4096u;
        if(frame_context.loop_count && frame_context.loop_now==frame_context.loop_count-1u)
            frame_context.mirror_draw_serial=mirror_draw_serial;
    }
    /* Snapshot capture owns this prefix when enabled. Ordinary Present
     * reads the accepted model without running the source calculation again. */
    if(!frame_context.model_snapshot_scope && (frame_context.part_flags&2u)) {
        for(unsigned index=0;;++index) {
            unsigned slot=0;
            const int queued=recvx_room_actor_graph_enemy_object_slot(&room_runtime,index,&slot);
            if(!queued)break;
            if(queued<0 || recvx_room_actor_graph_draw_model(&room_runtime,slot,
                    frame_context.state_flags,1,error,sizeof(error))) {
                monitor_failure="enemy object draw model required";
                fprintf(stderr,"Native boundary failure: boundary=enemy-object.draw.model caller=bhDrawEneObject "
                    "stage=%u room=%u case=%u generation=%llu frame=%d tick=%u task=%d script_pc=0x%x "
                    "queue=%u slot=%u reason=%s\n",
                    frame_context.stage,frame_context.room,frame_context.room_case,
                    (unsigned long long)frame_context.generation,frame_context.frame,frame_context.event_tick,
                    frame_context.task,frame_context.script_pc,index,slot,
                    queued<0?"queue-owner":error);
                return monitor_source_sound_task_result(0);
            }
        }
    }
    if(recvx_monitor_effect_packets_prepared(&frame_context) && !monitor_effect_frame_prepare(&frame_context))
        return monitor_source_sound_task_result(monitor_effect_frame_result(0));
    /* Original effects read the preceding draw's joints. Refresh retained-root
     * and linked models after effects, at bhDrawEnemy. Snapshots perform this
     * step at capture; Present consumes the resulting matrices. */
    if(!frame_context.model_snapshot_scope && (frame_context.part_flags&2u) &&
       room_runtime.actor_graph_owner) {
        const unsigned actor_count=recvx_room_actor_graph_actor_count(room_runtime.actor_graph_owner);
        for(unsigned slot=0;slot<actor_count;++slot) {
            unsigned ordinal=0;RecvxRoomActorState egg_actor={};RecvxRoomEntityState egg_entity={};
            const int egg=recvx_room_actor_graph_egg_view(&room_runtime,slot,&ordinal,&egg_actor,&egg_entity);
            if(egg<0) {monitor_failure="moth egg draw owner required";return monitor_source_sound_task_result(monitor_effect_frame_result(0));}
            const unsigned id=slot<room_runtime.enemy_pool_count?room_runtime.actor_state[slot].id:0u;
            /* The zombie larva is allocated beyond the authored room pool.
             * Its original controller defers joint evaluation while attached. */
            const unsigned source_id=room_runtime.actor_graph_owner->source.actors[slot].id;
            if(id!=3u && id!=23u && id!=24u && id!=53u && source_id!=35u && !egg)continue;
            const unsigned state_flags=frame_context.state_flags|
                (frame_context.full_heat_scope?0x20u:0u);
            if(recvx_room_actor_graph_draw_model(&room_runtime,slot,state_flags,0,error,sizeof(error))) {
                monitor_failure="enemy draw model required";
                fprintf(stderr,"Native boundary failure: boundary=enemy.draw.model caller=bhDrawEnemy "
                    "stage=%u room=%u case=%u generation=%llu frame=%d slot=%u reason=%s\n",
                    frame_context.stage,frame_context.room,frame_context.room_case,
                    (unsigned long long)frame_context.generation,frame_context.frame,slot,error);
                return monitor_source_sound_task_result(monitor_effect_frame_result(0));
            }
        }
    }
    // 镜面已在原绘制点捕获完整模型。普通提交仅冻结下一次事件任务可能改写的显隐位。
    if(!frame_context.model_snapshot_scope && !monitor_capture_visibility(&frame_context)) {
        monitor_failure="Game draw visibility counts invalid";
        return monitor_source_sound_task_result(monitor_effect_frame_result(0));
    }
    char examine_error[192]={0};
    float examine_ground[3];
    const int examine_ground_result=monitor_camera_ground(examine_ground,NULL,0);
    const float *examine_source_ground=examine_ground_result ? NULL : examine_ground;
    /* The camera consumes this view only when the original examination
     * releases its CUT. Missing ownership is required at that reached call. */
    const int examine_pad_before = message_pad.valid;
    const int examine_result=recvx_camera_examine_tick(&room_runtime,player_actor.floor,examine_ground_result,examine_source_ground,
        &player_action_work,&message_pad,&movie_background,examine_error,sizeof(examine_error));
    if(examine_result) {
        monitor_failure="bhMainSequence fixed examine owner required";
        fprintf(stderr,"Native boundary failure: boundary=camera.examine.tick caller=bhMainSequence "
            "room=%d/%d case=%d generation=%llu frame=%d tick=%u script_pc=0x%x "
            "index=%u mode=%u/%u flag=%u flags=0x%08x status=0x%08x result=%d\n",
            sys->stg_no,sys->rom_no,sys->rcase,(unsigned long long)room_resource_generation,
            sys->eor_ct,event_runtime.timer,event_runtime.pc,(unsigned)event_runtime.etc_index,
            (unsigned)sys->fixcno,(unsigned)sys->fixkno,(unsigned)message_pad.valid,
            sys->state_flags,sys->cb_flg,examine_result);
        fprintf(stderr,"Monitor examine required: result=%d room=%u/%u generation=%llu record=%u camera=%u key=%u attr=0x%08x reason=%s\n",
            examine_result,(unsigned char)sys->stg_no,(unsigned char)sys->rom_no,
            (unsigned long long)recvx_monitor_room_generation(),event_runtime.etc_index,
            sys->fixcno,sys->fixkno,sys->exm_attr,examine_error);
        return monitor_source_sound_task_result(monitor_effect_frame_result(0));
    }
    if (examine_pad_before && !message_pad.valid)
        monitor_interaction_trace("message.examine", "bhMainSequence", "camera-restored", message_runtime.index, 0);
    /* Prepared command scenes keep their pre-examine draw values, including
     * the bounded full subset. Other special scopes keep the tail refresh. */
    if(!recvx_monitor_effect_packets_prepared(&frame_context)) {
        if(!paired_fog && !shoulder_fog) {
            frame_context.movie_fog=movie_fog;
            frame_context.fog=room_runtime.published_fog;
        }
        frame_context.background_color=movie_background;
        frame_context.background_valid=(uint8_t)(movie_background_valid!=0);
    }
    /* bhMainSequence handles message retirement/input after actor/camera
     * control, before this frame's Event task. Completion retires next tick. */
    const uint32_t state_before = sys->state_flags;
    const uint32_t callback_before = sys->cb_flg;
    const int modal_before=message_pad.valid;
    const unsigned modal_index = message_runtime.index;
    message_pad.on=sys->pad_on;message_pad.press=sys->pad_ps;message_pad.old=sys->pad_old;
    /* Terminal pages retire in Game, before Event handles nonterminal
     * pages and FF04 choices. Never borrow an edge on saved-Pad restore. */
    const unsigned terminal_edge=menu_mouse.owner==MouseDialog && menu_mouse.click &&
        (state_before&0x40d200u)==0x5200u && !(message_pad.press&0x1800u) &&
        !(message_pad.on&0x1800u) && !message_runtime.timer ?
        (menu_mouse.click==2?0x1000u:0x800u):0u;
    if(terminal_edge)menu_mouse.owner=MouseNone;
    message_pad.press|=terminal_edge;
    const int message_result = recvx_message_modal_game_tick(&sys->state_flags, &sys->cb_flg,
        &sys->sp_flg,&message_pad);
    message_pad.press&=~terminal_edge;
    if (message_result != RECVX_MESSAGE_OK) {
        monitor_failure = "bhMainSequence message modal/examine restoration required";
        fprintf(stderr,"Native boundary failure: boundary=message.modal.game caller=bhMainSequence "
            "room=%d/%d case=%d generation=%llu frame=%d tick=%u script_pc=0x%x "
            "index=%u mode=%u/%u flags=0x%08x status=0x%08x result=%d\n",
            sys->stg_no,sys->rom_no,sys->rcase,(unsigned long long)room_resource_generation,
            sys->eor_ct,event_runtime.timer,event_runtime.pc,
            message_runtime.index ? message_runtime.index-1u : UINT32_MAX,
            (unsigned)message_pad.valid,(unsigned)message_runtime.valid,state_before,callback_before,message_result);
        fprintf(stderr,"Monitor Game message transition required: state=0x%08x callback=0x%08x "
                "result=%d pad_valid=%u message_valid=%u message=%u\n",
                state_before, callback_before, message_result, (unsigned)message_pad.valid,
                (unsigned)message_runtime.valid, message_runtime.index ? message_runtime.index - 1u : UINT32_MAX);
        return monitor_source_sound_task_result(monitor_effect_frame_result(0));
    }
    sys->pad_on=message_pad.on;sys->pad_ps=message_pad.press;sys->pad_old=message_pad.old;
    if(modal_before && !message_pad.valid) {
        monitor_interaction_trace("message.examine", "bhMainSequence", "retired", modal_index, 0);
        fprintf(stderr,"Monitor examine message retired: index=%u special=0x%08x pad=restored scope=production\n",
            message_runtime.index-1u,sys->sp_flg);
    }
    if (state_before != sys->state_flags || callback_before != sys->cb_flg)
        fprintf(stderr,"Monitor Game message transition: state=0x%08x->0x%08x callback=0x%08x->0x%08x pad_press=0x%08x message=%u camera_event=%u camera=%u hokan_count=%u\n",
                state_before,sys->state_flags,callback_before,sys->cb_flg,sys->pad_ps,
                message_runtime.index ? message_runtime.index - 1u : UINT32_MAX,
                room_runtime.event_camera_active ? 1u : 0u,
                room_runtime.event_camera_controller.camera_number,
                player_actor.interpolation_count);
    /* Camera/CUT control is the source tail: it advances the next pose only
     * after modal input has restored SYS pad/task state.  The published frame
     * context above therefore remains paired with the camera used by Light. */
    if (!recvx_monitor_step_event_camera())
        return monitor_source_sound_task_result(monitor_effect_frame_result(0));
    if (!(sys->gm_flg & 0x1000u) && (sys->gm_flg & 0x2000u) &&
        (player_actor.mode[2] == 71u || (recvx_camera_persistent_eye() && (sys->gm_flg & 0x1000000u) &&
          !room_runtime.event_camera_active))) {
        if (recvx_camera_scope_initialize(&room_runtime,eye_joint,room_runtime.player_state.angles[1],
                player_action_work.flags,(uint8_t)player_weapon)) {
            monitor_failure="bhInitPlEyeCamera scope owner required";
            fprintf(stderr,"Native boundary failure: boundary=camera.scope.init caller=bhInitPlEyeCamera "
                "room=%u/%u/%u generation=%llu frame=%d tick=%u weapon=%u reason=player-joint-or-CUT-owner\n",
                frame_context.stage,frame_context.room,frame_context.room_case,
                (unsigned long long)frame_context.generation,frame_context.frame,frame_context.event_tick,
                player_action_work.weapon_number);
            return monitor_source_sound_task_result(monitor_effect_frame_result(0));
        }
        if (!eye_camera_at_entry && sys->gm_mode==3 && (sys->gm_flg&0x1000040u)==0x1000040u)
            fprintf(stderr,"Monitor Battle eye resumed: room=%u/%u/%u generation=%llu frame=%d tick=%u "
                "mode=%u/%u/%u weapon=%u gm=%08x\n",
                frame_context.stage,frame_context.room,frame_context.room_case,
                (unsigned long long)frame_context.generation,frame_context.frame,frame_context.event_tick,
                (unsigned)player_actor.mode[0],(unsigned)player_actor.mode[1],(unsigned)player_actor.mode[2],
                (unsigned)(uint8_t)player_weapon,(unsigned)sys->gm_flg);
    }
    /* bhEff134 mode20 requests the original forced CUT restore through
     * SYS.gm_flg bit0x800. It can complete while player control is still
     * gated, so this must not depend on player_control_executed. The source
     * camera routine consumes the bit and publishes the ordinary room view. */
    if ((sys->gm_flg & 0x800u) && !room_runtime.event_camera_active) {
        char cut_error[192]={0};
        float ground[3];
        const int ground_result=monitor_camera_ground(ground,cut_error,sizeof(cut_error));
        const int cut_result=ground_result ? ground_result : recvx_camera_check_player_cut_forced(&room_runtime,
            ground,player_actor.floor,&player_action_work,cut_error,sizeof(cut_error));
        if (cut_result) {
            monitor_failure="bhCheckCut forced CUT restoration required";
            fprintf(stderr,"Monitor forced CUT rejected: boundary=camera.cut.forced caller=bhCheckCut "
                "room=%d/%d generation=%llu cut=%u result=%d reason=%s source_writes=retained\n",
                sys->stg_no,sys->rom_no,(unsigned long long)room_resource_generation,
                room_runtime.camera.cut_index,cut_result,cut_error[0]?cut_error:"required");
            return monitor_source_sound_task_result(monitor_effect_frame_result(0));
        }
        /* The forced source path currently publishes its selected cut
         * directly; keep the draw clip receipt in step with that owner. */
        room_game_clip.near_z=-room_runtime.camera.clip_near;
        room_game_clip.far_z=-room_runtime.camera.clip_far;
        room_game_clip.volume_x=room_runtime.camera.clip_volume_x;
        room_game_clip.volume_y=room_runtime.camera.clip_volume_y;
        room_game_clip.ice=room_runtime.camera.clip_ice;
        room_game_clip_valid=1;
        if (eye_camera_at_entry && !(sys->gm_flg & (0x40u | 0x800u)))
            njClipZ(room_game_clip.near_z,room_game_clip.far_z);
    }
    else if (player_control_executed && !room_runtime.event_camera_active) {
        unsigned changed=0;
        char cut_error[192]={0};
        const float *model_position=player_host && player_host->model_count && player_host->models[0].work ?
            player_host->models[0].work[0].matrix+12:NULL;
        float ground[3];
        const int ground_result=monitor_camera_ground(ground,cut_error,sizeof(cut_error));
        const int cut_result=ground_result ? ground_result : recvx_camera_check_player_cut_model(&room_runtime,
            ground,model_position,player_actor.floor,player_actor.mode[0],
            player_stflg,&player_action_work,&changed,cut_error,sizeof(cut_error));
        if (cut_result) {
            monitor_failure="bhCheckCut player CUT publication required";
            fprintf(stderr,"Monitor static CUT rejected: boundary=camera.cut.publication caller=bhCheckCut "
                "room=%d/%d generation=%llu frame=%d tick=%u old_cut=%u position=%.4f/%.4f/%.4f "
                "floor=%d player_mode=%u status=0x%08x result=%d reason=%s source_writes=retained-if-started\n",
                sys->stg_no,sys->rom_no,(unsigned long long)room_resource_generation,sys->eor_ct,
                event_runtime.timer,room_runtime.camera.cut_index,room_runtime.player_state.position[0],
                room_runtime.player_state.position[1],room_runtime.player_state.position[2],
                player_actor.floor,(unsigned)player_actor.mode[0],player_stflg,cut_result,cut_error);
            return monitor_source_sound_task_result(monitor_effect_frame_result(0));
        }
        if (changed) {
            room_game_clip.near_z=-room_runtime.camera.clip_near;
            room_game_clip.far_z=-room_runtime.camera.clip_far;
            room_game_clip.volume_x=room_runtime.camera.clip_volume_x;
            room_game_clip.volume_y=room_runtime.camera.clip_volume_y;
            room_game_clip.ice=room_runtime.camera.clip_ice;
            room_game_clip_valid=1;
        }
    }
    if (player_control_executed && !room_runtime.event_camera_active &&
        player_action_work.camera_target_valid) {
        const float *model_position=player_host && player_host->model_count && player_host->models[0].work ?
            player_host->models[0].work[0].matrix+12:NULL;
        const float target[3]={player_action_work.camera_target_x,
            room_runtime.player_state.position[1],player_action_work.camera_target_z};
        char camera_error[192]={0};
        const int result=recvx_camera_step_active(&room_runtime,room_runtime.player_state.position,
            model_position,player_actor.floor,player_actor.mode[0],player_actor.mode[1],player_actor.mode[2],
            player_action_work.flags,player_stflg,target,camera_error,sizeof(camera_error));
        if(result) {
            monitor_failure="bhControlActiveCamera source owner required";
            fprintf(stderr,"Monitor active CUT rejected: boundary=camera.active.source_control result=%d "
                "room=%u/%u generation=%llu cut=%d flags=0x%08x hct=%d reason=%s source_writes=retained\n",
                result,(unsigned char)sys->stg_no,(unsigned char)sys->rom_no,
                (unsigned long long)recvx_monitor_room_generation(),cam.ncut,cam.flg,cam.hct,camera_error);
            return monitor_source_sound_task_result(monitor_effect_frame_result(0));
        }
    }
    if (room_resource_generation != frame_context.generation) {
        monitor_failure="Game draw view generation replaced before publication";
        return monitor_source_sound_task_result(monitor_effect_frame_result(0));
    }
    if(frame_context.state_flags&0x40000000u) {
        uint32_t gidx=0;
        RecvxThermometerDraw *draw=&frame_context.thermometer;
        if(!room_actor_graph_active || room_actor_graph_active->source.room_generation!=frame_context.generation ||
           !room_runtime.effect_textures ||
           !monitor_effect_texture(42,0,0,&gidx,&draw->texture_stream,&draw->texture_slot) ||
           recvx_thermometer_draw_source(&room_actor_graph_active->source,room_runtime.effect_textures->ef_tn[42],draw)) {
            fprintf(stderr,"Native boundary failure: boundary=effect.thermometer.draw caller=bhDrawThermometer "
                "room=%u/%u/%u generation=%llu frame=%d tick=%u task=%d pc=0x%x\n",
                frame_context.stage,frame_context.room,frame_context.room_case,
                (unsigned long long)frame_context.generation,frame_context.frame,
                frame_context.event_tick,frame_context.task,frame_context.script_pc);
            monitor_failure="source thermometer draw owner required";
            return monitor_source_sound_task_result(monitor_effect_frame_result(0));
        }
    }
    if(!monitor_effect_frame_result(1)) {
        monitor_failure="Game source draw bundle finish required";
        return monitor_source_sound_task_result(0);
    }
    frame_context.valid=1;
    draw_view_context=frame_context;
    if(frame_context.full_heat_scope) {
        full_heat_candidate.valid=1;
        full_heat_snapshot=full_heat_candidate;
        full_heat_pending=1;
    }
#ifndef RECVX_DISTRIBUTION
    if (profile_enabled && !resumed_game) {
        const clock_t end = clock();
        const double scale = 1000.0 / CLOCKS_PER_SEC;
        profile_sum[0] += (profile_actor - profile_start) * scale;
        profile_sum[1] += (profile_player - profile_actor) * scale;
        profile_sum[2] += (profile_effects - profile_player) * scale;
        profile_sum[3] += (end - profile_effects) * scale;
        for(unsigned i=0;i<5;++i)
            effect_profile_sum[i]+=(effect_profile_marks[i+1]-effect_profile_marks[i])*scale;
        if (++profile_samples == 120u) {
            fprintf(stderr, "Game tick profile: room=%d/%d event=%u samples=%u "
                "actors_ms=%.3f player_ms=%.3f effects_ms=%.3f camera_light_ms=%.3f\n",
                sys->stg_no, sys->rom_no, room_runtime.event_camera_active, profile_samples,
                profile_sum[0]/profile_samples, profile_sum[1]/profile_samples,
                profile_sum[2]/profile_samples, profile_sum[3]/profile_samples);
            memset(profile_sum, 0, sizeof(profile_sum));
            fprintf(stderr,"Effect tick profile: room=%d/%d linked_ms=%.3f weather_ms=%.3f animated_ms=%.3f footsteps_ms=%.3f weapon_explosion_ms=%.3f\n",
                sys->stg_no,sys->rom_no,effect_profile_sum[0]/profile_samples,
                effect_profile_sum[1]/profile_samples,effect_profile_sum[2]/profile_samples,
                effect_profile_sum[3]/profile_samples,effect_profile_sum[4]/profile_samples);
            memset(effect_profile_sum,0,sizeof(effect_profile_sum));
            profile_samples = 0;
        }
    }
#endif
    recvx_system_frame_log("Monitor bhSysCallGame loop complete: loop=%u/%u enemies=%u camera=%s "
            "player_gate=%d effects=static player_control=%s player_passes=0x%x object_control=spotlight-alpha-model-publication light_control=selected-evaluated-snapshot\n",
            sys->loop_now, sys->loop_ct, room_runtime.enemy_pool_count,
            frame_context.shoulder_view ? "shoulder" :
            frame_context.event_camera_active ? "event" : "static", player_gate,
            !player_control_executed ? "unexecuted" :
            (player_passes & PLAYER_PASS_BASIC) ? "basic-frame" :
            (player_passes & PLAYER_PASS_NON_ACTION) ? "non-action-frame" :
            (player_passes & PLAYER_PASS_STAIR) ? "stair-frame" :
            (player_passes & PLAYER_PASS_DEATH) ? "death-frame" : "script-frame",player_passes);
    if(!room_runtime.event_camera_active && !(sys->cb_flg&7u) && !inventory_active)
        recvx_room_prefetch_pump(room_prefetch);
    if (room_frame_generation != room_resource_generation)
        fprintf(stderr,"Monitor room frame published: boundary=room.frame-ready caller=bhSysCallGame "
            "room=%d/%d frame=%d generation=%llu lights=%u owner=completed-game-scan\n",
            sys->stg_no,sys->rom_no,sys->eor_ct,(unsigned long long)room_resource_generation,light_frame.valid);
    room_frame_generation = room_resource_generation;
    game_effect_prefix=0u;
    game_player_death_prefix=0u;
    recvx_room_actor_graph_player_head_result(&room_runtime,1);
    /* system.c::bhSysCallGame marks every completed Game pass; the
     * countdown-expiry check keys on this exact bit. */
    sys->gm_flg |= 0x20000000u;
    ++sys->gfrm_ct; /* bhSysCallGame tail; resumable waits do not consume it. */
    if (!monitor_source_sound_task_result(1)) return 0;
    health_history=health_sample;
    merc_practice_complete(player_passes);
    return 1;
}

static void monitor_typewriter_restore_tasks(void)
{
    const int loading = typewriter_load_mode;
    sys->cb_flg &= ~0x200000u;
    sys->state_flags &= ~0x8000000u;
    sys->ts_flg |= 0x8000u;
    sys->ts_flg &= ~0x80u;
    if (!loading) sys->ts_flg = (typewriter_suppressed_before | 0x8000u) & ~0x80u;
    sys->sp_flg = 0xffffffffu;
    sys->gm_flg |= 0x8000u;
    sys->bcl_ct = 1;
    sys->typ_md0 = sys->typ_md1 = 0;
    /* TypewriterExit retains ss_flg bit0x200 through bhFirstGameStart.
     * Monitor consumes it after restoring the player and weapon owners. */
    if (loading) {
        sys->ss_flg &= ~0x40u;
    } else {
        bhSetScreenFade(sys->fade_pbk, 3.0f);
    }
    sys->ss_flg &= ~0x20000u;
    sys->ss_flg &= ~0x10000u;
    sys->typ_flg = 0;
    sys->tk_flg = loading ? 0x300010u : typewriter_tasks_before;
    fprintf(stderr, "Monitor typewriter tasks restored: mode=%s tasks_before=0x%08x tasks_after=0x%08x\n",
            loading ? "load" : "save", typewriter_tasks_before, sys->tk_flg);
}

const RecvxTypewriterMenu *recvx_monitor_typewriter_menu(void)
{
    return typewriter_menu_started && typewriter_screen ? &typewriter_menu : NULL;
}

const RecvxTypewriterScreen *recvx_monitor_typewriter_screen(void)
{
    return typewriter_menu_started ? typewriter_screen : NULL;
}

static int monitor_typewriter_finish_menu(void)
{
    const int cancelled = typewriter_menu.phase == RECVX_TYPEWRITER_CANCELLED;
    if (typewriter_load_mode) {
        /* TypewriterExit restores sbs_sp before Title/Opening. The independent
         * screen owns its bytes, so the arena has never held modal resources. */
        if (!typewriter_saved_memory) return 0;
        sys->memp = typewriter_saved_memory;
        sys->obwp = sys->itwp = NULL;
        object_pool_initialized = 0;
    }
    monitor_typewriter_restore_tasks();
    if (typewriter_load_mode && cancelled) {
        sys->ss_flg &= ~0x200u;
        sys->tk_flg = 0x300008u;
    }
    recvx_typewriter_screen_destroy(typewriter_screen);
    typewriter_screen = NULL;
    typewriter_menu_started = 0;
    typewriter_active = 0;
    typewriter_committed = 1;
    fprintf(stderr, "Monitor typewriter menu retired: mode=%s cancelled=%d tasks=0x%08x\n",
        typewriter_load_mode ? "load" : "save", cancelled, sys->tk_flg);
    return 1;
}

static int monitor_load_native_slot(unsigned slot)
{
    unsigned char payload[RECVX_PS2_SAVE_PAYLOAD_SIZE] = {0};
    unsigned char config[RECVX_PS2_CONFIG_PAYLOAD_SIZE] = {0};
    /* Validate both private buffers first. The sound device can reject its
     * matrix, so deliver settings before the non-failing SYS save copy. */
    if (!sys || slot >= RECVX_TYPEWRITER_SLOTS ||
        recvx_save_store_read_system(config, sizeof(config)) != 0 ||
        !monitor_native_system_valid(config) ||
        recvx_save_store_read_slot(slot, payload, sizeof(payload)) != 0 ||
        !recvx_typewriter_slot_fields_valid(payload, sizeof(payload))) {
        monitor_failure = "native title load slot validation failed";
        return 0;
    }
    if (!monitor_apply_native_system(config)) {
        monitor_failure = "native load system settings malformed or delivery failed";
        return 0;
    }
    monitor_copy_save_span(payload);
    recvx_monitor_set_outfits(recvx_save_store_read_outfits(slot,payload,sizeof(payload)));
    /* Only accepted SAVEFILE loads, never retry, room snapshots or re-entry. */
    story_midpoint_prompt = payload[8] == 0u && payload[9] == 6u &&
        !payload[10] && !payload[11] && !payload[12];
    /* The source SAVEFILE has no costume field. */
    sys->costume = 0;
    monitor_countdown_restore_after_load(payload);
    native_load_requested = 1;
    native_load_applied = 0;
    memset(&native_load_enemy_shot, 0, sizeof(native_load_enemy_shot));
    native_load_sound_key=native_load_sound_valid=0;
    fprintf(stderr, "Monitor typewriter native load decoded: stage=%u room=%u position=%u player=%u save_count=%d xyz=%.6f,%.6f,%.6f angle=%d room_attach=pending\n",
            (unsigned)(uint8_t)sys->stg_no, (unsigned)(uint8_t)sys->rom_no,
            (unsigned)(uint8_t)sys->pos_no, (unsigned)payload[8], sys->save_ct, sys->ply_pos[0],
            sys->ply_pos[1], sys->ply_pos[2], sys->ply_ang);
    fprintf(stderr, "Monitor title native load accepted: slot=%u stage=%u room=%u position=%u owner=save_store\n",
            slot, (unsigned)(uint8_t)sys->stg_no, (unsigned)(uint8_t)sys->rom_no,
            (unsigned)(uint8_t)sys->pos_no);
    return 1;
}

/* Diagnostic wall time only; never advances source tasks or sound clocks. */
static double typewriter_wall_ms(void)
{
    struct timespec value;
    if (timespec_get(&value, TIME_UTC) != TIME_UTC) return 0;
    return (double)value.tv_sec * 1000.0 + (double)value.tv_nsec / 1000000.0;
}

static void typewriter_mirror_result(unsigned slot, int result)
{
    fprintf(stderr, "Typewriter card mirror: slot=%u result=%d elapsed_ms=%.3f native_commit=true mirror_commit=%s\n",
        slot, result, typewriter_wall_ms()-typewriter_mirror_started,
        result == 0 ? "true" : result == 1 ? "unconfigured" : "false");
}

/* Events may select a temporary weapon pose independently of the bag.
 * Only new typewriter writes pass here. Load and retry capture stay separate. */
static const char *typewriter_stage_items(uint32_t *bag, int midpoint)
{
    uint8_t mapped = 0;
    if (bag[0] >= 12u || (bag[0] &&
        (recvx_inventory_weapon_number(bag[bag[0]], 0, &mapped) != RECVX_INVENTORY_NAVIGATION_OK || !mapped)))
        return "equipment-slot";

    unsigned ribbon = 0;
    for (unsigned i = 1; i < 12u; ++i) {
        const uint32_t word = bag[i];
        const unsigned id = (word >> 16) & 255u;
        const unsigned count = word & 0xffffu;
        /* BulletSet uses three decimal digits for ordinary finite counters.
         * In particular a borrowed ribbon word would be item 30 x 65535. */
        if (!(word & 0x08000000u) && count > 999u && id < 156u &&
            (recvx_source_inventory_item_types[id] & 0x1800u) == 0x800u)
            return "quantity-range";
        if (id != 31u) continue;
        if (!(word & 0x0800ffffu)) return "empty-ribbon";
        if (!ribbon) ribbon = i;
    }
    if (midpoint) return NULL;
    if (!ribbon) return "missing-ribbon";
    const uint32_t item = bag[ribbon];
    if (item & 0x08000000u) return NULL;
    const unsigned count = item & 0xffffu;
    if (count > 1u) {
        bag[ribbon] = (item & 0xffff0000u) | (count - 1u);
    } else {
        uint16_t boundary = inventory_work.sakai;
        if (!monitor_erase_bag_item(bag, ribbon, inventory_work.flgchk, &boundary))
            return "ribbon-erase";
        if (mapped && !recvx_inventory_weapon_matches(bag, mapped)) return "equipment-after-erase";
    }
    return NULL;
}

int recvx_monitor_typewriter_tick(void)
{
    unsigned char payload[0x838] = {0};
    unsigned slot = recvx_save_store_selected_slot();
    int32_t save_count;
    uint32_t saved_items[384];
    unsigned player;
    if (!sys) {
        monitor_failure = "typewriter service without system state";
        return 0;
    }
    if (title_return_owner.active || merc_title_session || sys->gm_mode == 3) {
        monitor_failure = "PDM and Extra modes cannot access player typewriter storage";
        return 0;
    }
    if (typewriter_committed) {
        fprintf(stderr, "Monitor typewriter task already committed: mode=%s slot=%u\n",
                typewriter_load_mode ? "load" : "save", slot);
        return 1;
    }
    if (!typewriter_active) {
        typewriter_active = 1;
        typewriter_audio_waits = 0;
        fprintf(stderr, "Monitor typewriter task entered: mode=%s slot=%u cb=0x%08x tk=0x%08x ts=0x%08x sp=0x%08x\n",
                (sys->ss_flg & 0x200u) ? "load" : "save", slot,
                sys->cb_flg, sys->tk_flg, sys->ts_flg, sys->sp_flg);
        typewriter_load_mode = (sys->ss_flg & 0x200u) != 0;
        typewriter_saved_memory = sys->memp;
    }
    if (typewriter_mirror_pending) {
        const int result = recvx_save_store_mirror_poll();
        if (result != 3) {
            typewriter_mirror_pending = 0;
            typewriter_mirror_result(typewriter_menu.selected, result);
        }
    }
    if ((sys->cb_flg & 2u) && !typewriter_menu_started) return 1;
    if (!typewriter_menu_started) {
        const double begin = typewriter_wall_ms();
        /* TypeWriterTextureInit does not wait for slot2's previous MIDI.
         * Acquire typing audio only after the user confirms a save. */
        RecvxSaveSlotInfo slots[RECVX_TYPEWRITER_SLOTS];
        if (recvx_save_store_catalog(slots, RECVX_TYPEWRITER_SLOTS) ||
            !recvx_typewriter_screen_create(source, &typewriter_screen) ||
            !recvx_typewriter_menu_open(&typewriter_menu, (unsigned)typewriter_load_mode, slot, slots)) {
            monitor_failure = "typewriter source screen resources/catalog";
            return 0;
        }
        typewriter_menu_started = 1;
        fprintf(stderr,"Typewriter setup resources/catalog: elapsed_ms=%.3f mode=%s\n",
            typewriter_wall_ms()-begin,typewriter_load_mode ? "load" : "save");
        /* Keep task15 and Pad live, close Game/Event/Monitor consumers until
         * the modal finishes. EOR continues servicing sound and input. */
        sys->ts_flg |= 0x100180u;
        sys->sp_flg = 0x30u;
        sys->ss_flg |= 0x20000u;
        return 1;
    }
    const RecvxTypewriterPhase previous_phase = typewriter_menu.phase;
    RecvxTypewriterMenu proposed_menu = typewriter_menu;
    unsigned menu_on=sys->pad_on,menu_press=sys->pad_ps;
    if(menu_mouse.owner==MouseSave && proposed_menu.released && !((menu_on|menu_press)&0x180fu)) {
        const int x=menu_mouse.x,y=menu_mouse.y,left=menu_mouse.click==1;
        const int footer=left && y>=430 && y<460 && x>=168 && x<498;
        menu_mouse.owner=MouseNone;
        if(menu_mouse.click==2 || footer)menu_press|=footer && x<328?0x800u:0x1000u;
        else if(previous_phase==RECVX_TYPEWRITER_ERROR && left)menu_press|=0x800u;
        else if(previous_phase==RECVX_TYPEWRITER_SELECT) {
            const int arrow=left && x>=300 && x<348;
            if(menu_mouse.save_top_plus_one) {
                const unsigned row=proposed_menu.selected-proposed_menu.top;
                proposed_menu.top=menu_mouse.save_top_plus_one-1u;
                proposed_menu.selected=proposed_menu.top+row;
                proposed_menu.key_wait=proposed_menu.key_repeat=0;
            } else if(menu_mouse.wheel || (arrow && ((y>=72 && y<96 && proposed_menu.top) ||
               (y>=305 && y<326 && proposed_menu.top+RECVX_TYPEWRITER_ROWS<RECVX_TYPEWRITER_SLOTS)))) {
                proposed_menu.key_wait=proposed_menu.key_repeat=0;
                menu_on|=(menu_mouse.wheel?menu_mouse.wheel>0:y<96)?1u:2u;
            } else if(x>=32 && x<600 && y>=103 && y<303 && (y-103)%40<34) {
                proposed_menu.selected=proposed_menu.top+(unsigned)(y-103)/40u;
                if(left)menu_press|=0x800u;
            }
        } else if(previous_phase==RECVX_TYPEWRITER_CONFIRM) {
            if(menu_mouse.wheel)menu_press|=1u;
            else if(x>=268 && x<490 && y>=353 && y<413) {
                proposed_menu.choice=(unsigned)(y-353)/30u;
                if(left)menu_press|=0x800u;
            }
        }
    }
    if (!recvx_typewriter_menu_tick(&proposed_menu, menu_on, menu_press)) {
        monitor_failure = "typewriter menu state invalid";
        return 0;
    }
    if(proposed_menu.menu_sound<0 && proposed_menu.phase==previous_phase &&
       (proposed_menu.selected!=typewriter_menu.selected || proposed_menu.choice!=typewriter_menu.choice))
        proposed_menu.menu_sound=2;
    /* Native files are committed before printing starts. Overlap the optional
     * mirror with the authored typing animation, keeping its input files owned
     * by this modal until completion/failure. Never stall the desktop loop. */
    if (proposed_menu.phase == RECVX_TYPEWRITER_SUCCESS && typewriter_mirror_pending)
        return 1;
    /* Retain scalar selection/confirmation while device output rejects. */
    if (proposed_menu.phase==RECVX_TYPEWRITER_PRINTING && proposed_menu.printing.sound) {
        const int accepted=recvx_game_sound_play_typewriter(proposed_menu.printing.sound);
        if (accepted==RECVX_GAME_SOUND_WAITING) return 1;
        if (accepted) { monitor_failure="typewriter MIDI cue output rejected"; return 0; }
    }
    if (proposed_menu.menu_sound >= 0 &&
        recvx_system_sound_play_menu((unsigned)proposed_menu.menu_sound)) {
        monitor_failure = "typewriter menu sound output rejected";
        return 0;
    }
    /* ExecuteStateSaveScreenSuccessCardWrite pushes once, after printing and
     * before the success message. Load skips PRINTING entirely. */
    const int printed = previous_phase == RECVX_TYPEWRITER_PRINTING &&
        proposed_menu.phase == RECVX_TYPEWRITER_SUCCESS;
    if (printed) {
        if (!monitor_publish_retry_checkpoint(typewriter_print_midpoint)) return 0;
        typewriter_print_midpoint = 0;
    }
    typewriter_menu = proposed_menu;
    if (printed)
        fprintf(stderr, "Monitor typewriter printing completed: slot=%u success_dwell=20 midi_output=queue-owned\n",
            typewriter_menu.selected);
    slot = typewriter_menu.selected;
    if (typewriter_menu.phase == RECVX_TYPEWRITER_FINISHED ||
        typewriter_menu.phase == RECVX_TYPEWRITER_CANCELLED)
        return monitor_typewriter_finish_menu();
    if (typewriter_menu.phase != RECVX_TYPEWRITER_TRANSFER) return 1;
    /* Present the PC wait message before synchronous storage borrows this
     * task. The minimum display interval is not disk or IOP progress. */
    if (previous_phase != RECVX_TYPEWRITER_TRANSFER || typewriter_menu.timer) return 1;
    if (typewriter_load_mode) {
            fprintf(stderr, "Monitor typewriter load payload read: slot=%u system=required\n", slot);
            if (!monitor_load_native_slot(slot)) {
                monitor_failure = NULL;
                recvx_typewriter_menu_complete(&typewriter_menu, 0);
                fprintf(stderr, "Monitor typewriter load rejected: slot=%u live_state=retained\n", slot);
                return 1;
            }
            sys->typ_flg |= 0x10u;
            recvx_typewriter_menu_complete(&typewriter_menu, 1);
            ++run_events.loads;
            fprintf(stderr, "Monitor typewriter load committed: slot=%u input=restored room_attach=pending typ_flg=0x%08x ss_flg=0x%08x\n",
                    slot, sys->typ_flg, sys->ss_flg);
            return 1;
    }
    /* Game advances the departure fade while Typewriter owns the subtask.
     * Restore its saved color only after the black fade has completed. */
    if (sys->cb_flg & 2u)
        return 1;
    const double audio_begin=typewriter_wall_ms();
    const int audio_prepared = recvx_game_sound_prepare_typewriter(&game_sound_context);
    if (audio_prepared != RECVX_GAME_SOUND_WAITING || typewriter_audio_waits++ % 30u == 0)
        fprintf(stderr,"Typewriter save audio preflight: result=%d waits=%u elapsed_ms=%.3f\n",
            audio_prepared,typewriter_audio_waits,typewriter_wall_ms()-audio_begin);
    if (audio_prepared == RECVX_GAME_SOUND_WAITING) return 1;
    if (audio_prepared) { monitor_failure = "typewriter MIDI bank2 preflight"; return 0; }
    player = (unsigned)(uint8_t)sys->ply_id;
    if (!recvx_monitor_room_ready() || !event_initialized || player >= 4u) {
        monitor_failure = "typewriter save requires an attached room/player";
        return 0;
    }
    /* mcWriteStartSaveFile: ev56 selects the free first-half completion save.
     * Keep the current room owner until its authored SetDoorCall executes;
     * serialize the source stage6 handoff below, without relabelling live room data. */
    const int midpoint_save = (sys->event_flags[1] & 0x80u) != 0;
    memcpy(saved_items, sys->itm, sizeof(saved_items));
    uint32_t *const player_items = saved_items + player * 16u;
    const char *const rejection = typewriter_stage_items(player_items, midpoint_save);
    if (rejection) {
        recvx_typewriter_menu_complete(&typewriter_menu, 0);
        fprintf(stderr, "Monitor typewriter write rejected: boundary=typewriter.inventory "
            "slot=%u player=%u stage=%u room=%u equipped=%u weapon=%u midpoint=%d reason=%s "
            "storage=untouched live_items=retained save_count=retained\n",
            slot, player, (unsigned)(uint8_t)sys->stg_no, (unsigned)(uint8_t)sys->rom_no,
            sys->itm[player * 16u], (unsigned)(uint8_t)player_weapon, midpoint_save, rejection);
        return 1;
    }
    /* Original typewriter stages ribbon consumption and saturating save count;
     * the shared encoder itself has no live writes or storage side effects. */
    save_count = !midpoint_save && sys->save_ct < 99 ? sys->save_ct + 1 : sys->save_ct;
    if (!monitor_capture_save_span(payload, saved_items, save_count, 0)) {
        monitor_failure = "typewriter SAVEFILE capture owner required";
        return 0;
    }
    if (midpoint_save) monitor_project_midpoint(payload);
    unsigned char config[0x34] = {0};
    /* CONFIGFILE is an independent 0x34-byte system record. Keep its
     * source-defined field order instead of duplicating the live flag into
     * version/reserved words. */
    monitor_encode_system(config);
    fprintf(stderr, "Monitor typewriter save payload staged: slot=%u stage=%u room=%u position=%u player=%u checksum=0x%08x\n",
            slot, (unsigned)(uint8_t)sys->stg_no, (unsigned)(uint8_t)sys->rom_no,
            (unsigned)(uint8_t)sys->pos_no, player, monitor_u32(payload + 0x834));
    const double storage_begin=typewriter_wall_ms();
    /* Never replace a slot with a payload that Load would reject. */
    if (!recvx_typewriter_slot_fields_valid(payload, sizeof(payload)) ||
        recvx_save_store_write_system(config, sizeof(config)) != 0 ||
        recvx_save_store_write_slot(slot, payload, sizeof(payload)) != 0) {
        recvx_typewriter_menu_complete(&typewriter_menu, 0);
        fprintf(stderr, "Monitor typewriter write rejected: slot=%u live_items=retained save_count=retained\n", slot);
        return 1;
    }
#ifndef RECVX_DISTRIBUTION
    fprintf(stderr, "Monitor native save files committed: slot=%u directory=%ls system=true slot=true\n",
            slot, recvx_save_store_directory());
#endif
    fprintf(stderr,"Typewriter native write: slot=%u elapsed_ms=%.3f\n",slot,typewriter_wall_ms()-storage_begin);
    recvx_save_store_write_outfits(slot,payload,sizeof(payload),recvx_monitor_outfits());
    sys->save_ct = save_count;
    if (midpoint_save) sys->event_flags[1] &= ~0x80u;
    memcpy(sys->itm, saved_items, sizeof(saved_items));
    sys->ply_stflg[player] = player_stflg;
    sys->ply_wno[player] = player_weapon;
    /* Publish the same narrowed HP bytes that were committed to SAVEFILE. */
    memcpy(&sys->ply_hp[player], payload + 0x818 + player * 2u,
        sizeof(sys->ply_hp[player]));
    typewriter_mirror_started = typewriter_wall_ms();
    const int mirror_result = recvx_save_store_mirror_begin(slot, payload, sizeof(payload));
    typewriter_mirror_pending = mirror_result == 3;
    if (!typewriter_mirror_pending) typewriter_mirror_result(slot, mirror_result);
    typewriter_menu.slots[slot].status = RECVX_SAVE_SLOT_READY;
    typewriter_menu.slots[slot].save_count = (uint32_t)save_count;
    typewriter_menu.slots[slot].game_mode = recvx_save_mode(monitor_u32(payload + 0x10));
    typewriter_menu.slots[slot].player = (uint8_t)player;
    typewriter_menu.slots[slot].stage = payload[0x09];
    typewriter_menu.slots[slot].room = payload[0x0a];
    typewriter_menu.slots[slot].save_room = (uint8_t)recvx_typewriter_save_room(payload[0x09], payload[0x0a]);
    fprintf(stderr,"Monitor typewriter handoff: midpoint=%d saved=%u/%u/%u/%u live=%u/%u ribbon=%s count=%d room_owner=retained-until-script-door\n",
        midpoint_save,payload[0x09],payload[0x0a],payload[0x0b],payload[0x0c],
        (unsigned)(uint8_t)sys->stg_no,(unsigned)(uint8_t)sys->rom_no,
        midpoint_save?"retained":"ordinary",save_count);
    if (!recvx_typewriter_menu_complete(&typewriter_menu, 1)) {
        monitor_failure = "typewriter saved row print initialization";
        return 0;
    }
    typewriter_print_midpoint = midpoint_save;
    fprintf(stderr, "Monitor typewriter printing started: slot=%u maximum=%u source_cues=0x80000242/243/244 midi_output=accepting-driver\n",
        slot, typewriter_menu.printing.maximum);
#ifndef RECVX_DISTRIBUTION
    fprintf(stderr, "Monitor typewriter save committed: slot=%u path=%ls stage=%u room=%u position=%u player=%u checksum=0x%08x input=modal-printing\n",
            slot, recvx_save_store_directory(), (unsigned)sys->stg_no,
            (unsigned)sys->rom_no, (unsigned)sys->pos_no, player, monitor_u32(payload + 0x834));
#endif
    return 1;
}

int recvx_monitor_door_tick(void)
{
    if (!sys || !source) {
        monitor_failure = "Door task without host session";
        return 0;
    }
    if (monitor_sound_bank_status()) {
        monitor_failure = "Door task retained shared sound prefix; session retirement required";
        return 0;
    }
    if (monitor_phase == 9u && room_sound_resume.generation == room_resource_generation &&
        !room_sound_resume.door && !room_sound_resume.complete) {
        /* bhSysCallDoordemo no-model case11: bound resources have no MPAC/GPU
         * borrower. An InitEvent door callback stays pending until Game resumes. */
        /* This synthetic task11 slot is attached after FinishRoom, with no
         * outgoing door/texture borrower. Its pending callback is the incoming
         * ten-tick reveal, not a departure fade to wait for. */
        if (!door_resource && !door_frame_valid) {
            sys->door_mode = 11;
            sys->ts_flg |= 0x800u;
        }
        return 1;
    }
    if (!(sys->cb_flg & 0x1u) && !sys->door_demo_mode)
        return 1;
    /* Completed host owner remains identifiable until the next interaction
       resets mode0. A stale scheduled slot must not republish source fade,
       task gates or player state after callback retirement. */
    if (sys->door_demo_mode == 2u)
        return 1;
    /* Door departure closes bhSetPad (sp_flg lacks 0x20), so gameplay
     * pad_on is zero and pad_ps may be an old examine edge. Borrow only
     * the completed host peripheral. Latch across departure fade/audio
     * waits without polling Pad again or enabling gameplay underneath it. */
    if (sys->door_demo_mode == 1u && sys->door_mode != 11u && !door_cinematic_complete) {
        const PDS_PERIPHERAL *peripheral = title_return_owner.active ? NULL : recvx_pad_peripheral();
        if (peripheral) {
            uint32_t actions = 0;
            if (!recvx_game_pad_actions(peripheral, (unsigned)sys->keytype, sys->gm_flg, &actions)) {
                monitor_failure = "door skip functional Pad mapping";
                return 0;
            }
            if (!door_skip_mode) door_skip_input |= actions & ~door_skip_previous_actions;
            door_skip_previous_actions = actions;
        } else {
            door_skip_previous_actions = 0;
        }
    }
    if (!sys->door_demo_mode) {
        unsigned entry = 0;
        const char *name = NULL;
        if (!monitor_room_archive_entry(sys->door_stage, sys->door_room, &entry, &name)) {
            monitor_failure = "bhSysCallDoordemo target room mapping";
            fprintf(stderr, "Door request rejected: target=%u/%u/%u type=%u reason=room-mapping\n",
                (unsigned)sys->door_stage, (unsigned)sys->door_room,
                (unsigned)sys->door_position, (unsigned)sys->door_type);
            return 0;
        }
        if (sys->door_type!=255u && !door_present) {
            monitor_failure="bhControlDoor frame presenter required before departure";return 0;
        }
        uint32_t departure_actions = 0;
        if (!recvx_game_pad_actions(title_return_owner.active ? NULL : recvx_pad_peripheral(), (unsigned)sys->keytype,
                sys->gm_flg, &departure_actions)) {
            monitor_failure = "door departure functional Pad mapping";
            return 0;
        }
        /* bhStartDoorDemo case 0 publishes pos_no before the next SCD1.
         * For a new entrance in the same RDX, bhCmpB must see it even
         * while native door preparation waits. Otherwise the old entrance
         * can restart the lift and consume its arrival flag. Keep the
         * live placement and resource identity until Monitor attaches. */
        if (room_view.text_archive_entry == entry + 1u &&
            sys->door_position < room_runtime.state.position_count &&
            event_runtime.position_number != sys->door_position) {
            fprintf(stderr, "Door event entry: caller=bhStartDoorDemo room=%u/%u "
                "generation=%llu position=%u->%u timer=%u\n",
                (unsigned)sys->door_stage, (unsigned)sys->door_room,
                (unsigned long long)room_resource_generation,
                (unsigned)event_runtime.position_number, (unsigned)sys->door_position,
                (unsigned)event_runtime.timer);
            event_runtime.position_number = sys->door_position;
        }
        const uint32_t pending = monitor_pending_word();
        if (pending || sys->mn_setct != 0 || sys->mn_md != 0u ||
            door_arena_request.valid || sound_bank_owner.phase == RECVX_MONITOR_SOUND_FAILED) {
            /* ArmsItemChange can precede SetDoorCall in one source scenario.
             * Task20 must finish the older kind3 before native departure
             * suppresses it for the fade and hands the arena to kind2. */
            if (monitor_phase == 9u && !monitor_dispatching && !door_arena_request.valid &&
                !queued_weapon_failure && (sys->tk_flg & 0x100000u) &&
                !(sys->ts_flg & 0x100000u)) {
                const uint32_t head = sys->mn_stack[0];
                const int weapon_pending = pending == 3u && sys->mn_setct == 0 && !sys->mn_md;
                const int weapon_queued = !pending && sys->mn_setct == 1 &&
                    (head & 0xffff00ffu) == 3u && (head >> 8) <= 3u &&
                    (!sys->mn_md || sys->mn_md == head);
                if (weapon_pending || weapon_queued) return 1;
            }
            monitor_failure = "bhStartDoorDemo SYS queue occupied before departure";
            fprintf(stderr, "Door departure rejected: boundary=door.departure.monitor-queue "
                "target=%u/%u/%u generation=%llu pending=0x%08x active=0x%08x count=%d tasks=0x%08x suppressed=0x%08x\n",
                (unsigned)sys->door_stage, (unsigned)sys->door_room, (unsigned)sys->door_position,
                (unsigned long long)room_resource_generation, pending, sys->mn_md, sys->mn_setct,
                sys->tk_flg, sys->ts_flg);
            return 0;
        }
        const int bank_pending = recvx_monitor_sound_bank_pending();
        if (bank_pending < 0) {
            monitor_failure = "bhStartDoorDemo retained shared sound transfer";
            return 0;
        }
        /* Resume our pre-publication read/header/FX owner even while its own
         * shared reservation reports pending. Foreign sound work still waits. */
        if ((bank_pending || (sys->sdm_flg & 1u)) &&
            !(door_resource_pending.active &&
              sound_bank_owner.kind == RECVX_MONITOR_SOUND_DOOR)) return 1;
        if (!monitor_preflight_door_position())
            return 0;
        RecvxDoorResource *const departure_resource = door_resource;
        const int prepared_door = monitor_prepare_door_resource();
        if (prepared_door == 2) return 1;
        if (!prepared_door) return 0;
        const int door_published = door_resource != departure_resource;
        /* Command 2 consumes ReqFadeBgmNo. Remember whether the source
         * script had already stopped its track without a deferred request. */
        const unsigned bgm_stop = CurrentBgmNo == -1 && !ReqFadeBgmNo;
        fprintf(stderr, "Door departure music: room=%d/%d/%d target=%u/%u flags=0x%08x track=%d request=%d\n",
            sys->stg_no, sys->rom_no, sys->rcase, (unsigned)sys->door_stage, (unsigned)sys->door_room,
            sys->room_flags, CurrentBgmNo, ReqFadeBgmNo);
        /* Execute original command2 on the persistent sound owner. Its BGM
         * request clear and accepted per-port fades survive a later refusal;
         * screen/task/input gates still publish only after audio accepts. */
        if (recvx_game_sound_room_departure(&game_sound_context)) {
            recvx_game_sound_discard_door(door_sound_stage);
            door_sound_stage = NULL;
            /* Type255 bypass did not publish a replacement to restore. */
            if (door_published) {
                recvx_door_resource_destroy(door_resource);
                door_resource = door_previous_resource;
                door_procedures = door_previous_procedures;
                door_previous_resource = NULL;
                memset(&door_previous_procedures, 0, sizeof(door_previous_procedures));
            }
            monitor_failure = "bhStartDoorDemo departure sound command2";
            return 0;
        }
        /* The room loader and attachment are the same validated Monitor
         * seams used at startup. The door task owns the transition boundary;
         * it does not claim the full PS2 door cinematic implementation. */
        door_loading_gate.valid = 1;
        door_loading_gate.sound_prefix = 0;
        door_loading_gate.bgm_stop = bgm_stop;
        door_loading_gate.phase = monitor_phase;
        door_loading_gate.tasks = sys->tk_flg;
        door_loading_gate.suppressed = sys->ts_flg;
        door_loading_gate.special = sys->sp_flg;
        door_loading_gate.pad_on = sys->pad_on;
        door_loading_gate.pad_press = sys->pad_ps;
        door_loading_gate.mode = sys->door_mode;
        door_loading_gate.demo_mode = sys->door_demo_mode;
        door_loading_gate.fade_pbk = sys->fade_pbk;
        door_loading_gate.fade_callback = sys->cb_flg & 0x2u;
        door_loading_gate.fade_ct = sys->fade_ct;
        door_loading_gate.fade_hkn = sys->fade_hkn;
        door_loading_gate.fade_an = sys->fade_an;
        door_loading_gate.fade_rn = sys->fade_rn;
        door_loading_gate.fade_gn = sys->fade_gn;
        door_loading_gate.fade_bn = sys->fade_bn;
        door_loading_gate.fade_ao = sys->fade_ao;
        door_loading_gate.fade_ro = sys->fade_ro;
        door_loading_gate.fade_go = sys->fade_go;
        door_loading_gate.fade_bo = sys->fade_bo;
        door_loading_gate.fade_ap = sys->fade_ap;
        door_loading_gate.fade_rp = sys->fade_rp;
        door_loading_gate.fade_gp = sys->fade_gp;
        door_loading_gate.fade_bp = sys->fade_bp;
        door_skip_input = 0;
        door_skip_previous_actions = departure_actions;
        sys->door_demo_mode = 1;
        sys->door_mode = 7;
        door_room_load_pending = 1;
        door_room_load_stage = sys->door_stage;
        door_room_load_room = sys->door_room;
        monitor_phase = 7;
        /* Both ordinary and skipped doors publish source kind2. Its original
         * SYS switch owns sdm preparation and the later pending mode4 handoff. */
        if (!monitor_queue_publish(2u, "bhStartDoorDemo.case0")) {
            fprintf(stderr, "Door room request publish rejected: target=%u/%u generation=%llu reason=%s\n",
                door_room_load_stage, door_room_load_room,
                (unsigned long long)room_resource_generation,
                monitor_failure ? monitor_failure : "queue-owner-occupied");
            recvx_game_sound_room_departure_task_result(&game_sound_context, 0);
            return 0;
        }
    if((unsigned)sys->gm_mode<3u && !merc_title_session && !title_return_owner.active &&
       event_runtime.room==&room_runtime &&
       event_runtime.flags[3].words==sys->edit_flags)
        recvx_event_departure_deaths(&event_runtime);
        merc_practice_depart();
        fprintf(stderr, "Door room request published: target=%u/%u mode=0x%08x owner=SYS\n",
            door_room_load_stage, door_room_load_room, monitor_pending_word());
        sys->tk_flg |= 0x800u;
        sys->ts_flg &= ~0x800u;
        /* bhSetDoorDemo/bhStartDoorDemo retain the independent 0x200
           special-task bit while replacing the ordinary loading gate. */
        sys->sp_flg = 0x48u | (sys->sp_flg & 0x200u);
        /* bhStartDoorDemo case0: source departure fade and task gate.  The
         * actual DoorProc draw/sound loop remains a separate owner; do not
         * clear the pending MPAC or synthesize completion here. */
        bhSetScreenFade(0xff000000u, 10.0f);
        sys->ts_flg |= 0x100000u;
        sys->ts_flg &= ~0x800u;
        sys->pad_on = sys->pad_ps = 0;
        recvx_game_sound_room_departure_task_result(&game_sound_context, 1);
        fprintf(stderr, "Door room resource selected: archive=RDX_LNK.AFS entry=%u name=%s departure_fade=10 task_gate=0x100000\n",
            entry, name);
    }
    /* The real dispatcher suppresses Monitor at bit20. Release that task
     * from the door owner after the fade callback, otherwise a direct-call
     * probe can pass while production never reaches phase7. */
    /* Source Doordemo cases2/10 close Game/Event after departure fade for
     * both MPAC and no-model transitions. Keep this gate across room/audio
     * waits and attachment, until the destination owner accepts its reveal. */
    if (door_room_load_pending && !(sys->cb_flg & 0x2u))
        sys->ts_flg |= 0x180u;
    if (door_room_load_pending && !(sys->cb_flg & 0x2u) &&
        door_resource && !door_cinematic_complete) {
        /* The reference re-cvx-patches bypasses bhControlDoor and its
         * completion wait.  Apply the same decision at the native owner's
         * boundary, after target resources and departure audio have been
         * accepted, so room attach and retirement still follow the source
         * task. The raw input latch also retains taps during departure fade. */
        const uint32_t valid_input = door_skip_input;
        if (door_skip_mode > 0 || (door_skip_mode == 0 && valid_input)) {
            uint32_t closing_list = 0;
            if (recvx_door_skip_close_prepare(door_resource, &door_procedures, &closing_list)) {
                monitor_failure = "door skip authored closing continuation required";
                return 0;
            }
            if (door_sound_stage) {
                const int requested = monitor_sound_request_door();
                if (requested == RECVX_GAME_SOUND_WAITING) return 1;
                if (requested) {
                    monitor_failure = "door skip departure sound request3";
                    return 0;
                }
            }
            {
                const int pending = recvx_monitor_sound_bank_pending();
                if (pending < 0) {
                    monitor_failure = "door skip departure sound transfer retained";
                    return 0;
                }
                if (pending) return 1;
            }
            /* The old room still owns playback here. Do not retire a track
             * started by the destination initializer or advance the ADX clock. */
            if (monitor_phase == 7 && door_loading_gate.valid && door_loading_gate.bgm_stop &&
                recvx_game_sound_finish_skipped_bgm()) {
                monitor_failure = "bhControlDoor skipped BGM stop";
                return 0;
            }
            sys->pad_on = sys->pad_ps = 0;
            door_procedures.status |= 0x40u;
            door_cinematic_complete = 1;
            door_skipped = 1;
            door_skip_close_list = closing_list;
            door_skip_input = 0;
            fprintf(stderr,
                "Door cinematic skipped: mode=%s input=0x%08x source_owner=door-resource "
                "completion=accepted closing_sound=0x%08x delivery=destination-attach\n",
                door_skip_mode > 0 ? "global" : "input", valid_input, closing_list);
        }
        if (door_cinematic_complete)
            goto door_cinematic_after_frame;
        if (!door_present) {
            monitor_failure="bhControlDoor frame presenter required";
            return 0;
        }
        if (door_sound_stage) {
            const int requested=monitor_sound_request_door();
            if (requested==RECVX_GAME_SOUND_WAITING) return 1;
            if (requested) {monitor_failure="RequestDoorSoundBank request3";return 0;}
        }
        {
            const int pending = recvx_monitor_sound_bank_pending();
            if (pending < 0) {
                monitor_failure = "RequestDoorSoundBank transfer retained";
                return 0;
            }
            if (pending) return 1;
        }
        RecvxDoorFrame staged;
        char error[192]={0};
        if (recvx_door_frame_prepare(door_resource,&door_procedures,&staged,error,sizeof(error))) {
            monitor_failure="bhControlDoor staged model/view/fade/light";return 0;
        }
        if (!door_resource->generation || (door_gpu_borrow.resource &&
            (door_gpu_borrow.resource!=door_resource || door_gpu_borrow.disc!=source ||
             door_gpu_borrow.generation!=door_resource->generation))) {
            monitor_failure="bhControlDoor GPU resource identity changed";return 0;
        }
        door_gpu_borrow.resource=door_resource;door_gpu_borrow.disc=source;
        door_gpu_borrow.generation=door_resource->generation;
        if (door_present(door_present_context,door_resource,&staged)) {
            /* Fallible GPU submission cannot consume pose/time or audio. */
            monitor_failure="bhControlDoor frame presentation pending";return 1;
        }
        if (staged.puru_sound_number) {
            if (recvx_system_sound_prepare_sys_se((unsigned short)staged.puru_sound_number) ||
                (staged.puru_vibration_requests &&
                 recvx_system_sound_prepare_game_vibration(2, (int)staged.puru_vibration_number))) {
                monitor_failure="Puru1 sound/vibration owner pending";return 1;
            }
        }
        const int delivered=recvx_door_sound_deliver(staged.entry_status,
            &staged.procedures.status,&staged.procedures.sound_timing,
            recvx_game_sound_accept_door_batch,NULL);
        if (delivered==RECVX_GAME_SOUND_WAITING) return 1;
        if (delivered) {monitor_failure="bhControlDoor ordered bank1 delivery";return 0;}
        if (staged.puru_sound_number &&
            recvx_system_sound_call_sys_se(NULL, (unsigned short)staged.puru_sound_number)) {
            monitor_failure="Puru1 system sound delivery";return 1;
        }
        for (unsigned i=0; i<staged.puru_vibration_requests; ++i)
            if (recvx_system_sound_start_game_vibration(2, (int)staged.puru_vibration_number)) {
                monitor_failure="Puru1 repeated vibration delivery";return 1;
            }
        recvx_door_frame_commit(door_resource,&door_procedures,&staged);
        door_frame=staged;door_frame_valid=1;
        if ((door_resource->parameters.view_number == 4u || door_resource->parameters.view_number == 3u) &&
            door_trace_phase != staged.procedures.staircase.phase) {
            door_trace_phase = staged.procedures.staircase.phase;
            fprintf(stderr,
                "Door staircase frame owner: time=%d phase=%u status=0x%08x "
                "camera=%.3f,%.3f,%.3f angles=%d,%d,%d draw=%u fade=%u "
                "owner=door-resource\n",
                staged.procedures.time, staged.procedures.staircase.phase,
                staged.procedures.status,
                staged.procedures.staircase.position[0],
                staged.procedures.staircase.position[1],
                staged.procedures.staircase.position[2],
                staged.procedures.staircase.angles[0],
                staged.procedures.staircase.angles[1],
                staged.procedures.staircase.angles[2],
                staged.draw_model, staged.fade_draw.requested);
        }
        if (!(door_procedures.status&0x40u)) return 1;
        door_cinematic_complete=1;
        fprintf(stderr,"Door cinematic completed: source_time=%d status=0x%08x completion=FadeProc1 frame=accepted sound=accepted scanout=unverified\n",
            door_procedures.time,door_procedures.status);
    }
door_cinematic_after_frame:
    if (door_room_load_pending && monitor_phase == 7 && !(sys->cb_flg & 0x2u) &&
        (!door_resource || door_cinematic_complete))
        sys->ts_flg &= ~0x100000u;
    if (monitor_phase < 9) {
        /* bhSysCallMonitor owns the resource/attachment phases. The door
         * slot only publishes the target ids after phase 7 has parsed the
         * target room, before phase 8 binds placement and event owners. */
        if (monitor_phase >= 8) {
            sys->stg_no = (char)sys->door_stage;
            sys->rom_no = (char)sys->door_room;
            sys->pos_no = sys->door_position;
        }
        return 1;
    }
    /* The destination attach may finish while the source DoorProc is still
       running.  Keep the staged door resource, its camera and its accepted
       frame alive until the source completion bit is published; otherwise
       the ordinary room camera replaces the staircase view on the first
       attached tick. */
    if (door_resource && !door_cinematic_complete) {
        fprintf(stderr,
            "Door cinematic still active after target attach: source_time=%d "
            "status=0x%08x frame=retained camera_owner=door staircase=%u\n",
            door_procedures.time, door_procedures.status,
            (door_resource->parameters.view_number == 4u || door_resource->parameters.view_number == 3u) ? 1u : 0u);
        return 1;
    }
    if (door_skipped && door_skip_close_list) {
        const RecvxDoorSoundRequest close = {door_skip_close_list, 0};
        const int delivered = recvx_game_sound_accept_door_batch(NULL, &close, 1);
        if (delivered == RECVX_GAME_SOUND_WAITING) return 1;
        if (delivered) {
            monitor_failure = "door skip arrival closing sound";
            return 0;
        }
        unsigned target_entry = 0;
        const char *target_name = NULL;
        monitor_room_archive_entry(sys->door_stage, sys->door_room, &target_entry, &target_name);
        fprintf(stderr, "Door skip arrival closing sound owned: number=0x%08x target=%s bank=MPAC-selected delivery=Vsync-pending\n",
            door_skip_close_list, target_name ? target_name : "unmapped");
        door_skip_close_list = 0;
        door_skip_close_fade_pending = 1;
    }
    if (door_skip_close_fade_pending) {
        RecvxDoorSoundSnapshot sound = {0};
        if (recvx_game_sound_door_snapshot(&sound)) {
            monitor_failure = "door skip closing sound owner snapshot";
            return 0;
        }
        /* Do not fade before the queued start/CHG publishes its control state.
           Com_ExecRoomFadeIn retires slot2 with the source rate250; otherwise
           a long closing list can hold the next door bank for several seconds. */
        if (sound.pending_commands) return 1;
        if (recvx_game_sound_room_arrival_door_fade()) {
            monitor_failure = "door skip arrival closing fade";
            return 0;
        }
        door_skip_close_fade_pending = 0;
    }
    if (sys->door_mode != 11u) {
        if (!monitor_door_gpu_retire()) return 1;
        sys->door_mode = 11;
        /* Source completion and room attachment are both accepted. Bank1 keeps
         * its own release tails on the shared service after model retirement. */
        recvx_game_sound_discard_door(door_sound_stage);
        door_sound_stage = NULL;
        recvx_door_resource_destroy(door_resource);
        door_resource = NULL;
        door_frame_valid=door_cinematic_complete=0;
        door_trace_phase=UINT_MAX;
        memset(&door_procedures, 0, sizeof(door_procedures));
        /* Source case6/11 completion follows actual checked GPU retirement. */
        sys->ts_flg |= 0x800u;
        sys->ts_flg &= ~0x100000u;
    }
    if (room_sound_resume.generation != room_resource_generation ||
        !room_sound_resume.complete) return 1;
    /* room.c::bhStartDoorDemo case1 publishes the five-tick reveal only
       after the destination attach owner completes. Game advances it. */
    bhSetScreenFade(0,5.0f);
    sys->fade_pbk=0;
    sys->cb_flg &= ~0x1u;
    /* bhStartDoorDemo case 1 restores the complete source task gate only
     * after Monitor has finished attaching the destination room. */
    sys->sp_flg = UINT32_MAX;
    /* Original case1 calls bhCheckCut(1) immediately after opening sp_flg.
     * Keep this after accepted attach/audio/GPU retirement, before admitting
     * the first destination Game draw or retiring the reveal callback. */
    if (!monitor_publish_entry_cut("bhStartDoorDemo.case1/bhCheckCut(1)"))
        return 0;
    sys->door_demo_mode = 2;
    /* The door callback is a one-shot source gate.  Do not leave its
     * player-action lock latched after the room transaction is published;
     * otherwise the next examine scan is rejected by bhControlPlayer. */
    player_action_work.status &= ~0x80000000u;
    player_stflg &= ~0x80000000u;
    sys->ts_flg |= 0x800u;
    /* Destination attach can now release the Monitor loading task. */
    sys->ts_flg &= ~0x100180u;
    fprintf(stderr, "Door room transaction published: new=%d/%d/%d position=%d mode=bounded-native-room-transition\n",
        (int)sys->stg_no, (int)sys->rom_no, (int)sys->pos_no, (int)sys->door_mode);
    return 1;
}

void recvx_monitor_set_claire_costume_override(int costume)
{
    claire_costume_override = costume == 0 || costume == 1 ? costume : -1;
}

RecvxPlayerAppearance recvx_monitor_selected_appearance(void)
{
    return player_appearance;
}

void recvx_monitor_set_player_appearance(RecvxPlayerAppearance appearance)
{
    player_appearance = appearance;
}

void recvx_monitor_set_door_skip_always(int enabled)
{
    door_skip_mode = enabled < 0 ? -1 : enabled != 0;
    if (door_skip_mode) door_skip_input = 0;
    fprintf(stderr, "Door skip mode: %d\n", door_skip_mode);
}

int recvx_monitor_door_skip_always(void)
{
    return door_skip_mode > 0;
}

int recvx_monitor_door_active(void)
{
    return sys && sys->door_demo_mode == 1u && (sys->cb_flg & 1u);
}

/* Options, goto and --goto all use the same admission and the original
 * bhSetDoorDemo prefix. Never manufacture an actor, story flags or equipment. */
int recvx_monitor_travel_practice(void) { return monitor_travel_practice; }

/* Choose the same entrance as the current story door for menu defaults.
 * Explicit case selection and console requests retain their exact addresses. */
unsigned recvx_monitor_travel_suggest(unsigned index, unsigned position)
{
    const RecvxRoomDirectoryEntry *entry = recvx_room_directory_entry(index);
    if (!sys || sys->gm_mode == 3 || !entry || entry->stage != 1u || entry->room != 12u ||
        position != 1u || room_view.text_archive_entry != 60u) return index;
    /* US/JP RM3091 scd1. Ck(259,clear) nests Ck(191,clear).
     * Match the actual three RoomSoundCase/RoomCaseNo/SetDoorCall arms. */
    static const uint8_t branch[] = {
        1,46,4,1,3,1,0,1, 1,22,4,1,191,0,0,1, 0x93,0,
        0xb6,0,0x37,0,0x33,0,0,0,1,12,1,32, 2,16,0x93,0,
        0xb6,1,0x37,1,0x33,0,0,0,1,12,1,32, 2,14,
        0xb6,2,0x37,2,0x33,0,64,0,1,12,1,32
    };
    if (!event_initialized || !event_runtime.data ||
        event_runtime.size < 0x202u + sizeof(branch) ||
        memcmp(event_runtime.data + 0x202u, branch, sizeof(branch))) return index;
    const unsigned selected = (sys->event_flags[8] & 0x10000000u) ? 2u :
        (sys->event_flags[5] & 1u) ? 1u : 0u;
    const int target = recvx_room_directory_find(1u,12u,selected);
    return target >= 0 && recvx_monitor_travel_destination((unsigned)target) ?
        (unsigned)target : index;
}

int recvx_monitor_travel_destination(unsigned index)
{
    const RecvxRoomDirectoryEntry *entry = recvx_room_directory_entry(index);
    if (!sys || merc_title_session || !entry || !recvx_room_travel_visible(index) || (unsigned)sys->gm_mode > 3u) return 0;
    if (sys->gm_mode != 3) return entry->chapter != 5u;
    /* RM5500 is character selection. All five final arenas are available
     * for practice. RM5710 still owns its natural contestant-specific exit. */
    return entry->chapter == 5u;
}

static int monitor_travel_live(void)
{
    return sys && source && !title_return_owner.active && !(sys->ss_flg & 0x400000u) &&
        !monitor_failure && !retry_loading && monitor_phase == 9u && event_initialized &&
        room_resource_generation && recvx_monitor_room_ready() && !recvx_monitor_ranking_frame(NULL) &&
        (unsigned)sys->gm_mode <= 3u && (sys->gm_mode != 3 ||
            (battle_view >= 0 && sys->stg_no == 5 && sys->rom_no != 50));
}

/* Travel and mode links both borrow the normal door owner. The caller
 * checks session, source generation and permission to use the destination. */
static int monitor_travel_blocked(void)
{
    return !(sys->tk_flg & 0x80u) || (sys->ts_flg & 0x180u) || (sys->cb_flg & 0x04000086u) ||
        recvx_monitor_options_active() || recvx_monitor_pointer_modal() || inventory_active ||
        item_box_resume.active || typewriter_active || recvx_monitor_map_frame() ||
        recvx_monitor_gameover_draw() || !recvx_monitor_room_frame_ready() ||
        !player_initialized || !player_host || room_runtime.event_camera_active ||
        !recvx_player_control_gate(sys->sp_flg, player_stflg) || !player_gameplay_input_active() ||
        player_actor.mode[0] != 1u || player_actor.mode[1] || player_action_work.stair_pending ||
        player_action_work.door_pending || (event_runtime.player_sleep_count && *event_runtime.player_sleep_count) ||
        monitor_pending_word() || sys->mn_setct || sys->mn_md || door_arena_request.valid ||
        queued_weapon_handle || queued_weapon_data || queued_weapon_host || player_read_handle ||
        room_sound_resume.generation != room_resource_generation || !room_sound_resume.complete ||
        room_sound_resume.failure || recvx_monitor_sound_bank_pending() ||
        recvx_game_sound_bank_pending() || (sys->sdm_flg & 1u);
}

static void monitor_travel_publish(unsigned stage, unsigned room, unsigned room_case,
    unsigned position, const RecvxRoomRoute *target_route)
{
    const RecvxDoorRequest request = {0u, (uint8_t)stage,
        (uint8_t)room, (uint8_t)position, 255u};
    /* A practice door bypasses the origin script. Publish the selected
     * entrance's independent SoundCase once, only after successful preflight.
     * FinishRoom owns the destructive read, transfer waits and retirement. */
    const int sound_case = target_route->sound_case;
    recvx_game_sound_set_room_case(sound_case);
    sys->rcase = (char)room_case;
    monitor_apply_door_request(&request, &player_stflg, &sys->state_flags, 0);
    player_action_work.status = player_stflg;
}

#include "mercenaries_practice.inc"

int recvx_monitor_teleport_request(unsigned stage, unsigned room, unsigned room_case,
    unsigned position)
{
    if (monitor_teleport.state == 2u || monitor_teleport.state == 3u)
        return monitor_teleport.reason = -3;
    if (!monitor_travel_live()) return monitor_teleport.reason = -1;
    if (sys->door_demo_mode == 1u || (sys->cb_flg & 1u) || door_room_load_pending)
        return monitor_teleport.reason = -2;
    const int index = recvx_room_directory_find(stage, room, room_case);
    const RecvxRoomRoute *route = index < 0 ? NULL : recvx_room_route((unsigned)index);
    if (!route || position >= route->positions || !recvx_monitor_travel_destination((unsigned)index))
        return monitor_teleport.reason = -4;
    monitor_teleport.reason = 0;
    monitor_teleport.state = 2u;
    monitor_teleport.stage = stage;
    monitor_teleport.room = room;
    monitor_teleport.room_case = room_case;
    monitor_teleport.position = position;
    monitor_teleport.index = (unsigned)index;
    monitor_teleport.generation = room_resource_generation;
    monitor_teleport.mode = sys->gm_mode;
    monitor_teleport.frames = 0;
    fprintf(stderr, "Teleport queued: target=%u/%u/%u pos=%u generation=%llu mode=%d\n",
        stage, room, room_case, position, (unsigned long long)room_resource_generation, sys->gm_mode);
    return 0;
}

static int monitor_travel_stop(const char *why)
{
    const int issued = monitor_teleport.state == 3u;
    fprintf(stderr, "Monitor boundary=room.travel caller=bhSetDoorDemo target=%u/%u/%u pos=%u "
        "source_generation=%llu generation=%llu frames=%u phase=%u prefix=%s reason=%s\n",
        monitor_teleport.stage, monitor_teleport.room, monitor_teleport.room_case,
        monitor_teleport.position, (unsigned long long)monitor_teleport.generation,
        (unsigned long long)room_resource_generation, monitor_teleport.frames, monitor_phase,
        issued ? "retained" : "untouched", why);
    monitor_teleport.state = issued ? 6u : 5u;
    return -1;
}

int recvx_monitor_teleport_service(void)
{
    if (!sys || !source) return 0;
    if (monitor_teleport.state == 3u) {
        /* InitEvent can already have changed live rcase. Match the RDX that
         * actually published, including for re-entry to the same room. */
        if (room_resource_generation != monitor_teleport.generation &&
            sys->door_demo_mode == 2u && recvx_monitor_room_ready() &&
            room_view.text_archive_entry == monitor_teleport.index + 1u) {
            monitor_teleport.state = 4u;
            fprintf(stderr, "Teleport attached: target=%u/%u/%u pos=%u generation=%llu\n",
                monitor_teleport.stage, monitor_teleport.room, monitor_teleport.room_case,
                monitor_teleport.position, (unsigned long long)room_resource_generation);
            return 3;
        }
        /* The original prefix also writes player flags and Pad gates. There
         * is no partial rollback after it has run. */
        if (++monitor_teleport.frames > 900u) return monitor_travel_stop("attach-timeout");
        return 2;
    }
    if (monitor_teleport.state != 2u) return 0;
    if (!monitor_travel_live() || room_resource_generation != monitor_teleport.generation ||
        sys->gm_mode != monitor_teleport.mode || !recvx_monitor_travel_destination(monitor_teleport.index) ||
        sys->door_demo_mode == 1u || (sys->cb_flg & 1u) || door_room_load_pending)
        return monitor_travel_stop("source-changed");
    /* Allow ADV to release its freeze and fade. Never carry a request across
     * another door, a Load, a retry or a scripted change of contestant. */
    if (monitor_travel_blocked()) {
        if (++monitor_teleport.frames > 180u) return monitor_travel_stop("control-unavailable");
        return 1;
    }
    const RecvxRoomRoute *target_route = recvx_room_route(monitor_teleport.index);
    if (!target_route || monitor_teleport.position >= target_route->positions)
        return monitor_travel_stop("directory/POS");
    char error[160] = {0};
    if (!monitor_destination_preflight(monitor_teleport.stage, monitor_teleport.room,
        monitor_teleport.room_case, monitor_teleport.position, 1, error, sizeof(error)))
        return monitor_travel_stop(error[0] ? error : "destination/POS");
    const int sound_case = target_route->sound_case;
    monitor_travel_publish(monitor_teleport.stage, monitor_teleport.room, monitor_teleport.room_case,
        monitor_teleport.position, target_route);
    merc_practice_retire();
    monitor_travel_practice = 1;
    monitor_teleport.state = 3u;
    monitor_teleport.frames = 0;
    fprintf(stderr, "Teleport issued: source=%d/%d target=%u/%u/%u pos=%u type=255 sound_case=%d "
        "generation=%llu owner=bhSetDoorDemo records=disabled\n", sys->stg_no, sys->rom_no,
        monitor_teleport.stage, monitor_teleport.room, monitor_teleport.room_case,
        monitor_teleport.position, sound_case, (unsigned long long)room_resource_generation);
    return 2;
}

/* Game-over presentation hold.
 * The source enters bhSelectContinue as soon as the script's bhGameOverSet
 * runs, which on PS2 was a hard cut. A severed head needs to be seen: while the
 * hunter decapitation owner still reports a live presentation, the game-over
 * state machine is parked for RECVX_DECAPITATION_HOLD_FRAMES logic ticks
 * (30 Hz, so 90 frames is about three seconds). Nothing else is delayed. */
#define RECVX_DECAPITATION_HOLD_FRAMES 90u
int recvx_monitor_gameover_hold(void)
{
    RecvxHunterDecapitationView view;
    if (!sys || !recvx_room_actor_graph_hunter_decapitation(&room_runtime,&view))return 0;
    unsigned *held_frames=&room_runtime.actor_graph_owner->source.hunter_decapitation.held_frames;
    if (*held_frames==0u)
        fprintf(stderr, "Game over held: decapitation presentation frames=%u hold=%.2fs owner=monitor\n",
            RECVX_DECAPITATION_HOLD_FRAMES, (double)RECVX_DECAPITATION_HOLD_FRAMES/30.0);
    if (*held_frames<RECVX_DECAPITATION_HOLD_FRAMES) {
        ++*held_frames;
        return 1;
    }
    if (*held_frames==RECVX_DECAPITATION_HOLD_FRAMES) {
        ++*held_frames;
        fprintf(stderr, "Game over hold released: frames=%u owner=monitor\n",
            RECVX_DECAPITATION_HOLD_FRAMES);
    }
    return 0;
}

int recvx_monitor_teleport_state(void) { return (int)monitor_teleport.state; }
int recvx_monitor_teleport_reason(void) { return monitor_teleport.reason; }

int recvx_monitor_door_blackout(void)
{
    return recvx_monitor_door_active() && door_skipped;
}

int recvx_monitor_comp_event_tick(void)
{
    if (!sys) return 0;
    if(sp_failure) {monitor_failure=sp_failure;return 0;}
    if (!sp_active || !sp_ready || !sys->com_exp || !(sys->com_flg&1u) ||
        sp_work_generation!=room_resource_generation || sp_generation!=room_resource_generation ||
        !event_runtime.special_event_pending || !(sys->cb_flg&0x400000u)) {
        monitor_failure="sp_evt task/resource request owner required";return 0;
    }
    const unsigned mode=sys->com_md0,phase=sys->com_md1;
    if(mode>=3u) {
        sp_required("sp_evt control mode malformed");monitor_failure=sp_failure;return 0;
    }
    sp_frame.character.active=0;
    sp_frame.count=0;sp_frame.message.count=0;
    memset(&sp_frame.caption,0,sizeof(sp_frame.caption));
    unsigned computer_edge=0;
    if(!recvx_monitor_terminal_open())recvx_monitor_terminal_clear();
    const int pad_busy=((sys->pad_ps|sys->pad_on)&0x180fu)!=0;
    if(sp_key_count && !pad_busy && !(menu_mouse.owner==MouseComputer && menu_mouse.click)) {
        SpWork *ce=sys->com_exp;
        const unsigned cell=sp_keys[0];
        --sp_key_count;
        memmove(sp_keys,sp_keys+1,sp_key_count);
        ce->kx=(short)(cell%10u);ce->ky=(short)(cell/10u);
        computer_edge=0x800u;
    } else if(menu_mouse.owner==MouseComputer && phase==10u && !pad_busy) {
        SpWork *ce=sys->com_exp;
        menu_mouse.owner=MouseNone;
        if(menu_mouse.click==2)computer_edge=0x1000u;
        else if((sys->com_flg&0x10u) && (ce->txflg&8u)) {
            const int x=menu_mouse.x-131,y=menu_mouse.y-287;
            if(x>=0 && x<440 && y>=0 && y<160) {
                ce->kx=(short)(x/44);ce->ky=(short)(y/40);
                if(menu_mouse.click==1)computer_edge=0x800u;
            }
        } else if((ce->txflg&4u) && menu_mouse.click==1)computer_edge=0x800u;
    }
    sys->pad_ps|=computer_edge;
    sp_bhControlSpEvtComputer();
    sys->pad_ps&=~computer_edge;
    if(!recvx_monitor_terminal_open())recvx_monitor_terminal_clear();
    if(mode==2u && !sp_failure)return 1;
    if(!sp_failure) {
        if(mode!=sys->com_md0 || phase!=sys->com_md1)
            fprintf(stderr,"Computer source transition: number=%u mode=%u/%u->%u/%u flags=0x%08x draws=%u\n",
                sys->com_num,mode,phase,sys->com_md0,sys->com_md1,sys->com_flg,sp_frame.count);
        return 1;
    }
    monitor_failure=sp_failure;
    fprintf(stderr,"Native boundary failure: boundary=computer.source caller=bhControlSpEvtComputer "
        "room=%d/%d frame=%d tick=%u task=17 event_task=%d script_pc=0x%x generation=%llu number=%u "
        "mode=%u/%u flags=0x%08x callback=0x%08x partial_writes=retained reason=%s\n",
        sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
        (unsigned long long)sp_generation,sys->com_num,sys->com_md0,sys->com_md1,
        sys->com_flg,sys->cb_flg,sp_failure);
    return 0;
}

const char *recvx_monitor_failure(void)
{
    return monitor_failure ? monitor_failure : "bhSysCallMonitor";
}

unsigned recvx_monitor_player_workspace_bytes(void)
{
    return player_workspace_bytes;
}

int32_t recvx_monitor_player_hp(void)
{
    return player_hp;
}

unsigned recvx_monitor_player_status(void)
{
    return player_stflg;
}

unsigned recvx_monitor_trigger_weapon(void)
{
    if(!sys || !player_host || !player_weapons.initialized ||
       player_weapons.installed_weapon!=(uint8_t)player_weapon || !shoulder_enabled || player_hp<=0 ||
       (shoulder_camera_mode()!=SHOULDER_FOLLOW && !recvx_monitor_scope_active()) || !player_gameplay_input_active())return 0;
    return (uint8_t)player_weapon;
}

/* Read the installed overlay or the active body profile. Never expose a
 * queued appearance request or change the story identity during a swap. */
RecvxPlayerAppearance recvx_monitor_live_appearance(void)
{
    if(!sys || !player_host)return RECVX_PLAYER_APPEARANCE_ORIGINAL;
    if(player_host->appearance_data && recvx_player_appearance_overlay(player_appearance))
        return player_appearance;
    const unsigned profile=monitor_player_profile();
    const unsigned costume=(unsigned)monitor_player_costume(player_appearance);
    if(!player_host->size || player_host->size!=monitor_player_pack_size(profile,costume))
        return RECVX_PLAYER_APPEARANCE_ORIGINAL;
    switch(profile) {
    case 0: return costume==1u ?
        RECVX_PLAYER_APPEARANCE_CLAIRE_RACING : RECVX_PLAYER_APPEARANCE_CLAIRE;
    case 1: return RECVX_PLAYER_APPEARANCE_CHRIS;
    case 2: return RECVX_PLAYER_APPEARANCE_STEVE;
    case 3: return RECVX_PLAYER_APPEARANCE_WESKER;
    default: return RECVX_PLAYER_APPEARANCE_ORIGINAL;
    }
}

int recvx_monitor_cinematic_player(unsigned actor_id, unsigned *first, unsigned *count)
{
    if (!player_host || !player_host->cinematic_story) return 0;
    /* Authored subplayers and the regular non-MASK doubles. Always use the
     * installed story identity, including the deferred player-change window. */
    switch (player_host->cinematic_story - 1u) {
    case 0: if (actor_id != 91u) return 0; break;
    case 1: if (actor_id != 92u && actor_id != 42u) return 0; break;
    case 2: if (actor_id != 93u && actor_id != 43u) return 0; break;
    case 3: if (actor_id != 97u && actor_id != 47u && actor_id != 49u) return 0; break;
    default: return -1;
    }
    if (!first && !count) return 1;
    if (!first || !count) return -1;
    if (player_host->appearance_data || player_host->cinematic_data) {
        *first = player_host->texture_count;
        *count = player_host->appearance.texture_count;
    } else if (recvx_monitor_player_texture_view(0u, first, count)) {
        /* The installed SYSTEM body can select a different TEXLIST on blink. */
        return -1;
    }
    if (!*count || *first > player_gpu_count || *count > player_gpu_count - *first) return -1;
    return 1;
}

char recvx_monitor_player_weapon(void)
{
    return player_weapon;
}

const RecvxPlayerResource *recvx_monitor_player_resource(void)
{
    return player_host;
}

/* FinishRoom may draw before graph attach. Borrow only its published pool
 * owner; this read neither attaches work nor changes the source selection. */
int recvx_monitor_player_texture_view(unsigned model,unsigned *first,unsigned *count)
{
    RecvxActorGraphRoomOwner *owner=room_runtime.actor_graph_owner;
    if(!recvx_monitor_room_ready() || !player_host || !sys)return RECVX_ROOM_REQUIRED;
    if(owner) {
        if(recvx_room_actor_graph_validate(&room_runtime,owner,NULL,0))return RECVX_ROOM_REQUIRED;
    } else {
        owner=enemy_work_owner;
        if(!owner || (owner!=room_actor_graph_slots[0] && owner!=room_actor_graph_slots[1]) ||
            owner->attached || owner->room_binding || !owner->source_initialized ||
            enemy_work!=(unsigned char*)owner->source.actors || sys->enemy_work!=enemy_work ||
            room_player_committed!=room_resource_generation)return RECVX_ROOM_REQUIRED;
    }
    return recvx_room_actor_graph_player_texture_view(owner,player_host,model,first,count);
}

const RecvxPlayerHairObject *recvx_monitor_player_hair(void)
{
    return player_host && player_hair.installed ? &player_hair : NULL;
}

const RecvxPlayerWeaponState *recvx_monitor_player_weapon_state(void)
{
    return player_weapons.initialized ? &player_weapons : NULL;
}

unsigned recvx_monitor_enemy_work_bytes(void)
{
    return enemy_work_bytes;
}

unsigned recvx_monitor_enemy_slots(void)
{
    return enemy_slot_count;
}

unsigned recvx_monitor_item_words(void)
{
    return item_initialized_words;
}

int recvx_monitor_room_ready(void)
{
    /* Departure fade borrows the still-published source room. Phase7 only
     * replaces it after parse acceptance; phase8 remains unavailable. */
    const int published = monitor_phase >= 9 ||
        (monitor_phase == 7 && door_room_load_pending && door_loading_gate.valid);
    return published && monitor_room_publication_matches() && room_runtime.camera.valid &&
           room_runtime.resource != NULL && room_geometry.vertex_count != 0 &&
           room_geometry.index_count != 0 && room_runtime.model_count != 0;
}

unsigned recvx_monitor_room_main_texture_count(void)
{
    return room_main_textures && room_main_texture_generation == room_resource_generation &&
        room_main_gpu_count == room_main_texture_count ? room_main_texture_count : 0;
}

int recvx_monitor_room_reveal_pending(void)
{
    /* FinishRoom authors SYS's reveal before asynchronous entry-bank reads
     * and before InitEvent publishes room_sound_resume. Hold from that commit
     * through the first Game publication, including the pre-InitEvent wait.
     * Door arrival retains its separate source fade. SYS remains the only
     * fade owner; resource/sound completion never restarts its counter. */
    return sys && sys->room_finish_new_game && sys->room_finish_committed &&
        !door_room_load_pending && room_resource_generation != 0 &&
        room_frame_generation != room_resource_generation;
}

/* Fatal diagnostics must distinguish a retired draw view from a room
 * that has never completed Game. Only sample receipts for this generation. */
unsigned recvx_monitor_arrival_flags(void)
{
    if (!room_resource_generation) return 0u;
    unsigned flags = room_frame_generation == room_resource_generation ? 1u : 0u;
    if (room_sound_resume.generation == room_resource_generation) {
        if (room_sound_resume.complete) flags |= 2u;
        if (room_sound_resume.door) flags |= 4u;
    }
    if (native_load_applied) flags |= 8u;
    return flags;
}

int recvx_monitor_room_frame_ready(void)
{
    /* A legal Game wait retires the view before its first-publication
     * generation changes. Readiness requires the published context. */
    return recvx_monitor_draw_view_context() != NULL;
}

uint64_t recvx_monitor_room_generation(void)
{
    return recvx_monitor_room_ready() ? room_resource_generation : 0;
}

const RecvxRoomGeometry *recvx_monitor_room_geometry(void)
{
    return recvx_monitor_room_ready() ? &room_geometry : NULL;
}

const RecvxRoomCameraView *recvx_monitor_room_camera(void)
{
    static RecvxRoomCameraView output;
    if (!recvx_monitor_room_ready() || recvx_camera_project_output(&room_runtime.camera, &output))
        return NULL;
    return &output;
}

const RecvxScreenEffects *recvx_monitor_screen_effects(void) {
    return recvx_monitor_room_ready() && screen_effects.generation==room_resource_generation ? &screen_effects:NULL;
}
const RecvxEffectInstance *recvx_monitor_screen_surface(void) {
    if(!recvx_monitor_screen_effects() || !screen_effects.small_allocated || screen_effects.small_slot<0 || screen_effects.small_slot>=512)return NULL;
    const RecvxEffectInstance *op=&effect_instances.instances[screen_effects.small_slot];
    return (op->flags&1u) && op->id==111u ? op:NULL;
}
int recvx_monitor_screen_visibility(uint64_t generation,const RecvxEffectInstance *surface,int backface) {
    if(!generation || generation!=room_resource_generation ||
       !surface || surface!=recvx_monitor_screen_surface() || (backface!=0 && backface!=1))return 0;
    RecvxEffectInstance *op=&effect_instances.instances[screen_effects.small_slot];
    if(backface)op->status_flags|=0x10u;
    else op->status_flags&=~0x10u;
    return 1;
}
int recvx_monitor_screen_accept(uint64_t generation,uint64_t serial) {
    if(generation!=room_resource_generation || generation!=screen_effects.generation || serial!=screen_effects.request_serial)return 0;
    screen_effects.accepted_serial=serial;screen_effects.refresh=0;return 1;
}

static int monitor_sound_collision(void *context,uint64_t generation,const float camera[3],
    const float position[3],int *attenuation)
{
    (void)context;
    if(!sys || !generation || !recvx_monitor_room_ready() ||
       generation!=room_resource_generation || generation!=game_sound_context.occlusion_generation)
        return -1;
    return recvx_room_actor_graph_sound_collision(&room_runtime,room_runtime.actor_graph_owner,
        camera,position,attenuation);
}

int recvx_monitor_sound_camera_tick(void)
{
    recvx_game_sound_object_context(&game_sound_context,room_resource_generation);
    game_sound_context.camera_valid=0;
    game_sound_context.occlusion_generation=0;
    game_sound_context.sound_collision=NULL;
    /* During a door arrival bhInitEvent runs after FinishRoom/actor attach
     * and before the final sys->room_* publication.  That source initializer
     * already owns the destination camera and can issue enemy sound requests,
     * so accept this narrow pre-publication attachment shape as the same room
     * owner.  Collision consumers still require recvx_monitor_room_ready(). */
    const int attached = sys && room_resource_generation &&
        room_runtime.resource == &room_view && room_view.data == room_expanded &&
        room_runtime.camera.valid && room_geometry.vertex_count != 0 &&
        room_geometry.index_count != 0 && room_runtime.model_count != 0;
    if (!attached) return 1;
    const RecvxRoomCameraView *camera = &room_runtime.camera;
    if (shoulder_camera_mode()!=SHOULDER_OFF && shoulder_live(&shoulder_view))
        camera=&shoulder_view.pose;
    if (!isfinite(camera->px) || !isfinite(camera->py) || !isfinite(camera->pz)) return 0;
    game_sound_context.camera_position[0] = camera->px;
    game_sound_context.camera_position[1] = camera->py;
    game_sound_context.camera_position[2] = camera->pz;
    game_sound_context.camera_angle = camera->ay;
    game_sound_context.game_flags = sys->gm_flg;
    /* bhGetCameraPosition uses the source Y/X/Z basis and negative lens.
     * Keep the old spatial CameraPos snapshot separate in this bounded round. */
    const float offset[3]={cam.ofx,cam.ofy,cam.ofz};
    if(recvx_camera_world_snapshot(camera,offset,game_sound_context.occlusion_camera,NULL))return 0;
    game_sound_context.occlusion_generation=room_resource_generation;
    game_sound_context.sound_collision=monitor_sound_collision;
    game_sound_context.sound_collision_context=NULL;
    game_sound_context.camera_valid = 1;
    memcpy(game_sound_context.player_position, room_runtime.player_state.position,
        sizeof(game_sound_context.player_position));
    return 1;
}

const RecvxRoomResourceView *recvx_monitor_room_resource(void)
{
    return recvx_monitor_room_ready() ? &room_view : NULL;
}

const RecvxRoomRuntimeView *recvx_monitor_room_runtime(void)
{
    return recvx_monitor_room_ready() ? &room_runtime : NULL;
}

int recvx_monitor_object_draw_context(RecvxRoomObjectDrawContext *context)
{
    if (!context || !sys) return 0;
    const RecvxMonitorDrawViewContext *view_context=recvx_monitor_model_draw_view_context();
    if (!view_context) return 0;
    *context = (RecvxRoomObjectDrawContext){view_context->part_flags, view_context->game_flags,
        view_context->camera_flags, view_context->cut, view_context->player_sleep_count,
        view_context->shoulder_view && !view_context->event_camera_active &&
        !view_context->mirror_phase && !view_context->full_heat_scope,recvx_monitor_draw_visibility(view_context)};
    return 1;
}

static int monitor_source_object_draw_context(RecvxRoomObjectDrawContext *context)
{
    if (!context || !sys || !recvx_monitor_room_ready()) return 0;
    /* This is intentionally live: bhSysCallGame uses it before the current
     * draw-view snapshot publishes, so presentation must use the other API. */
    *context = (RecvxRoomObjectDrawContext){sys->pt_flg, sys->gm_flg,
        cam.flg, (uint32_t)cam.ncut, player_sleep_tail, 0, NULL};
    return 1;
}

const RecvxMonitorLightFrame *recvx_monitor_light_frame(void)
{
    return recvx_monitor_room_frame_ready() && light_frame.valid ? &light_frame : NULL;
}

const RecvxMonitorDrawViewContext *recvx_monitor_model_draw_view_context(void)
{
    if(model_capture_view && effect_frame_attempt && model_capture_view->generation==room_resource_generation &&
       recvx_monitor_room_ready())return model_capture_view;
    return recvx_monitor_draw_view_context();
}

const RecvxMonitorDrawViewContext *recvx_monitor_draw_view_context(void)
{
    if (!draw_view_context.valid || !draw_view_context.view_serial ||
        !recvx_monitor_room_ready() ||
        draw_view_context.generation != room_resource_generation ||
        room_frame_generation != room_resource_generation)
        return NULL;
    return &draw_view_context;
}

const RecvxMonitorFullHeatSnapshot *recvx_monitor_full_heat_snapshot(void)
{
    const RecvxMonitorDrawViewContext *view=recvx_monitor_draw_view_context();
    if(!view || !view->full_heat_scope || !view->full_draw_serial ||
       !full_heat_snapshot.valid || full_heat_snapshot.generation!=view->generation ||
       full_heat_snapshot.view_serial!=view->view_serial ||
       full_heat_snapshot.full_draw_serial!=view->full_draw_serial)return NULL;
    return &full_heat_snapshot;
}

const RecvxEventRuntime *recvx_monitor_event_runtime(void)
{
    return recvx_monitor_room_ready() && event_runtime.data ? &event_runtime : NULL;
}

/* Native immutable room-entry checkpoints share this monitor owner. */
#include "room_checkpoint.inc"
#include "gameover_host.inc"
#include "gameover_source.inc"
#include "ranking_host.inc"
#include "event_countdown_host.inc"
