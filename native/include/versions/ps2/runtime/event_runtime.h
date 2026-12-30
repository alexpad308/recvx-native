#ifndef RECVX_EVENT_RUNTIME_H
#define RECVX_EVENT_RUNTIME_H

#include "versions/ps2/runtime/room_resource.h"
#include "versions/ps2/runtime/effect_runtime.h"
#include "versions/ps2/runtime/actor_graph_callbacks.h"
#include "versions/ps2/runtime/message_runtime.h"
#include "game/event_timer.h"
#include "game/event_skip.h"
#include "game/map_busy.h"
#include "game/camera_gate.h"
#include "versions/ps2/content/voice_adx.h"

#ifdef __cplusplus
extern "C" {
#endif

enum RecvxEventResult {
    RECVX_EVENT_DONE = 0,
    RECVX_EVENT_REQUIRED = 1,
    RECVX_EVENT_INVALID = 2,
    RECVX_EVENT_BUDGET = 3
};

/* The event interpreter owns script decoding; the host owns BGM resources and
 * playback. A callback returns 0 only after it has accepted the request,
 * -1 when the service is not available yet, and -2 for an invalid request. */
typedef int (*RecvxEventPlayBgmEx)(void *context, int bgm_number,
                                   int fade_in_rate, int volume);

/* Source bhBGSeOn2/bhBGSeOff2 state owner. These opcodes update the two
 * persistent background-SE slots; the sound service may defer delivery until
 * its normal room-fade/Vsync boundary. */
typedef int (*RecvxEventBackgroundSeOn2)(void *context, uint8_t slot,
                                         uint16_t sound_number);
typedef int (*RecvxEventBackgroundSeOff2)(void *context, uint8_t slot);

/* Host screen-fade service. The callback returns 0 after accepting the
 * source request, -1 while the backend is unavailable, and -2 for invalid
 * host arguments. */
typedef int (*RecvxEventSetFade)(void *context, uint32_t argb,
                                 unsigned duration);

/* Host boundary for bhCallSysSe. The callback receives the source 16-bit
 * system sound number and returns 0 only after accepting the request, -1 when
 * the backend is unavailable, and -2 for an invalid request. */
typedef int (*RecvxEventCallSysSe)(void *context, uint16_t sound_number);

/* StartVibrationEx: 0 accepted (including disabled/absent device),
 * -1 unavailable, -2 malformed. Rejection preserves actuator state. */
typedef int (*RecvxEventStartVibration)(void *context, unsigned attribute,
                                         unsigned pattern);

/* Host boundary for bhVoiceWait. The callback receives the source position
 * selector/index, voice number, playback mode and fade rate after the original
 * consume8/task-stop/model-read prefix. Refusal retains that prefix and is terminal. */
typedef int (*RecvxEventVoiceWait)(void *context, uint8_t position_kind,
                                   uint8_t position_index, uint16_t voice_number,
                                   uint8_t mode, uint16_t fade_rate);

/* Host boundary for bhVoiceOn. The source record has the same fixed-width
 * position/voice fields as bhVoiceWait. The callback owns replacement of any
 * currently active voice after the original task-owned StopVoice prefix.
 * Successful source consumption is not rolled back on host refusal. */
typedef int (*RecvxEventVoiceOn)(void *context, uint8_t position_kind,
                                 uint8_t position_index, uint16_t voice_number,
                                 uint8_t mode, uint16_t fade_rate);

/* Host boundary for bhVoiceStart/ContinuePlayVoice. */
typedef int (*RecvxEventVoiceStart)(void *context);

/* Host boundary for bhVoiceOff. The source record contains one byte and
 * StopVoice receives that byte multiplied by ten. Return 0 only after the
 * host has accepted the stop request, -1 while the service is unavailable,
 * and -2 for an invalid request. */
typedef int (*RecvxEventVoiceOff)(void *context, uint16_t stop_rate);

/* Optional read-only voice clock observer used by diagnostics/subtitle
 * adapters. A missing observer never changes event execution. */
typedef int (*RecvxEventVoiceSnapshot)(void *context,
                                       RecvxVoiceRuntimeSnapshot *snapshot);

/* Pure original ADX play-flag query: slot0 BGM, slot1 voice. Return0 with
 * flag0/1, -1 required, -2 malformed. Paused preloaded voice remains1;
 * all-stop may clear it before the audible fade completes. */
typedef int (*RecvxEventAdxPlayFlag)(void *context,unsigned slot,unsigned *flag);


/* bhEasySESet's source decoder maps GAME_WORK fields without a PS2 ABI cast.
 * A request includes the exact current node-work position after consume16.
 * Return 0 on acceptance, -1 required, -2 malformed. A reached failure retains
 * all accepted playback/control prefixes; the caller must prevent replay. */
typedef struct RecvxEventGameSeRequest {
    int32_t type, slot, sound_number;
    int32_t start_volume, last_volume, start_pan, last_pan, frames;
    uint8_t floor_type, target_kind, target_index, target_node, se_type;
    float position[3];
} RecvxEventGameSeRequest;
typedef int (*RecvxEventPlayGameSe)(void *context, const RecvxEventGameSeRequest *request);
/* bhEneSeOn uses an exact source objP local pose and a direct SE slot. */
typedef int (*RecvxEventPlayEnemySe)(void *context, unsigned slot,
    const float position[3], unsigned number);
/* bhEneSeOff calls the existing single-slot enemy sound owner after both
 * source cursor increments. Return 0 accepted, -1 required, -2 malformed;
 * accepted/failed source prefixes survive task failure and room rebinding. */
typedef int (*RecvxEventStopEnemySe)(void *context, unsigned slot);
/* Operations0=flags,1=volume,2=reset; source operands/cursor retain their widths.
 * Returns0 accepted,-1 required,-2 malformed. No independent event sound state. */
typedef int (*RecvxEventSoundControl)(void *context,unsigned operation,
    int type,int slot,int first,int last,int frames);
/* bhFootSeCall reaches this boundary after consume6 and actual node/floor reads.
 * Use the same complete source sound owner as ordinary footsteps. Flag0 still
 * writes spatial/slot/RequestInfo prefixes and ListNo=-1; it starts no new voice.
 * Return0 accepted,-1 required,-2 malformed; retained prefixes must not replay
 * or become WAITING after a refused delivery. */
typedef int (*RecvxEventCallFootSe)(void *context, unsigned floor_sound,
                                    unsigned type, unsigned enabled,
                                    unsigned actor, const float position[3]);
/* PS2 sound registration seams used by bhInitMidiSlotSet/bhAddObjSe.  The
 * version owner binds the real game-sound implementation; validation probes
 * may bind a recording owner. */
typedef int (*RecvxEventMidiSlotSet)(void *context, unsigned object_slots,
                                     unsigned event_slots);
typedef int (*RecvxEventRegisterObjectSe)(void *context, int object_number,
                                          const float position[3],
                                          int sound_number, int priority);

/* Movie host callbacks. movie_check returns 1 while the source movie worker
 * is active and 0 after terminal completion. Negative values preserve the
 * required/malformed distinction used by other host seams. */
typedef int (*RecvxEventMovieCheck)(void *context);
/* Returns 0 with source GetTimeMoive centiseconds, -1 required, -2 malformed.
 * The decoder's source clock must be evidenced; wall time is not a substitute. */
typedef int (*RecvxEventMovieTime)(void *context, uint32_t *centiseconds);
/* Shared camera continuation. bhCamSet consumes four bytes and writes its
 * CAM_WORK/SYS prefix first; other callers retain their own source order.
 * Mode 0 has a bounded disk selection; mode 1 has NULL selection and requires
 * immediate bhCheckCut restoration. 0 accepted, -1 required, -2 malformed.
 * Late refusal retains accepted writes; never atomic/rollback. */
typedef int (*RecvxEventSetCamera)(void *context, unsigned mode,
                                    const RecvxRoomEventCameraSelection *selection,
                                    char *error, size_t error_size);
/* bhCamYureSet: publish source eye offsets only after projection accepts them.
 * Return 0 accepted, -1 required, -2 malformed; rejection retains the owner. */
typedef int (*RecvxEventCameraOffset)(void *context, const float offset[3]);

/* bhPlayerKaidanMotion / bhKaidanPlayerMotion. After source four-byte
 * consumption, the version owner writes the same player work/ATR stair state.
 * flg selects the authored ascending/descending branch; idx is the room ATR
 * record index. Return 0 accepted, -2 required, -1 malformed/invalid. A late
 * refusal retains accepted writes; the event interpreter prevents replay. */
typedef int (*RecvxEventPlayerKaidanMotion)(void *context, unsigned flg,
                                            unsigned idx, char *error,
                                            size_t error_size);

/* bhEffBakuDrmSet/bhSetExplosionEffect. The event layer decodes only the
 * source sign flags and fixed-point coordinates; the effect owner allocates
 * and advances the procedural burst. */
typedef int (*RecvxEventExplosionEffect)(void *context, unsigned sign_flags,
                                         const float position[3]);

/* bhWeaponSeCall: ordered sound then bhSetGunFire request. sound_number is
 * zero for target2/3 or an authored zero seno0. A rejected accepted prefix is
 * terminal, never automatically replayed or rolled back. */
typedef int (*RecvxEventWeaponFire)(void *context, unsigned enemy_slot,
                                    unsigned node, unsigned weapon,
                                    unsigned hand, int32_t angle,
                                    unsigned sound_number, unsigned alternate,
                                    const float position[3],
                                    const float node_matrix[16]);
typedef int (*RecvxEventWeaponCasing)(void *context,unsigned enemy_slot,unsigned node,
    unsigned weapon,unsigned hand,int32_t angle,const float node_matrix[16],const float root_matrix[16]);
typedef int (*RecvxEventClearCasings)(void *context);
/* Complete bhHEffectSet reaches this direct shared512 allocator after all
 * 22 script bytes have been consumed and published in the runtime PC.
 * Return0 includes original full-pool drop; -1 means required/unsupported and
 * -2 malformed. Retain accepted slot/revision prefixes on failure; no borrowed
 * POINT pointer survives this call. Continuous control/retirement stays with
 * the existing source effect owner, independently of the SYS.ef request. */
typedef int (*RecvxEventProceduralEffect)(void *context,unsigned id,unsigned type,
    const float position[3],const float offset[3],int32_t angle_x,int32_t angle_y);
typedef int (*RecvxEventHitParticle)(void *context,unsigned weapon,uint32_t color,
    const float position[3],const float direction[3]);

/* Version-owned boundary for bhEffDispSet. The callback receives the source
 * effect-record index and display value; it does not imply a PS2 effect-pool
 * or GPU allocation. */
typedef int (*RecvxEventSetEffectDisplay)(void *context, unsigned effect_record,
                                          unsigned display_value);

/* Optional read-only instruction trace for validation owners. It observes the
 * task selected by the interpreter and cannot affect execution. */
typedef void (*RecvxEventInstructionTrace)(void *context, int task,
                                           uint32_t event_id, uint32_t pc,
                                           uint8_t opcode, int result,
                                           uint32_t next_pc);

/* The host loop stack also holds authored While entries whose branch skips
 * Ewhile. RM7220/1 event 8 reaches 11 live entries before task retirement. */
enum { RECVX_EVENT_LOOP_CAPACITY = 16 };

/* Host execution state, never a BH_SCEWORK disk overlay (PS2: 0x134 bytes).
 * Task work selection is represented explicitly; host work/model/motion data
 * remains owned by the room runtime and is never overlaid on event bytes. */
typedef struct RecvxEventTask {
    uint32_t pc;
    uint32_t event_id;
    uint8_t work_kind; /* bhLoadWork selector: 0 player, 1 enemy, 2 object, 3 item, 4 effect. */
    uint8_t model_cno;
    uint16_t work_index;
    uint8_t active; /* source status; independent of control modes */
    uint8_t mode0, mode1; /* source BH_SCEWORK +0/+1, reset by Event_init */
    uint8_t mode2; /* Source task voice membership; retained by Event_init/status changes. */
    uint8_t loop_depth;
    /* Source BH_SCEWORK.cnt[] is shared by Sleep, For and Next.
     * While updates the target and condition without writing the counter. */
    int32_t loop_count[RECVX_EVENT_LOOP_CAPACITY];
    int32_t loop_count2, loop_count3; /* source cnt2/cnt3 */
    uint32_t loop_target[RECVX_EVENT_LOOP_CAPACITY];
    uint32_t loop_condition[RECVX_EVENT_LOOP_CAPACITY];
    uint8_t loop_kind[RECVX_EVENT_LOOP_CAPACITY];
    uint16_t effect_pool_slot; /* LoadWork projection, separate from ev_eff_no. */
    int32_t event_effect_number; /* Original BH_SCEWORK.ev_eff_no, including -1. */
    int32_t weapon_panel_number; /* BH_ETASK wpnl_no; RNG/CmpB17 use array slot 0, not bhCetask. */
    /* Common_controll base/sign selectors from BH_SCEWORK. These are
     * transient host state, never an overlay of the PS2 task structure. */
    uint8_t bpx, bpy, bpz;
    uint8_t bax, bay, baz;
    float addpx, addpy, addpz;
    int32_t addax, adday, addaz;
    /* bhLoadWork enemy snapshot: BH_SCEWORK +0xfc/+0x100/+0x104. */
    uint32_t motion_mode, model_flags;
    int32_t interpolation_rate;
    /* Source BH_SCEWORK interpolation points; task-owned, not disk layout. */
    float position_points[4][3];
    float angle_points[4][3];
    /* BH_SCEWORK e_lgt (+0x10c PS2): retained across Event_init, task-owned. */
    float light_points[2][5];
} RecvxEventTask;

typedef struct RecvxEventFlags {
    uint32_t *words;
    size_t count;
} RecvxEventFlags;

/* Derived presentation identity captured only after an accepted voice request.
 * Audio samples remain owned by the voice service; task retirement does not
 * stop a voice that the original script deliberately leaves playing. */
typedef struct RecvxEventVoiceCue {
    uint64_t voice_generation, room_generation;
    uint32_t archive, event_id, script_pc;
    uint16_t voice_number;
    uint8_t task, valid;
} RecvxEventVoiceCue;

typedef struct RecvxEventMessageCue {
    uint64_t serial, room_generation, voice_generation, voice_sample_origin;
    uint32_t archive, event_id, script_pc, message_index, start, end;
    uint32_t movie_origin_cs;
    uint8_t task, valid, voice_clock, movie_clock;
} RecvxEventMessageCue;

typedef struct RecvxEventMovieCue {
    uint64_t room_generation;
    uint32_t archive, event_id, script_pc;
    uint8_t number, valid;
} RecvxEventMovieCue;

/* Selected source sys->obwp scalar, resolved at the reached Event access.
 * A returned pointer is call-local and names the one installed hand owner.
 * Unbound standalone callers retain their existing room-object contract.
 * Returns 0 on success, -2 for required owner, -1 for malformed arguments. */
enum RecvxEventObjectScalar {
    RECVX_EVENT_OBJECT_FLAGS,
    RECVX_EVENT_OBJECT_STATUS,
    RECVX_EVENT_OBJECT_MODEL_FLAGS
};
typedef int (*RecvxEventObjectScalarField)(void *context, unsigned index,
    enum RecvxEventObjectScalar field, uint32_t **value);

/* Reached bhDefModelSet objP evalflags borrow. No pointer survives the opcode.
 * 0 accepted, -2 missing owner, -1 malformed. Unbound APIs use room nodes. */
typedef int (*RecvxEventObjectNodes)(void *context, unsigned index,
    RecvxRoomNodeFlags **nodes);

/* Call-local borrows of installed hand fields. Root resolution must not
 * require a model: Common15 writes root/backup before its first node read. */
typedef struct RecvxEventObjectRoot {
    float *position, *previous_position;
    int32_t *angles, *previous_angles;
    int8_t *floor, *previous_floor;
    uint16_t *type;
} RecvxEventObjectRoot;
typedef int (*RecvxEventObjectRootFields)(void *context, unsigned index,
    RecvxEventObjectRoot *root);
typedef int (*RecvxEventObjectPose)(void *context, unsigned index,
    RecvxRoomObjectPose **pose, uint32_t *count);
/* bhObjAlphaSet reads all six bytes before borrowing its selected work. */
typedef int (*RecvxEventObjectAlpha)(void *context, unsigned index,
    unsigned first, unsigned count, unsigned alpha, unsigned frames);

/* Reached mlwP->owP read. Current resource only; never evaluates a model. */
typedef int (*RecvxEventObjectWork)(void *context, unsigned index,
    const RecvxRoomObjectWork **work, uint32_t *count);
/* Motion prefix borrow and reached sampler are separate from model service. */
typedef int (*RecvxEventObjectMotionFields)(void *context, unsigned index,
    RecvxRoomActorState **motion, uint8_t **mode0);
typedef int (*RecvxEventObjectMotionSample)(void *context, unsigned index,
    int32_t add, uint32_t mode, char *error, size_t error_size);
typedef int (*RecvxEventObjectMutableWork)(void *context, unsigned index,
    RecvxRoomObjectWork **work, uint32_t *count);
typedef int (*RecvxEventObjectModel)(void *context, unsigned index,
    char *error, size_t error_size);

typedef struct RecvxEventRuntime {
    uint32_t text_archive_entry;
    RecvxEventVoiceCue voice_cue;
    RecvxEventMessageCue message_cue;
    RecvxEventMovieCue movie_cue, bgm_cue;
    unsigned int *map_parameters; /* Four live SYS.mp_prm words. */
    int *event_vibration_mode; /* source EventVibrationMode, independent owner */
    RecvxEventStartVibration start_vibration;
    void *start_vibration_context;
    const unsigned char *data;
    size_t size;
    uint32_t room_offset;
    uint32_t script_floor;
    uint32_t table_words;
    uint32_t scenario[2];
    uint32_t event_data_offset; /* bhEvdPtr as a room-event-relative offset; source has no readers. */
    RecvxEventFlags flags[17];
    /* Only unresolved bhDieCk operands actually visited by this scd1 pass. */
    struct {
        RecvxRoomActorSourceIdentity identity;
        uint16_t bit_plus_one;
    } death_check[RECVX_ROOM_RUNTIME_MAX_ENEMIES];
    int tracking_deaths;
    /* Original bhCk can address a word beyond a scalar flag. Resolve only
     * evidenced source-layout aliases through live semantic fields, never a
     * native struct overlay. Read-only: 0 accepted, -1 malformed, -2 required. */
    int (*flag_word_read)(void *context, unsigned kind, unsigned word, uint32_t *value);
    void *flag_word_context;
    float *cinema_target, *cinema_current; /* Borrow SYS cine_ap/cine_an for CineSet. */
    RecvxEventTask tasks[16];
    /* Accepted source-write failures lock this room interpreter (display/type/request,
     * Kokuen/relative position). Event_init/select cannot replay a prefix. */
    int source_relative_failure;
    RecvxRoomRuntimeView *room;
    int *background_count; /* Borrow source SYS bcl_ct for bhBGColorSet. */
    uint32_t *fog_color; /* Source SYS fog_col; never overwrite authored CUT fog. */
    RecvxRoomEntityState *player_state; /* host projection of source plp/BH_PWORK */
    RecvxRoomActorState *player_actor;
    RecvxRoomObjectPose *player_pose; /* Mutable body tree for Common15/16 local angles. */
    const RecvxRoomObjectWork *player_work; /* bound player body nodes for event services */
    uint32_t player_work_count;
    float *player_stop_position; /* EXP_WORK plx/ply/plz host owner. */
    unsigned char *player_action_workspace;
    size_t player_action_workspace_size;
    const RecvxRoomMotionBank *player_motion_bank;
    int (*player_motion_model_links)(void *context, const RecvxRoomActorState *proposed,
                                    char *error, size_t error_size);
    void *player_motion_context;
    int (*player_model)(void *context, char *error, size_t error_size);
    void *player_model_context;
    int (*player_stand)(void *context, char *error, size_t error_size);
    void *player_stand_context;
    /* bhReTryPointSet borrows the existing session SAVEFILE/retry owner.
     * Returns 0 accepted, -1 unavailable, -2 malformed; no disk save. */
    int (*retry_point)(void *context);
    void *retry_point_context;
    int (*player_reset)(void *context, char *error, size_t error_size);
    void *player_reset_context;
    /* Reached bhObjLinkSetPly parent write. Select the current session player
     * parent and borrow its link scalars for this call only; no model read.
     * Return0 accepted, -2 required, -1 malformed before changing the parent. */
    int (*player_object_link)(void *context, unsigned index, uint32_t **flags,
                             uint32_t **node, float **offset);
    void *player_object_link_context;
    /* Reached enemy-parent write after ETTY selection at source PC+2.
     * Bind only the actual parent/token and borrow session fields for this call;
     * no model/joint read. Return0, -2 required, -1 malformed. */
    int (*enemy_object_link)(void *context, unsigned index, unsigned record, unsigned slot,
                            uint32_t **flags, uint32_t **node, float **offset);
    void *enemy_object_link_context;
    /* Adjust the replacement character offset only after the script writes all link fields for equipment slot 2. */
    int (*player_head_link_applied)(uint32_t opcode_pc);
    /* Reached bhObjLinkSetObjObj parent write for the installed hands. */
    int (*room_object_link)(void *context, unsigned index, unsigned parent,
                            uint32_t **flags, uint32_t **node, float **offset);
    void *room_object_link_context;
    RecvxEventObjectScalarField object_scalar_field; /* Installed hands0/1 and session hair2. */
    void *object_scalar_context;
    RecvxEventObjectNodes object_nodes; /* Installed hands0/1 and session hair2. */
    void *object_nodes_context;
    RecvxEventObjectRootFields object_root;
    RecvxEventObjectPose object_pose;
    RecvxEventObjectWork object_work;
    RecvxEventObjectAlpha object_alpha;
    RecvxEventObjectModel object_model;
    RecvxEventObjectMotionFields object_motion_fields;
    RecvxEventObjectMotionSample object_motion_sample;
    RecvxEventObjectMutableWork object_mutable_work;
    void *object_transform_context; /* No borrowed pointer survives execute. */
    RecvxEffectInstancePool *effects;
    RecvxEventSetEffectDisplay set_effect_display;
    void *set_effect_display_context;
    RecvxEventInstructionTrace instruction_trace;
    void *instruction_trace_context;
    uint32_t *player_status_flags;
    uint32_t *claire_saved_status; /* Original SYS.ply_stflg[0]. */
    uint32_t *player_action_flags; /* Native action mirror of flags[13]/plp->flg. */
    uint32_t *player_flags2;
    uint32_t *player_items; /* source sys->itm[ply_id * 16] */
    uint32_t *inventory_items; /* Borrow the full SYS.itm for cross-bank opcodes. */
    size_t inventory_item_count;
    uint8_t *player_weapon_number;
    uint8_t *player_saved_weapon_number;
    uint8_t *player_action_weapon_number;
    int32_t *hand_change_saved_weapon; /* Source bhEtask[1].wpnr_no survives Event_init. */
    uint8_t *player_menu_modes[4]; /* full source mn_mode word, explicit host byte bindings */
    unsigned char *player_head_workspace; /* Borrow live aligned EXP1, 124 bytes; retired with player. */
    uint32_t *player_model_flags;
    RecvxRoomNodeFlags *player_nodes;
    int *player_sleep_count;
    uint8_t stage, room_number, room_case;
    /* room_case is a derived diagnostic view. Writes borrow SYS.rcase;
     * detached fixtures must provide an explicit byte owner too. */
    uint8_t *room_case_owner;
    void (*set_room_sound_case)(int);
    void (*set_door)(unsigned attributes, int stage, int room, unsigned position, unsigned type);
    uint8_t position_number, player_id, costume; /* costume is detached-fixture storage only. */
    int32_t *player_change_owner; /* Borrow SYS.cng_pid; request consumed after FinishRoom. */
    int32_t *costume_owner; /* Production borrows SYS costume; no room-local mirror. */
    uint8_t *saved_event_positions; /* Borrow SYS evt_posno[4], SAVEFILE0x820. */
    size_t saved_event_position_count;
    int32_t game_mode, message_selection;
    uint8_t hard_story; /* Monitor projection, separate from PS2 Normal tables. */
    int (*battle_service)(unsigned opcode, unsigned operand);
    int (*begin_ranking)(void); /* Checked at opcode, consumed after the active scan. */
    uint8_t ranking_pending;
    uint32_t battle_selection_mask; /* Read-only bank 16 overlay for the contestant menu. */
    uint8_t battle_exit; /* Terminal task request, retired after the event scan. */
    /* Live host SYS sb_id projection shared with player pickup and ItemTaskCheck.
     * bhSv writes one unsigned byte; this is not a PS2 SYS ABI field. */
    uint16_t *interaction_item_id;
    int32_t *effect_slow; /* Borrow live SYS.ef_slow; bhSv selector19 writes. */
    int *stage_timer; /* Borrow source SYS stv_tm; bhCmpW reads, bhSvW writes. */
    uint32_t game_flags;
    /* Borrow live int32 BH_PWORK HP semantics for bhCmpW/bhSvW. SAVEFILE's
     * signed16 snapshot is converted explicitly at the serialization boundary. */
    int32_t *player_hp;
    RecvxEventPlayBgmEx play_bgm_ex;
    RecvxEventBackgroundSeOn2 background_se_on2;
    void *background_se_on2_context;
    RecvxEventBackgroundSeOff2 background_se_off2;
    void *background_se_off2_context;
    int (*background_se_off)(void *context,uint8_t slot,uint16_t rate);
    int (*background_se_on)(void *context,uint8_t slot,uint16_t number,uint16_t rate);
    int (*stop_bgm)(void *context, uint16_t rate);
    int (*stop_bgm2)(void *context); /* Deferred departure fade request, not StopBgm. */
    int (*play_bgm2)(void *context,int number,int volume);
    void *play_bgm_context;
    RecvxEventSetFade set_fade;
    void *set_fade_context;
    RecvxEventCallSysSe call_sys_se;
    void *call_sys_se_context;
    RecvxEventVoiceWait voice_wait;
    void *voice_wait_context;
    RecvxEventVoiceOn voice_on;
    void *voice_on_context;
    RecvxEventVoiceStart voice_start;
    void *voice_start_context;
    RecvxEventVoiceOff voice_off;
    void *voice_off_context;
    RecvxEventVoiceSnapshot voice_snapshot;
    void *voice_snapshot_context;
    RecvxEventAdxPlayFlag adx_play_flag;
    void *adx_play_flag_context;
    /* bhSeOn -> original CallNativeEventSe, shares game SE context.
     * 0 accepted/authored slot drop, -1 required, -2 malformed. */
    int (*play_native_se)(void *context,unsigned slot,const float position[3],
        unsigned number,unsigned mode);
    RecvxEventPlayGameSe play_game_se;
    void *play_game_se_context;
    RecvxEventCallFootSe call_foot_se;
    void *call_foot_se_context;
    RecvxEventMidiSlotSet midi_slot_set;
    void *midi_slot_set_context;
    RecvxEventRegisterObjectSe register_object_se;
    void *register_object_se_context;
    int (*release_object_se)(void *context, uint8_t object_number);
    void *release_object_se_context;
    int (*stop_game_se)(void *context, uint8_t slot);
    void *stop_game_se_context;
    RecvxEventPlayEnemySe play_enemy_se;
    void *play_enemy_se_context;
    RecvxEventStopEnemySe stop_enemy_se;
    void *stop_enemy_se_context;
    RecvxEventSoundControl sound_control;
    void *sound_control_context;
    RecvxEventMovieCheck movie_check;
    void *movie_check_context;
    RecvxEventMovieTime movie_time;
    void *movie_time_context;
    uint8_t movie_number;
    uint8_t special_event_number;
    uint8_t special_event_pending;
    /* Borrow live CAM_WORK fields for bhCamSet; never the derived snapshot.
     * The camera owner outlives a room; bind clears these loans, Monitor rebinds. */
    uint32_t *source_camera_flags;
    int *source_camera_number, *source_camera_keyframe;
    /* bhSyukanModeSet(0) resets the live eye and both pitch samples. */
    int *source_camera_pe_ax, *source_camera_pe_pers;
    int *source_camera_axp, *source_camera_ax;
    RecvxEventSetCamera set_camera;
    /* bhInitCamSet alone reaches CheckCut(1), then Camera and Light immediately.
     * Same callback convention: -1 required, -2 malformed, accepted prefix retained. */
    int (*init_camera)(void *context, char *error, size_t error_size);
    RecvxEventCameraOffset camera_offset;
    int (*pause_camera)(void *context, unsigned operand);
    /* CamSet2 borrows SYS.fixcno at its source write (byte value fits16).
     * This service only applies the fixed CUT after all original prefixes. */
    uint16_t *source_fixed_camera_number;
    int (*set_fixed_camera)(void *context, unsigned cut,
        char *error, size_t error_size);
    void *set_camera_context;
    RecvxEventPlayerKaidanMotion player_kaidan_motion;
    void *player_kaidan_motion_context;
    RecvxEventExplosionEffect explosion_effect;
    void *explosion_effect_context;
    RecvxEventWeaponFire weapon_fire;
    void *weapon_fire_context;
    RecvxEventWeaponCasing weapon_casing;
    RecvxEventClearCasings clear_casings;
    RecvxActorExternalEffectClear clear_weapon_effect_expansion;
    int (*effect_work_snapshot)(void *context,int restore);
    void *effect_work_snapshot_context;
    RecvxEventProceduralEffect procedural_effect;
    void *procedural_effect_context;
    RecvxEventHitParticle hit_particle;
    void *hit_particle_context;
    RecvxMessageRuntime *message;
    uint16_t last_sys_se;
    uint16_t last_voice_number;
    uint8_t voice_active;
    int last_bgm_number, last_bgm_fade_in_rate, last_bgm_volume;
    uint32_t pc, branch_cursor;
    uint32_t floor_index; /* source sys->flr_idx; updated by floor collision services. */
    uint32_t etc_index; /* source sys->etc_idx; updated by collision services. */
    /* Source pad state sampled by bhPadCheck. The condition is shared game
     * semantics; the PS2 runtime owns binding the current values. */
    uint32_t pad_on, pad_press, ts_flags;
    uint32_t camera_flags;
    uint16_t camera_number, camera_keyframe;
    int branch_depth;
    int task; /* -1: scenario; 0..15: event task. */
    uint8_t current_work_task; /* Source bhCetask survives bhScenarioCheck; scheduler visits inactive slots too. */
    uint32_t timer;
    RecvxGameEventTimer event_timer;
    int (*set_countdown)(void *context, unsigned mode);
    void *set_countdown_context;
    uint8_t *gameover_modes; /* Live SYS gov_md0..3, shared with task 14. */
    uint32_t *random_state; /* Shared system CRT owner, persists across room binds. */
    uint32_t instructions;
    uint8_t opcode;
    uint8_t trace_arms_check;
    uint8_t scene_pad_check; /* PadCheck observed during this Event scan. */
    uint8_t shoulder_gameplay; /* 由 Monitor 在 scd0 和 scd1 前更新，与渲染姿态无关。 */
    /* Optional diagnostic owner; event instructions must never modify it. */
    const uint16_t *diagnostic_screen_saver_mode;
    char error[160];
} RecvxEventRuntime;

/* Apply the original persistent eye selection to bound SYS/CAM without
 * advancing a room task. The caller must own the current room. */
int recvx_event_select_player_eye(RecvxEventRuntime *runtime);

/* Binding does not run bhInitEvent or its enemy/sound prerequisites. Flags
 * must explicitly bind to host-owned game state before execution. */
int recvx_event_bind(const RecvxRoomResourceView *room, RecvxEventRuntime *runtime);
int recvx_event_begin_scenario(RecvxEventRuntime *runtime, unsigned scenario);
void recvx_event_departure_deaths(RecvxEventRuntime *runtime);
int recvx_event_resume(RecvxEventRuntime *runtime, unsigned budget);
int recvx_event_waits_for_confirm(const RecvxEventRuntime *runtime);
int recvx_event_schedule(RecvxEventRuntime *runtime, int enabled, unsigned budget);

#ifdef __cplusplus
}
#endif
#endif
