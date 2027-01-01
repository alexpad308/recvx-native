#include "versions/ps2/runtime/game_sound_host.h"
#include "versions/ps2/runtime/system_sound.h"
#include "versions/ps2/runtime/monitor.h"
#include "host/disc/disc.h"
#include "host/disc/hash.h"
#include "versions/ps2/cri/adxf.h"
#include "versions/ps2/content/bgm_adx.h"
#include "versions/ps2/content/voice_adx.h"
#include "versions/ps2/content/adx_lifecycle.h"
#include "versions/ps2/runtime/title_media.h"
#include "versions/ps2/runtime/event_runtime.h"
#include "versions/ps2/content/sound_sequence.h"
#include "versions/ps2/content/sound_program.h"
#include "versions/ps2/content/sound_voice_pool.h"
#include "versions/ps2/content/sound_lfo.h"
#include "versions/ps2/content/sound_voice_tick.h"
#include "versions/ps2/content/sound_voice_init.h"
#include "versions/ps2/content/sound_voice_owner.h"
#include "versions/ps2/content/sound_clock.h"
#include "versions/ps2/content/sound_timer.h"
#include "versions/ps2/content/sound_midi_volume.h"
#include "versions/ps2/content/sound_driver_groups.h"
#include "versions/ps2/content/sound_reverb.h"
#include "versions/ps2/content/sound_midi_clock.h"
#include "versions/ps2/content/sound_midi_scheduler.h"
#include "versions/ps2/content/sound_midi_source_scheduler.h"
#include "versions/ps2/audio/midi_host_driver_c.h"
#include "versions/ps2/audio/midi_effect_bus.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <limits.h>
#include <stddef.h>

_Static_assert(sizeof(Object) == 56 && sizeof(ObjectSlot) == 12 && sizeof(NO_NAME_30) == 8 &&
                   sizeof(RM_SNDENV) == 16 && sizeof(SND_CMD) == 8 && sizeof(SDS_INFO) == 48,
               "Pointer-free sound reset layouts must preserve PS2 memset spans");
SDS_INFO MidiInfo[8];
SDMIDI MidiHandle[8];
unsigned int SddFirstFlag;
int CurrentBgmVolume, NextBgmVolume, ReqFadeBgmNo, CurrentBgmNo;
int RoomSoundCaseNo;
int ReqFadeBgSe[2], CurrentBgSeNo[2];
NO_NAME_30 BgSePrmBuf[2];
ObjectSlot ObjectSlotInfo[3];
Object ObjectInfo[16];
int MaxObjectReqList, MaxSlotObjectSe, MaxSlotEventSe;
RM_SNDENV Room_SoundEnv;
char CurrentRoomFxProgNo, CurrentRoomFxLevel;
SND_CMD SoundCommand;
int StartInitScriptFlag;
unsigned char GsSlotInfoSe[20], GsSlotInfoMi[8], GsSlotInfoAx[2];
unsigned char RecvxMidiStopped[8];
unsigned RecvxSoundCommandCount;
unsigned RecvxLastSoundCommand;
unsigned char ObjectReqList[16];

/* Original pointer-free gameplay owner, not a second native request queue. */
Enemy EnemyInfo[128];
unsigned char RequestList[128];
int MaxRequestList;
_Static_assert(CHAR_MIN == -128 && sizeof(Enemy) == 36 &&
    offsetof(Enemy, Dist) == 12 && offsetof(Enemy, SeNo) == 16 &&
    offsetof(Enemy, FadeRate) == 24 && offsetof(Enemy, ReqFlag) == 28 &&
    offsetof(Enemy, Prio) == 32 && offsetof(Enemy, Vol) == 34,
    "PS2 enemy sound source requires its signed-byte pointer-free 36-byte owner");
/* Derived borrow identities and refusal receipt; no gameplay/slot decisions. */
static uint64_t enemy_sound_request_generation[128][2];
static uint64_t enemy_sound_session;
static struct {
    unsigned active;
    int result, enemy, slot, lane;
    const char *phase;
    uint64_t session, room_generation;
    unsigned room_key, source_ss_flg;
    struct RecvxDisc *disc;
} enemy_sound_failure;
static int enemy_sound_current_enemy = -1, enemy_sound_current_slot = -1;
static int enemy_sound_current_lane = -1;
static unsigned enemy_sound_actor_prefix;
static int ready;
/* Source object arrays remain the gameplay owner. These are only borrowed
 * room/bank identities and a terminal refusal receipt, never another manager. */
static RecvxGameSoundContext *object_sound_context;
static uint64_t object_request_generation[16];
static uint64_t object_room_generation;
static uint64_t object_bank_generation;
static struct {
    unsigned valid;
    uint64_t bank_generation, room_generation, session;
    RecvxDisc *disc;
    unsigned archive, key, port;
    int object;
    RecvxMidiHostDriver *driver;
} object_slot_receipt[3];
static struct {
    unsigned active;
    int result, object, slot;
    uint64_t session, generation;
    const char *phase;
} object_sound_failure;
static int object_current = -1, object_current_slot = -1;
static unsigned object_source_active, object_event_prefix, object_tick_prefix, object_session_prefix;
/* Command3's source and accepted Stop prefix outlive ordinary room binding.
 * This is refusal provenance, not another initialization controller. */
static RecvxGameSoundContext *sound_init_context;
static uint64_t sound_init_generation;
static unsigned sound_init_task_prefix, sound_init_session_prefix;
static struct {
    unsigned active;
    int result, slot;
    uint64_t session, generation;
    const char *phase;
} sound_init_failure;
static int sound_init_slot = -1;

/* Event flag/volume controls borrow existing live arrays, never a copy.
 * Refused accepted prefixes outlive room/context rebinding until close/open. */
static struct {
    RecvxGameSoundContext *context;
    uint64_t session, generation;
    unsigned active, task_prefix, operation;
    int result, type, slot;
    const char *phase;
} user_sound_control;

static int user_sound_required(const char *phase,int result)
{
    if (!user_sound_control.active) {
        user_sound_control.active=1u;
        user_sound_control.result=result==-2 ? -2 : -1;
        user_sound_control.phase=phase;
        if (user_sound_control.context) user_sound_control.context->source_sound_failed=1u;
        fprintf(stderr,"Sound user control refused: boundary=ROUTE-SOUND-CONTROLS-01 "
            "phase=%s operation=%u type=%d slot=%d result=%d session=%llu generation=%llu "
            "prefix=retained replay=refused\n",phase,user_sound_control.operation,
            user_sound_control.type,user_sound_control.slot,user_sound_control.result,
            (unsigned long long)user_sound_control.session,(unsigned long long)user_sound_control.generation);
    }
    return user_sound_control.result;
}

void recvx_game_sound_user_task_result(void *context,int accepted)
{
    if (context!=user_sound_control.context || !user_sound_control.task_prefix) return;
    if (!accepted) user_sound_required("task-after-user-control",-1);
    else user_sound_control.task_prefix=0u;
}

static int sound_init_required(const char *phase,int result)
{
    if (!sound_init_failure.active) {
        sound_init_failure.active=1u;
        sound_init_failure.result=result==-2 ? -2 : -1;
        sound_init_failure.slot=sound_init_slot;
        sound_init_failure.session=enemy_sound_session;
        sound_init_failure.generation=sound_init_generation;
        sound_init_failure.phase=phase;
        if (sound_init_context) sound_init_context->source_sound_failed=1u;
        fprintf(stderr,"Sound initialization REQUIRED: boundary=SOUND-START-INIT-SOURCE-OWNER-01 "
            "command=3 phase=%s result=%d slot=%d session=%llu generation=%llu "
            "source_prefix=retained replay=refused\n",phase,sound_init_failure.result,sound_init_slot,
            (unsigned long long)enemy_sound_session,(unsigned long long)sound_init_generation);
    }
    return sound_init_failure.result;
}

void recvx_game_sound_init_context(void *context,uint64_t generation)
{
    sound_init_context=context;
    sound_init_generation=generation;
}

void recvx_game_sound_init_task_result(void *context,int accepted)
{
    if (context!=sound_init_context || !sound_init_task_prefix) return;
    if (!accepted) sound_init_required("bhInitEvent-after-command3",-1);
    else sound_init_task_prefix=0u;
}

int recvx_game_sound_object_required(const char *phase,int result)
{
    result = result == -2 ? -2 : -1;
    if (!object_source_active && !object_session_prefix) return result;
    if (!object_sound_failure.active) {
        object_sound_failure.active = 1u;
        object_sound_failure.result = result;
        object_sound_failure.object = object_current;
        object_sound_failure.slot = object_current_slot;
        object_sound_failure.session = enemy_sound_session;
        object_sound_failure.generation = object_sound_context ? object_sound_context->occlusion_generation : 0;
        object_sound_failure.phase = phase;
        if (object_sound_context) object_sound_context->source_sound_failed = 1u;
        /* This phase comes only from fixed source/driver rejection sites. */
        fprintf(stderr, "Native boundary failure: boundary=sound.object caller=recvx_game_sound_object_required "
            "reason=%s result=%d object=%d slot=%d generation=%llu\n",
            phase, result, object_current, object_current_slot,
            (unsigned long long)object_sound_failure.generation);
        fprintf(stderr,"Object sound REQUIRED: boundary=OBJECT-SE-CONTINUOUS-SOURCE-OWNER-01 "
            "phase=%s result=%d object=%d slot=%d session=%llu generation=%llu "
            "source_prefix=retained replay=refused\n",phase,result,object_current,object_current_slot,
            (unsigned long long)enemy_sound_session,(unsigned long long)object_sound_failure.generation);
    }
    return object_sound_failure.result;
}

void recvx_game_sound_object_context(void *context,uint64_t generation)
{
    object_sound_context = context;
    object_room_generation = generation;
}

void recvx_game_sound_object_task_result(void *context,int accepted)
{
    if (context != object_sound_context || !object_event_prefix) return;
    if (!accepted) {
        object_source_active = 1u;
        recvx_game_sound_object_required("event-after-object-prefix", -1);
        object_source_active = 0u;
    } else object_event_prefix = 0u;
}

int recvx_game_sound_object_tick_result(int accepted)
{
    if (object_tick_prefix && !accepted) {
        object_source_active=1u;
        recvx_game_sound_object_required("task21-after-object-prefix",-1);
        object_source_active=0u;
    }
    if (accepted) object_tick_prefix=0u;
    return accepted;
}

int recvx_game_sound_object_request_index(int index,int *object)
{
    if (!object || index < 0 || index >= 16 || ObjectReqList[index] >= 16)
        return recvx_game_sound_object_required("request-index", -2);
    *object = ObjectReqList[index];
    object_current = *object;
    if (object_source_active) object_tick_prefix=1u;
    return 0;
}

int recvx_game_sound_object_slot_index(int slot)
{
    object_current_slot = slot;
    if (object_source_active) object_tick_prefix=1u;
    if (slot < 0 || slot >= 3) return recvx_game_sound_object_required("slot-index", -2);
    return 0;
}

int recvx_game_sound_tick_object(void)
{
    const int refused=recvx_system_sound_control_status();
    if (refused) return refused;
    if (object_sound_failure.active) return object_sound_failure.result;
    if (!ready) return -1;
    if (object_sound_context && object_sound_context->source_sound_failed) return -1;
    /* This source gate precedes every room/spatial/backend demand. */
    if (StartInitScriptFlag) return recvx_source_object_manager();
    object_source_active = 1u;
    object_current = object_current_slot = -1;
    const int result = recvx_source_object_manager();
    if (object_tick_prefix) object_session_prefix=1u;
    const int retained = result ? recvx_game_sound_object_required("manager-source", result) : 0;
    object_source_active = 0u;
    return retained;
}
/* Call-scoped execution policy, never a second stop state machine. */
static unsigned enemy_modal_stop_mode; /* 1: production receipt, 2: atomic facade */
/* A production departure may clear requests before a later service refuses.
 * This receipt lives through ordinary room rebinding until terminal retirement. */
static struct {
    unsigned active, in_flight, previous_prefix;
    int result, slot;
    const char *phase;
    uint64_t session, room_generation;
    unsigned room_key;
    struct RecvxDisc *disc;
    RecvxGameSoundContext *context;
} room_fade_failure;
static unsigned room_fade_mode; /* 1: production; 2: admitted atomic facade. */
static const RecvxAdxFadeOutStage *room_fade_adx_stage; /* call-local borrow only */
/* Derived in-flight bank request. GetRoomSoundCaseNo is consumed exactly
 * once even when the existing audio owner asks the loader to retry. */
static struct {
    unsigned active, accepted;
    struct RecvxDisc *disc;
    unsigned archive_number, stage, room, key;
    unsigned command_waits; /* 仅统计本次换库等待，不参与准入。 */
    char name[32];
} room_case_request;
#include "room_sound_request.inc"
static const char *room_midi_archive(const RecvxGameSoundContext *context);
static unsigned room_midi_archive_number(const RecvxGameSoundContext *context);
static unsigned sound_u16(const unsigned char *p);
/* Persistent room read0/read1 owner. The staged room transaction remains
 * atomic; this owner carries IDX/AFS bytes through the shared ADXF service. */
static struct {
    unsigned active, phase; /* 1=IDX, 2=payload, 3=ready, 4=failed */
    int result;
    unsigned key_absent; /* Set only when a well-formed IDX lacks the key. */
    RecvxDisc *disc;
    unsigned archive_number, key, entry;
    ADXF index_handle, pack_handle;
    unsigned char *index_data, *pack_data;
    size_t index_size, index_capacity, pack_size, pack_capacity;
    RecvxRange archive_range, entry_range;
    RecvxAfs archive;
} room_read_owner;

static void room_read_owner_reset(void)
{
    if (room_read_owner.index_handle) ADXF_Close(room_read_owner.index_handle);
    if (room_read_owner.pack_handle) ADXF_Close(room_read_owner.pack_handle);
    free(room_read_owner.index_data);
    free(room_read_owner.pack_data);
    memset(&room_read_owner, 0, sizeof(room_read_owner));
}
static int room_read_owner_step(const RecvxGameSoundContext *context)
{
    if (!context || !context->disc) return -2;
    const unsigned archive_number = room_midi_archive_number(context);
    if (room_read_owner.active && (room_read_owner.disc != context->disc ||
        room_read_owner.archive_number != archive_number || room_read_owner.key != context->room_sound_key))
        return RECVX_GAME_SOUND_WAITING;
    if (room_read_owner.result) return room_read_owner.result;
    if (!room_read_owner.active) {
        char index_name[32], archive_name[32]; RecvxRange index_range;
        snprintf(index_name,sizeof(index_name),"MULTSPQ%u.IDX",archive_number);
        snprintf(archive_name,sizeof(archive_name),"MULTSPQ%u.AFS",archive_number);
        if (!recvx_disc_find(context->disc,index_name,&index_range) ||
            !recvx_disc_find(context->disc,archive_name,&room_read_owner.archive_range) ||
            index_range.size < 2 || index_range.size > 4096 || (index_range.size & 1u) ||
            !recvx_afs_open(context->disc,room_read_owner.archive_range,&room_read_owner.archive)) return -1;
        room_read_owner.index_size=(size_t)index_range.size;
        room_read_owner.index_capacity=(room_read_owner.index_size+2047u)&~(size_t)2047u;
        room_read_owner.index_data=malloc(room_read_owner.index_capacity);
        room_read_owner.index_handle=ADXF_OpenRange(index_range);
        if (!room_read_owner.index_data || !room_read_owner.index_handle ||
            ADXF_ReadNw32Host(room_read_owner.index_handle,(int)(room_read_owner.index_capacity/2048u),
                room_read_owner.index_data,room_read_owner.index_capacity)<=0) { room_read_owner_reset(); return -1; }
        room_read_owner.active=1u; room_read_owner.phase=1u; room_read_owner.disc=context->disc;
        room_read_owner.archive_number=archive_number; room_read_owner.key=context->room_sound_key;
        return RECVX_GAME_SOUND_WAITING;
    }
    if (room_read_owner.phase==1u) {
        const int status=ADXF_GetStat(room_read_owner.index_handle);
        if (status==ADXF_STAT_READING) return RECVX_GAME_SOUND_WAITING;
        if (status!=ADXF_STAT_READEND) { room_read_owner.phase=4u; room_read_owner.result=status==ADXF_STAT_ERROR?-1:-2; return room_read_owner.result; }
        ADXF_Close(room_read_owner.index_handle); room_read_owner.index_handle=NULL;
        unsigned selected=UINT32_MAX; int terminated=0;
        for (unsigned i=0;i<room_read_owner.index_size/2u;++i) { const unsigned key=sound_u16(room_read_owner.index_data+i*2u); if (key==65535u) { terminated=1; break; } if (key==room_read_owner.key) { selected=i; break; } }
        if (selected==UINT32_MAX) { room_read_owner.phase=4u; room_read_owner.key_absent=(unsigned)terminated; room_read_owner.result=terminated?-1:-2; return room_read_owner.result; }
        if (!recvx_afs_entry(room_read_owner.disc,&room_read_owner.archive,selected,&room_read_owner.entry_range) || !room_read_owner.entry_range.size || room_read_owner.entry_range.size>16u*1024u*1024u || room_read_owner.entry_range.size>SIZE_MAX-2047u) { room_read_owner.phase=4u; room_read_owner.result=-1; return room_read_owner.result; }
        room_read_owner.entry=selected; room_read_owner.pack_size=(size_t)room_read_owner.entry_range.size; room_read_owner.pack_capacity=(room_read_owner.pack_size+2047u)&~(size_t)2047u;
        room_read_owner.pack_data=malloc(room_read_owner.pack_capacity); room_read_owner.pack_handle=ADXF_OpenRange(room_read_owner.entry_range);
        if (!room_read_owner.pack_data || !room_read_owner.pack_handle || ADXF_ReadNw32Host(room_read_owner.pack_handle,(int)(room_read_owner.pack_capacity/2048u),room_read_owner.pack_data,room_read_owner.pack_capacity)<=0) { room_read_owner.phase=4u; room_read_owner.result=-1; return -1; }
        room_read_owner.phase=2u;
    }
    if (room_read_owner.phase==2u) { const int status=ADXF_GetStat(room_read_owner.pack_handle); if (status==ADXF_STAT_READING) return RECVX_GAME_SOUND_WAITING; if (status!=ADXF_STAT_READEND) { room_read_owner.phase=4u; room_read_owner.result=status==ADXF_STAT_ERROR?-1:-2; return room_read_owner.result; } ADXF_Close(room_read_owner.pack_handle); room_read_owner.pack_handle=NULL; room_read_owner.phase=3u; }
    return room_read_owner.phase==3u ? 0 : room_read_owner.result;
}
static int room_read_owner_copy(unsigned char **output,size_t *size)
{
    if (!output || !size || !room_read_owner.active || room_read_owner.phase!=3u || !room_read_owner.pack_data || !room_read_owner.pack_size) return -1;
    unsigned char *copy=malloc(room_read_owner.pack_size); if (!copy) return -1; memcpy(copy,room_read_owner.pack_data,room_read_owner.pack_size); *output=copy; *size=room_read_owner.pack_size; return 0;
}
static RecvxGameSoundContext *enemy_sound_context;
/* Successful bank4 resource identity; shared by every source voice caller.
 * A player key alone cannot identify MULTSPQ1/2 or a different disc owner. */
static struct {
    unsigned valid;
    struct RecvxDisc *disc;
    unsigned archive_number, key;
} player_voice_bank_receipt;
/* A voice pack may have already accepted earlier source headers when a later
 * header or the final FX tail is refused. Keep that prefix bound to its
 * target and stop a later CallPlayerVoice from replaying it into another
 * bank/session. The successful receipt is published only after the tail. */
static struct {
    unsigned active, accepted_prefix, bank4_written, cursor;
    unsigned request, read_mode, read_phase, asynchronous, transfer_accepted;
    unsigned player, entry, headers;
    char name[32];
    int result;
    struct RecvxDisc *disc;
    unsigned archive_number, key;
    unsigned char *data;
    size_t size;
    ADXF index_handle, pack_handle;
    unsigned char *index_data;
    size_t index_size, index_capacity;
    RecvxRange archive_range, entry_range;
    RecvxAfs archive;
} player_voice_bank_pending;
#include "voice_bank_request.inc"

static void player_voice_bank_reset_pending(void)
{
    if (player_voice_bank_pending.index_handle)
        ADXF_Close(player_voice_bank_pending.index_handle);
    if (player_voice_bank_pending.pack_handle)
        ADXF_Close(player_voice_bank_pending.pack_handle);
    free(player_voice_bank_pending.index_data);
    free(player_voice_bank_pending.data);
    memset(&player_voice_bank_pending, 0, sizeof(player_voice_bank_pending));
}
static int player_voice_bank_load(RecvxGameSoundContext *sound);

static void reset_object_se_requests(void)
{
    memset(ObjectReqList, 0, sizeof(ObjectReqList));
}

/* Refused original writes cannot be retried after a room context rebind. */
int recvx_game_sound_enemy_required(const char *phase,int result)
{
    if (!enemy_sound_failure.active) {
        enemy_sound_failure.active = 1u;
        enemy_sound_failure.result = result == -2 ? -2 : -1;
        enemy_sound_failure.phase = phase;
        enemy_sound_failure.enemy = enemy_sound_current_enemy;
        enemy_sound_failure.slot = enemy_sound_current_slot;
        enemy_sound_failure.lane = enemy_sound_current_lane;
        enemy_sound_failure.session = enemy_sound_session;
        if (enemy_sound_context) {
            enemy_sound_failure.room_generation = enemy_sound_context->occlusion_generation;
            enemy_sound_failure.room_key = enemy_sound_context->room_sound_key;
            enemy_sound_failure.source_ss_flg = enemy_sound_context->source_ss_flg;
            enemy_sound_failure.disc = enemy_sound_context->disc;
            enemy_sound_context->source_sound_failed = 1u;
        }
        fprintf(stderr,"Enemy sound REQUIRED: boundary=ENEMY-SOUND-SOURCE-FAMILY-01 phase=%s "
            "result=%d enemy=%d slot=%d lane=%d task=actor-or-21 session=%llu room_generation=%llu "
            "room_key=%u source_ss_flg=0x%x disc=%p source_prefix=retained replay=refused\n",
            phase,enemy_sound_failure.result,enemy_sound_failure.enemy,enemy_sound_failure.slot,
            enemy_sound_failure.lane,(unsigned long long)enemy_sound_failure.session,
            (unsigned long long)enemy_sound_failure.room_generation,enemy_sound_failure.room_key,
            enemy_sound_failure.source_ss_flg,(void *)enemy_sound_failure.disc);
    }
    return enemy_sound_failure.result;
}

void recvx_game_sound_enemy_task_result(void *context,int accepted)
{
    if (context != enemy_sound_context || !enemy_sound_actor_prefix) return;
    if (!accepted) recvx_game_sound_enemy_required("actor-task-after-request", -1);
    else enemy_sound_actor_prefix = 0u;
}

static void enemy_sound_reset_session(void)
{
    memset(EnemyInfo, 0, sizeof(EnemyInfo));
    memset(RequestList, 0, sizeof(RequestList));
    MaxRequestList = 0;
    memset(enemy_sound_request_generation, 0, sizeof(enemy_sound_request_generation));
    memset(&enemy_sound_failure, 0, sizeof(enemy_sound_failure));
    enemy_sound_current_enemy = enemy_sound_current_slot = enemy_sound_current_lane = -1;
    enemy_sound_actor_prefix = 0u;
    enemy_modal_stop_mode = 0u;
    enemy_sound_context = NULL;
    object_sound_context = NULL;
    object_room_generation = 0;
    memset(object_request_generation, 0, sizeof(object_request_generation));
    memset(object_slot_receipt, 0, sizeof(object_slot_receipt));
    memset(&object_sound_failure, 0, sizeof(object_sound_failure));
    object_current = object_current_slot = -1;
    object_source_active = object_event_prefix = object_tick_prefix = object_session_prefix = 0u;
    sound_init_context=NULL;
    sound_init_generation=0;
    sound_init_task_prefix=sound_init_session_prefix=0u;
    memset(&sound_init_failure,0,sizeof(sound_init_failure));
    sound_init_slot=-1;
    memset(&user_sound_control,0,sizeof(user_sound_control));
    memset(&room_fade_failure, 0, sizeof(room_fade_failure));
    room_fade_mode = 0u;
    room_fade_adx_stage = NULL;
}

int recvx_game_sound_enemy_spatial(const NJS_POINT3 *position,char *pan,char *volume,float *distance)
{
    if (!ready || !enemy_sound_context || !enemy_sound_context->camera_valid)
        return recvx_game_sound_enemy_required("request-spatial-owner", -1);
    int8_t prepared_pan, prepared_volume;
    const float point[3] = {position->x, position->y, position->z};
    const int result = recvx_game_sound_spatial_position(enemy_sound_context->camera_position,
        enemy_sound_context->camera_angle, point, CurrentRoomFxLevel, 0,
        &prepared_pan, &prepared_volume, distance);
    if (result) return recvx_game_sound_enemy_required("request-spatial", result);
    *pan = (char)prepared_pan;
    *volume = (char)prepared_volume;
    return 0;
}

int recvx_game_sound_enemy_status(int slot,int *playing)
{
    enemy_sound_current_enemy = enemy_sound_current_lane = -1;
    enemy_sound_current_slot = slot;
    if (slot < 0 || slot >= 6) return recvx_game_sound_enemy_required("manager-status-slot", -2);
    const int result = recvx_system_sound_enemy_status((unsigned)slot, playing);
    return result ? recvx_game_sound_enemy_required("manager-status", result) : 0;
}

int recvx_game_sound_enemy_collision(int enemy,const NJS_POINT3 *position,int *attenuation)
{
    enemy_sound_current_enemy = enemy;
    enemy_sound_current_slot = enemy_sound_current_lane = -1;
    if (enemy < 0 || enemy >= 128) return recvx_game_sound_enemy_required("manager-enemy", -2);
    if (!enemy_sound_context || !enemy_sound_context->occlusion_generation ||
        !enemy_sound_context->sound_collision)
        return recvx_game_sound_enemy_required("manager-collision-owner", -1);
    const Enemy *eip = &EnemyInfo[enemy];
    for (unsigned lane = 0; lane < 2u; ++lane) {
        if (!(lane ? eip->ReqFlagV : eip->ReqFlag)) continue;
        if (enemy_sound_request_generation[enemy][lane] != enemy_sound_context->occlusion_generation) {
            enemy_sound_current_lane = (int)lane;
            return recvx_game_sound_enemy_required("manager-request-generation", -1);
        }
    }
    const float point[3] = {position->x, position->y, position->z};
    const int result = enemy_sound_context->sound_collision(enemy_sound_context->sound_collision_context,
        enemy_sound_context->occlusion_generation, enemy_sound_context->occlusion_camera, point, attenuation);
    return result ? recvx_game_sound_enemy_required("manager-collision", result) : 0;
}

int recvx_game_sound_enemy_stop(unsigned slot)
{
    enemy_sound_current_slot = (int)slot;
    if (slot < 6u) enemy_sound_current_lane = EnemySlotInfo[slot].Attrib ? 1 : 0;
    const int result = recvx_system_sound_enemy_stop(slot);
    return result ? recvx_game_sound_enemy_required("call-stop", result) : 0;
}

int recvx_game_sound_enemy_port(int slot,const char *phase)
{
    int playing;
    if (slot < 0 || slot >= 6) return recvx_game_sound_enemy_required(phase, -2);
    enemy_sound_current_slot = slot;
    const int result = recvx_system_sound_enemy_status((unsigned)slot, &playing);
    return result ? recvx_game_sound_enemy_required(phase, result) : 0;
}

int recvx_game_sound_enemy_submit(SND_REQ *request)
{
    if (request != &RequestInfo || request->SlotNo >= 6u)
        return recvx_game_sound_enemy_required("call-request-owner", -2);
    enemy_sound_current_slot = (int)request->SlotNo;
    enemy_sound_current_lane = EnemySlotInfo[request->SlotNo].Attrib ? 1 : 0;
    const int owner = recvx_game_sound_enemy_port((int)request->SlotNo, "call-play-port");
    if (owner) return owner;
    const int result = recvx_source_ex_play_se(request);
    if (result)
        fprintf(stderr, "Enemy SE delivery refused: slot=%u bank=%d program=%d priority=%d "
            "pan=%d/%d volume=%d/%d pitch=%d/%d fx=%d/%d source_prefix=retained\n",
            request->SlotNo, request->BankNo, request->ListNo, request->Priority,
            request->Pan, request->PanDelayTime, request->Volume, request->VolumeDelayTime,
            request->Pitch, request->PitchDelayTime, request->FxInput, request->FxLevel);
    return result ? recvx_game_sound_enemy_required("call-play", result) : 0;
}

int recvx_game_sound_enemy_fade(unsigned slot,int start,int last,int frames)
{
    const int result = recvx_system_sound_source_fade_request(slot, start, (float)last, frames);
    return result ? recvx_game_sound_enemy_required("call-fade", result) : 0;
}

/* Admit each original crossing where demanded, preserving earlier slots.
 * The independent facade performs its historical complete preflight first. */
static int enemy_modal_port(int index,int port)
{
    if (index < 0 || index >= 6) return -2;
    if (enemy_modal_stop_mode == 1u) {
        enemy_sound_current_slot = index;
        enemy_sound_current_enemy = EnemySlotInfo[index].EnemyNo;
        enemy_sound_current_lane = EnemySlotInfo[index].Attrib ? 1 : 0;
    }
    if (port != index) return -2;
    /* The atomic facade admitted the whole serialized port set before entry.
     * Device callback health may change, so commit must not query it again. */
    if (enemy_modal_stop_mode == 2u) return 0;
    int playing;
    return recvx_system_sound_enemy_status((unsigned)port, &playing);
}

int recvx_game_sound_enemy_modal_fade(int index,int port,int function,short timer)
{
    const int owner = enemy_modal_port(index, port);
    if (owner) return owner;
    if (function != 2 || timer != 200) return -2;
    if (enemy_modal_stop_mode != 2u) {
        if (SeInfo[port].PanFunc) return -1;
        const int result = recvx_system_sound_prepare_fade_out(1u << (unsigned)port);
        if (result) return result;
    }
    RequestSeFadeFunction(port, function, timer);
    return 0;
}

int recvx_game_sound_enemy_modal_stop(int index,int port)
{
    const int owner = enemy_modal_port(index, port);
    if (owner) return owner;
    if (enemy_modal_stop_mode == 2u) {
        StopSe((unsigned)port);
        return 0;
    }
    return recvx_system_sound_enemy_stop((unsigned)port);
}

int recvx_game_sound_stop_enemies(void *context)
{
    RecvxGameSoundContext *sound = context;
    if (enemy_sound_failure.active) return enemy_sound_failure.result;
    if (!ready || !sound || !sound->occlusion_generation || sound->source_sound_failed ||
        enemy_modal_stop_mode) return -1;
    /* Only the real persistent production caller binds a context. */
    enemy_sound_context = sound;
    enemy_sound_current_enemy = enemy_sound_current_slot = enemy_sound_current_lane = -1;
    sound->source_sound_prefix = 1u;
    enemy_sound_actor_prefix = 1u;
    enemy_modal_stop_mode = 1u;
    const int result = AllStopEnemySe();
    enemy_modal_stop_mode = 0u;
    return result ? recvx_game_sound_enemy_required("modal-stop-source", result) : 0;
}

#include "direct_enemy_sound.inc"

int recvx_game_sound_play_enemy_event(void *context,unsigned slot,
    const float position[3],unsigned number)
{
    RecvxGameSoundContext *sound = context;
    if (enemy_sound_failure.active) return enemy_sound_failure.result;
    enemy_sound_context = sound;
    enemy_sound_current_slot = slot < 6u ? (int)slot : -1;
    enemy_sound_current_enemy = enemy_sound_current_lane = -1;
    if (sound) sound->source_sound_prefix = 1u;
    enemy_sound_actor_prefix = 1u;
    if (slot >= 6u || number > 65535u || !position)
        return recvx_game_sound_enemy_required("event-play-arguments", -2);
    for (unsigned axis = 0; axis < 3u; ++axis)
        if (!isfinite(position[axis]))
            return recvx_game_sound_enemy_required("event-play-position", -2);
    if (!ready || !sound || !sound->camera_valid || !sound->occlusion_generation ||
        sound->source_sound_failed || enemy_modal_stop_mode)
        return recvx_game_sound_enemy_required("event-play-owner", -1);
    const int result = source_CallEnemySe(sound,(int)slot,position,(int)number);
    fprintf(stderr,"Original direct enemy SE: slot=%u sound=0x%04x bank=3 result=%d position=%.6f/%.6f/%.6f prefix=retained\n",
        slot,number,result,position[0],position[1],position[2]);
    return result ? recvx_game_sound_enemy_required("event-play-source", result) : 0;
}

int recvx_game_sound_stop_enemy_event(void *context,unsigned slot)
{
    RecvxGameSoundContext *sound = context;
    if (enemy_sound_failure.active) return enemy_sound_failure.result;
    /* bhEneSeOff has already consumed its two-byte source cursor prefix.
     * Even an unavailable owner must remain terminal across room rebinding. */
    enemy_sound_context = sound;
    enemy_sound_current_slot = slot < 6u ? (int)slot : -1;
    enemy_sound_current_enemy = enemy_sound_current_lane = -1;
    if (sound) sound->source_sound_prefix = 1u;
    enemy_sound_actor_prefix = 1u;
    if (slot >= 6u) return recvx_game_sound_enemy_required("event-stop-slot", -2);
    enemy_sound_current_enemy = EnemySlotInfo[slot].EnemyNo;
    enemy_sound_current_lane = EnemySlotInfo[slot].Attrib ? 1 : 0;
    if (!ready || !sound || !sound->occlusion_generation || sound->source_sound_failed ||
        enemy_modal_stop_mode) return recvx_game_sound_enemy_required("event-stop-owner", -1);
    /* The source leaf only stops DefEne[slot]. In particular, do not apply
     * AllStopEnemySe's identity/request clears to this single-slot caller. */
    const int result = StopEnemySe((int)slot);
    return result ? recvx_game_sound_enemy_required("event-stop-source", result) : 0;
}

int recvx_game_sound_stop_enemies_atomic(void)
{
    /* No transient context binding and no changes to the session refusal owner.
     * Device facade has already preflighted its independent batch contract. */
    if (enemy_modal_stop_mode) return -1;
    enemy_modal_stop_mode = 2u;
    const int result = AllStopEnemySe();
    enemy_modal_stop_mode = 0u;
    return result;
}

/* Only the unconsumed body lane belongs to the pre-scenario footstep.
 * A submitted port, voice lane or replacement command has its own lifetime. */
void recvx_game_sound_retire_dog_step(RecvxGameSoundContext *sound,unsigned enemy_number,
    uint64_t generation)
{
    if(!sound || !generation || enemy_number>=128u || sound->occlusion_generation!=generation ||
       enemy_sound_request_generation[enemy_number][0]!=generation)return;
    Enemy *request=&EnemyInfo[enemy_number];
    if(!request->ReqFlag || request->CallFlag!=1 || request->SeNo!=0x12300)return;
    request->ReqFlag=0;
    fprintf(stderr,"Enemy start step retired: generation=%llu slot=%u se=0x12300 reason=hidden-after-scd0\n",
        (unsigned long long)generation,enemy_number);
}

int recvx_game_sound_stop_scanner(void *context,unsigned enemy_number)
{
    RecvxGameSoundContext *sound=context;
    if(enemy_sound_failure.active)return enemy_sound_failure.result;
    if(enemy_number>=128u)return -2;
    if(!ready || !sound || !sound->occlusion_generation || sound->source_sound_failed)return -1;
    /* EN11 shares the enemy bank with other actors. The original positive
     * ChechPlayEnemySe test only checks actor identity, not the SE word. */
    Enemy *request=&EnemyInfo[enemy_number];
    if(request->ReqFlag && request->SeNo==0x11300) {
        if(enemy_sound_request_generation[enemy_number][0]!=sound->occlusion_generation)return -1;
        request->ReqFlag=0;
        sound->source_sound_prefix=enemy_sound_actor_prefix=1u;
    }
    for(unsigned i=0;i<6u;++i) {
        EnemySlot *voice=&EnemySlotInfo[i];
        if(!voice->Flag || voice->EnemyNo!=enemy_number || voice->Attrib || voice->SeNo!=0x11300)continue;
        const int result=recvx_game_sound_stop_enemy_event(sound,i);
        if(result)return result;
        /* Same retirement as the idle port branch in ManageEnemySe. */
        voice->Flag=0;
        voice->EnemyNo=0;
        voice->SeNo=0;
        voice->Attrib=0;
        voice->Prio=0;
    }
    recvx_contact_sound_discharge();
    return 0;
}

int recvx_game_sound_enemy_check(void *context,unsigned enemy_number,int sound_number)
{
    (void)context;
    if (enemy_number >= 128u) return -2;
    if (enemy_sound_failure.active) return enemy_sound_failure.result;
    return recvx_source_enemy_check((int)enemy_number, sound_number);
}

int recvx_game_sound_request_enemy_basic(void *context,unsigned enemy_number,
    const float position[3],int sound_number,int flag,int fade)
{
    if (enemy_sound_failure.active) return enemy_sound_failure.result;
    /* CoreDie uses a signed int to carry the original packed enemy SE word. */
    if (enemy_number >= 128u || !position ||
        (sound_number < 0 && (uint32_t)sound_number!=0x8000020au) || (flag!=0 && flag!=1) || fade<0 ||
        !isfinite(position[0]) || !isfinite(position[1]) || !isfinite(position[2])) return -2;
    RecvxGameSoundContext *sound = context;
    if (!ready || !sound || !sound->camera_valid || !sound->occlusion_generation ||
        sound->source_sound_failed) return -1;
    enemy_sound_context = sound;
    enemy_sound_current_enemy = (int)enemy_number;
    enemy_sound_current_slot = -1;
    enemy_sound_current_lane = (sound_number & 0xF000000) ? 1 : 0;
    Enemy *eip = &EnemyInfo[enemy_number];
    /* Pos/Pan/Vol are shared by both source lanes: reject stale pending work
     * before replacing their shared request-time fields. No invented room reset. */
    for (unsigned lane = 0; lane < 2u; ++lane)
        if ((lane ? eip->ReqFlagV : eip->ReqFlag) &&
            enemy_sound_request_generation[enemy_number][lane] != sound->occlusion_generation)
            return recvx_game_sound_enemy_required("request-overwrite-generation", -1);
    NJS_POINT3 point = {position[0], position[1], position[2]};
    sound->source_sound_prefix = 1u;
    enemy_sound_actor_prefix = 1u;
    const int result = recvx_source_enemy_request_basic((int)enemy_number, &point, sound_number,flag,fade);
    if (result) return recvx_game_sound_enemy_required("request-source", result);
    enemy_sound_request_generation[enemy_number][enemy_sound_current_lane] = sound->occlusion_generation;
    return 0;
}

int recvx_game_sound_request_enemy(void *context,unsigned enemy_number,const float position[3],int sound_number) {
    return recvx_game_sound_request_enemy_basic(context,enemy_number,position,sound_number,1,0);
}

int recvx_game_sound_request_player_voice(void *context, unsigned sound_number)
{
    RecvxGameSoundContext *sound = (RecvxGameSoundContext *)context;
    if (!sound) {
        fprintf(stderr, "Player voice rejected: reason=context-null sound=0x%04x\n", sound_number & 0xffffu);
        return -1;
    }
    if (sound_number > 0xffffu) {
        fprintf(stderr, "Player voice rejected: reason=sound-number-invalid sound=0x%08x\n", sound_number);
        return -2;
    }
    if (!ready) {
        fprintf(stderr, "Player voice rejected: reason=sound-not-ready sound=0x%04x player=%u room=%u\n",
            sound_number, sound->player_id, sound->room_sound_key);
        return -1;
    }
    if (!sound->camera_valid) {
        fprintf(stderr, "Player voice rejected: reason=camera-invalid sound=0x%04x player=%u room=%u\n",
            sound_number, sound->player_id, sound->room_sound_key);
        return -1;
    }
    /* bank2 is an authored alternate voice route, but cannot bypass a
     * retained voice-pack prefix merely because a room rebound its context. */
    if (player_voice_bank_pending.active) {
        /* A healthy Vsync request owns its own prefix; a rejected synchronous
         * play cannot import it into a second task's failure receipt. */
        if (player_voice_bank_pending.result && player_voice_bank_pending.accepted_prefix)
            sound->source_sound_prefix = sound->source_sound_failed = 1u;
        return player_voice_bank_pending.result == -2 ? -2 : -1;
    }
    if (sound->source_sound_failed) return -1;
    const unsigned bank = (sound_number >> 8) & 0xfu;
    const unsigned program = sound_number & 0xffu;
    if (bank != 4u && bank != 2u) {
        fprintf(stderr, "Player voice rejected: reason=bank-invalid sound=0x%04x bank=%u program=%u\n",
            sound_number, bank, program);
        return -2;
    }
    if (bank == 4u) {
        const int result = player_voice_bank_load(sound);
        if (result) {
            fprintf(stderr, "Native boundary failure: boundary=audio.player-voice.bank caller=player_voice_bank_load "
                "reason=bank-load-failed code=0x%04x player=%u flags=0x%x result=%d\n",
                sound_number, (unsigned)sound->player_id, (unsigned)sound->source_ss_flg, result);
            fprintf(stderr, "Player voice rejected: reason=bank-load-failed sound=0x%04x bank=%u program=%u result=%d "
                "player=%u source_ss_flg=0x%x disc=%p\n",
                sound_number, bank, program, result, sound->player_id, sound->source_ss_flg,
                (void *)sound->disc);
            return result == -2 ? -2 : -1;
        }
    }
    /* Resource preparation belongs to the checked submission. Preserve the
     * original request prefix even if that later service refuses the play. */
    sound->source_sound_prefix = 1u;
    const int result = recvx_source_player_voice(sound, (int)sound_number);
    if (result) sound->source_sound_failed = 1u;
    fprintf(stderr, "Original player voice delivery: sound=0x%04x bank=%u program=%u "
        "result=%d slot=%u source_prefix=live replay=%s\n",
        sound_number, bank, program, result, RequestInfo.SlotNo,
        result ? "refused" : "ready");
    return result;
}

int recvx_game_sound_tick_enemy(void)
{
    if (enemy_sound_failure.active) return enemy_sound_failure.result;
    if (!ready) return -1;
    if (enemy_sound_context && enemy_sound_context->source_sound_failed && enemy_sound_actor_prefix)
        return recvx_game_sound_enemy_required("actor-task-prefix", -1);
    const int result = recvx_source_enemy_manager();
    return result ? recvx_game_sound_enemy_required("manager-source", result) : 0;
}

int recvx_game_sound_register_object(int number, const float position[3], int sound, int priority)
{
    if (number < 0 || number >= 16 || !position || priority < 0 || priority > 255 ||
        MaxObjectReqList < 0 || MaxObjectReqList > 16) return -2;
    int registered = 0;
    for (int i = 0; i < MaxObjectReqList; ++i) {
        if (ObjectReqList[i] >= 16) return -2;
        if (ObjectReqList[i] == number) registered = 1;
    }
    if (!registered && MaxObjectReqList == 16) return -1;
    NJS_POINT3 point = {position[0], position[1], position[2]};
    RegistObjectSe(number, &point, sound, priority);
    return 0;
}

int recvx_game_sound_register_object_source(void *context,int number,
    const float position[3],int sound,int priority)
{
    const int refused=recvx_system_sound_control_status();
    if (refused) return refused;
    if (object_sound_failure.active) return object_sound_failure.result;
    RecvxGameSoundContext *owner = context;
    if (!owner) return -1;
    object_current=number; object_current_slot=-1;
    object_source_active=object_event_prefix=object_session_prefix=1u;
    owner->source_sound_prefix=1u;
    int admission=0;
    if (!ready || owner!=object_sound_context || !object_room_generation || owner->source_sound_failed) admission=-1;
    else if (!position || number<0 || number>=16) admission=-2;
    else for (unsigned axis=0;axis<3;++axis) if (!isfinite(position[axis])) { admission=-2; break; }
    if (admission) {
        const int retained=recvx_game_sound_object_required("event-registration-admission",admission);
        object_source_active=0u;
        return retained;
    }
    object_sound_context=owner;
    const int result = recvx_game_sound_register_object(number,position,sound,priority);
    if (!result) object_request_generation[number] = object_room_generation;
    const int retained = result ? recvx_game_sound_object_required("event-registration", result) : 0;
    object_source_active = 0u;
    return retained;
}

int recvx_game_sound_object_spatial(int object,const NJS_POINT3 *position,int type,
    char *pan,char *volume,float *distance)
{
    object_current = object;
    if (object < 0 || object >= 16 || !position || !pan || !volume || !distance)
        return recvx_game_sound_object_required("spatial-operands", -2);
    if (!object_sound_context || !object_sound_context->camera_valid ||
        !object_sound_context->occlusion_generation ||
        object_request_generation[object] != object_sound_context->occlusion_generation)
        return recvx_game_sound_object_required("request-generation", -1);
    const float point[3] = {position->x,position->y,position->z};
    int8_t prepared_pan, prepared_volume;
    const int result = recvx_game_sound_spatial_position(object_sound_context->camera_position,
        object_sound_context->camera_angle,point,CurrentRoomFxLevel,type ? 1 : 0,
        &prepared_pan,&prepared_volume,distance);
    if (result) return recvx_game_sound_object_required("spatial", result);
    *pan=(char)prepared_pan; *volume=(char)prepared_volume;
    return 0;
}

int recvx_game_sound_object_collision(int object,const NJS_POINT3 *position,int *attenuation)
{
    object_current = object;
    if (object < 0 || object >= 16 || !position || !attenuation)
        return recvx_game_sound_object_required("collision-operands", -2);
    if (!object_sound_context || !object_sound_context->occlusion_generation ||
        !object_sound_context->sound_collision ||
        object_request_generation[object] != object_sound_context->occlusion_generation)
        return recvx_game_sound_object_required("collision-owner", -1);
    const float point[3]={position->x,position->y,position->z};
    const int result=object_sound_context->sound_collision(object_sound_context->sound_collision_context,
        object_sound_context->occlusion_generation,object_sound_context->occlusion_camera,point,attenuation);
    return result ? recvx_game_sound_object_required("collision", result) : 0;
}

int recvx_game_sound_object_adx_pan(int slot,int mode,int pan)
{
    (void)slot; (void)mode; (void)pan;
    return recvx_game_sound_object_required("adx-pan-producer-required", -1);
}
int recvx_game_sound_object_adx_volume(int slot,int volume)
{
    (void)slot; (void)volume;
    return recvx_game_sound_object_required("adx-volume-producer-required", -1);
}
int recvx_game_sound_object_adx_play(int slot,int sound)
{
    (void)slot; (void)sound;
    return recvx_game_sound_object_required("adx-play-producer-required", -1);
}

static struct RecvxMidiPort ports[RECVX_MIDI_WORK_COUNT];
static int slot_work_index(unsigned slot)
{
    unsigned index = 0;
    if (recvx_midi_slot_resolve(ports, MidiHandle, slot, &index)) return -1;
    return (int)index;
}
/* Routed IOP port is not an SND_WORK subscript. A retired rotating port can
 * have no current work handle while its queued Stop still owns playback. */
static int routed_work_index(const struct RecvxMidiPort *work, unsigned port)
{
    int found = -1;
    for (unsigned i = 0; i < RECVX_MIDI_WORK_COUNT; ++i) {
        if (!work[i].active || work[i].port != (int)port) continue;
        if (found >= 0) return -2;
        found = (int)i;
    }
    return found;
}
void SetFxLevelMidi(unsigned int slot, char level)
{
    (void)level;
    if (slot >= 8 || !ready)
        recvx_title_required("SetFxLevelMidi without initialized sound owner");
    /* US sdMidiSetFxLev 0x2db8f0 ignores handle/level and returns only
     * initialization status. It does not enqueue an IOP or DSP command. */
}

int recvx_game_sound_room_fx(void)
{
    RecvxSePortSnapshot snapshot;
    if (!ready || recvx_system_sound_snapshot(&snapshot)) return -2;
    SetRoomSoundFxLevelEx();
    fprintf(stderr, "Room sound FxLevel completed: program=%d level=%d "
        "source=US-PS2 no-dsp-command=true\n", CurrentRoomFxProgNo, CurrentRoomFxLevel);
    return 0;
}
static RecvxSoundVoiceOwner voice_owner;
static RecvxSoundDriverGroups driver_groups;
static RecvxSoundReverbState reverb_state;
static RecvxMidiEffectBusOpaque effect_bus_state;
/* TSNDDRV397c/3980 configures MODHSYN with4167, not a game-frame duration. */
static uint32_t synth_step;
static RecvxSoundClock synth_clock;
static int synth_timer_bound;
static RecvxSoundMidiClock midi_clock;
struct RecvxMidiPending
{
    unsigned valid, slot, bank, sequence, priority;
    unsigned cursor;
};
static struct RecvxMidiPending pending;

typedef struct RecvxMidiCommand {
    uint32_t command;
    uint8_t data[4];
} RecvxMidiCommand;

_Static_assert(sizeof(RecvxMidiCommand) == 8, "SNDQUE host value must be eight bytes");
#define RECVX_MIDI_COMMAND_CAPACITY 128u
/* Immutable transport provenance, outside the eight-byte SNDQUE value. An
 * accepted pair survives source object reset until this same FIFO drains. */
typedef struct RecvxMidiStartPair {
    unsigned valid, ring_index, source_slot, source_work;
    int object;
    uint64_t bank_generation, room_generation, session, accepted_tick;
    RecvxDisc *disc;
    unsigned archive, key;
    RecvxMidiHostDriver *driver;
    struct RecvxMidiPort staged;
    RecvxMidiCommand request, change;
} RecvxMidiStartPair;
typedef struct RecvxMidiCommandQueue {
    RecvxMidiCommand entries[RECVX_MIDI_COMMAND_CAPACITY];
    unsigned read, write, count;
} RecvxMidiCommandQueue;

static unsigned short midi_info;
static RecvxMidiCommandQueue midi_commands;
/* All production MIDI callers accept immutable Start/initial-CHG pairs,
 * changed controls and Stop in this FIFO before any asynchronous handoff.
 * Host provenance is separate from small caller-owned inspection snapshots. */
static RecvxMidiCommandQueue midi_control_commands;
static RecvxMidiStartPair midi_start_pairs[RECVX_MIDI_COMMAND_CAPACITY];
static unsigned char midi_typing_commands[RECVX_MIDI_COMMAND_CAPACITY];
/* Derived transport notification only. Live SDS_INFO/SND_WORK own controls.
 * A reached setter is sampled at the following server, never submitted there. */
static unsigned midi_control_dirty;
static uint64_t sound_control_vsync_tick;
/* sdc.c globals default to zero before sound setup. These are source control
 * values, not a promise that a native device has accepted the request. */
static int midi_default_volume;

typedef struct RecvxMidiDelivery {
    RecvxMidiHostDriver *driver; /* Borrowed from its room/door bank until retirement. */
    unsigned valid;
    unsigned stage; /* 1=owned Start/CHG pair, 2=complete, 3=Stop, 4=queued CHG */
    unsigned source_port;
    unsigned queued_control; /* FIFO entries retired by this receipt (1 or 2). */
    RecvxMidiCommand queued_command;
    RecvxMidiStartPair queued_start_pair;
} RecvxMidiDelivery;
/* Game retains all provenance and the source ring. Only encoded commands
 * cross to the PCM thread. The active head also serves failure diagnostics. */
static RecvxMidiDelivery midi_delivery;
static RecvxMidiDelivery midi_batch[RECVX_MIDI_BATCH_CAPACITY];
static unsigned midi_batch_count, midi_batch_read;
static int recvx_game_sound_play_event_now(void *context,
    const RecvxEventGameSeRequest *request);
static int midi_event_live_controls(RecvxGameSoundContext *sound,
    const RecvxEventGameSeRequest *request,unsigned slot,RecvxMidiPort *port);
static int play_background_now(void *context,const SND_REQ *request);
static int play_system_midi_now(const SND_REQ *request);
typedef struct RecvxDoorSoundBank {
    RecvxDisc *disc;
    unsigned number, archive_number;
    unsigned char *common, *index, *pack;
    ADXF common_handle, index_handle, pack_handle;
    unsigned common_read_phase; /* 0=done, 1=READING, 3=failed */
    unsigned index_read_phase;  /* 0=not submitted/done, 1=READING, 3=failed */
    unsigned pack_read_phase;   /* 0=ready, 1=READING, 2=READEND, 3=failed */
    int common_read_result, index_read_result, pack_read_result;
    size_t common_capacity, index_capacity, pack_capacity;
    size_t common_size, index_size, pack_size;
    RecvxRange archive_range, entry_range;
    RecvxAfs archive;
    unsigned selected_entry;
    uint32_t sequence_offset, sequence_size, program_offset, program_size;
    int list_status[4]; /* Preflight before stopping the previous route. */
    unsigned accepted_lists[4];
    RecvxMidiHostDriver *drivers[10];
} RecvxDoorSoundBank;
static RecvxDoorSoundBank *door_bank;
/* Source request3 owns the staged bank after the door caller hands it off.
 * Its independent CPU pack survives exact-byte stage consumption and failures. */
static struct {
    unsigned active, request, read_mode, number, key, archive_number;
    unsigned cursor, accepted_prefix, bank_written, transfer_accepted;
    char name[32];
    int result;
    RecvxDisc *disc;
    RecvxDoorSoundBank *stage;
    unsigned char *data;
    size_t size;
} door_bank_pending;
#include "door_bank_request.inc"
static int door_bank_step(void);
static void door_bank_reset_pending(void);
/* Diagnostic calls, not a timeout or a second playback owner. */
static unsigned slot2_retirement_waits;
static RecvxMidiHostDriver *midi_driver_for_port(unsigned port);
static void destroy_door_bank(RecvxDoorSoundBank *bank);
static int play_door_now(unsigned number);
static int retire_slot2_bank(void);
static int game_sound_stop_midi(unsigned midi_slot);

static int midi_queue_valid(const RecvxMidiCommandQueue *queue)
{
    return queue && queue->read < RECVX_MIDI_COMMAND_CAPACITY &&
        queue->write < RECVX_MIDI_COMMAND_CAPACITY &&
        queue->count <= RECVX_MIDI_COMMAND_CAPACITY &&
        queue->write == (queue->read + queue->count) % RECVX_MIDI_COMMAND_CAPACITY;
}

static int midi_queue_pair_at(const RecvxMidiCommandQueue *queue, unsigned index)
{
    return queue == &midi_control_commands && index < RECVX_MIDI_COMMAND_CAPACITY &&
        midi_start_pairs[index].valid != 0;
}

static void midi_queue_clear_pair_at(RecvxMidiCommandQueue *queue, unsigned index)
{
    if (queue == &midi_control_commands && index < RECVX_MIDI_COMMAND_CAPACITY) {
        memset(&midi_start_pairs[index], 0, sizeof(midi_start_pairs[index]));
        midi_typing_commands[index] = 0;
    }
}

static int midi_command_push(RecvxMidiCommandQueue *queue,
                             const RecvxMidiCommand *command)
{
    if (!midi_queue_valid(queue) || !command)
        return -2;
    if (queue->count == RECVX_MIDI_COMMAND_CAPACITY)
        return -1;
    queue->entries[queue->write] = *command;
    midi_queue_clear_pair_at(queue, queue->write);
    queue->write = (queue->write + 1u) % RECVX_MIDI_COMMAND_CAPACITY;
    ++queue->count;
    return 0;
}

static RecvxMidiCommand midi_bgm_request(unsigned port, unsigned bank,
                                         unsigned volume, unsigned block)
{
    RecvxMidiCommand command = {0};
    command.command = 0x20000000u | ((port & 0xffu) << 16) |
                      ((bank & 0xffu) << 8) | (volume & 0xffu);
    command.data[0] = (uint8_t)block;
    return command;
}

static RecvxMidiCommand midi_bgm_change(unsigned port, int volume, int pan,
                                        int pitch)
{
    RecvxMidiCommand command = {0};
    command.command = 0x27000000u | ((port & 0xffu) << 16);
    const unsigned encoded_pitch = ((unsigned)pitch & 0x3f80u) << 1 |
                                    ((unsigned)pitch & 0x7fu);
    command.data[0] = (uint8_t)volume;
    command.data[1] = (uint8_t)pan;
    /* sending_req reads SNDQUE_DATA's little-endian payload, even though
       makebuff8 writes the command word most-significant byte first. */
    command.data[2] = (uint8_t)encoded_pitch;
    command.data[3] = (uint8_t)(encoded_pitch >> 8);
    return command;
}

/* Only live ring entries contribute. A queued Start is active transport even
 * before driver completion publishes its midi_info bit. */
static unsigned midi_queued_port_mask(const RecvxMidiCommandQueue *queue, unsigned starts_only)
{
    if (!midi_queue_valid(queue)) return 0;
    unsigned mask = 0;
    for (unsigned i = 0; i < queue->count; ++i) {
        const RecvxMidiCommand *command = &queue->entries[(queue->read + i) % RECVX_MIDI_COMMAND_CAPACITY];
        const unsigned port = (command->command >> 16) & 255u;
        if (port < 10 && (!starts_only || (command->command >> 24) == 0x20)) mask |= 1u << port;
    }
    return mask;
}

/* A submitted standalone CHG belongs to the worker until the next receipt.
 * Permit one newer value per route behind it. A Start, its initial CHG,
 * any Stop, or another unsubmitted change still blocks resampling. */
static int midi_control_pending(unsigned route)
{
    unsigned offset = 0;
    for (unsigned i = midi_batch_read; i < midi_batch_count; ++i) {
        const RecvxMidiDelivery *entry = &midi_batch[i];
        if (entry->source_port == route && entry->stage != 4u) return 1;
        offset += entry->queued_control;
    }
    for (; offset < midi_control_commands.count; ++offset) {
        const unsigned at = (midi_control_commands.read + offset) % RECVX_MIDI_COMMAND_CAPACITY;
        if (((midi_control_commands.entries[at].command >> 16) & 255u) == route) return 1;
    }
    return 0;
}

static int midi_start_pair_at(const RecvxMidiCommandQueue *queue, unsigned offset,
    const RecvxMidiStartPair **output)
{
    if (!output || queue != &midi_control_commands || !midi_queue_valid(queue) ||
        offset >= queue->count || queue->count - offset < 2u) return -2;
    const unsigned at = (queue->read + offset) % RECVX_MIDI_COMMAND_CAPACITY;
    const unsigned next = (at + 1u) % RECVX_MIDI_COMMAND_CAPACITY;
    const RecvxMidiStartPair *pair = &midi_start_pairs[at];
    const struct RecvxMidiPort *staged = &pair->staged;
    if (pair->valid != 1u || pair->ring_index != at ||
        midi_queue_pair_at(queue, next) || !pair->driver || !pair->disc ||
        pair->source_slot >= 8u || pair->source_work >= RECVX_MIDI_WORK_COUNT ||
        pair->object < -1 || pair->object >= 16 ||
        (pair->object >= 0 && (!pair->room_generation || pair->source_slot < 3u ||
            pair->source_slot > 5u || staged->port != (int)pair->source_slot || staged->bank != 2)) ||
        !staged->active || staged->port < 0 || staged->port >= 10 ||
        staged->bank < 1 || staged->bank > 3 || staged->sequence < 0 || staged->sequence > 127 ||
        staged->request != 255 || staged->volume_timer || staged->volume < 0 || staged->volume > 127 ||
        staged->pan < 0 || staged->pan > 127 || staged->pitch < 0 || staged->pitch > 16383)
        return -2;
    const RecvxMidiCommand request = midi_bgm_request((unsigned)staged->port, (unsigned)staged->bank,
        (unsigned)staged->volume, (unsigned)staged->sequence);
    const RecvxMidiCommand change = midi_bgm_change((unsigned)staged->port,
        staged->volume, staged->pan, staged->pitch);
    if (memcmp(&pair->request, &request, sizeof(request)) || memcmp(&pair->change, &change, sizeof(change)) ||
        memcmp(&queue->entries[at], &request, sizeof(request)) ||
        memcmp(&queue->entries[next], &change, sizeof(change))) return -2;
    *output = pair;
    return 0;
}

/* Replay accepted transport in order, including Starts not yet published by
 * the worker. A Stop cancels only the activity before it; later Starts survive. */
static int midi_transport_active(unsigned *output)
{
    if (!output || !midi_queue_valid(&midi_control_commands) || (midi_info & ~0x3ffu)) return -2;
    unsigned active = midi_info;
    for (unsigned i = 0; i < midi_control_commands.count; ++i) {
        const RecvxMidiCommand *command = &midi_control_commands.entries[
            (midi_control_commands.read + i) % RECVX_MIDI_COMMAND_CAPACITY];
        const unsigned route = (command->command >> 16) & 255u;
        const unsigned opcode = command->command >> 24;
        if (route >= 10u || (opcode != 0x20 && opcode != 0x21 && opcode != 0x27)) return -2;
        if (opcode == 0x20) active |= 1u << route;
        else if (opcode == 0x21) active &= ~(1u << route);
    }
    *output = active;
    return 0;
}

static int midi_start_pair_same(const RecvxMidiStartPair *a, const RecvxMidiStartPair *b)
{
    return a->valid == b->valid && a->ring_index == b->ring_index &&
        a->source_slot == b->source_slot && a->source_work == b->source_work &&
        a->object == b->object && a->bank_generation == b->bank_generation &&
        a->room_generation == b->room_generation && a->session == b->session && a->disc == b->disc &&
        a->archive == b->archive && a->key == b->key && a->driver == b->driver &&
        !memcmp(&a->staged, &b->staged, sizeof(a->staged)) &&
        !memcmp(&a->request, &b->request, sizeof(a->request)) &&
        !memcmp(&a->change, &b->change, sizeof(a->change));
}

/* Narrow sending_req/makebuff8 boundary. No RPC is performed. Unknown
   commands remain REQUIRED; capacity includes the source 0xff terminator. */
static int midi_command_encode(const RecvxMidiCommand *command, uint8_t *bytes,
                                size_t capacity, unsigned *length)
{
    if (!command || !bytes || !length) return -2;
    unsigned n;
    switch (command->command >> 24) {
    case 0x20: n = 5; break;
    case 0x27: n = 8; break;
    case 0x21: case 0x2f: n = 2; break;
    default: return -1;
    }
    if (capacity <= n) return -3;
    uint8_t staged[9] = {0};
    for (unsigned i = 0; i < n && i < 4; ++i)
        staged[i] = (uint8_t)(command->command >> (24 - i * 8));
    for (unsigned i = 4; i < n; ++i) staged[i] = command->data[i - 4];
    staged[n] = 0xff;
    memcpy(bytes, staged, n + 1);
    *length = n;
    return 0;
}

/* Mirrors the source MIDI portion of sdSysServer against a caller-owned
 * queue/state snapshot. Both commands from req=1 commit together, so an
 * overflow cannot leave midi_info or req half-updated. */
static int midi_server_stage(const struct RecvxMidiPort *source,
                             unsigned short source_midi_info,
                             const RecvxMidiCommandQueue *queue,
                             struct RecvxMidiPort *staged_port,
                             unsigned short *staged_info,
                             RecvxMidiCommandQueue *staged_queue)
{
    if (!source || !staged_port || !staged_info || !staged_queue ||
        !midi_queue_valid(queue) || !source->active || source->port < 0 ||
        source->port >= 10 || (source_midi_info & ~0x3ffu) ||
        source->request < 0 || source->request > 255 ||
        source->volume < 0 || source->volume > 127 ||
        source->pan < 0 || source->pan > 127 ||
        source->pitch < 0 || source->pitch > 16383 ||
        (source->request == 1 && (source->bank < 0 || source->bank >= 4 ||
                                 source->sequence < 0 || source->sequence > 255)))
        return -2;
    struct RecvxMidiPort next_port = *source;
    unsigned short next_info = source_midi_info;
    RecvxMidiCommandQueue next_queue = *queue;
    const unsigned bit = 1u << source->port;
    /* Timed controls must go through the source interpolation first. */
    if ((source->request == 1 || (source_midi_info & bit)) && source->volume_timer)
        return -1;
    if (source->request == 1) {
        if (queue->count > RECVX_MIDI_COMMAND_CAPACITY - 2u)
            return -1;
        const RecvxMidiCommand request = midi_bgm_request(
            (unsigned)source->port, (unsigned)source->bank,
            (unsigned)source->volume, (unsigned)source->sequence);
        if (midi_command_push(&next_queue, &request) != 0)
            return -1;
        next_info = (unsigned short)(next_info | bit);
        next_port.request = 254;
    }
    if ((next_info & bit) != 0) {
        const RecvxMidiCommand change = midi_bgm_change(
            (unsigned)source->port, source->volume, source->pan, source->pitch);
        if (midi_command_push(&next_queue, &change) != 0)
            return -1;
        next_port.request = 255;
    } else if (next_port.request == 254) {
        next_info = (unsigned short)(next_info | bit);
        next_port.request = 255;
    }
    *staged_port = next_port;
    *staged_info = next_info;
    *staged_queue = next_queue;
    return 0;
}

/* Isolated inspection/selfcheck compatibility only. Production executes
 * complete PlayMidi/sdMidiPlay on its actual port before host admission.
 * Keep this API's historical copy/range/priority contract independent. */
static int midi_play_stage(const struct RecvxMidiPort *source,
                           unsigned bank, unsigned sequence, unsigned priority,
                           struct RecvxMidiPort *staged)
{
    if (!source || !staged || !source->active || bank > 127u || sequence > 127u)
        return -2;
    /* The matching PS2 sdMidiPlay never reads its priority argument. */
    (void)priority;
    *staged = *source;
    /* This is the source's port swap used to avoid clobbering the three
       reserved MIDI work entries.  It is a value transition, never a host
       pointer or disk address. */
    if (staged->port == 2)
        staged->port = 8;
    else if (staged->port == 8)
        staged->port = 9;
    else if (staged->port == 9)
        staged->port = 2;
    staged->bank = (int)bank;
    staged->sequence = (int)sequence;
    staged->sequence_cursor = 0;
    staged->sequence_started = 0;
    staged->request = 1;
    return 0;
}

static int midi_volume_value(int volume)
{
    const int converted = volume + 128;
    return converted < 0 ? 0 : converted > 127 ? 127 : converted;
}

/* The complete original request bodies operate on the caller's actual
 * SDS_INFO: live slots for source callers, explicit copies for the existing
 * atomic Event/inspection adapters. No second request/control owner. */
static void midi_fade_request(SDS_INFO *info, int start, int last, int frames)
{
    recvx_source_midi_fade_request(info, start, last, frames);
}

static void midi_pan_request(SDS_INFO *info, int start, int last, int frames)
{
    recvx_source_midi_pan_request(info, start, last, frames);
}

static int midi_control_valid(const SDS_INFO *info)
{
    return info && info->FadeFunc >= 0 && info->FadeFunc <= 2 &&
        info->PanFunc >= 0 && info->PanFunc <= 1 &&
        isfinite(info->Volume) && fabsf(info->Volume) <= 1024 &&
        isfinite(info->VolLast) && info->VolLast >= -255 && info->VolLast <= 127 &&
        isfinite(info->VolSpeed) && fabsf(info->VolSpeed) <= 512 &&
        isfinite(info->Pan) && fabsf(info->Pan) <= 1024 &&
        isfinite(info->PanLast) && info->PanLast >= -128 && info->PanLast <= 127 &&
        isfinite(info->PanSpeed) && fabsf(info->PanSpeed) <= 512 &&
        (info->FadeFunc == 0 || info->FadeCntMax >= 0) &&
        (info->PanFunc == 0 || info->PanCntMax >= 0);
}

static int midi_signed_byte(int value)
{
    const unsigned byte = (unsigned)value & 255u;
    return byte < 128 ? (int)byte : (int)byte - 256;
}

/* SetVolumeMidiEx, flag=0 or 1, then immediate sdMidiSetVol. */
static void midi_set_volume(SDS_INFO *info, struct RecvxMidiPort *port,
                             float volume, int flag)
{
    if (!info->Flag) return;
    switch (info->FadeFunc) {
    case 0:
        info->Volume = volume;
        break;
    case 1:
        if (!flag && volume < info->VolLast)
            midi_fade_request(info, -1, (int)volume, info->FadeCntMax);
        info->Volume = volume;
        break;
    case 2:
        break; /* Source uses the stored Volume, not the supplied argument. */
    }
    port->volume = midi_volume_value(midi_signed_byte((int)info->Volume));
    port->volume_timer = 0;
}

int recvx_game_sound_midi_pan_driver(RecvxMidiPort *port,float pan,short delay)
{
    if (!port || !port->active || port->port < 0 || port->port >= 10 ||
        !isfinite(pan) || pan < -2147483648.0f || pan >= 2147483648.0f) return -2;
    if (delay) return -1; /* Source pan timer owner is still required. */
    /* Original sdMidiSetPan consumes the signed low byte, then /2 truncates
     * toward zero. The complete SetPanMidi2 body writes owner.Pan afterward. */
    port->pan = midi_signed_byte((int)pan) / 2 + 64;
    return 0;
}

static int midi_set_pan(SDS_INFO *info, struct RecvxMidiPort *port, float pan)
{
    if (!info) return -2;
    return recvx_source_midi_pan_set(info,port,pan,0);
}

/* Type7 source order: Set3dSoundFlag -> user volume/pan requests ->
 * CallNativeEventSe(mode1) -> ExPlayMidi fixed controls on the supplied owner. */
static int midi_event_controls_apply(const RecvxEventGameSeRequest *request,
                                     SDS_INFO *info,struct RecvxMidiPort *port)
{
    if (!request || !port ||
        !midi_control_valid(info) || request->type != 7 ||
        request->frames < 0 || request->frames > 255 ||
        request->start_volume < -255 || request->start_volume > 0 ||
        request->last_volume < -255 || request->last_volume > 0 ||
        request->start_pan < -128 || request->start_pan > 127 ||
        request->last_pan < -128 || request->last_pan > 127)
        return -2;
    if (!info->Flag || !port->active) return -1;
    if (request->last_volume != -1) midi_set_volume(info, port, 0, 0);
    if (request->last_pan != -1) {
        const int result=midi_set_pan(info, port, 0);
        if (result) return result;
    }
    if (request->last_volume != -1)
        midi_fade_request(info, request->start_volume, request->last_volume, request->frames);
    if (request->last_pan != -1)
        midi_pan_request(info, request->start_pan, request->last_pan, request->frames);
    const int pan_result=midi_set_pan(info, port, 0); /* mode1: PanDelayTime=-2 */
    if (pan_result) return pan_result;
    if (request->last_volume == -1)
        midi_set_volume(info, port, (float)midi_default_volume, 0);
    /* PitchDelayTime=-2; SpeedDelayTime=-1; FxInput=-1. */
    port->pitch = 8192;
    return 0;
}

/* Independent inspection retains success-only output publication. */
static int midi_event_controls(const RecvxEventGameSeRequest *request,
                                const SDS_INFO *source_info,
                                const struct RecvxMidiPort *source_port,
                                SDS_INFO *output_info, struct RecvxMidiPort *output_port)
{
    if (!source_info || !source_port || !output_info || !output_port) return -2;
    SDS_INFO info = *source_info;
    struct RecvxMidiPort port = *source_port;
    const int result = midi_event_controls_apply(request, &info, &port);
    if (result) return result;
    *output_info = info;
    *output_port = port;
    return 0;
}

/* MIDI half of ExecSoundFadeManager then ExecSoundPanManager. Terminal Stop
 * intent stays private until the caller preflights and owns all queued stops. */
static int midi_controls_stage(const SDS_INFO *source_info,
                               const struct RecvxMidiPort *source_port,
                               SDS_INFO *output_info, struct RecvxMidiPort *output_port,
                               unsigned *stop_requested)
{
    if (!source_port || !output_info || !output_port || !stop_requested ||
        !midi_control_valid(source_info))
        return -2;
    SDS_INFO info = *source_info;
    struct RecvxMidiPort port = *source_port;
    unsigned stop = 0;
    if ((info.FadeFunc || info.PanFunc) && (!info.Flag || !port.active)) return -1;
    if (info.FadeFunc) {
        info.Volume -= info.VolSpeed;
        --info.FadeCntMax;
        if (info.FadeCntMax < 0) {
            info.Volume = info.VolLast;
            stop = (int)info.Volume == -127; /* StopMidi before live clear. */
            info.FadeFunc = 0;
        }
        if (!isfinite(info.Volume) || fabsf(info.Volume) > 1024) return -2;
        midi_set_volume(&info, &port, info.Volume, 1);
    }
    if (info.PanFunc) {
        info.Pan -= info.PanSpeed;
        --info.PanCntMax;
        if (info.PanCntMax < 0) {
            info.Pan = info.PanLast;
            info.PanFunc = 0;
        }
        if (!isfinite(info.Pan) || fabsf(info.Pan) > 1024) return -2;
        const int result=midi_set_pan(&info, &port, info.Pan);
        if (result) return result;
    }
    *output_info = info;
    *output_port = port;
    *stop_requested = stop;
    return 0;
}

/* Inspection-only callers have no stop owner. Preserve their required and
 * output-rollback contract instead of accepting a backend-free terminal fade. */
static int midi_controls_tick(const SDS_INFO *source_info,
                               const struct RecvxMidiPort *source_port,
                               SDS_INFO *output_info, struct RecvxMidiPort *output_port)
{
    SDS_INFO info;
    struct RecvxMidiPort port;
    unsigned stop;
    const int result = midi_controls_stage(source_info, source_port, &info, &port, &stop);
    if (result) return result;
    if (!output_info || !output_port) return -2;
    if (stop) return -1;
    *output_info = info;
    *output_port = port;
    return 0;
}

static int midi_fade_stops_stage(const RecvxMidiCommandQueue *source,
                                 const struct RecvxMidiPort source_ports[8],
                                 unsigned stops, RecvxMidiCommandQueue *output)
{
    if (!midi_queue_valid(source) || !source_ports || !output || (stops & ~255u)) return -2;
    RecvxMidiCommandQueue next = *source;
    for (unsigned slot = 0; slot < 8; ++slot) if (stops & (1u << slot)) {
        if (!source_ports[slot].active || source_ports[slot].port < 0 ||
            source_ports[slot].port >= 10) return -1;
        const RecvxMidiCommand stop = {0x21000000u | ((unsigned)source_ports[slot].port << 16), {0}};
        const int result = midi_command_push(&next, &stop);
        if (result) return result;
    }
    *output = next;
    return 0;
}

static int midi_changed_controls_stage(const RecvxMidiCommandQueue *source,
    const struct RecvxMidiPort before[8], const struct RecvxMidiPort after[8],
    unsigned active, RecvxMidiCommandQueue *output)
{
    if (!midi_queue_valid(source) || !before || !after || !output || (active & ~255u)) return -2;
    RecvxMidiCommandQueue next = *source;
    for (unsigned slot = 0; slot < 8; ++slot) if (active & (1u << slot)) {
        if (before[slot].volume == after[slot].volume && before[slot].pan == after[slot].pan &&
            before[slot].pitch == after[slot].pitch) continue;
        const struct RecvxMidiPort *port = after + slot;
        if (!port->active || port->port < 0 || port->port >= 10 || port->volume < 0 ||
            port->volume > 127 || port->pitch < 0 || port->pitch > 16383) return -2;
        if (port->pan < 0 || port->pan > 127) return -2;
        const RecvxMidiCommand change = midi_bgm_change((unsigned)port->port,
            port->volume, port->pan, port->pitch);
        const int result = midi_command_push(&next, &change);
        if (result) return result;
    }
    *output = next;
    return 0;
}

static int midi_server_worker_stage(const RecvxMidiCommandQueue *source_queue,
                                    const struct RecvxMidiPort *source_ports,
                                    unsigned short source_info,
                                    const RecvxSoundDriverGroups *source_groups,
                                    RecvxMidiCommandQueue *staged_queue,
                                    struct RecvxMidiPort *staged_ports,
                                    unsigned short *staged_info,
                                    RecvxSoundDriverGroups *staged_groups,
                                    unsigned *consumed);
static int collect_midi_batch(unsigned wait_us);
static int submit_midi_batch(void);

/* Immutable inspection receipts retire with their bank. A budget limit is
 * neither a completed inspection nor a missing service. No receipt in this
 * cache can acknowledge a production command. */
enum { MIDI_INSPECTION_BUDGET = -3 };
typedef struct RecvxMidiInspectionReceipt {
    unsigned valid, list, master, port;
    uint16_t group;
    uint32_t cadence;
    int result;
} RecvxMidiInspectionReceipt;
typedef struct RecvxMidiBankCache {
    RecvxDisc *disc;
    unsigned archive_number;
    unsigned key, entry;
    unsigned char *pack;
    size_t size;
    RecvxSoundSequenceView sequence;
    unsigned valid;
    RecvxMidiHostDriver *driver; /* Owns one session/SPQ independently of cache. */
    unsigned driver_port;
    RecvxMidiHostDriver *port_drivers[10];
    RecvxMidiInspectionReceipt inspections[64];
    unsigned inspection_next;
} RecvxMidiBankCache;
static RecvxMidiBankCache room_bank;
/* Follows the installed enemy SHOT, independently of MIDI bank 3. */
static RecvxEnemyShotSource enemy_shot_source;
/* CheckSpecialBank retains MIDI bank3 independently of room bank2. */
static RecvxMidiBankCache background_bank;
static unsigned background_stop_pending;
typedef struct RecvxMidiTransferAudit {
    unsigned valid, phase, bank, packet_flag;
    uint32_t sequence_size, header_size, body_size;
    uint32_t body_offset, body_done, body_remaining;
    int16_t sequence_checksum, header_checksum;
} RecvxMidiTransferAudit;
static RecvxMidiTransferAudit midi_transfer;

/* Persistent room SPQ header owner. The atomic room-bank preparation above
 * remains independent; this owner consumes the admitted source-order header
 * table after bank identity commit. Its payload borrows the committed pack
 * and retires with that bank. */
typedef struct RecvxRoomSpqHeader {
    uint32_t offset, bytes, type, bank;
    unsigned accepted, transfer_admitted;
    uint32_t resource_generation;
} RecvxRoomSpqHeader;
typedef struct RecvxRoomSpqOwner {
    unsigned active, complete, cursor, count, accepted_prefix;
    int result;
    RecvxDisc *disc;
    unsigned archive_number, key, entry, generation;
    unsigned char *pack;
    size_t size;
    RecvxRoomSpqHeader headers[64];
} RecvxRoomSpqOwner;
static RecvxRoomSpqOwner room_spq_owner;


enum {
    RECVX_MIDI_TRANSFER_IDLE = 0,
    RECVX_MIDI_TRANSFER_SEQUENCE_DMA = 1,
    RECVX_MIDI_TRANSFER_SEQUENCE_COMMIT = 2,
    RECVX_MIDI_TRANSFER_HEADER_DMA = 3,
    RECVX_MIDI_TRANSFER_HEADER_COMMIT = 4,
    RECVX_MIDI_TRANSFER_BODY_DMA = 5,
    RECVX_MIDI_TRANSFER_BODY_COMMIT = 6,
    RECVX_MIDI_TRANSFER_FINALIZE = 7,
    RECVX_MIDI_TRANSFER_HOST_READY = 8
};
typedef struct RecvxRoomFxState {
    int target, current, add;
    unsigned timer, core0, core1, valid;
} RecvxRoomFxState;
static RecvxRoomFxState room_fx;
#include "spq_environment.inc"

int recvx_game_sound_spq_environment(const unsigned char *data, size_t size)
{
    RecvxSePortSnapshot snapshot;
    if (!data || size < sizeof(RM_SNDENV)) return -2;
    if (!ready || recvx_system_sound_snapshot(&snapshot)) return -1;
    source_spq_environment(&Room_SoundEnv, &room_fx, data);
    room_fx.valid = 1;
    room_fx.core0 = room_fx.current;
    room_fx.core1 = room_fx.current;
    return 0;
}

static RecvxMidiHostDriver *midi_driver_for_port(unsigned port)
{
    if (port >= 10) return NULL;
    if (door_bank && door_bank->drivers[port]) return door_bank->drivers[port];
    if (background_bank.port_drivers[port]) return background_bank.port_drivers[port];
    if (background_bank.driver && background_bank.driver_port == port) return background_bank.driver;
    if (room_bank.driver && room_bank.driver_port == port) return room_bank.driver;
    return room_bank.port_drivers[port];
}
static void destroy_door_bank(RecvxDoorSoundBank *bank)
{
    if (!bank) return;
    if (bank->common_handle) { ADXF_Stop(bank->common_handle); ADXF_Close(bank->common_handle); }
    if (bank->index_handle) { ADXF_Stop(bank->index_handle); ADXF_Close(bank->index_handle); }
    if (bank->pack_handle) { ADXF_Stop(bank->pack_handle); ADXF_Close(bank->pack_handle); }
    for (unsigned port = 0; port < 10; ++port) recvx_midi_driver_destroy(bank->drivers[port]);
    free(bank->common); free(bank->index); free(bank->pack); free(bank);
}

static int background_change_matches(const RecvxMidiDelivery *entry,
    const RecvxMidiCommand *cmd, RecvxMidiHostDriver *owner, unsigned port)
{
    return entry->valid && entry->stage == 4u && entry->queued_control == 1u &&
        entry->driver == owner && entry->source_port == port &&
        !memcmp(cmd, &entry->queued_command, sizeof(*cmd));
}

/* A continuously resampled background can leave a fresh CHG in the FIFO
 * on every loader tick. Bank 3 owns its own copy of the pack and drivers.
 * Admit only its standalone controls, including outstanding receipts. */
static int bank_commands_pending(const RecvxMidiBankCache *bank)
{
    if (midi_commands.count || !midi_queue_valid(&midi_control_commands) ||
        midi_batch_read > midi_batch_count || midi_batch_count > RECVX_MIDI_BATCH_CAPACITY) return 1;
    const unsigned pending_batch_count = midi_batch_count - midi_batch_read;
    if (pending_batch_count > midi_control_commands.count ||
        (pending_batch_count != 0) != (midi_delivery.valid && midi_delivery.stage != 2)) return 1;
    if (!midi_control_commands.count) return 0;
    if (bank != &room_bank || !background_bank.valid || background_stop_pending) return 1;
    for (unsigned i = 0; i < midi_control_commands.count; ++i) {
        const unsigned at = (midi_control_commands.read + i) % RECVX_MIDI_COMMAND_CAPACITY;
        const RecvxMidiCommand *cmd = &midi_control_commands.entries[at];
        const unsigned port = (cmd->command >> 16) & 255u;
        if (port >= 2u || cmd->command != (0x27000000u | (port << 16)) ||
            midi_queue_pair_at(&midi_control_commands, at) || midi_typing_commands[at] ||
            bank->port_drivers[port] || (bank->driver && bank->driver_port == port)) return 1;
        RecvxMidiHostDriver *owner = midi_driver_for_port(port);
        if (!owner || (owner != background_bank.port_drivers[port] &&
            !(owner == background_bank.driver && background_bank.driver_port == port)) ||
            !recvx_midi_driver_prepared(owner) || owner == bank->driver) return 1;
        for (unsigned j = 0; j < 10u; ++j)
            if (bank->port_drivers[j] == owner) return 1;
        if (i < pending_batch_count && (!background_change_matches(&midi_batch[midi_batch_read + i], cmd, owner, port) ||
            (!i && !background_change_matches(&midi_delivery, cmd, owner, port)))) return 1;
    }
    return 0;
}

static int retire_room_drivers(RecvxMidiBankCache *bank)
{
    RecvxMidiOutputBorrow borrows[10];
    unsigned count = 0, retired_mask = 0;
    if (bank_commands_pending(bank)) return RECVX_GAME_SOUND_WAITING;
    /* Even an idle source slot can still issue a future Stop or pan command.
     * Do not let old-room controls run against the replacement bank. */
    for (unsigned slot = 0; slot < 8; ++slot) {
        if (!MidiInfo[slot].Flag) continue;
        const int index = slot_work_index(slot);
        if (index < 0 || ports[index].port < 0 || ports[index].port >= 10 ||
            !midi_control_valid(&MidiInfo[slot])) return -2;
        RecvxMidiHostDriver *owner = bank->port_drivers[ports[index].port];
        if (bank->driver && bank->driver_port == (unsigned)ports[index].port) owner = bank->driver;
        if (owner && (MidiInfo[slot].FadeFunc || MidiInfo[slot].PanFunc)) return RECVX_GAME_SOUND_WAITING;
    }
    /* Preflight every old session, including unborrowed prepared drivers.
     * Stop/EOT flags alone do not prove synth release completion. */
    for (unsigned port = 0; port < 10; ++port) {
        RecvxMidiHostDriver *driver = bank->port_drivers[port];
        if (bank->driver && bank->driver_port == port) driver = bank->driver;
        if (!driver) continue;
        RecvxMidiHostDriverSnapshot state = {0};
        if (recvx_midi_driver_snapshot(driver, &state)) return -2;
        if (!state.prepared) continue;
        if (state.phase || state.session.pending || state.session.active || state.session.releasing ||
            (!state.session.stopped && !state.session.ended && !state.session.selected))
            return RECVX_GAME_SOUND_WAITING;
        const int borrowed = recvx_system_midi_output_borrowed(driver, port);
        if (borrowed < 0) return borrowed;
        if (borrowed) borrows[count++] = (RecvxMidiOutputBorrow){driver, port};
        retired_mask |= 1u << port;
    }
    if (count) {
        const int detached = recvx_system_midi_output_detach_batch(borrows, count);
        if (detached == RECVX_MIDI_DRIVER_WAITING) return RECVX_GAME_SOUND_WAITING;
        if (detached) return detached == RECVX_SOUND_SEQUENCE_INVALID ? -2 : -1;
    }
    /* Service no longer borrows any old driver. Completed command snapshots
     * are metadata, not a perpetual bank borrow. No fallible work remains. */
    for (unsigned port = 0; port < 10; ++port)
        if (midi_delivery.valid && midi_delivery.driver &&
            (midi_delivery.driver == bank->port_drivers[port] || midi_delivery.driver == bank->driver))
            memset(&midi_delivery, 0, sizeof(midi_delivery));
    midi_info = (unsigned short)(midi_info & ~retired_mask);
    for (unsigned i = 0; i < RECVX_MIDI_WORK_COUNT; ++i)
        if (ports[i].active && (retired_mask & (1u << ports[i].port))) {
            ports[i].request = 255;
            ports[i].sequence_cursor = ports[i].sequence_started = 0;
        }
    recvx_midi_driver_destroy(bank->driver);
    for (unsigned port = 0; port < 10; ++port) recvx_midi_driver_destroy(bank->port_drivers[port]);
    fprintf(stderr, "Room MIDI owners retired: key=%u borrowed_ports=%u mask=0x%x "
        "idle=true shared_service=retained global_reset=false\n", bank->key, count, retired_mask);
    return 0;
}

static void destroy_room_drivers(RecvxMidiBankCache *bank)
{
    /* Stop and join every output borrower before releasing a bank driver. */
    recvx_system_midi_output_reset();
    recvx_midi_driver_destroy(bank->driver);
    for (unsigned port = 0; port < 10; ++port)
        recvx_midi_driver_destroy(bank->port_drivers[port]);
}

static uint32_t sound_u32(const unsigned char *p);
static void room_spq_retire(void)
{
    /* The owner borrows room_bank.pack; retirement never frees it twice. */
    memset(&room_spq_owner, 0, sizeof(room_spq_owner));
}

static int room_spq_begin(const RecvxMidiBankCache *bank)
{
    unsigned count = 0;
    if (!bank || !bank->valid || !bank->pack || !bank->size ||
        room_spq_owner.active || room_spq_owner.complete) return -1;
    if (recvx_sound_spq_headers(bank->pack, bank->size, &count) ||
        !count || count > 64u) return -2;
    RecvxRoomSpqOwner staged = {0};
    staged.active = 1u;
    staged.disc = bank->disc;
    staged.archive_number = bank->archive_number;
    staged.key = bank->key;
    staged.entry = bank->entry;
    staged.generation = (unsigned)object_bank_generation + 1u;
    staged.pack = bank->pack;
    staged.size = bank->size;
    staged.count = count;
    for (unsigned i = 0; i < count; ++i) {
        const unsigned char *header = bank->pack + (size_t)i * 16u;
        staged.headers[i].offset = sound_u32(header);
        staged.headers[i].bytes = sound_u32(header + 4);
        staged.headers[i].type = sound_u32(header + 8);
        staged.headers[i].bank = sound_u32(header + 12);
    }
    room_spq_owner = staged;
    fprintf(stderr, "Room SPQ header owner admitted: archive=%u entry=%u key=%u headers=%u generation=%u source_order=retained\n",
        staged.archive_number, staged.entry, staged.key, staged.count, staged.generation);
    return 0;
}

static int prepare_background_bank(const RecvxMidiBankCache *incoming);

static int room_spq_accept_header(RecvxRoomSpqHeader *header)
{
    uint32_t offset = 0, bytes = 0;
    if (!header || !header->offset || !header->bytes) return -2;
    if (!room_bank.valid || room_bank.pack != room_spq_owner.pack ||
        room_bank.disc != room_spq_owner.disc || room_bank.key != room_spq_owner.key ||
        room_bank.archive_number != room_spq_owner.archive_number ||
        room_spq_owner.generation != (unsigned)object_bank_generation) return -1;
    if (header->type == 0u || header->type == 1u) {
        if (header->bank == 2u) {
            offset = header->type == 0u ? room_bank.sequence.sequence_offset : room_bank.sequence.program_offset;
            bytes = header->type == 0u ? room_bank.sequence.sequence_size : room_bank.sequence.program_size;
            if (header->offset != offset || header->bytes != bytes) return -2;
            /* driver_load already parsed/copied this exact pack. Download
             * completion does not prepare a port, scheduler or start a cue. */
            if (!room_bank.driver) return -1;
            RecvxMidiHostDriverSnapshot installed = {0};
            if (recvx_midi_driver_snapshot(room_bank.driver, &installed)) return -2;
            if (installed.session.owned_bytes != room_bank.size) return -2;
            /* Native download is synchronous copied-session installation,
             * not IOP DMA or playback. The same owner serves future Start. */
            header->transfer_admitted = 1u;
            return 0;
        } else if (header->bank == 3u) {
            const int background_active = background_bank.valid &&
                !(ReqFadeBgSe[0] & 2) &&
                !(ReqFadeBgSe[1] & 2) &&
                (CurrentBgSeNo[0] != -1 || CurrentBgSeNo[1] != -1);
            if (background_active) {
                header->transfer_admitted = 1u;
                return 0;
            }
            /* LoadSoundPackFile checks live initializer requests at the
             * bank3 header, after bhInitEvent. Retire/replace here so an early
             * room-bank bind cannot freeze the previous room's retain choice.
             * WAITING keeps this header and every accepted Stop prefix. */
            const int prepared = prepare_background_bank(&room_bank);
            if (prepared) return prepared;
            const int result = recvx_sound_spq_section(room_spq_owner.pack, room_spq_owner.size, header->type, header->bank, &offset, &bytes);
            if (result) return result == RECVX_SOUND_SEQUENCE_INVALID ? -2 : -1;
            if (offset != header->offset || bytes != header->bytes) return -2;
            if (!background_bank.valid || background_bank.disc != room_spq_owner.disc || background_bank.archive_number != room_spq_owner.archive_number || background_bank.key != room_spq_owner.key || !background_bank.driver) return -1;
            RecvxMidiHostDriverSnapshot installed = {0};
            if (recvx_midi_driver_snapshot(background_bank.driver, &installed)) return -2;
            if (installed.session.owned_bytes != background_bank.size) return -2;
            header->transfer_admitted = 1u;
            return 0;
        } else return -1;
    } else if (header->type == 2u && (header->bank == 2u || header->bank == 3u)) {
        const int result = recvx_sound_spq_section(room_spq_owner.pack, room_spq_owner.size, header->type, header->bank, &offset, &bytes);
        if (result) return result == RECVX_SOUND_SEQUENCE_INVALID ? -2 : -1;
        if (offset != header->offset || bytes != header->bytes) return -2;
        const int resource = recvx_system_sound_shot_bank_matches(header->bank,
            room_spq_owner.pack + header->offset, header->bytes);
        if (resource) return resource == -2 ? -2 : -1;
        /* commit_shot installed the immutable decoded resource used by PCM
         * playback. Exact payload equality proves this native download, not
         * an unrelated bank or an emulated PS2 transfer. */
        header->transfer_admitted = 1u;
        return 0;
    } else if (header->type == 5u) {
        if (header->bytes < sizeof(RM_SNDENV) || header->offset != room_bank.sequence.environment_offset || header->bytes != room_bank.sequence.environment_size) return -2;
        /* prepare_room already staged and committed the same environment
         * owner before this source-order header walk. The header crossing
         * records that native owner without replaying its writes. */
        if (!room_fx.valid) return -1;
        header->transfer_admitted = 1u;
    } else return -1;
    return 0;
}

static int room_spq_step(void)
{
    if (room_spq_owner.result || !room_spq_owner.active) return room_spq_owner.result;
    if (room_spq_owner.cursor >= room_spq_owner.count) { room_spq_owner.active = 0u; room_spq_owner.complete = 1u; return 0; }
    RecvxRoomSpqHeader *header = &room_spq_owner.headers[room_spq_owner.cursor];
    /* LoadSoundPackFile case3 advances type5 immediately.  A type0/1 bank3
     * header also advances when CheckSpecialBank retains the already-playing
     * background bank; it does not wait on a new SetSoundData transfer. All
     * other admitted domains still require the bounded native transfer gate,
     * which remains an audit and never claims IOP/device completion. Native
     * resource installation is confirmed by the actual copied session/SHOT
     * owner, separately from command execution and audible playback. */
    const int source_skips_transfer = header->type == 5u ||
        ((header->type == 0u || header->type == 1u) && header->bank == 3u &&
         background_bank.valid && !(ReqFadeBgSe[0] & 2) &&
         !(ReqFadeBgSe[1] & 2) &&
         (CurrentBgSeNo[0] != -1 || CurrentBgSeNo[1] != -1));
    if (!source_skips_transfer &&
        (!midi_transfer.valid || midi_transfer.phase != RECVX_MIDI_TRANSFER_HOST_READY))
        return RECVX_GAME_SOUND_WAITING;
    const int result = room_spq_accept_header(header);
    if (result == RECVX_GAME_SOUND_WAITING) return result;
    if (result) {
        fprintf(stderr, "Room SPQ header rejected: key=%u cursor=%u/%u type=%u bank=%u result=%d background_key=%u fade=%d/%d current=%d/%d prefix=%u\n",
            room_spq_owner.key, room_spq_owner.cursor, room_spq_owner.count,
            header->type, header->bank, result, background_bank.key,
            ReqFadeBgSe[0], ReqFadeBgSe[1], CurrentBgSeNo[0], CurrentBgSeNo[1],
            room_spq_owner.accepted_prefix);
        room_spq_owner.result = result;
        return result;
    }
    header->accepted = 1u; header->resource_generation = room_spq_owner.generation;
    ++room_spq_owner.accepted_prefix; ++room_spq_owner.cursor;
    fprintf(stderr, "Room SPQ header accepted: cursor=%u/%u type=%u bank=%u bytes=%u generation=%u prefix=%u\n", room_spq_owner.cursor, room_spq_owner.count, header->type, header->bank, header->bytes, header->resource_generation, room_spq_owner.accepted_prefix);
    if (room_spq_owner.cursor == room_spq_owner.count) { room_spq_owner.active = 0u; room_spq_owner.complete = 1u; }
    return 0;
}

static void clear_room_bank(void)
{
    /* Cold sound close is the only room read0/read1 retirement boundary;
     * ordinary request changes leave a pending or failed source prefix
     * observable to the shared Vsync service. */
    room_read_owner_reset();
    memset(&enemy_shot_source, 0, sizeof(enemy_shot_source));
    room_spq_retire();
    destroy_room_drivers(&room_bank);
    destroy_room_drivers(&background_bank);
    free(background_bank.pack);
    memset(&background_bank,0,sizeof(background_bank));
    background_stop_pending=0;
    /* destroy_room_drivers joins the shared service before either bank dies. */
    destroy_door_bank(door_bank);
    door_bank = NULL;
    slot2_retirement_waits = 0;
    free(room_bank.pack);
    memset(&room_bank, 0, sizeof(room_bank));
    ++object_bank_generation;
    memset(object_slot_receipt, 0, sizeof(object_slot_receipt));
    memset(&midi_transfer, 0, sizeof(midi_transfer));
    memset(&midi_delivery, 0, sizeof(midi_delivery));
    memset(&midi_control_commands, 0, sizeof(midi_control_commands));
    memset(midi_batch, 0, sizeof(midi_batch));
    midi_batch_count = midi_batch_read = 0;
    memset(midi_start_pairs, 0, sizeof(midi_start_pairs));
    memset(midi_typing_commands, 0, sizeof(midi_typing_commands));
    midi_control_dirty=0; /* Terminal joined driver retirement, not room source reset. */
}

static uint32_t sound_u32(const unsigned char *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 |
           (uint32_t)p[3] << 24;
}

static int16_t midi_checksum(const unsigned char *data, uint32_t size)
{
    int checksum = 0;
    for (uint32_t i = 0; i < size; ++i)
        checksum += (int8_t)data[i];
    return (int16_t)checksum;
}

static int stage_midi_transfer(const RecvxMidiBankCache *bank,
                               RecvxMidiTransferAudit *output)
{
    RecvxMidiTransferAudit staged = {0};
    if (!bank || !bank->valid || !bank->pack || !bank->size ||
        bank->sequence.program_offset > bank->size ||
        bank->sequence.program_size > bank->size - bank->sequence.program_offset ||
        bank->sequence.sequence_offset > bank->size ||
        bank->sequence.sequence_size > bank->size - bank->sequence.sequence_offset)
        return -2;
    const unsigned char *program = bank->pack + bank->sequence.program_offset;
    const uint32_t program_size = bank->sequence.program_size;
    if (program_size < 16)
        return -2;
    const uint32_t header_offset = sound_u32(program);
    const uint32_t header_size = sound_u32(program + 4);
    const uint32_t body_offset = sound_u32(program + 8);
    const uint32_t body_size = sound_u32(program + 12);
    if (header_offset > program_size || header_size > program_size - header_offset ||
        body_offset > program_size || body_size > program_size - body_offset ||
        header_size == 0 || body_size == 0)
        return -2;
    staged.valid = 1;
    staged.phase = RECVX_MIDI_TRANSFER_SEQUENCE_DMA;
    staged.bank = 2;
    staged.sequence_size = bank->sequence.sequence_size;
    staged.header_size = header_size;
    staged.body_size = body_size;
    staged.body_offset = body_offset;
    staged.body_remaining = body_size;
    staged.sequence_checksum = midi_checksum(bank->pack + bank->sequence.sequence_offset,
                                              bank->sequence.sequence_size);
    staged.header_checksum = midi_checksum(program + header_offset, header_size);
    *output = staged;
    return 0;
}

static void midi_transfer_log(const char *phase)
{
    fprintf(stderr, "Event MIDI host transfer audit: phase=%s bank=%u sequence=%u "
            "header=%u body=%u body_done=%u remaining=%u packet_flag=%u "
            "sequence_checksum=%d header_checksum=%d iop_transfer=not-executed\n",
            phase, midi_transfer.bank, midi_transfer.sequence_size,
            midi_transfer.header_size, midi_transfer.body_size, midi_transfer.body_done,
            midi_transfer.body_remaining, midi_transfer.packet_flag,
            (int)midi_transfer.sequence_checksum, (int)midi_transfer.header_checksum);
}

static unsigned sound_u16(const unsigned char *p)
{
    return (unsigned)p[0] | (unsigned)p[1] << 8;
}

static int player_voice_pack_open(RecvxDisc *disc, unsigned archive_number,
    RecvxRange *index_range, RecvxRange *archive_range, RecvxAfs *archive)
{
    char index_name[32], archive_name[32];
    snprintf(index_name, sizeof(index_name), "MULTSPQ%u.IDX", archive_number);
    snprintf(archive_name, sizeof(archive_name), "MULTSPQ%u.AFS", archive_number);
    return recvx_disc_find(disc, index_name, index_range) &&
        recvx_disc_find(disc, archive_name, archive_range) &&
        index_range->size >= 2 && index_range->size <= 4096 && !(index_range->size & 1u) &&
        recvx_afs_open(disc, *archive_range, archive);
}

static int player_voice_pack_entry(RecvxDisc *disc, const RecvxAfs *archive,
    const unsigned char *index, size_t index_size, unsigned key, unsigned *entry, RecvxRange *range)
{
    for (unsigned i = 0; i < index_size / 2u; ++i) {
        const unsigned value = sound_u16(index + i * 2u);
        if (value == 0xffffu) break;
        if (value != key) continue;
        if (!recvx_afs_entry(disc, archive, i, range) ||
            range->size < 16 || range->size > 16u * 1024u * 1024u) return 0;
        *entry = i;
        return 1;
    }
    return 0;
}

/* Only the outer scheduler advances ADXF. A synchronous actor request
 * cannot yield to it or service unrelated handles. Read the exact logical
 * range on its own disc, then use the same SPQ checks and transfer owner. */
static int player_voice_read_range(RecvxRange range, ADXF *handle, unsigned char *data, size_t capacity)
{
    if (!data || !range.size || range.size > capacity) return -2;
    if (!player_voice_bank_pending.asynchronous)
        return recvx_disc_read(player_voice_bank_pending.disc, range, 0, data, (size_t)range.size) ? 0 : -1;
    *handle = ADXF_OpenRange(range);
    if (!*handle || ADXF_ReadNw32Host(*handle, (int)(capacity / 2048u), data, capacity) <= 0) return -1;
    return RECVX_GAME_SOUND_WAITING;
}

static int player_voice_read_status(ADXF handle)
{
    if (!player_voice_bank_pending.asynchronous) return 0;
    const int status = ADXF_GetStat(handle);
    if (status == ADXF_STAT_READING) return RECVX_GAME_SOUND_WAITING;
    if (status == ADXF_STAT_ERROR) return -1;
    return status == ADXF_STAT_READEND ? 0 : -2;
}

static int player_voice_bank_read(void)
{
    const unsigned key = player_voice_bank_pending.key;
    const unsigned disc_number = player_voice_bank_pending.archive_number;
    if (player_voice_bank_pending.read_phase == 0u) {
        RecvxRange index_range, archive_range;
        if (!player_voice_pack_open(player_voice_bank_pending.disc, disc_number,
            &index_range, &archive_range, &player_voice_bank_pending.archive)) return -1;
        player_voice_bank_pending.archive_range = archive_range;
        player_voice_bank_pending.index_size = (size_t)index_range.size;
        player_voice_bank_pending.index_capacity = (player_voice_bank_pending.index_size + 2047u) & ~2047u;
        player_voice_bank_pending.index_data = (unsigned char *)malloc(player_voice_bank_pending.index_capacity);
        if (!player_voice_bank_pending.index_data) return -1;
        const int result = player_voice_read_range(index_range, &player_voice_bank_pending.index_handle,
            player_voice_bank_pending.index_data, player_voice_bank_pending.index_capacity);
        if (result < 0) return result;
        player_voice_bank_pending.read_phase = 1u;
        if (result) return result;
    }
    if (player_voice_bank_pending.read_phase == 1u) {
        const int status = player_voice_read_status(player_voice_bank_pending.index_handle);
        if (status) return status;
        unsigned entry = 0u;
        if (!player_voice_pack_entry(player_voice_bank_pending.disc, &player_voice_bank_pending.archive,
            player_voice_bank_pending.index_data, player_voice_bank_pending.index_size,
            key, &entry, &player_voice_bank_pending.entry_range)) return -1;
        player_voice_bank_pending.size = (size_t)player_voice_bank_pending.entry_range.size;
        const size_t capacity = (player_voice_bank_pending.size + 2047u) & ~2047u;
        player_voice_bank_pending.data = (unsigned char *)malloc(capacity);
        if (!player_voice_bank_pending.data) return -1;
        const int result = player_voice_read_range(player_voice_bank_pending.entry_range,
            &player_voice_bank_pending.pack_handle, player_voice_bank_pending.data, capacity);
        if (result < 0) return result;
        player_voice_bank_pending.entry = entry;
        player_voice_bank_pending.read_phase = 2u;
        if (result) return result;
    }
    if (player_voice_bank_pending.read_phase == 2u) {
        const int status = player_voice_read_status(player_voice_bank_pending.pack_handle);
        if (status) return status;
    }
    if (player_voice_bank_pending.read_phase != 2u) return -2;
    unsigned char *pack = player_voice_bank_pending.data;
    const size_t pack_size = player_voice_bank_pending.size;
    unsigned headers = 0;
    /* Share bounded table/overlap admission with the independent selector.
     * Repeated banks are consumed in order; no semantic header is skipped. */
    const int section = recvx_sound_spq_headers(pack, pack_size, &headers);
    if (section) {
        fprintf(stderr, "Player voice bank load rejected: reason=spq-admission-failed "
            "archive=MULTSPQ%u.AFS entry=%u section=%d\n", disc_number, player_voice_bank_pending.entry, section);
        return section == RECVX_SOUND_SEQUENCE_INVALID ? -2 : -1;
    }
    if (!headers) {
        fprintf(stderr, "Player voice pack required: key=0x%04x headers=empty\n", key);
        return -1;
    }
    player_voice_bank_pending.data = pack;
    player_voice_bank_pending.read_phase = 3u;
    player_voice_bank_pending.headers = headers;
    player_voice_bank_pending.read_mode = 2u;
    return 0;
}

typedef struct RecvxVoiceBankHeader {
    uint32_t offset, bytes, type, bank;
} RecvxVoiceBankHeader;

static int voice_bank_header(RecvxVoiceBankHeader *header)
{
    const size_t cursor = player_voice_bank_pending.cursor;
    if (!header || !player_voice_bank_pending.data || cursor > player_voice_bank_pending.size ||
        player_voice_bank_pending.size - cursor < 16u) return -2;
    const unsigned char *p = player_voice_bank_pending.data + cursor;
    header->offset = sound_u32(p);
    header->bytes = sound_u32(p + 4);
    header->type = sound_u32(p + 8);
    header->bank = sound_u32(p + 12);
    if (!header->offset) return 0;
    return header->type > 5u || !header->bytes || header->offset > player_voice_bank_pending.size ||
        header->bytes > player_voice_bank_pending.size - header->offset ? -2 : 0;
}

static int voice_bank_special(const RecvxVoiceBankHeader *header)
{
    /* Source CheckSpecialBank's first type/bank guards return0 for admitted
     * type2/bank4. Other types reject before this generated consumer runs. */
    return header->type != 0u && header->type != 1u ? 0 : -1;
}

static int voice_bank_environment(const RecvxVoiceBankHeader *header)
{
    const int result = recvx_game_sound_spq_environment(
        player_voice_bank_pending.data + header->offset, header->bytes);
    if (!result) ++player_voice_bank_pending.accepted_prefix;
    return result;
}

static int voice_bank_submit(const RecvxVoiceBankHeader *header)
{
    if (header->type != 2u || header->bank != 4u) return -1;
    const int result = recvx_system_sound_install_shot(4u,
        player_voice_bank_pending.data + header->offset, header->bytes);
    if (!result) {
        /* Installation owns copied bytes before the completion scan. */
        player_voice_bank_pending.transfer_accepted = 1u;
        player_voice_bank_pending.bank4_written = 1u;
        ++player_voice_bank_pending.accepted_prefix;
        player_voice_bank_receipt.valid = 0u;
    }
    return result;
}

static int voice_bank_transfer_pending(void)
{
    /* Real synchronous native install acceptance, not a synthetic DMA timer. */
    return player_voice_bank_pending.transfer_accepted ? 0 : 1;
}

static int voice_bank_advance(RecvxVoiceBankHeader *header)
{
    if (player_voice_bank_pending.cursor > UINT32_MAX - 16u) return -2;
    player_voice_bank_pending.cursor += 16u;
    player_voice_bank_pending.transfer_accepted = 0u;
    return voice_bank_header(header);
}

static int player_voice_bank_matches(const RecvxDisc *disc, unsigned archive, unsigned key)
{
    return player_voice_bank_receipt.valid && player_voice_bank_receipt.disc == disc &&
        player_voice_bank_receipt.archive_number == archive && player_voice_bank_receipt.key == key;
}

static void player_voice_bank_publish(RecvxDisc *disc, unsigned archive, unsigned key)
{
    player_voice_bank_receipt.disc = disc;
    player_voice_bank_receipt.archive_number = archive;
    player_voice_bank_receipt.key = key;
    player_voice_bank_receipt.valid = 1u;
}

static int voice_bank_finish(void)
{
    const int result = recvx_game_sound_room_fx();
    if (result) return result;
    if (!player_voice_bank_pending.bank4_written) return -1;
    player_voice_bank_publish(player_voice_bank_pending.disc,
        player_voice_bank_pending.archive_number, player_voice_bank_pending.key);
    fprintf(stderr, "Player voice bank completed: key=0x%04x archive=%u headers=%u "
        "prefix=%u mode=%u owner=%s fx=accepted\n", player_voice_bank_pending.key,
        player_voice_bank_pending.archive_number, player_voice_bank_pending.headers,
        player_voice_bank_pending.accepted_prefix, player_voice_bank_pending.read_mode,
        player_voice_bank_pending.asynchronous ? "Vsync" : "sync-checked");
    player_voice_bank_reset_pending();
    return 0;
}

#include "voice_bank_transfer.inc"

static int player_voice_bank_step(void)
{
    if (!player_voice_bank_pending.active) return 0;
    if (player_voice_bank_pending.result) return player_voice_bank_pending.result;
    int result;
    if (player_voice_bank_pending.read_mode == 0u) {
        result = player_voice_bank_read();
        if (result == RECVX_GAME_SOUND_WAITING) return result;
        if (!result && player_voice_bank_pending.read_mode == 2u)
            result = source_voice_bank_transfer();
    } else {
        result = source_voice_bank_transfer();
    }
    /* The first READEND scan may submit case2 immediately. Its normal source
     * WAITING must yield just like all subsequent case2/3 scans. */
    if (result == RECVX_GAME_SOUND_WAITING) return result;
    if (result) {
        player_voice_bank_pending.result = result;
        fprintf(stderr, "Player voice bank retained: key=0x%04x archive=%u entry=%u "
            "mode=%u cursor=%u prefix=%u result=%d replay=refused\n",
            player_voice_bank_pending.key, player_voice_bank_pending.archive_number,
            player_voice_bank_pending.entry, player_voice_bank_pending.read_mode,
            player_voice_bank_pending.cursor, player_voice_bank_pending.accepted_prefix, result);
    }
    return result;
}

static int player_voice_bank_begin(RecvxGameSoundContext *sound, unsigned asynchronous)
{
    if (door_bank_pending.active && door_bank_pending.result) return door_bank_pending.result;
    if (!ready || !sound || !sound->disc || sound->player_id > 3u || sound->source_sound_failed)
        return -2;
    const unsigned key = 0xfff0u | sound->player_id;
    const unsigned archive = (sound->source_ss_flg & 1u) ? 2u : 1u;
    if (player_voice_bank_pending.active) {
        if (player_voice_bank_pending.result) return player_voice_bank_pending.result;
        /* Repeated request acceptance does not read, submit or advance. A
         * synchronous actor cannot drive a healthy Vsync request. */
        return asynchronous && player_voice_bank_pending.asynchronous &&
            player_voice_bank_pending.disc == sound->disc &&
            player_voice_bank_pending.archive_number == archive &&
            player_voice_bank_pending.key == key ? 0 : -1;
    }
    /* A door MIDI transfer owns the loader through its FX tail, not the
     * published SHOT bank 4. A hit during door preparation can still play
     * that exact bank on slot 7 without starting or advancing a transfer. */
    const int reuse = !asynchronous && player_voice_bank_matches(sound->disc, archive, key);
    if (door_bank_pending.active) {
        fprintf(stderr, "Native boundary context: boundary=audio.player-voice.door caller=player_voice_bank_begin "
            "reason=%s player=%u file_status=%u id=%u index=%u code=0x%04x\n",
            reuse ? "bank-reuse" : "transfer-busy", (unsigned)sound->player_id,
            door_bank_pending.read_mode, door_bank_pending.number, archive, key);
        return reuse ? 0 : -1;
    }
    if (reuse) return 0;
    player_voice_bank_pending.active = 1u;
    player_voice_bank_pending.asynchronous = asynchronous;
    player_voice_bank_pending.disc = sound->disc;
    player_voice_bank_pending.archive_number = archive;
    player_voice_bank_pending.player = sound->player_id;
    source_RequestPlayerVoiceSoundBank(sound->player_id);
    return 0;
}

static int player_voice_bank_load(RecvxGameSoundContext *sound)
{
    const int accepted = player_voice_bank_begin(sound, 0u);
    if (accepted) {
        if (sound && player_voice_bank_pending.result && player_voice_bank_pending.accepted_prefix)
            sound->source_sound_prefix = sound->source_sound_failed = 1u;
        return accepted;
    }
    if (!player_voice_bank_pending.active) return 0; /* Successful exact identity. */
    /* Same source transfer controller, bounded by the admitted64-header table.
     * The actor API remains synchronous and never advances Vsync's request. */
    for (unsigned scan = 0; scan < 132u; ++scan) {
        const unsigned accepted_before = player_voice_bank_pending.accepted_prefix;
        const int result = player_voice_bank_step();
        if (accepted_before || player_voice_bank_pending.accepted_prefix)
            sound->source_sound_prefix = 1u;
        if (result != RECVX_GAME_SOUND_WAITING) {
            if (result && player_voice_bank_pending.accepted_prefix) sound->source_sound_failed = 1u;
            return result;
        }
    }
    player_voice_bank_pending.result = -1;
    if (player_voice_bank_pending.accepted_prefix) sound->source_sound_failed = 1u;
    return -1;
}

static const char *room_midi_archive(const RecvxGameSoundContext *context)
{
    return context && (context->source_ss_flg & 1u) ? "MULTSPQ2.AFS" : "MULTSPQ1.AFS";
}

static unsigned room_midi_archive_number(const RecvxGameSoundContext *context)
{
    return context && (context->source_ss_flg & 1u) ? 2u : 1u;
}

static int prepare_background_bank(const RecvxMidiBankCache *incoming)
{
    uint32_t offset=0,length=0;
    const int found=recvx_sound_spq_section(incoming->pack,incoming->size,0,3,&offset,&length);
    if(found==RECVX_SOUND_SEQUENCE_REQUIRED) return 0; /* No bank3 transfer in this SPQ. */
    if(found) return -2;
    /* sdfunc.c CheckSpecialBank: a playing background with no replacement
     * request keeps both program and sequence banks across room loading. */
    if(background_bank.valid && !(ReqFadeBgSe[0]&2) && !(ReqFadeBgSe[1]&2) &&
        (CurrentBgSeNo[0]!=-1 || CurrentBgSeNo[1]!=-1)) return 0;
    if(background_bank.valid && background_bank.disc==incoming->disc &&
        background_bank.key==incoming->key && background_bank.archive_number==incoming->archive_number) return 0;
    unsigned char *copy=malloc(incoming->size);
    if(!copy)return -1;
    memcpy(copy,incoming->pack,incoming->size);
    RecvxMidiHostDriver *driver = NULL;
    const int loaded = recvx_midi_driver_load(copy, incoming->size, 3u, 0u, &driver);
    if (loaded) { free(copy); return loaded == RECVX_SOUND_SEQUENCE_INVALID ? -2 : -1; }
    /* StopThePsgSound issues Stop only for playing background slots. Keep
     * the old bank alive until asynchronous Stop and output detach finish. */
    for(unsigned slot=0;slot<2;++slot) if((background_bank.port_drivers[slot] ||
        (background_bank.driver && background_bank.driver_port == slot)) &&
        !(background_stop_pending&(1u<<slot))) {
        const int result=game_sound_stop_midi(slot);
        if(result){recvx_midi_driver_destroy(driver);free(copy);return result;}
        background_stop_pending|=1u<<slot;
    }
    int retired=retire_room_drivers(&background_bank);
    if(retired){recvx_midi_driver_destroy(driver);free(copy);return retired;}
    free(background_bank.pack);
    memset(&background_bank,0,sizeof(background_bank));
    background_bank.pack=copy;background_bank.size=incoming->size;
    background_bank.driver=driver;
    background_bank.driver_port=UINT_MAX;
    background_bank.valid=1;background_bank.disc=incoming->disc;
    background_bank.key=incoming->key;background_bank.archive_number=incoming->archive_number;
    background_stop_pending=0;
    fprintf(stderr,"Background MIDI bank owned: key=%u bank=3 lifetime=CheckSpecialBank room_bank=independent\n",incoming->key);
    return 0;
}

int recvx_game_sound_prepare_room(RecvxGameSoundContext *context)
{
    RecvxRange entry_range;
    unsigned entry_index = UINT32_MAX;
    if (!ready || !context || !context->disc) {
        fprintf(stderr,"Sound bank prepare rejected: boundary=sound.bank-prepare caller=prepare_room reason=context-or-ready context=%p ready=%d\n",(void*)context,(int)ready);
        return -1;
    }
    if (door_bank_pending.active)
        return door_bank_pending.result ? door_bank_pending.result : RECVX_GAME_SOUND_WAITING;
    if (player_voice_bank_pending.active)
        return player_voice_bank_pending.result ? player_voice_bank_pending.result : RECVX_GAME_SOUND_WAITING;
    if (context->room_sound_key > 65534)
        return -2;
    if (room_case_request.active &&
        (room_case_request.disc != context->disc ||
         room_case_request.archive_number != room_midi_archive_number(context) ||
         room_case_request.key != context->room_sound_key))
        return RECVX_GAME_SOUND_WAITING;
    if (room_bank.valid && room_bank.disc == context->disc &&
        room_bank.archive_number == room_midi_archive_number(context) &&
        room_bank.key == context->room_sound_key) {
        if (room_spq_owner.result) return room_spq_owner.result;
        context->room_bank_state = &room_bank;
        return 0;
    }
    /* A queued command owns this bank until completion or sound shutdown.
       Replacing it here would strand the follow-up against a different driver. */
    if (bank_commands_pending(&room_bank)) {
        if (room_case_request.active && room_case_request.command_waits < UINT_MAX)
            ++room_case_request.command_waits;
        const unsigned waits = room_case_request.active ? room_case_request.command_waits : 0u;
        if (waits <= 1u || waits % 60u == 0u)
            fprintf(stderr, "Room MIDI bank replacement waiting: current_key=%u target_key=%u "
                "delivery_stage=%u source_port=%u scope=live-command-owner bank_unchanged=true "
                "calls=%u queues=%u/%u midi_info=0x%04x dirty=0x%04x vsync=%llu "
                "room_generation=%llu bank_generation=%llu\n",
                room_bank.key, context->room_sound_key, midi_delivery.stage, midi_delivery.source_port,
                waits, midi_commands.count, midi_control_commands.count, (unsigned)midi_info,
                midi_control_dirty, (unsigned long long)sound_control_vsync_tick,
                (unsigned long long)object_room_generation, (unsigned long long)object_bank_generation);
        return RECVX_GAME_SOUND_WAITING;
    }
    const int read_result = room_read_owner_step(context);
    if (read_result) {
        /* Original LoadSoundPackFile abandons a missing pack entry
         * silently (SpqFileReadRequestFlag=0): the room keeps its
         * current bank and the request completes against it. */
        if (room_read_owner.key_absent && room_bank.valid) {
            const unsigned retained = room_bank.key;
            fprintf(stderr,"Room sound bank absent: key=%u archive=%u retained_key=%u action=keep-current-bank owner=LoadSoundPackFile-missing\n",
                context->room_sound_key, room_midi_archive_number(context), retained);
            room_read_owner_reset();
            room_case_request.key = retained;
            room_case_request.accepted = 1;
            context->room_sound_key = retained;
            context->room_bank_state = &room_bank;
            return 0;
        }
        return read_result;
    }
    unsigned char *pack = NULL;
    size_t pack_size = 0;
    if (room_read_owner_copy(&pack, &pack_size)) {
        fprintf(stderr,"Sound bank prepare rejected: boundary=sound.bank-prepare caller=prepare_room reason=read-owner-copy key=%u context=%p\n",context->room_sound_key,(void*)context);
        return -1;
    }
    entry_index = room_read_owner.entry;
    entry_range = room_read_owner.entry_range;
    RecvxSoundClock staged_clock = synth_clock;
    if (!synth_timer_bound) {
        const int timer_result = recvx_sound_timer_load(context->disc, &staged_clock);
        if (timer_result != RECVX_SOUND_CLOCK_OK) {
            fprintf(stderr, "Event MIDI timer profile %s: source=IOPRP213/TIMEMANI+TSNDDRV "
                    "clock_unchanged=true playback=not-executed\n",
                    timer_result == RECVX_SOUND_CLOCK_INVALID ? "malformed" : "required");
            return timer_result == RECVX_SOUND_CLOCK_INVALID ? -2 : -1;
        }
    }
    RecvxSoundSequenceView sequence = {0};
    const int result = recvx_sound_sequence_view(pack, pack_size, 2, 0, &sequence);
    if (result != RECVX_SOUND_SEQUENCE_OK) {
        fprintf(stderr,"Room MIDI bank resource rejected: key=%u entry=%u sequence_result=%d bytes=%llu bank_unchanged=true\n",
            context->room_sound_key,entry_index,result,(unsigned long long)pack_size);
        free(pack);
        return result == RECVX_SOUND_SEQUENCE_INVALID ? -2 : -1;
    }
    if (!sequence.environment_size || sequence.environment_size < sizeof(RM_SNDENV)) {
        fprintf(stderr,"Room MIDI bank environment rejected: key=%u entry=%u environment_bytes=%u required_bytes=%zu bank_unchanged=true\n",
            context->room_sound_key,entry_index,sequence.environment_size,sizeof(RM_SNDENV));
        free(pack);
        return -1;
    }
    RM_SNDENV staged_env = {0};
    RecvxRoomFxState staged_fx = room_fx;
    source_spq_environment(&staged_env, &staged_fx, pack + sequence.environment_offset);
    staged_fx.valid = 1;
    RecvxMidiBankCache staged = {context->disc, room_midi_archive_number(context),
                                 context->room_sound_key, entry_index,
                                 pack, (size_t)entry_range.size, sequence, 1};
    RecvxMidiTransferAudit staged_transfer = {0};
    if (stage_midi_transfer(&staged, &staged_transfer) != 0) {
        fprintf(stderr,"Room MIDI bank transfer rejected: key=%u entry=%u bank_unchanged=true\n",context->room_sound_key,entry_index);
        free(pack);
        return -2;
    }
    const int session_result = recvx_midi_driver_load(pack, (size_t)entry_range.size,
                                                      2, 0, &staged.driver);
    if (session_result != RECVX_SOUND_SEQUENCE_OK) {
        fprintf(stderr,"Room MIDI bank driver rejected: key=%u entry=%u driver_result=%d bank_unchanged=true\n",context->room_sound_key,entry_index,session_result);
        free(pack);
        return session_result == RECVX_SOUND_SEQUENCE_INVALID ? -2 : -1;
    }
    /* Source SPQ type2 is a distinct SHOT bank, not the MIDI program block.
     * Install only after every other fallible room preparation has passed. */
    uint32_t shot_offset = 0, shot_bytes = 0;
    uint32_t enemy_shot_offset = 0, enemy_shot_bytes = 0;
    for (size_t at = 0; at + 16 <= staged.size; at += 16) {
        const uint32_t offset = sound_u32(pack + at);
        if (!offset) break;
        if (sound_u32(pack + at + 8) != 2) continue;
        const uint32_t bytes = sound_u32(pack + at + 4);
        const unsigned bank = sound_u32(pack + at + 12);
        if (bank != 2 && bank != 3) continue;
        if ((bank == 2 && shot_bytes) || (bank == 3 && enemy_shot_bytes) ||
            offset > staged.size || bytes > staged.size - offset || !bytes) {
            recvx_midi_driver_destroy(staged.driver); free(pack); return -2;
        }
        if (bank == 2) { shot_offset = offset; shot_bytes = bytes; }
        else { enemy_shot_offset = offset; enemy_shot_bytes = bytes; }
    }
    RecvxShotBankStage *staged_shot = NULL;
    RecvxShotBankStage *staged_enemy_shot = NULL;
    if (shot_bytes) {
        const int shot_result = recvx_system_sound_stage_shot(2, pack + shot_offset, shot_bytes, &staged_shot);
        if (shot_result) {
            recvx_midi_driver_destroy(staged.driver); free(pack); return shot_result;
        }
    }
    RecvxEnemyShotSource incoming_shot = {0};
    if (enemy_shot_bytes) {
        incoming_shot.archive = staged.archive_number;
        incoming_shot.key = staged.key;
        if (!recvx_sha256_bytes(pack + enemy_shot_offset, enemy_shot_bytes, incoming_shot.digest)) {
            recvx_system_sound_discard_shot(staged_shot);
            recvx_midi_driver_destroy(staged.driver); free(pack); return -1;
        }
        const int shot_result = recvx_system_sound_stage_shot(3, pack + enemy_shot_offset,
            enemy_shot_bytes, &staged_enemy_shot);
        if (shot_result) {
            recvx_system_sound_discard_shot(staged_shot);
            recvx_midi_driver_destroy(staged.driver); free(pack); return shot_result;
        }
    }
    /* All bounded resource, environment, reverb and transfer checks have
       passed. Replace the old host-owned state as one commit. */
    /* Bank3 follows the source header walk after the room initializer;
     * bank2 preparation must not decide CheckSpecialBank in advance. */
    const int retired = retire_room_drivers(&room_bank);
    if (retired) {
        recvx_system_sound_discard_shot(staged_shot);
        recvx_system_sound_discard_shot(staged_enemy_shot);
        recvx_midi_driver_destroy(staged.driver); free(pack); return retired;
    }
    room_spq_retire();
    if (room_spq_begin(&staged)) {
        recvx_system_sound_discard_shot(staged_shot);
        recvx_system_sound_discard_shot(staged_enemy_shot);
        recvx_midi_driver_destroy(staged.driver);
        free(pack);
        return -2;
    }
    recvx_system_sound_commit_shot(staged_shot);
    recvx_system_sound_commit_shot(staged_enemy_shot);
    if (enemy_shot_bytes) enemy_shot_source = incoming_shot;
    free(room_bank.pack);
    room_bank = staged;
    /* LoadSoundPackFile case3 releases the read buffer only after the
     * terminal header/FX publication.  The native room bank owns its copied
     * payload after this commit, so retire the read0/read1 owner here; a
     * failed or waiting preparation keeps its sticky prefix for retry/refusal
     * until the cold sound session closes. */
    room_read_owner_reset();
    ++object_bank_generation;
    memset(object_slot_receipt, 0, sizeof(object_slot_receipt));
    Room_SoundEnv = staged_env;
    room_fx = staged_fx;
    room_fx.core0 = room_fx.current;
    room_fx.core1 = room_fx.current;
    midi_transfer = staged_transfer;
    synth_clock = staged_clock;
    if (!synth_timer_bound)
        fprintf(stderr, "Event MIDI timer bound: source=IOPRP213/TIMEMANI+TSNDDRV "
                "width=32 divisor=1 mode=0x0058 target=153600 nominal_hz=240 "
                "counter_allocation=not-executed interrupt_delivery=unbound\n");
    synth_timer_bound = 1;
    context->room_bank_state = &room_bank;
    RecvxMidiHostDriverSnapshot driver_state = {0};
    recvx_midi_driver_snapshot(room_bank.driver, &driver_state);
    const RecvxMidiHostSnapshot session_state = driver_state.session;
    fprintf(stderr, "Event MIDI driver owned: bank=2 list=0 prepared=%u completed=%llu "
            "session=single clock_origin=unbound command_consumer=unbound\n",
            driver_state.prepared, (unsigned long long)driver_state.completed);
    fprintf(stderr, "Event MIDI session owned: bank=2 list=0 bytes=%u started=%u "
            "workers=%llu samples=%llu voices=%u device=unbound playback=not-executed\n",
            session_state.owned_bytes, session_state.started,
            (unsigned long long)session_state.workers,
            (unsigned long long)session_state.sample, session_state.active);
    char archive_name[32];
    snprintf(archive_name, sizeof(archive_name), "MULTSPQ%u.AFS", room_midi_archive_number(context));
    fprintf(stderr, "Event MIDI host bank owned: archive=%s entry=%u key=%u "
            "bank=2 program_bytes=%u sequence_bytes=%u transfer=host-owned "
            "iop_transfer=pending\n", archive_name, entry_index, context->room_sound_key,
            sequence.program_size, sequence.sequence_size);
    return 0;
}

RecvxEnemyShotSource recvx_game_sound_inherited_shot(void)
{
    const RecvxEnemyShotSource none = {0};
    if (!room_bank.valid || (enemy_shot_source.archive == room_bank.archive_number &&
                             enemy_shot_source.key == room_bank.key)) return none;
    return enemy_shot_source;
}

/* FinishRoom has accepted its own pack. Reuse the now idle IDX/AFS reader
 * for the donor only; never run its MIDI, environment or FX header walk.
 * The normal room cache hit on resume must not consume the donor read. */
int recvx_game_sound_restore_shot(const RecvxGameSoundContext *context,
    const RecvxEnemyShotSource *source)
{
    if (!ready || !context || !context->disc || !room_bank.valid ||
        room_bank.disc != context->disc || room_bank.archive_number != room_midi_archive_number(context) ||
        room_bank.key != context->room_sound_key || context->room_bank_state != &room_bank)
        return -1;
    if (!source || source->archive < 1u || source->archive > 2u || source->key >= 65535u)
        return -2;
    if (room_spq_owner.result) return room_spq_owner.result;
    /* The target read retired at commit. Only our own pending donor read
     * can advance here; waiting for an unrelated reader would stall attach. */
    if (room_read_owner.active && (room_read_owner.disc != context->disc ||
        room_read_owner.archive_number != source->archive || room_read_owner.key != source->key))
        return -2;
    /* A local SHOT always wins. A warm retry may still own the exact bank. */
    if ((enemy_shot_source.archive == room_bank.archive_number && enemy_shot_source.key == room_bank.key) ||
        (enemy_shot_source.archive == source->archive && enemy_shot_source.key == source->key &&
         !memcmp(enemy_shot_source.digest, source->digest, 64u)))
        return recvx_system_sound_shot_bank_ready(3u);
    if (room_bank.archive_number == source->archive && room_bank.key == source->key) return -2;

    RecvxGameSoundContext donor = {0};
    donor.disc = context->disc;
    donor.source_ss_flg = source->archive - 1u;
    donor.room_sound_key = source->key;
    int result = room_read_owner_step(&donor);
    if (result == RECVX_GAME_SOUND_WAITING) return result;
    uint32_t offset = 0, bytes = 0;
    RecvxShotBankStage *shot = NULL;
    if (!result) {
        const int section = recvx_sound_spq_section(room_read_owner.pack_data,
            room_read_owner.pack_size, 2u, 3u, &offset, &bytes);
        if (section) result = section == RECVX_SOUND_SEQUENCE_INVALID ? -2 : -1;
    }
    if (!result) {
        const unsigned char *payload = room_read_owner.pack_data + offset;
        char digest[65];
        if (!recvx_sha256_bytes(payload, bytes, digest)) result = -1;
        else if (memcmp(digest, source->digest, 64u)) result = -2;
        else result = recvx_system_sound_stage_shot(3u, payload, bytes, &shot);
    }
    fprintf(stderr, "Native boundary=room.checkpoint.enemy-shot room_key=%u archive=%u "
        "source_key=%u entry=%u bytes=%u bank=3 result=%d\n", room_bank.key,
        source->archive, source->key, room_read_owner.entry, bytes, result);
    if (result) {
        room_read_owner.result = result;
        return result;
    }
    recvx_system_sound_commit_shot(shot);
    enemy_shot_source = *source;
    room_read_owner_reset();
    return 0;
}

/* The original server samples the previous published SND_WORK controls.
 * Accepted Start/CHG pairs stay immutable. Replay only transport activity in
 * FIFO order so a queued Stop cannot acquire a later derived CHG. */
static int midi_sample_continuous_controls(RecvxSoundControlFailure *failure)
{
    if (!midi_queue_valid(&midi_control_commands)) return -2;
    unsigned active = 0;
    const int transport = midi_transport_active(&active);
    if (transport) return transport;
    for (unsigned route=0; route<10u; ++route) {
        if (!(midi_control_dirty & (1u<<route))) continue;
        failure->lane=0; failure->slot=UINT_MAX; failure->route=route; failure->service=4;
        /* No active transport consumes an idle notification. CPU controls
         * persist; a future Start samples them through its own original path. */
        if (!(active & (1u<<route))) { midi_control_dirty &= ~(1u<<route); continue; }
        const int work=routed_work_index(ports,route);
        if (work<0) return work==-2 ? -2 : -1;
        const RecvxMidiPort *port=&ports[work];
        for (unsigned slot=0; slot<8u; ++slot)
            if (MidiHandle[slot]==port) failure->slot=slot;
        if (port->volume<0 || port->volume>127 || port->pan<0 || port->pan>127 ||
            port->pitch<0 || port->pitch>16383) return -2;
        if (port->volume_timer) return -1;
        RecvxMidiHostDriver *driver=midi_driver_for_port(route);
        if (!recvx_midi_driver_prepared(driver)) return -1;
        const RecvxMidiCommand command=midi_bgm_change(route,port->volume,port->pan,port->pitch);
        if (midi_control_pending(route)) continue;
        if(midi_control_commands.count>=RECVX_MIDI_COMMAND_CAPACITY-2u)break;
        const int result=midi_command_push(&midi_control_commands,&command);
        if (result) return result;
        midi_control_dirty &= ~(1u<<route); /* Only FIFO acceptance retires active notification. */
    }
    return 0;
}

/* Existing native transport/PCM/room-Fx work, before loader and managers.
 * Its host worker timing remains distinct from PS2 IOP execution. */
static int game_sound_server_tick(void)
{
    if (!midi_queue_valid(&midi_control_commands)) return -2;
    /* Only slot 2 bank 2 may wait, once for the whole Vsync. Normal callers exchange
     * a bounded FIFO prefix without waiting for a worker event or device. */
    unsigned wait_us = 0;
    for (unsigned i = 0; i < midi_control_commands.count; ++i)
        if (midi_typing_commands[(midi_control_commands.read + i) % RECVX_MIDI_COMMAND_CAPACITY])
            wait_us = 12000u;
    if (midi_batch_count) {
        int result = collect_midi_batch(0);
        if (result == RECVX_MIDI_DRIVER_WAITING && wait_us) {
            result = collect_midi_batch(wait_us);
            wait_us = 0;
        }
        if (result != RECVX_SOUND_SEQUENCE_OK && result != RECVX_MIDI_DRIVER_WAITING)
            return result == RECVX_SOUND_SEQUENCE_INVALID ? -2 : -1;
    }
    RecvxMidiOutputBorrow refresh[10];
    unsigned refresh_count=0, borrowed_mask=0;
    for (unsigned port = 0; port < 10; ++port) {
        RecvxMidiHostDriver *driver = midi_driver_for_port(port);
        if (driver) refresh[refresh_count++]=(RecvxMidiOutputBorrow){driver,port};
    }
    if (refresh_count) {
        const int result=recvx_system_midi_output_refresh(refresh,refresh_count,
            &effect_bus_state,&borrowed_mask);
        if (result) return result==RECVX_SOUND_SEQUENCE_INVALID?-2:-1;
    }
    if (!midi_batch_count && midi_control_commands.count) {
        int result = submit_midi_batch();
        if (!result && wait_us) result = collect_midi_batch(wait_us);
        if (result != RECVX_SOUND_SEQUENCE_OK && result != RECVX_MIDI_DRIVER_WAITING)
            return result == RECVX_SOUND_SEQUENCE_INVALID ? -2 : -1;
    }
    if (!room_fx.valid || room_fx.timer == 0)
        return 0;
    --room_fx.timer;
    if (room_fx.timer == 0)
        room_fx.current = room_fx.target;
    else
        room_fx.current += room_fx.add;
    room_fx.core0 = room_fx.current;
    room_fx.core1 = room_fx.current;
    if (recvx_sound_reverb_pair(&reverb_state, (int16_t)room_fx.current, 5, 0, 0) !=
        RECVX_SOUND_SEQUENCE_OK)
        return -1;
    RecvxMidiEffectBusOpaque staged_bus = effect_bus_state;
    if (recvx_midi_effect_bus_set(&staged_bus, 0,
            (int16_t)reverb_state.core[0].depth, reverb_state.core[0].mode) ||
        recvx_midi_effect_bus_set(&staged_bus, 1,
            (int16_t)reverb_state.core[1].depth, reverb_state.core[1].mode))
        return -1;
    effect_bus_state = staged_bus;
    if (room_fx.timer == 15 || room_fx.timer == 0)
        fprintf(stderr, "Event MIDI room reverb transition: timer=%u current=%d target=%d "
                "add=%d core0=%d core1=%d mode=5 output=host-register-state "
                "registers=source-us-v263-profile dsp=pending cmd0=0x%08x cmd1=0x%08x\n",
                room_fx.timer, room_fx.current, room_fx.target, room_fx.add,
                room_fx.core0, room_fx.core1, reverb_state.core[0].command,
                reverb_state.core[1].command);
    return 0;
}

static int game_sound_tick_impl(RecvxSoundControlFailure *failure)
{
    if (!ready) return -2;
    failure->phase=0;
    failure->lane=failure->slot=failure->route=UINT_MAX; failure->service=5;
    int result=game_sound_server_tick();
    if (result) return result;
    /* Every older Start already owns its low FIFO position. Sample once
     * before loaders/managers; new CHG waits for the following handoff. */
    result=midi_sample_continuous_controls(failure);
    if (result) return result;
    failure->lane=failure->slot=failure->route=UINT_MAX;
    failure->phase=3; failure->service=0;
    result=recvx_monitor_arms_sound_tick();
    if (result) return result;
    if (door_bank_pending.active) {
        const int transfer = door_bank_step();
        if (transfer < 0) return transfer;
    }
    if (player_voice_bank_pending.active && player_voice_bank_pending.asynchronous) {
        const int transfer = player_voice_bank_step();
        if (transfer < 0) return transfer;
    }
    if (midi_transfer.valid && midi_transfer.phase != RECVX_MIDI_TRANSFER_HOST_READY) {
        switch (midi_transfer.phase) {
        case RECVX_MIDI_TRANSFER_SEQUENCE_DMA:
            midi_transfer.phase = RECVX_MIDI_TRANSFER_SEQUENCE_COMMIT;
            midi_transfer_log("sequence-dma-staged");
            break;
        case RECVX_MIDI_TRANSFER_SEQUENCE_COMMIT:
            midi_transfer.phase = RECVX_MIDI_TRANSFER_HEADER_DMA;
            midi_transfer_log("sequence-commit-staged");
            break;
        case RECVX_MIDI_TRANSFER_HEADER_DMA:
            midi_transfer.phase = RECVX_MIDI_TRANSFER_HEADER_COMMIT;
            midi_transfer_log("header-dma-staged");
            break;
        case RECVX_MIDI_TRANSFER_HEADER_COMMIT:
            midi_transfer.phase = RECVX_MIDI_TRANSFER_BODY_DMA;
            midi_transfer_log("header-checksum-staged");
            break;
        case RECVX_MIDI_TRANSFER_BODY_DMA: {
            const uint32_t chunk = midi_transfer.body_remaining > 49152u ?
                49152u : midi_transfer.body_remaining;
            midi_transfer.body_done += chunk;
            midi_transfer.body_remaining -= chunk;
            midi_transfer.packet_flag ^= 1u;
            midi_transfer.phase = midi_transfer.body_remaining ?
                RECVX_MIDI_TRANSFER_BODY_COMMIT : RECVX_MIDI_TRANSFER_FINALIZE;
            midi_transfer_log("body-dma-staged");
            break;
        }
        case RECVX_MIDI_TRANSFER_BODY_COMMIT:
            midi_transfer.phase = RECVX_MIDI_TRANSFER_BODY_DMA;
            midi_transfer_log("body-packet-commit-staged");
            break;
        case RECVX_MIDI_TRANSFER_FINALIZE: {
            /* LoadSoundPackFile executes its final FX publication before
             * releasing the request. A refused tail retains FINALIZE. */
            const int fx_result = recvx_game_sound_room_fx();
            if (fx_result) return fx_result;
            midi_transfer.phase = RECVX_MIDI_TRANSFER_HOST_READY;
            midi_transfer_log("program-bank-finalize-staged");
            break;
        }
        default:
            return -2;
        }
    }
    if (room_spq_owner.active) {
        const int header_result = room_spq_step();
        if (header_result < 0) return header_result;
    }
    if (room_case_request.active && room_case_request.accepted &&
        room_bank.valid && room_bank.disc == room_case_request.disc &&
        room_bank.archive_number == room_case_request.archive_number &&
        room_bank.key == room_case_request.key && midi_transfer.valid &&
        midi_transfer.phase == RECVX_MIDI_TRANSFER_HOST_READY &&
        room_spq_owner.complete) {
        if (room_case_request.accepted == 2u) {
            const int fx_result = recvx_game_sound_room_fx();
            if (fx_result) return fx_result;
        }
        room_case_request.active = room_case_request.accepted = 0;
    }

    failure->phase=1; failure->lane=failure->slot=failure->route=UINT_MAX;
    result=recvx_source_sound_fade_tick(&failure->lane,&failure->slot,&failure->service);
    if (result<0) return result; /* Source1 means controls remain pending, not host failure. */
    failure->phase=2; failure->lane=failure->slot=failure->route=UINT_MAX;
    result=recvx_source_sound_pan_tick(&failure->lane,&failure->slot,&failure->service);
    if (result<0) return result;
    failure->lane=failure->slot=failure->route=UINT_MAX; failure->service=0;
    failure->phase=4;
    result=recvx_bgm_runtime_tick();
    if (result) return result;
    failure->phase=5;
    return recvx_voice_runtime_tick();
}

static int sound_control_refuse(RecvxSoundControlFailure *failure,int result)
{
    /* A new Play or Stop can observe a worker failure before the next
     * Vsync. Publish any completed prefix before latching the refusal. */
    if (midi_batch_count) {
        const int worker = collect_midi_batch(0);
        if (worker != RECVX_SOUND_SEQUENCE_OK && worker != RECVX_MIDI_DRIVER_WAITING &&
            midi_batch_count && failure->lane != 1u) {
            failure->route = midi_delivery.source_port;
            if (worker == RECVX_SOUND_SEQUENCE_INVALID) result = -2;
        }
    }
    failure->result=result;
    failure->source_session=enemy_sound_session;
    failure->vsync_tick=sound_control_vsync_tick;
    failure->room_generation=object_room_generation;
    failure->bank_generation=object_bank_generation;
    failure->room_key=object_sound_context ? object_sound_context->room_sound_key : room_bank.key;
    failure->pending_count=0; /* Production high-level Start queues are retired. */
    failure->queue_head=midi_control_commands.read;
    failure->queue_count=midi_control_commands.count;
    failure->delivery_stage=midi_delivery.valid ? midi_delivery.stage : UINT_MAX;
    failure->delivery_port=midi_delivery.valid ? midi_delivery.source_port : UINT_MAX;
    if (failure->lane==0u && failure->slot<8u && failure->route==UINT_MAX) {
        const int work=slot_work_index(failure->slot);
        if (work>=0) failure->route=(unsigned)ports[work].port;
    }
    if (failure->lane!=1u && failure->route==UINT_MAX && midi_delivery.valid) failure->route=midi_delivery.source_port;
    RecvxMidiHostDriver *driver=failure->lane==1u ? NULL : midi_driver_for_port(failure->route);
    failure->driver_identity=(uintptr_t)driver;
    const RecvxMidiBankCache *bank=&room_bank;
    if (failure->route<10u && driver && (driver==background_bank.port_drivers[failure->route] || driver==background_bank.driver)) bank=&background_bank;
    failure->archive=bank->archive_number; failure->key=bank->key;
    failure->disc_identity=(uintptr_t)bank->disc;
    if (failure->route<10u && door_bank && driver && driver==door_bank->drivers[failure->route]) {
        failure->archive=UINT_MAX; failure->key=door_bank->number;
        failure->disc_identity=(uintptr_t)door_bank->disc;
    }
    if (failure->lane==1u) {
        failure->route=failure->slot; failure->archive=failure->key=UINT_MAX;
        failure->driver_identity=failure->disc_identity=0;
    }
    if (failure->phase==1u || failure->phase==2u) {
        const char *source=recvx_source_sound_control_hash(failure->phase,0);
        const char *adapted=recvx_source_sound_control_hash(failure->phase,1);
        if (source) memcpy(failure->source_sha256,source,65);
        if (adapted) memcpy(failure->adapted_sha256,adapted,65);
    }
    return recvx_system_sound_control_reject(failure);
}

int recvx_game_sound_tick(void)
{
    const int refused=recvx_system_sound_control_status();
    if (refused) return refused;
    if (sound_init_failure.active) return sound_init_failure.result;
    if (object_sound_failure.active) return object_sound_failure.result;
    if (user_sound_control.active) return user_sound_control.result;
    if (sound_control_vsync_tick<UINT64_MAX) ++sound_control_vsync_tick;
    RecvxSoundControlFailure failure={0};
    failure.lane=failure.slot=failure.route=UINT_MAX;
    const int result=game_sound_tick_impl(&failure);
    if (result<0) {
        const int retained=sound_control_refuse(&failure,result);
        if (sound_init_session_prefix) sound_init_required("vsync-after-command3",retained);
        recvx_game_sound_object_required("vsync-after-object-prefix",retained);
        if (user_sound_control.context) user_sound_required("vsync-after-user-control",retained);
        return retained;
    }
    return 0;
}

static int scheduler_audit_dispatch(void *context, const RecvxSoundSequenceEvent *event)
{
    unsigned *count = (unsigned *)context;
    if (!count || !event)
        return RECVX_SOUND_SEQUENCE_INVALID;
    ++*count;
    return 0;
}

typedef struct RecvxSourceAudit {
    unsigned count, forward;
    uint32_t highest_offset;
} RecvxSourceAudit;

/* A loop replays a range already decoded from this same immutable record. */
static int source_audit_dispatch(void *context, const RecvxSoundSequenceEvent *event)
{
    RecvxSourceAudit *audit = (RecvxSourceAudit *)context;
    if (!audit || !event) return RECVX_SOUND_SEQUENCE_INVALID;
    if (!audit->count || event->offset > audit->highest_offset) {
        audit->highest_offset = event->offset;
        ++audit->forward;
    }
    ++audit->count;
    return RECVX_SOUND_SEQUENCE_OK;
}

static int inspected_event(void *context, const RecvxSoundSequenceEvent *event)
{
    if(!context || !event) return RECVX_SOUND_SEQUENCE_INVALID;
    *(RecvxSoundSequenceEvent *)context=*event;
    return RECVX_SOUND_SEQUENCE_OK;
}

/* Source sdSysServer consumes the SNDQUE ring after the EE-side request has
 * been staged.  Keep this worker boundary pointer-free and transactional: it
 * accepts only commands whose fixed-width fields we can validate, publishes
 * the source-visible port/midi_info/group state together, and leaves the
 * actual IOP/MODMIDI output as a separate REQUIRED service. */
static int midi_server_worker_stage(const RecvxMidiCommandQueue *source_queue,
                                    const struct RecvxMidiPort *source_ports,
                                    unsigned short source_info,
                                    const RecvxSoundDriverGroups *source_groups,
                                    RecvxMidiCommandQueue *staged_queue,
                                    struct RecvxMidiPort *staged_ports,
                                    unsigned short *staged_info,
                                    RecvxSoundDriverGroups *staged_groups,
                                    unsigned *consumed)
{
    if (!source_queue || !source_ports || !source_groups || !staged_queue ||
        !staged_ports || !staged_info || !staged_groups || !consumed ||
        !midi_queue_valid(source_queue) || (source_info & ~0x3ffu))
        return -2;
    RecvxMidiCommandQueue queue = *source_queue;
    struct RecvxMidiPort ports_next[RECVX_MIDI_WORK_COUNT];
    memcpy(ports_next, source_ports, sizeof(ports_next));
    unsigned short info = source_info;
    RecvxSoundDriverGroups groups = *source_groups;
    unsigned count = 0;
    while (queue.count) {
        const RecvxMidiCommand *command = &queue.entries[queue.read];
        const unsigned opcode = command->command >> 24;
        const unsigned port = (command->command >> 16) & 0xffu;
        const int work = port < RECVX_MIDI_ROUTED_PORT_COUNT ? routed_work_index(ports_next, port) : -2;
        if (work == -2) return -2;
        if (opcode == 0x20) {
            const unsigned bank = (command->command >> 8) & 0xffu;
            const unsigned volume = command->command & 0xffu;
            const unsigned sequence = command->data[0];
            if (port >= 10 || work < 0 || bank >= 4 ||
                volume > 127 || sequence > 255)
                return -2;
            if (work >= 0) {
                ports_next[work].bank = (int)bank;
                ports_next[work].sequence = (int)sequence;
                ports_next[work].volume = (int)volume;
                ports_next[work].request = 254; /* SdrBgmReq accepted. */
            }
            info = (unsigned short)(info | (1u << port));
        } else if (opcode == 0x27) {
            const unsigned volume = command->data[0];
            const unsigned pan = command->data[1];
            const unsigned encoded_pitch = (unsigned)command->data[2] |
                                           ((unsigned)command->data[3] << 8);
            const unsigned pitch = ((encoded_pitch >> 1) & 0x3f80u) |
                                   (encoded_pitch & 0x7fu);
            if (port >= 10 || work < 0 ||
                !(info & (1u << port)) ||
                volume > 127 || pan > 127 || encoded_pitch > 0x7fffu ||
                pitch > 16383)
                return -2;
            if (work >= 0) {
                ports_next[work].volume = (int)volume;
                ports_next[work].pan = (int)pan;
                ports_next[work].pitch = (int)pitch;
                ports_next[work].request = 255; /* SdrBgmChg accepted. */
            }
        } else if (opcode == 0x21) {
            if (port >= 10)
                return -2;
            info = (unsigned short)(info & ~(1u << port));
            if (work >= 0) ports_next[work].request = 255;
        } else if (opcode == 0x23) {
            const unsigned char bytes[3] = {0x23, command->data[0], command->data[1]};
            const int result = recvx_sound_driver_group_command(&groups, bytes, sizeof(bytes));
            if (result != RECVX_SOUND_SEQUENCE_OK)
                return result == RECVX_SOUND_SEQUENCE_INVALID ? -2 : -1;
        } else {
            /* The source has more SNDQUE families; do not consume an unknown
             * command or pretend that its IOP service ran. */
            return -1;
        }
        queue.read = (queue.read + 1u) % RECVX_MIDI_COMMAND_CAPACITY;
        --queue.count;
        ++count;
    }
    queue.write = queue.read;
    *staged_queue = queue;
    memcpy(staged_ports, ports_next, sizeof(ports_next));
    *staged_info = info;
    *staged_groups = groups;
    *consumed = count;
    return 0;
}

static int inspect_event_sequence(RecvxGameSoundContext *context, unsigned list,
                                  unsigned master_volume, unsigned port)
{
    RecvxRange index_range, archive_range, entry;
    RecvxAfs archive;
    unsigned char index[4096];
    unsigned slot = UINT32_MAX;
    unsigned char *pack = NULL;
    size_t pack_size = 0;
    RecvxSoundSequenceView sequence = {0};
    int owns_pack = 0;
    const char *archive_name = room_midi_archive(context);
    if (!context || !context->disc) return -1;
    if (context->room_sound_key > 65534) return -2;
    if (room_bank.valid && room_bank.disc == context->disc &&
        room_bank.archive_number == room_midi_archive_number(context) &&
        room_bank.key == context->room_sound_key) {
        slot = room_bank.entry;
        pack = room_bank.pack;
        pack_size = room_bank.size;
        const int viewed = recvx_sound_sequence_view(pack, pack_size, 2, list, &sequence);
        if (viewed) return viewed == RECVX_SOUND_SEQUENCE_INVALID ? -2 : -1;
        goto resource_ready;
    }
    RecvxDisc *disc = context->disc;
    char index_name[32];
    snprintf(index_name, sizeof(index_name), "MULTSPQ%u.IDX", room_midi_archive_number(context));
    if (!recvx_disc_find(disc, index_name, &index_range) ||
        !recvx_disc_find(disc, archive_name, &archive_range)) return -1;
    if (index_range.size < 2 || index_range.size > sizeof(index) || (index_range.size & 1u)) return -2;
    if (!recvx_disc_read(disc, index_range, 0, index, (size_t)index_range.size) ||
        !recvx_afs_open(disc, archive_range, &archive)) return -2;
    int terminated = 0;
    for (unsigned i = 0; i < index_range.size / 2; ++i) {
        const unsigned key = sound_u16(index + i * 2);
        if (key == 65535) { terminated = 1; break; }
        if (key == context->room_sound_key && slot == UINT32_MAX) slot = i;
    }
    if (!terminated) return -2;
    if (slot == UINT32_MAX) return -1;
    if (!recvx_afs_entry(disc, &archive, slot, &entry) || entry.size < 16 ||
        entry.size > 16u * 1024u * 1024u) return -2;
    pack = malloc((size_t)entry.size);
    if (!pack) return -1;
    pack_size = (size_t)entry.size;
    owns_pack = 1;
    int result = RECVX_SOUND_SEQUENCE_INVALID;
    if (recvx_disc_read(disc, entry, 0, pack, (size_t)entry.size))
        result = recvx_sound_sequence_view(pack, (size_t)entry.size, 2, list, &sequence);
    if (result != RECVX_SOUND_SEQUENCE_OK) {
        if (owns_pack) free(pack);
        return result == RECVX_SOUND_SEQUENCE_INVALID ? -2 : -1;
    }
resource_ready:
    uint16_t group_mask = 0, group_volume = 0;
    if (recvx_sound_driver_group_route(&driver_groups, port, 0, &group_mask) ||
        recvx_sound_driver_group_value(&driver_groups, port, &group_volume)) {
        if (owns_pack) free(pack);
        return -1;
    }
    fprintf(stderr, "Event MIDI group route: port=%u channel=0 mask=0x%04x group=%u "
            "volume=%u source=TSNDDRV-40e8/39f4 scope=host-configuration "
            "worker=unbound playback=not-executed\n", port, group_mask, port, group_volume);
    fprintf(stderr, "Event MIDI synth timing: init_us=4167 step=%u source=TSNDDRV/MODHSYN "
            "timer_hz=%u timer_count=%u timer_rate=%s dispatch=unbound midi_step_fixed=%u "
            "midi_parser=unbound wakeup=unbound "
            "playback=not-executed\n",
            synth_step, synth_clock.source_hz, synth_clock.timer_count,
            synth_timer_bound ? "source-verified" : "unbound",
            midi_clock.step_fixed);
    fprintf(stderr, "Event MIDI resource verified: archive=%s entry=%u key=%u bank=2 list=%u "
            "program_bytes=%u sequence_bytes=%u count=%u record_offset=0x%x record_bytes=%u "
            "event_offset=%u resolution=%u sequence_execution=pending bank_transfer=not-executed\n",
            archive_name, slot, context->room_sound_key, list, sequence.program_size, sequence.sequence_size,
            sequence.sequence_count, sequence.record_offset, sequence.record_size,
            sequence.event_offset, sequence.ticks_per_quarter);
    if (sequence.environment_size) {
        const unsigned char *env = pack + sequence.environment_offset;
        const int fx_level = env[9] < 128 ? env[9] : (int)env[9]-256;
        const int event_volume = env[8] < 128 ? env[8] : (int)env[8]-256;
        fprintf(stderr, "Event MIDI room environment: offset=0x%x bytes=%u event_volume=%d "
                "fx_level=%d target=%d transition_frames=16 reverb=required state_unchanged=true\n",
                sequence.environment_offset, sequence.environment_size, event_volume, fx_level,
                fx_level*256);
    } else {
        fprintf(stderr, "Event MIDI room environment required: type5 absent state_unchanged=true\n");
        if (owns_pack) free(pack);
        return -1;
    }
    RecvxSoundSequenceCursor cursor = {0};
    RecvxSoundSequenceEvent event = {0};
    result = recvx_sound_sequence_begin(pack, pack_size, &sequence, &cursor);
    unsigned events = 0;
    /* Inspection state only. Do not assume a default program before an
     * explicit channel program change, or mutate the live MIDI ports here. */
    RecvxSoundChannel channels[16];
    RecvxSoundMidiVolume midi_volume;
    recvx_sound_midi_volume_init(&midi_volume);
    if(recvx_sound_midi_volume_set(&midi_volume,255,master_volume,0,NULL,NULL)) {
        if(owns_pack) free(pack);
        return -2;
    }
    for (unsigned i = 0; i < 16; ++i) recvx_sound_channel_init(&channels[i]);
    const int trace = recvx_system_midi_trace_enabled();
    while (result == RECVX_SOUND_SEQUENCE_OK && !cursor.ended && events < 4096) {
        result = recvx_sound_sequence_next(pack, pack_size, &cursor, &event);
        if (result == RECVX_SOUND_SEQUENCE_OK) {
            if (trace) {
                fprintf(stderr, "Event MIDI decoded: index=%u tick=%u time_us=%llu status=0x%02x "
                        "data=%u/%u tempo=%u playback=not-executed\n", events, event.tick,
                        (unsigned long long)event.time_us, event.status, event.data1, event.data2, event.tempo);
            }
            ++events;
            const unsigned channel = event.status & 15u;
            const unsigned kind = event.status & 0xf0u;
            RecvxSoundSequenceEvent sent={0};
            if(recvx_sound_midi_volume_dispatch(&midi_volume,&event,inspected_event,&sent)) {
                if(owns_pack) free(pack);
                return -2;
            }
            if (trace && kind == 0xb0 && event.data1 == 7)
                fprintf(stderr,"Event MIDI volume routing: channel=%u authored=%u trim=%u master=%u "
                    "sent_cc7=%u source=MODMIDI-f30 group=separate scope=inspection playback=not-executed\n",
                    channel,event.data2,midi_volume.trim[channel],midi_volume.master,sent.data2);
            if (kind == 0xc0 || kind == 0xb0 || kind == 0xd0 || kind == 0xe0) {
                /* Inspection has accepted no voices. Do not manufacture active
                 * list members from decoded note-on records. */
                const int control = recvx_sound_voice_owner_control(&voice_owner, channel,
                    channels + channel, sent.status, sent.data1, sent.data2, 1);
                if (control != RECVX_SOUND_PROGRAM_OK) {
                    fprintf(stderr, "Event MIDI channel %s: status=0x%02x data=%u/%u state_unchanged=true\n",
                            control == RECVX_SOUND_PROGRAM_INVALID ? "malformed" : "required",
                            event.status, event.data1, event.data2);
                    if (owns_pack) free(pack);
                    return control == RECVX_SOUND_PROGRAM_INVALID ? -2 : -1;
                }
                if (trace) {
                    fprintf(stderr, "Event MIDI control applied: channel=%u status=0x%02x data=%u/%u "
                            "voices=0 scope=inspection lists=owner-held/sustained/releasing playback=not-executed\n",
                            channel, sent.status, sent.data1, sent.data2);
                }
            }
            if ((event.status & 0xf0u) == 0x90u && event.data2) {
                RecvxSoundProgramView voice = {0};
                const int mapped = channels[channel].program == 255 ? RECVX_SOUND_PROGRAM_REQUIRED :
                    recvx_sound_program_view_for_note(pack + sequence.program_offset,
                                                      sequence.program_size,
                                                      channels[channel].program,
                                                      event.data1, &voice);
                if (mapped != RECVX_SOUND_PROGRAM_OK &&
                    recvx_sound_program_authored_empty(pack+sequence.program_offset,
                        sequence.program_size,channels[channel].program)) {
                    fprintf(stderr,"Event MIDI authored empty: bank=2 list=%u program=%u note=%u voice=unallocated source=MODHSYN-075c\n",
                        list,channels[channel].program,event.data1);
                    continue;
                }
                if (mapped != RECVX_SOUND_PROGRAM_OK) {
                    fprintf(stderr, "Event MIDI program %s: channel=%u program=%u note=%u velocity=%u "
                            "playback=not-executed\n",
                            mapped == RECVX_SOUND_PROGRAM_INVALID ? "malformed" : "required",
                            channel, channels[channel].program, event.data1, event.data2);
                    if (owns_pack) free(pack);
                    return mapped == RECVX_SOUND_PROGRAM_INVALID ? -2 : -1;
                }
                /* A valid multi-split table may have no range for this key.
                 * SampledResource::load_for_note returns no resource in that case. */
                if (!voice.wave_size) {
                    if (trace)
                        fprintf(stderr, "Event MIDI no split: list=%u program=%u note=%u voice=unallocated\n",
                                list, channels[channel].program, event.data1);
                    continue;
                }
                if (trace) {
                    fprintf(stderr, "Event MIDI program resolved: channel=%u program=%u note=%u velocity=%u "
                            "set=%u sample=%u wave=%u wave_offset=0x%x wave_bytes=%u rate=%u base=%u "
                            "volumes=%u/%u/%u curve=%u adsr=%04x/%04x spu=0x%02x "
                            "selection=not-executed synthesis=required playback=not-executed\n",
                            channel, voice.program_index, event.data1, event.data2, voice.set_index,
                            voice.sample_index, voice.wave_index, voice.wave_offset, voice.wave_size,
                            voice.rate, voice.base_note, voice.program[6], voice.split[16], voice.sample[16],
                            voice.velocity_curve, voice.adsr1, voice.adsr2, voice.spu_attributes);
                }
                RecvxSoundProgramNote note = {0};
                const int selected = recvx_sound_program_note(&voice, event.data1, event.data2, &note);
                if (selected != RECVX_SOUND_PROGRAM_OK) {
                    fprintf(stderr, "Event MIDI note %s: program=%u note=%u velocity=%u\n",
                            selected == RECVX_SOUND_PROGRAM_INVALID ? "malformed" : "required",
                            voice.program_index, event.data1, event.data2);
                    if (owns_pack) free(pack);
                    return selected == RECVX_SOUND_PROGRAM_INVALID ? -2 : -1;
                }
                if (trace) {
                    fprintf(stderr, "Event MIDI note selected: matched=%u velocity=%u crossfade=%u "
                            "base_gain=%u synthesis=required playback=not-executed\n",
                            note.selected, note.velocity, note.crossfade, note.base_gain);
                }
                /* Match the owner's no-allocation path before pitch, slot
                 * and reservation checks. No channel override is consumed. */
                if (!note.selected) {
                    const RecvxSoundChannel before = channels[channel];
                    const int ignored = recvx_sound_note_start(channels + channel, &voice,
                        event.data1, event.data2, NULL, NULL);
                    if (ignored != RECVX_SOUND_PROGRAM_OK ||
                        memcmp(channels + channel, &before, sizeof(before))) {
                        if (owns_pack) free(pack);
                        return -2;
                    }
                    continue;
                }
                RecvxSoundVoiceControls controls = {0};
                if (recvx_sound_voice_controls_begin(channels + channel, &note, &controls)) {
                    if (owns_pack) free(pack);
                    return -2;
                }
                if (trace) {
                    fprintf(stderr, "Event MIDI channel prepared: channel=%u volume=%u expression=%u pan=%d "
                            "gain=%u group_gain=pending synthesis=required playback=not-executed\n",
                            channel, channels[channel].volume, channels[channel].expression,
                            (int)channels[channel].pan, controls.gain);
                    fprintf(stderr, "Event MIDI voice controls: expression_override=%u pan_override=%u "
                            "expression=%u pan=%d gain=%u scope=note-on output=not-executed\n",
                            controls.expression_override, controls.pan_override,
                            controls.expression, (int)controls.pan, controls.gain);
                }
                RecvxSoundPan pan = {0};
                if (recvx_sound_program_pan(&voice, event.data1, controls.pan, &pan)) {
                    if (owns_pack) free(pack);
                    return -2;
                }
                if (trace) {
                    fprintf(stderr, "Event MIDI stereo pan projection: base=%d channel=%d "
                            "left=%u right=%u positive=%u mode=%u "
                            "voice_override=resolved output=not-executed\n",
                            pan.base, (int)controls.pan, pan.left, pan.right,
                            pan.positive, voice.program[12] & 1u);
                }
                const RecvxSoundChannel channel_before = channels[channel];
                RecvxSoundModulationDepth depths = {0};
                const int depth_result = recvx_sound_modulation_depth(&voice, event.data1,
                                                     event.data2, channels + channel, &depths);
                if (trace || depth_result) {
                    fprintf(stderr, "Event MIDI modulation depth: result=%d pitch=%d/%d volume=%d/%d "
                            "channel=%u/%u playback=not-executed\n", depth_result,
                            depths.pitch_positive, depths.pitch_negative, depths.volume_positive,
                            depths.volume_negative, channels[channel].pitch_modulation,
                            channels[channel].amplitude_modulation);
                }
                if (depth_result == RECVX_SOUND_PROGRAM_INVALID) {
                    if (owns_pack) free(pack);
                    return -2;
                }
                RecvxSoundLfo pitch_lfo = {0}, volume_lfo = {0};
                const int pitch_lfo_result = recvx_sound_lfo_begin(&voice, 0, synth_step, NULL, &pitch_lfo);
                const int volume_lfo_result = recvx_sound_lfo_begin(&voice, 1, synth_step, NULL, &volume_lfo);
                if (trace || pitch_lfo_result || volume_lfo_result) {
                    fprintf(stderr, "Event MIDI LFO preparation: flags=0x%02x pitch_result=%d volume_result=%d "
                            "pitch_mode=%u volume_mode=%u outputs=%d/%d step=configured wakeup=unbound playback=not-executed\n",
                            voice.sample[40], pitch_lfo_result, volume_lfo_result,
                            pitch_lfo.mode, volume_lfo.mode, pitch_lfo.output, volume_lfo.output);
                }
                if (pitch_lfo_result == RECVX_SOUND_PROGRAM_INVALID ||
                    volume_lfo_result == RECVX_SOUND_PROGRAM_INVALID) {
                    if (owns_pack) free(pack);
                    return -2;
                }
                RecvxSoundPitchBend bend = {0};
                if (recvx_sound_pitch_bend(&voice, channels + channel, &bend)) {
                    if (owns_pack) free(pack);
                    return -2;
                }
                if (trace) {
                    fprintf(stderr, "Event MIDI pitch bend prepared: override=0x%04x effective=%d "
                            "offset=%d modulation=required output=not-executed\n",
                            bend.captured_override, bend.effective_bend, bend.offset);
                    fprintf(stderr, "Event MIDI bend binding: channel=%u bend=%d e0=host-state "
                            "accepted_voices=0 pitch_write=deferred playback=not-executed\n",
                            channel, channels[channel].pitch_bend);
                }
                RecvxSoundPortamento portamento = {0};
                portamento.flags = 0x0208; /* Ordinary allocation62f0. */
                const int porta_result = recvx_sound_portamento_begin(channels + channel,
                                                      event.data1, &synth_step, &portamento);
                if (trace || porta_result) {
                    fprintf(stderr, "Event MIDI portamento preparation: time=%u key=%u result=%d "
                            "offset=%d active=%u step=configured wakeup=unbound playback=not-executed\n",
                            channels[channel].portamento_time, channels[channel].portamento_key,
                            porta_result, portamento.offset, portamento.flags & 6u);
                }
                if (porta_result == RECVX_SOUND_PROGRAM_INVALID) {
                    if (owns_pack) free(pack);
                    return -2;
                }
                if (!porta_result && !pitch_lfo_result && !pitch_lfo.mode) {
                    /* Ordinary allocation clears Voice38/2c/57 (6328/634c/638c),
                     * LFO init clears output;3a58 starts the pitch cache atINT32_MAX.
                     * Depths cannot contribute when this LFO output is zero.
                     * Runtime context3 initializes0 at010c and copies to Voice59
                     * at639c/63a4; sample-set3 is a count, not this mode.
                     * 63fc sets glide before pending-list33cc invokes36b4;
                     * include that offset in the deferred initial pitch preview. */
                    RecvxSoundPitchInput pitch_input = {0};
                    pitch_input.bend = bend.offset;
                    pitch_input.additive = portamento.offset;
                    if (!depth_result) {
                        pitch_input.depth_positive = depths.pitch_positive;
                        pitch_input.depth_negative = depths.pitch_negative;
                    }
                    RecvxSoundPitchUpdate update = {0};
                    int32_t cache = INT32_MAX;
                    const int prepared = recvx_sound_pitch_prepare(&voice, event.data1,
                                                                    &pitch_input, cache, &update);
                    const int accepted = recvx_sound_pitch_update(&voice, event.data1,
                                                        &pitch_input, &cache, NULL, NULL);
                    if (trace || prepared || accepted != RECVX_SOUND_PROGRAM_REQUIRED) {
                        fprintf(stderr, "Event MIDI initial pitch: prepared=%d register=%u scale=%u "
                                "write=%u cache=%d backend_result=%d scope=deferred-after-portamento playback=not-executed\n",
                                prepared, update.pitch.register_pitch, update.pitch.rate_scale,
                                update.write_required, cache, accepted);
                    }
                    if (prepared == RECVX_SOUND_PROGRAM_INVALID || accepted == RECVX_SOUND_PROGRAM_INVALID) {
                        if (owns_pack) free(pack);
                        return -2;
                    }
                }
                unsigned next_slot = 0;
                if (!depth_result && !pitch_lfo_result && !volume_lfo_result && !porta_result) {
                    RecvxSoundVoiceTick tick = {0};
                    tick.bound = 1; tick.key = event.data1;
                    tick.portamento = portamento;
                    tick.pitch_lfo = pitch_lfo; tick.volume_lfo = volume_lfo;
                    tick.pitch_input.bend = bend.offset;
                    tick.pitch_input.depth_positive = depths.pitch_positive;
                    tick.pitch_input.depth_negative = depths.pitch_negative;
                    tick.volume_input.gain = controls.gain;
                    tick.volume_input.depth_positive = depths.volume_positive;
                    tick.volume_input.depth_negative = depths.volume_negative;
                    tick.pan = pan; tick.pitch_cache = INT32_MAX;
                    tick.left_cache = tick.right_cache = 65535;
                    const RecvxSoundVoiceTick before = tick;
                    /* Inspection has no accepted voice/group/sink binding. Do
                     * not advance an artificial production tick or assume group256. */
                    const int tick_result = recvx_sound_voice_tick(&voice, &tick, NULL, NULL, NULL, NULL);
                    const int unchanged = !memcmp(&tick, &before, sizeof(tick));
                    if (trace || tick_result != RECVX_SOUND_PROGRAM_REQUIRED || !unchanged) {
                        fprintf(stderr, "Event MIDI voice tick binding: result=%d state_unchanged=%s "
                                "group=missing sink=missing tick=not-executed playback=not-executed\n",
                                tick_result, unchanged ? "true" : "false");
                    }
                    if (tick_result != RECVX_SOUND_PROGRAM_REQUIRED || !unchanged) {
                        if (owns_pack) free(pack);
                        return -2;
                    }
                }
                RecvxSoundPendingVoice pending_voice = {0};
                RecvxSoundVoiceInitial initial = {0};
                const int staged = recvx_sound_voice_stage(channels + channel, event.data1,
                                                           event.data2, 0, &synth_step, &pending_voice);
                const RecvxSoundPendingVoice pending_voice_before = pending_voice;
                const RecvxSoundVoiceInitial initial_before = initial;
                const int initialized = staged ? staged : recvx_sound_voice_initial_prepare(&voice,
                    channels + channel, &pending_voice, NULL, NULL, &synth_step, NULL, &initial);
                const int init_unchanged = !memcmp(&pending_voice, &pending_voice_before, sizeof(pending_voice)) &&
                    !memcmp(&initial, &initial_before, sizeof(initial));
                if (trace || staged || initialized != RECVX_SOUND_PROGRAM_REQUIRED || !init_unchanged) {
                    fprintf(stderr, "Event MIDI pending initialization: staged=%d result=%d state_unchanged=%s "
                            "envelope=missing group=missing initialization=not-executed playback=not-executed\n",
                            staged, initialized, init_unchanged ? "true" : "false");
                }
                if (initialized == RECVX_SOUND_PROGRAM_INVALID || !init_unchanged) {
                    if (owns_pack) free(pack);
                    return -2;
                }
                const int slot_result = recvx_sound_voice_pool_peek(&voice_owner.pool, voice.spu_attributes,
                                                                    &next_slot);
                if (slot_result != RECVX_SOUND_PROGRAM_OK) {
                    if (owns_pack) free(pack);
                    return slot_result == RECVX_SOUND_PROGRAM_INVALID ? -2 : -1;
                }
                if (trace) {
                    fprintf(stderr, "Event MIDI slot candidate: core=%u voice=%u free=%u/%u "
                            "flags=0x%02x allocated=false backend=required\n", next_slot / 24,
                            next_slot % 24, voice_owner.pool.free_count[0], voice_owner.pool.free_count[1],
                            voice.spu_attributes);
                }
                unsigned reserved_slot = UINT_MAX;
                const RecvxSoundChannel reserve_channel_before = channels[channel];
                const int reserved = recvx_sound_voice_owner_enqueue(&voice_owner, channel,
                    channels + channel, 0, &voice, event.data1, event.data2, 255, &synth_step,
                    NULL, NULL, &reserved_slot);
                if (trace || reserved != RECVX_SOUND_PROGRAM_REQUIRED || reserved_slot != UINT_MAX) {
                    fprintf(stderr, "Event MIDI voice owner: result=%d free=%u/%u pending=%u/%u active=%u/%u "
                            "reservation=missing playback=not-executed\n", reserved,
                            voice_owner.pool.free_count[0], voice_owner.pool.free_count[1],
                            voice_owner.pending[0].count, voice_owner.pending[1].count,
                            voice_owner.active[0].count, voice_owner.active[1].count);
                    fprintf(stderr, "Event MIDI voice lifecycle: held=%u sustained=%u releasing=%u "
                            "key_off=%06x/%06x endx=unbound envelope=unbound retirement=not-executed\n",
                            voice_owner.channel_order.count, voice_owner.sustained_order.count,
                            voice_owner.release_order.count, voice_owner.key_off[0], voice_owner.key_off[1]);
                }
                const unsigned retirement_before = voice_owner.retirement_enabled;
                const int owner_tick_result = recvx_sound_voice_owner_tick(&voice_owner, NULL, NULL, NULL, NULL);
                if (trace || owner_tick_result != RECVX_SOUND_PROGRAM_REQUIRED ||
                    retirement_before != voice_owner.retirement_enabled) {
                    fprintf(stderr, "Event MIDI owner tick binding: result=%d retirement_gate=%u->%u "
                            "observations=missing sink=missing tick=not-executed playback=not-executed\n",
                            owner_tick_result, retirement_before, voice_owner.retirement_enabled);
                }
                if (owner_tick_result != RECVX_SOUND_PROGRAM_REQUIRED ||
                    retirement_before != voice_owner.retirement_enabled) {
                    if (owns_pack) free(pack);
                    return -2;
                }
                if (reserved != RECVX_SOUND_PROGRAM_REQUIRED || reserved_slot != UINT_MAX ||
                    memcmp(channels + channel, &reserve_channel_before, sizeof(reserve_channel_before)) ||
                    !recvx_sound_voice_owner_valid(&voice_owner)) {
                    if (owns_pack) free(pack);
                    return -2;
                }
                RecvxSoundAdsr adsr = {0};
                if (recvx_sound_program_adsr(&voice, event.data1, &adsr)) {
                    if (owns_pack) free(pack);
                    return -2;
                }
                if (trace) {
                    fprintf(stderr, "Event MIDI ADSR prepared: key=%u raw=%04x/%04x effective=%04x/%04x "
                            "key_follow=resolved envelope=required output=not-executed\n",
                            event.data1, voice.adsr1, voice.adsr2, adsr.adsr1, adsr.adsr2);
                }
                const int accepted = recvx_sound_note_start(channels + channel, &voice,
                    event.data1, event.data2, NULL, NULL);
                if (accepted != RECVX_SOUND_PROGRAM_REQUIRED ||
                    memcmp(channels + channel, &channel_before, sizeof(channel_before))) {
                    if (owns_pack) free(pack);
                    return -2;
                }
                if (trace) {
                    fprintf(stderr, "Event MIDI note acceptance: selected=%u backend=missing result=required "
                            "overrides=%u/%u consumed=false channel_unchanged=true playback=not-executed\n",
                            note.selected,
                            channels[channel].expression_override, channels[channel].pan_override);
                }
            }
        }
    }
    if (result != RECVX_SOUND_SEQUENCE_OK || !cursor.ended) {
        fprintf(stderr, "Event MIDI decode %s: offset=0x%x tick=%u events=%u\n",
                result == RECVX_SOUND_SEQUENCE_INVALID ? "malformed" :
                result == RECVX_SOUND_SEQUENCE_REQUIRED ? "required" : "budget",
                cursor.offset, cursor.tick, events);
        if (owns_pack) free(pack);
        return result == RECVX_SOUND_SEQUENCE_INVALID ? -2 : -1;
    }
    fprintf(stderr, "Event MIDI timeline verified: events=%u end_tick=%u end_us=%llu "
            "synthesizer=required playback=not-executed\n", events, cursor.tick,
            (unsigned long long)(cursor.time_scaled / cursor.resolution));
    RecvxSoundMidiScheduler midi_scheduler = {0};
    unsigned scheduled = 0;
    const uint64_t end_us = cursor.time_scaled / cursor.resolution +
                           (cursor.time_scaled % cursor.resolution != 0);
    int scheduler_result = recvx_sound_midi_scheduler_begin(pack, pack_size, &sequence,
                                                              4167, &midi_scheduler);
    unsigned wakeups = 0;
    while (scheduler_result == RECVX_MIDI_CLOCK_OK && wakeups < 4096 &&
           !midi_scheduler.sequence.cursor.ended) {
        unsigned delivered = 0;
        scheduler_result = recvx_sound_midi_scheduler_wake(&midi_scheduler, 1, 4096,
                                                            scheduler_audit_dispatch,
                                                            &scheduled, &delivered);
        ++wakeups;
    }
    const int scheduler_complete = scheduler_result == RECVX_MIDI_CLOCK_OK &&
        midi_scheduler.sequence.cursor.ended && scheduled == events;
    if (!scheduler_complete) {
        if (scheduler_result == RECVX_MIDI_CLOCK_OK)
            scheduler_result = midi_scheduler.sequence.cursor.ended ?
                RECVX_MIDI_CLOCK_INVALID : RECVX_MIDI_CLOCK_BUDGET;
        fprintf(stderr, "Event MIDI scheduler audit %s: events=%u scheduled=%u wakeups=%u "
                "fixed=%llu end_us=%llu dispatch=inspection-only playback=not-executed\n",
                scheduler_result == RECVX_MIDI_CLOCK_INVALID ? "malformed" :
                scheduler_result == RECVX_MIDI_CLOCK_BUDGET ? "budget-exhausted" : "required",
                events, scheduled, wakeups,
                (unsigned long long)midi_scheduler.midi.elapsed_fixed,
                (unsigned long long)end_us);
        if (owns_pack) free(pack);
        if (scheduler_result == RECVX_MIDI_CLOCK_BUDGET) return MIDI_INSPECTION_BUDGET;
        return scheduler_result == RECVX_MIDI_CLOCK_INVALID ? -2 : -1;
    }
    fprintf(stderr, "Event MIDI scheduler audit: model=ideal-deadline source_quantization=unverified events=%u scheduled=%u scans=%u "
            "fixed=%llu end_us=%llu cursor_committed=true dispatch=inspection-only "
            "synthesis=required playback=not-executed\n",
            events, scheduled, wakeups,
            (unsigned long long)midi_scheduler.midi.elapsed_fixed,
            (unsigned long long)end_us);
    /* Separate inspection reaches EOT without an accepting cleanup sink.
     * It cannot claim voice cleanup, live dispatch or playback completion. */
    RecvxSoundMidiSourceScheduler source_scheduler = {0};
    RecvxSourceAudit audit = {0};
    unsigned source_wakeups = 0;
    int source_result = recvx_sound_midi_source_begin(pack, pack_size, &sequence,
                                                       533376, 256,
                                                       &source_scheduler);
    while (source_result == RECVX_SOUND_SEQUENCE_OK && source_wakeups < 4096 &&
           !source_scheduler.ended) {
        unsigned delivered = 0;
        source_result = recvx_sound_midi_source_wake(&source_scheduler, 1, 4096,
                                                      source_audit_dispatch, NULL,
                                                      &audit, &delivered);
        ++source_wakeups;
    }
    const int cleanup_required = source_result == RECVX_SOUND_SEQUENCE_REQUIRED &&
                                 source_scheduler.cleanup_pending;
    /* Linear preflight sees each record once. Finite loops can dispatch
     * additional events before reaching the very same end marker. */
    const RecvxSoundSequenceCursor *terminal = cleanup_required ?
        &source_scheduler.eot_cursor : &source_scheduler.cursor;
    const int source_complete = (cleanup_required ||
        (source_result == RECVX_SOUND_SEQUENCE_OK && source_scheduler.ended)) &&
        terminal->ended && terminal->offset == cursor.offset &&
        audit.count == source_scheduler.dispatched && audit.forward + 1 == events;
    if (!source_complete) {
        if (source_result == RECVX_SOUND_SEQUENCE_OK)
            source_result = source_scheduler.ended ? RECVX_SOUND_SEQUENCE_INVALID :
                RECVX_SOUND_SEQUENCE_BUDGET;
        fprintf(stderr, "Event MIDI source scheduler %s: events=%u scheduled=%u wakeups=%u "
                "tick=%u residual=%u period=%u parser=source-order playback=not-executed\n",
                source_result == RECVX_SOUND_SEQUENCE_INVALID ? "malformed" :
                source_result == RECVX_SOUND_SEQUENCE_BUDGET ? "budget-exhausted" : "required",
                events, audit.count, source_wakeups, source_scheduler.source_tick,
                source_scheduler.residual, source_scheduler.period);
        if (owns_pack) free(pack);
        if (source_result == RECVX_SOUND_SEQUENCE_BUDGET) return MIDI_INSPECTION_BUDGET;
        return source_result == RECVX_SOUND_SEQUENCE_INVALID ? -2 : -1;
    }
    if (cleanup_required) {
        const RecvxSoundMidiSourceScheduler before_retry = source_scheduler;
        unsigned delivered = 0;
        const int retry = recvx_sound_midi_source_wake(&source_scheduler, 0, 4096,
            source_audit_dispatch, NULL, &audit, &delivered);
        if (retry != RECVX_SOUND_SEQUENCE_REQUIRED || delivered ||
            memcmp(&before_retry, &source_scheduler, sizeof(source_scheduler))) {
            if (owns_pack) free(pack);
            return -2;
        }
    }
    fprintf(stderr, "Event MIDI source audit: model=modmidi-residual quantization=source-integer "
            "events=%u inspected=%u scans=%u completed=%llu tick=%u residual=%u period=%u "
            "channels=0x%04x eot=%s cleanup=%s retry=stable "
            "dispatch=inspection-only wakeup=unbound synthesis=required playback=not-executed\n",
            events, audit.count, source_wakeups, (unsigned long long)source_scheduler.wakeups,
            source_scheduler.source_tick, source_scheduler.residual, source_scheduler.period,
            source_scheduler.used_channels, source_scheduler.ended ? "complete" : "pending",
            cleanup_required ? "required" : "no-used-channels");
    if (owns_pack) free(pack);
    return 0;
}

/* Repeated immutable audits must not replay filesystem reads and hundreds of
 * offline scheduler wakes on Game/Vsync. Production validation still runs. */
static int inspect_event_sequence_cached(RecvxGameSoundContext *context, unsigned list,
    unsigned master, unsigned port)
{
    if (!context || !room_bank.valid || context->room_bank_state != &room_bank ||
        context->disc != room_bank.disc || context->room_sound_key != room_bank.key ||
        room_midi_archive_number(context) != room_bank.archive_number)
        return -1;
    uint16_t group = 0;
    if (recvx_sound_driver_group_value(&driver_groups, port, &group)) return -1;
    for (unsigned i = 0; i < 64; ++i) {
        const RecvxMidiInspectionReceipt *entry = &room_bank.inspections[i];
        if (entry->valid && entry->list == list && entry->master == master &&
            entry->port == port && entry->group == group && entry->cadence == synth_step)
            return entry->result;
    }
    const uint64_t begin_us = recvx_system_sound_time_us();
    const int result = inspect_event_sequence(context, list, master, port);
    const uint64_t elapsed_us = recvx_system_sound_time_us() - begin_us;
    if (elapsed_us >= 4000u || recvx_system_midi_trace_enabled())
        fprintf(stderr,"Event MIDI inspection time: key=%u list=%u port=%u result=%d elapsed_us=%llu "
                "cache=miss scope=before-fifo trace=%d\n",
                room_bank.key, list, port, result, (unsigned long long)elapsed_us,
                recvx_system_midi_trace_enabled());
    if (!result || result == MIDI_INSPECTION_BUDGET) {
        RecvxMidiInspectionReceipt *entry = &room_bank.inspections[room_bank.inspection_next];
        *entry = (RecvxMidiInspectionReceipt){1, list, master, port, group, synth_step, result};
        room_bank.inspection_next = (room_bank.inspection_next + 1u) % 64u;
    }
    return result;
}

/* Each source port retains an independent sampled owner. Prepare new owners
 * privately before caching them; do not advance workers or acknowledge
 * source playback here. Delivery remains serialized by the source queue. */
static int prepare_room_midi_driver(const struct RecvxMidiPort *port,
                                   RecvxMidiHostDriver **output)
{
    if (!room_bank.valid || !synth_timer_bound ||
        !output || !port || port->port < 0 || port->port >= 10)
        return RECVX_SOUND_SEQUENCE_REQUIRED;
    if (room_bank.port_drivers[port->port] &&
        (!room_bank.driver || room_bank.driver_port != (unsigned)port->port)) {
        *output = room_bank.port_drivers[port->port];
        return RECVX_SOUND_SEQUENCE_OK;
    }
    /* Slot2 retirement may consume the first shared playback session while
     * the immutable room bank remains installed. Recreate its native owner
     * only on a concrete subsequent request. */
    if (!room_bank.driver) {
        const int loaded = recvx_midi_driver_load(room_bank.pack, room_bank.size,
            2u, 0u, &room_bank.driver);
        if (loaded) return loaded;
        room_bank.driver_port = UINT_MAX;
    }
    const int prepared = recvx_midi_driver_prepared(room_bank.driver);
    if (prepared && room_bank.driver_port == (unsigned)port->port) {
        *output = room_bank.driver;
        return RECVX_SOUND_SEQUENCE_OK;
    }
    RecvxMidiHostConfig config = {0};
    config.clock = synth_clock;
    config.groups = driver_groups;
    config.interval_us = 4167;
    config.port = (unsigned)port->port;
    config.master = (unsigned)port->volume;
    /* Preparation binds a neutral host owner. Authored spatial controls
     * are applied by the queued Start/CHG pair, after source Play. */
    config.pan = 64;
    config.pitch = 8192;
    RecvxMidiHostDriver *candidate = room_bank.driver;
    if (prepared) {
        candidate = NULL;
        const int loaded = recvx_midi_driver_load(room_bank.pack, room_bank.size,
                                                 2, 0, &candidate);
        if (loaded != RECVX_SOUND_SEQUENCE_OK) return loaded;
    }
    const int result = recvx_midi_driver_prepare(candidate, &config);
    RecvxMidiHostDriverSnapshot after = {0};
    recvx_midi_driver_snapshot(candidate, &after);
    if (result == RECVX_SOUND_SEQUENCE_OK) {
        if (prepared) room_bank.port_drivers[config.port] = candidate;
        else room_bank.driver_port = config.port;
        *output = candidate;
    } else if (prepared) {
        recvx_midi_driver_destroy(candidate);
    }
    fprintf(stderr, "Event MIDI driver prepare: result=%s port=%u prepared=%u->%u "
            "clock_phase=%llu clock_ticks=%llu groups=configured session=per-port "
            "command_consumer=unbound playback=not-executed\n",
            result == RECVX_SOUND_SEQUENCE_OK ? "accepted" :
                (result == RECVX_SOUND_SEQUENCE_INVALID ? "invalid" : "required"),
            config.port, (unsigned)prepared, after.prepared,
            (unsigned long long)config.clock.phase,
            (unsigned long long)config.clock.ticks);
    return result;
}

/* Advance host commands at Vsync; PCM periods use an independent bounded
 * steady-clock owner and accepting DSP/device sink. Source IOP parity is open. */
static void commit_midi_stop_port(struct RecvxMidiPort live[RECVX_MIDI_WORK_COUNT], unsigned short *info,
                                 unsigned port, int request)
{
    const int work = routed_work_index(live, port);
    if (work >= 0) live[work].request = request;
    *info = (unsigned short)(*info & ~(1u << port));
}

static void commit_midi_play_port(struct RecvxMidiPort live[RECVX_MIDI_WORK_COUNT], unsigned short *info,
                                 unsigned port, const struct RecvxMidiPort *staged,
                                 unsigned short staged_info)
{
    /* Start/CHG owns one port. Other ports may receive source control updates
     * while this command waits for worker/device publication. */
    /* Driver completion owns playback metadata, not source controls that may
     * have advanced since start acceptance. */
    const int work = routed_work_index(live, port);
    if (work >= 0) {
        live[work].bank = staged->bank;
        live[work].sequence = staged->sequence;
        live[work].request = staged->request;
    }
    const unsigned bit = 1u << port;
    *info = (unsigned short)((*info & ~bit) | (staged_info & bit));
}

/* Encode against the real ring without popping it. An invalid later request
 * cannot prevent an already checked prefix from reaching its driver. */
static int stage_midi_command(unsigned offset, RecvxMidiDelivery *delivery, RecvxMidiOutputCommand *wire)
{
    const unsigned at = (midi_control_commands.read + offset) % RECVX_MIDI_COMMAND_CAPACITY;
    const RecvxMidiCommand head = midi_control_commands.entries[at];
    const unsigned opcode = head.command >> 24;
    const unsigned index = (head.command >> 16) & 255u;
    if (index >= 10u) return RECVX_SOUND_SEQUENCE_INVALID;
    RecvxMidiHostDriver *driver = midi_driver_for_port(index);
    if (opcode == 0x20) {
        const RecvxMidiStartPair *pair = NULL;
        if (midi_start_pair_at(&midi_control_commands,offset,&pair)) return RECVX_SOUND_SEQUENCE_INVALID;
        /* Command3 may already have reset live controls. Only the accepted
         * resource/session identity belongs to the transport. */
        if (pair->session != enemy_sound_session || pair->driver != driver)
            return RECVX_SOUND_SEQUENCE_REQUIRED;
        if (pair->staged.bank == 1) {
            if (!door_bank || pair->disc != door_bank->disc || pair->archive != UINT_MAX ||
                pair->key != door_bank->number || pair->driver != door_bank->drivers[index])
                return RECVX_SOUND_SEQUENCE_REQUIRED;
        } else {
            const RecvxMidiBankCache *bank = pair->staged.bank == 3 ? &background_bank : &room_bank;
            if (!bank->valid || pair->disc != bank->disc || pair->archive != bank->archive_number ||
                pair->key != bank->key || (pair->staged.bank == 2 &&
                    pair->bank_generation != object_bank_generation)) return RECVX_SOUND_SEQUENCE_REQUIRED;
        }
        if (midi_command_encode(&pair->change,wire->change,sizeof(wire->change),&wire->change_length))
            return RECVX_SOUND_SEQUENCE_INVALID;
        delivery->queued_start_pair = *pair;
    } else if (midi_queue_pair_at(&midi_control_commands,at) || (opcode != 0x21 && opcode != 0x27) ||
        head.command != ((opcode << 24) | (index << 16))) return RECVX_SOUND_SEQUENCE_INVALID;
    if (midi_commands.count || !recvx_midi_driver_prepared(driver)) return RECVX_SOUND_SEQUENCE_REQUIRED;
    if (midi_command_encode(&head,wire->bytes,sizeof(wire->bytes),&wire->length))
        return RECVX_SOUND_SEQUENCE_INVALID;
    wire->driver = driver;
    wire->port = index;
    delivery->driver = driver;
    delivery->source_port = index;
    delivery->valid = 1;
    delivery->stage = opcode == 0x20 ? 1u : (opcode == 0x21 ? 3u : 4u);
    delivery->queued_control = opcode == 0x20 ? 2u : 1u;
    delivery->queued_command = head;
    return RECVX_SOUND_SEQUENCE_OK;
}

static int submit_midi_batch(void)
{
    RecvxMidiOutputCommand wire[RECVX_MIDI_BATCH_CAPACITY] = {0};
    unsigned count = 0, offset = 0;
    while (offset < midi_control_commands.count && count < RECVX_MIDI_BATCH_CAPACITY) {
        RecvxMidiDelivery next = {0};
        const int staged = stage_midi_command(offset,&next,&wire[count]);
        if (staged) {
            if (!count) return staged;
            break; /* Report at the actual head after the accepted prefix. */
        }
        midi_batch[count++] = next;
        offset += next.queued_control;
    }
    if (!count) return RECVX_SOUND_SEQUENCE_INVALID;
    /* The immutable batch owns these routes until collection. The service
     * binds the first driver at the next accepted PCM boundary. */
    const int result = recvx_system_midi_output_submit(wire,count,&effect_bus_state);
    if (result) return result;
    midi_batch_count = count;
    midi_batch_read = 0;
    midi_delivery = midi_batch[0];
    return RECVX_SOUND_SEQUENCE_OK;
}

static int collect_midi_batch(unsigned wait_us)
{
    RecvxMidiHostDriverSnapshot receipts[RECVX_MIDI_BATCH_CAPACITY] = {0};
    unsigned count = 0;
    const int result = recvx_system_midi_output_collect(receipts,
        midi_batch_count - midi_batch_read,&count,wait_us);
    /* A failure on command N preserves results 0..N-1. Never replay those
     * commands, restore stale controls or consume later appends. */
    for (unsigned i=0; i<count; ++i) {
        const unsigned at = midi_control_commands.read;
        const unsigned port = midi_delivery.source_port;
        const unsigned stage = midi_delivery.stage;
        if (!midi_queue_valid(&midi_control_commands) || !midi_control_commands.count ||
            midi_delivery.driver != midi_driver_for_port(port) || receipts[i].phase ||
            memcmp(&midi_control_commands.entries[at],&midi_delivery.queued_command,sizeof(RecvxMidiCommand)))
            return RECVX_SOUND_SEQUENCE_INVALID;
        if (midi_delivery.queued_control == 2u) {
            const RecvxMidiStartPair *pair = NULL;
            if (stage != 1u || midi_start_pair_at(&midi_control_commands,0,&pair) ||
                !midi_start_pair_same(pair,&midi_delivery.queued_start_pair)) return RECVX_SOUND_SEQUENCE_INVALID;
            const uint64_t age = sound_control_vsync_tick - pair->accepted_tick;
            if (age >= 6u || recvx_system_midi_trace_enabled())
                fprintf(stderr, "Event MIDI %sstart receipt: port=%u slot=%u bank=%d key=%u "
                    "sequence=%d object=%d ticks=%llu queue=%u room_generation=%llu bank_generation=%llu "
                    "boundary=source-accept-to-receipt device_playback=unverified\n",
                    age >= 6u ? "delayed " : "", port, pair->source_slot, (int)pair->staged.bank,
                    pair->key, (int)pair->staged.sequence,
                    pair->object, (unsigned long long)age, midi_control_commands.count,
                    (unsigned long long)pair->room_generation, (unsigned long long)pair->bank_generation);
            midi_info = (unsigned short)(midi_info | (1u << port));
        } else {
            if (midi_delivery.queued_control != 1u || (stage != 3u && stage != 4u) ||
                midi_queue_pair_at(&midi_control_commands,at)) return RECVX_SOUND_SEQUENCE_INVALID;
            if (stage == 3u) midi_info = (unsigned short)(midi_info & ~(1u << port));
        }
        for (unsigned j=0; j<midi_delivery.queued_control; ++j) {
            midi_queue_clear_pair_at(&midi_control_commands,midi_control_commands.read);
            midi_control_commands.read = (midi_control_commands.read+1u)%RECVX_MIDI_COMMAND_CAPACITY;
            --midi_control_commands.count;
        }
        fprintf(stderr,"Event MIDI command completion observed: port=%u stage=%u "
            "workers=%llu sample=%llu extra_period=unrequested publication=driver-boundary "
            "source_commit=committed remaining=%u midi_info=0x%04x batch=%u/%u\n",
            port,stage,(unsigned long long)receipts[i].session.workers,
            (unsigned long long)receipts[i].session.sample,midi_control_commands.count,
            midi_info,midi_batch_read+1u,midi_batch_count);
        if (++midi_batch_read < midi_batch_count) midi_delivery = midi_batch[midi_batch_read];
        else {
            midi_delivery.stage = 2;
            midi_batch_count = midi_batch_read = 0;
        }
    }
    return result;
}

int recvx_game_sound_midi_stop_initialized(void)
{
    return ready != 0;
}

RecvxMidiPort *recvx_game_sound_midi_stop_work(SDMIDI handle)
{
    unsigned index = 0;
    if (recvx_midi_port_resolve(ports, handle, &index)) return NULL;
    return &ports[index];
}

int recvx_game_sound_midi_stop_submit(RecvxMidiPort *port)
{
    if (!ready) return -1;
    unsigned work_index = 0;
    if (recvx_midi_port_resolve(ports, port, &work_index)) return -2;
    if (!midi_queue_valid(&midi_control_commands)) return -2;
    /* Accepted Starts and this Stop share one FIFO; worker backpressure
     * cannot require re-admission or turn source order into a failure. */
    const unsigned index = (unsigned)ports[work_index].port;
    if (index >= 10) return -1;
    RecvxMidiHostDriver *driver = midi_driver_for_port(index);
    const unsigned selected_delivery_pending=midi_delivery.valid && midi_delivery.stage!=2 &&
        midi_delivery.source_port==index;
    const unsigned queued_start=midi_queued_port_mask(&midi_control_commands,1u)&(1u<<index);
    const int source_idle=!(midi_info&(1u<<index)) && !queued_start && !selected_delivery_pending &&
        port->request==255 && !port->sequence_started && !port->sequence_cursor;
    if (driver) {
        const int borrowed=recvx_system_midi_output_borrowed(driver,index);
        if (borrowed<0) return -1;
        if (source_idle && !borrowed) {
            RecvxMidiHostDriverSnapshot state={0};
            if (recvx_midi_driver_snapshot(driver,&state)) return -1;
            if (!state.phase && (!state.prepared || state.session.selected) &&
                !state.session.pending && !state.session.active && !state.session.releasing) return 0;
        }
        if (!recvx_midi_driver_prepared(driver)) return -1;
        RecvxMidiCommand stop = {0};
        stop.command = 0x21000000u | (index << 16);
        RecvxMidiCommandQueue next = midi_control_commands;
        const int result = midi_command_push(&next, &stop);
        if (result) return result;
        const int output = recvx_system_midi_output_drain(driver, index, &effect_bus_state);
        if (output != RECVX_SOUND_SEQUENCE_OK && output != RECVX_MIDI_DRIVER_WAITING)
            return output == RECVX_SOUND_SEQUENCE_INVALID ? -2 : -1;
        midi_control_commands = next;
        fprintf(stderr, "Event MIDI stop FIFO owned: work=%u port=%u count=%u "
            "driver_command=pending source_commit=deferred\n", work_index, index, next.count);
        return 0;
    }
    /* Registration is not playback. An unopened idle port has nothing to
     * release; another port's delivery (including its retained completion)
     * cannot make this idempotent Stop require a backend. */
    if (!source_idle) return -1;
    fprintf(stderr, "Event SE stop: work=%u midi=%u idle=true playback=none "
        "other_delivery_valid=%u other_delivery_port=%u delivery_stage=%u\n",
        work_index, index, midi_delivery.valid, midi_delivery.source_port, midi_delivery.stage);
    return 0;
}

static int game_sound_stop_midi(unsigned midi_slot)
{
    if (midi_slot >= 8u) return -2;
    return recvx_source_midi_stop(midi_slot);
}

/* Full manager crossings: no all-slot preflight, copy, or rollback. Count
 * -1 is a legitimate terminal source prefix before these lower calls. */
int recvx_game_sound_source_control_stop(unsigned slot)
{
    return game_sound_stop_midi(slot);
}

int recvx_game_sound_source_control_volume(unsigned slot,float volume)
{
    if (slot>=8u) return -2;
    if (!MidiInfo[slot].Flag) return 0;
    const int work=slot_work_index(slot);
    if (!ready || work<0) return -1;
    const float consumed=MidiInfo[slot].FadeFunc==2 ? MidiInfo[slot].Volume : volume;
    int converted;
    if (recvx_system_sound_source_float_int(consumed,&converted)) return -2;
    const int previous=ports[work].volume;
    SetVolumeMidiEx(slot,volume,0,1);
    if (ports[work].volume!=previous) midi_control_dirty |= 1u<<(unsigned)ports[work].port;
    return 0;
}

int recvx_game_sound_source_control_pan(unsigned slot,float pan)
{
    if (slot>=8u) return -2;
    SDS_INFO *owner=&MidiInfo[slot];
    if (!owner->Flag || (!owner->PanFunc && owner->FadeFunc==2)) return 0;
    const int work=slot_work_index(slot);
    if (!ready || work<0) return -1;
    const int previous=ports[work].pan;
    const int result=recvx_source_midi_pan_set(owner,&ports[work],pan,0);
    if (ports[work].pan!=previous) midi_control_dirty |= 1u<<(unsigned)ports[work].port;
    return result;
}

int recvx_game_sound_object_stop(unsigned slot)
{
    static const unsigned source_slots[3] = {3, 4, 5}; /* sdfunc.c DefObj */
    if (slot >= 3) return -2;
    object_current_slot=(int)slot;
    const int result=game_sound_stop_midi(source_slots[slot]);
    return result ? recvx_game_sound_object_required("stop",result) : 0;
}

int recvx_game_sound_release_object(void *context, uint8_t number)
{
    RecvxGameSoundContext *sound = context;
    if (sound) {
        if (object_sound_failure.active) return object_sound_failure.result;
        object_sound_context=sound; object_current=number; object_current_slot=-1;
        object_source_active=object_event_prefix=object_session_prefix=1u;
        sound->source_sound_prefix=1u;
    }
    int admission=0;
    if (!ready || (sound && sound->source_sound_failed)) admission=-1;
    else if (number >= 16 || MaxObjectReqList < 0 || MaxObjectReqList > 16 ||
        MaxSlotObjectSe < 0 || MaxSlotObjectSe > 3) admission=-2;
    else for (int i=0;i<MaxObjectReqList;++i) if (ObjectReqList[i]>=16) { admission=-2; break; }
    if (admission) {
        const int retained=recvx_game_sound_object_required("event-retirement-admission",admission);
        object_source_active=0u;
        return retained;
    }
    const int result = recvx_source_free_object_se(number);
    if (result && sound) recvx_game_sound_object_required("event-retirement",result);
    object_source_active=0u;
    fprintf(stderr, "Object sound retirement: object=%u result=%d requests=%d owner=FreeObjectSe partial_writes=retained\n",
        (unsigned)number, result, MaxObjectReqList);
    return result;
}

int recvx_game_sound_stop_event(void *context,uint8_t slot)
{
    static const unsigned slot_def[5]={7,6,5,4,3};
    (void)context;
    if(!ready) return -1;
    if(slot>MaxSlotEventSe) return 0;
    if(slot>=5u) return -2;
    return game_sound_stop_midi(slot_def[slot]);
}

int recvx_game_sound_background_se_on(void *context,uint8_t slot,uint16_t number,uint16_t rate)
{
    const int refused=recvx_system_sound_control_status();
    if (refused) return refused;
    if (!ready) return -1;
    if (slot >= 2u) return -2;
    return recvx_source_background(context,slot,number,(short)rate);
}

int recvx_game_sound_background_se_off(void *context,uint8_t slot,uint16_t rate)
{
    const int refused=recvx_system_sound_control_status();
    if (refused) return refused;
    (void)context;
    if(!ready) return -1;
    if(slot>=2u) return -2; /* CurrentBgSeNo has two source slots. */
    if(rate) {
        if(!MidiInfo[slot].Flag || slot_work_index(slot)<0 || !midi_control_valid(&MidiInfo[slot])) return -1;
        RequestMidiFadeFunction(slot,2,rate);
    } else {
        const int result=game_sound_stop_midi(slot);
        if(result) return result;
    }
    CurrentBgSeNo[slot]=-1;
    return 0;
}

extern const uint8_t RecvxThreeDVolTbl[511], RecvxPanTbl360[72], RecvxPanTbl360Vol[72];

static int game_sound_spatial_position(const float camera[3], int32_t camera_angle,
    const float position[3], int room_fx_level, int mode,
    int8_t *pan, int8_t *volume, float *distance, int *degrees)
{
    if (!camera || !position || !pan || !volume || !distance || pan == volume)
        return -2;
    float delta[3];
    for (unsigned axis = 0; axis < 3; ++axis) {
        if (!isfinite(camera[axis]) || !isfinite(position[axis])) return -2;
        delta[axis] = camera[axis] - position[axis];
    }
    const float length = sqrtf(delta[0]*delta[0] + delta[1]*delta[1] + delta[2]*delta[2]);
    if (!isfinite(length) || length >= 2147483648.0f) return -2;
    const int offset = (int)(10430.381f * atan2f(delta[0], delta[2]));
    const uint16_t angle = (uint16_t)((uint32_t)camera_angle + (uint32_t)offset);
    int8_t staged_pan, staged_volume;
    const int result = recvx_game_sound_spatial_lookup((int)length, angle,
        (const int8_t *)RecvxThreeDVolTbl, (const int8_t *)RecvxPanTbl360,
        (const int8_t *)RecvxPanTbl360Vol, room_fx_level, mode,
        &staged_pan, &staged_volume);
    if (result) return result;
    *pan = staged_pan;
    *volume = staged_volume;
    *distance = length;
    if (degrees) *degrees = (int)(0.005493164f * (float)angle);
    return 0;
}

int recvx_game_sound_spatial_position(const float camera[3], int32_t camera_angle,
    const float position[3], int room_fx_level, int mode,
    int8_t *pan, int8_t *volume, float *distance)
{
    return game_sound_spatial_position(camera,camera_angle,position,room_fx_level,
        mode,pan,volume,distance,NULL);
}

int recvx_game_sound_footstep_spatial(RecvxGameSoundContext *sound,const float position[3],
    char *pan,char *volume,float *distance)
{
    int8_t prepared_pan,prepared_volume; int degrees;
    const int result=game_sound_spatial_position(sound->camera_position,sound->camera_angle,
        position,CurrentRoomFxLevel,0,&prepared_pan,&prepared_volume,distance,&degrees);
    if(result)return result;
    *pan=(char)prepared_pan; *volume=(char)prepared_volume;
    sound->spatial_angle=degrees;
    return 0;
}

int recvx_game_sound_footstep_rand(RecvxGameSoundContext *sound)
{
    *sound->random_state=*sound->random_state*1103515245u+12345u;
    return (int)(*sound->random_state&0x7fffffffu);
}

int recvx_game_sound_footstep_submit(RecvxGameSoundContext *sound,SND_REQ *request)
{
    if(!sound || request!=&RequestInfo || request->SlotNo>=20u)return -2;
    /* Flag0 preserves the previous BankNo. PlaySe ignores it for ListNo=-1;
     * still execute ExPlaySe and its registered-slot/control semantics. */
    if(request->ListNo!=-1 && request->BankNo!=2)return -1;
    return recvx_source_ex_play_se(request);
}

int recvx_game_sound_play_footstep(void *context,unsigned type,unsigned floor,
    unsigned actor,unsigned enabled,const float position[3])
{
    RecvxGameSoundContext *sound=context;
    const int alias_control = type == 0x9eu && !enabled && !actor;
    if((type>3u && !alias_control) || actor>=3u || enabled>1u || floor>65535u ||
        (enabled && type<2u && floor>=5u) || !position)return -2;
    if(!ready || !sound || !sound->camera_valid || sound->source_sound_failed)return -1;
    if(sound->footstep_switch[actor]<0 || sound->footstep_switch[actor]>1)return -2;
    if(enabled && type<2u && !sound->random_state)return -1;
    /* Source execution cannot WAIT after slot/RNG writes. Device/resource
     * refusal retains them and prevents the next tick from replaying them. */
    sound->source_sound_prefix=1u;
    const int result=recvx_source_player_footstep(sound,(int)floor,(int)type,
        (int)enabled,(int)actor,position);
    if(result)sound->source_sound_failed=1u;
    fprintf(stderr,"Original footstep delivery: type=%u floor=%u actor=%u enabled=%u "
        "result=%d slot=%u switch=%d source_prefix=live replay=%s\n",
        type,floor,actor,enabled,result,RequestInfo.SlotNo,sound->footstep_switch[actor],
        result?"refused":"ready");
    return result;
}

int recvx_game_sound_spatial_lookup(int distance_index, uint16_t angle,
    const int8_t distance_table[511], const int8_t pan_table[72],
    const int8_t pan_volume_table[72], int room_fx_level, int mode,
    int8_t *pan, int8_t *volume)
{
    if (!distance_table || !pan_table || !pan_volume_table || !pan || !volume ||
        pan == volume || room_fx_level < -128 || room_fx_level > 127)
        return -2;
    /* ELF sltiu tests <511 before the signed-negative branch: negative input
     * therefore selects509 too. Preserve this order rather than source intent. */
    const unsigned distance = (uint32_t)distance_index >= 511u ? 509u :
        (unsigned)distance_index;
    const unsigned index = (unsigned)((0.005493164f * (float)angle) / 5.0f);
    if (index >= 72u) return -2;
    const int8_t staged_pan = pan_table[index];
    const int8_t summed = (int8_t)(uint8_t)(distance_table[distance] + pan_volume_table[index]);
    const int8_t staged_volume = (int8_t)(uint8_t)(summed -
        (mode == 0 ? room_fx_level / 12 : 0));
    *pan = staged_pan;
    *volume = staged_volume;
    return 0;
}

int recvx_game_sound_prepare_footstep(unsigned type, unsigned floor, unsigned actor,
    int previous_switch, uint32_t random_sample, unsigned slot_flags, int room_volume,
    SND_REQ *request, int *next_switch)
{
    if (!request || !next_switch || type > 3u || actor >= 3u ||
        previous_switch < 0 || previous_switch > 1 ||
        (type < 2u && floor >= 5u) || floor > (type==3u?65535u:127u) || random_sample > 0x7fffffffu ||
        room_volume < -128 || room_volume > 127)
        return -2;
    SND_REQ staged = *request;
    int switches[3]={0};switches[actor]=previous_switch;
    recvx_source_footstep_request((int)floor,(int)type,1,(int)actor,switches,
        random_sample,slot_flags,room_volume,&staged);
    *request = staged;
    *next_switch = switches[actor];
    return 0;
}

int recvx_game_sound_prepare_spatial_footstep(const float camera[3], int32_t camera_angle,
    const float position[3], uint32_t game_flags, unsigned type, unsigned floor,
    unsigned actor, int previous_switch, uint32_t random_sample, unsigned slot_flags,
    int room_volume, int room_fx_level, SND_REQ *request, int *next_switch)
{
    if (!request || !next_switch) return -2;
    SND_REQ staged = *request;
    int8_t pan, volume;
    float distance;
    int result = recvx_game_sound_spatial_position(camera, camera_angle, position,
        room_fx_level, 0, &pan, &volume, &distance);
    if (result) return result;
    staged.Pan = pan;
    staged.Volume = volume;
    if (game_flags & 0x01000000u) {
        staged.Pan = staged.Volume = 0;
        staged.PanDelayTime = staged.VolumeDelayTime = 0;
    }
    int selected_switch;
    result = recvx_game_sound_prepare_footstep(type, floor, actor, previous_switch,
        random_sample, slot_flags, room_volume, &staged, &selected_switch);
    if (result) return result;
    *request = staged;
    *next_switch = selected_switch;
    return 0;
}

int recvx_game_sound_prepare_weapon(const float camera[3],int32_t camera_angle,
    const float position[3],uint32_t game_flags,unsigned number,unsigned alternate,
    int previous_switch,unsigned slot_flags,int room_volume,int room_fx_level,
    SND_REQ *request,int *next_switch)
{
    if(!request || !next_switch || number>65535u || alternate>1u || previous_switch<0 ||
        previous_switch>1 || room_volume < -128 || room_volume>127)return -2;
    SND_REQ staged={0};int8_t pan,volume;float distance;
    if(recvx_game_sound_spatial_position(camera,camera_angle,position,room_fx_level,1,
        &pan,&volume,&distance))return -2;
    staged.SlotNo=(uint8_t)(alternate?19u:8u+(unsigned)previous_switch);
    staged.BankNo=1;staged.ListNo=(char)(number&255u);
    staged.Pan=pan;staged.Volume=volume;staged.FxInput=-1;
    staged.PanDelayTime=(slot_flags&4u)?-2:0;
    staged.VolumeDelayTime=(slot_flags&2u)?-2:0;staged.PitchDelayTime=-2;
    if(game_flags&0x1000000u){staged.Pan=staged.Volume=0;staged.PanDelayTime=staged.VolumeDelayTime=0;}
    if(!(slot_flags&2u))staged.Volume=(char)(uint8_t)(staged.Volume+room_volume);
    *request=staged;*next_switch=alternate?previous_switch:!previous_switch;return 0;
}
int recvx_game_sound_play_casing(void *context,unsigned number,const float position[3])
{
    RecvxGameSoundContext *sound=context;
    if(!sound || !position || number>65535u)return -2;
    if(!ready || !sound->camera_valid)return -1;
    const unsigned flags=GsSlotInfoSe[10];
    const int result=recvx_game_sound_source_setup(sound,10,
        (int)((number & 255u) | 0x100u),position,flags);
    if(result)return result;
    RequestInfo.Volume=(char)(uint8_t)(RequestInfo.Volume-CurrentRoomFxLevel/12);
    if(!(flags&2u))
        RequestInfo.Volume=(char)(uint8_t)(RequestInfo.Volume+Room_SoundEnv.VolCartridgeSe);
    return recvx_source_ex_play_se(&RequestInfo);
}
int recvx_game_sound_source_setup(RecvxGameSoundContext *sound,int slot,int number,
    const float position[3],unsigned flags)
{
    float distance;
    /* SetupSeGenericParm always uses spatial mode0, including weapon audio.
     * Its ignored screen-return value is outside this checked host seam. */
    const int result=recvx_game_sound_footstep_spatial(sound,position,
        &RequestInfo.Pan,&RequestInfo.Volume,&distance);
    if(result)return result;
    RequestInfo.SlotNo=(unsigned)slot;
    RequestInfo.ListNo=(char)(uint8_t)number;
    RequestInfo.BankNo=(char)((number/256)&0xf);
    RequestInfo.Priority=0;
    RequestInfo.VolumeDelayTime=(flags&2u)?-2:0;
    RequestInfo.PanDelayTime=(flags&4u)?-2:0;
    RequestInfo.Pitch=0;
    RequestInfo.PitchDelayTime=-1;
    RequestInfo.FxInput=-1;
    RequestInfo.FxLevel=0;
    return 0;
}

int recvx_game_sound_weapon_setup(RecvxGameSoundContext *sound,int slot,int number,
    const float position[3],unsigned flags)
{
    return recvx_game_sound_source_setup(sound,slot,number,position,flags);
}

static int game_sound_source_shot_submit(SND_REQ *request)
{
    return recvx_source_ex_play_se(request);
}

int recvx_game_sound_weapon_submit(RecvxGameSoundContext *sound,SND_REQ *request)
{
    if(!sound || request!=&RequestInfo ||
        (request->SlotNo!=8u && request->SlotNo!=9u && request->SlotNo!=19u))return -2;
    if(request->BankNo!=1)return -1;
    return game_sound_source_shot_submit(request);
}

int recvx_game_sound_voice_submit(RecvxGameSoundContext *sound,SND_REQ *request)
{
    if(!sound || request!=&RequestInfo || request->SlotNo!=7u)return -2;
    if(request->BankNo!=2 && request->BankNo!=4)return -1;
    return game_sound_source_shot_submit(request);
}

int recvx_game_sound_play_weapon_source(void *context,unsigned number,unsigned alternate,
    unsigned request_flag,const float position[3])
{
    RecvxGameSoundContext *sound=context;
    if(!sound || !position || number>65535u || alternate>1u || request_flag>2u)return -2;
    if(sound->source_sound_failed)return -1;
    if(request_flag==2u) {
        /* Original authored gate: no request, slot switch or backend work. */
        return recvx_source_player_weapon(sound,position,(int)number,(int)alternate,request_flag);
    }
    if(!ready || !sound->camera_valid)return -1;
    if(sound->weapon_switch<0 || sound->weapon_switch>1)return -2;
    sound->source_sound_prefix=1u;
    const int result=recvx_source_player_weapon(sound,position,(int)number,(int)alternate,request_flag);
    if(result)sound->source_sound_failed=1u;
    fprintf(stderr,"Original weapon sound delivery: number=%u alternate=%u request=%u "
        "result=%d slot=%u switch=%d source_prefix=live replay=%s\n",
        number,alternate,request_flag,result,RequestInfo.SlotNo,sound->weapon_switch,
        result?"refused":"ready");
    return result;
}

int recvx_game_sound_play_weapon(void *context,unsigned number,unsigned alternate,const float position[3])
{
    if(!position)return -2;
    float positions[1][3];memcpy(positions[0],position,sizeof(positions[0]));
    return recvx_game_sound_play_weapon_batch(context,&number,&alternate,positions,1);
}
int recvx_game_sound_play_weapon_batch(void *context,const unsigned *numbers,
    const unsigned *alternates,const float (*positions)[3],unsigned count)
{
    RecvxGameSoundContext *sound=context;
    if(!sound || !numbers || !alternates || !positions || !count || count>2)return -2;
    RecvxShotSubmission submissions[2]={0};int prepared_switch=sound->weapon_switch;
    for(unsigned i=0;i<count;++i) {
    const unsigned number=numbers[i],alternate=alternates[i];const float *position=positions[i];
    if(!sound || !position || number>65535u || alternate>1u || sound->weapon_switch<0 || sound->weapon_switch>1)return -2;
    if(!ready || !sound->camera_valid)return -1;
    const unsigned slot=alternate?19u:8u+(unsigned)prepared_switch;
    const unsigned program=number&255u;
    if(recvx_system_sound_prepare_shot(1u,program))return -1;
    SND_REQ request;int next_switch;
    const int result=recvx_game_sound_prepare_weapon(sound->camera_position,sound->camera_angle,
        position,sound->game_flags,number,alternate,prepared_switch,GsSlotInfoSe[slot],
        Room_SoundEnv.VolWeaponSe,CurrentRoomFxLevel,&request,&next_switch);
    if(result)return result;
    const RecvxShotControls previous={64,127,8192};RecvxShotControls controls;
    if(recvx_system_sound_resolve_shot_controls(&request,&previous,0,&controls))return -1;
    submissions[i]=(RecvxShotSubmission){1u,program,slot,controls.pan,controls.volume,controls.pitch};
    prepared_switch=next_switch;
    }
    if(recvx_system_sound_play_shot_batch(submissions,count))return -1;
    sound->weapon_switch=prepared_switch;
    for(unsigned i=0;i<count;++i) {
    const unsigned number=numbers[i];const float *position=positions[i];
    const RecvxShotSubmission *request=&submissions[i];
    fprintf(stderr,"Player weapon SHOT accepted: number=%u bank=1 program=%u slot=%u pan=%u volume=%u pitch=%u "
        "position=%.6f,%.6f,%.6f source_commit=device-accepted lifecycle=bounded-one-shot parity=pending\n",
        number,request->program,request->slot,request->pan,request->volume,request->pitch,position[0],position[1],position[2]);
    }
    return 0;
}

/* Complete source Play authors the live CPU prefix before host services.
 * The common cold-session receipt retains every later refusal. */
static int midi_play_refuse_route(unsigned slot,unsigned service,unsigned route,int result)
{
    const int refused=recvx_system_sound_control_status();
    if (refused) return refused;
    RecvxSoundControlFailure failure = {0};
    failure.phase = 6; failure.lane = 0; failure.slot = slot;
    failure.route = route; failure.service = service;
    const char *source = recvx_source_midi_play_hash(1,0);
    const char *adapted = recvx_source_midi_play_hash(1,1);
    if (source) memcpy(failure.source_sha256,source,65);
    if (adapted) memcpy(failure.adapted_sha256,adapted,65);
    fprintf(stderr,"MIDI Play REQUIRED: boundary=MIDI-PLAY-SOURCE-OWNER-01 slot=%u "
        "service=%u result=%d source_prefix=retained replay=refused\n",slot,service,result);
    return sound_control_refuse(&failure,result == -2 ? -2 : -1);
}

static int midi_play_refuse(unsigned slot,unsigned service,int result)
{
    return midi_play_refuse_route(slot,service,UINT_MAX,result);
}

static int midi_play_object_refuse(const char *phase,unsigned slot,int result)
{
    return recvx_game_sound_object_required(phase,midi_play_refuse(slot,1,result));
}

/* This read-only owner gate preserves the existing foreign object boundary.
 * A malformed transport is diagnosed after the source CPU tail, never guessed. */
static int midi_play_foreign_owner(unsigned slot,unsigned route)
{
    if (slot < 3u || slot > 5u || route >= 10u) return 0;
    unsigned active = 0;
    if (!midi_transport_active(&active) && object_slot_receipt[slot-3u].valid &&
        (active & (1u << route))) return -1;
    if (!midi_queue_valid(&midi_control_commands)) return 0;
    for (unsigned i=0;i<midi_control_commands.count;++i) {
        const unsigned at=(midi_control_commands.read+i)%RECVX_MIDI_COMMAND_CAPACITY;
        if (midi_start_pairs[at].valid && midi_start_pairs[at].object >= 0 &&
            (unsigned)midi_start_pairs[at].staged.port == route) return -1;
    }
    return 0;
}

static int begin_midi_play(unsigned slot,int work_index,char bank,char list,char priority,
                           int object,RecvxGameSoundContext *inspection_context)
{
    const int refused = recvx_system_sound_control_status();
    if (refused) return refused;
    if (slot >= 8u || work_index < 0 || work_index >= RECVX_MIDI_WORK_COUNT ||
        MidiHandle[slot] != &ports[work_index]) return midi_play_refuse(slot,0,-2);
    RecvxMidiPort *port = &ports[work_index];
    if (!MidiInfo[slot].Flag || list == -1)
        return recvx_source_midi_play(slot,bank,list,priority,&MidiInfo[slot],port,ready,0);
    if (!port->active || port->port < 0 || port->port >= 10 ||
        bank < 1 || bank > 3 || list < 0) return midi_play_refuse(slot,0,-2);
    const int previous_route = port->port;
    const unsigned before_count = midi_control_commands.count;
    const unsigned first_index = midi_control_commands.write;
    /* If replay is malformed, retain the checked failure but still execute the
     * source tail using only known sampled activity. No new Start is admitted. */
    unsigned active = midi_info & 0x3ffu;
    const int activity_result = midi_transport_active(&active);
    const int source_result = recvx_source_midi_play(slot,bank,list,priority,
        &MidiInfo[slot],port,ready,active);
    /* Native cursor metadata describes the newly authored req1, including a
     * failed old Stop. It is not copied back by a later worker completion. */
    if (port->request == 1) port->sequence_cursor = port->sequence_started = 0;
    if (source_result) {
        fprintf(stderr,"MIDI Play old Stop refused: previous_route=%d current_route=%d req=%d source_tail=retained\n",
            previous_route,port->port,port->request);
        return midi_play_refuse_route(slot,1,(unsigned)previous_route,source_result);
    }
    if (activity_result) return midi_play_refuse(slot,2,activity_result);
    if (!ready || midi_commands.count) return midi_play_refuse(slot,3,-1);
    if (!midi_queue_valid(&midi_control_commands) || port->port < 0 || port->port >= 10 ||
        port->bank < 1 || port->bank > 3 || port->sequence < 0 || port->sequence > 127 ||
        !port->active || port->request != 1 || port->volume_timer ||
        port->volume < 0 || port->volume > 127 || port->pan < 0 || port->pan > 127 ||
        port->pitch < 0 || port->pitch > 16383) return midi_play_refuse(slot,3,-2);
    /* The complete lower has already submitted the sole old-route Stop. */
    if (midi_control_commands.count > RECVX_MIDI_COMMAND_CAPACITY - 2u)
        return midi_play_refuse(slot,3,-1);
    const unsigned route = (unsigned)port->port;
    if (inspection_context) {
        /* Preserve the Event-only cached inspection, after actual source
         * writes. Missing offline services do not block the real driver. */
        const int inspection=inspect_event_sequence_cached(inspection_context,
            (unsigned)port->sequence,(unsigned)port->volume,route);
        /* The inspection wrapper has already translated the sequence enums
         * into host results. An incomplete offline audit is not a driver receipt. */
        if (inspection == -2) {
            fprintf(stderr,"Event MIDI inspection invalid: key=%u list=%d port=%u slot=%u before_fifo=1\n",
                    inspection_context->room_sound_key, port->sequence, route, slot);
            return midi_play_refuse_route(slot,4,route,-2);
        }
        if (inspection == -1 || inspection == MIDI_INSPECTION_BUDGET)
            fprintf(stderr,"Event MIDI inspection incomplete: list=%d result=%s production_driver=pending\n",
                    port->sequence, inspection == MIDI_INSPECTION_BUDGET ? "budget-exhausted" : "required");
    }
    RecvxMidiHostDriver *delivery_driver = NULL;
    if (port->bank == 1) {
        if (!door_bank) return midi_play_refuse(slot,4,-1);
        delivery_driver = door_bank->drivers[route];
    } else if (port->bank == 2) {
        const int prepared = prepare_room_midi_driver(port,&delivery_driver);
        if (prepared) return midi_play_refuse(slot,4,prepared == RECVX_SOUND_SEQUENCE_INVALID ? -2 : -1);
    } else {
        if (!background_bank.valid) return midi_play_refuse(slot,4,-1);
        delivery_driver = background_bank.driver_port == route ?
            background_bank.driver : background_bank.port_drivers[route];
        if (!delivery_driver) {
            /* First playback prepares the committed download session itself;
             * further simultaneous routes keep their own playback state. */
            const int shared = background_bank.driver && background_bank.driver_port == UINT_MAX;
            delivery_driver = shared ? background_bank.driver : NULL;
            int result = shared ? 0 : recvx_midi_driver_load(background_bank.pack,background_bank.size,3,
                (unsigned)port->sequence,&delivery_driver);
            if (result) return midi_play_refuse(slot,4,result == RECVX_SOUND_SEQUENCE_INVALID ? -2 : -1);
            RecvxMidiHostConfig config = {0};
            config.clock=synth_clock; config.groups=driver_groups; config.interval_us=4167;
            config.port=route; config.master=(unsigned)port->volume; config.pan=64; config.pitch=8192;
            result=recvx_midi_driver_prepare(delivery_driver,&config);
            if (result) {
                if (!shared) recvx_midi_driver_destroy(delivery_driver);
                return midi_play_refuse(slot,4,result == RECVX_SOUND_SEQUENCE_INVALID ? -2 : -1);
            }
            if (shared) background_bank.driver_port=route;
            else background_bank.port_drivers[route]=delivery_driver;
        }
    }
    if (!delivery_driver || delivery_driver != midi_driver_for_port(route)) return midi_play_refuse(slot,4,-1);
    if (!recvx_midi_driver_prepared(delivery_driver)) return midi_play_refuse(slot,4,-1);
    if (object >= 0) {
        RecvxMidiHostDriverSnapshot state = {0};
        if (recvx_midi_driver_snapshot(delivery_driver,&state) ||
            recvx_system_midi_output_borrowed(delivery_driver,route) < 0 ||
            state.phase || state.session.pending || state.session.active || state.session.releasing)
            return midi_play_refuse(slot,4,-1);
    }
    const int record = recvx_midi_driver_validate_record(delivery_driver,
        (unsigned)port->bank,(unsigned)port->sequence);
    if (record) return midi_play_refuse(slot,4,record == RECVX_SOUND_SEQUENCE_INVALID ? -2 : -1);
    RecvxMidiStartPair pair = {0};
    pair.valid=1u; pair.source_slot=slot; pair.source_work=(unsigned)work_index; pair.object=object;
    pair.session=enemy_sound_session; pair.bank_generation=object_bank_generation;
    pair.room_generation=object >= 0 ? object_sound_context->occlusion_generation : object_room_generation;
    pair.driver=delivery_driver;
    if (port->bank == 1) {
        pair.disc=door_bank->disc; pair.archive=UINT_MAX; pair.key=door_bank->number;
    } else {
        const RecvxMidiBankCache *resource = port->bank == 3 ? &background_bank : &room_bank;
        if (!resource->valid) return midi_play_refuse(slot,4,-1);
        pair.disc=resource->disc; pair.archive=resource->archive_number; pair.key=resource->key;
    }
    const int output = recvx_system_midi_output_prepare(route,&effect_bus_state);
    if (output) return midi_play_refuse(slot,5,output == RECVX_SOUND_SEQUENCE_INVALID ? -2 : -1);
    RecvxMidiCommandQueue next = midi_control_commands;
    pair.ring_index=next.write;
    pair.accepted_tick=sound_control_vsync_tick;
    pair.staged=*port; pair.staged.request=255;
    pair.request=midi_bgm_request(route,(unsigned)port->bank,(unsigned)port->volume,(unsigned)port->sequence);
    pair.change=midi_bgm_change(route,port->volume,port->pan,port->pitch);
    int accepted=midi_command_push(&next,&pair.request);
    if (!accepted) accepted=midi_command_push(&next,&pair.change);
    if (accepted) return midi_play_refuse(slot,3,accepted);
    /* No fallible work after publication. Source route/bank/list/controls were
     * authored before host services; only req1 retirement belongs to this server. */
    midi_control_commands=next;
    midi_start_pairs[pair.ring_index]=pair;
    const unsigned typing=slot == 2u && port->bank == 2;
    for (unsigned i=0;i<next.count-before_count;++i)
        midi_typing_commands[(first_index+i)%RECVX_MIDI_COMMAND_CAPACITY]=(unsigned char)typing;
    port->request=255;
    if (slot >= 3u && slot <= 5u) {
        const unsigned source_slot=slot-3u;
        object_slot_receipt[source_slot].valid=object >= 0;
        if (object >= 0) {
            object_slot_receipt[source_slot].object=object;
            object_slot_receipt[source_slot].bank_generation=object_bank_generation;
            object_slot_receipt[source_slot].room_generation=object_sound_context->occlusion_generation;
            object_slot_receipt[source_slot].session=enemy_sound_session;
            object_slot_receipt[source_slot].disc=room_bank.disc;
            object_slot_receipt[source_slot].archive=room_bank.archive_number;
            object_slot_receipt[source_slot].key=room_bank.key;
            object_slot_receipt[source_slot].port=route;
            object_slot_receipt[source_slot].driver=delivery_driver;
        }
    }
    fprintf(stderr,"MIDI source Play/FIFO accepted: object=%d slot=%u route=%d->%u bank=%d list=%d "
        "remaining=%u source_prefix=live req1=server-accepted playback=deferred\n",
        object,slot,previous_route,route,port->bank,port->sequence,next.count);
    return 0;
}

int recvx_game_sound_object_pan(int slot,int start,int last,int frames)
{
    if (slot < 3 || slot > 5 || !ready || !MidiInfo[slot].Flag ||
        slot_work_index((unsigned)slot)<0 || !midi_control_valid(&MidiInfo[slot]))
        return recvx_game_sound_object_required("pan-owner", -1);
    if (start < -128 || start > 127 || last < -128 || last > 127 || frames < 0)
        return recvx_game_sound_object_required("pan-operands", -2);
    midi_pan_request(&MidiInfo[slot],start,last,frames);
    return 0;
}

/* The complete ExPlayMidi controller selects source operations. These
 * checked services bind only the real object slot; transport owns no controls. */
static int source_midi_object_owner(unsigned slot,SDS_INFO *owner,RecvxMidiPort *port)
{
    if (slot < 3u || slot > 5u || owner != &MidiInfo[slot])
        return recvx_game_sound_object_required("source-midi-owner", -2);
    const int work = slot_work_index(slot);
    if (!ready || work < 0 || port != &ports[work] || !port->active ||
        port->port < 0 || port->port >= 10 || !midi_control_valid(owner))
        return recvx_game_sound_object_required("source-midi-port", -1);
    return 0;
}

int recvx_game_sound_source_midi_pan(unsigned slot,char value,short delay,
    SDS_INFO *owner,RecvxMidiPort *port)
{
    const int valid = source_midi_object_owner(slot,owner,port);
    if (valid) return valid;
    /* Original SetPanMidi2 skips its lower call under this authored gate. */
    if (owner->PanFunc == 0 && owner->FadeFunc == 2) return 0;
    if (delay) return recvx_game_sound_object_required("source-midi-pan-delay", -1);
    const int result=midi_set_pan(owner,port,(float)value);
    return result ? recvx_game_sound_object_required("source-midi-pan-driver",result) : 0;
}

int recvx_game_sound_source_midi_volume(unsigned slot,char value,short delay,
    SDS_INFO *owner,RecvxMidiPort *port)
{
    const int valid = source_midi_object_owner(slot,owner,port);
    if (valid) return valid;
    if (delay && owner->FadeFunc == 0)
        return recvx_game_sound_object_required("source-midi-volume-delay", -1);
    /* Existing complete SetVolumeMidiEx owns driver-byte/write/fallthrough
     * order on this exact live slot. Do not add a second volume controller. */
    SetVolumeMidiEx(slot,(float)value,0,0);
    return 0;
}

int recvx_game_sound_source_midi_pitch(unsigned slot,short value,short delay,
    SDS_INFO *owner,RecvxMidiPort *port)
{
    const int valid = source_midi_object_owner(slot,owner,port);
    if (valid) return valid;
    (void)value; (void)delay;
    return recvx_game_sound_object_required("source-midi-pitch", -1);
}

int recvx_game_sound_source_midi_speed(unsigned slot,short value,short delay,
    SDS_INFO *owner,RecvxMidiPort *port)
{
    const int valid = source_midi_object_owner(slot,owner,port);
    if (valid) return valid;
    (void)value; (void)delay;
    return recvx_game_sound_object_required("source-midi-speed", -1);
}

int recvx_game_sound_source_midi_fx(unsigned slot,char level,
    SDS_INFO *owner,RecvxMidiPort *port)
{
    const int valid = source_midi_object_owner(slot,owner,port);
    if (valid) return valid;
    (void)level;
    return recvx_game_sound_object_required("source-midi-fx", -1);
}

int recvx_game_sound_object_midi(int object,const SND_REQ *request)
{
    const int refused=recvx_system_sound_control_status();
    if (refused) return refused;
    object_current=object;
    if (object < 0 || object >= 16 || request!=&RequestInfo ||
        request->SlotNo < 3u || request->SlotNo > 5u)
        return recvx_game_sound_object_required("midi-request", -2);
    const unsigned slot=request->SlotNo;
    object_current_slot=(int)(slot-3u);
    RecvxMidiPort *port = NULL;
    /* The source registered gate precedes every work/resource demand. */
    if (MidiInfo[slot].Flag) {
        const int work=slot_work_index(slot);
        if (!ready || work<0 || !midi_control_valid(&MidiInfo[slot]))
            return recvx_game_sound_object_required("midi-slot-owner", -1);
        port=&ports[work];
        if (port->port<0 || port->port>=10 || !port->active)
            return recvx_game_sound_object_required("midi-port", -2);
    }
    const int result=recvx_source_ex_play_midi(&RequestInfo,&MidiInfo[slot],port,object);
    return result ? midi_play_object_refuse("explay-prefix",slot,result) : 0;
}

int recvx_game_sound_source_midi_play(int object,const SND_REQ *request,
    SDS_INFO *owner,RecvxMidiPort *port)
{
    const int refused=recvx_system_sound_control_status();
    if (refused) return refused;
    object_current=object;
    if (object < 0 || object >= 16 || request!=&RequestInfo ||
        request->SlotNo < 3u || request->SlotNo > 5u)
        return midi_play_object_refuse("midi-request",request ? request->SlotNo : UINT_MAX,-2);
    const unsigned slot=request->SlotNo, source_slot=slot-3u;
    object_current_slot=(int)source_slot;
    /* Original ExPlayMidi's registered gate has no controls or Play crossing. */
    if (!MidiInfo[slot].Flag) return 0;
    const int work=slot_work_index(slot);
    if (!ready || work<0 || !midi_control_valid(&MidiInfo[slot]))
        return midi_play_object_refuse("midi-slot-owner",request ? request->SlotNo : UINT_MAX,-1);
    if (port!=&ports[work] || port->port<0 || port->port>=10 || !port->active)
        return midi_play_object_refuse("midi-port",request ? request->SlotNo : UINT_MAX,-2);
    const int valid=source_midi_object_owner(slot,owner,port);
    if (valid) return valid;
    if (request->Priority!=0)
        return midi_play_object_refuse("midi-priority",request ? request->SlotNo : UINT_MAX,-1);
    if (!object_sound_context || !object_sound_context->occlusion_generation ||
        object_request_generation[object]!=object_sound_context->occlusion_generation ||
        !room_bank.valid || object_sound_context->room_bank_state!=&room_bank ||
        object_sound_context->disc!=room_bank.disc || object_sound_context->room_sound_key!=room_bank.key ||
        room_midi_archive_number(object_sound_context)!=room_bank.archive_number)
        return midi_play_object_refuse("midi-bank-owner",request ? request->SlotNo : UINT_MAX,-1);
    if (request->ListNo == -1) {
        /* 续播请求不更新 BankNo，必须核对上一次启动时绑定的物件、房间和驱动。 */
        if (!object_slot_receipt[source_slot].valid ||
            object_slot_receipt[source_slot].object!=object ||
            object_slot_receipt[source_slot].bank_generation!=object_bank_generation ||
            object_slot_receipt[source_slot].room_generation!=object_sound_context->occlusion_generation ||
            object_slot_receipt[source_slot].session!=enemy_sound_session ||
            object_slot_receipt[source_slot].disc!=room_bank.disc ||
            object_slot_receipt[source_slot].archive!=room_bank.archive_number ||
            object_slot_receipt[source_slot].key!=room_bank.key ||
            object_slot_receipt[source_slot].port!=(unsigned)port->port ||
            object_slot_receipt[source_slot].driver!=midi_driver_for_port((unsigned)port->port))
            return midi_play_object_refuse("continuing-slot-owner",request ? request->SlotNo : UINT_MAX,-1);
        const int gate=recvx_source_midi_play(slot,request->BankNo,request->ListNo,request->Priority,owner,port,ready,0);
        if (gate) return midi_play_object_refuse("continuing-source",slot,gate);
        /* 物件登记在离房淡出后仍可存活。按原版 sdSysServer 的播放位和已受理的
         * 启停顺序判断，保留 ExPlayMidi 的参数写入，停播后不再追加控制命令。 */
        unsigned active = 0;
        const int transport = midi_transport_active(&active);
        if (transport) return midi_play_object_refuse("continuing-transport", slot, transport);
        const unsigned route = (unsigned)port->port;
        const unsigned bit = 1u << route;
        if (!(active & bit)) {
            midi_control_dirty &= ~bit;
            return 0;
        }
        if (midi_control_pending(route) ||
            midi_control_commands.count >= RECVX_MIDI_COMMAND_CAPACITY - 2u) {
            midi_control_dirty |= bit;
            return 0;
        }
        const RecvxMidiCommand command = midi_bgm_change(route, port->volume, port->pan, port->pitch);
        const int accepted = midi_command_push(&midi_control_commands, &command);
        if (accepted) return midi_play_object_refuse("control-fifo", slot, accepted);
        midi_control_dirty &= ~bit;
        return 0;
    }
    if (request->BankNo != 2 || request->ListNo < 0)
        return midi_play_object_refuse("start-list",slot,-1);
    if ((unsigned)port->port != slot) return midi_play_object_refuse("start-fixed-route",slot,-1);
    /* Preserve the fixed-route/foreign playback owner before source Play.
     * Its existing controls may already be a source prefix from ExPlayMidi. */
    if ((midi_info & (1u<<slot)) ||
        (midi_queued_port_mask(&midi_control_commands,0u) & (1u<<slot)) ||
        (midi_delivery.valid && midi_delivery.stage!=2 && midi_delivery.source_port==slot))
        return midi_play_object_refuse("start-live-port",slot,-1);
    const int result=begin_midi_play(slot,work,request->BankNo,request->ListNo,request->Priority,object,NULL);
    return result ? recvx_game_sound_object_required("source-play",result) : 0;
}

void recvx_game_sound_discard_door(RecvxDoorSoundBank *stage) { destroy_door_bank(stage); }
int recvx_game_sound_stage_door(RecvxDisc *disc, unsigned source_ss_flg,
    unsigned number, RecvxDoorSoundBank **output)
{
    if (!ready || !disc || !output || *output) return -1;
    if (number >= 40) return -2; /* CallDoorSe DoorFxDef extent. */
    if (!synth_timer_bound) return -1;
    RecvxDoorSoundBank *stage = calloc(1, sizeof(*stage));
    if (!stage) return -1;
    stage->disc = disc; stage->number = number;
    RecvxGameSoundContext context = {0}; context.disc = disc; context.source_ss_flg = source_ss_flg;
    stage->archive_number = room_midi_archive_number(&context);
    RecvxRange common_range, index_range;
    char index_name[32];
    snprintf(index_name, sizeof(index_name), "MULTSPQ%u.IDX", room_midi_archive_number(&context));
    if (!recvx_disc_find(disc, "COMMON.MLT", &common_range) ||
        !recvx_disc_find(disc, index_name, &index_range)) { destroy_door_bank(stage); return -1; }
    if (!common_range.size || common_range.size > 16u*1024u*1024u ||
        index_range.size != 2048u) { destroy_door_bank(stage); return -2; }
    stage->common_size = (size_t)common_range.size;
    stage->common_capacity = (stage->common_size + 2047u) & ~(size_t)2047u;
    stage->index_size = (size_t)index_range.size;
    stage->index_capacity = (stage->index_size + 2047u) & ~(size_t)2047u;
    stage->common = malloc(stage->common_capacity);
    stage->index = malloc(stage->index_capacity);
    stage->common_handle = ADXF_OpenRange(common_range);
    stage->index_handle = ADXF_OpenRange(index_range);
    if (!stage->common || !stage->index || !stage->common_handle || !stage->index_handle ||
        ADXF_ReadNw32Host(stage->common_handle, (int)(stage->common_capacity / 2048u),
            stage->common, stage->common_capacity) != (int)(stage->common_capacity / 2048u) ||
        ADXF_ReadNw32Host(stage->index_handle, 1, stage->index, stage->index_capacity) != 1) {
        destroy_door_bank(stage); return -1;
    }
    stage->common_read_phase = 1u;
    stage->index_read_phase = 1u;
    fprintf(stderr, "Door bank staged: number=%u index=%s common/index=READING playback=unrequested\n",
        number, index_name);
    *output = stage; return 0;
}
static int door_stage_read_step(RecvxDoorSoundBank *stage)
{
    if (!stage) return -2;
    if (stage->common_read_result || stage->index_read_result || stage->pack_read_result)
        return stage->common_read_result ? stage->common_read_result :
            (stage->index_read_result ? stage->index_read_result : stage->pack_read_result);
    if (stage->common_read_phase == 1u) {
        const int status = ADXF_GetStat(stage->common_handle);
        if (status == ADXF_STAT_READING) return RECVX_GAME_SOUND_WAITING;
        if (status != ADXF_STAT_READEND) {
            stage->common_read_phase = 3u; stage->common_read_result = status == ADXF_STAT_ERROR ? -1 : -2;
            return stage->common_read_result;
        }
        ADXF_Close(stage->common_handle); stage->common_handle = NULL; stage->common_read_phase = 0u;
        if (stage->common_size < 24u) { stage->common_read_result = -2; return -2; }
        stage->sequence_offset = sound_u32(stage->common + 16);
        stage->sequence_size = sound_u32(stage->common + 20);
        if (stage->sequence_offset < 24u || !stage->sequence_size ||
            stage->sequence_offset > stage->common_size ||
            stage->sequence_size > stage->common_size - stage->sequence_offset) {
            stage->common_read_result = -2; return -2;
        }
    }
    if (stage->index_read_phase == 1u) {
        const int status = ADXF_GetStat(stage->index_handle);
        if (status == ADXF_STAT_READING) return RECVX_GAME_SOUND_WAITING;
        if (status != ADXF_STAT_READEND) {
            stage->index_read_phase = 3u; stage->index_read_result = status == ADXF_STAT_ERROR ? -1 : -2;
            return stage->index_read_result;
        }
        ADXF_Close(stage->index_handle); stage->index_handle = NULL; stage->index_read_phase = 0u;
        unsigned selected = UINT32_MAX; int terminated = 0;
        for (unsigned i = 0; i < 1024u; ++i) {
            const unsigned key = sound_u16(stage->index + 2u * i);
            if (key == 65535u) { terminated = 1; break; }
            if (key == (stage->number | 0x8000u)) { selected = i; break; }
        }
        if (!terminated && selected == UINT32_MAX) { stage->index_read_result = -2; return -2; }
        if (selected == UINT32_MAX) { stage->index_read_result = -1; return -1; }
        stage->selected_entry = selected;
        char archive_name[32];
        snprintf(archive_name, sizeof(archive_name), "MULTSPQ%u.AFS", stage->archive_number);
        if (!recvx_disc_find(stage->disc, archive_name, &stage->archive_range) ||
            !recvx_afs_open(stage->disc, stage->archive_range, &stage->archive) ||
            !recvx_afs_entry(stage->disc, &stage->archive, selected, &stage->entry_range)) {
            stage->index_read_result = -1; return -1;
        }
        if (!stage->entry_range.size || stage->entry_range.size > 16u*1024u*1024u ||
            stage->entry_range.size > SIZE_MAX - 2047u) { stage->pack_read_result = -2; return -2; }
        stage->pack_size = (size_t)stage->entry_range.size;
        stage->pack_capacity = (stage->pack_size + 2047u) & ~(size_t)2047u;
        stage->pack = malloc(stage->pack_capacity);
        stage->pack_handle = ADXF_OpenRange(stage->entry_range);
        if (!stage->pack || !stage->pack_handle ||
            ADXF_ReadNw32Host(stage->pack_handle, (int)(stage->pack_capacity / 2048u),
                stage->pack, stage->pack_capacity) != (int)(stage->pack_capacity / 2048u)) {
            stage->pack_read_result = -1; return -1;
        }
        stage->pack_read_phase = 1u;
    }
    if (stage->pack_read_phase == 0u) return stage->pack_read_result;
    if (stage->pack_read_phase == 1u) {
        const int status = ADXF_GetStat(stage->pack_handle);
        if (status == ADXF_STAT_READING) return RECVX_GAME_SOUND_WAITING;
        if (status == ADXF_STAT_ERROR) { stage->pack_read_phase = 3u; stage->pack_read_result = -1; return -1; }
        if (status != ADXF_STAT_READEND) { stage->pack_read_phase = 3u; stage->pack_read_result = -2; return -2; }
        ADXF_Close(stage->pack_handle); stage->pack_handle = NULL; stage->pack_read_phase = 2u;
    }
    if (stage->pack_read_phase != 2u) return stage->pack_read_phase == 0u ? 0 : -2;
    int result = recvx_sound_spq_section(stage->pack, stage->pack_size, 1, 1,
        &stage->program_offset, &stage->program_size);
    if (result) { stage->pack_read_phase = 3u; stage->pack_read_result =
        result == RECVX_SOUND_SEQUENCE_INVALID ? -2 : -1; return stage->pack_read_result; }
    const unsigned routes[3] = {8,9,2};
    for (unsigned i = 0; i < 3; ++i) {
        const unsigned port = routes[i]; RecvxMidiHostDriver *driver = NULL;
        result = recvx_midi_driver_load_bank1(stage->common + stage->sequence_offset,
            stage->sequence_size, stage->pack + stage->program_offset, stage->program_size, 0, &driver);
        if (result) goto driver_failed;
        stage->drivers[port] = driver; RecvxMidiHostConfig config = {0};
        config.clock = synth_clock; config.groups = driver_groups; config.interval_us = 4167;
        config.port = port; config.master = 127; config.pan = 64; config.pitch = 8192;
        result = recvx_midi_driver_prepare(driver, &config);
        if (result) goto driver_failed;
    }
    for (unsigned list = 1; list < 4; ++list) {
        RecvxMidiHostDriver *validated = NULL;
        const int checked = recvx_midi_driver_load_bank1(stage->common + stage->sequence_offset,
            stage->sequence_size, stage->pack + stage->program_offset, stage->program_size, list, &validated);
        stage->list_status[list] = checked ? (checked == RECVX_SOUND_SEQUENCE_INVALID ? -2 : -1) : 0;
        recvx_midi_driver_destroy(validated);
    }
    stage->pack_read_phase = 0u; return 0;
driver_failed:
    stage->pack_read_phase = 3u; stage->pack_read_result = result == RECVX_SOUND_SEQUENCE_INVALID ? -2 : -1;
    return stage->pack_read_result;
}

int recvx_game_sound_commit_door(RecvxDoorSoundBank *stage)
{
    if (!ready || !stage || stage == door_bank) return -2;
    int loaded = door_stage_read_step(stage);
    /* LoadSoundPackFile case1 only observes the shared file service.  The
     * production caller is already inside the common Vsync/smoke scheduler;
     * do not turn commit into a private synchronous pump that can outrun
     * voice/room/arms owners or make READ_PENDING unobservable. */
    if (loaded) return loaded;
    if (door_bank_pending.active && stage != door_bank_pending.stage)
        return door_bank_pending.result ? door_bank_pending.result : RECVX_GAME_SOUND_WAITING;
    /* RequestDoorSoundBank selects immutable program bytes, not a command to
     * stop every voice using that program. Re-entering a door with the same
     * exact bank must retain its drivers and outstanding release tails. The
     * next CallDoorSe still owns source Stop/route rotation and start ordering.
     * Replacing identical bytes used to wait for every old synth tail under
     * the opaque departure fade before publishing even the first door frame. */
    if (door_bank && door_bank->disc == stage->disc && door_bank->number == stage->number &&
        door_bank->archive_number == stage->archive_number &&
        door_bank->common_size == stage->common_size && door_bank->pack_size == stage->pack_size &&
        !memcmp(door_bank->common,stage->common,stage->common_size) &&
        !memcmp(door_bank->pack,stage->pack,stage->pack_size)) {
        if (!MidiInfo[2].Flag || slot_work_index(2)<0 || !midi_control_valid(&MidiInfo[2])) return -2;
        fprintf(stderr,"Door bank retained: number=%u identity=exact-bytes drivers/tails/queues=preserved\n",stage->number);
        destroy_door_bank(stage);
        return 0;
    }
    /* Retire the exact slot2 bank owner as one accepted borrow transaction. */
    const int retired=retire_slot2_bank();
    if (retired) return retired;
    door_bank=stage;
    fprintf(stderr, "Door bank committed: number=%u shared-service=retained old-borrows=retired\n", stage->number);
    return 0;
}
static void door_bank_reset_pending(void)
{
    /* The pending stage has never joined the shared audio service. A stage
     * accepted by commit is already door_bank and this pointer is cleared. */
    destroy_door_bank(door_bank_pending.stage);
    free(door_bank_pending.data);
    memset(&door_bank_pending, 0, sizeof(door_bank_pending));
}

typedef struct RecvxDoorBankHeader {
    uint32_t offset, bytes, type, bank;
} RecvxDoorBankHeader;

static int door_bank_header(RecvxDoorBankHeader *header)
{
    const size_t cursor = door_bank_pending.cursor;
    if (!header || !door_bank_pending.data || cursor > door_bank_pending.size ||
        door_bank_pending.size - cursor < 16u) return -2;
    const unsigned char *p = door_bank_pending.data + cursor;
    header->offset = sound_u32(p); header->bytes = sound_u32(p + 4);
    header->type = sound_u32(p + 8); header->bank = sound_u32(p + 12);
    if (!header->offset) return 0;
    return header->type > 5u || !header->bytes || header->offset > door_bank_pending.size ||
        header->bytes > door_bank_pending.size - header->offset ? -2 : 0;
}

static int door_bank_special(const RecvxDoorBankHeader *header)
{
    /* CheckSpecialBank only special-cases MIDI bank3. Admitted bank1 is0. */
    return header->type == 1u && header->bank == 1u ? 0 : -1;
}

static int door_bank_submit(const RecvxDoorBankHeader *header)
{
    if (header->type != 1u || header->bank != 1u || !door_bank_pending.stage ||
        header->offset != door_bank_pending.stage->program_offset ||
        header->bytes != door_bank_pending.stage->program_size) return -1;
    const int result = recvx_game_sound_commit_door(door_bank_pending.stage);
    if (result) return result;
    /* Commit consumes the stage on exact reuse as well as replacement. */
    door_bank_pending.stage = NULL;
    door_bank_pending.bank_written = door_bank_pending.transfer_accepted = 1u;
    ++door_bank_pending.accepted_prefix;
    return 0;
}

static int door_bank_environment(const RecvxDoorBankHeader *header)
{
    const int result = recvx_game_sound_spq_environment(
        door_bank_pending.data + header->offset, header->bytes);
    if (!result) ++door_bank_pending.accepted_prefix;
    return result;
}

static int door_bank_transfer_pending(void)
{
    return door_bank_pending.transfer_accepted ? 0 : 1;
}

static int door_bank_advance(RecvxDoorBankHeader *header)
{
    if (door_bank_pending.cursor > UINT32_MAX - 16u) return -2;
    door_bank_pending.cursor += 16u;
    door_bank_pending.transfer_accepted = 0u;
    return door_bank_header(header);
}

static int door_bank_finish(void)
{
    const int result = recvx_game_sound_room_fx();
    if (result) return result;
    if (!door_bank_pending.bank_written) return -1;
    free(door_bank_pending.data); door_bank_pending.data = NULL;
    door_bank_pending.size = 0;
    door_bank_pending.active = door_bank_pending.request = 0u;
    return 0;
}

#include "door_bank_transfer.inc"

static int door_bank_step(void)
{
    if (!door_bank_pending.active) return 0;
    if (door_bank_pending.result) return door_bank_pending.result;
    const int result = source_door_bank_transfer();
    if (result < 0) {
        door_bank_pending.result = result;
        fprintf(stderr, "Door bank retained: key=0x%04x archive=%u mode=%u cursor=%u "
            "prefix=%u result=%d replay=refused\n", door_bank_pending.key,
            door_bank_pending.archive_number, door_bank_pending.read_mode,
            door_bank_pending.cursor, door_bank_pending.accepted_prefix, result);
    }
    return result;
}

int recvx_game_sound_prepare_door(RecvxDoorSoundBank **stage, RecvxDisc *disc,
    unsigned source_ss_flg, unsigned number)
{
    if (!ready || !stage || !disc || number >= 40u) return -2;
    const unsigned archive = (source_ss_flg & 1u) ? 2u : 1u;
    if (door_bank_pending.result) return door_bank_pending.result;
    if (!*stage) {
        if (door_bank_pending.disc != disc || door_bank_pending.archive_number != archive ||
            door_bank_pending.number != number) return -1;
        return door_bank_pending.request ? RECVX_GAME_SOUND_WAITING :
            door_bank_pending.bank_written ? 0 : -1;
    }
    if ((*stage)->disc != disc || (*stage)->number != number ||
        (*stage)->archive_number != archive) return -2;
    if (door_bank_pending.active || room_case_request.active || player_voice_bank_pending.active ||
        (midi_transfer.valid && midi_transfer.phase != RECVX_MIDI_TRANSFER_HOST_READY))
        return RECVX_GAME_SOUND_WAITING;
    int loaded = door_stage_read_step(*stage);
    if (loaded == RECVX_GAME_SOUND_WAITING) {
        /* Request3 owns the persistent ADXF handle.  The common title file
         * service advances it; this caller only observes READ_PENDING. */
        return RECVX_GAME_SOUND_WAITING;
    }
    if (loaded) return loaded;
    unsigned headers = 0;
    const int admitted = recvx_sound_spq_headers((*stage)->pack, (*stage)->pack_size, &headers);
    if (admitted) return admitted == RECVX_SOUND_SEQUENCE_INVALID ? -2 : -1;
    if (!headers) return -1;
    unsigned char *copy = malloc((*stage)->pack_size);
    if (!copy) return -1;
    memcpy(copy, (*stage)->pack, (*stage)->pack_size);
    /* Admission is atomic; the original request then writes in authored order.
     * Only Vsync can consume headers or commit resource/FX after this handoff. */
    memset(&door_bank_pending, 0, sizeof(door_bank_pending));
    door_bank_pending.active = 1u; door_bank_pending.read_mode = 2u;
    door_bank_pending.disc = disc; door_bank_pending.archive_number = archive;
    door_bank_pending.stage = *stage; door_bank_pending.data = copy;
    door_bank_pending.size = (*stage)->pack_size;
    source_RequestDoorSoundBank(number);
    *stage = NULL;
    return RECVX_GAME_SOUND_WAITING;
}

static int slot2_retirement_wait(const char *reason, unsigned port,
    const RecvxMidiHostDriverSnapshot *state)
{
    if (slot2_retirement_waits < UINT32_MAX) ++slot2_retirement_waits;
    if (slot2_retirement_waits == 1 || slot2_retirement_waits % 60u == 0)
        fprintf(stderr,"Slot2 bank retirement waiting: calls=%u reason=%s port=%u "
            "queues=%u/%u/%u delivery=%u/%u fade=%d pan=%d phase=%u "
            "pending=%u active=%u releasing=%u selected=%u stopped=%u ended=%u "
            "boundary=audio.slot2.bank-retirement timeout=false\n",
            slot2_retirement_waits,reason,port,0u,midi_commands.count,
            midi_control_commands.count,midi_delivery.valid,midi_delivery.stage,
            MidiInfo[2].FadeFunc,MidiInfo[2].PanFunc,state ? state->phase : 0,
            state ? state->session.pending : 0,state ? state->session.active : 0,
            state ? state->session.releasing : 0,state ? state->session.selected : 0,
            state ? state->session.stopped : 0,state ? state->session.ended : 0);
    return RECVX_GAME_SOUND_WAITING;
}

/* The server drains the previous FIFO, then samples continuous controls
 * before the door loader runs. A live CHG on a different route may therefore
 * be present on every Vsync. Keep it in order, including a pending handoff.
 * Starts (and their paired CHG), stops and unknown commands stay barriers. */
static int slot2_commands_pending(void)
{
    const unsigned routes = (1u << 8) | (1u << 9) | (1u << 2);
    if (midi_commands.count || !midi_queue_valid(&midi_control_commands)) return 1;
    if (midi_delivery.valid && midi_delivery.stage != 2) {
        const RecvxMidiCommand *head = &midi_control_commands.entries[midi_control_commands.read];
        if (midi_delivery.stage != 4 || midi_delivery.queued_control != 1u ||
            !midi_control_commands.count || midi_delivery.source_port >= 10u ||
            midi_delivery.source_port != ((head->command >> 16) & 255u) ||
            memcmp(head, &midi_delivery.queued_command, sizeof(*head))) return 1;
    }
    for (unsigned i = 0; i < midi_control_commands.count; ++i) {
        const unsigned at = (midi_control_commands.read + i) % RECVX_MIDI_COMMAND_CAPACITY;
        const unsigned word = midi_control_commands.entries[at].command;
        const unsigned port = (word >> 16) & 255u;
        if ((word >> 24) != 0x27u || port >= 10u || (routes & (1u << port)) ||
            midi_queue_pair_at(&midi_control_commands, at)) return 1;
    }
    return 0;
}

/* Door bank1 and typewriter room bank2 are mutually exclusive borrowers of
 * source slot2's reserved routes. sdBankDownload (ps2_sg_sd.c) sends BgmStop
 * for users of the replaced MIDI bank before its transfer. On the host each
 * rotated route retains an independent session: stop all live old borrowers,
 * then await the real command, PCM and release completion before batch detach.
 * Exact-byte door reuse does not enter this replacement path. */
static int retire_slot2_bank(void)
{
    if (slot2_commands_pending())
        return slot2_retirement_wait("command-owner",255,NULL);
    const int work = slot_work_index(2);
    if (!MidiInfo[2].Flag || work < 0 || !midi_control_valid(&MidiInfo[2])) return -2;
    if (MidiInfo[2].FadeFunc || MidiInfo[2].PanFunc)
        return slot2_retirement_wait("source-controls",(unsigned)ports[work].port,NULL);
    RecvxMidiOutputBorrow borrows[8]; unsigned count = 0;
    const unsigned routes[3] = {8,9,2};
    RecvxMidiHostDriver *drivers[8] = {0};
    RecvxMidiHostDriverSnapshot states[8] = {0};
    unsigned driver_ports[8] = {0};
    unsigned borrowed_count = 0;
    RecvxMidiCommandQueue stops = midi_control_commands;
    unsigned stop_mask = 0;
    for (unsigned i = 0; i < 3; ++i) {
        const unsigned port = routes[i];
        RecvxMidiHostDriver *candidates[3] = {
            door_bank ? door_bank->drivers[port] : NULL,
            room_bank.port_drivers[port],
            room_bank.driver && room_bank.driver_port == port ? room_bank.driver : NULL};
        for (unsigned c = 0; c < 3; ++c) {
            RecvxMidiHostDriver *driver = candidates[c];
            if (!driver) continue;
            unsigned at = 0;
            for (; at < count && drivers[at] != driver; ++at) {}
            if (at < count) continue;
            if (count >= 8u) return -2;
            drivers[count] = driver;
            driver_ports[count] = port;
            if (recvx_midi_driver_snapshot(driver, &states[count]) || !states[count].prepared) return -2;
            if (states[count].phase) return slot2_retirement_wait("driver-command",port,&states[count]);
            if (!states[count].session.stopped && !states[count].session.ended && !states[count].session.selected &&
                !(stop_mask & (1u << port))) {
                const RecvxMidiCommand stop = {0x21000000u | (port << 16), {0}};
                const int result = midi_command_push(&stops,&stop);
                if (result) return result;
                stop_mask |= 1u << port;
            }
            ++count;
        }
    }
    if (stop_mask) {
        /* The queue retains the old driver owner. Its existing consumer drains
         * PCM, delivers Stop, and only then publishes source activity bits.
         * Retries wait above; stopped snapshots prevent duplicate submission. */
        midi_control_commands = stops;
        fprintf(stderr,"Slot2 bank replacement stop owned: bank=%s routes=0x%x "
            "command=0x21 source=sdBankDownload completion=deferred\n",
            door_bank ? "door-bank1" : "room-bank2",stop_mask);
        return slot2_retirement_wait("bank-stop",255,NULL);
    }
    for (unsigned i = 0; i < count; ++i) {
        const unsigned port = driver_ports[i];
        RecvxMidiHostDriver *driver = drivers[i];
        if (!driver) continue;
        const RecvxMidiHostDriverSnapshot state = states[i];
        if (state.phase || state.session.pending || state.session.active || state.session.releasing ||
            (!state.session.stopped && !state.session.ended && !state.session.selected))
            return slot2_retirement_wait("session-release",port,&state);
        /* A prepared cache may coexist with the selected shared session on
         * this route. Only the selected session can be borrowed; the others
         * must already be quiescent above. Verify the actual output identity
         * rather than interpreting a different known cache as corruption. */
        RecvxMidiHostDriver *selected = midi_driver_for_port(port);
        unsigned known = 0;
        for (unsigned j = 0; j < count; ++j)
            if (drivers[j] == selected && driver_ports[j] == port) known = 1u;
        if (!known) return -2;
        const int borrowed = recvx_system_midi_output_borrowed(selected, port);
        if (borrowed < 0) return borrowed;
        if (borrowed && driver == selected)
            borrows[borrowed_count++] = (RecvxMidiOutputBorrow){driver,port};
    }
    if (borrowed_count) {
        const int result = recvx_system_midi_output_detach_batch(borrows, borrowed_count);
        if (result) return result == RECVX_MIDI_DRIVER_WAITING ?
            slot2_retirement_wait("output-detach",255,NULL) : -1;
    }
    for (unsigned i=0;i<3;++i) {
        const unsigned port=routes[i];
        if (midi_delivery.valid && (midi_delivery.driver==room_bank.port_drivers[port] ||
            (room_bank.driver && room_bank.driver_port == port &&
             midi_delivery.driver==room_bank.driver) ||
            (door_bank && midi_delivery.driver==door_bank->drivers[port])))
            memset(&midi_delivery,0,sizeof(midi_delivery));
        RecvxMidiHostDriver *port_driver = room_bank.port_drivers[port];
        if (port_driver && room_bank.driver == port_driver) {
            room_bank.driver = NULL;
            room_bank.driver_port = 0;
        }
        recvx_midi_driver_destroy(port_driver);
        for (unsigned alias = 0; alias < 10; ++alias)
            if (room_bank.port_drivers[alias] == port_driver)
                room_bank.port_drivers[alias] = NULL;
        room_bank.port_drivers[port]=NULL;
        if (room_bank.driver && room_bank.driver_port == port) {
            recvx_midi_driver_destroy(room_bank.driver);
            room_bank.driver = NULL;
            room_bank.driver_port = 0;
        }
    }
    destroy_door_bank(door_bank); door_bank = NULL;
    midi_info = (unsigned short)(midi_info & ~((1u<<2)|(1u<<8)|(1u<<9)));
    ports[work].sequence_started = ports[work].sequence_cursor = 0; ports[work].request = 255;
    if (slot2_retirement_waits)
        fprintf(stderr,"Slot2 bank retirement completed: wait_calls=%u old-borrows=retired\n",slot2_retirement_waits);
    slot2_retirement_waits = 0;
    return 0;
}

static int prepare_room_slot2(const RecvxGameSoundContext *context,unsigned first,unsigned last)
{
    if (!ready || !context || context->room_bank_state!=&room_bank || !room_bank.valid ||
        context->disc!=room_bank.disc || context->room_sound_key!=room_bank.key ||
        room_midi_archive_number(context)!=room_bank.archive_number) return -1;
    if (slot2_commands_pending()) return RECVX_GAME_SOUND_WAITING;
    /* Parsed bytes and a prepared host owner are earlier evidence than the
     * existing Vsync transfer progression. Do not borrow bank2 prematurely. */
    if (!midi_transfer.valid || midi_transfer.phase!=RECVX_MIDI_TRANSFER_HOST_READY ||
        room_case_request.active || door_bank_pending.active)
        return RECVX_GAME_SOUND_WAITING;
    /* Validate the concrete caller's authored cues before entering its UI. */
    for (unsigned list=first;list<=last;++list) {
        RecvxMidiHostDriver *checked=NULL;
        int result=recvx_midi_driver_load(room_bank.pack,room_bank.size,2,list,&checked);
        RecvxMidiHostConfig config={0}; config.clock=synth_clock; config.groups=driver_groups;
        config.interval_us=4167; config.port=8; config.master=127; config.pan=64; config.pitch=8192;
        if (!result) result=recvx_midi_driver_prepare(checked,&config);
        if (!result) result=recvx_midi_driver_validate_record(checked,2,list);
        recvx_midi_driver_destroy(checked);
        if (result) {
            fprintf(stderr,"Slot2 MIDI preflight rejected: key=%u list=%u result=%d\n",room_bank.key,list,result);
            return result==RECVX_SOUND_SEQUENCE_INVALID ? -2 : -1;
        }
    }
    const int work=slot_work_index(2);
    if (work<0 || !MidiInfo[2].Flag || !midi_control_valid(&MidiInfo[2])) return -2;
    const unsigned routes[3]={8,9,2};
    RecvxMidiHostDriver *prepared[3]={0};
    int failure=0;
    for (unsigned i=0;i<3;++i) {
        if (room_bank.port_drivers[routes[i]] ||
            (room_bank.driver && room_bank.driver_port == routes[i])) continue;
        int result=recvx_midi_driver_load(room_bank.pack,room_bank.size,2,first,&prepared[i]);
        RecvxMidiHostConfig config={0}; config.clock=synth_clock; config.groups=driver_groups;
        config.interval_us=4167; config.port=routes[i]; config.master=127; config.pan=64; config.pitch=8192;
        if (!result) result=recvx_midi_driver_prepare(prepared[i],&config);
        if (result) { failure=result==RECVX_SOUND_SEQUENCE_INVALID ? -2 : -1; break; }
    }
    if (!failure && door_bank) {
        /* CallSystemSeBasic/ExPlayMidi cancel fade/pan. The common bank
         * replacement owner stops every old rotated route through its FIFO;
         * keep the visible transfer screen/save state until it retires. */
        const unsigned previous = (unsigned)ports[work].port;
        if (previous >= 10 || !door_bank->drivers[previous]) failure = -1;
        else {
            MidiInfo[2].FadeFunc = MidiInfo[2].PanFunc = 0;
            failure = retire_slot2_bank();
        }
    }
    if (failure) {
        for (unsigned i=0;i<3;++i) recvx_midi_driver_destroy(prepared[i]);
        return failure;
    }
    for (unsigned i=0;i<3;++i)
        if (prepared[i]) room_bank.port_drivers[routes[i]]=prepared[i];
    fprintf(stderr,"Slot2 MIDI ready: key=%u lists=%u..%u routes=8/9/2 shared-service=retained\n",room_bank.key,first,last);
    return 0;
}
/* Identity only: Vsync owns transfer/command progress, and prepare_room_slot2
 * owns the reached slot2 bank replacement. Never advance either from a query. */
int recvx_game_sound_item_box_receipt(const RecvxGameSoundContext *context,
    RecvxItemBoxSoundReceipt *receipt)
{
    if (!receipt || !ready || !context || context->source_sound_failed ||
        !enemy_sound_session || !object_bank_generation ||
        object_bank_generation == UINT64_MAX ||
        !midi_transfer.valid || (room_case_request.active && !room_case_request.accepted) ||
        context->room_bank_state != &room_bank || !room_bank.valid ||
        context->disc != room_bank.disc || context->room_sound_key != room_bank.key ||
        room_midi_archive_number(context) != room_bank.archive_number)
        return -1;
    RecvxItemBoxSoundReceipt value = {0};
    value.session = enemy_sound_session;
    value.bank_generation = object_bank_generation;
    value.disc = room_bank.disc;
    value.archive = room_bank.archive_number;
    value.key = room_bank.key;
    if (slot2_commands_pending())
        value.wait_mask |= RECVX_ITEM_BOX_WAIT_COMMANDS;
    if ((value.wait_mask & RECVX_ITEM_BOX_WAIT_COMMANDS) && midi_delivery.valid && midi_delivery.stage != 2)
        value.wait_mask |= RECVX_ITEM_BOX_WAIT_DELIVERY;
    if (!midi_transfer.valid || midi_transfer.phase != RECVX_MIDI_TRANSFER_HOST_READY)
        value.wait_mask |= RECVX_ITEM_BOX_WAIT_TRANSFER;
    if (room_case_request.active) {
        value.wait_mask |= RECVX_ITEM_BOX_WAIT_ROOM_CASE;
        value.room_case_accepted = room_case_request.accepted;
    }
    if (door_bank_pending.active) value.wait_mask |= RECVX_ITEM_BOX_WAIT_DOOR_BANK;
    *receipt = value;
    return 0;
}
int recvx_game_sound_prepare_security_monitor(const RecvxGameSoundContext *context)
{
    return prepare_room_slot2(context,4,9);
}
int recvx_game_sound_prepare_ceiling(const RecvxGameSoundContext *context)
{
    /* bhEne25_MV01 impact and MV02 lift use CallSystemSe on slot 2.
     * The separate event track on slot 7 does not acquire this route. */
    return prepare_room_slot2(context,2,3);
}
int recvx_game_sound_prepare_hydraulic(const RecvxGameSoundContext *context)
{
    /* The hydraulic pump uses 2/3/5. List 4 is in the same authored bank range. */
    return prepare_room_slot2(context,2,5);
}
int recvx_game_sound_prepare_crane(const RecvxGameSoundContext *context)
{
    return prepare_room_slot2(context,10,17);
}
int recvx_game_sound_prepare_item_box(const RecvxGameSoundContext *context)
{
    return prepare_room_slot2(context,64,64);
}
int recvx_game_sound_prepare_map(const RecvxGameSoundContext *context)
{
    return prepare_room_slot2(context,71,71);
}
int recvx_game_sound_prepare_typewriter(const RecvxGameSoundContext *context)
{
    return prepare_room_slot2(context,66,68);
}
int recvx_game_sound_prepare_computer(const RecvxGameSoundContext *context)
{
    return prepare_room_slot2(context,106,111);
}

int recvx_game_sound_play_typewriter(unsigned number)
{
    const int refused=recvx_system_sound_control_status();
    if (refused) return refused;
    if (number<0x80000242u || number>0x80000244u) return -2;
    if (!ready || !room_bank.valid || door_bank) return -1;
    const int work=slot_work_index(2);
    if (work<0 || !MidiInfo[2].Flag || !midi_control_valid(&MidiInfo[2])) return -2;
    SDS_INFO *info=&MidiInfo[2]; RecvxMidiPort *port=&ports[work];
    info->FadeFunc=0;
    const int pan_result=midi_set_pan(info,port,0);
    if (pan_result) return midi_play_refuse(2,0,pan_result);
    midi_set_volume(info,port,0,0); port->pitch=8192;
    const unsigned previous=(unsigned)port->port;
    const int accepted=begin_midi_play(2,work,2,(char)(number&255u),0,-1,NULL);
    if (!accepted) {
        RequestInfo.SlotNo=2; RequestInfo.BankNo=2; RequestInfo.ListNo=(char)(number&255u);
        RequestInfo.Priority=0; RequestInfo.PanDelayTime=-2; RequestInfo.Volume=0;
        RequestInfo.VolumeDelayTime=0; RequestInfo.PitchDelayTime=-2; RequestInfo.SpeedDelayTime=-1;
        RequestInfo.FxInput=-2; RequestInfo.FxLevel=0;
        fprintf(stderr,"Typewriter MIDI accepted: number=0x%x bank=2 slot=2 route=%u->%d start=queue-owned completion=pending\n",
            number,previous,port->port);
    }
    return accepted;
}
static int system_midi_request_valid(const SND_REQ *request)
{
    /* CallSystemSeBasic's bank2 slot2 controls, also used by the typewriter.
     * Other ExPlayMidi families keep their existing checked services. */
    return request && request->SlotNo==2u && request->BankNo==2 &&
        /* bhEff137 uses bank2 lists4/8/9 for zoom/motor/stop;
         * bhEff134's complete crane sequence uses authored bank2 lists10..17;
         * the same real room bank/route/Play service validates their assets. */
        ((request->ListNo>=2 && request->ListNo<=5) || request->ListNo==8 || request->ListNo==9 ||
         (request->ListNo>=10 && request->ListNo<=17) ||
         (request->ListNo==64 || (request->ListNo>=66 && request->ListNo<=68)) || request->ListNo==71 ||
         (request->ListNo>=106 && request->ListNo<=111)) &&
        request->Priority==0 && request->PanDelayTime==-2 &&
        request->VolumeDelayTime==0 && request->Volume<=0 &&
        request->PitchDelayTime==-2 && request->SpeedDelayTime==-1 &&
        (request->FxInput==-2 || request->FxInput==0);
}
static int play_system_midi_now(const SND_REQ *request)
{
    const int refused=recvx_system_sound_control_status();
    if (refused) return refused;
    if(!system_midi_request_valid(request))return -2;
    if(!ready || !room_bank.valid || door_bank)return -1;
    const int work=slot_work_index(2);
    if(work<0 || !MidiInfo[2].Flag || !midi_control_valid(&MidiInfo[2]))return -2;
    /* StopFadeMidi already executed at source time; do not cancel a newer fade. */
    SDS_INFO *info=&MidiInfo[2]; RecvxMidiPort *port=&ports[work];
    const int pan_result=midi_set_pan(info,port,0);
    if (pan_result) return midi_play_refuse(2,0,pan_result);
    midi_set_volume(info,port,(float)request->Volume,0); port->pitch=8192;
    const unsigned previous=(unsigned)port->port;
    const int result=begin_midi_play(2,work,2,request->ListNo,request->Priority,-1,NULL);
    fprintf(stderr,"System MIDI delivery: boundary=audio.midi.system-delivery caller=ExPlayMidi "
        "key=%u bank=2 list=%u route=%u->%d result=%d controls=source playback=deferred\n",
        room_bank.key,(unsigned char)request->ListNo,previous,port->port,result);
    return result;
}
int recvx_game_sound_system_midi(const SND_REQ *request)
{
    return play_system_midi_now(request);
}
int recvx_game_sound_door_snapshot(RecvxDoorSoundSnapshot *snapshot)
{
    if (!snapshot || !ready || !door_bank) return -1;
    const int work = slot_work_index(2);
    if (work < 0) return -2;
    RecvxDoorSoundSnapshot next = {0};
    next.number = door_bank->number; next.work = (unsigned)work; next.route = (unsigned)ports[work].port;
    memcpy(next.accepted_lists, door_bank->accepted_lists, sizeof(next.accepted_lists));
    next.activity = midi_info;
    /* Low count is SNDQUE entries: each queued Start/initial-CHG uses two. */
    next.pending_commands = midi_commands.count + midi_control_commands.count +
        (midi_delivery.valid && midi_delivery.stage != 2);
    const unsigned routes[3] = {8,9,2};
    for (unsigned i = 0; i < 3; ++i)
        if (recvx_midi_driver_snapshot(door_bank->drivers[routes[i]], &next.drivers[i])) return -2;
    *snapshot = next; return 0;
}
int recvx_game_sound_accept_door_batch(void *context,
    const RecvxDoorSoundRequest *requests, unsigned count)
{
    (void)context;
    if (!requests || !count || count > 7) return -2;
    const int refused = recvx_system_sound_control_status();
    if (refused) return refused;
    if (!ready || !door_bank || !MidiInfo[2].Flag || slot_work_index(2) < 0) return -1;
    for (unsigned i = 0; i < count; ++i) {
        const RecvxDoorSoundRequest request = requests[i];
        if (request.command == 1) {
            if (request.value < 5 || request.value > 9) return -2;
        } else if (!request.command) {
            if (request.value < 0x80000100u || request.value > 0x80000103u) return -2;
            if (door_bank->list_status[request.value & 255u])
                return door_bank->list_status[request.value & 255u];
        } else return -2;
    }
    if (!midi_queue_valid(&midi_control_commands)) return -2;
    /* Read-only acceptance replay: command markers cost no FIFO entries;
     * each Play needs its pair and only an actually active old-route Stop. */
    unsigned demand = 0, active = 0;
    int route = -1;
    for (unsigned i = 0; i < count; ++i) {
        if (requests[i].command) continue;
        if (route < 0) {
            const int transport = midi_transport_active(&active);
            if (transport) return transport;
            const int work = slot_work_index(2);
            route = ports[work].port;
        }
        if (route < 0 || route >= 10) return -2;
        const unsigned previous = 1u << (unsigned)route;
        demand += 2u + ((active & previous) != 0);
        active &= ~previous;
        route = route == 2 ? 8 : route == 8 ? 9 : route == 9 ? 2 : route;
        active |= 1u << (unsigned)route;
    }
    if (midi_control_commands.count > RECVX_MIDI_COMMAND_CAPACITY - demand) return -1;
    unsigned prefix = 0;
    for (unsigned i = 0; i < count; ++i) {
        const RecvxDoorSoundRequest request = requests[i];
        int result = 0;
        if (!request.command) result = play_door_now(request.value);
        else { RecvxLastSoundCommand = request.value; ++RecvxSoundCommandCount; }
        if (result) {
            if (prefix) {
                RecvxSoundControlFailure failure = {0};
                failure.phase = 0; failure.lane = 0; failure.slot = 2; failure.route = UINT_MAX;
                failure.service = 5;
                return sound_control_refuse(&failure, result);
            }
            return result;
        }
        prefix = 1u;
    }
    fprintf(stderr, "Door sound batch FIFO accepted: count=%u flags=caller-committable playback=deferred\n", count);
    return 0;
}
int recvx_game_sound_play_door(unsigned number)
{
    return play_door_now(number);
}
static int play_door_now(unsigned number)
{
    const int refused=recvx_system_sound_control_status();
    if (refused) return refused;
    if (number < 0x80000100u || number > 0x80000103u) return -2;
    if (!ready || !door_bank || !MidiInfo[2].Flag) return -1;
    if (door_bank->list_status[number & 255u]) return door_bank->list_status[number & 255u];
    const int work=slot_work_index(2);
    if (work<0 || !midi_control_valid(&MidiInfo[2])) return -2;
    SDS_INFO *info=&MidiInfo[2]; RecvxMidiPort *port=&ports[work];
    const unsigned previous=(unsigned)port->port;
    info->FadeFunc=0;
    const int pan_result=midi_set_pan(info,port,0);
    if (pan_result) return midi_play_refuse(2,0,pan_result);
    midi_set_volume(info,port,(float)midi_default_volume,0); port->pitch=8192;
    const int accepted=begin_midi_play(2,work,1,(char)(number&255u),0,-1,NULL);
    if (!accepted) {
        ++door_bank->accepted_lists[number&255u];
        RequestInfo.SlotNo=2; RequestInfo.BankNo=1; RequestInfo.ListNo=(char)(number&255u);
        RequestInfo.Priority=0; RequestInfo.PanDelayTime=RequestInfo.VolumeDelayTime=RequestInfo.PitchDelayTime=-2;
        RequestInfo.SpeedDelayTime=-1; RequestInfo.FxInput=0; RequestInfo.FxLevel=40;
        fprintf(stderr,"CallDoorSe accepted: number=0x%x slot=2 work=%d route=%u->%d bank=1 "
            "list=%u start=queue-owned completion=pending\n",number,work,previous,port->port,number&255u);
    }
    return accepted;
}

static int se_event_live_controls(RecvxGameSoundContext *sound,
    const RecvxEventGameSeRequest *request);

static int recvx_game_sound_play_event_now(void *context,
    const RecvxEventGameSeRequest *request)
{
    const int refused=recvx_system_sound_control_status();
    if (refused) return refused;
    if (!request || request->slot < 0 || request->sound_number < 0 ||
        request->sound_number > 65535) return -2;
    if (!ready) return -1;
    if (request->type == 1 || request->type == 2) {
        /* Type1 SlotNo is the actor action ID. Stage the source switch/RNG
         * until native device submission accepts the complete request. */
        const unsigned action_event = request->type == 2;
        /* PlayGameSe4Event case2 calls CallPlayerActionSe(SeNo,1), which
         * selects type3/actor0/PlayerPos. SlotNo, FloorType, SeType and the
         * resolved event node are not its playback arguments. Keep the full
         * SeNo until the original request tail truncates ListNo to a byte. */
        const unsigned type = action_event ? 3u : request->se_type;
        const unsigned floor = action_event ? (unsigned)request->sound_number : request->floor_type;
        const unsigned actor = action_event ? 0u : (unsigned)request->slot;
        if (type > 3u) return -1;
        if (actor >= 3u || (type < 2u && floor >= 5u)) return -2;
        const unsigned list = type == 2u ? 5u : floor & 255u;
        if (action_event && list > 127u) return -1; /* Signed-negative ListNo needs its retained owner. */
        unsigned slot_flags = 0;
        if (action_event) {
            RecvxGameSoundContext *sound = (RecvxGameSoundContext *)context;
            const int controls = se_event_live_controls(sound, request);
            if (controls) return controls;
            /* Same original CallPlayerActionSe request/ExPlaySe owner as
             * ordinary actions: retained fades are not flattened into PCM. */
            const int result = recvx_game_sound_play_action(context,
                (unsigned)request->sound_number, 1u);
            if (result) sound->source_sound_failed = 1u;
            return result;
        }
        const int preflight = recvx_system_sound_prepare_shot(2u, list);
        if (preflight) {
            fprintf(stderr, "Event footstep SHOT preflight required: bank=2 program=%u result=%d\n", list, preflight);
            return preflight == -2 ? -2 : -1;
        }
        RecvxGameSoundContext *sound = (RecvxGameSoundContext *)context;
        if (!sound || !sound->camera_valid) {
            fprintf(stderr, "Event footstep spatial owner required: sound-monitor camera snapshot absent\n");
            return -1;
        }
        if (type < 2u && !sound->random_state) return -1;
        if (sound->footstep_switch[actor] < 0 || sound->footstep_switch[actor] > 1) return -2;
        const uint32_t staged_random = type < 2u ?
            *sound->random_state * 1103515245u + 12345u : 0u;
        const unsigned voice_slot = type < 2u ?
            11u + 2u * actor + !sound->footstep_switch[actor] : 6u;
        slot_flags = GsSlotInfoSe[voice_slot];
        const float *position = request->position;
        SND_REQ shot_request = {0};
        int next_switch;
        const int spatial = recvx_game_sound_prepare_spatial_footstep(
            sound->camera_position, sound->camera_angle, position, sound->game_flags,
            type, floor, actor, sound->footstep_switch[actor],
            staged_random & 0x7fffffffu, slot_flags, Room_SoundEnv.VolPlayerAction,
            CurrentRoomFxLevel, &shot_request, &next_switch);
        if (spatial) {
            fprintf(stderr, "Event footstep spatial preparation required: type=%u floor=%u actor=%u result=%d\n",
                type, floor, actor, spatial);
            return spatial;
        }
        if (voice_slot == 6u) {
            if (sound->source_sound_failed) return -1;
            sound->source_sound_prefix = 1u;
            const int result = recvx_source_ex_play_se(&shot_request);
            if (result) sound->source_sound_failed = 1u;
            return result;
        }
        /* Other timed/retained controls still require their port owner. */
        if (shot_request.PanDelayTime || shot_request.VolumeDelayTime) {
            fprintf(stderr, "Event footstep retained controls required: pan_delay=%d volume_delay=%d pitch_delay=%d\n",
                shot_request.PanDelayTime, shot_request.VolumeDelayTime, shot_request.PitchDelayTime);
            return -1;
        }
        if (shot_request.PitchDelayTime == -2) {
            shot_request.Pitch = 0;
            shot_request.PitchDelayTime = 0;
        }
        RecvxShotControls shot_controls;
        const int controls_result = recvx_system_sound_prepare_shot_controls(&shot_request, &shot_controls);
        if (controls_result) {
            fprintf(stderr, "Event footstep SHOT controls required: result=%d pan=%d volume=%d pitch=%d pitch_delay=%d\n",
                controls_result, shot_request.Pan, shot_request.Volume, shot_request.Pitch,
                shot_request.PitchDelayTime);
            return controls_result == -2 ? -2 : -1;
        }
        const int delivery_result = recvx_system_sound_play_shot(2u, list, voice_slot, shot_controls.pan,
                                          shot_controls.volume, shot_controls.pitch);
        if (delivery_result) {
            fprintf(stderr, "Event footstep SHOT delivery required: bank=2 program=%u slot=%u\n",
                list, voice_slot);
            return delivery_result == -2 ? -2 : -1;
        }
        sound->footstep_switch[actor] = next_switch;
        if (type < 2u) *sound->random_state = staged_random;
        fprintf(stderr, "Event footstep spatial prepared: camera=%.6f,%.6f,%.6f ay=%d "
            "pan=%d volume=%d pitch=%d source_commit=device-accepted\n",
            sound->camera_position[0], sound->camera_position[1], sound->camera_position[2],
            sound->camera_angle, shot_request.Pan, shot_request.Volume, shot_request.Pitch);
        fprintf(stderr, "Event footstep SE accepted: action_id=%d type=%u floor=%u "
            "bank=2 list=%u slots=%u/%u random_pitch=%s "
            "position=%.6f,%.6f,%.6f shot_delivery=accepted spatial_lookup=prepared slot_controls=projected "
            "slot_switch=%d selected_slot=%u random=%s playback=device-submitted lifecycle=bounded-one-shot\n",
            (int)actor, type, floor, list,
            type < 2u ? 11u + 2u*actor : 6u,
            type < 2u ? 12u + 2u*actor : 6u,
            type < 2u ? "source-table" : "none",
            position[0], position[1], position[2], next_switch,
            voice_slot, type < 2u ? "committed" : "unconsumed");
        return 0;
    }
    if (request->type == 5) {
        if (enemy_sound_failure.active) return enemy_sound_failure.result;
        RecvxGameSoundContext *sound = (RecvxGameSoundContext *)context;
        const int controls = se_event_live_controls(sound, request);
        if (controls) return controls;
        /* PlayGameSe4Event case5 uses SlotNo as the sound slot, independently
         * of the enemy record/node that supplied the resolved position. */
        return recvx_game_sound_play_enemy_event(context, (unsigned)request->slot,
            request->position, (unsigned)request->sound_number);
    }
    if (request->type == 6) {
        /* CallBackGroundSeEx updates CurrentBgSeNo. The third DefBg
         * mapping is not a third element of that two-slot array. */
        if ((unsigned)request->slot >= 2u) return -2;
        RecvxGameSoundContext *sound = context;
        if (!sound || sound->source_sound_failed) return -1;
        const unsigned bg = (unsigned)request->slot;
        const int work = slot_work_index(bg);
        if (work < 0 || !MidiInfo[bg].Flag) return -1;
        int result = midi_event_live_controls(sound, request, bg, &ports[work]);
        if (!result)
            result = recvx_game_sound_background_se_on(context, (uint8_t)bg,
                (uint16_t)request->sound_number, 0);
        if (result && sound->source_sound_prefix) sound->source_sound_failed = 1u;
        return result;
    }
    if (request->type != 7) return -1;
    if ((unsigned)request->slot >= 5u || DefEvt[request->slot] < 0 ||
        DefEvt[request->slot] >= 8) return -2;
    const unsigned slot = (unsigned)DefEvt[request->slot];
    /* Preserve bhEasySESet's unopened-slot result before resolving the
       separately allocated work handle. */
    if (!MidiInfo[slot].Flag) return -1;
    /* Keep the existing native request domain; unsigned 255 is not an
     * accidental signed ListNo=-1 continuing request at this API. */
    if (((unsigned)request->sound_number&255u)>127u) return -2;
    const int work_index=slot_work_index(slot);
    if (work_index<0) return -2;
    RecvxMidiPort *port=&ports[work_index];
    if (port->port != work_index || !port->active) return -1;
    RecvxGameSoundContext *sound=(RecvxGameSoundContext *)context;
    if (!sound || sound->source_sound_failed || !room_bank.valid || sound->room_bank_state != &room_bank ||
        sound->disc != room_bank.disc || sound->room_sound_key != room_bank.key ||
        room_midi_archive_number(sound) != room_bank.archive_number) return -1;
    const int ownership=midi_play_foreign_owner(slot,(unsigned)port->port);
    if (ownership) return ownership;
    const int control_result=midi_event_live_controls(sound,request,slot,port);
    if (control_result) return midi_play_refuse(slot,0,control_result);
    const int previous_route=port->port;
    const int accepted=begin_midi_play(slot,work_index,2,(char)(request->sound_number&255u),0,-1,(RecvxGameSoundContext *)context);
    if (accepted) return accepted;
    fprintf(stderr,"bhEasySESet MIDI command accepted: type=7 event_slot=%d midi_slot=%u bank=2 list=%u "
        "flags=0x%x route=%d->%d controls_owner=live source_Play=complete playback=deferred\n",
        request->slot,slot,(unsigned)request->sound_number&255u,(unsigned)GsSlotInfoMi[slot],previous_route,port->port);
    /* The event callback is accepted once the same native driver owns the
       fixed-width start command. Source queue publication, follow-up delivery,
       worker completion and device playback remain asynchronous host state;
       returning success here lets the event PC advance as bhEasySESet does. */
    (void)port;
    return 0;
}

int recvx_game_sound_action_delivery(void *context,int number,int type,int enabled,int actor,
    const float position[3])
{
    if(number<0 || number>65535 || type!=3 || actor!=0 || enabled<0 || enabled>1 || !position)return -2;
    /* Flag0 and signed-negative ListNo request retained controls in ExPlaySe.
     * They require that source slot-control owner, never a fabricated play. */
    if(!enabled || (number&255)>127)return -1;
    return recvx_game_sound_play_footstep(context,(unsigned)type,(unsigned)number,
        (unsigned)actor,(unsigned)enabled,position);
}

int recvx_game_sound_play_action(void *context,unsigned number,unsigned enabled)
{
    if(number>65535u || enabled>1u)return -2;
    const RecvxGameSoundContext *sound=(const RecvxGameSoundContext *)context;
    if(!sound || !sound->camera_valid)return -1;
    const float *position=sound->player_position;
    for(unsigned i=0;i<3;++i)if(!isfinite(position[i]))return -2;
    return recvx_source_player_action_sound(context,(int)number,(int)enabled,position);
}

/* CallNativeEventSe uses the same fixed event slot registration, live
 * controls and original Play/FIFO owner as EasySE. No second request queue. */
static int native_event_midi_submit(RecvxGameSoundContext *sound,const SND_REQ *request)
{
    const unsigned slot=request->SlotNo;
    if(slot>=8u)return -2;
    /* Original ExPlayMidi skips every control for an unregistered slot. */
    if(!MidiInfo[slot].Flag)return 0;
    const int work=slot_work_index(slot);
    if(work<0 || !midi_control_valid(&MidiInfo[slot]))return -1;
    RecvxMidiPort *port=&ports[work];
    if(!port->active || port->port<0 || port->port>=10)return -2;
    if(!room_bank.valid || sound->room_bank_state!=&room_bank ||
        sound->disc!=room_bank.disc || sound->room_sound_key!=room_bank.key ||
        room_midi_archive_number(sound)!=room_bank.archive_number)return -1;
    const int ownership=midi_play_foreign_owner(slot,(unsigned)port->port);
    if(ownership)return ownership;
    sound->source_sound_prefix=1u;
    /* The source builder emits only immediate pan/volume and default pitch.
     * Retained flags and fade guards are evaluated by the existing helpers. */
    int result=0;
    if(request->PanDelayTime!=-1)
        result=midi_set_pan(&MidiInfo[slot],port,request->PanDelayTime==-2 ? 0.0f : (float)request->Pan);
    if(!result && request->VolumeDelayTime!=-1)
        SetVolumeMidiEx(slot,request->VolumeDelayTime==-2 ? (float)midi_default_volume : (float)request->Volume,0,0);
    if(!result) {
        port->pitch=8192;
        result=begin_midi_play(slot,work,request->BankNo,request->ListNo,request->Priority,-1,sound);
    }
    if(result)sound->source_sound_failed=1u;
    return result;
}
#include "native_event_se.inc"
int recvx_game_sound_native_event(void *context,unsigned slot,const float position[3],
    unsigned number,unsigned mode)
{
    const int refused=recvx_system_sound_control_status();
    if(refused)return refused;
    RecvxGameSoundContext *sound=context;
    if(!ready || !sound || !sound->camera_valid || sound->source_sound_failed)return -1;
    if(!position || slot>255u || number>65535u || mode>1u)return -2;
    for(unsigned axis=0;axis<3u;++axis)if(!isfinite(position[axis]))return -2;
    /* Preserve the original strict 'MaxSlotEventSe < SlotNo' drop before
     * touching SlotDef; reject the source's otherwise out-of-range lookup. */
    if((int)slot>MaxSlotEventSe)return 0;
    if(slot>=5u)return -2;
    sound->source_sound_prefix=1u;
    const int result=source_CallNativeEventSe(sound,(int)slot,position,(int)number,(int)mode);
    if(result<0)sound->source_sound_failed=1u;
    return result;
}

int recvx_game_sound_play_event(void *context, const RecvxEventGameSeRequest *request)
{
    if (!request || request->slot < 0 || request->sound_number < 0 ||
        request->sound_number > 65535) return -2;
    return recvx_game_sound_play_event_now(context, request);
}

static int port_index(SDMIDI handle)
{
    unsigned index = 0;
    if (!recvx_midi_port_resolve(ports, handle, &index)) return (int)index;
    recvx_title_required("MIDI control invalid or closed port");
}
int sdMidiOpenPort(SDMIDI *handle)
{
    if (!ready || !handle)
        recvx_title_required("MIDI control open before initialization");
    if (!recvx_midi_port_open(ports, handle)) return 0;
    recvx_title_required("MIDI control port capacity exhausted");
}
int sdMidiClosePort(SDMIDI handle)
{
    const int i = port_index(handle);
    const unsigned routed = (unsigned)ports[i].port;
    if (midi_driver_for_port(routed) ||
        (midi_delivery.valid && midi_delivery.stage != 2 && midi_delivery.source_port == routed) ||
        (midi_info & (1u << routed)) || ports[i].request != 255 ||
        ports[i].sequence_started || ports[i].sequence_cursor || midi_commands.count || midi_control_commands.count)
        recvx_title_required("MIDI port close requires driver detach before CPU release");
    if (recvx_midi_port_close(ports, handle))
        recvx_title_required("MIDI CPU port release failed");
    return 0;
}
int sdMidiSetVol(SDMIDI handle, signed char volume, int delay)
{
    const int i = port_index(handle);
    if (!ready || delay)
        recvx_title_required("sdMidiSetVol timed volume interpolation");
    // Exact immediate CPU state from ps2_sg_sd.c; -127 maps to 1, not 0.
    ports[i].volume = midi_volume_value((int)volume);
    ports[i].volume_timer = 0;
    return 0;
}
/* sdfunc.c::RequestAllStopSoundEx positive-frame branch. The source request
 * touches all registered arrays, including idle slots; the Vsync workers own
 * actual stop delivery. Preserve order and accepted prefixes on late failure. */
int recvx_game_sound_all_fade(int adx,int internal,int frames)
{
    if(!ready || frames<=0 || frames>65535)return -2;
    if(adx) {
        if(recvx_adx_runtime_all_fade_slot(0u,frames))return -1;
        if(recvx_adx_runtime_all_fade_slot(1u,frames))return -1;
        ReqFadeBgmNo=0;CurrentBgmNo=-1;
        NextBgmVolume=CurrentBgmVolume=-127;
    }
    if(internal) {
        ResetObjectSeInfo();
        for(int i=0;i<20;++i)if(recvx_source_se_fade_request(i,-1,-127,frames))return -1;
        for(int i=0;i<8;++i)midi_fade_request(&MidiInfo[i],-1,-127,frames);
        for(int i=0;i<2;++i){CurrentBgSeNo[i]=-1;ReqFadeBgSe[i]=0;}
    }
    return 0;
}
void RequestMidiFadeFunctionEx(int slot, int start, int last, int frames)
{
    if (!ready || slot < 0 || slot >= 8 || slot_work_index((unsigned)slot) < 0 ||
        !MidiInfo[slot].Flag || !midi_control_valid(&MidiInfo[slot]) ||
        start < -255 || start > 127 || last < -255 || last > 127 || frames < 0)
        recvx_title_required("RequestMidiFadeFunctionEx invalid control state");
    midi_fade_request(&MidiInfo[slot], start, last, frames);
}
void recvx_game_sound_open(void)
{
    if (ready)
        recvx_title_required("Game sound control opened twice");
    RoomSoundCaseNo = 0; /* Source BSS lifetime, not each room/reset. */
    memset(&room_case_request, 0, sizeof(room_case_request));
    memset(&player_voice_bank_receipt, 0, sizeof(player_voice_bank_receipt));
    player_voice_bank_reset_pending();
    door_bank_reset_pending();
    memset(MidiInfo, 0, sizeof(MidiInfo));
    reset_object_se_requests();
    memset(MidiHandle, 0, sizeof(MidiHandle));
    memset(ports, 0, sizeof(ports));
    sound_control_vsync_tick=0;
    midi_info = 0;
    memset(&midi_commands, 0, sizeof(midi_commands));
    midi_default_volume = 0;
    CurrentRoomFxProgNo = CurrentRoomFxLevel = 0;
    memset(&pending, 0, sizeof(pending));
    clear_room_bank();
    memset(&room_fx, 0, sizeof(room_fx));
    memset(RecvxMidiStopped, 0, sizeof(RecvxMidiStopped));
    recvx_adx_runtime_reset_session();
    recvx_sound_voice_owner_init(&voice_owner); /* Host storage only; no driver completion. */
    recvx_sound_driver_groups_init(&driver_groups);
    recvx_sound_reverb_init(&reverb_state);
    recvx_midi_effect_bus_init(&effect_bus_state);
    /* Bind only fixed-width effect-window/FxVol fields observed in the
       matching US PCSX2 v2.6.3 savestate. WetGate/DoReverb/device completion
       remain an explicit required boundary. */
    if (recvx_midi_effect_bus_bind_us_v263_profile(&effect_bus_state) !=
        RECVX_SOUND_SEQUENCE_OK)
        recvx_title_required("US v2.6.3 SPU2 effect profile failed");
    synth_step = recvx_sound_synth_step(4167);
    memset(&synth_clock, 0, sizeof(synth_clock));
    synth_timer_bound = 0;
    recvx_sound_midi_clock_init(&midi_clock, 4167);
    memset(GsSlotInfoSe, 0, sizeof(GsSlotInfoSe));
    memset(GsSlotInfoMi, 0, sizeof(GsSlotInfoMi));
    memset(GsSlotInfoAx, 0, sizeof(GsSlotInfoAx));
    StartInitScriptFlag = 0;
    RecvxSoundCommandCount = 0;
    RecvxLastSoundCommand = 0;
    SddFirstFlag = 0;
    enemy_sound_reset_session(); /* BSS0, including Prio0; never a room reset. */
    ++enemy_sound_session;
    ready = 1;
    InitMidiInfo();
    // Mirrors InitSoundProgram's eight registrations without claiming full driver init.
    for (unsigned i = 0; i < 8; ++i)
        if (RegistMidiSlot(i) != 0)
            recvx_title_required("Original MIDI slot registration failed");
    SddFirstFlag = 1;
}
void recvx_game_sound_close(void)
{
    RoomSoundCaseNo = 0;
    memset(&room_case_request, 0, sizeof(room_case_request));
    memset(&player_voice_bank_receipt, 0, sizeof(player_voice_bank_receipt));
    player_voice_bank_reset_pending();
    door_bank_reset_pending();
    memset(EnemySlotInfo, 0, sizeof(EnemySlotInfo));
    synth_timer_bound = 0;
    synth_step = 0;
    memset(&synth_clock, 0, sizeof(synth_clock));
    memset(&midi_clock, 0, sizeof(midi_clock));
    memset(&voice_owner, 0, sizeof(voice_owner));
    memset(&driver_groups, 0, sizeof(driver_groups));
    memset(&reverb_state, 0, sizeof(reverb_state));
    memset(&effect_bus_state, 0, sizeof(effect_bus_state));
    recvx_adx_runtime_reset_session();
    clear_room_bank();
    memset(&room_fx, 0, sizeof(room_fx));
    if (ready) {
        /* clear_room_bank has stopped/joined the shared output and destroyed
         * every borrowed driver. Only now may the source playback projection
         * be retired before FreeMidiSlot performs CPU owner checks. */
        midi_info = 0;
        memset(&midi_commands, 0, sizeof(midi_commands));
        memset(&midi_control_commands, 0, sizeof(midi_control_commands));
        memset(&midi_delivery, 0, sizeof(midi_delivery));
        for (unsigned i = 0; i < 8; ++i) {
            ports[i].request = 255;
            ports[i].sequence_cursor = 0;
            ports[i].sequence_started = 0;
        }
        InitMidiInfo(); // Original frees all registered ports on subsequent resets.
    }
    recvx_system_sound_stop(); /* Terminal session seam: DestroyVoice joins before source reset. */
    enemy_sound_reset_session();
    ready = 0;
    SddFirstFlag = 0;
    recvx_system_sound_control_retire(); /* Both cold owners must be closed. */
    memset(MidiHandle, 0, sizeof(MidiHandle));
    memset(RecvxMidiStopped, 0, sizeof(RecvxMidiStopped));
}

int recvx_game_sound_is_open(void)
{
    return ready != 0;
}

void recvx_game_sound_set_room_case(int number)
{
    SetRoomSoundCaseNo(number);
}

static int room_sound_request_environment(void)
{
    const uint32_t offset = room_bank.sequence.environment_offset;
    if (!room_bank.valid || !room_bank.pack ||
        room_bank.sequence.environment_size < sizeof(RM_SNDENV) ||
        offset > room_bank.size || sizeof(RM_SNDENV) > room_bank.size - offset)
        return -2;
    return recvx_game_sound_spq_environment(room_bank.pack + offset,
        room_bank.sequence.environment_size);
}

int recvx_game_sound_bank_pending(void)
{
    if (door_bank_pending.result) return door_bank_pending.result;
    if (player_voice_bank_pending.result) return player_voice_bank_pending.result;
    if (room_spq_owner.result) return room_spq_owner.result;
    return door_bank_pending.request != 0u || player_voice_bank_pending.request != 0u ||
        room_read_owner.active || room_spq_owner.active ||
        (midi_transfer.valid && midi_transfer.phase != RECVX_MIDI_TRANSFER_HOST_READY) ||
        (room_case_request.active && room_case_request.accepted);
}

int recvx_game_sound_prepare_player_voice(RecvxGameSoundContext *context)
{
    if (!ready || !context || context->source_sound_failed) return -1;
    /* A mode0 room request can own its destructive case/environment prefix
     * before atomic preparation accepts. Only its own caller may resume it. */
    if (door_bank_pending.active)
        return door_bank_pending.result ? door_bank_pending.result : RECVX_GAME_SOUND_WAITING;
    if (room_case_request.active) return RECVX_GAME_SOUND_WAITING;
    const int pending_bank = recvx_game_sound_bank_pending();
    if (pending_bank < 0) return pending_bank;
    if (pending_bank) return RECVX_GAME_SOUND_WAITING;
    return player_voice_bank_begin(context, 1u);
}

struct RecvxPlayerVoiceStage {
    RecvxGameSoundContext *context;
    unsigned source_ss_flg, profile, archive, key;
    RecvxShotBankStage *shot;
};

/* A host profile switch runs outside the game tick. Use the same IDX selector
 * and SHOT decoder as request4 without advancing shared ADXF handles. Only
 * single bank4 packs can be staged without side effects. Packs carrying
 * environment writes or multiple transfers still require the source loader. */
static int stage_live_voice_pack(RecvxPlayerVoiceStage *stage)
{
    RecvxDisc *disc = stage->context->disc;
    RecvxRange index_range, archive_range, range;
    RecvxAfs archive;
    unsigned char index[4096];
    unsigned entry = 0u;
    if (!player_voice_pack_open(disc, stage->archive, &index_range, &archive_range, &archive) ||
        !recvx_disc_read(disc, index_range, 0, index, (size_t)index_range.size) ||
        !player_voice_pack_entry(disc, &archive, index, (size_t)index_range.size,
            stage->key, &entry, &range)) return -1;
    const size_t size = (size_t)range.size;
    unsigned char *pack = malloc(size);
    if (!pack) return -1;
    int result = -1;
    unsigned headers = 0;
    if (recvx_disc_read(disc, range, 0, pack, size)) {
        uint32_t offset, bytes;
        int section = recvx_sound_spq_headers(pack, size, &headers);
        if (!section && headers == 1u) {
            section = recvx_sound_spq_section(pack, size, 2u, 4u, &offset, &bytes);
            if (!section)
                result = recvx_system_sound_stage_shot(4u, pack + offset, bytes, &stage->shot);
        }
        if (section == RECVX_SOUND_SEQUENCE_INVALID) result = -2;
    }
    free(pack);
    fprintf(stderr, "Live player voice stage: archive=MULTSPQ%u.AFS key=0x%04x entry=%u "
        "headers=%u result=%d\n", stage->archive, stage->key, entry, headers, result);
    return result;
}

int recvx_game_sound_stage_player_voice(RecvxGameSoundContext *context,
    unsigned source_ss_flg, unsigned profile, RecvxPlayerVoiceStage **output)
{
    if (!output || *output || !context || !context->disc || profile > 3u) return -2;
    if (!ready || context->source_sound_failed) return -1;
    const int pending_bank = recvx_game_sound_bank_pending();
    if (pending_bank < 0) return pending_bank;
    if (pending_bank || door_bank_pending.active || player_voice_bank_pending.active ||
        room_case_request.active) return RECVX_GAME_SOUND_WAITING;
    RecvxPlayerVoiceStage *stage = calloc(1, sizeof(*stage));
    if (!stage) return -1;
    stage->context = context;
    stage->source_ss_flg = source_ss_flg;
    stage->profile = profile;
    stage->archive = (source_ss_flg & 1u) ? 2u : 1u;
    stage->key = 0xfff0u | profile;
    /* Claire's two costumes share one bank. Keep the active PCM cache too. */
    if (!player_voice_bank_matches(context->disc, stage->archive, stage->key)) {
        const int result = stage_live_voice_pack(stage);
        if (result) {
            recvx_game_sound_discard_player_voice(stage);
            return result;
        }
    }
    *output = stage;
    return 0;
}

void recvx_game_sound_commit_player_voice(RecvxPlayerVoiceStage *stage)
{
    if (!stage) return;
    if (stage->shot) {
        /* stage_shot already checked the sound snapshot for the FX tail.
         * No service tick or sound owner change between stage and commit. */
        recvx_system_sound_commit_shot(stage->shot);
        SetRoomSoundFxLevelEx();
        player_voice_bank_publish(stage->context->disc, stage->archive, stage->key);
    }
    stage->context->source_ss_flg = stage->source_ss_flg;
    stage->context->player_id = stage->profile;
    free(stage);
}

void recvx_game_sound_discard_player_voice(RecvxPlayerVoiceStage *stage)
{
    if (!stage) return;
    recvx_system_sound_discard_shot(stage->shot);
    free(stage);
}

int recvx_game_sound_prepare_entry(RecvxGameSoundContext *context, unsigned stage, unsigned room)
{
    if (!context || !context->disc || !ready) {
        fprintf(stderr,"Sound bank prepare rejected: boundary=sound.bank-prepare caller=prepare_entry reason=context-or-ready context=%p ready=%d\n",(void*)context,(int)ready);
        return -1;
    }
    if (stage > 9 || room > 99) return -2;
    if (door_bank_pending.active)
        return door_bank_pending.result ? door_bank_pending.result : RECVX_GAME_SOUND_WAITING;
    if (player_voice_bank_pending.active)
        return player_voice_bank_pending.result ? player_voice_bank_pending.result : RECVX_GAME_SOUND_WAITING;
    if (!room_case_request.active) {
        /* The source caller checks transfer completion before starting a new
         * request. Keep an earlier room transfer and the deferred case intact. */
        if (midi_transfer.valid && midi_transfer.phase != RECVX_MIDI_TRANSFER_HOST_READY)
            return RECVX_GAME_SOUND_WAITING;
        const int sound_case = GetRoomSoundCaseNo();
        /* Original RequestRoomSoundBank adds this case, independently of
         * SYS.rcase. Preserve the destructive Get even on a rejected bank. */
        if (sound_case < 0 || sound_case > 255) return -2;
        room_case_request.disc = context->disc;
        room_case_request.archive_number = room_midi_archive_number(context);
        room_case_request.stage = stage;
        room_case_request.room = room;
        room_case_request.accepted = 0;
        room_case_request.command_waits = 0;
        source_RequestRoomSoundBank(stage, room, (unsigned)sound_case);
        fprintf(stderr, "Room sound case consumed: stage=%u room=%u case=%d key=%u owner=GetRoomSoundCaseNo\n",
            stage, room, sound_case, room_case_request.key);
    } else if (room_case_request.disc != context->disc ||
               room_case_request.archive_number != room_midi_archive_number(context) ||
               room_case_request.stage != stage || room_case_request.room != room) {
        fprintf(stderr,"Sound bank prepare rejected: boundary=sound.bank-prepare caller=prepare_entry reason=case-mismatch held=%u/%u key=%u held_archive=%u request=%u/%u archive=%u context=%p\n",
            room_case_request.stage,room_case_request.room,room_case_request.key,room_case_request.archive_number,
            stage,room,room_midi_archive_number(context),(void*)context);
        return -1;
    }
    context->room_sound_key = room_case_request.key;
    if (room_case_request.accepted) {
        if (!room_bank.valid || room_bank.disc != room_case_request.disc ||
            room_bank.archive_number != room_case_request.archive_number ||
            room_bank.key != room_case_request.key) {
            fprintf(stderr,"Sound bank prepare rejected: boundary=sound.bank-prepare caller=prepare_entry reason=accepted-bank-mismatch accepted=%u key=%u bank_valid=%u bank_key=%u bank_archive=%u context=%p\n",
                room_case_request.accepted,room_case_request.key,(unsigned)room_bank.valid,room_bank.key,room_bank.archive_number,(void*)context);
            return -1;
        }
        context->room_bank_state = &room_bank;
        return 0; /* Resource acceptance is not source transfer completion. */
    }
    const unsigned reuse = room_bank.valid && room_bank.disc == context->disc &&
        room_bank.archive_number == room_case_request.archive_number &&
        room_bank.key == room_case_request.key;
    const int result = recvx_game_sound_prepare_room(context);
    if (result) return result;
    if (!midi_transfer.valid) {
        fprintf(stderr,"Sound bank prepare rejected: boundary=sound.bank-prepare caller=prepare_entry reason=midi-transfer-invalid key=%u context=%p\n",context->room_sound_key,(void*)context);
        return -1;
    }
    if (reuse) {
        const int environment_result = room_sound_request_environment();
        if (environment_result) return environment_result;
    }
    /* Preserve the request through the real Vsync completion owner. Exact
     * ready-bank reuse has no new DMA phases, but owes its original FX tail.
     * An in-flight cache match shares FINALIZE and must not execute FX twice. */
    room_case_request.accepted = reuse &&
        midi_transfer.phase == RECVX_MIDI_TRANSFER_HOST_READY ? 2u : 1u;
    return 0;
}

int recvx_game_sound_stop_bgm2(void *context)
{
    (void)context;
    if (!ready) return -1;
    /* sdfunc.c StopBgm2 only requests departure's existing ADX fade. */
    StopBgm2();
    fprintf(stderr,"Event StopBgm2 accepted: deferred_fade=1 bgm=-1 volumes=-127/-127\n");
    return 0;
}
int recvx_game_sound_play_bgm2(void *context,int number,int volume)
{
    (void)context;
    if(!ready)return -1;
    if(number<0 || number>255 || volume < -127 || volume>0)return -2;
    PlayBgm2(number,volume);
    fprintf(stderr,"Event PlayBgm2 queued: number=%d volume=%d request=%d owner=original-sdfunc playback=arrival-owned\n",number,volume,ReqFadeBgmNo);
    return 0;
}

int recvx_game_sound_arrival_bgm(void *context)
{
    const int request=ReqFadeBgmNo,next_volume=NextBgmVolume;
    if ((request & 8) && CurrentBgmNo == -1 && CurrentBgmVolume == -127 && next_volume == -127) {
        /* StopBgm leaves the deferred restart bit set. The original AFS
         * lookup returns with no stream, then Com_ExecRoomFadeIn runs its tail. */
        const RecvxGameSoundContext *sound = context;
        if (!ready || !sound || !sound->disc) return -1;
        const int result = recvx_bgm_runtime_arrive_stopped();
        fprintf(stderr, "Room arrival BGM: result=%d request=%d track=-1 room_key=%u "
            "generation=%llu owner=Com_ExecRoomFadeIn stopped=1\n", result, request,
            sound->room_sound_key, (unsigned long long)sound->occlusion_generation);
        return result;
    }
    const int result=recvx_game_sound_play_bgm_ex(context,CurrentBgmNo,120,CurrentBgmVolume);
    if(result)return result;
    /* PlayBgmEx does not consume the deferred request. Its caller does. */
    ReqFadeBgmNo=request;NextBgmVolume=next_volume;
    return 0;
}
int recvx_game_sound_arrival_bgm_volume(int volume,int frames)
{
    return recvx_bgm_runtime_fade_volume(volume,frames);
}
static int play_background_now(void *context,const SND_REQ *request)
{
    const int refused=recvx_system_sound_control_status();
    if (refused) return refused;
    const RecvxGameSoundContext *sound=context;
    const unsigned slot=request->SlotNo;
    if(!ready || !sound || !background_bank.valid || background_bank.disc!=sound->disc)return -1;
    if(slot>=2 || request->BankNo!=3 || request->ListNo<0 || request->PanDelayTime!=-2 ||
        (request->VolumeDelayTime!=-1 && request->VolumeDelayTime!=-2) ||
        request->PitchDelayTime!=-2 || request->SpeedDelayTime!=-1 || request->FxInput!=-1)return -2;
    const int work=slot_work_index(slot);
    if(work<0 || !MidiInfo[slot].Flag || !midi_control_valid(&MidiInfo[slot]))return -2;
    SDS_INFO *info=&MidiInfo[slot]; RecvxMidiPort *port=&ports[work];
    const int pan_result=midi_set_pan(info,port,0);
    if (pan_result) return midi_play_refuse(slot,0,pan_result);
    if(request->VolumeDelayTime==-2)midi_set_volume(info,port,(float)midi_default_volume,0);
    port->pitch=8192;
    const int result=begin_midi_play(slot,work,3,request->ListNo,request->Priority,-1,NULL);
    fprintf(stderr,"Background MIDI delivery: slot=%u bank=3 list=%u result=%d bank_key=%u source=CallBackGroundSeEx\n",
        slot,(unsigned char)request->ListNo,result,background_bank.key);
    return result;
}

int recvx_game_sound_background_midi(void *context,const SND_REQ *request)
{
    if(!request || request->SlotNo>=2 || !background_bank.valid)return -1;
    return play_background_now(context,request);
}

int recvx_game_sound_arrival_background(void *context,int slot,int number,int rate)
{
    const int refused=recvx_system_sound_control_status();
    if (refused) return refused;
    if(slot<0 || slot>=2 || rate<0 || rate>32767)return -2;
    return recvx_source_background(context,(unsigned)slot,number,(short)rate);
}
int recvx_game_sound_arrival_fade(int function,int attributes,short timer)
{
    if(function!=1 || attributes!=0xa3 || timer!=120)return -2;
    return recvx_source_sound_fade(function,attributes,timer);
}
int recvx_game_sound_arrival_adx(int slot,int function,short timer)
{
    if(slot!=1 || function!=1 || timer!=120)return -1;
    return recvx_adx_runtime_voice_fade_in((uint16_t)timer);
}
int recvx_game_sound_room_arrival(void *context)
{
    const int refused=recvx_system_sound_control_status();
    if (refused) return refused;
    if(!ready || !context || recvx_adx_runtime_sleeping())return -1;
    if(MaxSlotObjectSe<0 || MaxSlotObjectSe>5 || MaxSlotEventSe<0 || MaxSlotEventSe>5)return -2;
    for(unsigned i=0;i<8;++i)
        if(!MidiInfo[i].Flag || slot_work_index(i)<0 || !midi_control_valid(&MidiInfo[i]))return -2;
    if(!MidiInfo[2].Flag || slot_work_index(2)<0 || !midi_control_valid(&MidiInfo[2]))return -1;
    const int result=recvx_source_room_fade_in(context);
    fprintf(stderr,"Room arrival source consumer: result=%d request=%d init=%d owner=Com_ExecRoomFadeIn partial_writes=retained\n",result,ReqFadeBgmNo,StartInitScriptFlag);
    return result;
}

/* A skipped cinematic removes the Vsync interval used by StopBgm.
 * Finish only a live, explicitly stopped stream at the black handoff.
 * Volume automation, queued starts and continuing tracks keep their clock. */
int recvx_game_sound_finish_skipped_bgm(void)
{
    if (CurrentBgmNo != -1 || ReqFadeBgmNo || CurrentBgmVolume != -127 || NextBgmVolume != -127)
        return 0;
    RecvxBgmFadeSnapshot fade;
    if (recvx_bgm_runtime_snapshot(&fade)) return -1;
    if (!fade.active || fade.function != 2 || fade.last != -127.0f) return 0;
    if (!ready || recvx_adx_runtime_sleeping()) return -1;
    const int result = recvx_bgm_runtime_stop(0);
    fprintf(stderr, "Door skipped BGM stop: remaining=%d result=%d owner=StopBgm\n", fade.count, result);
    return result;
}

int recvx_game_sound_stop_bgm(void *context, uint16_t rate)
{
    (void)context;
    if (!ready) return -1;
    const int result = recvx_bgm_runtime_stop(rate);
    if (result) return result;
    CurrentBgmNo = -1;
    CurrentBgmVolume = NextBgmVolume = -127;
    /* StopBgm does not alter ReqFadeBgmNo. */
    fprintf(stderr, "Event StopBgm accepted: rate=%u bgm=-1 volumes=-127/-127\n", rate);
    return 0;
}

int recvx_game_sound_movie_handoff(void)
{
    /* Title owns a separate temporary slot-0 backend. Source Title already
     * called StopAdx(0); do not claim all streams slept if that owner survived. */
    const int title_voice = recvx_title_media_has_voice();
    const int bgm_ready = recvx_bgm_runtime_can_stop();
    const int voice_ready = recvx_voice_runtime_can_stop();
    fprintf(stderr, "Movie ADX handoff preflight: ready=%d title_voice=%d sleeping=%d bgm_can_stop=%d voice_can_stop=%d\n",
            ready, title_voice, recvx_adx_runtime_sleeping(), bgm_ready, voice_ready);
    if (!ready || title_voice || recvx_adx_runtime_sleep() != 0) return -1;
    /* StopBgm(0), US ELF 0x295990: unlike InitGameSoundSystem, this does
     * not clear ReqFadeBgmNo. Host voice owners carry stream-active state. */
    CurrentBgmNo = -1;
    CurrentBgmVolume = NextBgmVolume = -127;
    fprintf(stderr, "Movie ADX source state: bgm=-1 volumes=-127/-127 sleeping=1\n");
    return 0;
}

static int room_fade_required(const char *phase,int result)
{
    if (!room_fade_failure.active) {
        room_fade_failure.active = 1u;
        room_fade_failure.result = result == -2 ? -2 : -1;
        room_fade_failure.phase = phase;
        if (room_fade_failure.context) room_fade_failure.context->source_sound_failed = 1u;
        fprintf(stderr,"Room fade REQUIRED: boundary=ROOM-FADE-OUT-SOURCE-OWNER-01 "
            "phase=%s result=%d slot=%d command=2 session=%llu room_generation=%llu "
            "room_key=%u disc=%p source_prefix=retained replay=refused\n",
            phase,room_fade_failure.result,room_fade_failure.slot,
            (unsigned long long)room_fade_failure.session,
            (unsigned long long)room_fade_failure.room_generation,
            room_fade_failure.room_key,(void *)room_fade_failure.disc);
    }
    return room_fade_failure.result;
}

/* Shared RequestSoundFade consumers check only the currently demanded operand.
 * The atomic facade has already admitted every operand on this serialized call. */
int recvx_game_sound_fade_count(int count)
{
    if (room_fade_mode == 2u) return 0;
    return count < 0 ? -2 : 0;
}

int recvx_game_sound_fade_index(int index)
{
    /* Larger counts retain each admitted earlier table item before refusal. */
    if (room_fade_mode == 2u) return 0;
    return index < 0 || index >= 5 ? -2 : 0;
}

int recvx_game_sound_fade_se(int slot,int function,short timer)
{
    if (room_fade_mode == 1u) {
        room_fade_failure.phase = "source-se";
        room_fade_failure.slot = slot;
    }
    if (room_fade_mode != 2u) {
        if (slot < 0 || slot >= 20 || (function != 1 && function != 2) ||
            timer <= 0 || timer > 2550) return -2;
        const int result = recvx_system_sound_prepare_fade_out(1u << (unsigned)slot);
        if (result) return result;
        if (function == 1 && (!isfinite(SeInfo[slot].LimitMaxVol) ||
            SeInfo[slot].LimitMaxVol < -128 || SeInfo[slot].LimitMaxVol > 127)) return -2;
    }
    RequestSeFadeFunction(slot,function,timer);
    return 0;
}

static int room_fade_midi_port(int slot)
{
    if (!ready || slot < 0 || slot >= 8) return -2;
    const int index = slot_work_index((unsigned)slot);
    if (!MidiInfo[slot].Flag || index < 0 || !midi_control_valid(&MidiInfo[slot])) return -2;
    const unsigned port = (unsigned)ports[index].port;
    if (port >= 10) return -1;
    const int live = (midi_info & (1u << port)) || ports[index].request != 255 ||
        ports[index].sequence_cursor || ports[index].sequence_started ||
        (midi_queued_port_mask(&midi_control_commands, 1u) & (1u << port)) ||
        (midi_delivery.valid && midi_delivery.stage != 2 && midi_delivery.source_port == port);
    if (live && !recvx_midi_driver_prepared(midi_driver_for_port(port))) return -1;
    return 0;
}

/* These lower services execute at the source crossing, after flag writes.
 * Unregistered source gates and idle registered ports remain distinct. */
static int user_sound_se_volume(int slot,int volume,int delay)
{
    if (slot<0 || slot>=20 || delay!=0) return -2;
    return recvx_source_se_volume((unsigned)slot,(float)volume,0,0);
}
static int user_sound_se_pan(int slot,int pan,int delay)
{
    if (slot<0 || slot>=20 || delay!=0) return -2;
    return recvx_source_se_pan((unsigned)slot,(float)pan,0);
}
static int user_sound_se_fade(int slot,int start,int last,int frames)
{
    if (slot<0 || slot>=20 || start < -255 || start>127 || last < -255 || last>127 || frames<0)
        return -2;
    /* Original request writes control work even when its port is unregistered;
     * the existing Vsync manager reaches the registered gate at delivery. */
    return recvx_source_se_fade_request(slot,start,last,frames);
}
static int user_sound_midi_volume(int slot,int volume,int delay)
{
    if (slot<0 || slot>=8 || delay!=0) return -2;
    if (!MidiInfo[slot].Flag) return 0;
    const int owner=room_fade_midi_port(slot);
    if (owner) return owner;
    const int work=slot_work_index((unsigned)slot);
    const int previous=ports[work].volume;
    /* Flag0 permits the source fade retarget/fallthrough; manager flag1 differs. */
    SetVolumeMidiEx((unsigned)slot,(float)volume,0,0);
    if (ports[work].volume!=previous) midi_control_dirty |= 1u<<(unsigned)ports[work].port;
    return 0;
}
static int user_sound_midi_pan(int slot,int pan,int delay)
{
    if (slot<0 || slot>=8 || delay!=0) return -2;
    return recvx_game_sound_source_control_pan((unsigned)slot,(float)pan);
}
static int user_sound_midi_fade(int slot,int start,int last,int frames)
{
    if (slot<0 || slot>=8 || start < -255 || start>127 || last < -255 || last>127 || frames<0 ||
        !midi_control_valid(&MidiInfo[slot])) return -2;
    midi_fade_request(&MidiInfo[slot],start,last,frames);
    return 0;
}
static int user_sound_adx_volume(int slot,int volume)
{
    if (slot!=0) return -2;
    return recvx_bgm_runtime_set_volume(volume);
}
static int user_sound_adx_fade(int slot,int start,int last,int frames)
{
    if (slot!=0) return -2;
    return recvx_bgm_runtime_fade_volume_ex(start,last,frames);
}
#include "sound_user_controls.inc"

/* PlayGameSe4Event SE controls: source flag -> volume -> pan -> play.
 * Type2 owns SeInfo[6]; type5 selects the original DefEne sound slot. Both
 * reuse the live controls consumed by the existing Vsync managers. */
static int se_event_live_controls(RecvxGameSoundContext *sound,
    const RecvxEventGameSeRequest *request)
{
    if (!sound || !sound->camera_valid || sound->source_sound_failed) return -1;
    if (request->frames < 0 || request->frames > 255 ||
        request->start_volume < -255 || request->start_volume > 0 ||
        request->last_volume < -255 || request->last_volume > 0 ||
        request->start_pan < -128 || request->start_pan > 127 ||
        request->last_pan < -128 || request->last_pan > 127) return -2;
    if (request->type != 2 && request->type != 5) return -2;
    unsigned slot = 6u;
    if (request->type == 5) {
        if ((unsigned)request->slot >= 6u || (unsigned)DefEne[request->slot] >= 20u)
            return -2;
        slot = (unsigned)DefEne[request->slot];
    }
    const unsigned flags = (request->last_volume != -1 ? 2u : 0u) |
                           (request->last_pan != -1 ? 4u : 0u);
    sound->source_sound_prefix = 1u;
    int result = source_Set3dSoundFlag(request->type,request->slot,flags);
    if (!result && request->last_volume != -1)
        result = source_SetUserSoundVolume(request->type,request->slot,request->start_volume,
            request->last_volume,request->frames);
    if (!result && request->last_pan != -1) {
        /* RequestSePanFunctionEx and the adopted MIDI request have the same
         * SDS_INFO arithmetic; checked sentinel conversion precedes writes. */
        int start = request->start_pan;
        if (start == -1)
            result = recvx_system_sound_source_float_int(SeInfo[slot].Pan,&start);
        if (!result) midi_pan_request(&SeInfo[slot],start,request->last_pan,request->frames);
    }
    if (result) sound->source_sound_failed = 1u;
    return result;
}

/* Live EasySE reuses the original flag/reset and volume bodies on the same
 * slot arrays. The copied midi_event_controls inspection never enters here. */
static int midi_event_live_controls(RecvxGameSoundContext *sound,
    const RecvxEventGameSeRequest *request,unsigned slot,RecvxMidiPort *port)
{
    if (!sound || !request || !port || slot >= 8u ||
        (request->type == 6 ? (slot >= 2u || request->slot != (int)slot) :
         (request->type != 7 || (unsigned)request->slot >= 5u || DefEvt[request->slot] != (int)slot)) ||
        !midi_control_valid(&MidiInfo[slot]) ||
        request->frames < 0 || request->frames > 255 ||
        request->start_volume < -255 || request->start_volume > 0 ||
        request->last_volume < -255 || request->last_volume > 0 ||
        request->start_pan < -128 || request->start_pan > 127 ||
        request->last_pan < -128 || request->last_pan > 127)
        return -2;
    if (!MidiInfo[slot].Flag || !port->active || sound->source_sound_failed) return -1;
    const unsigned flags = (request->last_volume != -1 ? 2u : 0u) |
                           (request->last_pan != -1 ? 4u : 0u);
    /* Identity and operand checks above are read-only. From the original
     * flag write onward, any later refusal retains the complete prefix. */
    sound->source_sound_prefix=1u;
    int result=source_Set3dSoundFlag(request->type,request->slot,flags);
    if (result) return result;
    if (request->last_volume != -1) {
        result=source_SetUserSoundVolume(request->type,request->slot,request->start_volume,
            request->last_volume,request->frames);
        if (result) return result;
    }
    /* SetUserSoundPan has no case 6. Background playback supplies its
     * own ExPlayMidi tail, including the init-script deferral. */
    if (request->type == 6) return 0;
    if (request->last_pan != -1 && (GsSlotInfoMi[slot] & 4u))
        midi_pan_request(&MidiInfo[slot],request->start_pan,request->last_pan,request->frames);
    /* Original CallNativeEventSe(mode1)/ExPlayMidi fixed-control tail. */
    result=user_sound_midi_pan((int)slot,0,0);
    if (result) return result;
    if (!(GsSlotInfoMi[slot] & 2u)) {
        result=user_sound_midi_volume((int)slot,midi_default_volume,0);
        if (result) return result;
    }
    port->pitch=8192;
    return 0;
}

int recvx_game_sound_user_control(void *context,unsigned operation,
    int type,int slot,int first,int last,int frames)
{
    RecvxGameSoundContext *sound=context;
    if (user_sound_control.active) return user_sound_control.result;
    const int refused=recvx_system_sound_control_status();
    if (refused) return refused;
    if (!ready || !sound || !sound->occlusion_generation || sound->source_sound_failed) return -1;
    user_sound_control.context=sound;
    user_sound_control.session=enemy_sound_session;
    user_sound_control.generation=sound->occlusion_generation;
    user_sound_control.operation=operation;
    user_sound_control.type=type;
    user_sound_control.slot=slot;
    user_sound_control.task_prefix=1u;
    sound->source_sound_prefix=1u;
    if (operation>2u || type<0 || type>255 || slot<0 || slot>255 ||
        (operation==0u && (first<0 || first>255)) ||
        (operation==1u && (first < -255 || first>0 || last < -255 || last>0 || frames<0 || frames>255)))
        return user_sound_required("event-operands",-2);
    const int result=operation==0u ? source_Set3dSoundFlag(type,slot,(unsigned)first) :
        operation==1u ? source_SetUserSoundVolume(type,slot,first,last,frames) : source_Reset3dSoundFlag();
    return result ? user_sound_required("source-crossing",result) : 0;
}

int recvx_game_sound_fade_midi(int slot,int function,short timer)
{
    if (room_fade_mode == 1u) {
        room_fade_failure.phase = "source-midi";
        room_fade_failure.slot = slot;
    }
    if (room_fade_mode != 2u) {
        if ((function != 1 && function != 2) || timer <= 0 || timer > 2550) return -2;
        const int result = room_fade_midi_port(slot);
        if (result) return result;
        if (function == 1 && (!isfinite(MidiInfo[slot].LimitMaxVol) ||
            MidiInfo[slot].LimitMaxVol < -255 || MidiInfo[slot].LimitMaxVol > 127)) return -2;
    }
    RequestMidiFadeFunction(slot,function,timer);
    return 0;
}

int recvx_game_sound_fade_midi_ex(int slot,int start,int last,int frames)
{
    const int result = room_fade_midi_port(slot);
    if (result) return object_source_active ? recvx_game_sound_object_required("fade-owner",result) : result;
    if (start < -255 || start > 127 || last < -255 || last > 127 || frames < 0)
        return object_source_active ? recvx_game_sound_object_required("fade-operands",-2) : -2;
    RequestMidiFadeFunctionEx(slot,start,last,frames);
    return 0;
}

int recvx_game_sound_fade_adx(int slot,int function,short timer)
{
    if (room_fade_mode == 1u) {
        room_fade_failure.phase = "source-adx";
        room_fade_failure.slot = slot;
    }
    if (room_fade_mode == 2u) {
        recvx_adx_runtime_commit_fade_out_slot(room_fade_adx_stage,(unsigned)slot);
        return 0;
    }
    if (slot < 0 || slot > 1 || timer <= 0 || timer > 2550) return -2;
    if (function == 2) return recvx_adx_runtime_fade_out(1u << (unsigned)slot,(uint16_t)timer);
    return recvx_game_sound_arrival_adx(slot,function,timer);
}

int recvx_game_sound_room_departure(void *context)
{
    RecvxGameSoundContext *sound = context;
    if (room_fade_failure.active) return room_fade_failure.result;
    if (room_fade_failure.in_flight) return room_fade_required("source-reentry",-1);
    if (!ready || !sound || !sound->occlusion_generation || sound->source_sound_failed ||
        room_fade_mode) return -1;
    room_fade_failure.context = sound;
    room_fade_failure.in_flight = 1u;
    room_fade_failure.session = enemy_sound_session;
    room_fade_failure.room_generation = sound->occlusion_generation;
    room_fade_failure.room_key = sound->room_sound_key;
    room_fade_failure.disc = sound->disc;
    room_fade_failure.slot = -1;
    room_fade_failure.phase = "source-controller";
    room_fade_failure.previous_prefix = sound->source_sound_prefix;
    sound->source_sound_prefix = 1u;
    room_fade_mode = 1u;
    const int result = recvx_source_room_fade_out();
    room_fade_mode = 0u;
    if (result) return room_fade_required(room_fade_failure.phase,result);
    RecvxLastSoundCommand = 2u;
    ++RecvxSoundCommandCount;
    return 0;
}

void recvx_game_sound_room_departure_task_result(void *context,int accepted)
{
    if (!room_fade_failure.in_flight || context != room_fade_failure.context) return;
    if (!accepted) {
        room_fade_required("caller-after-source",-1);
        return;
    }
    if (room_fade_failure.active) return;
    /* Withdraw only this call's temporary prefix. Prior source work remains. */
    room_fade_failure.context->source_sound_prefix = room_fade_failure.previous_prefix;
    room_fade_failure.in_flight = 0u;
    room_fade_failure.context = NULL;
}

static int game_sound_departure(void)
{
    if (room_fade_mode) return -1;
    if (MaxSlotObjectSe < 0 || MaxSlotObjectSe > 5 ||
        MaxSlotEventSe < 0 || MaxSlotEventSe > 5) return -2;
    unsigned attributes = 0xa3u;
    if (ReqFadeBgmNo) attributes |= 0x40u;
    if (ReqFadeBgSe[0] & 1) attributes |= 8u;
    if (ReqFadeBgSe[1] & 1) attributes |= 16u;
    unsigned midi_mask = ((attributes & 8u) ? 1u : 0u) |
                         ((attributes & 16u) ? 2u : 0u);
    for (int i = 0; i < MaxSlotObjectSe; ++i) {
        if (DefObj[i] < 0 || DefObj[i] >= 8) return -2;
        midi_mask |= 1u << (unsigned)DefObj[i];
    }
    for (int i = 0; i < MaxSlotEventSe; ++i) {
        if (DefEvt[i] < 0 || DefEvt[i] >= 8) return -2;
        midi_mask |= 1u << (unsigned)DefEvt[i];
    }
    const unsigned se_mask = 0x3fu | (1u << 11) | (1u << 12);
    const int se_ready = recvx_system_sound_prepare_fade_out(se_mask);
    if (se_ready) return se_ready;
    for (unsigned slot = 0; slot < 8; ++slot) if (midi_mask & (1u << slot)) {
        const int result = room_fade_midi_port((int)slot);
        if (result) return result;
    }
    RecvxAdxFadeOutStage adx_stage = {0};
    const int adx_ready = recvx_adx_runtime_prepare_fade_out(
        (attributes & 0x40u ? 1u : 0u) | 2u,400,&adx_stage);
    if (adx_ready) return adx_ready;
    /* All admission is complete. This independent atomic facade shares the
     * original loop and commits its call-local operands without async rechecks. */
    room_fade_adx_stage = &adx_stage;
    room_fade_mode = 2u;
    const int result = recvx_source_room_fade_out();
    room_fade_mode = 0u;
    room_fade_adx_stage = NULL;
    fprintf(stderr,"Door departure sound accepted: command=2 attributes=0x%x se_mask=0x%x "
        "midi_mask=0x%x rate=400 result=%d source_ticks=60 completion=worker-owned user_audio=unconfirmed\n",
        attributes,se_mask,midi_mask,result);
    return result;
}

int recvx_game_sound_room_arrival_door_fade(void)
{
    if (!ready || !MidiInfo[2].Flag || slot_work_index(2)<0 ||
        !midi_control_valid(&MidiInfo[2])) return -2;
    /* system.c Monitor case16 -> Com_ExecRoomFadeIn's final request.
     * Request acceptance is independent of synth/device retirement. */
    RequestMidiFadeFunction(2,2,250);
    fprintf(stderr,"Room arrival door sound: slot=2 rate=250 ticks=%d target=-127 stop=Vsync-owned bank=retained\n",
        MidiInfo[2].FadeCntMax);
    return 0;
}

int recvx_game_sound_init_object_reset(void)
{
    /* Source arrays have just reset. Revoke only their derived borrows;
     * existing immutable queue/delivery work remains owned until Stop drains. */
    reset_object_se_requests();
    memset(object_request_generation,0,sizeof(object_request_generation));
    memset(object_slot_receipt,0,sizeof(object_slot_receipt));
    return 0;
}

int recvx_game_sound_init_stop(int slot)
{
    sound_init_slot=slot;
    if (slot<3 || slot>7) return sound_init_required("stop-slot",-2);
    /* The shared low FIFO already owns every earlier accepted Start. */
    const int result=game_sound_stop_midi((unsigned)slot);
    if (result) return sound_init_required("stop-backend",result);
    RecvxMidiStopped[slot]=1u; /* Derived accepted-stop diagnostic only. */
    return 0;
}

int recvx_game_sound_command(unsigned command)
{
    if (!ready)
        return -2;
    if (command != 2 && command != 3 && command != 4)
        return -1;
    if (sound_init_failure.active) return sound_init_failure.result;
    if (command == 2) {
        const int result = game_sound_departure();
        if (result) return result;
        RecvxLastSoundCommand = command;
        ++RecvxSoundCommandCount;
        return 0;
    }
    /* SendSoundCommand queues then immediately dispatches. Keep the host
       boundary observable while preserving the source command order. */
    RecvxLastSoundCommand = command;
    ++RecvxSoundCommandCount;
    if (command == 3) {
        sound_init_task_prefix=sound_init_session_prefix=1u;
        sound_init_slot=-1;
        if (sound_init_context) sound_init_context->source_sound_prefix=1u;
        const int result=recvx_source_sound_start_init();
        return result ? sound_init_required("source-command3",result) : 0;
    } else {
        /* Com_FinishInitScript is an empty source body. The command is still
           dispatched and counted; no completion flag is invented here. */
    }
    return 0;
}

static const char *recvx_game_sound_format(const unsigned char *header, size_t size,
                                           uint64_t total_size)
{
    if (!header || size < 4)
        return "unknown";
    if (header[0] == 0 && header[1] == 0 && header[2] == 1 && header[3] == 0xba)
        return "mpeg-pack";
    /* ADX uses a big-endian 0x8000 marker. Require the fields needed by the
     * decoder boundary before exposing it as ADX; a two-byte prefix alone is
     * not evidence of a playable stream. */
    if (size < 12 || header[0] != 0x80 || header[1] != 0x00 || header[4] != 0x03)
        return "unknown";
    const unsigned header_size = ((unsigned)header[2] << 8) | header[3];
    const unsigned block_size = header[5];
    const unsigned channels = header[6];
    const unsigned sample_rate = ((unsigned)header[8] << 24) | ((unsigned)header[9] << 16) |
                                 ((unsigned)header[10] << 8) | header[11];
    if (header_size < 0x10 || header_size > total_size || block_size < 18 ||
        !channels || channels > 8 || !sample_rate)
        return "unknown";
    return "adx";
}

static int game_sound_disc_bgm(const RecvxGameSoundContext *sound, const char *archive_name,
                               int bgm_number, int fade_in_rate, int volume,
                               char *error, size_t error_size)
{
    RecvxRange archive, entry;
    RecvxAfs afs;
    if (!recvx_disc_find(sound->disc, archive_name, &archive) ||
        !recvx_afs_open(sound->disc, archive, &afs))
    {
        fprintf(stderr, "bhBgmOnEx resource required: archive=%s error=%s\n", archive_name,
                sound->disc->error);
        return -1;
    }
    if ((uint32_t)bgm_number >= afs.count)
    {
        fprintf(stderr, "bhBgmOnEx resource invalid: archive=%s entry=%d count=%u\n",
                archive_name, bgm_number, afs.count);
        return -2;
    }
    if (!recvx_afs_entry(sound->disc, &afs, (uint32_t)bgm_number, &entry) || !entry.size)
    {
        fprintf(stderr, "bhBgmOnEx resource invalid: archive=%s entry=%d error=%s\n",
                archive_name, bgm_number, sound->disc->error);
        return -2;
    }
    unsigned char header[0x400] = {};
    const size_t header_read_size = entry.size < sizeof(header) ? (size_t)entry.size : sizeof(header);
    if (!recvx_disc_read(sound->disc, entry, 0, header, header_read_size))
    {
        fprintf(stderr, "bhBgmOnEx resource required: archive=%s entry=%d read_error=%s\n",
                archive_name, bgm_number, sound->disc->error);
        return -1;
    }
    const char *format = recvx_game_sound_format(header, header_read_size, entry.size);
    fprintf(stderr,
            "bhBgmOnEx resource selected: archive=%s entry=%d size=%llu format=%s "
            "fade=%d volume=%d backend=adx\n",
            archive_name, bgm_number, (unsigned long long)entry.size, format, fade_in_rate, volume);
    return recvx_bgm_runtime_play(sound->disc, archive_name, (uint32_t)bgm_number,
                                  fade_in_rate, volume, error, error_size);
}

static int game_sound_play_bgm(void *context, int bgm_number, int fade_in_rate, int volume,
                               const uint8_t *encoded, size_t encoded_size)
{
    const RecvxGameSoundContext *sound = (const RecvxGameSoundContext *)context;
    if (!ready)
        return -1;
    if (bgm_number < 0 || fade_in_rate < 0 || fade_in_rate > 2550 ||
        volume < -255 || volume > 0)
        return -2;
    if (!sound || !sound->disc)
    {
        fprintf(stderr, "bhBgmOnEx resource required: missing sound/disc context\n");
        return -1;
    }
    const char *archive_name = encoded ? "DC/BGM.AFS" :
        ((sound->source_ss_flg & 1u) ? "BGM2.AFS" : "BGM1.AFS");
    char error[192] = {};
    const int result = encoded ?
        recvx_bgm_runtime_play_bytes(sound->disc, (uint32_t)bgm_number, fade_in_rate, volume,
            error, sizeof(error), encoded, encoded_size) :
        game_sound_disc_bgm(sound, archive_name, bgm_number, fade_in_rate, volume, error, sizeof(error));
    if (result != 0)
    {
        fprintf(stderr, "bhBgmOnEx backend %s: archive=%s entry=%d error=%s\n",
                result == -2 ? "invalid" : "required", archive_name, bgm_number,
                error[0] ? error : "audio backend unavailable");
        return result;
    }
    CurrentBgmNo = bgm_number;
    CurrentBgmVolume = volume;
    NextBgmVolume = volume;
    ReqFadeBgmNo = 0;
    return 0;
}

int recvx_game_sound_play_bgm_ex(void *context, int bgm_number, int fade_in_rate, int volume)
{
    return game_sound_play_bgm(context, bgm_number, fade_in_rate, volume, NULL, 0);
}

int recvx_game_sound_play_bgm_bytes(void *context, int bgm_number, int fade_in_rate, int volume,
                                    const uint8_t *encoded, size_t encoded_size)
{
    if (!encoded) return -2;
    return game_sound_play_bgm(context, bgm_number, fade_in_rate, volume, encoded, encoded_size);
}

int recvx_game_sound_background_se_on2(void *context, uint8_t slot,
                                       uint16_t sound_number)
{
    const int refused=recvx_system_sound_control_status();
    if (refused) return refused;
    const RecvxGameSoundContext *sound = (const RecvxGameSoundContext *)context;
    if (!ready || !sound || slot >= 2u || !room_bank.valid ||
        sound->room_bank_state != &room_bank || sound->disc != room_bank.disc ||
        sound->room_sound_key != room_bank.key ||
        room_midi_archive_number(sound) != room_bank.archive_number)
        return -1;
    if (CurrentBgSeNo[slot] != (int)sound_number) {
        ReqFadeBgSe[slot] |= 2;
        CurrentBgSeNo[slot] = (int)sound_number;
    }
    fprintf(stderr, "Event bhBGSeOn2 accepted: slot=%u sound=0x%04x "
        "source_state=published delivery=room-fade-owned playback=deferred\n",
        (unsigned)slot, (unsigned)sound_number);
    return 0;
}

int recvx_game_sound_background_se_off2(void *context, uint8_t slot)
{
    const int refused=recvx_system_sound_control_status();
    if (refused) return refused;
    const RecvxGameSoundContext *sound = (const RecvxGameSoundContext *)context;
    if (!ready || !sound || slot >= 2u || !room_bank.valid ||
        sound->room_bank_state != &room_bank || sound->disc != room_bank.disc ||
        sound->room_sound_key != room_bank.key ||
        room_midi_archive_number(sound) != room_bank.archive_number)
        return -1;
    ReqFadeBgSe[slot] = 1;
    CurrentBgSeNo[slot] = -1;
    fprintf(stderr, "Event bhBGSeOff2 accepted: slot=%u source_state=published "
        "delivery=room-fade-owned playback=deferred\n", (unsigned)slot);
    return 0;
}
static int zero(const void *data, size_t size)
{
    const unsigned char *bytes = data;
    for (size_t i = 0; i < size; ++i)
        if (bytes[i])
            return 0;
    return 1;
}
int recvx_game_sound_check(void)
{
    if (!ready || CurrentBgmNo != -1 || CurrentBgmVolume != -127 || NextBgmVolume != -127 ||
        ReqFadeBgmNo || MaxObjectReqList || MaxSlotObjectSe != 1 || MaxSlotEventSe != 4 ||
        EventVibrationMode || !zero(BgSePrmBuf, sizeof(BgSePrmBuf)) ||
        !zero(ObjectSlotInfo, sizeof(ObjectSlotInfo)) || !zero(ObjectInfo, sizeof(ObjectInfo)) ||
        !zero(&Room_SoundEnv, sizeof(Room_SoundEnv)) || !zero(&SoundCommand, sizeof(SoundCommand)))
        return 0;
    for (unsigned i = 0; i < 8; ++i)
        if (!MidiInfo[i].Flag || MidiHandle[i] != ports + i || !ports[i].active ||
            (i < 2 && (MidiInfo[i].Volume != -127 || ports[i].volume != 1 ||
                       CurrentBgSeNo[i] != -1 || ReqFadeBgSe[i])))
            return 0;
    return 1;
}
void recvx_game_sound_initialize(void)
{
    if (!ready)
        recvx_title_required("Game sound reset requires registered MIDI control ports");
    InitGameSoundSystem();
    if (!recvx_game_sound_check())
        recvx_title_required("Original game sound reset invariant failed");
    fputs("Original game sound reset: midi_ports=8 volume=-127 driver_volume=1 object_slots=1 "
          "event_slots=4\n",
          stderr);
}
int recvx_game_sound_contracts(void)
{
    for (int value=0;value<256;++value) {
        SetRoomSoundCaseNo(value);
        if (GetRoomSoundCaseNo()!=value || GetRoomSoundCaseNo()!=0) return 0;
        SetRoomSoundCaseNo(value);
        SetRoomSoundCaseNo(255-value);
        if (GetRoomSoundCaseNo()!=255-value || GetRoomSoundCaseNo()!=0) return 0;
    }
    fputs("RoomSoundCaseNo: original setter/overwrite/destructive read/256 values pass\n",stderr);
    {
        const float camera[3]={20,15,40},position[3]={23,10,50};
        for(unsigned flags=0;flags<8;++flags)for(int previous_switch=0;previous_switch<2;++previous_switch)
        for(unsigned alternate=0;alternate<2;++alternate) {
            SND_REQ request;memset(&request,0xa5,sizeof(request));int next=99;
            if(recvx_game_sound_prepare_weapon(camera,0,position,0,276,alternate,previous_switch,
                flags,-12,24,&request,&next) || request.BankNo!=1 || request.ListNo!=20 ||
                request.SlotNo!=(alternate?19u:8u+(unsigned)previous_switch) ||
                next!=(alternate?previous_switch:!previous_switch) || request.PitchDelayTime!=-2 ||
                request.PanDelayTime!=((flags&4u)?-2:0) || request.VolumeDelayTime!=((flags&2u)?-2:0))return 0;
            const SND_REQ before=request;const int saved=next;
            if(recvx_game_sound_prepare_weapon(camera,0,position,0,276,2,previous_switch,
                flags,-12,24,&request,&next)!=-2 || memcmp(&before,&request,sizeof(request)) || next!=saved)return 0;
        }
        RecvxGameSoundContext sound={0};const RecvxGameSoundContext before=sound;
        if(recvx_game_sound_play_weapon(&sound,276,0,position)!=-1 || memcmp(&sound,&before,sizeof(sound)))return 0;
        fputs("Weapon SHOT CPU: slot8/9/19/source-mode1/controls/malformed/missing-owner/atomic=pass device=unexecuted\n",stderr);
    }
    {
        RecvxMidiCommandQueue queue = {0};
        for (unsigned i = 0; i < RECVX_MIDI_COMMAND_CAPACITY; ++i) {
            RecvxMidiCommand stop = {0};
            stop.command = 0x21000000u | ((6u + i % 2u) << 16);
            if (midi_command_push(&queue, &stop) || queue.count != i + 1u) return 0;
        }
        const RecvxMidiCommandQueue full = queue;
        const RecvxMidiCommand stop = {0x21060000u, {0}};
        if (midi_command_push(&queue, &stop) != -1 || memcmp(&queue, &full, sizeof(queue))) return 0;
        for (unsigned i = 0; i < RECVX_MIDI_COMMAND_CAPACITY; ++i) {
            if (queue.entries[queue.read].command != (0x21000000u | ((6u + i % 2u) << 16))) return 0;
            queue.read = (queue.read + 1u) % RECVX_MIDI_COMMAND_CAPACITY;
            --queue.count;
        }
        if (!midi_queue_valid(&queue) || midi_command_push(&queue, &stop)) return 0;
        const RecvxMidiCommandQueue good = queue;
        queue.write = (queue.write + 1u) % RECVX_MIDI_COMMAND_CAPACITY;
        const RecvxMidiCommandQueue malformed = queue;
        if (midi_command_push(&queue, &stop) != -2 || memcmp(&queue, &malformed, sizeof(queue))) return 0;
        queue = good;
        if (midi_command_push(&queue, NULL) != -2 || memcmp(&queue, &good, sizeof(queue))) return 0;
        fputs("MIDI Stop FIFO CPU: capacity128/order/wrap/reuse/malformed/overflow-atomic=pass\n", stderr);
    }
    {
        RecvxShotAllocation source = {0}, output = {0};
        source.channel = -1;
        int cancel = 99;
        for (unsigned channel = 0; channel < 8; ++channel) {
            if (recvx_system_sound_allocate_shot(&source, 2, 0, 0, &output, &cancel) ||
                output.channel != (int)channel || cancel != -1 || output.request != 1) return 0;
            source = output;
            source.channel = -1;
            source.pending[2] = 0;
        }
        const RecvxShotAllocation before = output;
        if (recvx_system_sound_allocate_shot(&source, 2, 0, 0, &output, &cancel) != -1 ||
            memcmp(&before, &output, sizeof(output)) || cancel != -1) return 0;
        source.channel = 3;
        if (recvx_system_sound_allocate_shot(&source, 2, 1, 0, &output, &cancel) ||
            output.channel != 11 || cancel != 3 || output.pending[2] != 8) return 0;
        source = output;
        if (recvx_system_sound_allocate_shot(&source, 2, 1, 0, &output, &cancel) != -1) return 0;
        source.pending[2] = 0;
        if (recvx_system_sound_allocate_shot(&source, 2, 1, 0, &output, &cancel) ||
            output.channel != 3 || cancel != 11) return 0;
        const RecvxShotControls controls = {64,127,8192};
        uint8_t bytes[9] = {0};
        unsigned length = 99;
        const uint8_t expected[9] = {7,2,1,3,127,64,32,0,255};
        if (recvx_system_sound_encode_shot(&output, &controls, 0, bytes, sizeof(bytes), &length) ||
            length != 8 || memcmp(bytes, expected, sizeof(bytes))) return 0;
        if (recvx_system_sound_encode_shot(&output, &controls, 0, bytes, 8, &length) != -1 ||
            length != 8 || memcmp(bytes, expected, sizeof(bytes))) return 0;
        if (recvx_system_sound_encode_shot(&output, &controls, 1, bytes, sizeof(bytes), &length) ||
            length != 4 || bytes[0] != 8 || bytes[4] != 255) return 0;
        RecvxShotControls high = controls;
        high.volume = 128;
        if (recvx_system_sound_encode_shot(&output, &high, 0, bytes, sizeof(bytes), &length) ||
            length != 7 || bytes[0] != 6 || bytes[4] != 64 || bytes[7] != 255) return 0;
        RecvxShotControls decoded = {0};
        RecvxShotAllocation allocation = {0};
        if (recvx_system_sound_decode_shot(bytes, length, &allocation, &decoded) ||
            decoded.volume != 127 || decoded.pan != 64 || decoded.pitch != 8192 ||
            allocation.bank != 2 || allocation.program != 1 || allocation.channel != 3) return 0;
        bytes[0] = 8;
        if (recvx_system_sound_decode_shot(bytes, length, &allocation, &decoded) != -1 ||
            decoded.volume != 127 || allocation.channel != 3) return 0;
    }
    {
        SND_REQ request = {0};
        RecvxShotControls controls = {0};
        request.Pan = -127; request.Volume = -128; request.Pitch = -4096;
        if (recvx_system_sound_prepare_shot_controls(&request, &controls) ||
            controls.pan != 1 || controls.volume != 0 || controls.pitch != 16383) return 0;
        request.Pan = 127; request.Volume = 127; request.Pitch = -2560;
        if (recvx_system_sound_prepare_shot_controls(&request, &controls) ||
            controls.pan != 127 || controls.volume != 255 || controls.pitch != 512) return 0;
        request.Pitch = 768;
        if (recvx_system_sound_prepare_shot_controls(&request, &controls) || controls.pitch != 10496) return 0;
        request.PanDelayTime = -1;
        if (recvx_system_sound_prepare_shot_controls(&request, &controls) != -1 || controls.pitch != 10496) return 0;
        const RecvxShotControls previous = {20,40,9000};
        request.VolumeDelayTime = request.PitchDelayTime = -1;
        if (recvx_system_sound_resolve_shot_controls(&request, &previous, -127, &controls) ||
            controls.pan != 20 || controls.volume != 40 || controls.pitch != 9000) return 0;
        request.PanDelayTime = request.VolumeDelayTime = request.PitchDelayTime = -2;
        if (recvx_system_sound_resolve_shot_controls(&request, &previous, -127, &controls) ||
            controls.pan != 64 || controls.volume != 1 || controls.pitch != 8192) return 0;
        request.PanDelayTime = 1;
        if (recvx_system_sound_resolve_shot_controls(&request, &previous, -127, &controls) != -1 ||
            controls.pan != 64 || controls.volume != 1 || controls.pitch != 8192) return 0;
    }
    {
        int8_t distances[511] = {0}, pans[72] = {0}, volumes[72] = {0};
        int8_t pan = 99, volume = 98;
        distances[509] = -87;
        distances[510] = 0;
        pans[0] = -32;
        volumes[0] = -40;
        if (recvx_game_sound_spatial_lookup(510, 65535, distances, pans, volumes,
                24, 0, &pan, &volume) || pan != 0 || volume != -2) return 0;
        if (recvx_game_sound_spatial_lookup(511, 0, distances, pans, volumes,
                24, 0, &pan, &volume) || pan != -32 || volume != 127) return 0;
        if (recvx_game_sound_spatial_lookup(-1, 0, distances, pans, volumes,
                -24, 0, &pan, &volume) || volume != -125) return 0;
        if (recvx_game_sound_spatial_lookup(511, 0, distances, pans, volumes,
                24, 1, &pan, &volume) || volume != -127) return 0;
        const int8_t before_pan = pan, before_volume = volume;
        if (recvx_game_sound_spatial_lookup(0, 0, distances, pans, volumes,
                128, 0, &pan, &volume) != -2 ||
            pan != before_pan || volume != before_volume) return 0;
        for (unsigned angle = 0; angle <= 65535u; ++angle) {
            if (recvx_game_sound_spatial_lookup(510, (uint16_t)angle,
                    distances, pans, volumes, 0, 1, &pan, &volume)) return 0;
            if (angle >= 61896u && (pan != 0 || volume != 0)) return 0;
        }
        fprintf(stderr, "Spatial lookup: full angle domain, ELF padding, signed bytes, wrap and invalid atomicity pass\n");
        const float camera[3] = {0,0,0}, source[3] = {0,0,-510};
        float distance = -1;
        if (recvx_game_sound_spatial_position(camera, 0, source, 24, 0,
                &pan, &volume, &distance) || pan != 0 || volume != -2 || distance != 510) return 0;
        if (recvx_game_sound_spatial_position(camera, 65535, source, 0, 1,
                &pan, &volume, &distance) || pan != 0 || volume != 0) return 0;
        const float invalid[3] = {NAN,0,0};
        if (recvx_game_sound_spatial_position(camera, 0, invalid, 0, 0,
                &pan, &volume, &distance) != -2 || pan != 0 || volume != 0 || distance != 510) return 0;
        SND_REQ request = {0};
        int next = 99;
        if (recvx_game_sound_prepare_spatial_footstep(camera, 0, source, 0x01000000u,
                1, 0, 1, 0, 0, 6, 12, 24, &request, &next) ||
            request.Pan || request.Volume || request.PanDelayTime != -1 ||
            request.VolumeDelayTime != -1 || request.SlotNo != 14 || next != 1) return 0;
        if (recvx_game_sound_prepare_spatial_footstep(camera, 0, source, 0x01000000u,
                1, 0, 1, 0, 0, 0, 12, 24, &request, &next) ||
            request.Volume != 12 || request.Pan || request.VolumeDelayTime) return 0;
        const SND_REQ before = request;
        if (recvx_game_sound_prepare_spatial_footstep(camera, 0, source, 0,
                1, 5, 1, 0, 0, 0, 12, 24, &request, &next) != -2 ||
            memcmp(&before, &request, sizeof(before)) || next != 1) return 0;
    }
    for (unsigned type = 0; type < 4; ++type)
        for (unsigned actor = 0; actor < 3; ++actor)
            for (unsigned flags = 0; flags < 8; ++flags) {
                SND_REQ prepared = {0}; prepared.Volume = -20; prepared.Pitch = 123;
                int next = -1;
                if (recvx_game_sound_prepare_footstep(type, 4, actor, 0, 0x20000000u,
                        flags, -3, &prepared, &next) || prepared.BankNo != 2 ||
                    prepared.ListNo != (type == 2 ? 5 : 4) ||
                    prepared.SlotNo != (type < 2 ? 12 + 2 * actor : 6) ||
                    next != (type < 2 ? 1 : 0) ||
                    prepared.Pitch != (type == 0 ? 256 : type == 1 ? 768 : 123) ||
                    prepared.PitchDelayTime != (type < 2 ? 0 : -2) ||
                    prepared.Volume != (flags & 2 ? -20 : -23) ||
                    prepared.PanDelayTime != (flags & 4 ? -1 : 0) ||
                    prepared.VolumeDelayTime != (flags & 2 ? -1 : 0)) return 0;
            }
    {
        static const short expected[2][4] = {{0,256,256,0},{512,768,768,512}};
        for (unsigned type = 0; type < 2; ++type)
            for (unsigned quarter = 0; quarter < 4; ++quarter) {
                SND_REQ prepared = {0}; int next = 0;
                if (recvx_game_sound_prepare_footstep(type, 0, 2, 1,
                        quarter * 0x20000000u, 0, 0, &prepared, &next) ||
                    prepared.Pitch != expected[type][quarter] || next || prepared.SlotNo != 15)
                    return 0;
            }
        SND_REQ unchanged = {0}, prepared = unchanged;
        int next = 7;
        if (recvx_game_sound_prepare_footstep(0, 5, 1, 0, 0, 0, 0, &prepared, &next) != -2 ||
            next != 7 || memcmp(&prepared, &unchanged, sizeof(prepared))) return 0;
        const int invalid_switches[3] = {-1, 2, INT_MAX};
        for (unsigned i = 0; i < 3; ++i)
            if (recvx_game_sound_prepare_footstep(0, 0, 0, invalid_switches[i],
                    0, 0, 0, &prepared, &next) != -2 || next != 7 ||
                memcmp(&prepared, &unchanged, sizeof(prepared))) return 0;
    }
    for(unsigned number=0;number<=65535u;++number) {
        SND_REQ action={0};action.Pitch=321;int next=-1;
        if(recvx_game_sound_prepare_footstep(3,number,0,1,0,0,0,&action,&next) ||
            action.BankNo!=2 || action.SlotNo!=6 ||
            (unsigned char)action.ListNo!=(number&255u) || action.Pitch!=321 ||
            action.PitchDelayTime!=-2 || next!=1)return 0;
    }
    {
        SND_REQ action={0};int next=-1;
        if(recvx_game_sound_prepare_footstep(3,534,0,1,0,0,0,&action,&next) ||
            action.ListNo!=22)return 0;
        const SND_REQ before=action;next=7;
        if(recvx_game_sound_prepare_footstep(3,65536,0,1,0,0,0,&action,&next)!=-2 ||
            memcmp(&before,&action,sizeof(action)) || next!=7)return 0;
    }
    puts("Source action/footstep request tail: actor slots, all65536 action IDs, sound534->bank2/list22/slot6, pitch, controls and invalid atomicity pass");
    static const unsigned char mpeg_header[4] = {0, 0, 1, 0xba};
    static const unsigned char adx_header[16] = {
        0x80, 0x00, 0x00, 0x10, 0x03, 0x12, 0x02, 0x00,
        0x00, 0x00, 0xbb, 0x80, 0x00, 0x00, 0x00, 0x00};
    static const unsigned char fake_adx[4] = {0x80, 0x00, 0x00, 0x10};
    if (strcmp(recvx_game_sound_format(mpeg_header, sizeof(mpeg_header), sizeof(mpeg_header)),
               "mpeg-pack") ||
        strcmp(recvx_game_sound_format(adx_header, sizeof(adx_header), sizeof(adx_header)), "adx") ||
        strcmp(recvx_game_sound_format(fake_adx, sizeof(fake_adx), sizeof(fake_adx)), "unknown") ||
        strcmp(recvx_game_sound_format(adx_header, 9, 9), "unknown"))
        return 0;
    recvx_game_sound_open();
    {
        /* Generated source slot registration must resolve dynamic first-free
         * handles too. Verify control ticks before restoring the boot order. */
        const unsigned order[8] = {7, 2, 5, 0, 6, 1, 4, 3};
        for (unsigned slot = 0; slot < 8; ++slot) FreeMidiSlot(slot);
        for (unsigned i = 0; i < 8; ++i) {
            if (RegistMidiSlot(order[i]) || slot_work_index(order[i]) != (int)i) return 0;
        }
        SetVolumeMidi2(2, -60.0f, 0);
        if (ports[1].volume != 68 || ports[2].volume != 127) return 0;
        RequestMidiFadeFunctionEx(2, -60, -40, 2);
        const SDMIDI saved_handle = MidiHandle[3];
        MidiHandle[3] = MidiHandle[2];
        SDS_INFO saved_info[8]; struct RecvxMidiPort saved_work[RECVX_MIDI_WORK_COUNT];
        memcpy(saved_info, MidiInfo, sizeof(saved_info)); memcpy(saved_work, ports, sizeof(saved_work));
        if (recvx_game_sound_tick() != -2 || memcmp(saved_info, MidiInfo, sizeof(saved_info)) ||
            memcmp(saved_work, ports, sizeof(saved_work))) return 0;
        MidiHandle[3] = saved_handle;
        if (recvx_game_sound_tick() || MidiInfo[2].Volume != -50 || ports[1].volume != 78 ||
            recvx_game_sound_tick() || MidiInfo[2].Volume != -40 || ports[1].volume != 88 ||
            ports[2].volume != 127) return 0;
        for (unsigned slot = 0; slot < 8; ++slot) FreeMidiSlot(slot);
        for (unsigned slot = 0; slot < 8; ++slot)
            if (RegistMidiSlot(slot)) return 0;
        InitMidiInfo();
        for (unsigned slot = 0; slot < 8; ++slot)
            if (RegistMidiSlot(slot)) return 0;
        fputs("MIDI slot binding contracts: generated-registration nonsequential=true "
            "slot2=work1 routed_port1 controls=handle-resolved atomic-tick=pass\n", stderr);
    }
    {
#define CONTROL_CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "MIDI control contract failed at line %d\n", __LINE__); return 0; } } while (0)
        struct RecvxMidiPort source = ports[4], output = source;
        source.volume = 7; source.pan = 13; source.pitch = 42; source.volume_timer = 9;
        SDS_INFO info = {0}, output_info = {0};
        info.Flag = 1;
        RecvxEventGameSeRequest request = {0};
        request.type = 7; request.slot = 3;
        CONTROL_CHECK(midi_event_controls(&request, &info, &source, &output_info, &output) == 0);
        CONTROL_CHECK(output.volume == 127 && output.pan == 64 && output.pitch == 8192 &&
            output.volume_timer == 0 && output_info.FadeFunc == 2 && output_info.PanFunc == 1 &&
            output_info.FadeCntMax == 0 && output_info.PanCntMax == 0 && source.volume == 7);
        CONTROL_CHECK(midi_controls_tick(&output_info, &output, &output_info, &output) == 0);
        CONTROL_CHECK(output_info.FadeFunc == 0 && output_info.PanFunc == 0 &&
            output_info.FadeCntMax == -1 && output_info.PanCntMax == -1);
        CONTROL_CHECK(midi_controls_tick(&output_info, &output, &output_info, &output) == 0);
        /* Frame zero keeps old speeds; requests must not invent a reset. */
        info.VolSpeed = -3; info.PanSpeed = 5;
        request.start_volume = -60; request.last_volume = -20;
        request.start_pan = -20; request.last_pan = 30;
        CONTROL_CHECK(midi_event_controls(&request, &info, &source, &output_info, &output) == 0);
        CONTROL_CHECK(output_info.FadeFunc == 1 && output_info.VolSpeed == -3 &&
            output_info.Volume == -60 && output_info.PanSpeed == 5 && output_info.Pan == 0);
        CONTROL_CHECK(midi_controls_tick(&output_info, &output, &output_info, &output) == 0 &&
            output_info.Volume == -20 && output_info.Pan == 30 && output.volume == 108 &&
            output.pan == 79 && output_info.FadeFunc == 0 && output_info.PanFunc == 0);
        /* The frame count becomes zero before completion; it completes below zero.
           ExPlayMidi resets Pan AFTER PanSpeed is calculated from StartPan. */
        info = (SDS_INFO){0}; info.Flag = 1;
        request.start_volume = -80; request.last_volume = -40;
        request.start_pan = -32; request.last_pan = 32; request.frames = 2;
        CONTROL_CHECK(midi_event_controls(&request, &info, &source, &output_info, &output) == 0);
        CONTROL_CHECK(output_info.VolSpeed == -20 && output_info.PanSpeed == -32 &&
            output_info.Volume == -80 && output_info.Pan == 0);
        const int volumes[3] = {-60, -40, -40}, pans[3] = {32, 64, 32};
        for (int i = 0; i < 3; ++i) {
            CONTROL_CHECK(midi_controls_tick(&output_info, &output, &output_info, &output) == 0);
            CONTROL_CHECK(output_info.Volume == volumes[i] && output_info.Pan == pans[i] &&
                output_info.FadeCntMax == 1-i && output_info.PanCntMax == 1-i &&
                output_info.FadeFunc == (i < 2 ? 1 : 0) && output_info.PanFunc == (i < 2 ? 1 : 0));
        }
        /* With no user requests, FadeFunc2 blocks the center-pan reset and
           SetVolumeMidiEx uses the stored Volume. Preserve the source gate. */
        request.last_volume = request.last_pan = -1;
        info.FadeFunc = 2; info.Volume = -33; info.Pan = 25;
        CONTROL_CHECK(midi_event_controls(&request, &info, &source, &output_info, &output) == 0 &&
            output.pan == 13 && output.volume == 95 && output_info.Pan == 25);
        /* Invalid input, a closed port and stop-on-fade must preserve outputs. */
        const SDS_INFO saved_info = output_info;
        const struct RecvxMidiPort saved_port = output;
        request.frames = 256;
        CONTROL_CHECK(midi_event_controls(&request, &info, &source, &output_info, &output) == -2 &&
            !memcmp(&saved_info, &output_info, sizeof(saved_info)) &&
            !memcmp(&saved_port, &output, sizeof(saved_port)));
        request.frames = 0; source.active = 0;
        CONTROL_CHECK(midi_event_controls(&request, &info, &source, &output_info, &output) == -1 &&
            !memcmp(&saved_info, &output_info, sizeof(saved_info)) &&
            !memcmp(&saved_port, &output, sizeof(saved_port)));
        source.active = 1; info.VolLast = -127;
        CONTROL_CHECK(midi_controls_tick(&info, &source, &output_info, &output) == -1 &&
            !memcmp(&saved_info, &output_info, sizeof(saved_info)) &&
            !memcmp(&saved_port, &output, sizeof(saved_port)));
        unsigned stop_intent = 99;
        CONTROL_CHECK(midi_controls_stage(&info, &source, &output_info, &output, &stop_intent) == 0 &&
            stop_intent == 1 && output_info.Volume == -127 && output_info.FadeFunc == 0 &&
            output.volume == 1);
        struct RecvxMidiPort fade_ports[8] = {0};
        fade_ports[2] = source; fade_ports[2].port = 6;
        fade_ports[5] = source; fade_ports[5].port = 7;
        RecvxMidiCommandQueue fade_queue = {0}, fade_output = {0};
        fade_queue.read = fade_queue.write = 127;
        CONTROL_CHECK(midi_fade_stops_stage(&fade_queue, fade_ports, (1u<<2)|(1u<<5), &fade_output) == 0 &&
            fade_output.count == 2 && fade_output.write == 1 &&
            fade_output.entries[127].command == 0x21060000u &&
            fade_output.entries[0].command == 0x21070000u);
        const RecvxMidiCommandQueue saved_fade_queue = fade_output;
        fade_queue = (RecvxMidiCommandQueue){0}; fade_queue.count = fade_queue.write = 127;
        CONTROL_CHECK(midi_fade_stops_stage(&fade_queue, fade_ports, (1u<<2)|(1u<<5), &fade_output) == -1 &&
            !memcmp(&saved_fade_queue, &fade_output, sizeof(fade_output)));
        fade_queue.write = 126;
        CONTROL_CHECK(midi_fade_stops_stage(&fade_queue, fade_ports, 0, &fade_output) == -2 &&
            !memcmp(&saved_fade_queue, &fade_output, sizeof(fade_output)));
        fputs("MIDI terminal fade contracts: intent/register1/order/wrap/overflow/malformed=pass\n", stderr);
        struct RecvxMidiPort changed_ports[8];
        memcpy(changed_ports, fade_ports, sizeof(changed_ports));
        changed_ports[2].volume = 68; changed_ports[2].pan = 64;
        changed_ports[2].pitch = 8192;
        changed_ports[5].volume = 88; changed_ports[5].pan = 64;
        changed_ports[5].pitch = 8192;
        fade_queue = (RecvxMidiCommandQueue){0}; fade_queue.read = fade_queue.write = 127;
        CONTROL_CHECK(midi_changed_controls_stage(&fade_queue, fade_ports, changed_ports,
            (1u<<2)|(1u<<5), &fade_output) == 0 && fade_output.count == 2 &&
            fade_output.entries[127].command == 0x27060000u &&
            fade_output.entries[127].data[0] == 68 && fade_output.entries[0].command == 0x27070000u &&
            fade_output.entries[0].data[0] == 88);
        const RecvxMidiCommandQueue saved_changes = fade_output;
        fade_queue = (RecvxMidiCommandQueue){0}; fade_queue.count = fade_queue.write = 127;
        CONTROL_CHECK(midi_changed_controls_stage(&fade_queue, fade_ports, changed_ports,
            (1u<<2)|(1u<<5), &fade_output) == -1 &&
            !memcmp(&fade_output, &saved_changes, sizeof(fade_output)));
        fade_queue = (RecvxMidiCommandQueue){0}; changed_ports[5].pan = 128;
        CONTROL_CHECK(midi_changed_controls_stage(&fade_queue, fade_ports, changed_ports,
            (1u<<2)|(1u<<5), &fade_output) == -2 &&
            !memcmp(&fade_output, &saved_changes, sizeof(fade_output)));
        CONTROL_CHECK(midi_changed_controls_stage(&fade_queue, fade_ports, changed_ports, 0,
            &fade_output) == 0 && !fade_output.count);
        fputs("MIDI changed controls contracts: order/wrap/overflow/invalid-pan/inactive=pass\n", stderr);
        /* Tick all live slots transactionally. A later slot's required stop
           must not publish an earlier slot's successful fade step. */
        SDS_INFO live_info[8]; struct RecvxMidiPort live_ports[RECVX_MIDI_WORK_COUNT];
        memcpy(live_info, MidiInfo, sizeof(live_info)); memcpy(live_ports, ports, sizeof(live_ports));
        RequestMidiFadeFunctionEx(0, -80, -40, 2);
        RequestMidiFadeFunctionEx(7, 0, -127, 0);
        ports[7].sequence_started = 1; // Live work without a driver must reject.
        struct RecvxMidiPort pending_ports[RECVX_MIDI_WORK_COUNT]; memcpy(pending_ports, ports, sizeof(pending_ports));
        SDS_INFO before_tick[8]; memcpy(before_tick, MidiInfo, sizeof(before_tick));
        CONTROL_CHECK(recvx_game_sound_tick() == -1 &&
            !memcmp(before_tick, MidiInfo, sizeof(before_tick)) && !memcmp(pending_ports, ports, sizeof(pending_ports)));
        MidiInfo[7] = live_info[7];
        ports[7] = live_ports[7];
        CONTROL_CHECK(recvx_game_sound_tick() == 0 && MidiInfo[0].Volume == -60 && ports[0].volume == 68);
        memcpy(MidiInfo, live_info, sizeof(live_info)); memcpy(ports, live_ports, sizeof(live_ports));
        fputs("MIDI event controls: source-order/zero-frame/timed/tick/atomicity=pass\n", stderr);
#undef CONTROL_CHECK
    }
    {
        unsigned char pack[64] = {0};
        /* Pointer-free synthetic MIDI program envelope: header at 16, body at
           32. The audit only stages bounded offsets and fixed-width checksums. */
        pack[0] = 16; pack[4] = 16; pack[8] = 32; pack[12] = 16;
        RecvxMidiBankCache cache = {0};
        cache.pack = pack; cache.size = sizeof(pack); cache.valid = 1;
        cache.sequence.program_offset = 0; cache.sequence.program_size = 48;
        cache.sequence.sequence_size = 12; cache.sequence.sequence_offset = 48;
        RecvxMidiTransferAudit audit = {0};
        if (stage_midi_transfer(&cache, &audit) != 0 || !audit.valid ||
            audit.phase != RECVX_MIDI_TRANSFER_SEQUENCE_DMA || audit.bank != 2 ||
            audit.header_size != 16 || audit.body_size != 16 ||
            audit.body_remaining != 16 || audit.body_done != 0)
        {
            return 0;
        }
        const RecvxMidiTransferAudit saved = audit;
        pack[8] = 60;
        if (stage_midi_transfer(&cache, &audit) != -2 ||
            memcmp(&audit, &saved, sizeof(audit)))
            return 0;
    }
    {
        struct RecvxMidiPort source = {1, 127, 64, 8192, 255, 2, 0, 0, -1, 0, 0, 0};
        struct RecvxMidiPort staged;
        memset(&staged, 0xA5, sizeof(staged));
        if (midi_play_stage(&source, 2, 7, 3, &staged) != 0 ||
            staged.port != 8 || staged.bank != 2 || staged.sequence != 7 ||
            staged.priority != source.priority || staged.sequence_cursor != 0 ||
            staged.sequence_started != 0 || staged.request != 1 ||
            source.port != 2 || source.request != 255)
            return 0;
        struct RecvxMidiPort saved = staged;
        source.priority = 77;
        if (midi_play_stage(&source, 2, 7, 255, &staged) != 0 || staged.priority != 77)
            return 0;
        saved = staged;
        if (midi_play_stage(&source, 128, 7, 3, &staged) != -2 ||
            memcmp(&staged, &saved, sizeof(staged)))
            return 0;
        source.port = 8;
        if (midi_play_stage(&source, 2, 7, 3, &staged) != 0 || staged.port != 9)
            return 0;
        source.port = 9;
        if (midi_play_stage(&source, 2, 7, 3, &staged) != 0 || staged.port != 2)
            return 0;
    }
    {
        struct RecvxMidiPort source = {1, 127, 64, 8192, 1, 4, 0, 2, 0, 0, 0, 0};
        struct RecvxMidiPort staged = {0};
        unsigned short info = 0;
        RecvxMidiCommandQueue queue = {0}, out_queue = {0};
        if (midi_server_stage(&source, info, &queue, &staged, &info, &out_queue) != 0 ||
            staged.request != 255 || info != (1u << 4) || out_queue.count != 2 ||
            out_queue.entries[0].command != 0x2004027fu ||
            out_queue.entries[0].data[0] != 0 ||
            out_queue.entries[1].command != 0x27040000u ||
            out_queue.entries[1].data[0] != 127 || out_queue.entries[1].data[1] != 64 ||
            out_queue.entries[1].data[2] != 0 || out_queue.entries[1].data[3] != 64)
            return 0;
        const RecvxMidiCommandQueue saved_queue = out_queue;
        const struct RecvxMidiPort saved_port = staged;
        unsigned short saved_info = info;
        queue.count = RECVX_MIDI_COMMAND_CAPACITY;
        if (midi_server_stage(&source, info, &queue, &staged, &info, &out_queue) != -1 ||
            memcmp(&staged, &saved_port, sizeof(staged)) || info != saved_info ||
            memcmp(&out_queue, &saved_queue, sizeof(out_queue)))
            return 0;
        source.request = 254;
        queue.count = 0;
        info = 0;
        if (midi_server_stage(&source, info, &queue, &staged, &info, &out_queue) != 0 ||
            staged.request != 255 || info != (1u << 4) || out_queue.count != 0)
            return 0;
        /* Active maintenance emits only CHG, and supports input/output aliasing. */
        if (midi_server_stage(&staged, info, &out_queue, &staged, &info, &out_queue) ||
            out_queue.count != 1 || out_queue.entries[0].command != 0x27040000u)
            return 0;
        source.request = 1;
        for (unsigned test = 0; test < 7; ++test) {
            queue = (RecvxMidiCommandQueue){0};
            source.port = 4; source.volume_timer = 0;
            int expected = -2;
            if (test == 0) { queue.count = 127; queue.write = 127; expected = -1; }
            if (test == 1) queue.read = 128;
            if (test == 2) queue.write = 1; /* inconsistent ring */
            if (test == 3) source.port = -1;
            if (test == 4) source.port = 16; /* must not alias bit 0 */
            if (test == 5) source.port = 255; /* unopened source sentinel */
            if (test == 6) { source.volume_timer = 1; expected = -1; }
            const struct RecvxMidiPort before_port = staged;
            const RecvxMidiCommandQueue before_queue = out_queue;
            const unsigned short before_info = info;
            if (midi_server_stage(&source, info, &queue, &staged, &info, &out_queue) != expected ||
                memcmp(&before_port, &staged, sizeof(staged)) || before_info != info ||
                memcmp(&before_queue, &out_queue, sizeof(out_queue))) return 0;
        }
        /* A two-command request can wrap the ring without overwriting live entries. */
        queue = (RecvxMidiCommandQueue){0}; queue.read = queue.write = 127;
        source.port = 4; source.volume_timer = 0;
        if (midi_server_stage(&source, 0, &queue, &staged, &info, &out_queue) ||
            out_queue.read != 127 || out_queue.write != 1 || out_queue.count != 2 ||
            out_queue.entries[127].command != 0x2004027fu ||
            out_queue.entries[0].command != 0x27040000u) return 0;
        const uint8_t request_bytes[] = {0x20,4,2,127,0,0xff};
        const uint8_t change_bytes[] = {0x27,4,0,0,127,64,0,64,0xff};
        uint8_t encoded[9] = {0}; unsigned length = 99;
        if (midi_command_encode(&out_queue.entries[127], encoded, sizeof(encoded), &length) ||
            length != 5 || memcmp(encoded, request_bytes, sizeof(request_bytes))) return 0;
        if (midi_command_encode(&out_queue.entries[0], encoded, sizeof(encoded), &length) ||
            length != 8 || memcmp(encoded, change_bytes, sizeof(change_bytes))) return 0;
        for (unsigned capacity = 0; capacity <= 8; ++capacity) {
            if (midi_command_encode(&out_queue.entries[0], encoded, capacity, &length) != -3 ||
                length != 8 || memcmp(encoded, change_bytes, sizeof(change_bytes))) return 0;
        }
        for (unsigned pitch = 0; pitch < 16384; ++pitch) {
            const RecvxMidiCommand change = midi_bgm_change(4, 127, 64, (int)pitch);
            if (change.data[2] != pitch % 128 || change.data[3] != pitch / 128) return 0;
        }
        /* sdSysServer's MIDI worker consumes the ring only after the EE-side
           request staging.  Verify the host transaction advances req/info and
           leaves the source queue empty without claiming IOP delivery. */
        RecvxMidiCommandQueue worker_input = out_queue;
        struct RecvxMidiPort worker_ports[RECVX_MIDI_WORK_COUNT] = {0};
        worker_ports[4] = source;
        worker_ports[4].port = 4;
        worker_ports[4].active = 1;
        unsigned short worker_info = 0;
        RecvxSoundDriverGroups worker_groups;
        recvx_sound_driver_groups_init(&worker_groups);
        RecvxMidiCommandQueue worker_output = {0};
        struct RecvxMidiPort worker_next[RECVX_MIDI_WORK_COUNT] = {0};
        RecvxSoundDriverGroups worker_groups_next = {0};
        unsigned worker_count = 0;
        if (midi_server_worker_stage(&worker_input, worker_ports, worker_info,
                                     &worker_groups, &worker_output, worker_next,
                                     &worker_info, &worker_groups_next,
                                     &worker_count) != 0 || worker_count != 2 ||
            worker_output.count != 0 || worker_info != (1u << 4) ||
            worker_next[4].request != 255 || worker_next[4].volume != 127 ||
            worker_next[4].pan != 64 || worker_next[4].pitch != 8192)
            return 0;
        if (worker_groups_next.volume[4] != 256 ||
            memcmp(&worker_groups, &worker_groups_next, sizeof(worker_groups)))
            return 0;
        /* Stop clears only the worker's target bit after ordered consumption;
         * unrelated ports and source input remain untouched. */
        RecvxMidiCommandQueue stop_queue = {0};
        RecvxMidiCommand stop_command = {0};
        stop_command.command = 0x21040000u;
        if (midi_command_push(&stop_queue, &stop_command)) return 0;
        const RecvxMidiCommandQueue saved_stop_queue = stop_queue;
        struct RecvxMidiPort stop_ports[RECVX_MIDI_WORK_COUNT];
        memcpy(stop_ports, worker_next, sizeof(stop_ports));
        const struct RecvxMidiPort saved_other = stop_ports[3];
        unsigned short stop_info = (1u << 4) | (1u << 3);
        RecvxMidiCommandQueue stop_output = {0};
        if (midi_server_worker_stage(&stop_queue, stop_ports, stop_info, &worker_groups,
                &stop_output, worker_next, &stop_info, &worker_groups_next, &worker_count) ||
            stop_info != (1u << 3) || worker_count != 1 || stop_output.count ||
            worker_next[4].request != 255 ||
            memcmp(&saved_other, &worker_next[3], sizeof(saved_other)) ||
            memcmp(&saved_stop_queue, &stop_queue, sizeof(stop_queue))) return 0;
        /* Controls changed during WaitStop must survive completion. */
        stop_ports[4].volume = 19;
        stop_ports[4].pan = 23;
        stop_ports[4].pitch = 9012;
        stop_ports[3].volume = 71;
        struct RecvxMidiPort expected_stop[RECVX_MIDI_WORK_COUNT];
        memcpy(expected_stop, stop_ports, sizeof(expected_stop));
        expected_stop[4].request = 255;
        stop_info = (1u << 4) | (1u << 3);
        commit_midi_stop_port(stop_ports, &stop_info, 4, 255);
        if (stop_info != (1u << 3) ||
            memcmp(expected_stop, stop_ports, sizeof(stop_ports))) return 0;
        /* A delayed Play/CHG must not restore unrelated source ports or bits.
         * Exercise both a newly active port and a port stopped during wait. */
        for (unsigned test = 0; test < 2; ++test) {
            struct RecvxMidiPort live[RECVX_MIDI_WORK_COUNT], expected[RECVX_MIDI_WORK_COUNT];
            memcpy(live, worker_ports, sizeof(live));
            live[4].volume = 47;
            live[4].pan = 64;
            live[4].pitch = 9123;
            live[4].volume_timer = 2;
            live[3].volume = 19;
            live[3].pan = 23;
            live[3].pitch = 9012;
            live[3].request = 1;
            live[7].sequence = 12;
            live[7].request = 254;
            memcpy(expected, live, sizeof(expected));
            expected[4].bank = worker_next[4].bank;
            expected[4].sequence = worker_next[4].sequence;
            expected[4].request = worker_next[4].request;
            unsigned short live_info = test ? (1u << 7) : (1u << 3);
            const unsigned short expected_info = live_info | (1u << 4);
            const unsigned short stale_info = test ? (1u << 3) | (1u << 4) : (1u << 4);
            commit_midi_play_port(live, &live_info, 4, &worker_next[4], stale_info);
            if (live_info != expected_info || memcmp(live, expected, sizeof(live))) return 0;
        }
        fputs("Event MIDI Play publication contracts: target-metadata latest-controls/activity-preserved=pass\n", stderr);
        /* Unknown commands and invalid payloads are rejected atomically. */
        RecvxMidiCommandQueue bad_queue = worker_input;
        bad_queue.entries[bad_queue.read].command = 0x99000000u;
        RecvxMidiCommandQueue bad_out = {0};
        struct RecvxMidiPort bad_ports[RECVX_MIDI_WORK_COUNT];
        memcpy(bad_ports, worker_ports, sizeof(bad_ports));
        unsigned short bad_info = worker_info;
        RecvxSoundDriverGroups bad_groups = worker_groups;
        const RecvxMidiCommandQueue bad_saved = bad_queue;
        if (midi_server_worker_stage(&bad_queue, worker_ports, worker_info,
                                     &worker_groups, &bad_out, bad_ports,
                                     &bad_info, &bad_groups, &worker_count) != -1 ||
            memcmp(&bad_queue, &bad_saved, sizeof(bad_queue)) || bad_out.count ||
            bad_info != worker_info || memcmp(bad_ports, worker_ports, sizeof(bad_ports)) ||
            memcmp(&bad_groups, &worker_groups, sizeof(bad_groups)))
            return 0;
        fputs("MIDI command contracts: encoding/pitch16384/ring/overflow/invalid/alias/atomicity=pass\n", stderr);
    }
    const int initial_bgm_number = CurrentBgmNo;
    {
        SDS_INFO saved_info[8];
        struct RecvxMidiPort saved_ports[RECVX_MIDI_WORK_COUNT];
        unsigned char saved_flags[8];
        memcpy(saved_info, MidiInfo, sizeof(saved_info));
        memcpy(saved_ports, ports, sizeof(saved_ports));
        memcpy(saved_flags, GsSlotInfoMi, sizeof(saved_flags));
        RecvxEventGameSeRequest request = {0};
        request.type = 7; request.slot = 3; request.sound_number = 512;
        if (recvx_game_sound_play_event(NULL, &request) != -1 ||
            memcmp(saved_info, MidiInfo, sizeof(saved_info)) ||
            memcmp(saved_ports, ports, sizeof(saved_ports)) ||
            memcmp(saved_flags, GsSlotInfoMi, sizeof(saved_flags))) return 0;
        request.slot = 5;
        if (recvx_game_sound_play_event(NULL, &request) != -2) return 0;
    }
    {
        uint32_t random_state = 0x12345678u;
        RecvxGameSoundContext sound = {0};
        sound.camera_valid = 1; sound.random_state = &random_state;
        sound.footstep_switch[0] = 1;
        const RecvxGameSoundContext saved_sound = sound;
        const SND_REQ saved_request = RequestInfo;
        RecvxEventGameSeRequest request = {0};
        request.type = 1;
        if (recvx_game_sound_play_event(&sound, &request) != -1 ||
            random_state != 0x12345678u || memcmp(&sound, &saved_sound, sizeof(sound)) ||
            memcmp(&RequestInfo, &saved_request, sizeof(RequestInfo))) return 0;
        request.floor_type = 5;
        if (recvx_game_sound_play_event(&sound, &request) != -2 ||
            random_state != 0x12345678u || memcmp(&sound, &saved_sound, sizeof(sound))) return 0;
        if(recvx_game_sound_play_action(&sound,534,1)!=-1 ||
            recvx_game_sound_play_action(&sound,534,0)!=-1 ||
            recvx_game_sound_play_action(&sound,255,1)!=-1 ||
            recvx_game_sound_play_action(&sound,534,2)!=-2 ||
            recvx_game_sound_play_action(NULL,534,1)!=-1 ||
            random_state!=0x12345678u || memcmp(&sound,&saved_sound,sizeof(sound)) ||
            memcmp(&RequestInfo,&saved_request,sizeof(RequestInfo)))return 0;
        request.floor_type = 0; request.slot = 3;
        if (recvx_game_sound_play_event(&sound, &request) != -2 ||
            random_state != 0x12345678u || memcmp(&sound, &saved_sound, sizeof(sound))) return 0;
    }
    const int initial_bgm_volume = CurrentBgmVolume;
    if (recvx_game_sound_play_bgm_ex(NULL, 7, 30, -45) != -1 ||
        recvx_game_sound_play_bgm_ex(NULL, -1, 30, -45) != -2 ||
        CurrentBgmNo != initial_bgm_number || CurrentBgmVolume != initial_bgm_volume)
        return 0;
    for (unsigned i = 0; i < 8; ++i)
        if (RegistMidiSlot(i) != 1 || ports[i].volume != 127 || ports[i].pan != 64 ||
            ports[i].pitch != 8192 || ports[i].request != 255)
            return 0;
    {
        const int saved_max = MaxSlotObjectSe;
        MaxSlotObjectSe = 3; ResetObjectSeInfo(); reset_object_se_requests();
        const float position[3] = {6.0f, 0.0f, 13.0f};
        /* Full pool, duplicate update, middle/last removal and re-registration.
         * Original retirement must not compact across the array boundary. */
        for (int i = 0; i < 16; ++i)
            if (recvx_game_sound_register_object(i, position, 518 + i, 2)) return 0;
        if (MaxObjectReqList != 16 || recvx_game_sound_register_object(7, position, 518, 3) ||
            MaxObjectReqList != 16 || ObjectInfo[7].Prio != 3) return 0;
        if (recvx_game_sound_release_object(NULL, 7) || MaxObjectReqList != 15 ||
            ObjectInfo[7].ReqFlag || ObjectInfo[7].SlotNo != -1) return 0;
        for (unsigned i = 0; i < 15; ++i)
            if (ObjectReqList[i] != (i < 7 ? i : i + 1)) return 0;
        if (recvx_game_sound_release_object(NULL, 7) || MaxObjectReqList != 15 ||
            recvx_game_sound_register_object(7, position, 518, 0) || MaxObjectReqList != 16 ||
            ObjectReqList[15] != 7 || recvx_game_sound_release_object(NULL, 7) || MaxObjectReqList != 15) return 0;
        /* Mode0 search retains FindFlag/slot identity. Stop uses DefObj3..5,
         * distinct from bhSeOff's reversed event slot mapping. */
        for (unsigned slot = 0; slot < 3; ++slot) {
            memset(ObjectSlotInfo, 0, sizeof(ObjectSlotInfo));
            ObjectSlotInfo[slot].Flag = 1; ObjectSlotInfo[slot].ObjectNo = 0;
            ObjectSlotInfo[slot].FindFlag = 23;
            const ObjectSlot saved = ObjectSlotInfo[slot];
            if (recvx_game_sound_register_object(0, position, 518, 0) ||
                recvx_game_sound_release_object(NULL, 0) ||
                memcmp(&saved, &ObjectSlotInfo[slot], sizeof(saved))) return 0;
            const unsigned port = slot + 3;
            const struct RecvxMidiPort saved_port = ports[port];
            if (recvx_game_sound_register_object(0, position, 518, 0)) return 0;
            ports[port].sequence_started = 1; /* Missing active backend remains required. */
            if (recvx_game_sound_release_object(NULL, 0) != -1 || ObjectInfo[0].ReqFlag ||
                ObjectInfo[0].SlotNo != -1 || SearchPlayingObjectSeEx(0, 0) != (int)slot) return 0;
            for (int i = 0; i < MaxObjectReqList; ++i) if (ObjectReqList[i] == 0) return 0;
            ports[port] = saved_port;
        }
        const int saved_count = MaxObjectReqList;
        for (unsigned number = 16; number < 256; ++number)
            if (recvx_game_sound_release_object(NULL, (uint8_t)number) != -2 ||
                MaxObjectReqList != saved_count) return 0;
        ResetObjectSeInfo(); reset_object_se_requests(); MaxSlotObjectSe = saved_max;
        fputs("Object SE original family: pool16/duplicate/removal/reentry/slot3..5/required-partial-writes=pass\n", stderr);
    }
    {
        static const unsigned slot_def[5] = {7, 6, 5, 4, 3};
        const int saved_max = MaxSlotEventSe;
        MaxSlotEventSe = 4;
        for (unsigned slot = 0; slot < 5; ++slot) {
            const unsigned index = slot_def[slot];
            const struct RecvxMidiPort saved_port = ports[index];
            const RecvxMidiDelivery saved_delivery = midi_delivery;
            const RecvxMidiCommandQueue saved_commands = midi_commands;
            const RecvxMidiCommandQueue saved_controls = midi_control_commands;
            const unsigned short saved_midi_info = midi_info;
            if (recvx_game_sound_stop_event(NULL, (uint8_t)slot) != 0 ||
                memcmp(&saved_port, &ports[index], sizeof(saved_port))) return 0;
            /* Real skip stops unopened port7 while port6 owns a command.
             * Test all handoff stages and retained completion independently. */
            for (unsigned stage = 0; stage < 5; ++stage) {
                midi_delivery.valid = 1;
                midi_delivery.stage = stage;
                midi_delivery.source_port = index == 6 ? 7 : 6;
                const RecvxMidiDelivery other_delivery = midi_delivery;
                if (recvx_game_sound_stop_event(NULL, (uint8_t)slot) != 0 ||
                    memcmp(&other_delivery, &midi_delivery, sizeof(other_delivery)) ||
                    memcmp(&saved_port, &ports[index], sizeof(saved_port)) ||
                    memcmp(&saved_commands, &midi_commands, sizeof(saved_commands)) ||
                    memcmp(&saved_controls, &midi_control_commands, sizeof(saved_controls)) ||
                    midi_info != saved_midi_info) return 0;
                midi_delivery.source_port = index;
                const RecvxMidiDelivery selected_delivery = midi_delivery;
                if (recvx_game_sound_stop_event(NULL, (uint8_t)slot) != (stage == 2 ? 0 : -1) ||
                    memcmp(&selected_delivery, &midi_delivery, sizeof(selected_delivery)) ||
                    memcmp(&saved_port, &ports[index], sizeof(saved_port))) return 0;
            }
            midi_delivery = saved_delivery;
            midi_info = (unsigned short)(saved_midi_info | (1u << index));
            if (recvx_game_sound_stop_event(NULL, (uint8_t)slot) != -1 ||
                midi_info != (saved_midi_info | (1u << index)) ||
                memcmp(&saved_port, &ports[index], sizeof(saved_port))) return 0;
            midi_info = saved_midi_info;
            ports[index].request = 1;
            if (recvx_game_sound_stop_event(NULL, (uint8_t)slot) != -1 ||
                ports[index].request != 1) return 0;
            ports[index] = saved_port;
            ports[index].sequence_started = 1;
            if (recvx_game_sound_stop_event(NULL, (uint8_t)slot) != -1 ||
                ports[index].sequence_started != 1) return 0;
            ports[index] = saved_port;
        }
        for (unsigned slot = 5; slot < 256; ++slot)
            if (recvx_game_sound_stop_event(NULL, (uint8_t)slot) != 0) return 0;
        MaxSlotEventSe = saved_max;
        fputs("Event SE stop contracts: idle/pending/active/slot-map/state-preservation "
              "other-port-delivery/retained-completion/selected-port-rollback=pass\n", stderr);
    }
    {
        for (unsigned slot = 0; slot < 2; ++slot) {
            const SDS_INFO saved = MidiInfo[slot];
            const struct RecvxMidiPort saved_port = ports[slot];
            CurrentBgSeNo[slot] = 17;
            if (recvx_game_sound_background_se_off(NULL,(uint8_t)slot,0) ||
                CurrentBgSeNo[slot] != -1 || memcmp(&saved,&MidiInfo[slot],sizeof(saved)) ||
                memcmp(&saved_port,&ports[slot],sizeof(saved_port))) return 0;
            CurrentBgSeNo[slot] = 17;ports[slot].sequence_started = 1;
            if (recvx_game_sound_background_se_off(NULL,(uint8_t)slot,0) != -1 ||
                CurrentBgSeNo[slot] != 17 || !ports[slot].sequence_started) return 0;
            ports[slot] = saved_port;
            if (recvx_game_sound_background_se_off(NULL,(uint8_t)slot,20) ||
                CurrentBgSeNo[slot] != -1 || MidiInfo[slot].FadeFunc != 2 ||
                MidiInfo[slot].FadeCntMax != 6 || MidiInfo[slot].VolLast != -127) return 0;
            MidiInfo[slot] = saved;
            const SDS_INFO before = MidiInfo[slot];
            if (recvx_game_sound_background_se_off(NULL,2,0) != -2 ||
                memcmp(&before,&MidiInfo[slot],sizeof(before))) return 0;
        }
        fputs("Background SE Stop: slot0/1/idle/live-required/fade-count/invalid-atomic=pass\n",stderr);
    }
    for (int value = -128; value <= 127; ++value)
    {
        SetVolumeMidi2(0, (float)value, 0);
        if (MidiInfo[0].Volume != (float)value ||
            ports[0].volume != (value < 0 ? value + 128 : 127))
            return 0;
    }
    memset(BgSePrmBuf, 0xA5, sizeof(BgSePrmBuf));
    memset(ObjectSlotInfo, 0xA5, sizeof(ObjectSlotInfo));
    memset(ObjectInfo, 0xA5, sizeof(ObjectInfo));
    memset(&Room_SoundEnv, 0xA5, sizeof(Room_SoundEnv));
    memset(&SoundCommand, 0xA5, sizeof(SoundCommand));
    CurrentBgmNo = CurrentBgmVolume = NextBgmVolume = ReqFadeBgmNo = 99;
    MaxObjectReqList = EventVibrationMode = 99;
    CurrentBgSeNo[0] = CurrentBgSeNo[1] = ReqFadeBgSe[0] = ReqFadeBgSe[1] = 99;
    if (CustomMidiSlotDef(2, 3) || MaxSlotObjectSe != 2 || MaxSlotEventSe != 3 ||
        CustomMidiSlotDef(3, 3) != 1 || MaxSlotObjectSe != 1 || MaxSlotEventSe != 4 ||
        CustomMidiSlotDef(4, 0) != 1 || MaxSlotObjectSe != 1 || MaxSlotEventSe != 4)
        return 0;
    if (recvx_sound_driver_group_set(&driver_groups, 4, 1, 123)) return 0;
    recvx_game_sound_initialize();
    recvx_game_sound_initialize();
    /* Game room/reset logic is not driver lifetime. Preserve driver controls. */
    if (driver_groups.volume[4] != 123) return 0;
    recvx_game_sound_close();
    uint16_t closed_group = 777;
    if (recvx_sound_driver_group_value(&driver_groups, 4, &closed_group) !=
        RECVX_SOUND_SEQUENCE_REQUIRED || closed_group != 777) return 0;
    for (unsigned i = 0; i < 8; ++i)
        if (ports[i].active || ports[i].volume != 127 || ports[i].pan != 64 ||
            ports[i].pitch != 0 || ports[i].request != 255 || MidiInfo[i].Flag)
            return 0;
    recvx_game_sound_open();
    if (driver_groups.volume[4] != 256 || driver_groups.routes[4][0] != 16) return 0;
    recvx_game_sound_initialize();
    memset(ObjectInfo, 0xA5, sizeof(ObjectInfo));
    memset(GsSlotInfoSe, 0xA5, sizeof(GsSlotInfoSe));
    memset(GsSlotInfoMi, 0xA5, sizeof(GsSlotInfoMi));
    memset(GsSlotInfoAx, 0xA5, sizeof(GsSlotInfoAx));
    if (recvx_game_sound_command(3) != 0)
        return 0;
    if (StartInitScriptFlag != 1 || MaxObjectReqList != 0 || MaxSlotObjectSe != 1 ||
        MaxSlotEventSe != 4 || !zero(ObjectInfo, sizeof(ObjectInfo)) ||
        !zero(GsSlotInfoSe, sizeof(GsSlotInfoSe)) || !zero(GsSlotInfoMi, sizeof(GsSlotInfoMi)) ||
        !zero(GsSlotInfoAx, sizeof(GsSlotInfoAx)) || !RecvxMidiStopped[3] ||
        !RecvxMidiStopped[7] || RecvxSoundCommandCount != 1 || RecvxLastSoundCommand != 3)
        return 0;
    if (recvx_game_sound_command(4) != 0 || RecvxSoundCommandCount != 2 ||
        RecvxLastSoundCommand != 4 || recvx_game_sound_command(2) != -2)
        return 0;
    {
        RecvxDisc disc = {0};
        RecvxGameSoundContext sound = {0};
        RecvxBgmFadeSnapshot fade = {0};
        unsigned playing = 0;
        sound.disc = &disc;
        if (recvx_game_sound_play_bgm2(&sound, 29, -45) ||
            recvx_game_sound_stop_bgm(&sound, 0) || ReqFadeBgmNo != 8 ||
            recvx_game_sound_play_bgm_ex(&sound, -1, 120, -127) != -2 ||
            recvx_game_sound_arrival_bgm(&sound) || ReqFadeBgmNo != 8 ||
            CurrentBgmNo != -1 || CurrentBgmVolume != -127 || NextBgmVolume != -127 ||
            recvx_bgm_runtime_snapshot(&fade) || fade.active || fade.function != 1 ||
            fade.count != 21 || fade.volume != -127.0f || fade.last != -107.0f ||
            recvx_adx_runtime_play_flag(0, &playing) || playing != 1u ||
            recvx_adx_runtime_monitor() || recvx_adx_runtime_play_flag(0, &playing) || playing)
            return 0;
    }
    recvx_game_sound_close();
    if (recvx_game_sound_command(3) != -2 ||
        recvx_game_sound_play_bgm_ex(NULL, 7, 30, -45) != -1)
        return 0;
    recvx_game_sound_open();
    recvx_game_sound_initialize();
    recvx_game_sound_close();
    return 1;
}
void recvx_game_sound_required_test(int fade)
{
    recvx_game_sound_open();
    if (fade)
    {
        RequestMidiFadeFunctionEx(0, 0, -127, 0);
        ports[0].sequence_started = 1; // Required live borrower, not an idle Stop.
        if (recvx_game_sound_tick() == -1)
            recvx_title_required("MIDI fade completion StopMidi backend required");
    }
    else
        SetVolumeMidi2(0, -127, 1);
    recvx_title_required("MIDI required-service test unexpectedly returned");
}
