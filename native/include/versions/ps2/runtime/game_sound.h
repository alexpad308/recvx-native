#pragma once
#include <stddef.h>
#include <stdint.h>
#include "versions/ps2/runtime/system_sound.h"
#include "versions/ps2/runtime/door_motion.h"
#ifdef __cplusplus
extern "C"
{
#endif
    struct RecvxDisc;
    typedef struct RecvxGameSoundContext
    {
        struct RecvxDisc *disc;
        unsigned source_ss_flg;
        unsigned room_sound_key; /* RequestRoomSoundBank: stage*1000+room*10+case */
        void *room_bank_state; /* Host-owned cache; never a disk pointer. */
        float camera_position[3]; /* ExecSoundSystemMonitor snapshot, not live renderer state. */
        int32_t camera_angle;
        uint32_t game_flags;
        unsigned camera_valid;
        uint32_t *random_state; /* Shared US CRT owner; source footsteps consume immediately. */
        unsigned player_id; /* Active playable profile for CORE_%03u, independent of story identity. */
        int footstep_switch[3];
        int spatial_angle, footstep_pan, footstep_volume, footstep_angle; /* Source AngBak/x* diagnostics. */
        unsigned source_sound_failed, source_sound_prefix; /* Refused/in-flight source task; retire before replay. */
        int weapon_switch;
        float player_position[3]; /* ExecSoundSystemMonitor PlayerPos snapshot. */
        /* Current world eye (CAM wpx/wpy/wpz); existing native spatial pose
         * snapshot above stays separate until its complete source family.
         * A stale snapshot cannot bypass generation validation when flag2=0. */
        float occlusion_camera[3];
        uint64_t occlusion_generation;
        int (*sound_collision)(void *context,uint64_t generation,const float camera[3],
            const float position[3],int *attenuation);
        void *sound_collision_context;
    } RecvxGameSoundContext;
    /* Shared registration/retirement owner. Release retains source partial
     * writes on a required StopMidi service; callers must not replay it. */
    int recvx_game_sound_register_object(int number, const float position[3], int sound, int priority);
    int recvx_game_sound_release_object(void *context, uint8_t number);
    int recvx_game_sound_stop_bgm(void *context, uint16_t rate);
    int recvx_game_sound_stop_bgm2(void *context);
    int recvx_game_sound_play_bgm2(void *context,int number,int volume);
    /* Complete original arrival consumer; partial accepted writes are retained.
     * Caller must stop on failure, never replay an already accepted prefix. */
    int recvx_game_sound_room_arrival(void *context);
    int recvx_game_sound_finish_skipped_bgm(void);
    int recvx_game_sound_background_se_off(void *context,uint8_t slot,uint16_t rate);
    int recvx_game_sound_background_se_on(void *context,uint8_t slot,uint16_t number,uint16_t rate);
    void recvx_game_sound_open(void);
    void recvx_game_sound_close(void);
    int recvx_game_sound_is_open(void);
    /* Source StopBgm(0), StopVoice(0), SleepAdxStream; no wake/resume implied. */
    int recvx_game_sound_movie_handoff(void);
    void recvx_game_sound_initialize(void);
    int recvx_game_sound_check(void);
    enum { RECVX_GAME_SOUND_WAITING = 1 };
    /* WAITING retains the old bank, context and shared output until its queued
     * commands, source fades and synth release tails retire. No global reset. */
    int recvx_game_sound_prepare_room(RecvxGameSoundContext *context);
    /* Only a source inherited from another SPQ needs a checkpoint receipt.
     * archive == 0 denotes no dependency. No live bank or device pointers. */
    typedef struct RecvxEnemyShotSource {
        unsigned archive, key;
        char digest[65];
    } RecvxEnemyShotSource;
    RecvxEnemyShotSource recvx_game_sound_inherited_shot(void);
    int recvx_game_sound_restore_shot(const RecvxGameSoundContext *context,
        const RecvxEnemyShotSource *source);
    /* Original deferred room-bank case; independent of SYS.rcase. Request
     * clears the live source environment once and retains identity through
     * Vsync transfer/Fx completion. Return0 still means resource acceptance. */
    void recvx_game_sound_set_room_case(int number);
    int recvx_game_sound_prepare_entry(RecvxGameSoundContext *context, unsigned stage, unsigned room);
    /* Transfer/Fx acceptance only; never waits for playback or release silence.
     * An unaccepted room request is resumed by task21 at mode0. */
    int recvx_game_sound_bank_pending(void);
    /* Request acceptance only: complete source request4, then existing Vsync
     * owner reads/installs one source phase per frame and publishes receipt.
     * No camera or voice playback request. Failed prefixes require retirement. */
    int recvx_game_sound_prepare_player_voice(RecvxGameSoundContext *context);
    /* Live profile change only, between game ticks. Stage a private copy of
     * the single SHOT bank4 pack without submitting request4 or driving Vsync.
     * On success commit or discard in the same callback before advancing
     * any sound owner. Both consume the stage. WAITING leaves *stage NULL. */
    typedef struct RecvxPlayerVoiceStage RecvxPlayerVoiceStage;
    int recvx_game_sound_stage_player_voice(RecvxGameSoundContext *context,
        unsigned source_ss_flg, unsigned profile, RecvxPlayerVoiceStage **stage);
    void recvx_game_sound_commit_player_voice(RecvxPlayerVoiceStage *stage);
    void recvx_game_sound_discard_player_voice(RecvxPlayerVoiceStage *stage);
    /* Once-per-Vsync server/loader then whole original fade/pan managers on
     * live MIDI8/SE20 owners. Refusals retain all accepted source prefixes;
     * shared SE cold-session receipt rejects replay. IOP timing remains open. */
    int recvx_game_sound_tick(void);
    int recvx_game_sound_tick_enemy(void);
    /* Task21 source object manager, after enemy control. Accepted MIDI work
     * and refused source prefixes share the session retirement owner. */
    int recvx_game_sound_tick_object(void);
    int recvx_game_sound_register_object_source(void *context,int number,
        const float position[3],int sound,int priority);
    void recvx_game_sound_object_context(void *context,uint64_t generation);
    void recvx_game_sound_object_task_result(void *context,int accepted);
    int recvx_game_sound_object_tick_result(int accepted);
    /* Protect accepted enemy actor-task prefixes through room context retirement. */
    void recvx_game_sound_enemy_task_result(void *context,int accepted);
    /* Direct event slot family; does not publish EnemyInfo/RequestList. */
    int recvx_game_sound_play_enemy_event(void *context,unsigned slot,
        const float position[3],unsigned number);
    /* Event bhEneSeOff: stop one source slot without clearing identities or
     * requests; task/session receipt prevents replay after accepted prefixes. */
    int recvx_game_sound_stop_enemy_event(void *context, unsigned slot);
    int recvx_game_sound_user_control(void *context,unsigned operation,
        int type,int slot,int first,int last,int frames);
    void recvx_game_sound_user_task_result(void *context,int accepted);
    void recvx_game_sound_retire_dog_step(RecvxGameSoundContext *sound, unsigned enemy_number,
        uint64_t generation);
    int recvx_game_sound_stop_scanner(void *context, unsigned enemy_number);
    int recvx_game_sound_enemy_check(void *context, unsigned enemy_number, int sound_number);
    int recvx_game_sound_request_enemy_basic(void *context,unsigned enemy_number,const float position[3],int sound_number,int flag,int fade);
int recvx_game_sound_request_enemy(void *context, unsigned enemy_number,
        const float position[3], int sound_number);
    /* Complete CallPlayerVoice on live RequestInfo; bank preparation remains
     * host-owned. Refusal retains source writes and forbids task replay. */
    int recvx_game_sound_request_player_voice(void *context, unsigned sound_number);
    /* US PS2 FxLev calls are initialization checks with no DSP writes.
     * Commits the original CurrentRoomFx* bytes after owner preflight. */
    int recvx_game_sound_room_fx(void);
    /* Source LoadSoundPackFile type5: copy16 environment bytes, then timer,
     * target and increment on the shared room FX owner. No transfer completion.
     * Returns0 accepted, -1 required owner, -2 malformed payload. */
    int recvx_game_sound_spq_environment(const unsigned char *data, size_t size);
    int recvx_game_sound_contracts(void);
    /* Verified US ELF views include zero padding: distance511, pan72 bytes.
     * Index preparation is separate from camera/geometry and device delivery. */
    int recvx_game_sound_spatial_lookup(int distance_index, uint16_t angle,
        const int8_t distance_table[511], const int8_t pan_table[72],
        const int8_t pan_volume_table[72], int room_fx_level, int mode,
        int8_t *pan, int8_t *volume);
    int recvx_game_sound_spatial_position(const float camera[3], int32_t camera_angle,
        const float position[3], int room_fx_level, int mode,
        int8_t *pan, int8_t *volume, float *distance);
    /* Complete source controller on live request/switch/RNG owners. Failure
     * retains the accepted prefix and blocks replay until context retirement.
     * No WAITING result: callers must stop on a refused delivery. */
    int recvx_game_sound_play_footstep(void *context, unsigned type, unsigned floor,
        unsigned actor, unsigned enabled, const float position[3]);
    /* CallPlayerFootStepSeEx request tail after spatial Pan/Volume preparation.
     * No RNG, slot switch or backend publication; caller commits on delivery. */
    int recvx_game_sound_prepare_footstep(unsigned type, unsigned floor, unsigned actor,
        int previous_switch, uint32_t random_sample, unsigned slot_flags, int room_volume,
        SND_REQ *request, int *next_switch);
    int recvx_game_sound_prepare_spatial_footstep(const float camera[3], int32_t camera_angle,
        const float position[3], uint32_t game_flags, unsigned type, unsigned floor,
        unsigned actor, int previous_switch, uint32_t random_sample, unsigned slot_flags,
        int room_volume, int room_fx_level, SND_REQ *request, int *next_switch);
    /* SendSoundCommand2/3/4. Command2 preflights SE/MIDI/ADX before committing
     * the original400-rate fade requests and vibration stop. Rejection retains
     * source flags/counters. Return0 means request acceptance, not silence. */
    /* Command3 source reset/Stop prefix survives room binding until terminal retirement. */
    void recvx_game_sound_init_context(void *context,uint64_t generation);
    void recvx_game_sound_init_task_result(void *context,int accepted);
    int recvx_game_sound_command(unsigned command);
    /* Production command2 executes the complete original controller in source
     * order. Refusal retains prior source writes and blocks replay for this
     * sound session, including a later caller queue/gate rejection. */
    int recvx_game_sound_room_departure(void *context);
    void recvx_game_sound_room_departure_task_result(void *context,int accepted);
    /* Monitor case16's Com_ExecRoomFadeIn slot2 tail only. The existing
     * Vsync owner executes the250-rate fade/Stop; no synchronous bank reset.
     * Other deferred BGM/BGSe arrival requests retain their own boundaries. */
    int recvx_game_sound_room_arrival_door_fade(void);
    typedef struct RecvxDoorSoundBank RecvxDoorSoundBank;
    /* Concrete RequestDoorSoundBank owner. Stage copied COMMON sequence and
     * program-only SPQ resources before departure; commit retains shared output
 * and rejects non-idle old borrowers for different bytes. An exact-byte bank
 * match consumes the stage and retains existing drivers/queues/release tails.
 * WAITING never consumes a door flag. */
    int recvx_game_sound_stage_door(struct RecvxDisc *disc, unsigned source_ss_flg,
        unsigned door_number, RecvxDoorSoundBank **stage);
    int recvx_game_sound_commit_door(RecvxDoorSoundBank *stage);
    void recvx_game_sound_discard_door(RecvxDoorSoundBank *stage);
    /* Production request3 consumes *stage only on admission. WAITING retains
     * pending identity/CPU bytes; Vsync alone commits headers and the FX tail.
     * Failure survives room bind/cancellation until sound-session retirement. */
    int recvx_game_sound_prepare_door(RecvxDoorSoundBank **stage, struct RecvxDisc *disc,
        unsigned source_ss_flg, unsigned door_number);
    int recvx_game_sound_play_door(unsigned number);
    /* recvx_door_sound_deliver sink: copy an entire ordered batch only after
     * every list/command preflights. Vsync owns subsequent driver submission.
     * Busy/rejection preserves caller flags and every earlier pending request. */
    int recvx_game_sound_accept_door_batch(void *context,
        const RecvxDoorSoundRequest *requests, unsigned count);
    typedef struct RecvxDoorSoundSnapshot {
        unsigned number, work, route, activity, pending_commands;
        unsigned accepted_lists[4]; /* Diagnostics for the current bank. */
        RecvxMidiHostDriverSnapshot drivers[3]; /* Ordered routes8/9/2. */
    } RecvxDoorSoundSnapshot;
    /* Serialized diagnostics; no control, service tick or borrow is created. */
    int recvx_game_sound_door_snapshot(RecvxDoorSoundSnapshot *snapshot);
    /* Value identity of the existing sound session and room-bank owner.
     * Snapshot success is not readiness and creates no resource borrow. */
    typedef struct RecvxItemBoxSoundReceipt {
        uint64_t session, bank_generation;
        const struct RecvxDisc *disc;
        unsigned archive, key, wait_mask, room_case_accepted;
    } RecvxItemBoxSoundReceipt;
    enum {
        RECVX_ITEM_BOX_WAIT_COMMANDS = 1u,
        RECVX_ITEM_BOX_WAIT_DELIVERY = 2u,
        RECVX_ITEM_BOX_WAIT_TRANSFER = 4u,
        RECVX_ITEM_BOX_WAIT_ROOM_CASE = 8u,
        RECVX_ITEM_BOX_WAIT_DOOR_BANK = 16u
    };
    /* Unavailable/stale identity returns -1 without changing the output.
     * disc is comparison-only; a caller must not dereference it after retire. */
    int recvx_game_sound_item_box_receipt(const RecvxGameSoundContext *context,
        RecvxItemBoxSoundReceipt *receipt);
    /* Original bhObjItmBox uses room-bank2/list64 on shared slot2 routes. */
    int recvx_game_sound_prepare_security_monitor(const RecvxGameSoundContext *context);
    int recvx_game_sound_prepare_ceiling(const RecvxGameSoundContext *context);
int recvx_game_sound_prepare_hydraulic(const RecvxGameSoundContext *context);
int recvx_game_sound_prepare_crane(const RecvxGameSoundContext *context);
    int recvx_game_sound_prepare_item_box(const RecvxGameSoundContext *context);
    /* Concrete McSaveFile bank2/list66..68 caller using source slot2 rotation.
     * WAITING retains the modal tick and old borrowers; no global reset. */
    int recvx_game_sound_prepare_map(const RecvxGameSoundContext *context);
    int recvx_game_sound_prepare_typewriter(const RecvxGameSoundContext *context);
    int recvx_game_sound_play_typewriter(unsigned number);
    /* Computer4..6 uses room-bank2 lists106..111 on slot2's existing routes.
     * Preparation may wait for old door-bank borrowers without advancing UI. */
    int recvx_game_sound_prepare_computer(const RecvxGameSoundContext *context);
    /* Checked ExPlayMidi request copied into the existing MIDI FIFO.
     * Acceptance means owned request, not completed playback. */
    int recvx_game_sound_system_midi(const SND_REQ *request);
    /* Host callback for event bhBgmOnEx. Returns 0 only when a real BGM
       backend accepts the request, -1 while that backend is unavailable, and
       -2 for invalid parameters. */
    int recvx_game_sound_play_bgm_bytes(void *context, int bgm_number, int fade_in_rate, int volume,
                                        const uint8_t *encoded, size_t encoded_size);
    int recvx_game_sound_play_bgm_ex(void *context, int bgm_number,
                                     int fade_in_rate, int volume);
    int recvx_game_sound_background_se_on2(void *context, uint8_t slot,
                                           uint16_t sound_number);
    int recvx_game_sound_background_se_off2(void *context, uint8_t slot);
    struct RecvxEventGameSeRequest;
    int recvx_game_sound_play_event(void *context, const struct RecvxEventGameSeRequest *request);
    /* Original CallPlayerActionSe: source type3, actor0, action bank2/slot6.
     * Uses the sound-monitor PlayerPos snapshot, not the blast centre. */
    int recvx_game_sound_play_action(void *context,unsigned number,unsigned enabled);
    int recvx_game_sound_native_event(void *context,unsigned slot,const float position[3],
        unsigned number,unsigned mode);
    int recvx_game_sound_stop_event(void *context, uint8_t slot);
    int recvx_game_sound_play_casing(void *context,unsigned number,const float position[3]);
    int recvx_game_sound_play_weapon(void *context, unsigned number, unsigned alternate,
        const float position[3]);
    /* Original single-call controller; borrows real SPQ request flag and live
     * switch/request owners. Failure keeps its prefix until task retirement. */
    int recvx_game_sound_play_weapon_source(void *context,unsigned number,
        unsigned alternate,unsigned request_flag,const float position[3]);
    int recvx_game_sound_play_weapon_batch(void *context, const unsigned *numbers,
        const unsigned *alternates, const float (*positions)[3], unsigned count);
    int recvx_game_sound_prepare_weapon(const float camera[3], int32_t camera_angle,
        const float position[3], uint32_t game_flags, unsigned number, unsigned alternate,
        int previous_switch, unsigned slot_flags, int room_volume, int room_fx_level,
        SND_REQ *request, int *next_switch);
    void recvx_game_sound_required_test(int fade);
    int recvx_game_sound_all_fade(int adx, int internal, int frames);
#ifdef __cplusplus
}
#endif
