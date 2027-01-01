#include "versions/ps2/runtime/event_runtime.h"
#include "versions/ps2/runtime/event_room_motion.h"
#include "game/bit_flags.h"
#include "game/input_gate.h"
#include "game/event_timer.h"
#include "game/map_busy.h"
#include "game/camera_gate.h"
#include "versions/ps2/runtime/player_collision.h"
#include "versions/ps2/runtime/actor_graph_room_api.h"
#include "versions/ps2/runtime/weapon_fire.h"

#include <stdio.h>
#include <string.h>
#include <math.h>
#include <limits.h>

#include <stdlib.h>

static uint32_t read32(const unsigned char *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}

static unsigned read16(const unsigned char *p)
{
    return (unsigned)p[0] | (unsigned)p[1]<<8;
}

/* Preserve source pointer arithmetic while borrowing the current room's
 * one mutable collision owner. Missing work stays required; bad addresses
 * remain malformed at the instruction that actually dereferences them. */
static int event_collision_record(RecvxEventRuntime *r, unsigned group,
    unsigned index, RecvxRoomCollisionRecord **record)
{
    const int result = recvx_room_collision_resolve(r ? r->room : NULL, group, index, record);
    if (!result) return 0;
    return result == RECVX_ROOM_REQUIRED || result == RECVX_ROOM_BAD_ARGUMENT ? -2 : -1;
}

static int event_item_set_collision_flag(RecvxEventRuntime *r, unsigned index, int enabled)
{
    /* The original cursor has consumed all six bytes, but execute still owns the opcode PC. */
    const int result = recvx_room_item_set_collision_flag(r->room, index, enabled, r->data + r->pc);
    if (!result) return 0;
    return result == RECVX_ROOM_REQUIRED || result == RECVX_ROOM_BAD_ARGUMENT ? -2 : -1;
}

/* bhItmCk borrows these fields only when the original branch reaches them.
 * An absent/short flags binding stays required as in the prior 0x0e path. */
static int event_item_flag_word(RecvxEventRuntime *r, unsigned kind,
    unsigned word, uint32_t **value)
{
    RecvxEventFlags *flags = &r->flags[kind];
    *value = NULL;
    if (!flags->words || word >= flags->count) {
        snprintf(r->error, sizeof(r->error),
            "bhItmCk flags%u word%u owner required", kind, word);
        return -2;
    }
    *value = &flags->words[word];
    return 0;
}

/* Initialization keeps its existing room admission and malformed short
 * flags binding, unlike the pickup path's required short binding. */
static int event_item_set_flag_word(RecvxEventRuntime *r, unsigned word, uint32_t **value)
{
    const RecvxEventFlags *flags = &r->flags[7];
    *value = NULL;
    if (!r->room || !flags->words) return -2;
    if (word >= flags->count) return -1;
    *value = &flags->words[word];
    return 0;
}

static int event_item_work(RecvxEventRuntime *r, unsigned index,
    RecvxRoomEntityState **work)
{
    *work = NULL;
    if (!r->room) return -2;
    if (index >= r->room->item_count || index >= RECVX_ROOM_RUNTIME_MAX_ITEMS) {
        snprintf(r->error, sizeof(r->error), "%s item%u invalid",
            r->opcode == 0x23u ? "bhItmSetCk" : "bhItmCk", index);
        return -1;
    }
    *work = &r->room->item_state[index];
    return 0;
}

/* bhCineSet borrows each SYS field only when its source branch reaches it.
 * A missing owner retains the consumed cursor and all earlier source writes. */
static int event_cine_flag_word(RecvxEventRuntime *r, unsigned kind, uint32_t **value)
{
    RecvxEventFlags *flags = &r->flags[kind];
    *value = NULL;
    if (!flags->words || !flags->count) {
        snprintf(r->error, sizeof(r->error), "bhCineSet flags%u word0 owner required", kind);
        return -2;
    }
    *value = &flags->words[0];
    return 0;
}

static int event_cine_scalar(RecvxEventRuntime *r, unsigned current, float **value)
{
    *value = current ? r->cinema_current : r->cinema_target;
    if (!*value) {
        snprintf(r->error, sizeof(r->error), "bhCineSet cinema %s owner required",
            current ? "current" : "target");
        return -2;
    }
    return 0;
}

/* Capture at acceptance, before the scheduler moves to another task/PC. */
static void subtitle_voice_context(RecvxEventRuntime *r,
                                   const char *kind, uint16_t voice_number, uint32_t opcode_pc)
{
    if (!r) return;
    RecvxVoiceRuntimeSnapshot snapshot = {0};
    const int snapshot_result = r && r->voice_snapshot ?
        r->voice_snapshot(r->voice_snapshot_context, &snapshot) : -1;
    const unsigned event_id = r && r->task >= 0 && r->task < 16 ?
        r->tasks[r->task].event_id : 0u;
    memset(&r->voice_cue, 0, sizeof(r->voice_cue));
    if (snapshot_result == 0 && snapshot.voice_number == voice_number &&
        r->task >= 0 && r->task < 16 && r->room) {
        r->voice_cue.voice_generation = snapshot.generation;
        r->voice_cue.room_generation = r->room->actor_graph_generation;
        r->voice_cue.archive = r->text_archive_entry;
        r->voice_cue.event_id = event_id;
        r->voice_cue.script_pc = opcode_pc;
        r->voice_cue.voice_number = voice_number;
        r->voice_cue.task = (uint8_t)r->task;
        r->voice_cue.valid = 1;
        /* bhMessageSet often precedes VoiceOn in the same source tick. Bind
         * that accepted message to the replacement voice before presentation. */
        if(r->message_cue.valid && r->message_cue.task==(uint8_t)r->task &&
           r->message_cue.event_id==event_id && r->message &&
           r->message->presentation_ticks==0 && r->message_cue.script_pc<opcode_pc &&
           opcode_pc-r->message_cue.script_pc<=32u) {
            r->message_cue.voice_generation=snapshot.generation;
            r->message_cue.voice_sample_origin=snapshot.played_samples;
            r->message_cue.voice_clock=1;
        }
    }
    fprintf(stderr,
        "Subtitle voice cue: kind=%s stage=%u room=%u case=%u event_id=0x%x "
        "task=%d script_pc=0x%x message_index=%u voice_number=%u "
        "room_generation=%llu voice_generation=%llu snapshot=%d "
        "active=%u paused=%u started=%u ended=%u cue_captured=%u\n",
        kind ? kind : "unknown", r ? (unsigned)r->stage : 0u,
        r ? (unsigned)r->room_number : 0u, r ? (unsigned)r->room_case : 0u,
        event_id, r ? r->task : -1, r ? opcode_pc : 0u,
        r && r->message ? r->message->index : 0u, (unsigned)voice_number,
        (unsigned long long)(r && r->room ? r->room->actor_graph_generation : 0u),
        (unsigned long long)snapshot.generation, snapshot_result,
        (unsigned)snapshot.active, (unsigned)snapshot.paused,
        (unsigned)snapshot.started, (unsigned)snapshot.ended,
        (unsigned)r->voice_cue.valid);
}

/* Borrow the accepted room-record mapping for one instruction only. Source
 * setters can write hidden/inactive work; allocation flags are not admission. */
static int event_effect_reject(RecvxEventRuntime *r, unsigned record,
    int32_t slot, int result, const char *reason)
{
    if (!r) return result;
    snprintf(r->error,sizeof(r->error),"effect work at EVT+0x%x: %s",r->pc,reason);
    fprintf(stderr,"Native boundary failure: boundary=event.effect.work caller=%s "
        "stage=%u room=%u case=%u generation=%llu effect_generation=%llu "
        "tick=%u task=%d event=%u script_pc=0x%x room_offset=0x%x "
        "record=%u slot=%d result=%d reason=%s partial_writes=retained replay=refused\n",
        r->opcode==0xd2u?"bhEffLinkOffsetSet":r->opcode==0xaau?"bhEffUVSet2":
        r->opcode==0x64u?"bhPlCtr/Player128":r->opcode==0x43u?"bhEffDispSet":r->opcode==0x88u?"bhEffUVSet":r->opcode==0xadu?"bhEffTypeSet":"bhEffModeSet",
        (unsigned)r->stage,(unsigned)r->room_number,(unsigned)r->room_case,
        (unsigned long long)(r->room?r->room->actor_graph_generation:0u),
        (unsigned long long)(r->effects?r->effects->actor_slot_generation:0u),
        r->timer,r->task,r->task>=0 && r->task<16?(unsigned)r->tasks[r->task].event_id:0u,
        r->pc,r->room_offset,record,slot,result,reason);
    return result;
}

static int event_effect_work(RecvxEventRuntime *r, unsigned record,
    RecvxEffectInstance **work)
{
    *work=NULL;
    if (!r || !r->room || !r->effects || !r->room->effects_bound)
        return event_effect_reject(r,record,-1,-2,"accepted room effect owner required");
    if (r->room->effect_pool && r->room->effect_pool!=r->effects)
        return event_effect_reject(r,record,-1,-2,"room effect pool identity changed");
    if (r->room->effect_count>sizeof(r->room->effects)/sizeof(r->room->effects[0]) ||
        record>=r->room->effect_count)
        return event_effect_reject(r,record,-1,-1,"effect record invalid");
    const int32_t slot=r->room->effects[record].slot;
    if (slot<0 || slot>=RECVX_EFFECT_INSTANCE_CAPACITY)
        return event_effect_reject(r,record,slot,-1,"effect slot invalid");
    *work=&r->effects->instances[slot];
    return 0;
}

/* At bhEffDispSet's original eff/sys->efid dereference. A source
 * reservation is never redirected through an optional derived-view callback.
 * Existing native/weapon/weather paths retain their current scalar import. */
static int event_effect_display_work(RecvxEventRuntime *r, unsigned record,
    unsigned display, uint32_t **status, uint32_t **view)
{
    *status=NULL;*view=NULL;
    if(!r || !r->room)
        return event_effect_reject(r,record,-1,-2,"effect display room owner required");
    if(r->room->effect_count>sizeof(r->room->effects)/sizeof(r->room->effects[0]) ||
       record>=r->room->effect_count)
        return event_effect_reject(r,record,-1,-1,"effect display record invalid");
    /* The public native callback does not require a PS2 pool. Preserve that
     * path when no source pool is bound, but never mask a lost source borrow. */
    if(r->set_effect_display && (!r->effects || !r->room->effects_bound)) {
        if((r->effects && r->effects->actor_slot_owner) ||
           (r->room->effect_pool && r->room->effect_pool->actor_slot_owner))
            return event_effect_reject(r,record,-1,-2,"effect display source pool borrow lost");
        const int result=r->set_effect_display(r->set_effect_display_context,record,display);
        if(result)return event_effect_reject(r,record,-1,result==-2?-1:-2,
            "effect display callback refused");
        return 1;
    }
    RecvxEffectInstance *effect;
    const int admission=event_effect_work(r,record,&effect);
    if(admission)return admission;
    *view=&effect->status_flags;
    if(effect->native_owner==RECVX_EFFECT_NATIVE_OWNER_ACTOR ||
       effect->native_owner==RECVX_EFFECT_NATIVE_OWNER_SOURCE_FIRE) {
        char detail[160]={0};
        const int result=recvx_room_actor_graph_event_effect_status(r->room,r->effects,
            record,status,detail,sizeof(detail));
        if(result)return event_effect_reject(r,record,r->room->effects[record].slot,
            result==RECVX_ROOM_BAD_ARGUMENT?-1:-2,
            detail[0]?detail:"effect display source owner required");
    } else if(r->set_effect_display) {
        const int result=r->set_effect_display(r->set_effect_display_context,record,display);
        if(result)return event_effect_reject(r,record,r->room->effects[record].slot,
            result==-2?-1:-2,"effect display callback refused");
        return 1; /* The explicitly installed native owner accepted the write. */
    } else *status=&effect->status_flags;
    return 0;
}

/* At the original efid access, after the complete four-byte decoder. */
static int event_effect_mode_work(RecvxEventRuntime *r, const unsigned char *cursor,
    unsigned record, uint8_t **mode, uint8_t **view)
{
    r->pc=(uint32_t)(cursor-r->data);
    *mode=NULL;*view=NULL;
    RecvxEffectInstance *effect;
    const int admission=event_effect_work(r,record,&effect);
    if(admission)return admission;
    *view=&effect->mode1;
    if(effect->native_owner==RECVX_EFFECT_NATIVE_OWNER_ACTOR ||
       effect->native_owner==RECVX_EFFECT_NATIVE_OWNER_SOURCE_FIRE) {
        char detail[160]={0};
        const int result=recvx_room_actor_graph_event_effect_mode_work(r->room,r->effects,
            record,mode,detail,sizeof(detail));
        if(result)return event_effect_reject(r,record,r->room->effects[record].slot,
            result==RECVX_ROOM_REQUIRED?-2:-1,
            detail[0]?detail:"effect mode source owner required");
    } else *mode=&effect->mode1; /* Existing native lanes import this byte. */
    return 0;
}

static int event_effect_uv_work(RecvxEventRuntime *r, unsigned record,
    RecvxEffectInstance **work)
{
    const int admission=event_effect_work(r,record,work);
    if (admission) return admission;
    /* Other source families publish quad_uv as a derived view. A successful
     * write here must reach the authoritative work, never only that view. */
    if ((*work)->native_owner!=RECVX_EFFECT_NATIVE_OWNER_NONE) {
        *work=NULL;
        return event_effect_reject(r,record,r->room->effects[record].slot,-2,
            "source-owned effect UV bridge required");
    }
    return 0;
}

/* The THL surface consumes pvp UVs from the same slot as bhEff111. */
static int event_screen_uv_work(RecvxEventRuntime *r, const unsigned char *cursor,
    unsigned record, RecvxScreenVertex **vertices)
{
    r->pc=(uint32_t)(cursor-r->data);
    RecvxEffectInstance *work;
    const int result=event_effect_uv_work(r,record,&work);
    if(result)return result;
    if(work->id!=111u)
        return event_effect_reject(r,record,r->room->effects[record].slot,-2,
            "screen effect pvp owner required");
    *vertices=work->screen_vertices;
    return 0;
}

/* Resolve the authoritative type after the original decoder consumes all operands. */
static int event_effect_type_work(RecvxEventRuntime *r,unsigned record,
    uint16_t **type,uint16_t **view)
{
    RecvxEffectInstance *work;
    const int admission=event_effect_work(r,record,&work);
    if(admission)return admission;
    *view=&work->type;
    if(work->native_owner==RECVX_EFFECT_NATIVE_OWNER_ACTOR ||
       work->native_owner==RECVX_EFFECT_NATIVE_OWNER_SOURCE_FIRE) {
        const int result=recvx_room_actor_graph_event_effect_type_work(r->room,r->effects,record,type);
        if(result)return event_effect_reject(r,record,r->room->effects[record].slot,
            result==RECVX_ROOM_BAD_ARGUMENT?-1:-2,"effect type source owner required");
    } else if(work->native_owner==RECVX_EFFECT_NATIVE_OWNER_NONE ||
              work->native_owner==RECVX_EFFECT_NATIVE_OWNER_WEAPON_FIRE) {
        *type=*view;
    } else return event_effect_reject(r,record,r->room->effects[record].slot,-2,
        "source-owned effect type bridge required");
    return 0;
}

static int event_effect_link_offset_work(RecvxEventRuntime *r, unsigned record,
    RecvxEffectInstance **view, float *axis[3])
{
    const int admission=event_effect_work(r,record,view);
    if(admission)return admission;
    const int32_t slot=r->room->effects[record].slot;
    const unsigned owner=(*view)->native_owner;
    if(owner==RECVX_EFFECT_NATIVE_OWNER_NONE) {
        for(unsigned i=0;i<3u;++i)axis[i]=&(*view)->link_offset[i];
        return 0;
    }
    if(owner==RECVX_EFFECT_NATIVE_OWNER_ACTOR || owner==RECVX_EFFECT_NATIVE_OWNER_SOURCE_FIRE) {
        const int result=recvx_room_actor_graph_event_effect_offset(r->room,r->effects,record,axis);
        if(!result)return 0;
        return event_effect_reject(r,record,slot,result==RECVX_ROOM_BAD_ARGUMENT?-1:-2,
            "effect offset source work stale");
    }
    return event_effect_reject(r,record,slot,-2,"source-owned effect link offset bridge required");
}

static int event_animated_allocate(RecvxEventRuntime *r,
    const RecvxRoomEquipmentEffectFields *fields,unsigned link_node);

/* Source float-to-unsigned conversion requires a finite representable value.
 * Test in double so float rounding cannot admit 2^32 as UINT32_MAX. */
static int event_fog_uint_valid(float value)
{
    return isfinite(value) && value > -1.0f && (double)value < 4294967296.0;
}

#include "event_light_parameters.inc"
#pragma warning(push)
#pragma warning(disable:4244)
#include "screen_event.inc"
#include "screen_player.inc"
#pragma warning(pop)
static int event_script_span(const RecvxEventRuntime *r, const unsigned char *cursor, size_t bytes);
static int event_task_model_root_position(RecvxEventRuntime *r, unsigned target_task, unsigned axis, float *value);
static int event_task_relative_add(RecvxEventRuntime *r, const RecvxEventTask *task, unsigned target_task, unsigned axis);
static int event_kokuen_allocate(RecvxEventRuntime *r, const RecvxRoomEquipmentEffectFields *fields);
static int event_sensya_allocate(RecvxEventRuntime *r,const RecvxEventTask *task,
    const float point[6],int *allocated);
static int event_heffect_allocate(RecvxEventRuntime *r, const unsigned char *cursor,
    unsigned id, unsigned type, const float point[6], int32_t ax, int32_t ay);
/* InitCamSet consumes before its first player read. Borrow only the attached
 * scalar work; camera/model validation belongs to the reached continuation. */
static int event_initcam_player(RecvxEventRuntime *r, const unsigned char *cursor,
    const float *position[3], float *ground[3])
{
    r->pc = (uint32_t)(cursor - r->data);
    const int result = recvx_room_actor_graph_player_ground_fields(r->room, position, ground);
    if (!result) return 0;
    snprintf(r->error, sizeof(r->error), "bhInitCamSet player scalar owner rejected: result=%d", result);
    return result == RECVX_ROOM_REQUIRED ? -2 : -1;
}

static int event_initcam_state(RecvxEventRuntime *r, uint32_t **state)
{
    *state = NULL;
    if (!r->flags[5].words || !r->flags[5].count) {
        snprintf(r->error, sizeof(r->error), "bhInitCamSet SYS state owner required");
        return -2;
    }
    *state = &r->flags[5].words[0];
    return 0;
}

/* Scene skip cleanup borrows the existing message state at its first write.
 * SYS state is admitted separately at the original final flag access. */
static int event_message_end_owner(RecvxEventRuntime *r, const unsigned char *cursor)
{
    r->pc=(uint32_t)(cursor-r->data);
    if (r->message) return 0;
    snprintf(r->error,sizeof(r->error),"bhMesDispEndSet message owner required");
    return -2;
}

static int event_message_end_state(RecvxEventRuntime *r, uint32_t **state)
{
    *state=NULL;
    if (!r->flags[5].words || !r->flags[5].count) {
        snprintf(r->error,sizeof(r->error),"bhMesDispEndSet SYS state owner required");
        return -2;
    }
    *state=&r->flags[5].words[0];
    return 0;
}

/* Original sound retirement consumes before crossing the existing host owner. */
static int event_bgm_stop(RecvxEventRuntime *r, const unsigned char *cursor, unsigned rate)
{
    r->pc=(uint32_t)(cursor-r->data);
    if (!r->stop_bgm) return -2;
    const int result=r->stop_bgm(r->play_bgm_context,(uint16_t)rate);
    return result ? (result == -2 ? -1 : -2) : 0;
}

static int event_native_se_stop(RecvxEventRuntime *r, const unsigned char *cursor, unsigned char slot)
{
    r->pc=(uint32_t)(cursor-r->data);
    if (!r->stop_game_se) return -2;
    const int result=r->stop_game_se(r->stop_game_se_context,slot);
    return result ? (result == -2 ? -1 : -2) : 0;
}

/* RM5500 events 22/25 exchange portraits and perspective plates. The
 * native cards take over immediately. Only collapse the authored pair of
 * black/clear transitions and their matching waits. Keep each scheduler
 * yield, effect edit, sound and completion bit in source order. */
static int battle_card_transition(const RecvxEventRuntime *r,uint32_t pc)
{
    if(!r->battle_selection_mask || r->stage!=5u || r->room_number!=50u ||
       r->room_case || r->task!=0 || !r->tasks[0].active ||
       pc>r->size || r->size-pc<10u)return 0;
    const unsigned event=r->tasks[0].event_id;
    if(event!=22u && event!=25u)return 0;
    const unsigned char *p=r->data+pc;
    return p[0]==0x36u && (p[1]==255u || !p[1]) && !p[2] && !p[3] && !p[4] &&
        p[5]==30u && p[6]==0xf8u && p[7]==0xf9u && p[8]==30u && !p[9];
}

/* Complete Fade consumes before crossing the existing SYS fade owner. */
static int event_fade_set(RecvxEventRuntime *r, const unsigned char *cursor,
    uint32_t argb, unsigned duration)
{
    const uint32_t opcode_pc = r->pc;
    r->pc = (uint32_t)(cursor - r->data);
    if (!r->set_fade) {
        snprintf(r->error, sizeof(r->error),
                 "bhFadeSet host service unavailable at EVT+0x%x", opcode_pc);
        return -2;
    }
    if(battle_card_transition(r,opcode_pc)) {
        argb=0;
        duration=1;
    }
    const int service = r->set_fade(r->set_fade_context, argb, duration);
    if (service == -1) {
        snprintf(r->error, sizeof(r->error),
                 "bhFadeSet backend required at EVT+0x%x: argb=0x%08x duration=%u",
                 opcode_pc, argb, duration);
        return -2;
    }
    if (service != 0) {
        snprintf(r->error, sizeof(r->error),
                 "bhFadeSet invalid host request at EVT+0x%x: argb=0x%08x duration=%u",
                 opcode_pc, argb, duration);
        return -1;
    }
    return 0;
}

static int event_initcam_continue(RecvxEventRuntime *r)
{
    if (!r->init_camera) {
        snprintf(r->error, sizeof(r->error), "bhInitCamSet Camera/Light continuation required");
        return -2;
    }
    const int result = r->init_camera(r->set_camera_context, r->error, sizeof(r->error));
    return result ? (result == -1 ? -2 : -1) : 0;
}

/* Complete DefModelSet consumes first; borrow only the selected node owner.
 * Ordinary/session arrays remain authoritative. Enemy geometry is authoritative
 * and its existing draw view is published only after the original bit write. */
static int event_def_model_field(RecvxEventRuntime *r, const unsigned char *cursor,
    unsigned kind, unsigned index, unsigned node, uint32_t **value)
{
    r->pc = (uint32_t)(cursor - r->data);
    *value = NULL;
    RecvxRoomNodeFlags *nodes = NULL;
    if (kind == 0u) nodes = r->player_nodes;
    else {
        if (!r->room) return -2;
        if (kind == 1u) {
            if (index >= r->room->enemy_count || index >= RECVX_ROOM_RUNTIME_MAX_ENEMIES)
                return -1;
            const unsigned slot = r->room->enemy_pool_slot[index];
            if (slot >= r->room->enemy_pool_count || slot >= RECVX_ROOM_RUNTIME_MAX_ENEMIES)
                return -1;
            if (r->room->actor_graph_owner) {
                if (!r->room->actor_source_valid[index] ||
                    r->room->actor_source_identity[index].slot != slot) return -2;
                const int result = recvx_room_actor_graph_node_flags_field(r->room,
                    r->room->actor_source_identity[index], node, value, r->error, sizeof(r->error));
                return result ? (result == RECVX_ROOM_REQUIRED ? -2 : -1) : 0;
            }
            nodes = r->room->enemy_state[slot].active_nodes;
        } else if (kind == 2u) {
            if (index >= r->room->object_count || index >= RECVX_ROOM_RUNTIME_MAX_OBJECTS)
                return -1;
            if (index < 3u && (r->object_nodes || r->object_scalar_field)) {
                if (!r->object_nodes) return -2;
                const int result = r->object_nodes(r->object_nodes_context, index, &nodes);
                if (result) return result;
            } else nodes = r->room->object_state[index].active_nodes;
        } else return -1;
    }
    if (!nodes || !nodes->values) {
        snprintf(r->error, sizeof(r->error), "bhDefModelSet kind%u index%u node%u owner required",
            kind, index, node);
        return -2;
    }
    if (node >= nodes->count) return -1;
    *value = &nodes->values[node];
    return 0;
}

static int event_def_model_publish(RecvxEventRuntime *r, unsigned kind, unsigned index,
    unsigned node, const uint32_t *value)
{
    if (kind != 1u || !r->room || !r->room->actor_graph_owner) return 0;
    const int result = recvx_room_actor_graph_node_flags_publish(r->room,
        r->room->actor_source_identity[index], node, value, r->error, sizeof(r->error));
    return result ? (result == RECVX_ROOM_REQUIRED ? -2 : -1) : 0;
}

/* bhCamInfoSet reaches CUT_WORK only after consuming four bytes. The room
 * override is the existing mask1 owner; decoders retain every other raw bit. */
static int event_cam_info_field(RecvxEventRuntime *r, const unsigned char *cursor,
    unsigned index, uint8_t **override)
{
    r->pc = (uint32_t)(cursor - r->data);
    *override = NULL;
    if (!r->room || !r->room->resource || !r->room->resource->data) {
        snprintf(r->error, sizeof(r->error), "bhCamInfoSet CUT owner required");
        return -2;
    }
    const RecvxRoomResourceView *view = r->room->resource;
    if (index >= view->counts[0] || index >= sizeof(r->room->cut_enabled_override)) return -1;
    if (view->root_offset > view->size || view->size - view->root_offset < 4u) return -1;
    const uint32_t table = read32(view->data + view->root_offset);
    const size_t offset = (size_t)table + (size_t)index * 0x2a8u;
    if (offset > view->size || view->size - offset < 0x2a8u) return -1;
    *override = &r->room->cut_enabled_override[index];
    return 0;
}

/* bhLightSet reaches uint32 LGT flags only after its four source bytes. */
static int event_light_field(RecvxEventRuntime *r, const unsigned char *cursor,
    unsigned table_mode, unsigned index, uint32_t **flags)
{
    r->pc = (uint32_t)(cursor - r->data);
    *flags = NULL;
    if (!r->room) {
        snprintf(r->error, sizeof(r->error), "bhLightSet room owner required");
        return -2;
    }
    const uint32_t count = table_mode ? r->room->event_light_count : r->room->light_count;
    if (table_mode && !count) {
        snprintf(r->error, sizeof(r->error), "bhLightSet event-light owner required");
        return -2;
    }
    if (index >= count || index >= RECVX_ROOM_RUNTIME_MAX_LIGHTS) return -1;
    *flags = table_mode ? &r->room->event_lights[index].flags : &r->room->lights[index].flags;
    return 0;
}

/* The capacity predicate consumes4 before reading gm, then the selected bank.
 * Both borrows are call-local views of the same persistent SYS inventory. */
static int event_inventory_block_flags(RecvxEventRuntime *r, const unsigned char *cursor,
    const uint32_t **flags)
{
    r->pc = (uint32_t)(cursor - r->data);
    *flags = NULL;
    if (!r->flags[11].words || !r->flags[11].count) return -2;
    *flags = &r->flags[11].words[0];
    return 0;
}

static int event_inventory_block_bank(RecvxEventRuntime *r, const unsigned char *cursor,
    const uint32_t **items, unsigned *base)
{
    r->pc = (uint32_t)(cursor - r->data);
    *items = r->player_items;
    *base = (unsigned)r->player_id * 16u;
    return *items ? 0 : -2;
}

/* PlItemLost consumes two bytes before borrowing its current source bank.
 * Keep the source absolute counter for the authored selected-slot equality. */
static int event_inventory_loss_bank(RecvxEventRuntime *r, const unsigned char *cursor,
    uint32_t **items, unsigned *base)
{
    r->pc = (uint32_t)(cursor - r->data);
    *items = r->player_items;
    *base = (unsigned)r->player_id * 16u;
    return *items ? 0 : -2;
}

/* Both extended inventory opcodes can write outside the active player bank. */
static int event_inventory_range(RecvxEventRuntime *r, unsigned first, unsigned count)
{
    if (!r->inventory_items) return -2;
    if (first > r->inventory_item_count || count > r->inventory_item_count - first) return -1;
    return 0;
}

/* CamSet2 clears CAM before consuming, then borrows SYS at each write. */
static int event_fixed_camera_flags(RecvxEventRuntime *r, const unsigned char *cursor,
    unsigned field, uint32_t **flags)
{
    r->pc = (uint32_t)(cursor - r->data);
    *flags = NULL;
    if (!field) {
        if (!r->source_camera_flags) return -2;
        *flags = r->source_camera_flags;
    } else {
        const unsigned kind = field == 1u ? 5u : 11u;
        if (!r->flags[kind].words || !r->flags[kind].count) return -2;
        *flags = &r->flags[kind].words[0];
    }
    return 0;
}
static int event_fixed_camera_number(RecvxEventRuntime *r, const unsigned char *cursor,
    uint16_t **number)
{
    r->pc = (uint32_t)(cursor - r->data);
    *number = r->source_fixed_camera_number;
    return *number ? 0 : -2;
}
static int event_fixed_camera_apply(RecvxEventRuntime *r, const unsigned char *cursor,
    unsigned cut)
{
    r->pc = (uint32_t)(cursor - r->data);
    if (!r->set_fixed_camera) return -2;
    const int result = r->set_fixed_camera(r->set_camera_context, cut, r->error, sizeof(r->error));
    return result ? (result == -1 ? -2 : -1) : 0;
}

/* ItemUse owns one pending request. Original Check/Clear consume two
 * bytes before callback access; Check borrows the ID only while pending. */
static int event_item_use_callback(RecvxEventRuntime *r, const unsigned char *cursor,
    uint32_t **callback)
{
    r->pc = (uint32_t)(cursor - r->data);
    *callback = NULL;
    if (!r->flags[10].words || !r->flags[10].count) return -2;
    *callback = &r->flags[10].words[0];
    return 0;
}
static int event_item_use_id(RecvxEventRuntime *r, const unsigned char *cursor,
    uint16_t **item)
{
    r->pc = (uint32_t)(cursor - r->data);
    *item = r->interaction_item_id;
    return *item ? 0 : -2;
}

/* Original EffAmbSet reaches ROM ambient only after all six bytes.
 * The room's mutable four RGB slots remain the one source owner. */
static int event_ambient_field(RecvxEventRuntime *r, const unsigned char *cursor,
    unsigned index, unsigned axis, float **value)
{
    r->pc = (uint32_t)(cursor - r->data);
    *value = NULL;
    if (!r->room) return -2;
    if (index >= 4u || axis >= 3u) return -1;
    *value = &r->room->state.ambient[index][axis];
    return 0;
}

/* FogColorSet consumes six source bytes before its first SYS access.
 * Borrow only the reached field; later refusal retains earlier writes. */
static int event_fog_color_field(RecvxEventRuntime *r, const unsigned char *cursor,
    unsigned field, uint32_t **value)
{
    r->pc = (uint32_t)(cursor - r->data);
    *value = NULL;
    if (!field) {
        if (!r->fog_color) return -2;
        *value = r->fog_color;
    } else {
        const unsigned kind = field == 1u ? 5u : 11u;
        if (!r->flags[kind].words || !r->flags[kind].count) return -2;
        *value = &r->flags[kind].words[0];
    }
    return 0;
}

/* bhAddObjSe consumes twelve bytes before RegistObjectSe. The existing
 * sound owner retains registration order, generations and partial failures. */
static int event_object_se_register(RecvxEventRuntime *r, const unsigned char *cursor,
    int number, const float position[3], int sound, int priority)
{
    r->pc = (uint32_t)(cursor - r->data);
    if (!r->register_object_se) return -2;
    const int result = r->register_object_se(r->register_object_se_context,
        number, position, sound, priority);
    if (result) return result == -2 ? -1 : -2;
    fprintf(stderr, "Event object SE registered: sound=%d slot=%d floor=%d position=%.2f,%.2f,%.2f pc=0x%x\n",
        sound, number, priority, position[0], position[1], position[2], r->pc);
    return 0;
}

/* B3 reads the current model O_WORK matrix, including hidden/dead actors.
 * Record-to-pool and generation checks are shared with existing parent reads. */
static int event_enemy_trigger_joint(RecvxEventRuntime *r, unsigned record,
    unsigned node, float position[3])
{
    if (!r->room) return -2;
    const RecvxRoomRuntimeView *room = r->room;
    if (room->enemy_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES || record >= room->enemy_count)
        return -1;
    const unsigned slot = room->enemy_pool_slot[record];
    if (!room->actor_source_valid[record] || slot == UINT32_MAX ||
        room->actor_source_identity[record].slot != slot) return -2;
    float matrix[16];
    const int result = recvx_room_actor_graph_parent_joint(room,
        room->actor_source_identity[record], node, matrix);
    if (result) return result == RECVX_ROOM_REQUIRED ? -2 : -1;
    for (unsigned axis = 0; axis < 3u; ++axis) {
        if (!isfinite(matrix[12u + axis])) return -1;
        position[axis] = matrix[12u + axis];
    }
    return 0;
}
static int event_enemy_trigger_positions(RecvxEventRuntime *r, unsigned first, unsigned end)
{
    const unsigned count = r->room->state.position_count;
    if (count > RECVX_ROOM_RUNTIME_MAX_POSITIONS || first >= count ||
        (end > first && end > count)) return -1;
    /* The source always reads first, even for an empty/reversed loop. */
    const unsigned limit = end > first ? end : first + 1u;
    for (unsigned i = first; i < limit; ++i) {
        const RecvxRoomPositionView *p = &r->room->state.positions[i];
        if (!isfinite(p->x) || !isfinite(p->y) || !isfinite(p->z)) return -1;
    }
    return 0;
}
static float event_trigger_distance(const RecvxRoomPositionView *p, const float node[3])
{
    const float x = node[0] - p->x, y = node[1] - p->y, z = node[2] - p->z;
    return sqrtf(x*x + y*y + z*z);
}

/* bhBGSeOn consumes all six source bytes before the shared sound call.
 * Retain that cursor and every sound prefix even when the service refuses. */
static int event_bgse_on_service(RecvxEventRuntime *r, const unsigned char *cursor,
    unsigned slot, unsigned number, unsigned rate)
{
    r->pc = (uint32_t)(cursor - r->data);
    if (!r->background_se_on) return -2;
    const int result = r->background_se_on(r->play_bgm_context,
        (uint8_t)slot, (uint16_t)number, (uint16_t)rate);
    return result ? (result == -2 ? -1 : -2) : 0;
}

/* The deferred sibling publishes its four-byte cursor before borrowing
 * the existing on2 callback/context; request arrays keep their owner. */
static int event_bgse_on2_service(RecvxEventRuntime *r, const unsigned char *cursor,
    unsigned slot, unsigned number)
{
    r->pc = (uint32_t)(cursor - r->data);
    if (!r->background_se_on2) return -2;
    const int result = r->background_se_on2(r->background_se_on2_context,
        (uint8_t)slot, (uint16_t)number);
    return result ? (result == -2 ? -1 : -2) : 0;
}

/* EasySESet borrows a target identity at source PC+12. The model/node
 * is deliberately not read until the original call expression at PC+16. */
typedef struct EventEasySeTarget {
    unsigned kind, index, enemy_slot;
} EventEasySeTarget;

static int event_bound_model(const RecvxEventRuntime *r, unsigned index);

static int event_easyse_target(RecvxEventRuntime *r, const unsigned char *cursor,
    unsigned kind, unsigned index, EventEasySeTarget *target)
{
    r->pc = (uint32_t)(cursor - r->data);
    target->kind = kind;
    target->index = index;
    target->enemy_slot = 0;
    if (kind == 1u) {
        if (!r->room) return -2;
        if (index >= r->room->enemy_count || index >= RECVX_ROOM_RUNTIME_MAX_ENEMIES) return -1;
        const unsigned slot = r->room->enemy_pool_slot[index];
        if (slot >= r->room->enemy_pool_count) return -1;
        target->enemy_slot = slot;
    }
    return 0;
}

static int event_easyse_play(RecvxEventRuntime *r, const unsigned char *cursor,
    const RecvxEventGameSeRequest *gp, const EventEasySeTarget *target,
    unsigned node, int floor_type, int se_type)
{
    r->pc = (uint32_t)(cursor - r->data);
    RecvxEventGameSeRequest request = *gp;
    request.target_kind = (uint8_t)target->kind;
    request.target_index = (uint8_t)target->index;
    request.target_node = (uint8_t)node;
    request.floor_type = (uint8_t)floor_type;
    request.se_type = (uint8_t)se_type;
    const int hand = request.target_kind == 2u && event_bound_model(r, request.target_index);
    if (!r->room) return -2;
    const RecvxRoomObjectWork *work = NULL;
    unsigned count = 0;
    const RecvxRoomObjectWork *position_work = NULL;
    if (hand) {
        if (!r->object_work) return -2;
        uint32_t nodes = 0;
        const int result = r->object_work(r->object_transform_context,
            request.target_index, &work, &nodes);
        if (result) return result;
        count = nodes;
    } else if (request.target_kind == 2 || request.target_kind == 3) {
        const unsigned index = request.target_index;
        const RecvxRoomEntityView *entity;
        if (request.target_kind == 2) {
            if (index >= r->room->object_count || index >= RECVX_ROOM_RUNTIME_MAX_OBJECTS) return -1;
            entity = &r->room->objects[index];
        } else {
            if (index >= r->room->item_count || index >= RECVX_ROOM_RUNTIME_MAX_ITEMS) return -1;
            entity = &r->room->items[index];
        }
        count = entity->model_object_count;
        work = entity->object_work;
    } else if (request.target_kind == 1) {
        const unsigned record = target->index;
        const unsigned slot = target->enemy_slot;
        const RecvxRoomEnemyContainer *container = &r->room->enemy_models[record];
        const unsigned number = r->room->actor_state[slot].model_number;
        if (!container->model_count) return -2;
        if (number >= container->model_count || number >= RECVX_ROOM_ENEMY_MAX_MODELS) return -1;
        const RecvxRoomEnemyModel *model = &container->models[number];
        if (model->face_hierarchy) {
            count = model->face_hierarchy->count;
            work = RECVX_ROOM_FACE_WORK(model->face_hierarchy);
        } else {
            count = model->object_count;
            work = model->object_work;
            if (request.target_node >= count && work && count && r->room->object_work_bound) {
                /* PS2 bhFinishRoom puts this enemy's O_WORK spans in ordinal
                 * order. Native FinishRoom interleaves pose and SKIN storage.
                 * Resolve the source index through each published model span. */
                unsigned remaining = request.target_node - count;
                for (unsigned m = number + 1u; m < container->model_count &&
                        m < RECVX_ROOM_ENEMY_MAX_MODELS; ++m) {
                    const RecvxRoomEnemyModel *next = &container->models[m];
                    if (next->face_hierarchy || (next->object_count && !next->object_work))
                        return -1;
                    if (remaining < next->object_count) {
                        position_work = &next->object_work[remaining];
                        fprintf(stderr, "bhEasySESet source work alias: record=%u pool=%u "
                            "model=%u node=%u owner_model=%u owner_node=%u\n",
                            record, slot, number, request.target_node, m, remaining);
                        break;
                    }
                    remaining -= next->object_count;
                }
            }
        }
    } else if (request.target_kind == 0) {
        count = r->player_work_count;
        work = r->player_work;
        if (!work || !count) {
            snprintf(r->error, sizeof(r->error),
                     "bhEasySESet player node binding required at EVT+0x%x", r->pc);
            return -2;
        }
    } else {
        snprintf(r->error, sizeof(r->error),
                 "bhEasySESet target kind %u node binding required at EVT+0x%x",
                 request.target_kind, r->pc);
        return -2;
    }
    if (!position_work && request.target_node < count) {
        if (!work) return -2;
        position_work = &work[request.target_node];
    } else if (!position_work) {
        if (hand) return -2; /* No evidenced adjacent hand allocation. */
        /* Source may read the next object's/item's O_WORK (RM0030
         * object5/node1). Admit only adjacent published model spans;
         * native pose/MASK allocations are never implied O_WORK storage. */
        if ((request.target_kind != 2 && request.target_kind != 3) || !work) return -1;
        if (r->room->object_work) {
            /* Independent caller-owned contiguous storage keeps its
             * established capacity contract. Production has no aggregate. */
            const uintptr_t base = (uintptr_t)r->room->object_work, at = (uintptr_t)work;
            if (at < base || (at - base) % sizeof(*work)) return -1;
            const size_t first = (at - base) / sizeof(*work);
            if (first >= r->room->object_work_count ||
                request.target_node >= r->room->object_work_count - first) return -1;
            position_work = &r->room->object_work[first + request.target_node];
        } else {
            if (!r->room->object_work_bound ||
                r->room->object_count > RECVX_ROOM_RUNTIME_MAX_OBJECTS ||
                r->room->item_count > RECVX_ROOM_RUNTIME_MAX_ITEMS) return -1;
            size_t span = count;
            for (unsigned group = request.target_kind == 3 ? 1u : 0u; group < 2u && !position_work; ++group) {
                const RecvxRoomEntityView *entities = group ? r->room->items : r->room->objects;
                const unsigned total = group ? r->room->item_count : r->room->object_count;
                const unsigned first = (group == (request.target_kind == 3 ? 1u : 0u)) ?
                    request.target_index + 1u : 0u;
                for (unsigned i = first; i < total; ++i) {
                    const size_t nodes = entities[i].model_object_count;
                    if (!nodes) continue;
                    if (span > SIZE_MAX / sizeof(*work) ||
                        span * sizeof(*work) > UINTPTR_MAX - (uintptr_t)work ||
                        (uintptr_t)entities[i].object_work != (uintptr_t)work + span * sizeof(*work))
                        return -1;
                    if (request.target_node - span < nodes) {
                        position_work = &entities[i].object_work[request.target_node - span];
                        break;
                    }
                    span += nodes;
                }
            }
            if (!position_work) return -1;
        }
    }
    for (unsigned axis = 0; axis < 3; ++axis) {
        request.position[axis] = position_work->matrix[12 + axis];
        if (!isfinite(request.position[axis])) return -1;
    }
    fprintf(stderr, "bhEasySESet target bound: kind=%u index=%u node=%u "
            "position=%.6f,%.6f,%.6f\n", request.target_kind,
            request.target_index, request.target_node, request.position[0],
            request.position[1], request.position[2]);
    if (!r->play_game_se) return -2;
    const int result = r->play_game_se(r->play_game_se_context, &request);
    if (result == -2) return -1;
    if (result != 0) {
        snprintf(r->error, sizeof(r->error),
                 "bhEasySESet PlayGameSe4Event required type=%d slot=%d sound=0x%04x at EVT+0x%x",
                 request.type, request.slot, request.sound_number, r->pc);
        return -2;
    }
    return 0;
}

/* bhSeOn reads model node0 after all eight operands; source actors remain
 * authoritative even while hidden by the cinematic. No position approximation. */
static int event_native_se_position(RecvxEventRuntime *r,const unsigned char *cursor,
    unsigned kind,unsigned index,float position[3])
{
    r->pc=(uint32_t)(cursor-r->data);
    if (kind==1u) return event_enemy_trigger_joint(r,index,0u,position);
    if (kind==0u && r->room && r->room->actor_graph_owner) {
        const int result=recvx_room_actor_graph_player_joint_position(r->room,0u,position);
        return result ? (result==RECVX_ROOM_REQUIRED ? -2 : -1) : 0;
    }
    const RecvxRoomObjectWork *work=NULL;
    uint32_t count=0;
    if (kind==0u) { work=r->player_work; count=r->player_work_count; }
    else if (kind==2u && event_bound_model(r,index)) {
        if (!r->object_work) return -2;
        const int result=r->object_work(r->object_transform_context,index,&work,&count);
        if(result)return result;
    } else if (kind==2u) {
        if(!r->room)return -2;
        if(index>=r->room->object_count || index>=RECVX_ROOM_RUNTIME_MAX_OBJECTS)return -1;
        work=r->room->objects[index].object_work;
        count=r->room->objects[index].model_object_count;
    } else return -1;
    if(!work || !count)return -2;
    for(unsigned axis=0;axis<3u;++axis) {
        position[axis]=work[0].matrix[12u+axis];
        if(!isfinite(position[axis]))return -1;
    }
    return 0;
}
static int event_native_se_play(RecvxEventRuntime *r,const unsigned char *cursor,
    unsigned slot,const float position[3],unsigned number,unsigned mode)
{
    r->pc=(uint32_t)(cursor-r->data);
    if(!r->play_native_se)return -2;
    const int result=r->play_native_se(r->play_game_se_context,slot,position,number,mode);
    fprintf(stderr,"Event native SE: pc=0x%x task=%d slot=%u sound=0x%04x mode=%u result=%d owner=CallNativeEventSe\n",
        r->pc,r->task,slot,number,mode,result);
    return result ? (result==-2 ? -1 : -2) : 0;
}

/* bhSetDispObj consumes all four source bytes before selecting a target.
 * Borrow the existing field only for this call; no second visibility owner. */
static int event_object_scalar(const RecvxEventRuntime *r, unsigned index,
    enum RecvxEventObjectScalar field, uint32_t **value);

static int event_setdispobj_flags(RecvxEventRuntime *r, const unsigned char *cursor,
    unsigned kind, unsigned index, uint32_t **flags)
{
    r->pc = (uint32_t)(cursor - r->data);
    *flags = NULL;
    if (kind == 0) {
        if (!r->player_model_flags) return -2;
        *flags = r->player_model_flags;
    } else {
        if (!r->room) return -2;
        if (kind == 1) {
            if (index >= r->room->enemy_count) return -1;
            const unsigned slot = r->room->enemy_pool_slot[index];
            if (slot >= r->room->enemy_pool_count) return -1;
            *flags = &r->room->enemy_state[slot].model_flags;
        } else if (kind == 2) {
            const int result = event_object_scalar(r, index, RECVX_EVENT_OBJECT_MODEL_FLAGS, flags);
            if (result) return result;
        } else {
            if (index >= r->room->item_count) return -1;
            *flags = &r->room->item_state[index].model_flags;
        }
    }
    return 0;
}

/* bhFrameCheck consumes six bytes before borrowing the existing frame.
 * No retained pointer or second animation owner is introduced. */
static int event_bound_motion(const RecvxEventRuntime *r, unsigned index);
static int event_framecheck_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result);

static int event_framecheck_frame(RecvxEventRuntime *r, const unsigned char *cursor,
    unsigned kind, unsigned index, int32_t *frame)
{
    r->pc = (uint32_t)(cursor - r->data);
    const RecvxRoomActorState *motion = NULL;
    if (kind == 0) motion = r->player_actor;
    else if (kind == 1) {
        if (!r->room) return -2;
        if (index >= r->room->enemy_count) return -1;
        const unsigned slot = r->room->enemy_pool_slot[index];
        if (slot >= r->room->enemy_pool_count) return -1;
        motion = &r->room->actor_state[slot];
    } else if (event_bound_motion(r, index)) {
        RecvxRoomActorState *hand_motion = NULL;
        if (!r->object_motion_fields) return -2;
        const int result = r->object_motion_fields(r->object_transform_context, index, &hand_motion, NULL);
        if (result) return result;
        motion = hand_motion;
    } else {
        if (!r->room || !r->room->object_motion_state) return -2;
        if (index >= r->room->object_count || index >= r->room->object_motion_capacity) return -1;
        motion = &r->room->object_motion_state[index];
    }
    if (!motion) return -2;
    *frame = motion->frame;
    return 0;
}

/* bhBgmOnEx reaches this service after all four source bytes.
 * Playback keeps its existing owner; only accepted requests update diagnostics. */
static int event_bgmex_play(RecvxEventRuntime *r, const unsigned char *cursor,
    int bgm_number, int fade_in_rate, int volume)
{
    r->pc = (uint32_t)(cursor - r->data);
    if (!r->play_bgm_ex) {
        snprintf(r->error, sizeof(r->error),
                 "bhBgmOnEx host service unavailable at EVT+0x%x: bgm=%d fade=%d volume=%d",
                 r->pc, bgm_number, fade_in_rate, volume);
        return -2;
    }
    const int service = r->play_bgm_ex(r->play_bgm_context, bgm_number,
                                       fade_in_rate, volume);
    if (service == -1) {
        snprintf(r->error, sizeof(r->error),
                 "bhBgmOnEx backend required at EVT+0x%x: bgm=%d fade=%d volume=%d",
                 r->pc, bgm_number, fade_in_rate, volume);
        return -2;
    }
    if (service != 0) {
        snprintf(r->error, sizeof(r->error),
                 "bhBgmOnEx invalid host request at EVT+0x%x: bgm=%d fade=%d volume=%d",
                 r->pc, bgm_number, fade_in_rate, volume);
        return -1;
    }
    r->last_bgm_number = bgm_number;
    r->last_bgm_fade_in_rate = fade_in_rate;
    r->last_bgm_volume = volume;
    return 0;
}

/* Voice source transactions share the existing PCM owner, not a new stream. */
static int event_voice_stop(RecvxEventRuntime *r, const unsigned char *cursor,
    unsigned rate)
{
    r->pc = (uint32_t)(cursor - r->data);
    if (!r->voice_off) return -2;
    const int result = r->voice_off(r->voice_off_context, (uint16_t)rate);
    if (result) return result == -2 ? -1 : -2;
    /* A successful conditional StopVoice retires only its accepted voice view.
     * Keep the current message cue for the following source replacement. */
    r->voice_active = 0;
    r->voice_cue.valid = 0;
    return 0;
}

static int event_voice_position(RecvxEventRuntime *r, const unsigned char *cursor,
    unsigned kind, unsigned index, float position[3])
{
    const int result = event_native_se_position(r, cursor, kind, index, position);
    if (result) return result;
    for (unsigned axis = 0; axis < 3u; ++axis)
        if (!isfinite(position[axis])) return -1;
    return 0;
}

static int event_voice_play(RecvxEventRuntime *r, const unsigned char *cursor,
    unsigned kind, unsigned index, unsigned number, unsigned mode,
    unsigned rate, int paused, const float position[3])
{
    r->pc = (uint32_t)(cursor - r->data);
    /* The existing backend admits mode1. The original root read still occurs;
     * mode0/2 remain required there until their camera-relative seam is bound. */
    for (unsigned axis = 0; axis < 3u; ++axis)
        if (!isfinite(position[axis])) return -1;
    int result;
    if (paused) {
        if (!r->voice_wait) return -2;
        result = r->voice_wait(r->voice_wait_context, (uint8_t)kind,
            (uint8_t)index, (uint16_t)number, (uint8_t)mode, (uint16_t)rate);
    } else {
        if (!r->voice_on) return -2;
        result = r->voice_on(r->voice_on_context, (uint8_t)kind,
            (uint8_t)index, (uint16_t)number, (uint8_t)mode, (uint16_t)rate);
    }
    return result ? (result == -2 ? -1 : -2) : 0;
}

/* bhFootSeCall borrows one current node/status view for this invocation.
 * Missing native work is REQUIRED until an explicit original NULL identity exists. */
typedef struct RecvxEventFootWork {
    const RecvxEventTask *task;
    RecvxRoomActorSourceIdentity identity;
    uint32_t status;
    int hand, source_enemy, source_player;
    float storage[3];
    const float *position;
} RecvxEventFootWork;
static int event_foot_node(RecvxEventRuntime *r, const unsigned char *cursor,
    unsigned node, unsigned type, unsigned actor, RecvxEventFootWork *foot);
static int event_foot_floor_number(const RecvxEventRuntime *r, float height, int *number);
static int event_foot_floor_sound(RecvxEventRuntime *r, RecvxEventFootWork *foot,
    int floor_number, float x, float z, int *sound);
static int event_foot_play(RecvxEventRuntime *r, const RecvxEventFootWork *foot,
    int floor_sound, int type, int enabled, int actor);

static int event_enemy_link_slot(const RecvxEventRuntime *r, unsigned record, uint32_t *slot);
static int event_enemy_link_fields(RecvxEventRuntime *r, unsigned item, unsigned index,
    unsigned record, uint32_t slot, uint32_t **flags, uint32_t **node, float **offset);
static int event_player_link_fields(RecvxEventRuntime *r, unsigned index,
    uint32_t **flags, uint32_t **node, float **offset);
static int event_object_link_fields(RecvxEventRuntime *r, unsigned item,
    unsigned parent, unsigned index, uint32_t **flags, uint32_t **node, float **offset);
static int event_object_link_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result);
/* bhSet has already consumed six bytes when its original word is reached. */
static int event_set_flag_word(RecvxEventRuntime *r, const unsigned char *cursor,
    unsigned group, unsigned word, uint32_t **value)
{
    r->pc = (uint32_t)(cursor - r->data);
    *value = NULL;
    if (!group || group > 16u) return -1;
    const RecvxEventFlags *flags = &r->flags[group];
    if (!flags->words) return -2;
    if (word >= flags->count) return -1;
    *value = &flags->words[word];
    return 0;
}
/* Source consumes the full predicate before the existing worker is queried.
 * Native negative results remain required/malformed, outside source bools. */
static int event_movie_check(RecvxEventRuntime *r, const unsigned char *cursor, int *value)
{
    r->pc = (uint32_t)(cursor - r->data);
    const uint32_t opcode_pc = r->pc - 6u;
    if (!r->movie_check) {
        snprintf(r->error, sizeof(r->error),
                 "bhMovieCk movie backend required at EVT+0x%x", opcode_pc);
        return -2;
    }
    const int state = r->movie_check(r->movie_check_context);
    if (state == -1) {
        snprintf(r->error, sizeof(r->error),
                 "bhMovieCk movie backend required at EVT+0x%x", opcode_pc);
        return -2;
    }
    if (state == -2) return -1;
    if (state != 0 && state != 1) return -1;
    static const RecvxEventRuntime *movie_report_runtime;
    static uint32_t movie_report_pc[17];
    static int movie_report_state[17];
    const unsigned report_slot = r->task >= 0 && r->task < 16 ? (unsigned)r->task : 16u;
    if (movie_report_runtime != r) {
        memset(movie_report_pc, 0xff, sizeof(movie_report_pc));
        movie_report_runtime = r;
    }
    if (movie_report_pc[report_slot] != opcode_pc || movie_report_state[report_slot] != state) {
        fprintf(stderr, "Event bhMovieCk result: task=%d pc=0x%x active=%d callback=0x%08x\n",
                r->task, opcode_pc, state,
                r->flags[10].words && r->flags[10].count ? r->flags[10].words[0] : 0u);
        movie_report_pc[report_slot] = opcode_pc;
        movie_report_state[report_slot] = state;
    }
    *value = state;
    return 0;
}

/* Call-local borrows of the original flags; publish accepted writes even when
 * the later source allocator refuses. No model is read by this setter. */
typedef struct EventShadowCall {
    RecvxEventRuntime *runtime;
    uint32_t *flags, *view, *witness;
    unsigned record;
} EventShadowCall;
static int event_init_shadow_fields(EventShadowCall *call, unsigned record, uint32_t **flags)
{
    RecvxEventRuntime *r = call->runtime;
    call->record = record;
    const int result = recvx_room_actor_graph_event_model_field(r->room, 1u, record, 1u,
        &call->flags, &call->view, &call->witness, r->error, sizeof(r->error));
    if (result) return result;
    *flags = call->flags;
    return *flags ? 0 : -2;
}
static int event_init_shadow_allocate(EventShadowCall *call, float x, float y, float z)
{
    RecvxEventRuntime *r = call->runtime;
    const int result = recvx_room_actor_graph_event_shadow(r->room, r->effects,
        call->record, x, y, z, r->error, sizeof(r->error));
    return result ? (result == RECVX_ROOM_REQUIRED ? -2 : -1) : 0;
}
/* Call-local request target; no pointer survives the complete source call. */
typedef struct EventMaskRequestTarget {
    unsigned record, slot;
    RecvxRoomMaskControl *control;
} EventMaskRequestTarget;
static int event_mask_request_target(RecvxEventRuntime *r, const unsigned char *cursor,
    unsigned record, EventMaskRequestTarget *target);
static int event_mask_request(RecvxEventRuntime *r, const EventMaskRequestTarget *target,
    unsigned number, unsigned lip, unsigned base);
/* The two original death-progress callers reach ed after consume2. */
static int event_enemy_death_word(RecvxEventRuntime *r, const unsigned char *cursor,
    unsigned word, uint32_t **value)
{
    r->pc = (uint32_t)(cursor - r->data);
    *value = NULL;
    if (!r->flags[3].words) return -2;
    if (word >= r->flags[3].count) return -1;
    *value = &r->flags[3].words[word];
    return 0;
}

/* Deferred requests retain the original consumed cursor before service admission. */
static int event_deferred_bgm_play(RecvxEventRuntime *r, const unsigned char *cursor,
    int number, int volume)
{
    r->pc = (uint32_t)(cursor - r->data);
    if (!r->play_bgm2) return -2;
    const int result = r->play_bgm2(r->play_bgm_context, number, volume);
    return result ? (result == -2 ? -1 : -2) : 0;
}

static int event_deferred_bgm_stop(RecvxEventRuntime *r, const unsigned char *cursor)
{
    r->pc = (uint32_t)(cursor - r->data);
    if (!r->stop_bgm2) return -2;
    const int result = r->stop_bgm2(r->play_bgm_context);
    return result ? (result == -2 ? -1 : -2) : 0;
}

static int event_deferred_bgm_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result);
static int event_enemy_death_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result);
static int event_shadow_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result);
static int event_enemy_link_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result);
static int event_skip_set_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result);
static int event_movie_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result);
typedef struct EventSubControl {
    RecvxEventRuntime *runtime;
    RecvxEventTask *task;
    RecvxRoomSubControlFields fields;
    unsigned slot;
    int parent_written;
} EventSubControl;

static int event_subcontrol_parent(EventSubControl *context, int restore_bank)
{
    RecvxEventRuntime *r = context->runtime;
    const RecvxEventTask *task = context->task;
    if (!r->room || task->work_kind != 1u || task->work_index >= r->room->enemy_pool_count ||
        task->work_index >= RECVX_ROOM_RUNTIME_MAX_ENEMIES) return -2;
    context->slot = task->work_index;
    if (r->room->actor_graph_owner) {
        if (recvx_room_actor_graph_subcontrol_parent(r->room, context->slot, restore_bank,
                &context->fields, r->error, sizeof(r->error))) return -2;
    } else {
        RecvxRoomActorState *actor = &r->room->actor_state[context->slot];
        if (actor->pool_slot != context->slot) return -2;
        if (restore_bank) {
            if (actor->id >= 128u) return -2;
            const RecvxRoomMotionBank *bank = r->room->motion.enemy_id_cache[actor->id];
            if (!bank || bank->slot_count > RECVX_ROOM_MOTION_SLOTS ||
                bank->loaded_count > bank->slot_count) return -2;
            actor->motion_bank = bank;
            RecvxRoomEntityState *entity = &r->room->enemy_state[context->slot];
            context->fields.id = &actor->id;
            context->fields.counter2 = &actor->counters[2];
            context->fields.interpolation_rate = &actor->interpolation_rate;
            context->fields.flags = &entity->flags; context->fields.status_flags = &entity->status_flags;
            context->fields.motion_mode = &actor->motion_mode; context->fields.model_flags = &entity->model_flags;
        }
        context->fields.type = &actor->type;
        for (unsigned i = 0; i < 4u; ++i) context->fields.mode[i] = &actor->mode[i];
    }
    context->parent_written = 1;
    return 0;
}

static int event_subcontrol_child_mode(EventSubControl *context, uint8_t **mode)
{
    RecvxEventRuntime *r = context->runtime;
    if (r->room->actor_graph_owner)
        return recvx_room_actor_graph_subcontrol_child_mode(r->room, context->slot,
            mode, r->error, sizeof(r->error)) ? -2 : 0;
    if (!r->room->exp1_valid[context->slot]) return -2;
    *mode = &r->room->exp1_state[context->slot].mode[0];
    return 0;
}

static int event_subcontrol_child_bank(EventSubControl *context)
{
    RecvxEventRuntime *r = context->runtime;
    if (r->room->actor_graph_owner)
        return recvx_room_actor_graph_subcontrol_child_bank(r->room, context->slot,
            r->error, sizeof(r->error)) ? -2 : 0;
    const unsigned id = *context->fields.id;
    const RecvxRoomMotionBank *bank = id < 128u ? r->room->motion.enemy_id_cache[id] : NULL;
    if (!r->room->exp1_valid[context->slot] || !bank ||
        bank->slot_count > RECVX_ROOM_MOTION_SLOTS || bank->loaded_count > bank->slot_count) return -2;
    r->room->exp1_state[context->slot].motion_bank = bank;
    return 0;
}

static int event_subcontrol_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result);
/* Map the original hand exchange writes onto the current room and session work. */
static int event_hand_change_link(RecvxEventRuntime *r, unsigned index, uint32_t **node);
static int event_hand_change_object_field(RecvxEventRuntime *r, unsigned index,
    enum RecvxEventObjectScalar field, uint32_t **value, uint32_t **view, uint32_t **witness);
static int event_hand_change_weapon(RecvxEventRuntime *r, uint8_t weapon);
#include "event_links.inc"

static int eye_selection_bound(const RecvxEventRuntime *r)
{
    return r && r->flags[5].words && r->flags[5].count && r->source_camera_pe_ax &&
        r->source_camera_pe_pers && r->source_camera_axp && r->source_camera_ax;
}

int recvx_event_select_player_eye(RecvxEventRuntime *r)
{
    static const unsigned char selection[] = {0xce, 0};
    const unsigned char *cursor = selection;
    if (!eye_selection_bound(r) || !r->flags[11].words || !r->flags[11].count) return -2;
    return source_bhSyukanModeSet(r, &cursor);
}

/* Parent identity is written at the original setter access, before node/flags
 * and before any offset read. These scalar borrows never escape this call. */
static int event_player_link_fields(RecvxEventRuntime *r, unsigned index,
    uint32_t **flags, uint32_t **node, float **offset)
{
    *flags = NULL; *node = NULL; *offset = NULL;
    if (index < 3u) {
        if (!r->player_object_link) return -2;
        const int result = r->player_object_link(r->player_object_link_context,
            index, flags, node, offset);
        if (result) return result;
        if (!*flags || !*node || !*offset) return -2;
        return 0;
    }
    if (!r->room || index >= r->room->object_count) return -1;
    RecvxRoomEntityState *child = &r->room->object_state[index];
    event_link_parent(r->room, child, RECVX_ROOM_LINK_PLAYER, 0u, UINT32_MAX);
    *flags = &child->flags;
    *node = &child->link_node;
    *offset = child->link_offset;
    return 0;
}
static int event_hand_change_link(RecvxEventRuntime *r, unsigned index, uint32_t **node)
{
    uint32_t *flags;
    float *offset;
    if (!r->room) return -2;
    if (index >= r->room->object_count || index >= 128u) return -1;
    if (index == 3u) return -2;
    return event_player_link_fields(r, index, &flags, node, &offset);
}

static int event_hand_change_object_field(RecvxEventRuntime *r, unsigned index,
    enum RecvxEventObjectScalar field, uint32_t **value, uint32_t **view, uint32_t **witness)
{
    *view = NULL;
    *witness = NULL;
    if (index < 3u) {
        if (!r->object_scalar_field) return -2;
        return event_object_scalar(r, index, field, value);
    }
    return recvx_room_actor_graph_event_model_field(r->room, 2u, index,
        field == RECVX_EVENT_OBJECT_FLAGS, value, view, witness, r->error, sizeof(r->error));
}

static int event_hand_change_weapon(RecvxEventRuntime *r, uint8_t weapon)
{
    if (!r->player_weapon_number) return -2;
    *r->player_weapon_number = weapon;
    if (r->player_action_weapon_number) *r->player_action_weapon_number = weapon;
    recvx_room_actor_graph_player_weapon_publish(r->room, weapon);
    return 0;
}

/* Reached after the original two-byte cursor prefix. These services borrow
 * one logical/session child; model and joint admission stays at consumption. */
static int event_enemy_link_slot(const RecvxEventRuntime *r, unsigned record, uint32_t *slot)
{
    if (!r->room) return -2;
    if (r->room->enemy_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        r->room->enemy_pool_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        record >= r->room->enemy_count) return -1;
    *slot = r->room->enemy_pool_slot[record];
    return *slot < r->room->enemy_pool_count ? 0 : -1;
}

static int event_enemy_link_fields(RecvxEventRuntime *r, unsigned item, unsigned index,
    unsigned record, uint32_t slot, uint32_t **flags, uint32_t **node, float **offset)
{
    *flags = NULL; *node = NULL; *offset = NULL;
    if (!item && index < 3u) {
        if (!r->enemy_object_link) return -2;
        const int result = r->enemy_object_link(r->enemy_object_link_context,
            index, record, slot, flags, node, offset);
        if (result) return result;
        return *flags && *node && *offset ? 0 : -2;
    }
    if (!r->room) return -2;
    if (item > 1u || index >= (item ? r->room->item_count : r->room->object_count) ||
        index >= (item ? RECVX_ROOM_RUNTIME_MAX_ITEMS : RECVX_ROOM_RUNTIME_MAX_OBJECTS)) return -1;
    RecvxRoomEntityState *child = item ? &r->room->item_state[index] : &r->room->object_state[index];
    event_link_parent(r->room, child, RECVX_ROOM_LINK_ENEMY, slot, record);
    *flags = &child->flags; *node = &child->link_node; *offset = child->link_offset;
    return 0;
}

/* Borrow at each complete setter's original lkwkp write:52 consumes2,
 *59 consumes3. Identity alone is stored here; model/node reads remain later. */
static int event_object_link_fields(RecvxEventRuntime *r, unsigned item,
    unsigned parent, unsigned index, uint32_t **flags, uint32_t **node, float **offset)
{
    *flags = NULL; *node = NULL; *offset = NULL;
    if (!r->room) return -2;
    RecvxRoomRuntimeView *room = r->room;
    if (item > 1u || room->object_count > RECVX_ROOM_RUNTIME_MAX_OBJECTS ||
        (item && room->item_count > RECVX_ROOM_RUNTIME_MAX_ITEMS) ||
        ((item || index >= 2u) && index >= (item ? room->item_count : room->object_count))) return -1;
    const int equipment = parent < 3u && room->equipment_parent_bound;
    if (!equipment && parent >= room->object_count) return -1;
    if (!item && index < 2u && parent >= 4u && r->room_object_link) {
        const int result = r->room_object_link(r->room_object_link_context,
            index, parent, flags, node, offset);
        if (result) return result;
        return *flags && *node && *offset ? 0 : -2;
    }
    /* Keep the reserved and other session-child domains at their current
     * boundaries. Opcode52 retains its logical item-parent contract. */
    if (!item && (index < 4u || parent == 3u || (parent < 3u && !equipment))) {
        snprintf(r->error, sizeof(r->error),
            "object-object link session owner required at EVT+0x%x parent=%u child=%u",
            r->pc, parent, index);
        return -2;
    }
    RecvxRoomEntityState *child = item ? &room->item_state[index] : &room->object_state[index];
    event_link_parent(room, child, RECVX_ROOM_LINK_OBJECT, parent, UINT32_MAX);
    *flags = &child->flags; *node = &child->link_node; *offset = child->link_offset;
    return 0;
}

#include "event_room_case.inc"
static int fits(const RecvxEventRuntime *r, uint32_t at, size_t bytes);
/* The complete decoder reaches this direct-pool call after all22 bytes.
 * Publish its source cursor before entering the service; keep accepted work
 * and materialization revisions on refusal. Full-pool drop is service success. */
static int event_heffect_allocate(RecvxEventRuntime *r, const unsigned char *cursor,
    unsigned id, unsigned type, const float point[6], int32_t ax, int32_t ay)
{
    r->pc = (uint32_t)(cursor - r->data);
    if (!r->procedural_effect) {
        snprintf(r->error, sizeof(r->error), "bhHEffectSet source owner required at EVT+0x%x", r->pc);
        return -2;
    }
    const int result = r->procedural_effect(r->procedural_effect_context,
        id, type, point, point + 3, ax, ay);
    if (result) {
        snprintf(r->error, sizeof(r->error), "bhHEffectSet effect%u type%u %s at EVT+0x%x",
            id, type, result == -2 ? "malformed" : "source owner required", r->pc);
        return result == -2 ? -1 : -2;
    }
    fprintf(stderr, "Event bhHEffectSet: next_pc=0x%x id=%u type=%u position=%.4f,%.4f,%.4f "
        "angles=%d/%d owner=source-family\n", r->pc, id, type, point[0], point[1], point[2], ax, ay);
    return 0;
}

/* Existing packed-xyz Ninja compatibility service, shared with room cameras. */
void recvx_room_overhauser_spline(const float *points, float answer[3], float frame);
#include "event_ground_position.inc"

static int event_enemy_local_position(RecvxEventRuntime *r, unsigned record,
    unsigned node, float position[3])
{
    if (!r->room) return -2;
    if (record >= r->room->enemy_count || record >= RECVX_ROOM_RUNTIME_MAX_ENEMIES)
        return -1;
    if (!r->room->actor_source_valid[record]) return -2;
    const RecvxRoomActorSourceIdentity identity = r->room->actor_source_identity[record];
    if (identity.slot != r->room->enemy_pool_slot[record]) return -2;
    const int result = recvx_room_actor_graph_parent_local_position(r->room,identity,node,position);
    return result ? (result == RECVX_ROOM_BAD_ARGUMENT ? -1 : -2) : 0;
}

#include "event_enemy_sound.inc"
/* Source CheckPlayEndAdx reads the slot flag. Never infer it from the last
 * script request, subtitle active state, or a query-time device poll. */
static int event_adx_play_flag(RecvxEventRuntime *r,int slot)
{
    if(slot<0 || slot>=2)return -1;
    if(!r->adx_play_flag)return -2;
    unsigned flag=0;
    const int result=r->adx_play_flag(r->adx_play_flag_context,(unsigned)slot,&flag);
    if(result)return result==-2?-1:-2;
    if(flag>1u)return -1;
    return (int)flag;
}

#include "event_sound_controls.inc"
#include "event_effect_snapshot.inc"

#include "event_common_type.h"

static int event_face_control_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result);
/* All face Event controls resolve the actor's expansion owner, independent
 * of the active model number. A missing initialized context remains required. */
static int event_mask_control(RecvxEventRuntime *r, unsigned record, RecvxRoomMaskControl **control)
{
    *control = NULL;
    if (!r->room) return -2;
    if (r->room->enemy_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        r->room->enemy_pool_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        record >= r->room->enemy_count) return -1;
    const uint32_t slot = r->room->enemy_pool_slot[record];
    if (slot == UINT32_MAX) return -2;
    if (slot >= r->room->enemy_pool_count || slot >= RECVX_ROOM_RUNTIME_MAX_ENEMIES) return -1;
    RecvxRoomActorState *actor = &r->room->actor_state[slot];
    if (actor->pool_slot != slot || !actor->mask_context ||
        !actor->mask_context->control || !actor->mask_context->control->lip ||
        !actor->mask_context->control->initialized) return -2;
    *control = actor->mask_context->control;
    return 0;
}

/* Reached after the original four-byte consume. Borrow the existing MASK
 * expansion owner without sampling, changing a model or starting a stream. */
static int event_mask_request_target(RecvxEventRuntime *r, const unsigned char *cursor,
    unsigned record, EventMaskRequestTarget *target)
{
    r->pc = (uint32_t)(cursor - r->data);
    const int result = event_mask_control(r, record, &target->control);
    if (result) return result;
    target->record = record;
    target->slot = r->room->enemy_pool_slot[record];
    return 0;
}
static int event_mask_request(RecvxEventRuntime *r, const EventMaskRequestTarget *target,
    unsigned number, unsigned lip, unsigned base)
{
    /* The Lip API owns the original consecutive base write and lower call.
     * Its checked failure keeps that base and every earlier selected pointer. */
    const int result = lip ? recvx_room_set_lip(r->room, target->record,
        (uint8_t)number, (uint8_t)base, r->error, sizeof(r->error)) :
        recvx_room_set_mask(r->room, target->slot, (uint8_t)number, 0u,
            r->error, sizeof(r->error));
    if (result) return result == (lip ? RECVX_ROOM_REQUIRED : 1) ? -2 : -1;
    fprintf(stderr, "Event MASK request: next_pc=0x%x record=%u pool=%u kind=%s "
        "number=%u base=%u flags=0x%x pending=%zu lip_bytes=%zu\n",
        r->pc, target->record, target->slot, lip ? "lip" : "expression", number, base,
        target->control->flags, target->control->pending_expression_size, target->control->lip_size);
    return 0;
}

#include "room_mask_controls.inc"

static float random_fraction(uint32_t *state)
{
    *state = *state * 1103515245u + 12345u;
    return (float)(*state & 0x7fffffffu) / 2147483648.0f;
}

/* Both RM2040 discs have 36 table words, but the ev181 arm of the skip
 * handler starts task 3/event 39. Event_init reads EVT[41] from the first
 * scenario (EVT+a4), yielding 0x14. The table bytes there decode as
 * MaskStart, FootSeCall and End. Match all three instructions and their
 * caller before permitting this one alias. Never widen general script spans. */
static int event_castle_skip_alias(const RecvxEventRuntime *r)
{
    static const unsigned char caller[] = {
        0x14,0,1,8, 0x14,0,2,9, 1,12, 4,1,0xb5,0,0,0, 0x14,0,3,39, 3,0,3,0
    };
    static const unsigned char body[] = {0x3e,12,0,0, 0x48,13,0,0,0x9e,13, 0,0};
    /* The room case may already describe a pending door. Use the bound archive. */
    return r->stage == 2u && r->room_number == 4u &&
        (!r->text_archive_entry || r->text_archive_entry == 45u) &&
        r->room_offset == 0x164d40u && r->script_floor == 0x90u &&
        r->table_words == 36u && r->scenario[1] == 0x51au &&
        r->size >= 0x9acu + sizeof(caller) &&
        !memcmp(r->data + 0x9acu, caller, sizeof(caller)) &&
        read32(r->data + 41u * 4u) == 0x14u &&
        !memcmp(r->data + 0x14u, body, sizeof(body));
}

static int event_castle_skip_instruction(const RecvxEventRuntime *r, uint32_t pc, size_t width)
{
    return r->task == 3 && r->tasks[3].active && r->tasks[3].event_id == 39u &&
        ((pc == 0x14u && (width == 1u || width == 4u)) ||
         (pc == 0x18u && (width == 1u || width == 6u)) ||
         (pc == 0x1eu && width == 1u)) && event_castle_skip_alias(r);
}

static int fits(const RecvxEventRuntime *r, uint32_t at, size_t bytes)
{
    return at >= r->script_floor && at <= r->size && bytes <= r->size-at;
}

static unsigned selected_work_task(const RecvxEventRuntime *r)
{
    return r->task < 0 ? r->current_work_task : (unsigned)r->task;
}

static int event_script_span(const RecvxEventRuntime *r, const unsigned char *cursor, size_t bytes)
{
    const uintptr_t begin=(uintptr_t)r->data, at=(uintptr_t)cursor;
    return at>=begin && at-begin<=r->size && fits(r,(uint32_t)(at-begin),bytes);
}

/* LoadWork mapped the record to a pool slot. Read the authenticated current
 * mlwP->objP[0], never O_WORK/world space or a second record lookup. */
static int event_task_model_root_position(RecvxEventRuntime *r, unsigned target_task,
    unsigned axis, float *value)
{
    if(target_task>=16u || axis>=3u || !value)return -1;
    if(!r->room)return -2;
    const RecvxEventTask *target=&r->tasks[target_task];
    if(target->work_kind!=1u)return -2;
    const unsigned slot=target->work_index;
    if(slot>=r->room->enemy_pool_count || slot>=RECVX_ROOM_RUNTIME_MAX_ENEMIES)return -1;
    unsigned record=0;
    while(record<r->room->enemy_count && record<RECVX_ROOM_RUNTIME_MAX_ENEMIES &&
        r->room->enemy_pool_slot[record]!=slot)++record;
    if(record>=r->room->enemy_count || record>=RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        !r->room->actor_source_valid[record] || r->room->actor_source_identity[record].slot!=slot)return -2;
    float position[3];
    const int result=recvx_room_actor_graph_parent_local_position(r->room,
        r->room->actor_source_identity[record],0u,position);
    if(result)return result==RECVX_ROOM_BAD_ARGUMENT?-1:-2;
    if(!isfinite(position[axis]))return -1;
    *value=position[axis];return 0;
}

static int event_task_relative_add(RecvxEventRuntime *r, const RecvxEventTask *task,
    unsigned target_task, unsigned axis)
{
    if(task->work_kind!=2u)return -2;
    float *position=NULL;
    int result=recvx_room_actor_graph_event_object_position(r->room,task->work_index,&position);
    if(result)return result==RECVX_ROOM_BAD_ARGUMENT?-1:-2;
    float root;
    result=event_task_model_root_position(r,target_task,axis,&root);
    if(result)return result;
    const float value=position[axis]+root;
    if(!isfinite(value))return -1;
    position[axis]=value;
    result=recvx_room_actor_graph_event_object_position_publish(r->room,task->work_index,axis);
    return result?(result==RECVX_ROOM_BAD_ARGUMENT?-1:-2):0;
}

/* Standalone native interpreters keep their call-local request. Production
 * borrows the one persistent SYS.ef; a lost source borrow never falls back. */
static int event_animated_fields(RecvxEventRuntime *r,
    RecvxRoomEquipmentEffectFields *fields,RecvxEffectSpawn *local)
{
    if(r->room && r->room->actor_graph_owner) {
        const int result=recvx_room_actor_graph_equipment_effect_fields(r->room,fields);
        return result==RECVX_ROOM_BAD_ARGUMENT?-1:result?-2:0;
    }
    if((r->effects && r->effects->actor_slot_owner) ||
       (r->room && r->room->effect_pool && r->room->effect_pool->actor_slot_owner))return -2;
    fields->flags=&local->flags;fields->id=&local->id;fields->type=&local->type;
    fields->model_version=&local->model_version;fields->floor=&local->floor;
    fields->angle_x=&local->angle_x;fields->angle_y=&local->angle_y;
    for(unsigned axis=0;axis<3u;++axis) {
        fields->position[axis]=&local->position[axis];fields->scale[axis]=&local->scale[axis];
    }
    return 0;
}

static int event_animated_allocate(RecvxEventRuntime *r,
    const RecvxRoomEquipmentEffectFields *fields,unsigned link_node)
{
    /* Only fully adopted controllers are allowed to consume this request. */
    if(*fields->id!=113u && *fields->id!=210u && *fields->id!=211u)return -2;
    if(*fields->id==113u && *fields->type>2u)return -1;
    if(!r->effects)return -2;
    if(r->room && r->room->actor_graph_owner &&
       recvx_room_actor_graph_event_effect_pool(r->room,r->effects))return -2;
    RecvxEffectSpawn spawn={0};
    spawn.flags=*fields->flags;spawn.id=*fields->id;spawn.type=*fields->type;
    spawn.model_version=*fields->model_version;spawn.floor=*fields->floor;
    spawn.angle_x=*fields->angle_x;spawn.angle_y=*fields->angle_y;
    for(unsigned axis=0;axis<3u;++axis) {
        spawn.position[axis]=*fields->position[axis];spawn.scale[axis]=*fields->scale[axis];
    }
    const int slot=recvx_effect_set_table(r->effects,&spawn);
    if(slot==-2)return -1;
    if(slot>=0)r->effects->instances[slot].link_node=link_node;
    /* Exhaustion keeps the accepted SYS.ef and is an authored normal drop. */
    return 0;
}

static int event_kokuen_allocate(RecvxEventRuntime *r, const RecvxRoomEquipmentEffectFields *fields)
{
    if(recvx_room_actor_graph_event_effect_pool(r->room,r->effects))return -2;
    RecvxEffectSpawn spawn={0};
    spawn.flags=*fields->flags;spawn.id=*fields->id;spawn.type=*fields->type;
    spawn.model_version=*fields->model_version;spawn.floor=*fields->floor;
    spawn.angle_x=*fields->angle_x;spawn.angle_y=*fields->angle_y;
    for(unsigned axis=0;axis<3u;++axis) {
        spawn.position[axis]=*fields->position[axis];spawn.scale[axis]=*fields->scale[axis];
    }
    const int slot=recvx_effect_set_table(r->effects,&spawn);
    /* Original ignores exhaustion. Malformed resources never become a drop.
     * NONE materializes once into the existing bhEff002 source owner. */
    return slot==-2?-1:0;
}

static int event_sensya_allocate(RecvxEventRuntime *r,const RecvxEventTask *task,
    const float point[6],int *allocated)
{
    if(task->work_kind!=1u)return -2;
    const int result=recvx_room_actor_graph_event_sensya(r->room,r->effects,task->work_index,point,allocated);
    return result==RECVX_ROOM_BAD_ARGUMENT?-1:result?-2:0;
}

static int event_relative_result(RecvxEventRuntime *r, uint32_t start, int result)
{
    if(result<0) {
        r->source_relative_failure=result;
        snprintf(r->error,sizeof(r->error),"Source task transaction prefix rejected at EVT+0x%x next=0x%x",start,r->pc);
        fprintf(stderr,"Native boundary failure: boundary=event.task-root-relative caller=%s stage=%u room=%u "
            "generation=%llu tick=%u task=%d event=%u script_pc=0x%x consumed_pc=0x%x result=%d "
            "partial_writes=retained replay=refused\n",
            r->opcode==0x97u?"bhEffectKokuenSet":r->opcode==0x96u?"bhEffectSensyaSet":"Obj_controll",(unsigned)r->stage,(unsigned)r->room_number,
            (unsigned long long)(r->room?r->room->actor_graph_generation:0),r->timer,r->task,
            r->tasks[selected_work_task(r)].event_id,start,r->pc,result);
    }
    return result;
}

static int event_object_scalar(const RecvxEventRuntime *r, unsigned index,
    enum RecvxEventObjectScalar field, uint32_t **value)
{
    if (!r || !r->room || !value) return -2;
    if (index >= RECVX_ROOM_RUNTIME_MAX_OBJECTS) return -1;
    *value = NULL;
    if (index < 3u && r->object_scalar_field) {
        const int result = r->object_scalar_field(r->object_scalar_context, index, field, value);
        if (result) return result;
        return *value ? 0 : -2;
    }
    if (index >= r->room->object_count) return -1;
    RecvxRoomEntityState *state = &r->room->object_state[index];
    switch (field) {
    case RECVX_EVENT_OBJECT_FLAGS: *value = &state->flags; break;
    case RECVX_EVENT_OBJECT_STATUS: *value = &state->status_flags; break;
    case RECVX_EVENT_OBJECT_MODEL_FLAGS: *value = &state->model_flags; break;
    default: return -1;
    }
    return 0;
}

/* One complete bhInitModelSet call owns these borrows. The source decoder
 * requests stflg/flg at the original access points after all four bytes. */
typedef struct EventModelSetCall {
    RecvxEventRuntime *runtime;
    uint32_t *value[2], *view[2], *witness[2];
    int player_view_required;
} EventModelSetCall;

static int event_model_set_field(void *context, unsigned kind, unsigned index,
    unsigned field, uint32_t **value)
{
    EventModelSetCall *call = context;
    RecvxEventRuntime *r = call->runtime;
    if (!value || kind > 3u || field > 1u || (field && kind != 1u)) return -1;
    *value = NULL;
    if (call->value[field]) { *value = call->value[field]; return 0; }
    uint32_t *target = NULL, *view = NULL, *witness = NULL;
    if (kind == 2u && index < 3u && r->object_scalar_field) {
        const int result = event_object_scalar(r, index, RECVX_EVENT_OBJECT_STATUS, &target);
        if (result) return result;
    } else if (kind == 2u && r->room && index < 4u &&
        (index >= r->room->object_count || r->room->objects[index].id != 52u)) {
        /* Reserved room-owned storage without an adopted/session owner keeps
         * its prior scalar path. Do not redirect it through a source shadow. */
        const int result = event_object_scalar(r, index, RECVX_EVENT_OBJECT_STATUS, &target);
        if (result) return result;
    } else if (r->room && r->room->actor_graph_owner) {
        const int result = recvx_room_actor_graph_event_model_field(r->room, kind, index,
            field, &target, &view, &witness, r->error, sizeof(r->error));
        if (result) return result;
        if (kind == 0u) {
            view = r->player_status_flags;
            if (!target) { target = view; view = NULL; }
            else call->player_view_required = 1;
        }
    } else if (kind == 0u) target = r->player_status_flags;
    else {
        if (!r->room) return -2;
        if (kind == 1u) {
            if (index >= r->room->enemy_count || index >= RECVX_ROOM_RUNTIME_MAX_ENEMIES)
                return -1;
            const unsigned slot = r->room->enemy_pool_slot[index];
            if (slot >= r->room->enemy_pool_count || slot >= RECVX_ROOM_RUNTIME_MAX_ENEMIES)
                return -1;
            target = field ? &r->room->enemy_state[slot].flags :
                &r->room->enemy_state[slot].status_flags;
        } else if (kind == 2u) {
            const int result = event_object_scalar(r, index, RECVX_EVENT_OBJECT_STATUS, &target);
            if (result) return result;
        } else {
            if (index >= r->room->item_count || index >= RECVX_ROOM_RUNTIME_MAX_ITEMS)
                return -1;
            target = &r->room->item_state[index].status_flags;
        }
    }
    if (!target) {
        snprintf(r->error, sizeof(r->error), "bhInitModelSet kind%u index%u field%u owner required",
            kind, index, field);
        return -2;
    }
    call->value[field] = target; call->view[field] = view; call->witness[field] = witness;
    *value = target;
    return 0;
}

/* Common and bhSet/bhCk address the same plp->flg in the source. Native
 * control still owns that scalar through flags[13]; derive its other views. */
static uint32_t *event_player_work_flags(RecvxEventRuntime *r)
{
    if (r->flags[13].words && r->flags[13].count) return r->flags[13].words;
    return r->player_state ? &r->player_state->flags : NULL;
}

static int event_player_work_flags_publish(RecvxEventRuntime *r, uint32_t flags)
{
    if (r->player_state) r->player_state->flags = flags;
    if (r->player_action_flags) *r->player_action_flags = flags;
    const int result = recvx_room_actor_graph_player_flags_publish(r->room, flags);
    return result ? (result == RECVX_ROOM_REQUIRED ? -2 : -1) : 0;
}

/* Common47 and Common35 service3 share the reached bhCalcModel call. */
static int event_player_model_service(RecvxEventRuntime *r)
{
    if (r->room && r->room->actor_graph_owner) {
        uint32_t *flags = event_player_work_flags(r);
        if (!flags) return -2;
        const int published = event_player_work_flags_publish(r, *flags);
        if (published) return published;
        const int result = recvx_room_actor_graph_player_calc_model(r->room,
            r->player_pose, r->player_work_count, r->player_state,
            r->error, sizeof(r->error));
        return result ? (result == RECVX_ROOM_REQUIRED ? -2 : -1) : 0;
    }
    if (!r->player_model || !r->player_actor || !r->player_state) return -2;
    const int result = r->player_model(r->player_model_context, r->error, sizeof(r->error));
    return result ? (result == RECVX_ROOM_REQUIRED ? -2 : -1) : 0;
}

static int event_bound_hand(const RecvxEventRuntime *r, unsigned index)
{
    return index < 2u && (r->object_scalar_field || r->object_nodes ||
        r->object_root || r->object_pose || r->object_work || r->object_alpha || r->object_model || r->object_motion_fields ||
        r->object_motion_sample || r->object_mutable_work);
}

/* Equipment model/work service coverage is separate from hand motion/root. */
static int event_bound_model(const RecvxEventRuntime *r, unsigned index)
{
    return event_bound_hand(r, index) || (index == 2u &&
        (r->object_work || r->object_model));
}

static int event_bound_motion(const RecvxEventRuntime *r, unsigned index)
{
    return event_bound_hand(r, index) || (index == 2u &&
        (r->object_motion_fields || r->object_motion_sample));
}

static int event_bound_transform(const RecvxEventRuntime *r, unsigned index)
{
    return event_bound_hand(r, index) || (index == 2u &&
        (r->object_root || r->object_pose));
}

static int event_equipment_common_owned(const RecvxEventRuntime *r,
    const RecvxEventTask *task, unsigned selector)
{
    if (task->work_kind != 2u) return 0;
    switch (selector) {
    case 2: case 3: case 4: case 7: case 10: case 11: case 50:
    case 8: case 9: case 15: case 16: case 17: case 18:
    case 19: case 22: case 36: case 38: case 48: case 49: case 52:
        return event_bound_transform(r, task->work_index);
    case 24: case 25: case 34: case 35: case 40: case 53:
        return event_bound_motion(r, task->work_index);
    case 42: case 47:
        return event_bound_model(r, task->work_index);
    case 23: case 41: case 46:
        return task->work_index < 3u && r->object_scalar_field;
    default: return 0;
    }
}

static int event_hand_root(RecvxEventRuntime *r, unsigned index,
    RecvxEventObjectRoot *root)
{
    memset(root, 0, sizeof(*root));
    if (!r->object_root) return -2;
    const int result = r->object_root(r->object_transform_context, index, root);
    if (result) return result;
    return root->position && root->angles && root->previous_angles ? 0 : -2;
}

/* Installed-equipment Common24/34 controls0..3 and Common25/35 control0.
 * Control1 retains the rate/cursor prefix before its required enemy bank read.
 * Source scalar prefix precedes selected services.
 * No bhCalcLinkModel is admitted here: reject at that exact service boundary. */
static int event_hand_motion_control(RecvxEventRuntime *r, const RecvxEventTask *task,
    const unsigned char *p)
{
    const int player_bank = p[1] == 25u || p[1] == 35u;
    if (!fits(r, r->pc, 4u)) return -1;
    /* Control1 stops at the bank read, before any later operands. */
    const unsigned width = player_bank && p[3] == 1u ? 4u :
        p[1] == 34u ? 10u : 8u;
    if (!fits(r, r->pc, width)) return -1;
    if (p[3] > (player_bank ? 1u : 3u)) return -2;
    ++r->pc; /* bhCommonCtr opcode, before the work->mnwP write. */
    RecvxRoomActorState *motion = NULL;
    uint8_t *mode0 = NULL;
    if (!r->object_motion_fields) return -2;
    int result = r->object_motion_fields(r->object_transform_context,
        task->work_index, &motion, &mode0);
    if (result) return result;
    if (!motion || !mode0) return -2;
    if (!player_bank) {
        if (!r->room) return -2;
        motion->motion_bank = r->room->motion.room_bank;
    }
    ++r->pc;
    const unsigned char *cursor = p + 1;
    const unsigned service = p[1] == 24u ? source_HandCommon24(&cursor, motion, mode0) :
        p[1] == 34u ? source_HandCommon34(&cursor, motion, mode0) :
        p[1] == 25u ? source_HandCommon25(&cursor, motion, mode0, r->player_motion_bank) :
        source_HandCommon35(&cursor, motion, mode0, r->player_motion_bank);
    r->pc += (uint32_t)(cursor - (p + 2));
    if (service == UINT32_MAX - 1u) {
        snprintf(r->error, sizeof(r->error), "equipment Common25/35 enemy motion bank required");
        return -2;
    }
    if (service == UINT32_MAX) return -1;
    if (service == 0u || service == 2u || service == 5u || service == 6u) {
        if (!r->object_motion_sample) return -2;
        result = r->object_motion_sample(r->object_transform_context,
            task->work_index, 0, 0, r->error, sizeof(r->error));
        if (result) return result;
    }
    if (service == 0u || service == 3u || service == 5u || service == 7u) {
        if (!r->object_model) return -2;
        result = r->object_model(r->object_transform_context,
            task->work_index, r->error, sizeof(r->error));
        if (result) return result == RECVX_ROOM_REQUIRED ? -2 : -1;
    }
    if (service == 0u || service == 4u || service == 6u || service == 7u) {
        snprintf(r->error, sizeof(r->error), "equipment hands CalcLinkModel required");
        return -2;
    }
    return 1; /* Authored service1 and switch default perform no service. */
}

/* Ordinary/item motion scalars are owned by the room motion work used by
 * bhSetObjMotion/bhSetItmMotion. Source object controllers own their separate
 * scalar/backup fields; do not import an unrelated O_WRK snapshot here. */
static int event_entity_motion_control(RecvxEventRuntime *r, const RecvxEventTask *task,
    const unsigned char *p)
{
    const unsigned width = p[1] == 34u ? 10u : 8u;
    if (!fits(r, r->pc, width)) return -1;
    /* Controls2/3 share the original scalar prefix. Item service5 samples
     * and calculates the selected model without visiting linked children. */
    const int direct = (p[3] == 2u || p[3] == 3u) &&
        (p[6] <= 1u || (task->work_kind == 3u && p[6] == 5u));
    const int scalar = p[3] == 1u && p[6] == 1u;
    const int item = task->work_kind == 3u && p[3] == 1u && p[6] == 0u &&
        (p[1] == 24u || p[7] == 6u);
    if (p[2] >= 26u || (!direct && !scalar && !item)) return -2;
    ++r->pc; /* bhCommonCtr opcode precedes the first selected-work write. */
    if (!r->room) return -2;
    RecvxRoomActorState *motion = NULL;
    if (task->work_kind == 2u) {
        if (task->work_index >= r->room->object_count) return -1;
        if (!r->room->object_motion_state ||
            task->work_index >= r->room->object_motion_capacity) return -2;
        motion = &r->room->object_motion_state[task->work_index];
    } else {
        if (task->work_index >= r->room->item_count ||
            task->work_index >= RECVX_ROOM_RUNTIME_MAX_ITEMS) return -1;
        motion = &r->room->item_motion_state[task->work_index];
    }
    motion->motion_bank = r->room->motion.room_bank;
    const unsigned char *cursor = p + 1;
    /* The player variants retain ID1 child accesses as explicit required
     * boundaries. Non-ID1 works execute the same original scalar slice. */
    const unsigned service = p[1] == 24u ?
        source_PlayerCommon24(&cursor, motion, &motion->mode[0]) :
        source_PlayerCommon34(&cursor, motion, &motion->mode[0]);
    r->pc += (uint32_t)(cursor - (p + 1));
    if (service == UINT32_MAX - 2u) {
        snprintf(r->error, sizeof(r->error), "entity Common%u ID1 child required after source prefix", p[1]);
        return -2;
    }
    if (service == UINT32_MAX || cursor != p + width) return -1;
    if (service == 1u) return 1;
    if (service == 5u && task->work_kind == 3u) {
        const int result = recvx_room_item_motion_model(r->room, task->work_index,
            0, r->error, sizeof(r->error));
        return result ? (result == RECVX_ROOM_REQUIRED ? -2 : -1) : 1;
    }
    if (service != 0u) return -2;
    const RecvxRoomActorState proposed = *motion;
    const int result = task->work_kind == 3u ?
        recvx_room_item_motion_model_links(r->room, task->work_index,
            &proposed, r->effects, r->error, sizeof(r->error)) :
        recvx_room_object_motion_model_links(r->room, task->work_index,
            &proposed, r->effects, r->error, sizeof(r->error));
    return result ? (result == RECVX_ROOM_REQUIRED ? -2 : -1) : 1;
}

static int event_common_root(RecvxEventRuntime *r, const RecvxEventTask *task,
    RecvxEventObjectRoot *root)
{
    if (task->work_kind == 0u) {
        const int result = recvx_room_actor_graph_player_root(r->room, root);
        return result ? (result == RECVX_ROOM_REQUIRED ? -2 : -1) : 0;
    }
    if (task->work_kind == 1u) {
        const int result = recvx_room_actor_graph_enemy_root(r->room, task->work_index, root);
        return result ? (result == RECVX_ROOM_REQUIRED ? -2 : -1) : 0;
    }
    return event_hand_root(r, task->work_index, root);
}

/* Reached Common root writes borrow the installed session owner. No model
 * evaluation or matrix translation occurs until the authored model service. */
static int event_hand_root_control(RecvxEventRuntime *r, const RecvxEventTask *task,
    const unsigned char *p, int *entered, int player_position)
{
    if (entered) *entered = 0;
    const unsigned selector = p[1];
    if (selector == 10u) {
        if (!fits(r, r->pc, 3u)) return -1;
        /* Common10 reads the axis after its selector. An unknown axis has
         * no work dereference and leaves the axis byte for the next opcode. */
        r->pc += 2u;
        const unsigned axis = p[2];
        if (axis >= 3u) return 1;
        if (!fits(r, r->pc, 4u)) return -1;
        r->pc += 2u;
        RecvxEventObjectRoot root;
        const int resolved = event_common_root(r, task, &root);
        if (resolved) return resolved;
        if (entered) *entered = 1;
        if (!fits(r, r->pc, 2u)) return -1; /* Reached halfword at original +4. */
        const unsigned char signs[3] = {task->bpx, task->bpy, task->bpz};
        root.position[axis] = read16(p + 4u) / 100.0f *
            (signs[axis] ? -1.0f : 1.0f);
        r->pc += 2u;
        return 1;
    }
    const unsigned width = selector == 7u ? 8u : selector == 11u ? 6u :
        selector == 50u ? 4u : 3u;
    if (!fits(r, r->pc, width)) return -1;
    /* bhCommonCtr consumed opcode; 2/3/4 read work before their selector. */
    r->pc += selector == 2u || selector == 3u || selector == 4u ? 1u : 2u;
    RecvxEventObjectRoot root;
    int resolved;
    if (player_position && task->work_kind == 0u &&
        (!r->room || !r->room->actor_graph_owner)) {
        /* The existing native owner remains valid before source binding. */
        memset(&root, 0, sizeof(root));
        if (!r->player_state || !r->player_actor) return -2;
        root.position = r->player_state->position;
        root.previous_position = r->player_actor->previous_position;
        root.floor = &r->player_actor->floor;
        resolved = 0;
    } else resolved = event_common_root(r, task, &root);
    if (resolved) return resolved;
    if (entered) *entered = 1;
    if (selector == 50u) {
        if (!root.type) return -2;
        const unsigned char *cursor = p + 1;
        source_Common50(&cursor, root.type);
        r->pc += (uint32_t)(cursor - (p + 2));
        return 1;
    }
    const unsigned char position_signs[3] = {task->bpx, task->bpy, task->bpz};
    const unsigned char angle_signs[3] = {task->bax, task->bay, task->baz};
    if (selector == 7u) {
        for (unsigned axis = 0; axis < 3u; ++axis) {
            root.position[axis] = read16(p + 2u + axis * 2u) / 100.0f *
                (position_signs[axis] ? -1.0f : 1.0f);
            if (!root.previous_position) return -2;
            root.previous_position[axis] = root.position[axis];
            if (player_position && axis != 1u) {
                /* Original EXP0 store follows this axis's root/backup writes. */
                if (!r->player_stop_position || !r->player_action_workspace) return -2;
                if (r->player_action_workspace_size < 76u + axis * 4u) return -1;
                r->player_stop_position[axis] = root.position[axis];
                memcpy(r->player_action_workspace + 72u + axis * 4u, &root.position[axis], 4u);
            }
            if (axis == 1u) {
                /* Source floor read follows Y/pyb and precedes cursor/Z. */
                if (!r->room) return -2;
                int floor = 2;
                for (unsigned i = 0; i < 31u; ++i) {
                    const float height = r->room->state.grand[i];
                    if (!isfinite(height)) return -1;
                    if ((height != 0.0f || i == 2u) && root.position[1] >= height)
                        floor = (int)i;
                }
                if (!root.floor) return -2;
                *root.floor = (int8_t)(floor - 2);
            }
            r->pc += 2u;
        }
        return 1;
    }
    if (selector == 11u) {
        for (unsigned axis = 0; axis < 3u; ++axis) {
            const int value = angle_signs[axis] ? -(int)p[2u + axis] : (int)p[2u + axis];
            root.angles[axis] = (int32_t)(value * 182.04445f);
            root.previous_angles[axis] = root.angles[axis];
            r->pc += axis == 2u ? 2u : 1u;
        }
        return 1;
    }
    if (selector == 2u || selector == 4u) {
        const float delta[3] = {task->addpx, task->addpy, task->addpz};
        for (unsigned axis = 0; axis < 3u; ++axis) {
            const float value = position_signs[axis] ?
                root.position[axis] - delta[axis] : root.position[axis] + delta[axis];
            if (!isfinite(value)) return -1;
            root.position[axis] = value;
        }
    }
    if (selector == 3u || selector == 4u) {
        const int32_t delta[3] = {task->addax, task->adday, task->addaz};
        for (unsigned axis = 0; axis < 3u; ++axis) {
            /* Preserve source 32-bit wrap without signed C overflow. */
            uint32_t value = (uint32_t)root.angles[axis];
            if (angle_signs[axis]) value -= (uint32_t)delta[axis];
            else value += (uint32_t)delta[axis];
            memcpy(&root.angles[axis], &value, sizeof(value));
        }
    }
    r->pc += 2u;
    return 1;
}

/* Common7/10/11 write the same enemy source root even when host values are equal.
 * Publish accepted axes before propagating a later floor rejection. */
static int event_enemy_root_control(RecvxEventRuntime *r, const RecvxEventTask *task,
    const unsigned char *instruction)
{
    const uint32_t start = r->pc;
    int entered = 0;
    int result = event_hand_root_control(r, task, instruction, &entered, 0);
    const int published = entered ?
        recvx_room_actor_graph_enemy_root_publish(r->room, task->work_index) : RECVX_ROOM_OK;
    if (result >= 0 && published)
        result = published == RECVX_ROOM_REQUIRED ? -2 : -1;
    if (result < 0) {
        r->source_relative_failure = result;
        snprintf(r->error, sizeof(r->error),
            "event.enemy-root owner rejected at EVT+0x%x next=0x%x selector=%u pool=%u result=%d prefix=retained replay=refused",
            start, r->pc, (unsigned)instruction[1], (unsigned)task->work_index, result);
    }
    return result;
}

/* Player137 keeps SetFloorNum distinct from Player7's CheckFloorNum. */
static int event_player_position137(RecvxEventRuntime *r, const RecvxEventTask *task,
    const unsigned char *p, int *entered)
{
    *entered = 0;
    if (!r->player_actor || task->work_kind != 0u || task->work_index != 0u) return -2;
    uint8_t *mode = r->player_actor->mode;
    mode[0] = 7; mode[1] = 0; mode[2] = 1; mode[3] = 0;
    ++r->pc; /* Original modes precede selector consumption and POS access. */
    if (!r->room) return -2;
    const unsigned index = p[2];
    if (r->room->state.position_count > RECVX_ROOM_RUNTIME_MAX_POSITIONS ||
        index >= r->room->state.position_count) return -1;
    const RecvxRoomPositionView *position = &r->room->state.positions[index];
    RecvxEventObjectRoot root;
    if (r->room->actor_graph_owner) {
        const int result = event_common_root(r, task, &root);
        if (result) return result;
    } else {
        if (!r->player_state) return -2;
        memset(&root, 0, sizeof(root));
        root.position = r->player_state->position; root.angles = r->player_state->angles;
        root.floor = &r->player_actor->floor;
        root.previous_floor = &r->player_actor->previous_floor;
    }
    *entered = 1;
    root.position[1] = position->y;
    if (!root.floor || !root.previous_floor) return -2;
    const int8_t previous = *root.floor;
    int floor = 2;
    for (unsigned i = 0; i < 31u; ++i) {
        const float height = r->room->state.grand[i];
        if (!isfinite(height)) return -1;
        if ((height != 0.0f || i == 2u) && root.position[1] >= height) floor = (int)i;
    }
    *root.floor = (int8_t)(floor - 2);
    if (*root.floor != previous) *root.previous_floor = previous;
    root.position[0] = position->x;
    root.position[1] = position->y;
    root.position[2] = position->z;
    root.angles[1] = position->angle_y;
    r->pc += 2u;
    return 1;
}

static int branch_target(const RecvxEventRuntime *r, unsigned delta, uint32_t *target)
{
    if (r->pc > UINT32_MAX-delta) return 0;
    *target = r->pc+delta;
    return fits(r, *target, 1);
}

static int event_foot_work(const RecvxEventRuntime *r, const RecvxEventTask *task,
                           const RecvxRoomObjectWork **work, unsigned *count,
                           uint32_t *status)
{
    if (!r || !task || !r->room || !work || !count || !status) return -2;
    *work = NULL; *count = 0; *status = 0;
    /* Kind zero denotes the player. Until explicit NULL work identity is
     * represented, missing nodes must remain REQUIRED rather than silent. */
    if (task->work_kind == 0) {
        *work = r->player_work;
        *count = r->player_work_count;
        *status = r->player_state ? r->player_state->status_flags : 0;
        return *work && *count ? 0 : -2;
    }
    if (task->work_kind == 1) {
        if (task->work_index >= r->room->enemy_pool_count) return -1;
        const RecvxRoomActorState *actor = &r->room->actor_state[task->work_index];
        if (actor->pool_slot != task->work_index) return -2;
        for (unsigned record = 0; record < r->room->enemy_count; ++record) {
            if (r->room->enemy_pool_slot[record] != task->work_index) continue;
            const RecvxRoomEnemyContainer *container = &r->room->enemy_models[record];
            if (actor->model_number >= container->model_count) return -1;
            const RecvxRoomEnemyModel *model = &container->models[actor->model_number];
            if (model->face_hierarchy) {
                *work = RECVX_ROOM_FACE_WORK(model->face_hierarchy);
                *count = model->face_hierarchy->count;
            } else {
                *work = model->object_work;
                *count = model->object_count;
            }
            *status = r->room->enemy_state[task->work_index].status_flags;
            return *work && *count ? 0 : -2;
        }
        return -1;
    }
    if (task->work_kind == 2) {
        if (event_bound_model(r, task->work_index)) {
            if (!r->object_work) return -2;
            uint32_t nodes = 0;
            const int result = r->object_work(r->object_transform_context,
                task->work_index, work, &nodes);
            if (result) return result;
            *count = nodes;
            return *work && *count ? 0 : -2;
        }
        if (task->work_index >= r->room->object_count) return -1;
        *work = r->room->objects[task->work_index].object_work;
        *count = r->room->objects[task->work_index].model_object_count;
        *status = r->room->object_state[task->work_index].status_flags;
        return *work && *count ? 0 : -2;
    }
    if (task->work_kind == 3) {
        if (task->work_index >= r->room->item_count) return -1;
        *work = r->room->items[task->work_index].object_work;
        *count = r->room->items[task->work_index].model_object_count;
        *status = r->room->item_state[task->work_index].status_flags;
        return *work && *count ? 0 : -2;
    }
    return -2;
}

/* The original six-byte prefix is already accepted before any work read. */
static int event_foot_node(RecvxEventRuntime *r, const unsigned char *cursor,
    unsigned node, unsigned type, unsigned actor, RecvxEventFootWork *foot)
{
    r->pc = (uint32_t)(cursor - r->data);
    const RecvxEventTask *task = &r->tasks[selected_work_task(r)];
    foot->task = task;
    foot->hand = task->work_kind == 2u && event_bound_model(r, task->work_index);
    foot->source_enemy = task->work_kind == 1u && r->room && r->room->actor_graph_owner;
    foot->source_player = task->work_kind == 0u && r->room && r->room->actor_graph_owner;
    const RecvxRoomObjectWork *work = NULL;
    unsigned work_count = 0;
    float source_matrix[16];
    if (foot->source_player) {
        if (recvx_room_actor_graph_player_joint_position(r->room, node, foot->storage)) return -2;
    } else if (foot->source_enemy) {
        unsigned record = 0;
        for (; record < r->room->enemy_count; ++record)
            if (r->room->enemy_pool_slot[record] == task->work_index) break;
        if (record == r->room->enemy_count || !r->room->actor_source_valid[record]) return -2;
        foot->identity = r->room->actor_source_identity[record];
        if (foot->identity.slot != task->work_index || recvx_room_actor_graph_parent_joint(
                r->room, foot->identity, node, source_matrix)) return -2;
    } else {
        const int result = event_foot_work(r, task, &work, &work_count, &foot->status);
        if (result) return result;
    }
    if ((type > 6u && !(type == 0x9eu && r->pc == 0x1eu &&
            event_castle_skip_instruction(r, 0x18u, 6u))) || actor >= 3u ||
        (!foot->source_enemy && !foot->source_player && node >= work_count)) return -1;
    if (foot->source_enemy) memcpy(foot->storage, source_matrix + 12, sizeof(foot->storage));
    else if (!foot->source_player) memcpy(foot->storage, work[node].matrix + 12, sizeof(foot->storage));
    for (unsigned axis = 0; axis < 3u; ++axis)
        if (!isfinite(foot->storage[axis])) return -1;
    foot->position = foot->storage;
    return 0;
}

static int event_foot_floor_number(const RecvxEventRuntime *r, float height, int *number)
{
    int floor_number = 2;
    for (unsigned floor = 0; floor < 31u; ++floor) {
        const float level = r->room->state.grand[floor];
        if (!isfinite(level)) return -1;
        if ((level != 0.0f || floor == 2u) && height >= level)
            floor_number = (int)floor;
    }
    *number = floor_number - 2;
    return 0;
}

static int event_foot_floor_sound(RecvxEventRuntime *r, RecvxEventFootWork *foot,
    int floor_number, float x, float z, int *sound)
{
    if (foot->hand) {
        uint32_t *field = NULL;
        const int result = event_object_scalar(r, foot->task->work_index,
            RECVX_EVENT_OBJECT_STATUS, &field);
        if (result) return result;
        foot->status = *field;
    }
    if (foot->source_player) {
        /* Ordinary Event status writers still share player_stflg. */
        if (!r->player_status_flags) return -2;
        foot->status = *r->player_status_flags;
    }
    if (foot->source_enemy && recvx_room_actor_graph_parent_scalar(
            r->room, foot->identity, 1u, &foot->status)) return -2;
    if (r->room->collision.counts[2] && !r->room->collision.records[2]) return -2;
    /* Authored room floors precede the same SYS box-owner projection. */
    RecvxRoomCollisionRecord dynamic_misc[64], dynamic_floors[64];
    RecvxRoomCollisionView dynamic_view = {0};
    if (r->room->actor_graph_owner && recvx_room_actor_graph_dynamic_floors(
        r->room, dynamic_misc, dynamic_floors, &dynamic_view,
        r->error, sizeof(r->error))) return -2;
    const int result = recvx_player_floor_sound(
        r->room->collision.records[2], r->room->collision.counts[2],
        dynamic_view.records[2], dynamic_view.counts[2], foot->status,
        (int8_t)floor_number, x, z, sound);
    return result ? (result == RECVX_ROOM_BAD_ARGUMENT ? -1 : -2) : 0;
}

static int event_foot_play(RecvxEventRuntime *r, const RecvxEventFootWork *foot,
    int floor_sound, int type, int enabled, int actor)
{
    if (!r->call_foot_se) return -2;
    const unsigned node = r->data[r->pc - 1u];
    fprintf(stderr, "Event bhFootSeCall: pc=0x%x task=%d kind=%u actor=%u node=%u "
                    "sound=%d enabled=%u position=%.6f,%.6f,%.6f\n",
            r->pc, r->task, foot->task->work_kind, (unsigned)actor, node,
            floor_sound, (unsigned)enabled, foot->position[0], foot->position[1], foot->position[2]);
    const int service = r->call_foot_se(r->call_foot_se_context,
        (unsigned)floor_sound, (unsigned)type, (unsigned)enabled, (unsigned)actor, foot->position);
    if (service == -1) {
        snprintf(r->error, sizeof(r->error),
            "bhFootSeCall backend required at EVT+0x%x sound=%d", r->pc, floor_sound);
        return -2;
    }
    return service ? (service == -2 ? -1 : -2) : 0;
}

static int invalid(RecvxEventRuntime *r, const char *reason)
{
    snprintf(r->error, sizeof(r->error), "%s at EVT+0x%x", reason, r->pc);
    return RECVX_EVENT_INVALID;
}

/* Common30/31 address the selected model node through work->mdl->objP.
 * Keep that host representation separate from the event task bytes; the
 * source writes the staged node only after all interpolation operands have
 * been consumed. */
static int event_selected_pose(RecvxEventRuntime *r, RecvxEventTask *task,
                               RecvxRoomObjectPose **pose, uint32_t *count)
{
    if (!r || !task || !pose || !count) return -2;
    *pose = NULL; *count = 0;
    if (task->work_kind == 2u && event_bound_transform(r, task->work_index)) {
        if (!r->object_pose) return -2;
        const int result = r->object_pose(r->object_transform_context,
            task->work_index, pose, count);
        if (result) return result;
        return *pose && *count ? 0 : -2;
    }
    if (!r->room) return -2;
    if (task->work_kind == 1) {
        if (task->work_index >= r->room->enemy_pool_count ||
            task->work_index >= RECVX_ROOM_RUNTIME_MAX_ENEMIES) return -1;
        const RecvxRoomActorState *actor = &r->room->actor_state[task->work_index];
        if (actor->pool_slot != task->work_index) return -2;
        for (unsigned record = 0; record < r->room->enemy_count; ++record) {
            if (r->room->enemy_pool_slot[record] != task->work_index) continue;
            const RecvxRoomEnemyContainer *container = &r->room->enemy_models[record];
            if (actor->model_number >= container->model_count) return -1;
            const RecvxRoomEnemyModel *model = &container->models[actor->model_number];
            *pose = model->face_hierarchy ? RECVX_ROOM_FACE_POSE(model->face_hierarchy) : model->pose;
            *count = model->face_hierarchy ? model->face_hierarchy->count : model->object_count;
            return *pose && *count ? 0 : -2;
        }
        return -1;
    }
    if (task->work_kind == 2) {
        if (task->work_index >= r->room->object_count) return -1;
        *pose = r->room->objects[task->work_index].pose;
        *count = r->room->objects[task->work_index].model_object_count;
        return *pose && *count ? 0 : -2;
    }
    if (task->work_kind == 3) {
        if (task->work_index >= r->room->item_count) return -1;
        *pose = r->room->items[task->work_index].pose;
        *count = r->room->items[task->work_index].model_object_count;
        return *pose && *count ? 0 : -2;
    }
    return -2;
}

/* Common36 uses mlwP's root, independently of model_cno and active flags.
 * Ordinary objects retain their one local pose in the room arena. */
static int event_object_root_local36(RecvxEventRuntime *r, RecvxEventTask *task,
    const unsigned char *instruction)
{
    const uint32_t start = r->pc++;
    RecvxRoomObjectPose *pose = NULL;
    uint32_t count = 0;
    const unsigned char *cursor = instruction + 1;
    int result = -2;
    if (!r->room) goto rejected;
    if (r->room->object_count > RECVX_ROOM_RUNTIME_MAX_OBJECTS ||
        task->work_index >= r->room->object_count ||
        task->work_index >= RECVX_ROOM_RUNTIME_MAX_OBJECTS) {
        result = -1;
        goto rejected;
    }
    /* Reserved session slots and id52's graph-owned descriptor are not aliases. */
    if (task->work_index < 4u || r->room->objects[task->work_index].id == 52u)
        goto rejected;
    result = event_selected_pose(r, task, &pose, &count);
    if (count > 256u) { result = -1; goto rejected; }
    if (result) goto rejected;
    source_EnemyNodeCommon36(&cursor, pose[0].position);
    r->pc += (uint32_t)(cursor - (instruction + 1));
    return 1;
rejected:
    r->source_relative_failure = result;
    snprintf(r->error, sizeof(r->error),
        "event.object-root-local36 owner rejected at EVT+0x%x next=0x%x object=%u result=%d prefix=retained replay=refused",
        start, r->pc, (unsigned)task->work_index, result);
    return result;
}

typedef struct EquipmentAngleSelection {
    RecvxEventRuntime *runtime;
    RecvxEventTask *task;
} EquipmentAngleSelection;

static int event_equipment_angle_node(void *context, unsigned node, const int32_t **angles)
{
    EquipmentAngleSelection *selection = context;
    RecvxRoomObjectPose *pose = NULL;
    uint32_t count = 0;
    const int result = event_selected_pose(selection->runtime, selection->task, &pose, &count);
    if (result) return result;
    if (!pose || node >= count) return -2;
    *angles = pose[node].angles;
    return 0;
}

static int event_equipment_saved_position(void *context, unsigned slot,
    const RecvxRoomPositionView **output, const float **position)
{
    EquipmentAngleSelection *selection = context;
    RecvxEventRuntime *runtime = selection->runtime;
    if (!runtime->room || !runtime->saved_event_positions) return -2;
    if (slot >= 4u || slot >= runtime->saved_event_position_count ||
        runtime->room->state.position_count > RECVX_ROOM_RUNTIME_MAX_POSITIONS) return -1;
    const unsigned index = runtime->saved_event_positions[slot];
    if (index >= runtime->room->state.position_count) return -1;
    *output = &runtime->room->state.positions[index];
    RecvxEventObjectRoot root;
    const int result = event_hand_root(runtime, selection->task->work_index, &root);
    if (result) return result;
    *position = root.position;
    return 0;
}

/* Common52 reads the selected work root, including ordinary room items.
 * Equipment and source actors keep their existing authoritative adapters. */
static int event_room_saved_position(void *context, unsigned saved,
    const RecvxRoomPositionView **output, const float **position)
{
    EquipmentAngleSelection *selection = context;
    const RecvxEventRuntime *r = selection->runtime;
    const RecvxEventTask *task = selection->task;
    const RecvxRoomRuntimeView *room = r->room;
    if (!room || !r->saved_event_positions) return -2;
    if (saved >= 4u || saved >= r->saved_event_position_count ||
        room->state.position_count > RECVX_ROOM_RUNTIME_MAX_POSITIONS) return -1;
    const unsigned index = r->saved_event_positions[saved];
    if (index >= room->state.position_count) return -1;
    *output = &room->state.positions[index];
    if (task->work_kind == 3u) {
        if (room->item_count > RECVX_ROOM_RUNTIME_MAX_ITEMS || task->work_index >= room->item_count)
            return -1;
        *position = room->item_state[task->work_index].position;
    } else if (task->work_kind == 2u) {
        if (task->work_index < 4u) return -2;
        if (room->object_count > RECVX_ROOM_RUNTIME_MAX_OBJECTS || task->work_index >= room->object_count)
            return -1;
        *position = room->object_state[task->work_index].position;
    } else return -2;
    return 0;
}

typedef struct EnemySavedPositionSelection {
    RecvxEventRuntime *runtime;
    const RecvxEventTask *task;
    float root[3];
} EnemySavedPositionSelection;

static int event_enemy_saved_position(void *context, unsigned saved,
    const RecvxRoomPositionView **output, const float **position)
{
    EnemySavedPositionSelection *selection = context;
    const RecvxEventRuntime *runtime = selection->runtime;
    const RecvxRoomRuntimeView *room = runtime->room;
    if (!room || !runtime->saved_event_positions) return -2;
    if (saved >= 4u || saved >= runtime->saved_event_position_count ||
        room->state.position_count > RECVX_ROOM_RUNTIME_MAX_POSITIONS) return -1;
    const unsigned index = runtime->saved_event_positions[saved];
    if (index >= room->state.position_count) return -1;
    *output = &room->state.positions[index];
    if (selection->task->work_kind == 0u) {
        const int result = recvx_room_actor_graph_player_position(room, selection->root);
        if (result) return result == RECVX_ROOM_REQUIRED ? -2 : -1;
        *position = selection->root;
        return 0;
    }
    const unsigned slot = selection->task->work_index;
    unsigned record = 0;
    for (; record < room->enemy_count; ++record)
        if (room->enemy_pool_slot[record] == slot) break;
    if (record == room->enemy_count || !room->actor_source_valid[record] ||
        room->actor_source_identity[record].slot != slot) return -2;
    const int result = recvx_room_actor_graph_parent_position(room,
        room->actor_source_identity[record], selection->root);
    if (result) return result == RECVX_ROOM_REQUIRED ? -2 : -1;
    *position = selection->root;
    return 0;
}

static int event_equipment_path51(void *context, unsigned record, unsigned node,
    unsigned saved, const RecvxRoomPositionView **output, float *matrix)
{
    EquipmentAngleSelection *selection = context;
    RecvxEventRuntime *runtime = selection->runtime;
    const RecvxRoomRuntimeView *room = runtime->room;
    if (!room || !runtime->saved_event_positions) return -2;
    if (record >= room->enemy_count || record >= RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        saved >= 4u || saved >= runtime->saved_event_position_count ||
        room->state.position_count > RECVX_ROOM_RUNTIME_MAX_POSITIONS) return -1;
    const unsigned slot = room->enemy_pool_slot[record];
    if (slot == UINT32_MAX) return -2;
    if (slot >= room->enemy_pool_count || slot >= RECVX_ROOM_RUNTIME_MAX_ENEMIES) return -1;
    const unsigned position = runtime->saved_event_positions[saved];
    if (position >= room->state.position_count) return -1;
    /* Resolve the current record mapping, then the source generation/model at
     * its actual joint read. No active/hidden/sleep filter is authored here. */
    *output = &room->state.positions[position];
    if (!room->actor_source_valid[record] || room->actor_source_identity[record].slot != slot)
        return -2;
    const int result = recvx_room_actor_graph_parent_joint(room,
        room->actor_source_identity[record], node, matrix);
    return result ? result == RECVX_ROOM_REQUIRED ? -2 : -1 : 0;
}

static int event_equipment_interp_node(void *context, unsigned node, RecvxRoomObjectPose **output)
{
    EquipmentAngleSelection *selection = context;
    RecvxRoomObjectPose *pose = NULL;
    uint32_t count = 0;
    const int result = event_selected_pose(selection->runtime, selection->task, &pose, &count);
    if (result) return result;
    if (!pose || node >= count) return -2;
    *output = &pose[node];
    return 0;
}

static int event_position_interp_node(void *context, unsigned node, RecvxRoomObjectPose **output)
{
    EquipmentAngleSelection *selection = context;
    const RecvxEventTask *task = selection->task;
    if (task->work_kind != 2u || (task->work_index < 4u &&
        !event_bound_transform(selection->runtime, task->work_index))) return -2;
    return event_equipment_interp_node(context, node, output);
}

static int event_equipment_interp_store(void *context, unsigned axis, unsigned angle, float value)
{
    EquipmentAngleSelection *selection = context;
    RecvxEventObjectRoot root;
    const int result = event_hand_root(selection->runtime, selection->task->work_index, &root);
    if (result) return result;
    if (!isfinite(value)) return -1;
    if (angle) {
        if ((double)value < -2147483648.0 || (double)value >= 2147483648.0) return -1;
        root.angles[axis] = (int32_t)value;
    } else root.position[axis] = value;
    return 0;
}

/* Common44 uses the same sample for session equipment, player and platform work.
 * Store only the axes reached by the original mask, without changing the pose matrices. */
static int event_position_interp_store(void *context, unsigned axis, unsigned angle, float value)
{
    EquipmentAngleSelection *selection = context;
    RecvxEventRuntime *r = selection->runtime;
    const RecvxEventTask *task = selection->task;
    RecvxRoomRuntimeView *room = r->room;
    if (angle || axis >= 3u || !isfinite(value)) return -1;
    if (task->work_kind == 2u && event_bound_transform(r, task->work_index))
        return event_equipment_interp_store(context, axis, angle, value);
    if (!room) return -2;

    if (task->work_kind <= 1u) {
        RecvxEventObjectRoot root;
        if (task->work_kind == 0u && (!r->player_actor || !r->player_state)) return -2;
        const int resolved = event_common_root(r, task, &root);
        if (resolved) return resolved;
        root.position[axis] = value;
        const int published = task->work_kind == 0u ?
            recvx_room_actor_graph_player_root_publish(room, r->player_actor, r->player_state) :
            recvx_room_actor_graph_enemy_root_publish(room, task->work_index);
        return published ? (published == RECVX_ROOM_REQUIRED ? -2 : -1) : 0;
    }
    if (task->work_kind == 2u) {
        float *position = NULL;
        int result = recvx_room_actor_graph_event_object_position(room, task->work_index, &position);
        if (result) return result == RECVX_ROOM_REQUIRED ? -2 : -1;
        position[axis] = value;
        result = recvx_room_actor_graph_event_object_position_publish(room, task->work_index, axis);
        return result ? (result == RECVX_ROOM_REQUIRED ? -2 : -1) : 0;
    }
    return -2;
}

static int event_equipment_interpolation(RecvxEventRuntime *runtime, RecvxEventTask *task,
    const unsigned char *operand)
{
    const unsigned selector = operand[1];
    const unsigned width = selector >= 43u ? 5u : 3u;
    if (!fits(runtime, runtime->pc, width) || !task->loop_count3) return -1;
    ++runtime->pc; /* bhCommonCtr opcode; generated source consumes the rest. */
    const unsigned char *cursor = operand + 1;
    EquipmentAngleSelection selection = {runtime, task};
    int result;
#define EQUIPMENT_INTERPOLATE_CASE(number) \
    case number: result = source_EquipmentCommon##number(&cursor, task->position_points, \
        task->angle_points, task->loop_count2, task->loop_count3, task->model_cno, \
        event_equipment_interp_store, event_equipment_interp_node, &selection); break
    switch (selector) {
        EQUIPMENT_INTERPOLATE_CASE(28);
        EQUIPMENT_INTERPOLATE_CASE(29);
        EQUIPMENT_INTERPOLATE_CASE(30);
        EQUIPMENT_INTERPOLATE_CASE(31);
        EQUIPMENT_INTERPOLATE_CASE(32);
        EQUIPMENT_INTERPOLATE_CASE(33);
        EQUIPMENT_INTERPOLATE_CASE(43);
    case 44:
        result = source_EquipmentCommon44(&cursor, task->position_points,
            task->angle_points, task->loop_count2, task->loop_count3, task->model_cno,
            event_position_interp_store, event_position_interp_node, &selection);
        break;
        EQUIPMENT_INTERPOLATE_CASE(45);
        default: return -2;
    }
#undef EQUIPMENT_INTERPOLATE_CASE
    runtime->pc += (uint32_t)(cursor - (operand + 1));
    return result ? result : 1;
}


static float event_common_interp(float from, float to, unsigned linear, float frame)
{
    if (linear) return from + (to - from) * frame;
    const float t2 = frame * frame, t3 = t2 * frame;
    const float w0 = -0.5f * frame + t2 - 0.5f * t3;
    const float w1 = 1.0f - 2.5f * t2 + 1.5f * t3;
    const float w2 = 0.5f * frame + 2.0f * t2 - 1.5f * t3;
    const float w3 = -0.5f * t2 + 0.5f * t3;
    return from * w0 + from * w1 + to * w2 + to * w3;
}

static int compare_value(RecvxEventRuntime *r, unsigned value_selector, unsigned index,
                         int wide, int32_t *value)
{
    if (!value) return -1;
    if (wide) {
        switch (value_selector) {
        case 5:
            if (!r->player_hp) return -2;
            *value = *r->player_hp;
            return 0;
        case 7: *value = r->message_selection; return 0; /* sys->mes_sel */
        case 9:
            if (!r->stage_timer) return -2;
            *value = *r->stage_timer;
            return 0; /* sys->stv_tm */
        case 10:
            if (!r->room) return -2;
            if (index >= r->room->enemy_count) return -1;
            {
                const unsigned slot = r->room->enemy_pool_slot[index];
                if (slot >= r->room->enemy_pool_count) return -1;
                if(recvx_room_actor_graph_enemy_hp(r->room,slot,value)) return -2;
            }
            return 0;
        default:
            snprintf(r->error, sizeof(r->error),
                     "event compare value selector %u unsupported at EVT+0x%x", value_selector, r->pc);
            return -2;
        }
    }
    switch (value_selector) {
    case 0: *value = r->stage; return 0; /* sys->stg_no */
    case 1: *value = r->room_number; return 0; /* sys->rom_no */
    case 2:
        if (!r->room) return -2;
        /* CmpB reads cam.ncut. An event camera can replace the view without
         * changing the ordinary cut used by the room's continuous script. */
        *value = (int32_t)((r->room->event_camera_active &&
            r->room->camera.cut_index == UINT32_MAX && r->room->static_camera.valid) ?
            r->room->static_camera.cut_index : r->room->camera.cut_index);
        return 0;
    case 8:
        if (!r->interaction_item_id) return -2;
        *value = *r->interaction_item_id;
        return 0; /* sys->sb_id */
    case 15: *value = r->position_number; return 0; /* sys->pos_no */
    case 17:
        /* Source bhEtask is the array base, distinct from bhCetask. */
        *value = r->tasks[0].weapon_panel_number;
        return 0;
    case 21:
        if (!r->room_case_owner) return -2;
        *value = *r->room_case_owner; return 0; /* sys->rcase */
    case 23: *value = r->game_mode; return 0; /* sys->gm_mode */
    case 24: *value = r->player_id; return 0; /* sys->ply_id */
    case 25: *value = r->costume_owner ? *r->costume_owner : r->costume; return 0; /* sys->costume */
    default:
        snprintf(r->error, sizeof(r->error),
                 "event compare value selector %u unsupported at EVT+0x%x", value_selector, r->pc);
        return -2;
    }
}

static int compare_relation(int32_t left, unsigned relation, int32_t right)
{
    switch (relation) {
    case 0: return left == right;
    case 1: return left > right;
    case 2: return left >= right;
    case 3: return left < right;
    case 4: return left <= right;
    case 5: return left != right;
    default: return -1;
    }
}

int recvx_event_bind(const RecvxRoomResourceView *room, RecvxEventRuntime *r)
{
    RecvxRoomEventView event;
    if (!r) return RECVX_EVENT_INVALID;
    memset(r, 0, sizeof(*r));
    r->task = -1;
    r->etc_index = 0;
    if (recvx_room_event_view(room, &event, r->error, sizeof(r->error)))
        return RECVX_EVENT_INVALID;
    r->data = room->data + room->event_offset;
    r->text_archive_entry = room->text_archive_entry;
    r->size = room->size - room->event_offset;
    if (room->size > UINT32_MAX) return invalid(r, "event room exceeds 32-bit offset range");
    r->room_offset = room->event_offset;
    r->scenario[0] = event.scd0_offset;
    r->scenario[1] = event.scd1_offset;
    /* The first script starts after the contiguous uint32 offset table.
     * Event_init indexes this table with event_id+2, not evd+event_id. */
    r->script_floor = event.scd0_offset;
    if (event.scd1_offset < r->script_floor) r->script_floor = event.scd1_offset;
    if (event.evd_offset && event.evd_offset < r->script_floor) r->script_floor = event.evd_offset;
    if (r->script_floor < 8 || (r->script_floor & 3u))
        return invalid(r, "event offset table has no bounded script start");
    r->table_words = r->script_floor/4;
    for (uint32_t i = 0; i < r->table_words; ++i) {
        const uint32_t offset = read32(r->data+i*4u);
        if (!fits(r, offset, 2)) return invalid(r, "event table target out of bounds");
    }
    return RECVX_EVENT_DONE;
}

/* The door request has been published. Complete only observed, unambiguous
 * ed mappings. Never run the scenario again or advance actor/event clocks. */
void recvx_event_departure_deaths(RecvxEventRuntime *r)
{
    if(!r || !r->tracking_deaths || r->source_relative_failure || !r->room || !r->flags[3].words)return;
    RecvxEventFlags *flags=&r->flags[3];
    for(unsigned i=0;i<RECVX_ROOM_RUNTIME_MAX_ENEMIES;++i) {
        const unsigned key=r->death_check[i].bit_plus_one;
        if(!key || key>1024u || ((key-1u)>>5)>=flags->count)continue;
        if(recvx_room_actor_graph_departed_enemy(r->room,i,r->death_check[i].identity))
            (void)recvx_game_bit_flag_set(flags->words,flags->count,key-1u);
    }
    r->tracking_deaths=0;
}

int recvx_event_begin_scenario(RecvxEventRuntime *r, unsigned scenario)
{
    if (!r || !r->data || scenario > 1 || !fits(r, r->scenario[scenario], 1))
        return RECVX_EVENT_INVALID;
    r->pc = r->scenario[scenario];
    r->tracking_deaths=scenario==1u;
    memset(r->death_check,0,sizeof(r->death_check));
    r->branch_depth = 0;
    r->task = -1;
    r->error[0] = 0;
    /* bhInitEvent selects bhEtask before scd0; bhScenarioCheck itself does
     * not replace bhCetask when scd1 runs after a scheduler pass. */
    if (!scenario) r->current_work_task = 0;
    return RECVX_EVENT_DONE;
}


/* Borrow only B1's reached session angle, without imposing model/floor or
 * previous-transform dependencies that this original predicate never reads. */
static int event_obj_dpos_session_angle(void *context, unsigned index, int32_t **angle)
{
    RecvxEventRuntime *r = context;
    if (!r || !angle || index >= 3u) return -1;
    *angle = NULL;
    if (!r->object_root) return -2;
    RecvxEventObjectRoot root = {0};
    const int result = r->object_root(r->object_transform_context, index, &root);
    if (result) return result == -1 ? -1 : -2;
    if (!root.angles) return -2;
    *angle = &root.angles[1];
    return 0;
}

/* B1 may normalize or step an angle before a later publication refusal.
 * Keep its consumed identity even inside Ewhile, until normal room rebind. */
static int event_obj_dpos_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->opcode != 0xb1u || !fits(r, opcode_pc, 6u) ||
        r->pc != opcode_pc + 6u) return result;
    r->source_relative_failure = result;
    fprintf(stderr, "Native boundary failure: boundary=event.obj-dpos.prefix "
        "caller=bhObjDposCk pc=0x%x next_pc=0x%x task=%d event=%u "
        "stage=%u room=%u case=%u generation=%llu record=%u node=%u result=%d "
        "partial_writes=retained replay=refused\n",
        opcode_pc, r->pc, r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number, (unsigned)r->room_case,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
        (unsigned)r->data[opcode_pc + 1u], (unsigned)r->data[opcode_pc + 5u], result);
    return result;
}

enum {
    EVENT_LOOP_FOR,
    EVENT_LOOP_WHILE,
    EVENT_LOOP_SLEEP
};

/* A camera insert can overlap manual descent. Player128 retains the pose,
 * so A4 can finish before the wait for a full descent expires. Only shorten
 * the final wait whose entire continuation hands control back to the player.
 * The original Set, CineSet and End still run through the event dispatcher. */
static int event_descent_landed(const RecvxEventRuntime *r, const RecvxEventTask *task)
{
    static const unsigned char release[] = {
        0x05,6,26,0,0,0,  /* enable Pad */
        0x05,5,29,0,0,0,  /* set st_flg mask 0x4 */
        0x12,4, 0xff,0
    };
    if (r->task < 0 || !task->active || task->pc != r->pc || task->loop_depth != 1u ||
        r->branch_depth || r->pc < 7u || !fits(r, r->pc - 7u, 10u + sizeof(release)))
        return 0;
    const unsigned char *start = r->data + r->pc - 7u;
    if (start[0] != 0x64u || start[1] != 128u || start[2] != 0xa4u || start[3] != 1u ||
        start[5] || start[6] != 0xf8u || read16(start + 8u) <= 1u ||
        memcmp(start + 10u, release, sizeof(release)))
        return 0;
    if (!r->room || r->room->event_camera_active || !r->room->actor_graph_generation ||
        !r->player_actor || !r->player_status_flags || !r->player_hp || *r->player_hp < 0 ||
        !r->flags[6].words || !r->flags[6].count || !r->flags[10].words || !r->flags[10].count ||
        /* Only Pad may still be disabled. Keep independent script locks. */
        r->flags[6].words[0] != ~UINT32_C(0x20) ||
        (r->flags[10].words[0] & 0x45u) != 0x44u)
        return 0;
    /* bhCPM2_act_kdd clears the stair locks and marks the landing footstep
     * before returning to the basic action. A reset alone is not a landing. */
    const uint8_t *mode = r->player_actor->mode;
    const uint32_t status = *r->player_status_flags;
    return mode[0] == 1u && !mode[1] && !mode[2] && !mode[3] &&
        !(status & (0x80010010u | 0x01000000u)) && (status & 0x200u);
}

int recvx_event_waits_for_confirm(const RecvxEventRuntime *r)
{
    if (!r || !r->data) return 0;
    for (unsigned i = 0; i < sizeof(r->tasks) / sizeof(r->tasks[0]); ++i) {
        const RecvxEventTask *task = &r->tasks[i];
        if (!task->active || !task->loop_depth || task->loop_depth > RECVX_EVENT_LOOP_CAPACITY)
            continue;
        const unsigned depth = task->loop_depth - 1u;
        const uint32_t condition = task->loop_condition[depth];
        if (task->loop_kind[depth] != EVENT_LOOP_WHILE || !fits(r, condition, 8u) ||
            task->loop_target[depth] != condition + 6u || task->pc != condition + 7u)
            continue;
        const unsigned char *p = r->data + condition;
        if (p[0] != 0x5du || p[6] != 0xfeu || (p[7] != 0xfdu && p[7] != 0xf3u))
            continue;
        if ((p[1] == 11u && p[2] <= 2u) || (p[2] >= 3u && p[2] <= 5u))
            return 1;
    }
    return 0;
}

/* These script assets encode an eight-byte zero-frame move as Common34.
 * Recognize the exact locations and byte windows before using Common24,
 * whose source control and services match these calls with frame zero. */
static const char *event_missing_common34_frame(const RecvxEventRuntime *r)
{
    if (r->opcode != 0x69u || r->room_case != 0u) return NULL;
    static const unsigned char rm3120[] = {
        0x24,1,2,0, 0x69,34,1,1,1,1,0,6,
        0x0a,36,1,0, 0x0a,37,1,0, 0x0a,38,1,0, 0x0a,39,1,0,
        0x0a,40,1,0, 0x0a,41,1,0, 0x0a,42,1,0};
    if (r->stage == 3u && r->room_number == 12u &&
        r->room_offset == 0x1aaf00u && r->pc == 0x232u &&
        fits(r, r->pc - 4u, sizeof(rm3120)) &&
        !memcmp(r->data + r->pc - 4u, rm3120, sizeof(rm3120)))
        return "RM3120-SCD0-MISSING-FRAME";

    /* RM6100 event23 closes Steve's cutscene. f8 f9 01 00 is the
     * one-tick Sleep command, followed by visibility and control release. */
    static const unsigned char rm6100[] = {
        0xfe,0xfd, 0x69,34,0,1,5,0,0,6, 0xf8,0xf9,1,0,
        0x20,7,2,1, 0x20,8,2,1, 0x20,9,2,1, 0x20,10,2,1, 0x20,11,2,1,
        0x24,1,1,0, 0x67,0x80, 0xff,0};
    if (r->stage == 6u && r->room_number == 10u &&
        ((r->room_offset == 0x1f2d80u && r->pc == 0x1880u) ||
         (r->room_offset == 0x1f34c0u && r->pc == 0x18acu)) &&
        r->task >= 0 && r->task < 16 && r->tasks[r->task].event_id == 23u &&
        r->tasks[r->task].work_kind == 1u &&
        fits(r, r->pc - 2u, sizeof(rm6100)) &&
        !memcmp(r->data + r->pc - 2u, rm6100, sizeof(rm6100)))
        return "RM6100-EVENT23-MISSING-FRAME";
    return NULL;
}

/* RM5820 event 19 uses the Japanese second voice cue number on both
 * discs. US has one timed, textless stream for both voices (FF02,1,FFFF).
 * Keep the script cue identity for localized subtitles and run that stream
 * through the ordinary room-message controller. Never clamp other indices. */
static unsigned event_room_message_index(const RecvxEventRuntime *r, unsigned index)
{
    static const unsigned char cue[] = {0x1f,0,3,1, 0x19,1,12,2,1,0,0,0};
    const RecvxRoomResourceView *view = r->room->resource;
    if (index == 3u && r->game_mode == 3 && r->stage == 5u && r->room_number == 82u &&
        !r->room_case && r->room_offset == 0x1f5080u && r->pc == 0x2322u &&
        r->task >= 0 && r->task < 16 && r->tasks[r->task].event_id == 19u &&
        fits(r, r->pc, sizeof(cue)) && !memcmp(r->data + r->pc, cue, sizeof(cue)) &&
        view->data && view->size == 6516600u && view->root_offset == 128u &&
        read32(view->data + 128u + 0x38u) == 151080u &&
        read32(view->data + 128u + 0xb0u) == 3u &&
        read32(view->data + 151080u + 12u) == 100u &&
        read32(view->data + 151180u) == 0x0001ff02u &&
        view->data[151184u] == 255u && view->data[151185u] == 255u)
        return 2u;
    return index;
}

/* US/JP scd1. These encounters can be seen from the entrance in shoulder
 * view. Admit their original release blocks as soon as scd0 has prepared
 * them. Leave the actual CUT and the script's progress/death checks intact. */
static int event_shoulder_zombie_entry(const RecvxEventRuntime *r)
{
    if (r->task != -1 || !r->room) return 0;
    if (r->stage == 0u && r->room_number == 3u && r->room_case == 1u &&
        r->scenario[1] == 0x574u && r->pc == 0x692u) {
        /* RM0031 return. Only the CUT 2 comparison changes. */
        static const unsigned char gate[] = {
            1,0x2a, 4,1,108,0,0,1, 1,0x20, 6,2,0,2, 5,6,27,0,0,0,
            0x14,0,0,3, 0x14,0,1,4, 5,4,5,0,0,0, 5,1,108,0,0,0, 3,0,3,0
        };
        return fits(r, 0x688u, sizeof(gate)) &&
            !memcmp(r->data + 0x688u, gate, sizeof(gate));
    }
    if (r->room_case) return 0;
    if (r->stage == 3u && r->room_number == 7u &&
        r->scenario[0] == 0x34u && r->scenario[1] == 0x246u && r->pc == 0x278u) {
        /* RM3070 警卫室。scd0 只把存活的记录 1 切到 type 8，关闭受击并开启地面 9。
         * scd1 已检查死亡位和 rm2。由原分支恢复 Common46、SubCtr143 并关闭地面 9。 */
        static const unsigned char office[] = {
            1,0x2c, 4,4,2,0,0,0, 4,10,22,0,9,0, 0x65,1,1,0, 0x69,46,1,0,
            0x67,143,1,0,0,0, 0x0c,9,1,0, 5,4,2,0,0,1, 5,10,22,0,9,1, 3,0
        };
        const RecvxEventFlags *death = &r->flags[3];
        const unsigned death_bit = 125u;
        if (!fits(r, 0x270u, sizeof(office)) || memcmp(r->data + 0x270u, office, sizeof(office)) ||
            !death->words || death->count <= death_bit / 32u ||
            (death->words[death_bit / 32u] & (UINT32_C(0x80000000) >> (death_bit & 31u)))) return 0;
        uint32_t slot;
        if (event_enemy_link_slot(r, 1u, &slot)) return 0;
        const RecvxRoomActorState *actor = &r->room->actor_state[slot];
        const uint32_t flags = r->room->enemy_state[slot].flags;
        return actor->pool_slot == slot && actor->id == 1u && actor->type == 8u &&
            (flags & 0x23u) == 1u;
    }
    if (r->stage == 1u && r->room_number == 10u &&
        r->scenario[1] == 0x2eeu && r->pc == 0x352u) {
        /* RM1100: rm5 set, CUT 1, then the first of five survivor checks.
         * scd0 CamInfoSet enables CUT 1 only on the mp70 bridge route.
         * The other route must never acquire this encounter. */
        static const unsigned char bridge[] = {
            1,0x58, 4,4,5,0,0,0, 6,2,0,1, 1,12, 4,3,78,0,0,1, 0x24,1,0,1
        };
        return r->room->cut_enabled_override[1] == 2u &&
            fits(r, 0x34au, sizeof(bridge)) && !memcmp(r->data + 0x34au, bridge, sizeof(bridge));
    }
    if (r->stage == 9u && r->room_number == 19u &&
        r->scenario[1] == 0x52u && r->pc == 0x114u) {
        /* RM9190: ev303 clear, CUT 3, set ev303 and rm0. Only advance an
         * actual survivor waiting at Ewhile. Event 1 can reset the room. */
        static const unsigned char lab[] = {
            1,0x18, 4,1,0x2f,1,0,1, 6,2,0,3, 5,1,0x2f,1,0,0, 5,4,0,0,0,0, 3,0
        };
        static const uint32_t wait_pc[] = {0x3d3u, 0x425u, 0x46fu};
        if (!fits(r, 0x10cu, sizeof(lab)) || memcmp(r->data + 0x10cu, lab, sizeof(lab))) return 0;
        for (unsigned i = 0; i < 3u; ++i) {
            const RecvxEventTask *task = &r->tasks[12u + i];
            if (task->active && task->event_id == 12u + i && task->pc == wait_pc[i]) return 1;
        }
    }
    return 0;
}

/* RM2000 喷泉广场。仅提前下层入口已摆好的普通个体，沿用各自的
 * InitModelSet。翻入者由地面 14 和事件 0 切换动作，不能提前。 */
static int event_shoulder_bandersnatch_entry(const RecvxEventRuntime *r)
{
    if (r->stage != 2u || r->room_number || r->room_case || r->position_number ||
        r->task != -1 || !r->room || r->scenario[0] != 0xcu || r->scenario[1] != 0x2f2u)
        return 0;

    unsigned record;
    if (r->pc == 0x220u) {
        /* scd0 已检查 ed95。只让上层记录 0 走原 Else，不置 ev173。 */
        static const unsigned char upper[] = {
            0x67,143,1,0,0,0, 1,12, 4,1,173,0,0,1, 0x24,1,0,0, 2,6, 0x24,1,0,1, 3,0
        };
        if (!fits(r, 0x218u, sizeof(upper)) || memcmp(r->data + 0x218u, upper, sizeof(upper)))
            return 0;
        record = 0u;
    } else if (r->pc == 0x3f4u || r->pc == 0x412u) {
        /* scd1 的两个 CUT 各有独立的一次位和死亡位。原分支仍检查并写回。 */
        static const unsigned char plaza[] = {
            1,0x48, 4,4,0,0,0,1, 6,15,0,0,
            1,0x1c, 6,2,0,0, 4,4,1,0,0,1, 4,3,96,0,0,1, 0x24,1,1,1, 5,4,1,0,0,0, 3,0,
            1,0x1c, 6,2,0,1, 4,4,2,0,0,1, 4,3,95,0,0,1, 0x24,1,0,1, 5,4,2,0,0,0, 3,0, 3,0
        };
        if (!fits(r, 0x3e6u, sizeof(plaza)) || memcmp(r->data + 0x3e6u, plaza, sizeof(plaza)))
            return 0;
        record = r->pc == 0x3f4u ? 1u : 0u;
        const RecvxEventFlags *once = &r->flags[4];
        int released;
        if (recvx_game_bit_flag_check(once->words, once->count, 2u - record, &released) || released)
            return 0;
    } else return 0;

    const RecvxEventFlags *death = &r->flags[3];
    int dead;
    uint32_t slot;
    if (recvx_game_bit_flag_check(death->words, death->count, 95u + record, &dead) || dead ||
        event_enemy_link_slot(r, record, &slot)) return 0;
    const RecvxRoomActorState *actor = &r->room->actor_state[slot];
    const RecvxRoomEntityState *enemy = &r->room->enemy_state[slot];
    return actor->pool_slot == slot && actor->id == 9u && !actor->type &&
        (enemy->flags & 3u) == 1u && (enemy->status_flags & 0x1000000u);
}

/* Only scd0 can opt an existing standing enemy into a larger wave.
 * Keep the EGG, controller, death bit and original save lifetime together. */
static int event_hard_zombie(const RecvxEventRuntime *r, unsigned record, unsigned model,
    unsigned bit, uint32_t entry, uint32_t death)
{
    uint32_t slot;
    if (event_enemy_link_slot(r, record, &slot) || !r->room->actor_source_valid[record] ||
        !recvx_room_actor_graph_link_parent_valid(r->room, r->room->actor_source_identity[record], slot))
        return 0;
    const RecvxRoomEntityView *egg = &r->room->enemies[record];
    const RecvxRoomActorState *actor = &r->room->actor_state[slot];
    return egg->id == 1u && !egg->type && egg->model_version == model && egg->work_number == slot &&
        actor->pool_slot == slot && actor->id == 1u && !actor->type &&
        (r->room->enemy_state[slot].flags & 3u) == 1u &&
        fits(r, entry, 4u) && fits(r, death, 4u) &&
        read16(r->data + entry) == (0x22u | (record << 8)) && read16(r->data + entry + 2u) == bit &&
        read16(r->data + death) == (0x0du | (record << 8)) && read16(r->data + death + 2u) == bit;
}

static int event_hard_flag(const RecvxEventRuntime *r, unsigned bank, unsigned bit, int expected)
{
    int set;
    const RecvxEventFlags *flags = &r->flags[bank];
    return !recvx_game_bit_flag_check(flags->words, flags->count, bit, &set) && set == expected;
}

/* The forecourt resets its own group when ev109 is armed on another route.
 * Only change the one exclusion in that reset, never an ordinary re-entry,
 * first reveal, DieCk write, or a death restored from an unarmed save. */
static int event_hard_forecourt(const RecvxEventRuntime *r)
{
    static const unsigned char wave[] = {
        1,0x3c, 4,1,109,0,0,0, 0x63,3, 1,0x12, 6,17,0,2,
        5,3,6,0,0,1, 5,3,9,0,0,0, 2,14, 5,3,6,0,0,0, 5,3,9,0,0,1,
        5,3,7,0,0,1, 5,3,8,0,0,1, 5,1,109,0,0,1, 3,0
    };
    return r->hard_story && r->task == -1 && !r->stage && r->room_number == 3u &&
        r->room_case == 1u && (r->pc == 0x96u || r->pc == 0x9eu) &&
        r->scenario[0] == 0x1cu && r->scenario[1] == 0x574u &&
        fits(r, 0x80u, sizeof(wave)) && !memcmp(r->data + 0x80u, wave, sizeof(wave)) &&
        event_hard_flag(r, 1, 108, 1) && event_hard_flag(r, 1, 109, 1) &&
        event_hard_zombie(r, 2, 2, 6, 0x330, 0x574) &&
        event_hard_zombie(r, 5, 10, 9, 0x33c, 0x580);
}

/* Feed bhInitModelSet a show operand only for a surviving record.
 * Never undo the source hide after it has already retired the enemy. */
static int event_hard_survivor(const RecvxEventRuntime *r)
{
    if (!r->hard_story || r->task != -1 || !r->room || r->pc >= r->scenario[1]) return 0;
    if (!r->stage && r->room_number == 16u && !r->room_case && r->pc == 0x374u) {
        /* Medical passage. Avoid the opposite entrance's disabled hitboxes. */
        static const unsigned char gate[] = {
            0x24,2,14,1, 0x24,1,0,0, 0x24,1,1,0, 1,12, 4,1,138,0,0,1, 0x24,1,2,0
        };
        return r->scenario[0] == 8u && r->scenario[1] == 0x48eu &&
            fits(r, 0x36cu, sizeof(gate)) && !memcmp(r->data + 0x36cu, gate, sizeof(gate)) &&
            event_hard_flag(r, 1, 138, 1) && event_hard_flag(r, 4, 1, 0) &&
            event_hard_flag(r, 3, 52, 0) && event_hard_zombie(r, 1, 0, 52, 0x18c, 0x4a4);
    }
    if (r->stage == 3u && r->room_number == 17u && !r->room_case && r->pc == 0x114u) {
        /* Ventilation room. Leave the initial mechanism sequence alone. */
        static const unsigned char gate[] = {
            1,24, 4,1,231,0,0,1, 0x24,1,0,0, 0x24,1,1,0, 0x24,1,2,0, 0x24,1,3,0, 3,0
        };
        return r->scenario[0] == 0x24u && r->scenario[1] == 0x124u &&
            fits(r, 0x108u, sizeof(gate)) && !memcmp(r->data + 0x108u, gate, sizeof(gate)) &&
            event_hard_flag(r, 1, 34, 1) && event_hard_flag(r, 3, 149, 0) &&
            event_hard_zombie(r, 1, 3, 149, 0xf4, 0x128);
    }
    if (r->stage == 7u && r->room_number == 3u && r->room_case == 1u && r->pc == 0x28u) {
        /* Chris's command room. The later ev349 wave shares ed208. */
        static const unsigned char gate[] = {
            1,16, 4,1,93,1,0,1, 0x24,1,0,0, 0x24,1,1,0, 2,18,
            0x24,1,0,1, 0x24,1,1,1, 0x22,0,208,0, 0x22,1,209,0
        };
        return r->scenario[0] == 8u && r->scenario[1] == 0x70u &&
            fits(r, 0x20u, sizeof(gate)) && !memcmp(r->data + 0x20u, gate, sizeof(gate)) &&
            event_hard_flag(r, 3, 208, 0) && event_hard_zombie(r, 0, 8, 208, 0x3a, 0x88);
    }
    return 0;
}

static int execute(RecvxEventRuntime *r)
{
    const unsigned char *p = r->data+r->pc;
    unsigned char repaired_motion[8];
    const char *repair = event_missing_common34_frame(r);
    if (repair) {
        memcpy(repaired_motion, p, sizeof(repaired_motion));
        repaired_motion[1] = 24;
        p = repaired_motion;
        fprintf(stderr, "Event asset compatibility: id=%s room=%u/%u/%u generation=%llu "
            "pc=0x%x task=%d timer=%u frame=0 width=8 owner=original-Common24\n",
            repair, (unsigned)r->stage, (unsigned)r->room_number, (unsigned)r->room_case,
            (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
            r->pc, r->task, (unsigned)r->timer);
    }
    unsigned bytes = 0;
    uint32_t target;
    switch (r->opcode) {
    case 0: r->branch_depth = 0; return 0; /* bhEnd */
    case 1: /* bhIfelCk: G_Sp is a cursor, not an array of host pointers. */
        if (!fits(r, r->pc, 2) || !branch_target(r, 2u+p[1], &target) ||
            target > UINT32_MAX-4u || r->branch_depth >= 32) {
            fprintf(stderr, "Event branch if invalid: pc=0x%x operand=%u depth=%d size=%zu\n",
                    r->pc, p[1], r->branch_depth, r->size);
            return -1;
        }
        r->branch_cursor = target+4u;
        ++r->branch_depth;
        r->pc += 2;
        return 1;
    case 2: /* bhElseCk */
        /* Original Else/Endif decrement the signed global even without an
         * If (RM1100 event0). Only a positive depth drives false unwinding;
         * the uint32 cursor may wrap while no address is dereferenced. */
        if (!fits(r, r->pc, 2) || r->branch_depth == INT_MIN ||
            !branch_target(r, p[1], &target)) {
            fprintf(stderr, "Event branch else invalid: pc=0x%x operand=%u depth=%d cursor=0x%x\n",
                    r->pc, p[1], r->branch_depth, r->branch_cursor);
            return -1;
        }
        --r->branch_depth; r->branch_cursor -= 4;
        r->pc = target;
        return 1;
    case 3: /* bhEndif */
        if (!fits(r, r->pc, 2) || r->branch_depth == INT_MIN) return -1;
        --r->branch_depth; r->branch_cursor -= 4;
        r->pc += 2;
        return 1;
    case 5: { /* Complete bhSet; keep the original consumed owner boundary. */
        if (!fits(r, r->pc, 6u)) return -1;
        /* These source groups/operations have no defined writable behavior. */
        if (!p[1] || p[1] > 16u) return -1;
        if (p[5] > 5u) {
            /* Preserve the prior bank-error precedence for source-undefined ops. */
            if (!r->flags[p[1]].words) return -2;
            return -1;
        }
        const unsigned char *cursor = p;
        const int extra = p[1] == 3u && !p[5] && event_hard_forecourt(r);
        const int result = source_bhSet(r, &cursor);
        r->pc = (uint32_t)(cursor - r->data);
        if (result < 0) return result;
        /* An explicit ed write after the check takes precedence. */
        if(result>0 && p[1]==3u && r->tracking_deaths) {
            const unsigned key=(read16(p+2)&1023u)+1u;
            for(unsigned i=0;i<RECVX_ROOM_RUNTIME_MAX_ENEMIES;++i)
                if(r->death_check[i].bit_plus_one==key)r->death_check[i].bit_plus_one=UINT16_MAX;
        }
        if (extra && result > 0) {
            const unsigned bit = read16(p + 2u);
            if (recvx_game_bit_flag_clear(r->flags[3].words, r->flags[3].count, bit)) return -1;
            fprintf(stderr, "Hard wave: room=0031 generation=%llu scd0=0x%x ed=%u ev109=1\n",
                (unsigned long long)r->room->actor_graph_generation, r->pc - 6u, bit);
        }
        if (p[1] == 13u && !(read16(p + 2u) & 0x3e0u)) {
            const int published = event_player_work_flags_publish(r, r->flags[13].words[0]);
            if (published) return published;
        }
        return result;
    }
    case 4: { /* bhCk, MSB-first flags; read-only aliases remain distinct. */
        if (!fits(r, r->pc, 6) || p[1] > 16) {
            snprintf(r->error, sizeof(r->error),
                     "bh%s malformed at EVT+0x%x bytes=%u/%u/%u/%u/%u/%u size=%zu",
                     r->opcode == 4 ? "Ck" : "Set", r->pc,
                     (unsigned)p[0], (unsigned)p[1], (unsigned)p[2],
                     (unsigned)p[3], (unsigned)p[4], (unsigned)p[5], r->size);
            return -1;
        }
        /* The original bhCk switch has no case 0. Some room scripts still
         * emit type=0 read-only records (RM_0020 EVT+0x200). Treat that
         * unbound owner as a zero word for the condition only; bhSet type 0
         * remains malformed because the source has no writable owner. */
        if (p[1] == 0) {
            if (r->opcode != 4 || p[5] > 5) return -1;
            const unsigned bit = read16(p + 2) & 1023u;
            const unsigned operation = p[5];
            const unsigned result = operation ^ 0u;
            fprintf(stderr,
                    "Event zero-owner flag check: pc=0x%x bit=%u operation=%u result=%u\n",
                    r->pc, bit, operation, result != 0);
            r->pc += 6;
            return result != 0;
        }
        RecvxEventFlags *flags = &r->flags[p[1]];
        const unsigned bit = read16(p+2)&1023u, word = bit>>5, operation = p[5];
        if (!flags->words) return -2;
        if (word >= flags->count) {
            /* PS2 SYS.rm_flg+8 and SYS.sp_flg+6 both address the saved
             * placement word at +0x88. Keep the original word and bit. */
            if (!((p[1] == 4u && word == 8u) || (p[1] == 6u && word == 6u))) return -1;
            if (!r->flag_word_read) return -2;
            uint32_t value = 0;
            const int fetched = r->flag_word_read(r->flag_word_context, p[1], word, &value);
            if (fetched) return fetched == -1 ? -1 : -2;
            const unsigned result = operation ^ ((value >> (31u-(bit&31u))) & 1u);
            r->pc += 6;
            return result != 0;
        }
        { /* All admitted bhCk paths return in this read-only block. */
            /* RM_0000's natural lighter continuation also depends on the
             * item-trigger callback and event/room flags, not equipment alone.
             * Observe the original owners before any branch consumes them. */
            if (r->trace_arms_check && r->task < 0 &&
                (r->pc == 0x43au || r->pc == 0x440u || r->pc == 0x44au)) {
                fprintf(stderr, "Event lighter continuation gate: pc=0x%x type=%u bit=%u "
                        "operation=%u raw=0x%08x floor=%u etc=%u operand_index=%u\n",
                        r->pc, (unsigned)p[1], bit, operation, flags->words[word],
                        (unsigned)r->floor_index, (unsigned)r->etc_index, (unsigned)p[4]);
            }
            /* 仅在没有地面回调时提前放行。真实回调沿原判断，避免后续 bhSet
             * 清除同帧其它地面交互的回调位。无需写入虚假的 floor_index 或 cb_flg。 */
            if (p[1] == 10u && bit == 22u && p[4] == 9u && !operation &&
                r->shoulder_gameplay && event_shoulder_zombie_entry(r) &&
                !(flags->words[word] & 0x200u)) {
                fprintf(stderr, "Event shoulder zombie release: room=%u/%u/%u generation=%llu "
                    "scd1_pc=0x%x timer=%u floor=%u expected=9 record=1\n",
                    (unsigned)r->stage, (unsigned)r->room_number, (unsigned)r->room_case,
                    (unsigned long long)r->room->actor_graph_generation, r->pc, r->timer,
                    (unsigned)r->floor_index);
                r->pc += 6;
                return 1;
            }
            /* bhCk's callback checks carry an additional source index in the
             * low byte at p[4]. A mismatch returns false after consuming the
             * instruction, before inspecting cb_flg. */
            if (p[1] == 10 && bit == 22 && r->floor_index != p[4]) {
                r->pc += 6;
                return 0;
            }
            if (p[1] == 10 && bit == 23 && r->etc_index != p[4]) {
                r->pc += 6;
                return 0;
            }
            uint32_t value = flags->words[word];
            if (p[1] == 16u && !word && r->game_mode == 3)
                value |= r->battle_selection_mask;
            const unsigned result = operation ^ ((value>>(31u-(bit&31u)))&1u);
            if (result && r->pc == 0x220u && r->shoulder_gameplay &&
                event_shoulder_bandersnatch_entry(r)) {
                fprintf(stderr, "Event shoulder bandersnatch release: room=2/0/0 generation=%llu "
                    "scd0_pc=0x%x timer=%u record=0\n",
                    (unsigned long long)r->room->actor_graph_generation, r->pc, r->timer);
                r->pc += 6;
                return 0;
            }
            /* A pad request alone does not prove that a script took its skip arm. */
            if (result && p[1] == 10u && bit == 3u && !operation && r->task == -1)
                fprintf(stderr, "Event cinematic skip guard matched: archive=%u stage=%u room=%u "
                    "case=%u generation=%llu pc=0x%x timer=%u callback=0x%08x\n",
                    r->text_archive_entry, (unsigned)r->stage, (unsigned)r->room_number,
                    (unsigned)r->room_case,
                    (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
                    r->pc, r->timer, value);
            r->pc += 6;
            return result != 0;
        }
    }
    case 0x06: { /* bhCmpB: opcode, value selector, relation, byte value. */
        if (!fits(r, r->pc, 4)) return -1;
        const unsigned value_selector = p[1], relation = p[2], operand = p[3];
        if (relation > 5) return -1;
        int32_t value;
        const int lookup = compare_value(r, value_selector, 0, 0, &value);
        if (lookup == -1) return -1;
        if (lookup == -2) return -2;
        const int matched = compare_relation(value, relation, (int32_t)operand);
        if (matched < 0) return -1;
        const int shoulder_cut = !matched && value_selector == 2u && r->shoulder_gameplay;
        const int bandersnatch = shoulder_cut && event_shoulder_bandersnatch_entry(r);
        const int early = bandersnatch || (shoulder_cut && event_shoulder_zombie_entry(r));
        if (early)
            fprintf(stderr, "Event shoulder %s release: room=%u/%u/%u generation=%llu "
                "scd1_pc=0x%x timer=%u cut=%d expected=%u\n",
                bandersnatch ? "bandersnatch" : "zombie",
                (unsigned)r->stage, (unsigned)r->room_number, (unsigned)r->room_case,
                (unsigned long long)r->room->actor_graph_generation, r->pc, r->timer, value, operand);
        bytes = 4;
        r->pc += bytes;
        return matched || early;
    }
    case 0x07: { /* bhCmpW: opcode, record, value selector, relation, uint16 value. */
        if (!fits(r, r->pc, 6)) return -1;
        const unsigned index = p[1], value_selector = p[2], relation = p[3];
        const unsigned operand = read16(p + 4);
        if (relation > 5) return -1;
        int32_t value;
        const int lookup = compare_value(r, value_selector, index, 1, &value);
        if (lookup == -1) return -1;
        if (lookup == -2) {
            if (value_selector == 0)
                snprintf(r->error, sizeof(r->error),
                         "event compare value selector 0 unsupported at EVT+0x%x record=%u relation=%u operand=%u",
                         r->pc, index, relation, operand);
            return -2;
        }
        const int matched = compare_relation(value, relation, (int32_t)operand);
        if (matched < 0) return -1;
        bytes = 6;
        r->pc += bytes;
        return matched;
    }
    case 0x08: { /* bhSv: selector, unsigned byte value, padding. */
        /* The source advances bhScePtr by four bytes for every selector,
         * including selectors with no switch case.  Keep that atomic
         * cursor contract: a truncated record must remain retryable. */
        if (!fits(r, r->pc, 4)) return -1;
        const unsigned selector = p[1];
        const unsigned value = p[2];
        switch (selector) {
        case 0:
            r->stage = (uint8_t)value;
            break;
        case 1:
            r->room_number = (uint8_t)value;
            break;
        case 2:
            if (!r->room) return -2;
            r->room->camera.cut_index = value;
            break;
        case 16:
            if (!r->player_actor) return -2;
            if (r->room && r->room->actor_graph_owner) {
                r->pc += 4u; /* bhSv consumes all operands before its work write. */
                RecvxEventObjectRoot root;
                const int result = recvx_room_actor_graph_player_root(r->room, &root);
                if (result) return result == RECVX_ROOM_REQUIRED ? -2 : -1;
                *root.floor = (int8_t)value;
                r->player_actor->floor = *root.floor;
                return 1;
            }
            r->player_actor->floor = (int8_t)value;
            break;
        case 8:
            r->pc += 4u; /* Source consumes before the SYS.sb_id access. */
            if (!r->interaction_item_id) return -2;
            *r->interaction_item_id = (uint16_t)value;
            fprintf(stderr, "Event bhSv pickup owner: pc=0x%x item=%u source=SYS.sb_id\n",
                    r->pc - 4u, value);
            return 1;
        case 18:
            if (!r->player_weapon_number || !r->player_saved_weapon_number)
                return -2;
            *r->player_weapon_number = (uint8_t)value;
            *r->player_saved_weapon_number = (uint8_t)value;
            break;
        case 15:
            r->position_number = (uint8_t)value;
            break;
        case 19:
            r->pc += 4u; /* Source consumes operands before the SYS write. */
            if (!r->effect_slow) return -2;
            *r->effect_slow = (int32_t)value;
            return 1;
        case 20:
            r->etc_index = value;
            break;
        case 21:
            if (!r->room_case_owner) return -2;
            *r->room_case_owner = (uint8_t)value;
            r->room_case = *r->room_case_owner;
            break;
        case 22:
            if (!r->player_items) return -2;
            r->player_items[0] = value;
            break;
        case 25:
            if (r->costume_owner) *r->costume_owner = (int32_t)value;
            else r->costume = (uint8_t)value;
            break;
        default:
            /* bhSv's source switch has no default action. */
            break;
        }
        bytes = 4;
        break;
    }
    case 0x33: { /* bhSetDoorCall -> shared room.c::bhSetDoorDemo owner. */
        if (!fits(r, r->pc, 8)) return -1;
        if (!r->set_door) return -2;
        const unsigned char *cursor = p;
        source_bhSetDoorCall(&cursor, r->set_door);
        bytes = (unsigned)(cursor - p);
        break;
    }
    case 0x89: { /* bhPlayerChangeSet: defer profile replacement to mode4. */
        if (!fits(r, r->pc, 2)) return -1;
        if (!r->player_change_owner || !r->flags[10].words || !r->flags[10].count) return -2;
        const unsigned char *cursor = p;
        source_bhPlayerChangeSet(&cursor, r->player_change_owner, r->flags[10].words);
        bytes = (unsigned)(cursor - p);
        fprintf(stderr, "Event player change requested: task=%d pc=0x%x profile=%d cb=0x%08x deferred=FinishRoom\n",
            r->task, r->pc, *r->player_change_owner, r->flags[10].words[0]);
        break;
    }
    case 0x8a: { /* bhPlayerPoisonCk: read the current player status. */
        if (!fits(r, r->pc, 2u)) return -1;
        if (!r->player_status_flags) return -2;
        const unsigned char *cursor = p;
        const unsigned result = source_bhPlayerPoisonCk(&cursor, r->player_status_flags);
        r->pc = (uint32_t)(cursor - r->data);
        return (int)result;
    }
    case 0xae: { /* bhPlayerPoison2Cr: clear Claire's saved poison bit. */
        if (!fits(r, r->pc, 2u)) return -1;
        if (!r->claire_saved_status) return -2;
        const unsigned char *cursor = p;
        const int result = source_bhPlayerPoison2Cr(&cursor, r->claire_saved_status);
        r->pc = (uint32_t)(cursor - r->data);
        return result;
    }
    case 0x37: { /* bhRoomCaseNo: same SYS byte as bhSv selector21. */
        if (!fits(r, r->pc, 2)) return -1;
        if (!r->room_case_owner) return -2;
        const unsigned char *cursor = p;
        source_bhRoomCaseNo(&cursor, r->room_case_owner);
        r->room_case = *r->room_case_owner;
        bytes = (unsigned)(cursor - p);
        break;
    }
    case 0xb6: { /* bhRoomSoundCase: deferred bank override, not SYS.rcase. */
        if (!fits(r, r->pc, 2)) return -1;
        if (!r->set_room_sound_case) return -2;
        const unsigned char *cursor = p;
        source_bhRoomSoundCase(&cursor, r->set_room_sound_case);
        bytes = (unsigned)(cursor - p);
        break;
    }
    case 0x7d: { /* bhMotionPosSetEnePly: authored enemy-root landing. */
        if(!fits(r,r->pc,4))return -1;
        r->pc+=4; /* Source consumes record/floor/padding before its first read. */
        const int result=recvx_room_actor_graph_motion_position_event(r->room,
            r->player_actor,r->player_state,r->player_pose,r->player_work_count,
            p,r->error,sizeof(r->error));
        return result?result==RECVX_ROOM_REQUIRED?-2:-1:1;
    }
    case 0x98: { /* bhEffectSandSet: record, signs, relative, XYZ halfwords, type/pad. */
        if(!fits(r,r->pc,12))return -1;
        if(!r->room)return -2;
        const int result=recvx_room_actor_graph_worm_sand_event(r->room,p,12,r->error,sizeof(r->error));
        if(result)return result==RECVX_ROOM_REQUIRED ? -2 : -1;
        bytes=12;
        break;
    }
    case 0xd0: /* bhEneLifeSetM */
    case 0x99: { /* bhEnemyHpUp */
        if(!fits(r,r->pc,4)) return -1;
        if(!r->room) return -2;
        const int result=recvx_room_actor_graph_enemy_hp_event(r->room,p,4,r->error,sizeof(r->error));
        if(result) return result==RECVX_ROOM_REQUIRED ? -2 : -1;
        bytes=4;
        break;
    }
    case 0x09: { /* bhSvW: selector, unsigned16 value -> live int32 owner. */
        if (!fits(r, r->pc, 4)) return -1;
        const unsigned selector = p[1];
        const int32_t value = (int32_t)read16(p + 2);
        if (selector == 5) {
            if (!r->player_hp) return -2;
            *r->player_hp = recvx_actor_player_health(value,r->game_mode);
        } else if (selector == 9) {
            if (!r->stage_timer) return -2;
            *r->stage_timer = value;
        } else if (selector >= 11 && selector <= 15) {
            if (!r->room) return -2;
            const unsigned index = selector - 11u;
            if (index >= r->room->enemy_count) return -1;
            const unsigned slot = r->room->enemy_pool_slot[index];
            if (slot >= r->room->enemy_pool_count) return -1;
            const int result=recvx_room_actor_graph_enemy_hp_event(r->room,p,4,r->error,sizeof(r->error));
            if(result) return result==RECVX_ROOM_REQUIRED ? -2 : -1;
        }
        /* Source switch has no default side effect and always returns1. */
        bytes = 4;
        break;
    }
    case 0xbd: { /* bhReTryPointSet -> bhPushGameData, not bhEvtKill. */
        if (!fits(r, r->pc, 2)) return -1;
        /* Source consumes opcode/padding before the checkpoint service. */
        r->pc += 2u;
        if (!r->retry_point) return -2;
        const int result = r->retry_point(r->retry_point_context);
        if (result) return result == -2 ? -1 : -2;
        return 1;
    }
    case 0xbc: { /* bhEvtKill: clear the selected event task status. */
        if (!fits(r, r->pc, 2) || p[1] >= 16) return -1;
        r->tasks[p[1]].active = 0;
        bytes = 2;
        break;
    }
    case 0x14: { /* bhEvtOn -> Event_exec / Event_init */
        if (!fits(r, r->pc, 4)) return -1;
        unsigned task = p[2], id = p[3];
        if (id+2u >= r->table_words) {
            if (r->task != -1 || r->pc != 0x9bcu || task != 3u || id != 39u ||
                !event_castle_skip_alias(r)) return -1;
            target = read32(r->data+(id+2u)*4u);
            fprintf(stderr, "Event asset compatibility: id=RM2040-SKIP-EVENT39 "
                "pc=0x%x task=%u event=%u target=0x%x generation=%llu\n",
                r->pc, task, id, target,
                (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u));
        } else {
            target = read32(r->data+(id+2u)*4u);
            if (!fits(r, target, 2)) return -1;
        }
        if (task >= 16) {
            task = 0;
            while (r->tasks[task].active && task != 15) ++task;
        }
        r->tasks[task].active = 1;
        r->tasks[task].mode0 = r->tasks[task].mode1 = 0;
        r->tasks[task].pc = target;
        r->tasks[task].event_id = id;
        /* Event_init resets the stack cursor and retains cnt[]. */
        r->tasks[task].loop_depth = 0;
        memset(r->tasks[task].position_points, 0, sizeof(r->tasks[task].position_points));
        memset(r->tasks[task].angle_points, 0, sizeof(r->tasks[task].angle_points));
        if(r->trace_arms_check)fprintf(stderr, "Event bhEvtOn create: parent_task=%d task=%u event=%u target=0x%x opcode=0x%02x\n",
                r->task, task, id, target, r->data[target]);
        bytes = 4;
        break;
    }
    case 0x20: { /* Complete bhSetDispObj; source target access follows consume4. */
        if (!fits(r, r->pc, 4) || p[2] > 3) return -1;
        const unsigned char *cursor = p;
        const int result = source_bhSetDispObj(r, &cursor);
        r->pc = (uint32_t)(cursor - r->data);
        return result;
    }
    case 0x24: { /* Complete bhInitModelSet, including reached refusals. */
        if (!fits(r, r->pc, 4)) return -1;
        EventModelSetCall call = {0};
        call.runtime = r;
        unsigned char show[4];
        if (p[1] == 1u && !p[3] && event_hard_survivor(r)) {
            memcpy(show, p, sizeof(show));
            show[3] = 1u;
            p = show;
            fprintf(stderr, "Hard wave: room=%u/%u/%u generation=%llu scd0=0x%x record=%u\n",
                (unsigned)r->stage, (unsigned)r->room_number, (unsigned)r->room_case,
                (unsigned long long)r->room->actor_graph_generation, r->pc, (unsigned)p[2]);
        }
        const unsigned char *cursor = p;
        int result = source_bhInitModelSet(&call, event_model_set_field, &cursor,
            r->player_sleep_count, r->stage, r->room_number, r->room_case);
        r->pc += (uint32_t)(cursor - p);
        if (result > 0 && p[1] == 1u && !p[3] && r->room && r->room->actor_graph_owner)
            recvx_room_actor_graph_enemy_hidden(r->room, p[2]);
        /* Publish each borrowed source field even if a later read refused.
         * No model/control tick is added, and no unrelated scalar is imported. */
        for (unsigned field = 0; field < 2u; ++field) if (call.value[field]) {
            if (call.view[field]) *call.view[field] = *call.value[field];
            if (call.witness[field]) *call.witness[field] = *call.value[field];
        }
        if (result >= 0 && call.player_view_required && !call.view[0]) {
            snprintf(r->error, sizeof(r->error),
                "bhInitModelSet player status view required after source prefix");
            result = -2;
        }
        return result;
    }
    case 0x7e: { /* bhKageSwSet: stflg bit8; any nonzero value enables shadow. */
        if (!fits(r, r->pc, 4)) return -1;
        if (r->room && r->room->actor_graph_owner &&
            (p[1] <= 1 || (p[1] == 2 && !(p[2] < 3u && r->object_scalar_field) &&
                           p[2] < r->room->object_count && r->room->objects[p[2]].id == 52u))) {
            const int result = recvx_room_actor_graph_event_shadow_switch(r->room, p,
                r->player_status_flags, r->error, sizeof(r->error));
            if (result) return result == RECVX_ROOM_REQUIRED ? -2 : -1;
        } else {
            uint32_t *status = NULL;
            if (p[1] == 0) {
                if (!r->player_status_flags) return -2;
                status = r->player_status_flags;
            } else if (p[1] <= 3) {
                if (!r->room) return -2;
                if (p[1] == 1) {
                    if (p[2] >= r->room->enemy_count) return -1;
                    const unsigned slot = r->room->enemy_pool_slot[p[2]];
                    if (slot >= r->room->enemy_pool_count) return -1;
                    status = &r->room->enemy_state[slot].status_flags;
                } else if (p[1] == 2) {
                    const int result = event_object_scalar(r, p[2], RECVX_EVENT_OBJECT_STATUS, &status);
                    if (result) return result;
                } else {
                    if (p[2] >= r->room->item_count) return -1;
                    status = &r->room->item_state[p[2]].status_flags;
                }
            }
            /* Source consumes unknown kinds without touching a work object. */
            const unsigned char *cursor = p;
            source_bhKageSwSet(&cursor, status);
        }
        fprintf(stderr, "Event shadow switch: pc=0x%x kind=%u record=%u enabled=%u generation=%llu\n",
            r->pc, p[1], p[2], p[3] != 0,
            (unsigned long long)(r->room ? r->room->actor_graph_generation : 0));
        bytes = 4;
        break;
    }
    case 0x4e: { /* Complete bhEffBloodSet; preserve reached cursor on failure. */
        if(!r->room)return -2;
        const unsigned char *cursor=p;
        const int result=recvx_room_actor_graph_event_blood_set(r->room,&cursor,r->size-r->pc,
            r->error,sizeof(r->error));
        r->pc+=(uint32_t)(cursor-p);
        return result?(result==RECVX_ROOM_REQUIRED?-2:-1):1;
    }
    case 0x58: { /* Complete bhEffBloodPoolSet2; shared source pool300. */
        if(!fits(r,r->pc,14))return -1;
        if(!r->room)return -2;
        const unsigned char *cursor=p;
        const int result=recvx_room_actor_graph_event_blood_pool(r->room,&cursor,r->error,sizeof(r->error));
        if(result)return result==RECVX_ROOM_REQUIRED?-2:-1;
        bytes=(unsigned)(cursor-p);break;
    }
    case 0xcc: { /* bhEneLookFlgSet: ETTY record -> current enemy pool. */
        if (!fits(r, r->pc, 4)) return -1;
        if (!r->room) return -2;
        if (p[1] >= r->room->enemy_count ||
            r->room->enemy_pool_slot[p[1]] >= r->room->enemy_pool_count) return -1;
        const unsigned char *cursor = p;
        source_bhEneLookFlgSet(&cursor, r->room);
        bytes = (unsigned)(cursor - p);
        break;
    }
    case 0x2f: { /* Complete original bhInitSetKage; source flags and source512. */
        if (!fits(r, r->pc, 4u)) return -1;
        const uint32_t opcode_pc = r->pc;
        const unsigned char *cursor = p;
        EventShadowCall call = {0}; call.runtime = r;
        int result = source_bhInitSetKage(&cursor, &call);
        r->pc = (uint32_t)(cursor - r->data);
        if (call.flags && call.view) *call.view = *call.flags;
        if (call.flags && call.witness) *call.witness = *call.flags;
        if (result >= 0 && (result != 1 || cursor != p + 4u)) result = -1;
        return event_shadow_prefix_result(r, opcode_pc, result);
    }
    case 0x34: { /* Complete bhObjLinkSetPly; p[1] is source padding. */
        if (!fits(r, r->pc, 12)) return -1;
        if (p[2] >= 3u && (!r->room || p[2] >= r->room->object_count)) return -1;
        const uint32_t opcode_pc = r->pc;
        const unsigned char *cursor = p;
        const int result = source_bhObjLinkSetPly(&cursor, r);
        r->pc = (uint32_t)(cursor - r->data);
        if (result < 0) return result;
        if (result != 1 || cursor != p + 12) return -1;
        if (p[2] == 2u && r->player_head_link_applied) {
            const int adjusted = r->player_head_link_applied(opcode_pc);
            if (adjusted) return adjusted;
        }
        fprintf(stderr,"Event player object link: pc=0x%x object=%u node=%u detach=%u owner=%s pose=deferred\n",
            opcode_pc,(unsigned)p[2],(unsigned)p[3],(unsigned)p[4],
            p[2] < 3u ? "session-equipment" : "room-object");
        return 1;
    }
    case 0xa3: { /* Complete bhObjLinkSetPlyItem; p[1] is source padding. */
        if (!fits(r, r->pc, 12)) return -1;
        if (!r->room) return -2;
        if (r->room->item_count > RECVX_ROOM_RUNTIME_MAX_ITEMS ||
            p[2] >= r->room->item_count) return -1;
        /* The setter records the player identity even on detach. Its current
         * model and node are read later by the original item/model consumer. */
        const unsigned char *cursor = p;
        const unsigned result = source_bhObjLinkSetPlyItem(&cursor, r->room);
        if (cursor != p + 12 || result != 1u) {
            r->pc += (uint32_t)(cursor - p);
            r->source_relative_failure = -2;
            snprintf(r->error, sizeof(r->error), "player-item link source cursor/result required");
            return -2;
        }
        const RecvxRoomEntityState *state = &r->room->item_state[p[2]];
        fprintf(stderr, "Event player-item link: pc=0x%x item=%u node=%u detach=%u "
            "offset=%.4f,%.4f,%.4f owner=room-item pose=deferred\n",
            r->pc, (unsigned)p[2], (unsigned)p[3], (unsigned)p[4],
            state->link_offset[0], state->link_offset[1], state->link_offset[2]);
        bytes = (unsigned)(cursor - p);
        break;
    }
    case 0x32: case 0x53: { /* Complete source enemy-parent setters. */
        if (!fits(r, r->pc, 12u)) return -1;
        const uint32_t opcode_pc = r->pc;
        const unsigned char *cursor = p;
        const int result = r->opcode == 0x32u ? source_bhObjLinkSet(&cursor, r) :
            source_bhObjLinkSetEneItem(&cursor, r);
        r->pc = (uint32_t)(cursor - r->data);
        if (result == 1 && r->opcode == 0x32u && p[2] == 2u && r->player_head_link_applied) {
            const int adjusted = r->player_head_link_applied(opcode_pc);
            if (adjusted) return event_enemy_link_prefix_result(r, opcode_pc, adjusted);
        }
        return event_enemy_link_prefix_result(r, opcode_pc, result);
    }
    case 0x6f: { /* Complete bhObjLinkSetObjPly, same source player owner. */
        if(!fits(r,r->pc,12))return -1;
        uint32_t *flags=event_player_work_flags(r);
        if(!r->room || !r->player_state || !flags)return -2;
        const unsigned char *cursor=p;
        const int result=recvx_room_actor_graph_event_object_player_link(r->room,
            &cursor,r->player_state,*flags,r->error,sizeof(r->error));
        if(cursor!=p) {
            r->pc+=(uint32_t)(cursor-p);
            *flags=r->player_state->flags;
            const int projection=event_player_work_flags_publish(r,*flags);
            if(result || projection) {
                r->source_relative_failure=result==RECVX_ROOM_BAD_ARGUMENT?-1:-2;
                return r->source_relative_failure;
            }
        }
        if(result)return result==RECVX_ROOM_BAD_ARGUMENT?-1:-2;
        return 1;
    }
    case 0x51: { /* Complete bhObjLinkSetObjEne; source enemy child owner. */
        if(!fits(r,r->pc,12))return -1;
        if(!r->room)return -2;
        const unsigned char *cursor=p;
        const int result=recvx_room_actor_graph_event_object_enemy_link(r->room,&cursor,r->error,sizeof(r->error));
        if(result) {r->pc+=(uint32_t)(cursor-p);return result==RECVX_ROOM_BAD_ARGUMENT?-1:-2;}
        bytes=(unsigned)(cursor-p);break;
    }
    case 0x54: { /* Complete bhObjLinkSetEneEne; same source enemy owners. */
        if(!fits(r,r->pc,12))return -1;
        if(!r->room)return -2;
        const unsigned char *cursor=p;
        const int result=recvx_room_actor_graph_event_enemy_enemy_link(r->room,&cursor,r->error,sizeof(r->error));
        if(result) {r->pc+=(uint32_t)(cursor-p);return result==RECVX_ROOM_BAD_ARGUMENT?-1:-2;}
        bytes=(unsigned)(cursor-p);break;
    }
    case 0x52: case 0x59: { /* Complete object-parent item/object setters. */
        if (!fits(r, r->pc, 12u)) return -1;
        const uint32_t opcode_pc = r->pc;
        const unsigned char *cursor = p;
        int result = r->opcode == 0x52u ?
            source_bhObjLinkSetObjItem(&cursor, r) : source_bhObjLinkSetObjObj(&cursor, r);
        r->pc = opcode_pc + (uint32_t)(cursor - p);
        if (result == 1 && cursor != p + 12u) {
            snprintf(r->error, sizeof(r->error), "object-parent link source cursor required");
            result = -2;
        }
        if (result < 0) return event_object_link_prefix_result(r, opcode_pc, result);
        if (r->opcode == 0x59u && p[2] < 2u) {
            fprintf(stderr, "Event object-parent link: pc=0x%x opcode=0x59 parent=%u child=%u "
                "node=%u detach=%u generation=%llu owner=session-hand pose=deferred\n",
                opcode_pc, (unsigned)p[1], (unsigned)p[2], (unsigned)p[3], (unsigned)p[4],
                (unsigned long long)r->room->equipment_parent_generation);
            return result;
        }
        const RecvxRoomEntityState *state = r->opcode == 0x52u ?
            &r->room->item_state[p[2]] : &r->room->object_state[p[2]];
        fprintf(stderr, "Event object-parent link: pc=0x%x opcode=0x%02x parent=%u child=%u "
            "node=%u detach=%u offset=%.4f,%.4f,%.4f owner=%s pose=deferred\n",
            opcode_pc, (unsigned)r->opcode, (unsigned)p[1], (unsigned)p[2],
            (unsigned)p[3], (unsigned)p[4], state->link_offset[0], state->link_offset[1],
            state->link_offset[2], r->opcode == 0x52u ? "object-item" : "object-object");
        return result;
    }
    case 0x8e: { /* bhZombieUpDieCk: source opcode 0x8e. */
        if (!fits(r, r->pc, 4)) return -1;
        if (!r->room || !r->flags[4].words || r->flags[4].count == 0) return -2;
        const unsigned enemy = p[1];
        const unsigned bit = read16(p + 2) & 1023u;
        const unsigned word = bit >> 5;
        if (word >= r->flags[4].count) return -1;
        if (enemy < r->room->enemy_count) {
            const unsigned slot = r->room->enemy_pool_slot[enemy];
            if (slot >= r->room->enemy_pool_count || slot >= RECVX_ROOM_RUNTIME_MAX_ENEMIES)
                return -1;
            const RecvxRoomActorState *actor = &r->room->actor_state[slot];
            if (actor->pool_slot != slot) return -1;
            if (actor->id == 1 && (r->room->enemy_state[slot].flags & 2u))
                r->flags[4].words[word] |= 0x80000000u >> (bit & 31u);
        }
        fprintf(stderr, "Event bhZombieUpDieCk accepted: pc=0x%x enemy=%u bit=%u\n",
                r->pc, enemy, bit);
        bytes = 4;
        break;
    }
    case 0xa1: { /* bhTrapDamageSet: original player status owner. */
        if(!fits(r,r->pc,2))return -1;
        if(!r->player_status_flags)return -2;
        const unsigned char *cursor=p;
        const unsigned result=source_bhTrapDamageSet(&cursor,NULL,NULL,NULL,NULL,r->player_status_flags);
        r->pc+=(uint32_t)(cursor-p);return (int)result;
    }
    case 0xa5: { /* bhEneRenderSet: source enemy render-pass selector. */
        if(!fits(r,r->pc,4))return -1;
        if(!r->room)return -2;
        const int result=recvx_room_actor_graph_event_render_set(r->room,p,r->error,sizeof(r->error));
        if(result)return result==RECVX_ROOM_REQUIRED?-2:-1;
        bytes=4;break;
    }
    case 0xa4: { /* bhPlayerKaidanMotion: opcode, branch, ATR index, padding. */
        if (!fits(r, r->pc, 4)) return -1;
        const uint32_t opcode_pc = r->pc;
        r->pc += 4u; /* Source consumes before bhKaidanPlayerMotion writes. */
        if (!r->player_kaidan_motion) return -2;
        const int result = r->player_kaidan_motion(
            r->player_kaidan_motion_context, p[1], p[2], r->error,
            sizeof(r->error));
        if (result) return result;
        fprintf(stderr,
                "Event player staircase motion accepted: pc=0x%x flg=%u idx=%u owner=player-room\n",
                opcode_pc, (unsigned)p[1], (unsigned)p[2]);
        return 1;
    }
    case 0x3a: { /* bhMutekiSetPl: update the live plp->flg damage gate. */
        if (!fits(r, r->pc, 2u)) return -1;
        uint32_t *flags = event_player_work_flags(r);
        if (!flags) return -2;
        const unsigned char *cursor = p;
        const unsigned source_result = source_bhMutekiSetPl(&cursor, flags);
        r->pc = (uint32_t)(cursor - r->data);
        const int published = event_player_work_flags_publish(r, *flags);
        const unsigned long long generation = (unsigned long long)(r->room ?
            r->room->actor_graph_generation : 0u);
        if (published) {
            r->source_relative_failure = published;
            fprintf(stderr,"Native boundary failure: boundary=event.player-invulnerability.publish "
                "caller=bhMutekiSetPl stage=%u room=%u generation=%llu task=%d tick=%u "
                "pc=0x%x consumed_pc=0x%x result=%d\n",
                (unsigned)r->stage,(unsigned)r->room_number,generation,r->task,r->timer,
                (unsigned)(p-r->data),r->pc,published);
            return published;
        }
        fprintf(stderr,"Event player invulnerability: caller=bhMutekiSetPl stage=%u room=%u "
            "generation=%llu pc=0x%x operand=%u flags=0x%08x\n",
            (unsigned)r->stage,(unsigned)r->room_number,generation,(unsigned)(p-r->data),
            (unsigned)p[1],(unsigned)*flags);
        return (int)source_result;
    }
    case 0x3b: { /* Complete bhDefModelSet, including consumed refusals. */
        if (!fits(r, r->pc, 6u)) return -1;
        const unsigned char *cursor = p;
        const int result = source_bhDefModelSet(r, &cursor);
        r->pc = (uint32_t)(cursor - r->data);
        return result;
    }
    case 0x42: { /* bhItmAspdSet: item animation/light speed. */
        if (!fits(r, r->pc, 4)) return -1;
        if (!r->room) return -2;
        if (p[1] >= r->room->item_count || p[1] >= RECVX_ROOM_RUNTIME_MAX_ITEMS) return -1;
        r->room->item_state[p[1]].aspect_speed = p[2];
        bytes = 4;
        break;
    }
    case 0x70: case 0x71: {
        if(!fits(r,r->pc,2u))return -1;
        const unsigned char *cursor=r->data+r->pc;
        const int result=p[0]==0x70u?source_bhEffPush(r,&cursor):source_bhEffPop(r,&cursor);
        r->pc=(uint32_t)(cursor-r->data);
        return result;
    }
    case 0xca: { /* bhEffClearEvt -> original YT/RY/YG shared-owner retirement. */
        if (!fits(r, r->pc, 2)) return -1;
        if (!r->effects) return -2;
        /* Source advances the script cursor before invoking effect retirement.
         * Preserve it and any earlier group/slot writes on service rejection. */
        r->pc += 2;
        if (recvx_room_actor_graph_clear_event_effects(r->room,r->effects,
                r->clear_weapon_effect_expansion,r->weapon_fire_context)) {
            fprintf(stderr,"Event boundary=effect.event-clear.owner caller=bhEffClearEvt "
                "task=%d pc=0x%x next_pc=0x%x tick=%u room_generation=%llu "
                "effect_generation=%llu partial_writes=retained\n",
                r->task,r->pc-2u,r->pc,r->timer,
                (unsigned long long)(r->room?r->room->actor_graph_generation:0u),
                (unsigned long long)r->effects->actor_slot_generation);
            return -2;
        }
        return 1;
    }
    case 0x43: { /* Complete bhEffDispSet; source status is authoritative. */
        if(!fits(r,r->pc,4u))return -1;
        const uint32_t instruction_pc=r->pc;
        const unsigned char *cursor=p;
        const int result=source_bhEffDispSet(r,&cursor);
        r->pc+=(uint32_t)(cursor-p);
        if(result<0) {
            /* This lock survives Event_init/scenario selection. Only a new
             * room Event bind retires the failed source/callback prefix. */
            r->source_relative_failure=result;
            return result;
        }
        fprintf(stderr,"Event bhEffDispSet: pc=0x%x next_pc=0x%x record=%u value=%u owner=shared-work\n",
            instruction_pc,r->pc,(unsigned)p[1],(unsigned)p[2]);
        return result;
    }
    case 0x44: { /* Complete bhEffAmbSet on the same mutable room ambient. */
        if (!fits(r, r->pc, 6u)) return -1;
        const uint32_t instruction_pc = r->pc;
        const unsigned char *cursor = p;
        const int result = source_bhEffAmbSet(r, &cursor);
        r->pc = (uint32_t)(cursor - r->data);
        if (result < 0 && !r->source_relative_failure && r->pc == instruction_pc + 6u) {
            r->source_relative_failure = result;
            fprintf(stderr, "Native boundary failure: boundary=event.ambient.prefix "
                "caller=bhEffAmbSet pc=0x%x next_pc=0x%x task=%d event=%u stage=%u room=%u case=%u "
                "generation=%llu slot=%u result=%d consumed_room_prefix=retained replay=refused\n",
                instruction_pc, r->pc, r->task,
                r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
                (unsigned)r->stage, (unsigned)r->room_number, (unsigned)r->room_case,
                (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
                (unsigned)p[4], result);
        }
        return result;
    }
    case 0x63: { /* bhRandamSet: bhEtask[0].wpnl_no, including scenarios. */
        if (!fits(r, r->pc, 2)) return -1;
        const unsigned limit = p[1];
        /* The source performs a modulo operation with this byte. Treat zero
         * as malformed before consuming host RNG state. */
        if (limit == 0) return -1;
        if (!r->random_state) return -2;
        /* Baseline US rand instruction audit: unsigned wrap, store full state,
         * return low31 bits. Preserve the source float normalization. */
        const int sample = (int)(100.0f * random_fraction(r->random_state));
        r->tasks[0].weapon_panel_number = sample % (int)limit;
        fprintf(stderr, "Event random task value: task=%d owner_slot=0 limit=%u sample=%d weapon_panel=%d "
                        "pc=0x%x source=bhRandamSet\n",
                r->task, limit, sample, r->tasks[0].weapon_panel_number, r->pc);
        bytes = 2;
        break;
    }
    case 0x88: { /* bhEffUVSet: complete source writes to live inline tv UV. */
        if (!fits(r,r->pc,10)) return -1;
        const unsigned char *cursor=p;
        const int result=source_bhEffUVSet(r,&cursor);
        /* Owner resolution follows all operands in the source. A refusal
         * retains the consumed cursor; effect writes are never rolled back. */
        r->pc+=(uint32_t)(cursor-p);
        return result;
    }
    case 0xaa: { /* bhEffUVSet2: complete source writes to the THL surface pvp. */
        if(!fits(r,r->pc,10u))return -1;
        const uint32_t opcode_pc=r->pc;
        const unsigned char *cursor=p;
        const int result=source_bhEffUVSet2(r,&cursor);
        r->pc=(uint32_t)(cursor-r->data);
        if(result<0) {
            r->source_relative_failure=result;
            return result;
        }
        fprintf(stderr,"Event bhEffUVSet2: pc=0x%x next_pc=0x%x record=%u uv=%u,%u,%u,%u owner=screen-surface\n",
            opcode_pc,r->pc,(unsigned)p[1],(unsigned)read16(p+2),(unsigned)read16(p+4),
            (unsigned)read16(p+6),(unsigned)read16(p+8));
        return result;
    }
    case 0x91: { /* Complete bhEffModeSet; only the authoritative mode1 byte. */
        if (!fits(r, r->pc, 4u)) return -1;
        const uint32_t opcode_pc=r->pc;
        const unsigned char *cursor=p;
        const int result=source_bhEffModeSet(r,&cursor);
        /* The reached owner helper already publishes the consumed cursor. */
        r->pc=opcode_pc+(uint32_t)(cursor-p);
        if(result>=0)fprintf(stderr,
            "Event bhEffModeSet: pc=0x%x next_pc=0x%x record=%u mode1=%u owner=shared-work\n",
            opcode_pc,r->pc,(unsigned)p[1],(unsigned)p[2]);
        return result;
    }
    case 0x17: { /* Complete bhSeOn; source8 bytes before model/sound reads. */
        if(!fits(r,r->pc,8u) || p[2]>2u || p[6]>1u)return -1;
        const unsigned char *cursor=p;
        const int result=source_bhSeOn(r,&cursor);
        r->pc=(uint32_t)(cursor-r->data);
        /* Even a registered-slot drop retains the original model read. */
        if(result<0)r->source_relative_failure=result;
        return result;
    }
    case 0x86: { /* Complete source bhEasySESet; unknown target is native malformed. */
        if (!fits(r, r->pc, 16) || p[9] > 3) return -1;
        const unsigned char *cursor = p;
        const int result = source_bhEasySESet(r, &cursor);
        r->pc = (uint32_t)(cursor - r->data);
        return result;
    }
    case 0xc4: case 0x19: { /* Complete source VoiceWait/On, one task.mode2 owner. */
        if (!fits(r, r->pc, 8)) return -1;
        const unsigned task = selected_work_task(r);
        if (task >= 16u) return -1;
        const uint32_t instruction_pc = r->pc;
        const unsigned char *cursor = p;
        const int result = r->opcode == 0xc4u ?
            source_bhVoiceWait(r, &cursor, &r->tasks[task]) :
            source_bhVoiceOn(r, &cursor, &r->tasks[task]);
        r->pc = (uint32_t)(cursor - r->data);
        if (result < 0) return result;
        r->last_voice_number = (uint16_t)read16(p + 2);
        r->voice_active = 1;
        subtitle_voice_context(r, r->opcode == 0xc4u ? "wait" : "on",
            r->last_voice_number, instruction_pc);
        return result;
    }
    case 0xc5: { /* bhVoiceStart: source opcode 0xc5. */
        if (!fits(r, r->pc, 2)) return -1;
        if (!r->voice_start) return -2;
        const int result = r->voice_start(r->voice_start_context);
        if (result == -1) return -2;
        if (result == -2) return -1;
        if (result != 0) return -2;
        {
            RecvxVoiceRuntimeSnapshot snapshot = {0};
            const int snapshot_result = r->voice_snapshot ?
                r->voice_snapshot(r->voice_snapshot_context, &snapshot) : -1;
            fprintf(stderr, "Subtitle voice start: stage=%u room=%u task=%d script_pc=0x%x "
                    "voice_number=%u generation=%llu snapshot=%d active=%u paused=%u "
                    "started=%u ended=%u presentation=voice-cue\n",
                    (unsigned)r->stage, (unsigned)r->room_number, r->task, r->pc,
                    (unsigned)snapshot.voice_number,
                    (unsigned long long)snapshot.generation, snapshot_result,
                    (unsigned)snapshot.active, (unsigned)snapshot.paused,
                    (unsigned)snapshot.started, (unsigned)snapshot.ended);
        }
        bytes = 2;
        break;
    }
    case 0x45: { /* bhDelObjSe: retire registration and its playing object slot. */
        if (!fits(r, r->pc, 2)) return -1;
        const unsigned char *cursor = p;
        int service = 0;
        if (r->release_object_se) source_bhDelObjSe(&cursor, r->release_object_se,
            r->release_object_se_context, &service);
        else { cursor += 2; service = -1; }
        r->pc = (uint32_t)(cursor - r->data);
        if (service) return service == -2 ? -1 : -2;
        fprintf(stderr, "Event object SE retired: pc=0x%x object=%u generation=%llu\n",
            r->pc, (unsigned)p[1], (unsigned long long)(r->room ? r->room->actor_graph_generation : 0));
        return 1;
    }
    case 0x79: { /* Complete bhEneSeOn -> direct CallEnemySe, not RequestEnemySe. */
        const unsigned char *cursor = p;
        const int result = source_bhEneSeOn(r, &cursor);
        r->pc = (uint32_t)(cursor - r->data);
        if (result > 0) fprintf(stderr,
            "Event enemy direct SE accepted: pc=0x%x next=0x%x slot=%u record=%u node=%u sound=0x%04x owner=source-objP\n",
            (unsigned)(p-r->data),r->pc,(unsigned)p[1],(unsigned)p[2],(unsigned)p[3],read16(p+4));
        return result;
    }
    case 0x7a: { /* bhEneSeOff: single enemy slot, retaining source identities. */
        if (!fits(r, r->pc, 2)) return -1;
        const unsigned char *cursor = p;
        int service = 0;
        source_bhEneSeOff(&cursor, r->stop_enemy_se,
            r->stop_enemy_se_context, &service);
        /* Source advances before StopEnemySe; retain that prefix on refusal.
         * The scheduler publishes r->pc to the task even on REQUIRED/INVALID. */
        r->pc = (uint32_t)(cursor - r->data);
        if (service) return service == -2 ? -1 : -2;
        return 1;
    }
    case 0x18: { /* Complete bhSeOff consumes2 before the same event SE owner. */
        if (!fits(r,r->pc,2u)) return -1;
        const unsigned char *cursor=p;
        const int result=source_bhSeOff(r,&cursor);
        r->pc=(uint32_t)(cursor-r->data);
        return result;
    }
    case 0x1a: { /* Complete source VoiceOff consumes2 then clears task.mode2. */
        if (!fits(r, r->pc, 2)) return -1;
        const unsigned task = selected_work_task(r);
        if (task >= 16u) return -1;
        const uint32_t instruction_pc = r->pc;
        const uint16_t stop_rate = (uint16_t)((unsigned)p[1] * 10u);
        const unsigned char *cursor = p;
        const int result = source_bhVoiceOff(r, &cursor, &r->tasks[task]);
        r->pc = (uint32_t)(cursor - r->data);
        if (result < 0) return result;
        r->voice_active = 0;
        r->voice_cue.valid = 0;
        if(r->message_cue.voice_clock && !r->message_cue.movie_clock)
            r->message_cue.valid = 0;
        {
            RecvxVoiceRuntimeSnapshot snapshot = {0};
            const int snapshot_result = r->voice_snapshot ?
                r->voice_snapshot(r->voice_snapshot_context, &snapshot) : -1;
            fprintf(stderr, "Subtitle voice stop: stage=%u room=%u task=%d script_pc=0x%x "
                    "voice_number=%u generation=%llu stop_rate=%u snapshot=%d active=%u "
                    "played_samples=%llu total_samples=%llu reason=event-off\n",
                    (unsigned)r->stage, (unsigned)r->room_number, r->task, instruction_pc,
                    (unsigned)snapshot.voice_number,
                    (unsigned long long)snapshot.generation, (unsigned)stop_rate,
                    snapshot_result, (unsigned)snapshot.active,
                    (unsigned long long)snapshot.played_samples,
                    (unsigned long long)snapshot.total_samples);
        }
        return result;
    }
    case 0x1b: { /* Complete bhAdxCk; source play flag, not inverted done. */
        if(!fits(r,r->pc,6u))return -1;
        const uint32_t instruction_pc=r->pc;
        const unsigned char *cursor=p;
        const int result=source_bhAdxCk(r,&cursor);
        r->pc+=(uint32_t)(cursor-p);
        if(result<0)
            fprintf(stderr,"Event boundary=adx.play-flag caller=bhAdxCk stage=%u room=%u generation=%llu task=%d tick=%u pc=0x%x next_pc=0x%x slot=%u ret=%u result=%d query=pure\n",
                r->stage,r->room_number,(unsigned long long)(r->room?r->room->actor_graph_generation:0),
                r->task,r->timer,instruction_pc,r->pc,(unsigned)p[2],(unsigned)p[4],result);
        return result;
    }
    case 0xce: { /* bhSyukanModeSet also releases the story launcher scope. */
        if (!fits(r, r->pc, 2u)) return -1;
        if (!r->flags[11].words || !r->flags[11].count) return -2;
        if (!p[1] && !eye_selection_bound(r)) return -2;
        /* Only Battle has a host control-scheme selection. Check its owner
         * before committing the original two-byte SYS/CAM operation. */
        if (r->game_mode == 3) {
            if (!r->battle_service) return -2;
            const int service = r->battle_service(p[0], p[1]);
            if (service) return service;
        }
        const unsigned char *cursor = p;
        const int result = source_bhSyukanModeSet(r, &cursor);
        r->pc = (uint32_t)(cursor - r->data);
        return result;
    }
    case 0xcd: /* bhReturnTitleEvt */
    case 0xcf: /* bhExGameItemInit */
    case 0xd3: { /* bhRankingCall */
        if (!fits(r, r->pc, 2u)) return -1;
        if (p[0] == 0xd3u && (unsigned)r->game_mode <= 3u) {
            /* Both pinned story scripts end D3 with a real EvtEnd. Require
             * its bytes before transferring control, and execute it with
             * the ordinary budget and trace below. Battle has a distinct tail. */
            if (!r->begin_ranking || r->ranking_pending || r->task < 0 ||
                r->task >= 16 || r->branch_depth) return -2;
            if (!fits(r, r->pc, 4u)) return -1;
            /* Battle scripts also issue CineSet, PlCtr or a Sleep after D3.
             * Keep their current task alive until the authored yield/end. */
            if (r->game_mode != 3 && p[2] != 0xffu) return -2;
            r->ranking_pending = 1;
            bytes = 2u;
            break;
        }
        if (!r->battle_service || r->game_mode != 3) return -2;
        if (p[0] == 0xcd && (r->task < 0 || r->task >= 16 || r->battle_exit)) return -2;
        if (p[0] != 0xcd) {
            const int service = r->battle_service(p[0],p[1]);
            if (service) return service;
        }
        if (p[0] == 0xcd) r->battle_exit = p[0];
        bytes = 2u;
        break;
    }
    case 0xd4: { /* bhCallSysSe: source opcode 0xd4. */
        if (!fits(r, r->pc, 4)) return -1;
        if (!r->call_sys_se) return -2;
        const uint16_t sound_number = (uint16_t)read16(p + 2);
        const int result = r->call_sys_se(r->call_sys_se_context, sound_number);
        if (result == -1) return -2;
        if (result == -2) return -1;
        if (result != 0) return -2;
        r->last_sys_se = sound_number;
        bytes = 4;
        break;
    }
    case 0xfa: { /* bhFor: count at +2, loop body starts at +4. */
        if (!fits(r, r->pc, 4)) return -1;
        if (r->task < 0 || r->task >= 16) return -2;
        RecvxEventTask *task = &r->tasks[r->task];
        if (task->loop_depth >= RECVX_EVENT_LOOP_CAPACITY) return -1;
        const int32_t count = (int16_t)read16(p + 2);
        const unsigned depth = task->loop_depth++;
        task->loop_count[depth] = count;
        task->loop_count2 = task->loop_count3 = count;
        task->loop_target[depth] = r->pc + 4u;
        task->loop_condition[depth] = 0;
        task->loop_kind[depth] = EVENT_LOOP_FOR;
        fprintf(stderr, "Event counted loop entered: task=%d pc=0x%x body_pc=0x%x count=%d timer=%u\n",
                r->task, r->pc, task->loop_target[depth], count, r->timer);
        bytes = 4;
        break;
    }
    case 0xfb: { /* bhNext uses the current counter and saved loop target. */
        if (!fits(r, r->pc, 2)) return -1;
        if (r->task < 0 || r->task >= 16) return -2;
        RecvxEventTask *task = &r->tasks[r->task];
        if (!task->loop_depth || task->loop_depth > RECVX_EVENT_LOOP_CAPACITY) return -1;
        const unsigned depth = task->loop_depth - 1u;
        /* RM6070 event 22 uses the target saved by While with this opcode. */
        if ((task->loop_kind[depth] != EVENT_LOOP_FOR &&
             task->loop_kind[depth] != EVENT_LOOP_WHILE) ||
            !fits(r, task->loop_target[depth], 1)) return -1;
        const int32_t count = task->loop_count[depth];
        /* The original decrement wraps in the 32-bit task counter. */
        task->loop_count[depth] = count == INT32_MIN ? INT32_MAX : count - 1;
        if (task->loop_count[depth]) {
            task->loop_count2 = task->loop_count[depth];
            r->pc = task->loop_target[depth];
            return 1;
        }
        task->loop_depth = (uint8_t)depth;
        bytes = 2;
        fprintf(stderr, "Event counted loop completed: task=%d pc=0x%x body_pc=0x%x timer=%u\n",
                r->task, r->pc, task->loop_target[depth], r->timer);
        break;
    }
    case 0xfc: { /* bhWhile: condition at +2, body target is opcode + offset. */
        if (!fits(r, r->pc, 3) || p[1] <= 2) return -1;
        if (r->task < 0 || r->task >= 16) return -2;
        RecvxEventTask *task = &r->tasks[r->task];
        if (task->loop_depth >= RECVX_EVENT_LOOP_CAPACITY) {
            fprintf(stderr, "Native boundary failure: boundary=event.loop.capacity caller=bhWhile "
                "stage=%u room=%u case=%u generation=%llu task=%d event=%u tick=%u "
                "pc=0x%x depth=%u capacity=%u\n",
                (unsigned)r->stage, (unsigned)r->room_number, (unsigned)r->room_case,
                (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
                r->task, (unsigned)task->event_id, r->timer, r->pc,
                (unsigned)task->loop_depth, (unsigned)RECVX_EVENT_LOOP_CAPACITY);
            return -1;
        }
        if (!branch_target(r, p[1], &target)) return -1;
        const unsigned depth = task->loop_depth++;
        task->loop_kind[depth] = EVENT_LOOP_WHILE;
        task->loop_condition[depth] = r->pc + 2u;
        task->loop_target[depth] = target;
        r->pc = target;
        return 1;
    }
    case 0xf3: /* bhEwhile2: false exits without yielding. */
    case 0xfd: { /* bhEwhile: false exits and yields. */
        if (!fits(r, r->pc, 1)) return -1;
        if (r->task < 0 || r->task >= 16) return -2;
        RecvxEventTask *task = &r->tasks[r->task];
        if (!task->loop_depth || task->loop_depth > RECVX_EVENT_LOOP_CAPACITY) return -1;
        const unsigned depth = task->loop_depth - 1u;
        if (task->loop_kind[depth] != EVENT_LOOP_WHILE || !fits(r, task->loop_condition[depth], 1) ||
            !fits(r, task->loop_target[depth], 1)) return -1;
        /* Pure predicates include bhCamCheck: source Ewhile dispatches it
         * while waiting for the event camera (RM1002 EVT+c42 and peers).
         * B1 is a source writer with consumed-prefix identity/replay lock. */
        const uint8_t condition_opcode = r->data[task->loop_condition[depth]];
        if (condition_opcode != 4 && condition_opcode != 6 && condition_opcode != 7 &&
            condition_opcode != 0x38 && condition_opcode != 0x5d && condition_opcode != 0x60 &&
            condition_opcode != 0x62 && condition_opcode != 0x8a &&
            condition_opcode != 0x9b && condition_opcode != 0xac && condition_opcode != 0x1b &&
            condition_opcode != 0xb1)
            return -2;
        const uint32_t saved_pc = r->pc;
        const uint8_t saved_opcode = r->opcode;
        r->pc = task->loop_condition[depth];
        r->opcode = r->data[r->pc];
        int condition = execute(r);
        /* RM9301 event 1 expires into Set rm3 / GameOver. Extend only the
         * real reaction window until ID12 MV07 publishes rm31. Stay in the
         * authored yielding loop, so the player must still land the hit.
         * Once set, the original predicate keeps this task parked until the
         * event15 -> movie -> room-case transition retires it. */
        static const unsigned char rescue[]={
            0x2b,0,5,6,31,0,0,1,0xfc,8,4,4,31,0,0,0,0xfe,0xf3,5,4,3,0,0,0,0x67,0x80,0xff,0};
        if(!condition && saved_opcode==0xf3u && r->stage==9u && r->room_number==30u &&
           r->room_case==1u && task->event_id==1u && task->loop_condition[depth]>=10u &&
           fits(r,task->loop_condition[depth]-10u,sizeof(rescue)) &&
           !memcmp(r->data+task->loop_condition[depth]-10u,rescue,sizeof(rescue)) &&
           recvx_actor_player_protected())condition=1;
        /* A consumed failing B1/FrameCheck owns this PC/opcode. Restoring the
         * outer Ewhile here would hide its accepted source prefix. */
        if (condition < 0 && r->source_relative_failure) return condition;
        r->pc = saved_pc;
        r->opcode = saved_opcode;
        if (condition < 0) return condition;
        /* Observe the actual loop predicate rather than inferring it from
         * the task's resumed body opcode. Keep stable waits quiet. */
        static const RecvxEventRuntime *reported_runtime;
        static uint32_t reported_pc[16];
        static int reported_condition[16];
        if (reported_runtime != r) {
            memset(reported_pc, 0xff, sizeof(reported_pc));
            reported_runtime = r;
        }
        if (reported_pc[r->task] != task->loop_condition[depth] ||
            reported_condition[r->task] != condition) {
            fprintf(stderr, "Event loop predicate: task=%d condition_pc=0x%x opcode=0x%02x result=%d body_pc=0x%x timer=%u\n",
                    r->task, task->loop_condition[depth], condition_opcode,
                    condition, task->loop_target[depth], r->timer);
            reported_pc[r->task] = task->loop_condition[depth];
            reported_condition[r->task] = condition;
            if (condition_opcode == 4 && fits(r, task->loop_condition[depth], 6)) {
                const unsigned char *predicate = r->data + task->loop_condition[depth];
                fprintf(stderr, "Event loop flag operand: task=%d type=%u bit=%u index=%u operation=%u\n",
                        r->task, predicate[1], read16(predicate + 2),
                        predicate[4], predicate[5]);
            }
        }
        if (condition) {
            r->pc = task->loop_target[depth];
            return 1;
        }
        task->loop_depth = (uint8_t)depth;
        ++r->pc;
        return saved_opcode == 0xf3 ? 1 : 0;
    }
    case 0x23: { /* Complete original initialization sibling over the same owners. */
        if (!fits(r, r->pc, 6u)) return -1;
        const unsigned char *cursor = p;
        const int result = source_bhItmSetCk(r, &cursor);
        r->pc += (uint32_t)(cursor - p);
        return result;
    }
    case 0x0e: { /* Complete original bhItmCk over the current shared owners. */
        if (!fits(r, r->pc, 6u)) return -1;
        const unsigned char *cursor = p;
        const int result = source_bhItmCk(r, &cursor);
        r->pc += (uint32_t)(cursor - p);
        return result;
    }
    case 0x0f: /* Complete bhUseItemClear retains its normal yield0. */
    case 0x10: { /* Complete bhUseItemCheck; no ID read without pending400. */
        if (!fits(r, r->pc, 2u)) return -1;
        const uint32_t instruction_pc = r->pc;
        const unsigned char *cursor = p;
        const int result = r->opcode == 0x0fu ? source_bhUseItemClear(r, &cursor) :
            source_bhUseItemCheck(r, &cursor);
        r->pc = (uint32_t)(cursor - r->data);
        if (result < 0 && !r->source_relative_failure && r->pc == instruction_pc + 2u) {
            r->source_relative_failure = result;
            fprintf(stderr, "Native boundary failure: boundary=event.item-use.prefix "
                "caller=%s pc=0x%x next_pc=0x%x task=%d event=%u stage=%u room=%u case=%u "
                "generation=%llu operand=%u result=%d consumed_request_prefix=retained replay=refused\n",
                r->opcode == 0x0fu ? "bhUseItemClear" : "bhUseItemCheck",
                instruction_pc, r->pc, r->task,
                r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
                (unsigned)r->stage, (unsigned)r->room_number, (unsigned)r->room_case,
                (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
                (unsigned)p[1], result);
        }
        return result;
    }
    case 0x11: { /* Complete bhPlItemCheck consumes2 before inventory. */
        if (!fits(r, r->pc, 2u)) return -1;
        const unsigned char *cursor = p;
        const int result = source_bhPlItemCheck(r, &cursor);
        r->pc = (uint32_t)(cursor - r->data);
        return result;
    }
    case 0xc9: /* bhPlItemTamaSet: quantity write, including extinguisher refill. */
    case 0xc7: { /* bhPlItemChangeM: full item-word replacement, no compaction. */
        if (!fits(r, r->pc, 4)) return -1;
        if (!r->player_items) return -2;
        const unsigned char *cursor = p;
        if (r->opcode == 0xc9) source_bhPlItemTamaSet(&cursor, r->player_items);
        else {
            source_bhPlItemChangeM(&cursor, r->player_items);
        }
        fprintf(stderr, "Event player item setter: pc=0x%x opcode=0x%02x item=%u value=%u player=%u owner=active-inventory\n",
            r->pc, r->opcode, (unsigned)p[1], r->opcode == 0xc9 ? read16(p + 2) : (unsigned)p[2],
            (unsigned)r->player_id);
        bytes = (unsigned)(cursor - p);
        break;
    }
    case 0x4d: { /* Complete bhPlItemBlockCk; source capacity and unsigned count. */
        if (!fits(r, r->pc, 4u)) return -1;
        const uint32_t instruction_pc = r->pc;
        const unsigned char *cursor = p;
        const int result = source_bhPlItemBlockCk(r, &cursor);
        r->pc = (uint32_t)(cursor - r->data);
        if (result < 0 && !r->source_relative_failure && r->pc == instruction_pc + 4u) {
            r->source_relative_failure = result;
            fprintf(stderr, "Native boundary failure: boundary=event.inventory-block.prefix "
                "caller=bhPlItemBlockCk pc=0x%x next_pc=0x%x task=%d event=%u stage=%u room=%u case=%u "
                "generation=%llu player=%u compare=%u expected=%u result=%d consumed_cursor=retained replay=refused\n",
                instruction_pc, r->pc, r->task,
                r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
                (unsigned)r->stage, (unsigned)r->room_number, (unsigned)r->room_case,
                (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
                (unsigned)r->player_id, (unsigned)p[1], (unsigned)p[2], result);
        }
        return result;
    }
    case 0x31: case 0xbf: case 0xc2: { /* Original inventory removal, storage and grant. */
        const unsigned opcode = r->opcode;
        const unsigned width = opcode == 0x31u ? 2u : opcode == 0xbfu ? 4u : 6u;
        if (!fits(r, r->pc, width)) return -1;
        const uint32_t instruction_pc = r->pc;
        const unsigned char *cursor = p;
        const char *caller = "bhPlItemLost";
        int result;
        switch (opcode) {
        case 0xbfu:
            caller = "bhPlItemLostEx";
            result = source_bhPlItemLostEx(r, &cursor);
            break;
        case 0xc2u:
            caller = "bhItemGetGetEx";
            result = source_bhItemGetGetEx(r, &cursor);
            break;
        default: {
            /* RM6100 scd1, immediately before the Chris handoff. Preserve
             * Claire's actual MR7 slot and rounds, including an empty rifle.
             * ArmsItemChange(0) and Sv(18/22,0) already unequipped it.
             * Keep that prefix and the source PC, discarding only the
             * successful removal and slot compaction at this handoff. */
            uint32_t rifle_bank[12] = {0};
            const int keep_rifle = r->stage == 6u && r->room_number == 10u &&
                !r->room_case && !r->player_id && r->player_items &&
                (instruction_pc == 0x3bcu || instruction_pc == 0x3e8u) &&
                fits(r, instruction_pc, 6u) && !memcmp(p, "\x31\x03\x12\x01\x89\x01", 6u);
            if (keep_rifle) memcpy(rifle_bank, r->player_items, sizeof(rifle_bank));
            result = source_bhPlItemLost(r, &cursor);
            if (keep_rifle && result > 0) {
                memcpy(r->player_items, rifle_bank, sizeof(rifle_bank));
                for (unsigned rifle_slot = 2; rifle_slot < 12u; ++rifle_slot) {
                    if (((rifle_bank[rifle_slot] >> 16) & 255u) == 3u) {
                        fprintf(stderr, "Claire MR7 retained: pc=0x%x slot=%u rounds=%u\n",
                            instruction_pc, rifle_slot, rifle_bank[rifle_slot] & 65535u);
                        break;
                    }
                }
            }
            break;
        }
        }
        r->pc = (uint32_t)(cursor - r->data);
        if (result < 0 && !r->source_relative_failure && r->pc == instruction_pc + width) {
            r->source_relative_failure = result;
            fprintf(stderr, "Native boundary failure: boundary=%s "
                "caller=%s pc=0x%x next_pc=0x%x task=%d event=%u stage=%u room=%u case=%u "
                "generation=%llu player=%u item=%u result=%d consumed_inventory_prefix=retained replay=refused\n",
                opcode == 0xc2u ? "event.inventory-grant.prefix" : "event.inventory-loss.prefix",
                caller, instruction_pc, r->pc, r->task,
                r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
                (unsigned)r->stage, (unsigned)r->room_number, (unsigned)r->room_case,
                (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
                (unsigned)r->player_id, (unsigned)p[opcode == 0xc2u ? 2 : 1], result);
        }
        return result;
    }
    case 0xa0: { /* Original map request; Game admits it on the next task scan. */
        if (!fits(r, r->pc, 6u)) return -1;
        if (!r->map_parameters || !r->flags[10].words || !r->flags[10].count) return -2;
        const unsigned char *cursor = p;
        const unsigned result = source_bhMapSystemOn(&cursor, r->map_parameters, r->flags[10].words);
        r->pc = (uint32_t)(cursor - r->data);
        return (int)result;
    }
    case 0x9f: { /* bhPuruPuruStart -> StartVibrationEx(2, byte). */
        if (!fits(r, r->pc, 2)) return -1;
        if (!r->start_vibration) return -2;
        const int accepted = r->start_vibration(r->start_vibration_context, 2, p[1]);
        if (accepted) return accepted == -2 ? -1 : -2;
        bytes = 2;
        break;
    }
    case 0x9e: { /* bhPuruPuruFlagSet -> SetEventVibrationMode */
        if (!fits(r, r->pc, 2)) return -1;
        if (!r->event_vibration_mode) return -2;
        *r->event_vibration_mode = p[1] == 0 ? 1 : 0;
        bytes = 2;
        break;
    }
    case 0x6b: { /* bhDelYakkyou: opcode and ignored source padding byte. */
        if (!fits(r, r->pc, 2)) return -1;
        if (!r->clear_casings) return -2;
        const unsigned char *cursor = p;
        int service = 0;
        source_bhDelYakkyou(&cursor, r->clear_casings, r->weapon_fire_context, &service);
        if (service) return service == -2 ? -1 : -2;
        bytes = (unsigned)(cursor - p);
        break;
    }
    case 0x6a: { /* Complete source marker: consume2 before SYS.gm_flg. */
        if (!fits(r, r->pc, 2u)) return -1;
        const uint32_t opcode_pc = r->pc;
        const unsigned char *cursor = p;
        const int result = source_bhEventSkipSet(r, &cursor);
        r->pc = (uint32_t)(cursor - r->data);
        return event_skip_set_prefix_result(r, opcode_pc, result);
    }
    case 0x12: { /* bhCineSet: enter/leave the source cinematic state. */
        if (!fits(r, r->pc, 2) || p[1] > 5) return -1;
        /* These RM3210 dialogue variants omit a stop before the later instant
         * BgmOnEx replacement. Stop the inherited track at the evidenced entry,
         * through the same owner as bhBgmOff, before cinematic flag writes. */
        if (p[1]==0 && r->stage==3 && r->room_number==21 && r->room_case==0 &&
            r->room_offset==0x145d80u &&
            (r->pc==0x5ccu || r->pc==0xddeu || r->pc==0x13d2u) &&
            fits(r,r->pc,8) && p[2]==0x6a && p[3]==0 && p[4]==0x13 && p[5]==0) {
            if (!r->stop_bgm) return -2;
            const int result=r->stop_bgm(r->play_bgm_context,0);
            if (result) return result==-2 ? -1 : -2;
            fprintf(stderr,"Event cinematic BGM stop: id=RM3210-DIALOGUE-ENTRY pc=0x%x rate=0 before=cinematic-flags\n",r->pc);
        }
        const unsigned char *cursor = p;
        const int result = source_bhCineSet(r, &cursor);
        r->pc += (uint32_t)(cursor - p);
        return result;
    }
    case 0x9b: { /* Complete bhMovieCk consumes6 before its existing worker. */
        if (!fits(r, r->pc, 6u)) return -1;
        const uint32_t opcode_pc = r->pc;
        const unsigned char *cursor = p;
        const int result = source_bhMovieCk(r, &cursor);
        r->pc = (uint32_t)(cursor - r->data);
        /* Nested FD/F3 must see this latch before restoring outer identity. */
        return event_movie_prefix_result(r, opcode_pc, result);
    }
    case 0x57: { /* bhFixEventCamPly: retain/release fixed examine camera. */
        if (!fits(r, r->pc, 2)) return -1;
        RecvxEventFlags *game = &r->flags[11];
        if (!game->words || !game->count) {
            snprintf(r->error,sizeof(r->error),"bhFixEventCamPly SYS.gm_flg owner required");
            return -2;
        }
        const uint32_t before = game->words[0];
        const unsigned char *cursor = p;
        source_bhFixEventCamPly(&cursor,game->words);
        fprintf(stderr,"Event bhFixEventCamPly: pc=0x%x operand=%u game=0x%08x->0x%08x owner=SYS.gm_flg\n",
            r->pc,(unsigned)p[1],before,game->words[0]);
        bytes = (unsigned)(cursor - p);
        break;
    }
    case 0x13: { /* bhCamSet: source prefix precedes camera services. */
        if (!fits(r, r->pc, 4)) return -1;
        if (!r->source_camera_flags) {
            snprintf(r->error,sizeof(r->error),"bhCamSet CAM_WORK.flg owner required");
            return -2;
        }
        const uint32_t opcode_pc = r->pc;
        *r->source_camera_flags &= ~0x46u;
        r->pc += 4u;
        fprintf(stderr, "Event bhCamSet request: mode=%u camera=%u key=%u pc=0x%x "
                        "resource=%s cameras=%u owner=CAM_WORK\n", (unsigned)p[1],
                (unsigned)p[2], (unsigned)p[3], opcode_pc,
                r->room && r->room->resource ? "bound" : "missing",
                r->room && r->room->resource ? r->room->resource->event_camera_count : 0u);
        if (p[1] == 0) {
            if (!r->source_camera_number) {
                snprintf(r->error,sizeof(r->error),"bhCamSet CAM_WORK.evc_no owner required");
                return -2;
            }
            *r->source_camera_number = (int)p[2];
            if (!r->source_camera_keyframe) {
                snprintf(r->error,sizeof(r->error),"bhCamSet CAM_WORK.keyf_no owner required");
                return -2;
            }
            *r->source_camera_keyframe = (int)p[3];
        } else if (p[1] == 1) {
            RecvxEventFlags *state = &r->flags[5];
            if (!state->words || !state->count) {
                snprintf(r->error,sizeof(r->error),"bhCamSet SYS.st_flg owner required");
                return -2;
            }
            state->words[0] &= ~1u;
        } else {
            /* Original switch has no default body: flags/cursor only. */
            return 1;
        }
        if (!r->room || !r->room->resource) {
            snprintf(r->error,sizeof(r->error),"bhCamSet room resource owner required");
            return -2;
        }
        if (!r->set_camera) {
            snprintf(r->error,sizeof(r->error),"bhCamSet immediate host service required");
            return -2;
        }
        if (p[1] == 0) {
            RecvxRoomEventCameraSelection selected;
            const RecvxRoomResourceView camera_resource = recvx_room_camera_resource(r->room);
            const int result = recvx_room_event_camera_select(&camera_resource, p[2], p[3],
                                                               &selected, r->error, sizeof(r->error));
            if (result != RECVX_ROOM_OK) return result == RECVX_ROOM_REQUIRED ? -2 : -1;
            selected.mode = 0;
            const int accepted=r->set_camera(r->set_camera_context,0,&selected,r->error,sizeof(r->error));
            if (accepted) return accepted==-1 ? -2 : -1;
        } else {
            const int accepted=r->set_camera(r->set_camera_context,1,NULL,r->error,sizeof(r->error));
            if (accepted) return accepted==-1 ? -2 : -1;
        }
        return 1;
    }
    case 0x28: { /* bhSubStatus: original two-byte inventory task request. */
        if (!fits(r,r->pc,2)) return -1;
        if (!r->flags[12].words || !r->flags[12].count) return -2;
        r->flags[12].words[0]|=0x200u;
        bytes=2;break;
    }
    case 0x2a: { /* Complete bhCamSet2, source prefixes precede fixed-CUT setup. */
        if (!fits(r, r->pc, 4u)) return -1;
        const unsigned char *cursor = p;
        const int result = source_bhCamSet2(r, &cursor);
        r->pc = (uint32_t)(cursor - r->data);
        return result;
    }
    case 0x29: { /* bhCamPauseSet: unknown operands are source no-ops. */
        if (!fits(r,r->pc,2)) return -1;
        if (p[1] <= 1u) {
            if (!r->pause_camera) return -2;
            const int result=r->pause_camera(r->set_camera_context,p[1]);
            if(result) return result == -2 ? -1 : -2;
        }
        fprintf(stderr,"Event bhCamPauseSet: pc=0x%x operand=%u commit=%s\n",
                r->pc,p[1],p[1]<=1u ? "camera-owner" : "source-no-op");
        bytes=2;break;
    }
    case 0x39: { /* Complete bhCamInfoSet; CUT access follows source consume4. */
        if (!fits(r, r->pc, 4u)) return -1;
        const unsigned char *cursor = p;
        const int result = source_bhCamInfoSet(r, &cursor);
        r->pc = (uint32_t)(cursor - r->data);
        return result;
    }
    case 0x35: { /* Complete bhLightSet; flags access follows source consume4. */
        if (!fits(r, r->pc, 4u)) return -1;
        const unsigned char *cursor = p;
        const int result = source_bhLightSet(r, &cursor);
        r->pc = (uint32_t)(cursor - r->data);
        return result;
    }
    case 0x36: { /* Complete bhFadeSet; consume6 before the same fade service. */
        if (!fits(r, r->pc, 6u)) return -1;
        const unsigned char *cursor = p;
        const int result = source_bhFadeSet(r, &cursor);
        r->pc = (uint32_t)(cursor - r->data);
        return result;
    }
    case 0x26: { /* bhArmsItemCheck: compare the active weapon number. */
        if (!fits(r, r->pc, 2)) return -1;
        if (!r->player_weapon_number) return -2;
        const unsigned weapon = p[1];
        const int matched = *r->player_weapon_number == weapon;
        if (r->trace_arms_check) {
            unsigned equipped_slot = 0;
            unsigned equipped_item = 0;
            if (r->player_items) {
                equipped_slot = r->player_items[0];
                if (equipped_slot < 16)
                    equipped_item = (r->player_items[equipped_slot] >> 16) & 0xffu;
            }
            fprintf(stderr, "Event bhArmsItemCheck: task=%d pc=0x%x timer=%u actual=%u "
                    "expected=%u matched=%d saved=%u equipped_slot=%u equipped_item=%u "
                    "stage=%u room=%u case=%u position=%u\n",
                    r->task, r->pc, r->timer, (unsigned)*r->player_weapon_number,
                    weapon, matched,
                    r->player_saved_weapon_number ?
                        (unsigned)*r->player_saved_weapon_number : 0u,
                    equipped_slot, equipped_item,
                    (unsigned)r->stage, (unsigned)r->room_number,
                    (unsigned)r->room_case, (unsigned)r->position_number);
            if (r->pc == 0x376u && r->task < 0) {
                const unsigned remaining = r->size > r->pc ?
                    (unsigned)((r->size - r->pc) > 12u ? 12u : r->size - r->pc) : 0u;
                fprintf(stderr, "Event bhArmsItemCheck context: pc=0x376 branch_depth=%d "
                        "branch_cursor=0x%x bytes=",
                        r->branch_depth, r->branch_cursor);
                for (unsigned i = 0; i < remaining; ++i)
                    fprintf(stderr, "%02x%s", r->data[r->pc + i], i + 1u == remaining ? "" : " ");
                fputc('\n', stderr);
            }
        }
        r->pc += 2;
        return matched;
    }
    case 0xb9: { /* bhGrdPosSet: write the existing mutable wall work. */
        const unsigned char *cursor = p;
        const int result = source_bhGrdPosSet(r, &cursor);
        /* Checked work admission occurs at the first source field write.
         * Preserve consumed operands and every accepted coordinate on failure. */
        r->pc += (uint32_t)(cursor - p);
        if (result > 0) fprintf(stderr,
            "Event ground position applied: pc=0x%x record=%u next_pc=0x%x owner=room-collision-wall\n",
            (unsigned)(p - r->data), (unsigned)p[1], r->pc);
        return result;
    }
    case 0xba: /* bhGrdPosMoveCSet: task e_lgt is also the light/fog owner. */
    case 0xbb: { /* bhGrdPosMoveStart: source return0 yields before Next. */
        RecvxEventTask *task = &r->tasks[selected_work_task(r)];
        const unsigned char *cursor = p;
        const int result = r->opcode == 0xba ? source_bhGrdPosMoveCSet(r, task, &cursor) :
            source_bhGrdPosMoveStart(r, task, &cursor);
        r->pc += (uint32_t)(cursor - p);
        if (result >= 0 && (r->opcode == 0xba || task->loop_count2 == task->loop_count3 ||
                task->loop_count2 == 1 || task->loop_count2 % 60 == 0))
            fprintf(stderr, "Event ground movement accepted: task=%d event=%u pc=0x%x "
                "opcode=0x%02x next_pc=0x%x count=%d/%d result=%d owner=task-e_lgt/room-collision-wall\n",
                r->task, task->event_id, (unsigned)(p - r->data), (unsigned)r->opcode,
                r->pc, task->loop_count2, task->loop_count3, result);
        return result;
    }
    case 0xb3: { /* Complete bhEtcAtariEnePosSet; nearest source joint position. */
        if (!fits(r, r->pc, 8u)) return -1;
        const uint32_t start = r->pc;
        const unsigned char *cursor = p;
        const int result = source_bhEtcAtariEnePosSet(r, &cursor);
        r->pc += (uint32_t)(cursor - p);
        if (result < 0) {
            r->source_relative_failure = result;
            snprintf(r->error, sizeof(r->error),
                "event.enemy-trigger-position owner rejected at EVT+0x%x next=0x%x record=%u node=%u result=%d prefix=retained replay=refused",
                start, r->pc, (unsigned)p[1], (unsigned)p[6], result);
        }
        return result;
    }
    case 0xb4: { /* bhEtcAtariEvtPosSet: restore trigger and item from evt_posno. */
        if (!fits(r,r->pc,4)) return -1;
        if (!r->room || !r->saved_event_positions) return -2;
        if (p[1]>=4u || p[1]>=r->saved_event_position_count ||
            p[3]>=r->room->item_count || p[3]>=RECVX_ROOM_RUNTIME_MAX_ITEMS ||
            r->room->state.position_count>RECVX_ROOM_RUNTIME_MAX_POSITIONS) return -1;
        const unsigned position=r->saved_event_positions[p[1]];
        if (position>=r->room->state.position_count) return -1;
        const RecvxRoomPositionView *source=&r->room->state.positions[position];
        RecvxRoomCollisionRecord *record = NULL;
        const int collision_result = event_collision_record(r, 1u, p[2], &record);
        if (collision_result) return collision_result;
        const float trigger[3]={source->x-record->extent[0]/2.0f,source->y,
            source->z-record->extent[2]/2.0f};
        if (!isfinite(source->x) || !isfinite(source->y) || !isfinite(source->z) ||
            !isfinite(trigger[0]) || !isfinite(trigger[2])) return -1;
        /* Source changes coordinates only. Model/matrix evaluation remains
         * with its normal caller, independently of the collision volume. */
        memcpy(record->position,trigger,sizeof(trigger));
        const float item[3]={source->x,source->y,source->z};
        memcpy(r->room->item_state[p[3]].position,item,sizeof(item));
        bytes=4;
        break;
    }
    case 0x7b: /* Complete bhWalAtariSet2, with its original partial cursor. */
    case 0x7c: /* Complete bhFlrAtariSet2. */
    case 0x25: { /* Complete bhEtcAtariSet2. */
        if (!fits(r, r->pc, 10u)) return -1;
        const unsigned char *cursor = p;
        const int result = p[0] == 0x7bu ? source_bhWalAtariSet2(r, &cursor) :
            p[0] == 0x7cu ? source_bhFlrAtariSet2(r, &cursor) : source_bhEtcAtariSet2(r, &cursor);
        r->pc = (uint32_t)(cursor - r->data);
        return result;
    }
    case 0x27: { /* bhArmsItemChange: select weapon and enter menu mode 3. */
        if (!fits(r, r->pc, 2)) return -1;
        if (!r->player_weapon_number || !r->player_saved_weapon_number) return -2;
        for (unsigned i = 0; i < 4; ++i)
            if (!r->player_menu_modes[i]) return -2;
        const uint8_t weapon = p[1];
        *r->player_weapon_number = weapon;
        *r->player_saved_weapon_number = weapon;
        *r->player_menu_modes[0] = 3;
        *r->player_menu_modes[1] = 0;
        *r->player_menu_modes[2] = 0;
        *r->player_menu_modes[3] = 0;
        bytes = 2;
        break;
    }
    case 0x0a: /* Complete bhWalAtariSet consumes4 before its record. */
    case 0x0b: /* Complete bhEtcAtariSet. */
    case 0x0c: { /* Complete bhFlrAtariSet. */
        if (!fits(r, r->pc, 4u)) return -1;
        const unsigned char *cursor = p;
        const int result = p[0] == 0x0au ? source_bhWalAtariSet(r, &cursor) :
            p[0] == 0x0bu ? source_bhEtcAtariSet(r, &cursor) : source_bhFlrAtariSet(r, &cursor);
        r->pc = (uint32_t)(cursor - r->data);
        return result;
    }
    case 0x80: { /* bhInitPonySet: set the source pony-tail control flag. */
        if (!fits(r, r->pc, 4)) return -1;
        /* The source performs raw rom->enep[p[2]] pointer arithmetic. On
         * RM_0000, indices beyond ene_n can address adjacent ETTY tables;
         * preserve that disk address behavior, then resolve ETTY::wrk_no to
         * the host ene[] pool slot. */
        const unsigned target_kind = p[1];
        const unsigned enemy_index = p[2];
        if (target_kind == 0) {
            if (!r->player_flags2) return -2;
            *r->player_flags2 |= 2u;
        } else if (target_kind == 1) {
            if (!r->room || !r->room->resource || !r->room->resource->data) return -2;
            const RecvxRoomResourceView *resource = r->room->resource;
            if (r->room->root_offset > resource->size ||
                12u > resource->size - r->room->root_offset) return -2;
            const uint32_t table = read32(resource->data + r->room->root_offset + 8u);
            if (enemy_index > (UINT32_MAX - table) / 0x24u) return -1;
            const uint32_t record_offset = table + enemy_index * 0x24u;
            if (record_offset < table || record_offset > resource->size ||
                0x24u > resource->size - record_offset) return -1;
            const unsigned work_number = resource->data[record_offset + 0x0au];
            if (work_number >= r->room->enemy_pool_count ||
                work_number >= RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
                r->room->actor_state[work_number].pool_slot != work_number)
                return -2;
            r->room->actor_state[work_number].flags2 |= 2u;
        } else {
            return -1;
        }
        bytes = 4;
        break;
    }
    case 0x8f: /* bhFacePauseSet: record, pause, padding. */
    case 0x90: /* bhFaceReSet: record. */
    case 0x9a: /* bhFaceRep: record, repeat, padding. */
    case 0x3e: /* bhMaskStart: unused kind, record, stop. */
    case 0x3f: { /* bhLipStart: unused kind, record, stop. */
        const unsigned command_bytes = r->opcode == 0x90 ? 2u : 4u;
        if (!fits(r, r->pc, command_bytes) &&
            !event_castle_skip_instruction(r, r->pc, command_bytes)) return -1;
        const uint32_t opcode_pc = r->pc;
        const unsigned char *cursor = p;
        int result;
        switch (r->opcode) {
        case 0x8f: result = source_bhFacePauseSet(r, &cursor); break;
        case 0x90: result = source_bhFaceReSet(r, &cursor); break;
        case 0x9a: result = source_bhFaceRep(r, &cursor); break;
        case 0x3e: result = source_bhMaskStart(r, &cursor); break;
        default: result = source_bhLipStart(r, &cursor); break;
        }
        /* Source consumes operands before resolving work. Keep that cursor
         * even when checked host admission refuses the expansion owner. */
        r->pc = (uint32_t)(cursor - r->data);
        return event_face_control_prefix_result(r, opcode_pc, result);
    }
    case 0x3c: /* Complete bhMaskSet; source consumes4 before owner/request. */
    case 0x3d: { /* Complete bhLipSet; existing lower owns base-before-LIP. */
        if (!fits(r, r->pc, 4u)) return -1;
        const uint32_t opcode_pc = r->pc;
        const unsigned char *cursor = p;
        const int result = r->opcode == 0x3cu ? source_bhMaskSet(r, &cursor) :
            source_bhLipSet(r, &cursor);
        r->pc = (uint32_t)(cursor - r->data);
        return event_face_control_prefix_result(r, opcode_pc, result);
    }
    case 0x40: /* bhLookGsetPlStart */
    case 0x41: { /* bhLookGsetPlStop */
        if (!fits(r, r->pc, r->opcode == 0x40u ? 8u : 2u)) return -1;
        const uint32_t opcode_pc = r->pc;
        const unsigned char *cursor = p;
        const int result = r->opcode == 0x40u ? source_bhLookGsetPlStart(r, &cursor) :
            source_bhLookGsetPlStop(r, &cursor);
        r->pc += (uint32_t)(cursor - p);
        if (result < 0 && cursor != p) {
            const char *caller = r->opcode == 0x40u ? "bhLookGsetPlStart" : "bhLookGsetPlStop";
            r->source_relative_failure = result;
            snprintf(r->error, sizeof(r->error), "%s requires live player EXP1 at EVT+0x%x", caller, opcode_pc);
            fprintf(stderr, "Native boundary failure: boundary=event.player-look.prefix "
                "caller=%s stage=%u room=%u case=%u generation=%llu tick=%u task=%d event=%u "
                "pc=0x%x next_pc=0x%x cursor=retained replay=refused\n",
                caller, (unsigned)r->stage, (unsigned)r->room_number, (unsigned)r->room_case,
                (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u), r->timer, r->task,
                r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
                opcode_pc, r->pc);
        }
        return result;
    }
    case 0x2d: /* Complete bhInitMotionPause. */
    case 0x30: { /* Complete bhInitMotionPauseEx; scalar writes, no sampling. */
        const unsigned width=r->opcode==0x30u?4u:2u;
        if(!fits(r,r->pc,width))return -1;
        const unsigned char *cursor=p;
        const int result=recvx_room_actor_graph_motion_init(r->room,&cursor,width,r->error,sizeof(r->error));
        r->pc+=(uint32_t)(cursor-p);
        return result?(result==RECVX_ROOM_BAD_ARGUMENT?-1:-2):1;
    }
    case 0x2b: { /* bhMotionPauseSet: changes mode3, not the sampled frame. */
        if (!fits(r, r->pc, 2)) return -1;
        if (p[1] > 1) { bytes = 2; break; } /* Original switch default is a no-op. */
        if (r->task < -1 || r->task >= 16) return -2;
        const RecvxEventTask *task = &r->tasks[selected_work_task(r)];
        const uint32_t slot = task->work_index;
        RecvxRoomActorState *actor = NULL;
        if (task->work_kind == 2u && event_bound_motion(r, slot)) {
            r->pc += 2u;
            if (!r->object_motion_fields) return -2;
            const int result = r->object_motion_fields(r->object_transform_context, slot, &actor, NULL);
            if (result) return result;
            if (!actor) return -2;
            actor->mode[3] = p[1] ? 1u : 4u;
            return 1;
        }
        if (!r->room) return -2;
        switch (task->work_kind) {
        case 0: actor = r->player_actor; break;
        case 1:
            if (slot >= r->room->enemy_pool_count || slot >= RECVX_ROOM_RUNTIME_MAX_ENEMIES) return -1;
            actor = &r->room->actor_state[slot];
            if (actor->pool_slot != slot) return -2;
            break;
        case 2:
            if (slot >= r->room->object_count || slot >= RECVX_ROOM_RUNTIME_MAX_OBJECTS) return -1;
            if (r->room->object_motion_state && slot < r->room->object_motion_capacity)
                actor = &r->room->object_motion_state[slot];
            break;
        case 3:
            if (slot >= r->room->item_count || slot >= RECVX_ROOM_RUNTIME_MAX_ITEMS) return -1;
            actor = &r->room->item_motion_state[slot];
            break;
        default: break;
        }
        /* bhLoadWork selects the common O_WRK motion prefix. In particular,
         * animated room props use the same mode3 gate as enemy work. Keep
         * the current frame/motion intact for the ordinary motion owner. */
        if (!actor) return -2;
        if (task->work_kind == 1u && r->room->actor_graph_owner) {
            r->pc += 2u; /* Source selector precedes both parent/child writes. */
            const int result = recvx_room_actor_graph_motion_pause(r->room, slot,
                p[1], r->error, sizeof(r->error));
            return result ? (result == RECVX_ROOM_BAD_ARGUMENT ? -1 : -2) : 1;
        }
        if (task->work_kind == 0u) {
            r->pc += 2u; /* Parent write precedes the authored ID1 child access. */
            actor->mode[3] = p[1] ? 1u : 4u;
            if (actor->id == 1u) {
                snprintf(r->error, sizeof(r->error), "player pause EXP1 child required after parent mode3 prefix");
                return -2;
            }
            return 1;
        }
        if (actor->id==1) {
            if(task->work_kind!=1)return -2;
            const int result=recvx_room_actor_graph_motion_pause(r->room,slot,p[1],r->error,sizeof(r->error));
            if(result)return result==RECVX_ROOM_BAD_ARGUMENT?-1:-2;
            fprintf(stderr,"Event motion pause source: pc=0x%x slot=%u selector=%u parent_mode3=%u child_mode3=%u\n",
                r->pc,slot,p[1],actor->mode[3],r->room->exp1_state[slot].mode[3]);
            bytes=2;break;
        }
        actor->mode[3] = p[1] ? 1 : 4;
        fprintf(stderr, "Event motion pause set: pc=0x%x task=%d event=%u kind=%u work=%u selector=%u mode3=%u frame=%d\n",
                r->pc, r->task, task->event_id, task->work_kind, slot,
                p[1], actor->mode[3], actor->frame);
        bytes = 2;
        break;
    }
    case 0x67: { /* bhSubCtr / Sub_controll: release scripted control. */
        if (!fits(r, r->pc, 2)) return -1;
        if (p[1] == 148u) { /* Sub_controll transfers the full command before LightControl. */
            if (!fits(r,r->pc,4) || r->task < -1 || r->task >= 16 || selected_work_task(r)>=16u) return -1;
            const RecvxEventTask *task=&r->tasks[selected_work_task(r)];
            const uint32_t opcode_pc=r->pc;
            r->pc+=4u;
            const int result=r->room && task->work_kind==1u &&
                task->work_index<r->room->enemy_pool_count ?
                recvx_room_actor_graph_spotter_light(r->room,task->work_index,
                    p[2],r->error,sizeof(r->error)) : RECVX_ROOM_REQUIRED;
            if(result) {
                r->source_relative_failure=-2;
                fprintf(stderr,"Native boundary failure: boundary=event.spotter.light-control "
                    "caller=Sub_controll stage=%u room=%u case=%u generation=%llu tick=%u task=%d event=%u "
                    "pc=0x%x next_pc=0x%x slot=%u selector=%u\n",
                    (unsigned)r->stage,(unsigned)r->room_number,(unsigned)r->room_case,
                    (unsigned long long)(r->room?r->room->actor_graph_generation:0u),
                    r->timer,r->task,(unsigned)task->event_id,opcode_pc,r->pc,
                    task->work_index,(unsigned)p[2]);
                return -2;
            }
            return 1;
        }
        if (p[1] == 143u || p[1] == 147u) {
            /* Work is authenticated at the first source access. */
            const int restore_bank = p[1] == 143u;
            if (!fits(r, r->pc, restore_bank ? 6u : 8u) || (!restore_bank && !r->room) ||
                r->task < -1 || r->task >= 16 || selected_work_task(r) >= 16u) return -1;
            const uint32_t opcode_pc = r->pc;
            EventSubControl context = {0};
            context.runtime = r;
            context.task = &r->tasks[selected_work_task(r)];
            const unsigned char *cursor = p;
            const int result = source_bhSubCtr(&context, &cursor);
            r->pc += (uint32_t)(cursor - p);
            if (context.parent_written && r->room->actor_graph_owner)
                recvx_room_actor_graph_subcontrol_publish(r->room, context.slot, restore_bank);
            if (result > 0 && !restore_bank)
                fprintf(stderr, "Event enemy sub control: pc=0x%x selector=147 pool=%u mode=%u/%u/%u/%u type=%u\n",
                    opcode_pc, context.slot, (unsigned)p[2], (unsigned)p[3], (unsigned)p[4],
                    (unsigned)p[5], (unsigned)p[6]);
            return event_subcontrol_prefix_result(r, opcode_pc, result);
        }
        if (p[1] != 128 && p[1] != 139) {
            fprintf(stderr, "Event bhSubCtr selector required: pc=0x%x selector=%u bytes=%02x %02x %02x %02x\n",
                    r->pc, p[1], p[0], p[1], fits(r, r->pc + 2u, 1) ? p[2] : 0xff,
                    fits(r, r->pc + 3u, 1) ? p[3] : 0xff);
            return -2;
        }
        if (r->task < -1 || r->task >= 16) return -1;
        RecvxEventTask *task = &r->tasks[selected_work_task(r)];
        if (p[1] == 128 && task->work_kind == 2u) {
            const unsigned index = task->work_index;
            if (!r->room || index >= r->room->object_count) return -1;
            if (recvx_room_actor_graph_subcontrol_object(r->room, index, r->error, sizeof(r->error)))
                return -2;
            fprintf(stderr, "Event object script control released: pc=0x%x task=%d event=%u "
                "object=%u id=%u generation=%llu bank=ps2-txb-zero\n",
                r->pc, r->task, task->event_id, index, r->room->objects[index].id,
                (unsigned long long)r->room->actor_graph_generation);
        } else if (p[1] == 128) {
            if (!r->room || task->work_kind != 1) return -2;
            const uint32_t slot = task->work_index;
            if (slot >= r->room->enemy_pool_count || slot >= RECVX_ROOM_RUNTIME_MAX_ENEMIES) return -1;
            RecvxRoomActorState *actor = &r->room->actor_state[slot];
            RecvxRoomEntityState *entity = &r->room->enemy_state[slot];
            if (actor->pool_slot != slot) return -2;
            if (actor->id >= 128u) return -1;
            const RecvxRoomMotionBank *bank = r->room->motion.enemy_id_cache[actor->id];
            if (!bank) return -2;
            if (bank->slot_count > RECVX_ROOM_MOTION_SLOTS || bank->loaded_count > bank->slot_count) return -1;
            /* No model/motion evaluation. ct2 is a byte write in the US ELF,
             * so preserve the upper 24 bits, including the sign bit. */
            actor->motion_bank = bank;
            actor->mode[0] = 1;
            actor->mode[2] = 0;
            uint32_t counter;
            memcpy(&counter, &actor->counters[2], sizeof(counter));
            counter &= UINT32_C(0xffffff00);
            memcpy(&actor->counters[2], &counter, sizeof(counter));
            entity->status_flags &= ~UINT32_C(0x10000);
            entity->flags &= ~UINT32_C(0x200000);
            fprintf(stderr, "Event enemy script control released: pc=0x%x pool=%u id=%u mode=%u/%u/%u/%u ct2=0x%08x frame=%d bank=id-cache\n",
                    r->pc, slot, actor->id, actor->mode[0], actor->mode[1], actor->mode[2], actor->mode[3], counter, actor->frame);
        }
        /* case128 falls through case139. Neither clears source status. */
        task->mode1 = task->mode0 = 0;
        bytes = 2;
        break;
    }
    case 0x65: { /* bhLoadWork: bind the current event task to a host work slot. */
        if (!fits(r, r->pc, 4) || r->task < -1 || r->task >= 16)
            return -1;
        const unsigned kind = p[1];
        const unsigned index = p[2];
        const unsigned model = p[3];
        RecvxEventTask *task = &r->tasks[selected_work_task(r)];
        unsigned work_index = index;
        if (kind > 4)
            return -1;
        if (!r->room && !(kind == 2u && event_bound_transform(r, index))) return -2;
        if (kind == 2) {
            if (index >= RECVX_ROOM_RUNTIME_MAX_OBJECTS ||
                (!event_bound_transform(r, index) && index >= r->room->object_count))
                return -1;
            /* Source case2 binds logical work/model_cno without reading mdl.
             * Installed hands resolve resources only at the reached access. */
            if (!event_bound_transform(r, index) && !r->room->objects[index].object_work &&
                r->room->objects[index].model_object_count) return -2;
            task->effect_pool_slot = UINT16_MAX;
        } else if (kind == 1) {
            if (index >= r->room->enemy_count || index >= RECVX_ROOM_RUNTIME_MAX_ENEMIES)
                return -1;
            work_index = r->room->enemy_pool_slot[index];
            if (work_index == UINT32_MAX) return -2;
            if (work_index >= r->room->enemy_pool_count ||
                work_index >= RECVX_ROOM_RUNTIME_MAX_ENEMIES)
                return -1;
            const RecvxRoomActorState *actor = &r->room->actor_state[work_index];
            const RecvxRoomEntityState *entity = &r->room->enemy_state[work_index];
            if (actor->pool_slot != work_index || !(entity->flags & 1u)) return -2;
            /* US bhLoadWork copies work +0x384/+0x84/+0x374 into the task.
             * Work selection is the mutable ETTY wrk_no mapping, never the
             * disk record index. All validation precedes task publication. */
            task->motion_mode = actor->motion_mode;
            task->model_flags = entity->model_flags;
            task->interpolation_rate = actor->interpolation_rate;
            task->effect_pool_slot = UINT16_MAX;
        } else if (kind == 0) {
            ++r->pc; /* Original opcode precedes work binding and scalar writes. */
            if (!r->player_actor) return -2;
            task->work_kind = 0u; task->work_index = 0u;
            const unsigned char *cursor = p + 1;
            uint32_t *flags = event_player_work_flags(r);
            const int result = source_PlayerLoadWorkPrefix(&cursor, r->player_actor,
                task, r->player_status_flags, flags);
            r->pc += (uint32_t)(cursor - (p + 1));
            if (result) return result;
            task->effect_pool_slot = UINT16_MAX;
            const int published = event_player_work_flags_publish(r, *flags);
            return published ? published : 1;
        } else if (kind == 3) {
            /* Source binds sys->itwp[index] and forces model_cno=0. */
            if (index >= r->room->item_count || index >= RECVX_ROOM_RUNTIME_MAX_ITEMS)
                return -1;
            if (!r->room->items[index].object_work && r->room->items[index].model_object_count)
                return -2;
            task->effect_pool_slot = UINT16_MAX;
        } else if (kind == 4) {
            if (!r->effects || index >= r->room->effect_count) return -1;
            const int32_t slot = r->room->effects[index].slot;
            if (slot < 0 || slot >= RECVX_EFFECT_INSTANCE_CAPACITY) return -1;
            if (!(r->effects->instances[slot].flags & 3u)) return -2;
            task->effect_pool_slot = (uint16_t)slot;
        } else {
            return -2;
        }
        task->work_kind = (uint8_t)kind;
        task->work_index = (uint16_t)work_index;
        task->model_cno = kind == 3 ? 0 : (uint8_t)model;
        if (kind == 3)
            fprintf(stderr, "Event item work bound: pc=0x%x task=%d event=%u item=%u id=%u model=%u nodes=%u timer=%u scope=production-owner\n",
                r->pc, r->task, task->event_id, index, r->room->items[index].id,
                task->model_cno, r->room->items[index].model_object_count, r->timer);
        if (kind == 1)
            fprintf(stderr, "Event enemy work bound: pc=0x%x task=%d record=%u pool=%u model=%u "
                    "motion_mode=0x%08x model_flags=0x%08x interpolation_rate=%d\n",
                    r->pc, r->task, index, work_index, model, task->motion_mode,
                    task->model_flags, task->interpolation_rate);
        bytes = 4;
        break;
    }
    case 0x50: { /* bhSetObjMotion: two bytes, source mode3/sp_flg gate. */
        if(!fits(r,r->pc,2))return -1;
        if (event_bound_motion(r, p[1])) {
            r->pc += 2u; /* Source consumes both bytes before the work read. */
            RecvxRoomActorState *motion = NULL;
            if (!r->object_motion_fields) return -2;
            int result = r->object_motion_fields(r->object_transform_context, p[1], &motion, NULL);
            if (result) return result;
            if (!motion) return -2;
            if (motion->mode[3] != 1u || !r->flags[6].words || !r->flags[6].count ||
                !(r->flags[6].words[0] & 4u)) return 1;
            if (!r->object_motion_sample) return -2;
            result = r->object_motion_sample(r->object_transform_context, p[1],
                motion->motion_add, motion->motion_mode, r->error, sizeof(r->error));
            if (result) return result;
            if (!r->object_model) return -2;
            result = r->object_model(r->object_transform_context, p[1], r->error, sizeof(r->error));
            return result ? (result == RECVX_ROOM_REQUIRED ? -2 : -1) : 1;
        }
        if(!r->room || p[1]>=r->room->object_count || !r->room->object_motion_state ||
           p[1]>=r->room->object_motion_capacity)return -2;
        RecvxRoomActorState *object=&r->room->object_motion_state[p[1]];
        if(object->mode[3]==1 && r->flags[6].words && r->flags[6].count && (r->flags[6].words[0]&4u)) {
            const int result=recvx_room_step_object_motion_model(r->room,p[1],object,r->effects,r->error,sizeof(r->error));
            if(result)return result==RECVX_ROOM_REQUIRED?-2:-1;
        }
        bytes=2;break;
    }
    case 0x4f: case 0x55: case 0x84: case 0x85: {
        const unsigned width = r->opcode == 0x4f ? 6u : r->opcode == 0x84 ? 8u :
            r->opcode == 0x55 ? 2u : 4u;
        if (!fits(r, r->pc, width) || !r->room) return -1;
        RecvxEventTask *task = &r->tasks[selected_work_task(r)];
        const unsigned kind = (r->opcode == 0x4f || r->opcode == 0x84) ? p[1] :
            task->work_kind == 1 ? 1u : 0u;
        const unsigned index = (r->opcode == 0x4f || r->opcode == 0x84) ? p[2] :
            task->work_index;
        unsigned source_result = 0;
        const int result = recvx_room_actor_graph_event_morph(r->room, kind, index,
            p, width, task->loop_count2, task->loop_count3, &source_result,
            r->error, sizeof(r->error));
        if (result == RECVX_ROOM_REQUIRED) return -2;
        if (result != RECVX_ROOM_OK) return -1;
        r->pc += width;
        return source_result ? 1 : 0;
    }
    case 0xaf: { /* bhPlyHandChange writes its first parent after one byte. */
        if (!fits(r, r->pc, 4u)) return -1;
        const uint32_t opcode_pc = r->pc;
        const unsigned char *cursor = p;
        const int result = source_bhPlyHandChange(r, &cursor);
        r->pc = (uint32_t)(cursor - r->data);
        if (result < 0) {
            r->source_relative_failure = result;
            if (!r->error[0])
                snprintf(r->error, sizeof(r->error), "bhPlyHandChange at EVT+0x%x: %s",
                    opcode_pc, result == -1 ? "invalid operand" : "source owner required");
            fprintf(stderr, "Native boundary failure: boundary=event.player-hand-change "
                "caller=bhPlyHandChange stage=%u room=%u case=%u generation=%llu tick=%u "
                "task=%d pc=0x%x next_pc=0x%x objects=%u/%u mode=%u result=%d "
                "partial_writes=retained replay=refused\n",
                (unsigned)r->stage, (unsigned)r->room_number, (unsigned)r->room_case,
                (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
                r->timer, r->task, opcode_pc, r->pc,
                (unsigned)p[1], (unsigned)p[2], (unsigned)p[3], result);
        } else {
            fprintf(stderr, "Event bhPlyHandChange: generation=%llu task=%d pc=0x%x "
                "next_pc=0x%x objects=%u/%u mode=%u joints=9/13\n",
                (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
                r->task, opcode_pc, r->pc, (unsigned)p[1], (unsigned)p[2], (unsigned)p[3]);
        }
        return result;
    }
    case 0x9d: { /* bhObjAspdSet consumes four bytes before writing SYS.obwp. */
        if (!fits(r, r->pc, 4u)) return -1;
        const uint32_t opcode_pc = r->pc;
        const unsigned char *cursor = p;
        const int result = source_bhObjAspdSet(r->room, &cursor);
        r->pc = (uint32_t)(cursor - r->data);
        const unsigned long long generation =
            (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u);
        if (result < 0) {
            r->source_relative_failure = result;
            snprintf(r->error, sizeof(r->error), "bhObjAspdSet object %u at EVT+0x%x: %s",
                (unsigned)p[1], opcode_pc, result == -1 ? "invalid operand" : "source owner required");
            fprintf(stderr, "Native boundary failure: boundary=event.object-aspd caller=bhObjAspdSet "
                "stage=%u room=%u case=%u generation=%llu tick=%u task=%d pc=0x%x next_pc=0x%x "
                "object=%u aspd=%u result=%d consumed_cursor=retained replay=refused\n",
                (unsigned)r->stage, (unsigned)r->room_number, (unsigned)r->room_case,
                generation, r->timer, r->task, opcode_pc, r->pc,
                (unsigned)p[1], (unsigned)p[2], result);
        } else {
            fprintf(stderr, "Event bhObjAspdSet: generation=%llu task=%d pc=0x%x next_pc=0x%x "
                "object=%u aspd=%u owner=SYS.obwp\n",
                generation, r->task, opcode_pc, r->pc, (unsigned)p[1], (unsigned)p[2]);
        }
        return result;
    }
    case 0x9c: { /* bhSetItmMotion: SetMotion and CalcModel on the selected item. */
        if (!fits(r, r->pc, 2u)) return -1;
        const uint32_t opcode_pc = r->pc;
        r->pc += 2u;
        const unsigned index = p[1];
        if (!r->room || index >= r->room->item_count || index >= RECVX_ROOM_RUNTIME_MAX_ITEMS) {
            snprintf(r->error, sizeof(r->error),
                "bhSetItmMotion item%u owner required at EVT+0x%x", index, opcode_pc);
            return -2;
        }
        const RecvxRoomActorState *item = &r->room->item_motion_state[index];
        if (item->mode[3] != 1u || !r->flags[6].words || !r->flags[6].count ||
            !(r->flags[6].words[0] & 4u)) return 1;
        const int result = recvx_room_item_motion_model(r->room, index,
            1, r->error, sizeof(r->error));
        if (result) return result == RECVX_ROOM_REQUIRED ? -2 : -1;
        fprintf(stderr, "Event item motion recalculated: pc=0x%x item=%u id=%u motion=%u frame=%d mode3=%u\n",
            opcode_pc, index, (unsigned)item->id, (unsigned)item->motion_number,
            item->frame, (unsigned)item->mode[3]);
        return 1;
    }
    case 0xa6: { /* Complete bhBgmOnEx; the original service follows consume4. */
        if (!fits(r, r->pc, 4)) return -1;
        const unsigned char *cursor = p;
        const uint32_t opcode_pc = r->pc;
        const int result = source_bhBgmOnEx(r, &cursor);
        if (result == 1) {
            r->bgm_cue.room_generation = r->room ? r->room->actor_graph_generation : 0u;
            r->bgm_cue.archive = r->text_archive_entry;
            r->bgm_cue.event_id = r->task >= 0 && r->task < 16 ? r->tasks[r->task].event_id : 0u;
            r->bgm_cue.script_pc = opcode_pc;
            r->bgm_cue.number = p[1];
            r->bgm_cue.valid = (uint8_t)(r->room != NULL);
        }
        r->pc = (uint32_t)(cursor - r->data);
        return result;
    }
    case 0x75: { /* bhInitMidiSlotSet, including source partition fallback. */
        if (!fits(r, r->pc, 4u)) return -1;
        if (!r->midi_slot_set) return -2;
        const uint32_t instruction_pc = r->pc;
        const unsigned char *cursor = p;
        const int result = source_bhInitMidiSlotSet(r, &cursor);
        r->pc = (uint32_t)(cursor - r->data);
        if (result < 0) {
            r->source_relative_failure = result;
            snprintf(r->error, sizeof(r->error),
                     "bhInitMidiSlotSet rejected object=%u event=%u at EVT+0x%x next=0x%x",
                     (unsigned)p[1], (unsigned)p[2], instruction_pc, r->pc);
        } else {
            fprintf(stderr, "Event MIDI slot partition: requested=%u/%u pc=0x%x next=0x%x\n",
                    (unsigned)p[1], (unsigned)p[2], instruction_pc, r->pc);
        }
        return result;
    }
    case 0x76: /* Complete original flag/volume/reset family. */
    case 0x77:
    case 0x87: {
        const size_t length = p[0] == 0x76 ? 4u : p[0] == 0x77 ? 6u : 2u;
        if (!fits(r, r->pc, length)) return -1;
        const unsigned char *cursor = p;
        const int result = p[0] == 0x76 ? source_bh3dSoundFlagSet(r,&cursor) :
            p[0] == 0x77 ? source_bhSoundVolumeSet(r,&cursor) : source_bhSoundFlagReSet(r,&cursor);
        r->pc = (uint32_t)(cursor-r->data);
        if (result < 0) fprintf(stderr,
            "Event sound control refused: boundary=ROUTE-SOUND-CONTROLS-01 opcode=0x%x pc=0x%x next=0x%x "
            "task=%d event=%u result=%d generation=%llu prefix=retained\n",
            (unsigned)p[0],(unsigned)(p-r->data),r->pc,r->task,
            r->task>=0 && r->task<16 ? (unsigned)r->tasks[r->task].event_id : 0u,
            result,(unsigned long long)(r->room ? r->room->actor_graph_generation : 0));
        return result;
    }
    case 0x8b: { /* Complete bhAddObjSe over the same source sound owner. */
        if (!fits(r, r->pc, 12u)) return -1;
        const uint32_t instruction_pc = r->pc;
        const unsigned char *cursor = p;
        const int result = source_bhAddObjSe(r, &cursor);
        r->pc = (uint32_t)(cursor - r->data);
        if (result < 0 && !r->source_relative_failure && r->pc == instruction_pc + 12u) {
            r->source_relative_failure = result;
            fprintf(stderr, "Native boundary failure: boundary=event.object-se.prefix "
                "caller=bhAddObjSe pc=0x%x next_pc=0x%x task=%d event=%u stage=%u room=%u case=%u "
                "generation=%llu slot=%u sound=%u result=%d consumed_sound_prefix=retained replay=refused\n",
                instruction_pc, r->pc, r->task,
                r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
                (unsigned)r->stage, (unsigned)r->room_number, (unsigned)r->room_case,
                (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
                (unsigned)p[1], read16(p + 10u), result);
        }
        return result;
    }
    case 0x48: { /* Complete bhFootSeCall; all work reads follow consume6. */
        if (!fits(r, r->pc, 6) && !event_castle_skip_instruction(r, r->pc, 6u)) return -1;
        if (r->task < -1 || r->task >= 16) return -2;
        const unsigned char *cursor = p;
        const int result = source_bhFootSeCall(r, &cursor);
        r->pc = (uint32_t)(cursor - r->data);
        return result;
    }
    case 0x4a: /* bhYakkyouSet: opcode plus seven byte operands. */
    case 0x49: { /* bhWeaponSeCall: opcode + eight fields + one padding byte. */
        const int casing=p[0]==0x4a;
        if (!fits(r, r->pc, casing?8:10)) return -1;
        if ((casing?!r->weapon_casing:!r->weapon_fire) || !r->room) return -2;
        const unsigned target_kind = p[1];
        const unsigned enemy_record = p[2];
        unsigned node = p[3];
        const unsigned hand = p[4];
        unsigned weapon = p[5];
        const unsigned sign_flags = p[6];
        int32_t source_angle = (int32_t)p[7];
        if (target_kind > (casing?1u:3u)) return -1;
        if (sign_flags & 2u) source_angle = -source_angle;
        const float angle_value = 182.04445f * (float)source_angle;
        if (!isfinite(angle_value) || angle_value < -2147483648.0 || angle_value >= 2147483648.0)
            return -1;
        const RecvxRoomObjectWork *work = NULL;
        unsigned work_count = 0, enemy_slot = UINT32_MAX;
        const float *node_matrix = NULL, *root_matrix = NULL;
        float source_node[16], source_root[16];
        const int source_enemy = (target_kind == 1u || target_kind == 3u) && r->room->actor_graph_owner;
        const int source_player = (target_kind == 0u || target_kind == 2u) && r->room->actor_graph_owner;
        if (source_enemy || source_player) r->pc += casing ? 8u : 10u;
        if (target_kind == 0u || target_kind == 2u) {
            node = hand == 0u ? 13u : 9u;
            if (source_player) {
                /* Weapon scalar remains owned by player_weapon and its Event writers. */
                if (!r->player_weapon_number) return -2;
                weapon = *r->player_weapon_number;
                if (weapon >= 23u) return -1;
                if (recvx_room_actor_graph_player_joint(r->room, node, source_node)) return -2;
                node_matrix = source_node;
                if (casing) {
                    if (recvx_room_actor_graph_player_joint(r->room, 0u, source_root)) return -2;
                    root_matrix = source_root;
                }
            } else {
                if (!r->player_work || !r->player_work_count || !r->player_weapon_number) return -2;
                work = r->player_work; work_count = r->player_work_count;
                if (node >= work_count) return -1;
                node_matrix = work[node].matrix;
                root_matrix = work[0].matrix;
                weapon = *r->player_weapon_number;
                if (weapon >= 23u) return -1;
            }
        } else {
            if (r->room->enemy_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
                r->room->enemy_pool_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
                enemy_record >= r->room->enemy_count || weapon >= 23u) return -1;
            enemy_slot = r->room->enemy_pool_slot[enemy_record];
            if (enemy_slot >= r->room->enemy_pool_count ||
                enemy_slot >= RECVX_ROOM_RUNTIME_MAX_ENEMIES) return -1;
            if (source_enemy) {
                if (!r->room->actor_source_valid[enemy_record]) return -2;
                const RecvxRoomActorSourceIdentity identity = r->room->actor_source_identity[enemy_record];
                if (identity.slot != enemy_slot || recvx_room_actor_graph_parent_joint(
                        r->room, identity, node, source_node)) return -2;
                node_matrix = source_node;
                if (casing) {
                    if (!node) memcpy(source_root, source_node, sizeof(source_root));
                    else if (recvx_room_actor_graph_parent_joint(r->room, identity, 0u, source_root)) return -2;
                    root_matrix = source_root;
                }
            } else {
                const RecvxRoomActorState *actor = &r->room->actor_state[enemy_slot];
                if (actor->pool_slot != enemy_slot) return -2;
                const RecvxRoomEnemyContainer *container = &r->room->enemy_models[enemy_record];
                if (actor->model_number >= container->model_count) return -1;
                const RecvxRoomEnemyModel *model = &container->models[actor->model_number];
                work = model->face_hierarchy ? RECVX_ROOM_FACE_WORK(model->face_hierarchy) : model->object_work;
                work_count = model->face_hierarchy ? model->face_hierarchy->count : model->object_count;
                if (!work || node >= work_count) return -2;
                node_matrix = work[node].matrix;
                root_matrix = work[0].matrix;
            }
        }
        if (!node_matrix) return -2;
        for(unsigned i=0;i<16;++i) if(!isfinite(node_matrix[i])) return -1;
        const float *position = node_matrix + 12;
        unsigned sound_number=0;
        if(!casing && target_kind < 2u) {
            if(!r->player_weapon_number) return -2;
            if(recvx_weapon_fire_sound(*r->player_weapon_number,&sound_number)) return -1;
        }
        const int service = casing?r->weapon_casing(r->weapon_fire_context,enemy_slot,node,weapon,hand,
            (int32_t)angle_value,node_matrix,root_matrix):r->weapon_fire(r->weapon_fire_context, enemy_slot,
            node, weapon, hand, (int32_t)angle_value, sound_number, p[8], position, node_matrix);
        if (service == -1) {
            snprintf(r->error, sizeof(r->error),
                     "%s backend required at EVT+0x%x target=%u record=%u node=%u",
                     casing?"bhYakkyouSet":"bhWeaponSeCall",r->pc, target_kind, enemy_record, node);
            return -2;
        }
        if (service != 0) return service == -2 ? -1 : -2;
        fprintf(stderr, "Event %s: pc=0x%x target=%u record=%u slot=%u node=%u weapon=%u hand=%u angle=%d sound_variant=%u\n",
                casing?"bhYakkyouSet":"bhWeaponSeCall",r->pc, target_kind, enemy_record, enemy_slot, node, weapon, hand, (int)angle_value, casing?0u:p[8]);
        if (source_enemy || source_player) return 1; /* Original operands already consumed. */
        bytes = casing?8:10;
        break;
    }
    case 0x72: { /* bhAreaSearchObj: signed rectangle, half-open upper edges. */
        if(!fits(r,r->pc,14))return -1;
        const RecvxRoomEntityState *entity=NULL;
        RecvxRoomEntityState hand_view = {0}; /* Call-local predicate view only. */
        const unsigned index=p[1],kind=p[2];
        const int hand = kind == 2u && event_bound_transform(r, index);
        const int source_enemy = kind == 1u && r->room && r->room->actor_graph_owner;
        RecvxRoomActorSourceIdentity identity = {0};
        const int source_player = kind == 0u && r->room && r->room->actor_graph_owner;
        if (source_player) {
            r->pc += 14u; /* Source consumes the rectangle before the position read. */
            RecvxEventObjectRoot root;
            const int result = recvx_room_actor_graph_player_root(r->room, &root);
            if (result) return result == RECVX_ROOM_REQUIRED ? -2 : -1;
            hand_view.position[0] = root.position[0];
            hand_view.position[2] = root.position[2];
            entity = &hand_view;
        } else if(kind==0)entity=r->player_state;
        else {
            if(!r->room)return -2;
            if(kind==1) {
                if(index>=r->room->enemy_count || index>=RECVX_ROOM_RUNTIME_MAX_ENEMIES)return -1;
                const unsigned slot=r->room->enemy_pool_slot[index];
                if(slot>=r->room->enemy_pool_count || slot>=RECVX_ROOM_RUNTIME_MAX_ENEMIES)return -2;
                if (source_enemy) {
                    r->pc += 2u; /* Record selection precedes remaining operands. */
                    if (!r->room->actor_source_valid[index] ||
                        r->room->actor_source_identity[index].slot != slot ||
                        !recvx_room_actor_graph_link_parent_valid(r->room,
                            r->room->actor_source_identity[index], slot)) return -2;
                    identity = r->room->actor_source_identity[index];
                    r->pc += 12u;
                    if (recvx_room_actor_graph_parent_position(r->room, identity, hand_view.position)) return -2;
                    entity = &hand_view;
                } else entity=&r->room->enemy_state[slot];
            } else if(kind==2) {
                /* obwp indexes logical objects, independent of the model node pool.
                 * Bound equipment uses the same session slots as bhLoadWork. */
                if (index >= RECVX_ROOM_RUNTIME_MAX_OBJECTS ||
                    (!hand && index >= r->room->object_count)) return -1;
                if (hand) {
                    /* Source selects sys->obwp after opcode/index, before
                     * consuming kind and the rectangle. No model is read. */
                    r->pc += 2u;
                    RecvxEventObjectRoot root;
                    const int result = event_hand_root(r, index, &root);
                    if (result) return result;
                    r->pc += 12u;
                    hand_view.position[0] = root.position[0];
                    hand_view.position[2] = root.position[2];
                    entity = &hand_view;
                } else entity=&r->room->object_state[index];
            } else if(kind==3) {
                if(index>=r->room->item_count || index>=RECVX_ROOM_RUNTIME_MAX_ITEMS)return -1;
                entity=&r->room->item_state[index];
            } else return -1;
        }
        if(!entity)return -2;
        if(!isfinite(entity->position[0]) || !isfinite(entity->position[2]))return -1;
        const unsigned char *cursor=p;
        const int result=(int)source_bhAreaSearchObj(&cursor,entity);
        if (!hand && !source_enemy && !source_player) r->pc+=(uint32_t)(cursor-p);
        return result;
    }
    case 0xa8: case 0xa9: { /* Original task-owned fog interpolation and shared EOR consumer. */
        if(!fits(r,r->pc,r->opcode==0xa8?10u:2u))return -1;
        RecvxEventTask *task=&r->tasks[selected_work_task(r)];
        const unsigned char *cursor=p;
        const int result=r->opcode==0xa8?(int)source_bhFogParameterCSet(&cursor,task,NULL,NULL,NULL,NULL):
            source_bhFogParameterStart(&cursor,task,r);
        r->pc+=(uint32_t)(cursor-p);return (int)result;
    }
    case 0x73: { /* Original bhLightParameterCSet; padding is ignored. */
        if(!fits(r,r->pc,22))return -1;
        RecvxEventTask *task=&r->tasks[selected_work_task(r)];
        const unsigned char *cursor=p;
        const int result=(int)source_bhLightParameterCSet(&cursor,task,NULL);
        r->pc+=(uint32_t)(cursor-p);
        return result;
    }
    case 0x74: /* Original bhLightParameterStart: existing For/Next owns cadence. */
    case 0x78: { /* Original bhLightParameterSet. Every nonzero bank is event. */
        const unsigned width=r->opcode==0x74?4u:14u;
        if(!fits(r,r->pc,width))return -1;
        if(!r->room)return -2;
        const unsigned count=p[2]?r->room->event_light_count:r->room->light_count;
        if(count>RECVX_ROOM_RUNTIME_MAX_LIGHTS || p[1]>=count)return -1;
        RecvxRoomLightView *light=p[2]?&r->room->event_lights[p[1]]:&r->room->lights[p[1]];
        RecvxEventTask *task=&r->tasks[selected_work_task(r)];
        if(r->opcode==0x74) {
            if(!task->loop_count3)return -1;
            for(unsigned i=0;i<2;++i)for(unsigned j=0;j<5;++j)
                if(!isfinite(task->light_points[i][j]))return -1;
        }
        const unsigned char *cursor=p;
        const int result=r->opcode==0x74?source_bhLightParameterStart(&cursor,task,light):
            (int)source_bhLightParameterSet(&cursor,task,light);
        /* No rollback: preserve original writes if projection becomes malformed. */
        if(!isfinite(light->r)||!isfinite(light->g)||!isfinite(light->b)||
           !isfinite(light->near_range)||!isfinite(light->far_range))return -1;
        r->pc+=(uint32_t)(cursor-p);
        return result;
    }
    case 0x4b: { /* bhLightTypeSet */
        if(!fits(r,r->pc,4))return -1;
        if(!r->room)return -2;
        if(p[1]>=r->room->light_count)return -1;
        RecvxRoomLightView *light=&r->room->lights[p[1]];
        if (light->type!=p[2]) light->weapon_flash=0;
        light->type=p[2];light->aspect_speed=p[3];
        bytes=4;break;
    }
    case 0x4c: { /* Complete bhFogColorSet at each original SYS write. */
        if (!fits(r, r->pc, 6u)) return -1;
        const unsigned char *cursor = p;
        const int result = source_bhFogColorSet(r, &cursor);
        r->pc = (uint32_t)(cursor - r->data);
        return result;
    }
    case 0x92: { /* bhBGSeOff2: persistent background-SE slot stop request. */
        if (!fits(r, r->pc, 2)) return -1;
        if (!r->background_se_off2) return -2;
        const int result = r->background_se_off2(r->background_se_off2_context, p[1]);
        if (result == -2) return -1;
        if (result != 0) return -2;
        bytes = 2;
        break;
    }
    case 0x94: { /* Complete deferred bhBGSeOn2 consumes4 before its owner. */
        if (!fits(r, r->pc, 4u)) return -1;
        const unsigned char *cursor = p;
        const int result = source_bhBGSeOn2(r, &cursor);
        r->pc = (uint32_t)(cursor - r->data);
        return result;
    }
    case 0x16: { /* Complete bhBgmOff consumes2 before the same BGM owner. */
        if (!fits(r,r->pc,2u)) return -1;
        const unsigned char *cursor=p;
        const int result=source_bhBgmOff(r,&cursor);
        r->pc=(uint32_t)(cursor-r->data);
        return result;
    }
    case 0x93: /* Complete bhBgmOff2, deferred stop only. */
    case 0x95: /* Complete bhBgmOn2, both selector branches retain -45. */
    case 0xa7: { /* Complete bhBgmOn2Ex, negative unsigned volume byte. */
        const unsigned width = r->opcode == 0x93u ? 2u : 4u;
        if (!fits(r, r->pc, width)) return -1;
        const uint32_t opcode_pc = r->pc;
        const unsigned char *cursor = p;
        const int result = r->opcode == 0x93u ? source_bhBgmOff2(r, &cursor) :
            r->opcode == 0x95u ? source_bhBgmOn2(r, &cursor) :
                source_bhBgmOn2Ex(r, &cursor);
        r->pc = opcode_pc + (uint32_t)(cursor - p);
        return event_deferred_bgm_prefix_result(r, opcode_pc, result);
    }
    case 0x1c: { /* Complete bhBGSeOn: consume6 before the same sound owner. */
        if (!fits(r, r->pc, 6u)) return -1;
        const unsigned char *cursor = p;
        const int result = source_bhBGSeOn(r, &cursor);
        r->pc = (uint32_t)(cursor - r->data);
        return result;
    }
    case 0x1d: { /* bhBGSeOff: slot, rate*10, padding. */
        if(!fits(r,r->pc,4)) return -1;
        if(!r->background_se_off) return -2;
        const int result=r->background_se_off(r->play_bgm_context,p[1],(uint16_t)(p[2]*10u));
        fprintf(stderr,"Event BGSeOff result: slot=%u rate=%u result=%d\n",p[1],p[2]*10u,result);
        if(result) return result==-2?-1:-2;
        bytes=4;
        break;
    }
    case 0x15: { /* bhBgmOn: opcode, BGM byte, fade byte, one reserved byte. */
        if (!fits(r, r->pc, 4)) return -1;
        const int bgm_number = (int)p[1];
        const int fade_in_rate = (int)p[2] * 10;
        const int volume = -45; /* PlayBgm delegates to PlayBgmEx(..., -45). */
        if (!r->play_bgm_ex) {
            snprintf(r->error, sizeof(r->error),
                     "bhBgmOn host service unavailable at EVT+0x%x: bgm=%d fade=%d",
                     r->pc, bgm_number, fade_in_rate);
            return -2;
        }
        const int service = r->play_bgm_ex(r->play_bgm_context, bgm_number,
                                           fade_in_rate, volume);
        if (service == -1) {
            snprintf(r->error, sizeof(r->error),
                     "bhBgmOn backend required at EVT+0x%x: bgm=%d fade=%d",
                     r->pc, bgm_number, fade_in_rate);
            return -2;
        }
        if (service != 0) {
            snprintf(r->error, sizeof(r->error),
                     "bhBgmOn invalid host request at EVT+0x%x: bgm=%d fade=%d",
                     r->pc, bgm_number, fade_in_rate);
            return -1;
        }
        r->bgm_cue.valid = 0;
        r->last_bgm_number = bgm_number;
        r->last_bgm_fade_in_rate = fade_in_rate;
        r->last_bgm_volume = volume;
        bytes = 4;
        break;
    }
    case 0x6c: { /* bhObjAlphaSet: range/target/count and one padding byte. */
        if (!fits(r,r->pc,8)) return -1;
        if (p[1] == 2u && (event_bound_hand(r, p[2]) ||
            (p[2] == 2u && (r->object_alpha || r->object_scalar_field)))) {
            r->pc += 8u;
            if (!r->object_alpha) return -2;
            const int result = r->object_alpha(r->object_transform_context,
                p[2], p[3], p[4], p[5], p[6]);
            return result ? result : 1;
        }
        if (!r->room) return -2;
        const int result = recvx_room_set_object_alpha(r->room,p[1],p[2],p[3],p[4],p[5],p[6]);
        if (result) return result == RECVX_ROOM_BAD_ARGUMENT ? -1 : -2;
        bytes = 8;
        break;
    }
    case 0x66: { /* bhObjCtr: complete Obj_controll after the opcode byte. */
        const uint32_t start=r->pc;
        const unsigned char *cursor=p+1;
        const int result=source_Obj_controll(r,&cursor,&r->tasks[selected_work_task(r)]);
        r->pc+=(uint32_t)(cursor-p);
        return event_relative_result(r,start,result);
    }
    case 0x96: { /* Complete linked tank UV request, including signed task -1 sentinel. */
        const uint32_t start=r->pc;
        if(!fits(r,r->pc,2u))return event_relative_result(r,start,-1);
        const unsigned char *cursor=p;
        const int result=source_bhEffectSensyaSet(r,&cursor,&r->tasks[selected_work_task(r)]);
        r->pc+=(uint32_t)(cursor-p);
        return event_relative_result(r,start,result);
    }
    case 0x97: { /* Complete request; SYS.ef is shared with source equipment. */
        const uint32_t start=r->pc;
        RecvxRoomEquipmentEffectFields fields;
        const int owner=recvx_room_actor_graph_equipment_effect_fields(r->room,&fields);
        if(owner)return event_relative_result(r,start,owner==RECVX_ROOM_BAD_ARGUMENT?-1:-2);
        const unsigned char *cursor=p;
        const int result=source_bhEffectKokuenSet(r,&cursor,
            &r->tasks[selected_work_task(r)],&fields);
        r->pc+=(uint32_t)(cursor-p);
        return event_relative_result(r,start,result);
    }
    case 0x64: { /* bhPlCtr: Player_controll source work publication. */
        if (!fits(r, r->pc, 2) || r->task < -1 || r->task >= 16) return -1;
        RecvxEventTask *task = &r->tasks[selected_work_task(r)];
        if (p[1] == 150u || p[1] == 129u || p[1] == 130u || p[1] == 141u || p[1] == 142u) {
            const unsigned width = p[1] == 150u ? 4u : p[1] == 129u ? 12u : p[1] == 141u ? 6u : 2u;
            if (!fits(r, r->pc, width)) return -1;
            task->mode0 = 1; /* bhPlCtr wrapper precedes Player_controll. */
            ++r->pc;
            /* 150 uses global plp; the other head controls use selected work. */
            unsigned char *head = p[1] == 150u || task->work_kind == 0u ?
                r->player_head_workspace : NULL;
            const unsigned char *cursor = p + 1;
            const int result = source_player_screen_head(&cursor, head);
            r->pc += (uint32_t)(cursor - (p + 1));
            if (result) return result;
            return 1;
        }
        if (p[1] == 139u) {
            task->mode0 = 1; /* bhPlCtr wrapper, then task-only release. */
            ++r->pc;
            const unsigned char *cursor = p + 1;
            source_PlayerCommon139(&cursor, task);
            r->pc += (uint32_t)(cursor - (p + 1));
            return 1;
        }
        if (p[1] == 52) { /* Source uses global plp, independently of task work. */
            task->mode0 = 1;
            r->pc += 2u; /* Source selector precedes the stand service. */
            if (!r->player_stand || !r->player_actor || !r->player_state) return -2;
            const int result = r->player_stand(r->player_stand_context, r->error, sizeof(r->error));
            if (result) return result == RECVX_ROOM_REQUIRED ? -2 : -1;
            fprintf(stderr, "Event player standing restored: pc=0x%x selector=52 clip=%u frame=%d rate=%d mode=%u/%u/%u/%u position=%.4f,%.4f,%.4f links=retained\n",
                r->pc, r->player_actor->motion_number, r->player_actor->frame, r->player_actor->motion_add,
                r->player_actor->mode[0], r->player_actor->mode[1], r->player_actor->mode[2], r->player_actor->mode[3],
                r->player_state->matrix[12], r->player_state->matrix[13], r->player_state->matrix[14]);
            return 1;
        }
        if (p[1] == 128) { /* Player_controll case128 falls through case139. */
            task->mode0 = 1;
            ++r->pc; /* Selector remains at the reset scalar prefix. */
            if (task->work_kind == 2u) {
                const unsigned index = task->work_index;
                const int reset = recvx_room_actor_graph_player_reset_object(r->room, index,
                    r->player_motion_bank, r->error, sizeof(r->error));
                if (reset) return reset == RECVX_ROOM_REQUIRED ? -2 : -1;
                const unsigned char *cursor = p + 1;
                source_PlayerCommon139(&cursor, task);
                r->pc += (uint32_t)(cursor - (p + 1));
                fprintf(stderr, "Native boundary context: boundary=event.player-reset.object caller=bhPlCtr "
                    "room=%u/%u/%u generation=%llu task=%d event=%u next_pc=0x%x object=%u id=%u\n",
                    (unsigned)r->stage, (unsigned)r->room_number, (unsigned)r->room_case,
                    (unsigned long long)r->room->actor_graph_generation, r->task, (unsigned)task->event_id,
                    r->pc, index, (unsigned)r->room->objects[index].id);
                return 1;
            }
            if (task->work_kind == 4u) {
                RecvxEffectInstance *effect = NULL;
                const int admission = event_effect_work(r, task->work_index, &effect);
                if (admission) return admission;
                /* ACTOR/weapon reservations are derived views, never reset here. */
                if (effect->native_owner != RECVX_EFFECT_NATIVE_OWNER_NONE)
                    return event_effect_reject(r, task->work_index,
                        r->room->effects[task->work_index].slot, -2,
                        "Player128 authoritative ordinary effect required");
                const int result = source_PlayerEffect128(effect, r->player_motion_bank);
                if (result) return result;
                const unsigned char *cursor = p + 1;
                source_PlayerCommon139(&cursor, task);
                r->pc += (uint32_t)(cursor - (p + 1));
                fprintf(stderr, "Event selected effect control reset: pc=0x%x selector=128 record=%u id=%u task_mode=0/0 motion_add=%d flags=0x%08x status=0x%08x owner=shared512\n",
                    r->pc, (unsigned)task->work_index, (unsigned)effect->id,
                    effect->motion_add, effect->flags, effect->status_flags);
                return 1;
            }
            if (task->work_kind != 0 || !r->player_actor || !r->player_state ||
                !r->player_reset) return -2;
            const int result = r->player_reset(r->player_reset_context, r->error, sizeof(r->error));
            if (result) return result == RECVX_ROOM_REQUIRED ? -2 : -1;
            const unsigned char *cursor = p + 1;
            source_PlayerCommon139(&cursor, task);
            r->pc += (uint32_t)(cursor - (p + 1));
            fprintf(stderr, "Event player control reset: pc=0x%x selector=128 task_mode=0/0 motion_add=%d flags=0x%08x status=0x%08x model=retained\n",
                r->pc, r->player_actor->motion_add, r->player_state->flags, r->player_state->status_flags);
            return 1;
        }
        if (p[1] == 131) {
            if (!fits(r, r->pc, 4)) return -1;
            task->mode0 = 1; /* bhPlCtr wrapper precedes Player_controll. */
            r->pc += 4u; /* All selector operands precede work mode accesses. */
            if (task->work_kind != 0 || task->work_index != 0 ||
                !r->player_actor || !r->player_state) return -2;
            const unsigned char *cursor = p + 1;
            uint8_t *mode = r->player_actor->mode;
            source_PlayerCommon131(&cursor, mode);
            if (cursor != p + 4) return -1;
            fprintf(stderr,"Event player scripted control: pc=0x%x selector=131 task=%d mode=%u/%u/%u/%u motion=%u frame=%d owner=Player_controll partial_writes=retained\n",
                r->pc,r->task,mode[0],mode[1],mode[2],mode[3],
                r->player_actor->motion_number,r->player_actor->frame);
            return 1;
        }
        if (p[1] == 132u || p[1] == 143u || p[1] == 145u) {
            const unsigned width = p[1] == 143u ? 4u : 6u;
            if (!fits(r, r->pc, width)) return -1;
            task->mode0 = 1;
            ++r->pc; /* Modes/bank are read before the selector is consumed. */
            if (task->work_kind != 0u || task->work_index != 0u || !r->player_actor) return -2;
            const RecvxRoomMotionBank *bank = p[1] == 145u ?
                (r->room ? r->room->motion.room_bank : NULL) : r->player_motion_bank;
            const unsigned char *cursor = p + 1;
            const int result = p[1] == 132u ? source_PlayerCommon132(&cursor, r->player_actor, bank) :
                p[1] == 143u ? source_PlayerCommon143(&cursor, r->player_actor, bank) :
                source_PlayerCommon145(&cursor, r->player_actor, bank);
            r->pc += (uint32_t)(cursor - (p + 1));
            if (result) return result;
            return cursor == p + width ? 1 : -1;
        }
        if (p[1] == 137u) {
            if (!fits(r, r->pc, 4u)) return -1;
            task->mode0 = 1;
            ++r->pc;
            int entered = 0;
            const int result = event_player_position137(r, task, p, &entered);
            const int published = entered && r->room->actor_graph_owner ?
                recvx_room_actor_graph_player_root_publish(r->room,
                    r->player_actor, r->player_state) : RECVX_ROOM_OK;
            if (result < 0) return result;
            if (published) return published == RECVX_ROOM_REQUIRED ? -2 : -1;
            return result;
        }
        if (p[1] == 140u) {
            if (!fits(r, r->pc, 8u)) return -1;
            task->mode0 = 1;
            r->pc += 4u; /* Selector, mode byte and padding precede work modes. */
            if (task->work_kind != 0u || task->work_index != 0u || !r->player_actor) return -2;
            const unsigned char *cursor = p + 1;
            source_PlayerCommon140(&cursor, r->player_actor, task);
            r->pc += (uint32_t)(cursor - (p + 4));
            return cursor == p + 8 ? 1 : -1;
        }
        if (p[1] == 0u || p[1] == 12u || p[1] == 13u) {
            const unsigned width = p[1] == 0u ? 2u : 6u;
            if (!fits(r, r->pc, width)) return -1;
            task->mode0 = 1;
            ++r->pc;
            const unsigned char *cursor = p + 1;
            /* Player12/13 have the same ordered task-only writes as Common12/13. */
            if (p[1] == 12u) source_EquipmentTaskCommon12(&cursor, task);
            else if (p[1] == 13u) source_EquipmentTaskCommon13(&cursor, task);
            else ++cursor; /* Original Player0 consumes only its selector. */
            r->pc += (uint32_t)(cursor - (p + 1));
            return 1;
        }
        if (p[1] != 7) {
            snprintf(r->error, sizeof(r->error), "bhPlCtr selector %u required at EVT+0x%x", p[1], r->pc);
            return -2;
        }
        if (!fits(r, r->pc, 8)) return -1;
        task->mode0 = 1; /* Wrapper remains visible on every reached refusal. */
        if ((task->work_kind == 2u && !event_bound_transform(r, task->work_index)) ||
            task->work_kind == 3u) {
            /* Original Player_controll case7 stores into any selected work.
             * Room objects/items borrow the entity-state field set that Common7
             * already owns; Claire's exp0 stop record still receives X/Z. */
            if (!r->room) return -2;
            RecvxRoomEntityState *state = NULL;
            if (task->work_kind == 2u) {
                if (task->work_index >= r->room->object_count) return -1;
                /* id52's graph-owned descriptor is not an entity-state alias. */
                if (r->room->objects[task->work_index].id == 52u) {
                    r->pc += 2u;
                    return -2;
                }
                state = &r->room->object_state[task->work_index];
            } else {
                if (task->work_index >= r->room->item_count) return -1;
                state = &r->room->item_state[task->work_index];
            }
            r->pc += 2u; /* Opcode/selector precede the first axis write. */
            const unsigned char position_signs[3] = {task->bpx, task->bpy, task->bpz};
            for (unsigned axis = 0; axis < 3u; ++axis) {
                state->position[axis] = read16(p + 2u + axis * 2u) / 100.0f *
                    (position_signs[axis] ? -1.0f : 1.0f);
                if (axis != 1u) {
                    /* Original exp0 store follows this axis's position write. */
                    if (!r->player_stop_position || !r->player_action_workspace) return -2;
                    if (r->player_action_workspace_size < 76u + axis * 4u) return -1;
                    r->player_stop_position[axis] = state->position[axis];
                    memcpy(r->player_action_workspace + 72u + axis * 4u,
                        &state->position[axis], 4u);
                }
                r->pc += 2u;
            }
            /* Entity-state objects own their matrix directly (Common7 parity). */
            state->matrix[12] = state->position[0];
            state->matrix[13] = state->position[1];
            state->matrix[14] = state->position[2];
            return 1;
        }
        int entered = 0;
        const int result = event_hand_root_control(r, task, p, &entered, 1);
        int published = RECVX_ROOM_OK;
        if (entered && r->room && r->room->actor_graph_owner) {
            published = task->work_kind == 1u ?
                recvx_room_actor_graph_enemy_root_publish(r->room, task->work_index) :
                recvx_room_actor_graph_player_root_publish(r->room,
                    r->player_actor, r->player_state);
        }
        if (result < 0) return result;
        if (published) return published == RECVX_ROOM_REQUIRED ? -2 : -1;
        return result;
    }
    case 0x69: { /* bhCommonCtr: dispatch Common_controll after the opcode. */
        if (!fits(r, r->pc, 2)) return -1;
        if (r->task >= 16) return -2;
        /* Scenario checks use the source scheduler's retained bhCetask. */
        RecvxEventTask *task = &r->tasks[selected_work_task(r)];
        if (p[1] == 0u) { /* Original selector-only no-op, before any work borrow. */
            r->pc += 2u;
            return 1;
        }
        if (task->work_kind == 1u && (p[1] == 7u || p[1] == 10u || p[1] == 11u))
            return event_enemy_root_control(r, task, p);
        if (task->work_kind == 2u && p[1] == 36u &&
            !event_bound_transform(r, task->work_index))
            return event_object_root_local36(r, task, p);
        if ((task->work_kind == 3u || (task->work_kind == 2u &&
             !event_bound_motion(r, task->work_index))) &&
            (p[1] == 24u || p[1] == 34u))
            return event_entity_motion_control(r, task, p);
        if (task->work_kind == 0u && (p[1] == 25u || p[1] == 35u ||
            ((p[1] == 24u || p[1] == 34u) && fits(r, r->pc, 4u) && p[3] <= 3u))) {
            if (!fits(r, r->pc, 4u)) return -1;
            if ((p[1] == 25u || p[1] == 35u) && p[3] > 1u) return -2;
            const int player_bank = p[1] == 25u || p[1] == 35u;
            const unsigned width = player_bank && p[3] == 1u ? 4u : p[1] == 34u ? 10u : 8u;
            if (!fits(r, r->pc, width)) return -1;
            ++r->pc; /* Opcode precedes the first motion scalar access. */
            if (!r->player_actor || (player_bank && !p[3] && !r->player_motion_bank)) return -2;
            if (!player_bank) {
                if (!r->room) return -2;
                r->player_actor->motion_bank = r->room->motion.room_bank;
            }
            const unsigned char *cursor = p + 1;
            unsigned service;
            switch (p[1]) {
            case 24: service = source_PlayerCommon24(&cursor, r->player_actor, &r->player_actor->mode[0]); break;
            case 34: service = source_PlayerCommon34(&cursor, r->player_actor, &r->player_actor->mode[0]); break;
            case 25: service = source_HandCommon25(&cursor, r->player_actor, &r->player_actor->mode[0], r->player_motion_bank); break;
            default: service = source_HandCommon35(&cursor, r->player_actor, &r->player_actor->mode[0], r->player_motion_bank); break;
            }
            r->pc += (uint32_t)(cursor - (p + 1));
            if (service == UINT32_MAX - 2u) {
                snprintf(r->error, sizeof(r->error), "player Common%u ID1 child required after source prefix", p[1]);
                return -2;
            }
            if (service == UINT32_MAX - 1u) {
                snprintf(r->error, sizeof(r->error), "player Common%u enemy bank required after rate prefix", p[1]);
                return -2;
            }
            if (cursor != p + width) return -1;
            if (service == 0u) {
                if (!r->player_motion_model_links) return -2;
                const RecvxRoomActorState proposed = *r->player_actor;
                const int result = r->player_motion_model_links(r->player_motion_context,
                    &proposed, r->error, sizeof(r->error));
                if (result) return result == RECVX_ROOM_REQUIRED ? -2 : -1;
            } else if (service == 2u || service == 3u || service == 5u || service == 6u || service == 7u) {
                if (service == 2u || service == 5u || service == 6u) {
                    const int result = recvx_room_actor_graph_player_motion_sample(r->room,
                        r->player_actor, r->player_pose, r->player_work_count,
                        r->error, sizeof(r->error));
                    if (result) return result == RECVX_ROOM_REQUIRED ? -2 : -1;
                }
                if (service == 3u || service == 5u || service == 7u) {
                    const int result = event_player_model_service(r);
                    if (result) return result;
                }
                if (service == 6u || service == 7u) {
                    snprintf(r->error, sizeof(r->error), "player Common%u link service%u required after source prefix", p[1], service);
                    return -2;
                }
            } else if (service >= 2u && service <= 7u) {
                /* Do not replace a motion-only/model-only/link-only service
                 * with the combined transaction or evaluate it twice. */
                snprintf(r->error, sizeof(r->error), "player Common%u isolated service%u required", p[1], service);
                return -2;
            }
            return 1; /* Source service1 and switch default have no service. */
        }
        if (task->work_kind == 0u && (p[1] == 23u || p[1] == 41u || p[1] == 46u)) {
            if (!fits(r, r->pc, 4u)) return -1;
            const unsigned value = p[1] == 23u ? p[2] : read16(p + 2);
            /* Common23 consumes its bytes before work; 41/46 advance the
             * trailing halfword only after their flag write. */
            r->pc += p[1] == 23u ? 4u : 2u;
            if (p[1] == 23u && value > 3u) return 1;
            uint32_t *flags = event_player_work_flags(r);
            if (!flags) return -2;
            const uint32_t mask = p[1] == 41u ? 0x40000u : p[1] == 46u ? 0x20u :
                value < 2u ? 0x118u : 0x18u;
            const int set = p[1] == 23u ? (value & 1u) != 0u : value != 0u;
            if (set) *flags |= mask;
            else *flags &= ~mask;
            const int published = event_player_work_flags_publish(r, *flags);
            if (published) return published;
            if (p[1] != 23u) r->pc += 2u;
            return 1;
        }
        if (p[1] == 51u) {
            if (!fits(r, r->pc, 6u)) return -1;
            r->pc += 6u; /* Source consumes record/node/saved-position before reads. */
            const unsigned char *cursor = p + 1;
            EquipmentAngleSelection selection = {r, task};
            const int result = source_EquipmentCommon51(&cursor, task->position_points,
                event_equipment_path51, &selection);
            return result ? result : cursor == p + 6 ? 1 : -1;
        }
        if (task->work_kind == 0u && r->room && r->room->actor_graph_owner &&
            (p[1] == 2u || p[1] == 3u || p[1] == 4u || p[1] == 7u || p[1] == 10u || p[1] == 11u)) {
            if (!r->player_actor || !r->player_state) return -2;
            int entered = 0;
            const int result = event_hand_root_control(r, task, p, &entered, 0);
            const int published = entered ? recvx_room_actor_graph_player_root_publish(r->room,
                r->player_actor, r->player_state) : RECVX_ROOM_OK;
            if (result < 0) return result;
            return published ? (published == RECVX_ROOM_REQUIRED ? -2 : -1) : result;
        }
        if (task->work_kind <= 1u && r->room && r->room->actor_graph_owner &&
            (p[1] == 14u || p[1] == 21u || p[1] == 132u ||
             p[1] == 140u || p[1] == 141u)) {
            const unsigned width = p[1] == 140u ? 8u : p[1] < 22u ? 4u : 6u;
            if (!fits(r, r->pc, width)) return -1;
            const uint32_t opcode_pc = r->pc;
            r->pc += p[1] < 22u ? 2u : 1u;
            const int result = recvx_room_actor_graph_common_control(r->room,
                task->work_kind, task->work_index, r->player_actor, task, p, width,
                r->error, sizeof(r->error));
            if (result) return result == RECVX_ROOM_REQUIRED ? -2 : -1;
            r->pc = opcode_pc + width;
            return 1;
        }
        if (task->work_kind == 2u && event_bound_motion(r, task->work_index) &&
            (p[1] == 14u || p[1] == 21u || p[1] == 132u ||
             p[1] == 140u || p[1] == 141u)) {
            const unsigned width = p[1] == 140u ? 8u : p[1] < 22u ? 4u : 6u;
            if (!fits(r, r->pc, width)) return -1;
            const uint32_t opcode_pc = r->pc;
            /* 14/21 read selector/value before ct; control cases write modes
             * before consuming their selector. No room-table borrow here. */
            r->pc += p[1] < 22u ? 2u : 1u;
            RecvxRoomActorState *motion = NULL;
            uint8_t *mode0 = NULL;
            if (!r->object_motion_fields) return -2;
            const int result = r->object_motion_fields(r->object_transform_context,
                task->work_index, &motion, &mode0);
            if (result) return result;
            if (!motion || (p[1] >= 132u && !mode0)) return -2;
            const unsigned char *cursor = p + 1;
            switch (p[1]) {
            case 14: source_EquipmentControlCommon14(&cursor, motion); break;
            case 21: source_EquipmentControlCommon21(&cursor, motion); break;
            case 132: source_EquipmentControlCommon132(&cursor, motion, mode0); break;
            case 140: source_EquipmentControlCommon140(&cursor, motion, mode0, task); break;
            case 141: source_EquipmentControlCommon141(&cursor, motion, mode0); break;
            }
            r->pc = opcode_pc + (uint32_t)(cursor - p);
            return cursor == p + width ? 1 : -1;
        }
        if (p[1] == 5u || p[1] == 6u || p[1] == 12u || p[1] == 13u ||
            p[1] == 26u || p[1] == 27u) {
            const unsigned width=p[1]==26u?10u:p[1]==27u?8u:6u;
            if (!fits(r,r->pc,width) || ((p[1]==26u || p[1]==27u) && p[2]>=4u)) return -1;
            /* These cases only write the selected BH_SCEWORK. Do not borrow
             * the selected work or require its room-table allocation. */
            const unsigned char *cursor=p+1;
            switch (p[1]) {
            case 5: source_EquipmentTaskCommon5(&cursor,task); break;
            case 6: source_EquipmentTaskCommon6(&cursor,task); break;
            case 12: source_EquipmentTaskCommon12(&cursor,task); break;
            case 13: source_EquipmentTaskCommon13(&cursor,task); break;
            case 26: source_EquipmentTaskCommon26(&cursor,task); break;
            case 27: source_EquipmentTaskCommon27(&cursor,task); break;
            }
            r->pc+=(uint32_t)(cursor-p);
            return cursor==p+width?1:-1;
        }
        if (p[1] == 44u ||
            (task->work_kind == 2u && event_bound_transform(r, task->work_index) &&
             (p[1] == 28u || p[1] == 29u || p[1] == 30u || p[1] == 31u ||
              p[1] == 32u || p[1] == 33u || p[1] == 43u || p[1] == 45u)))
            return event_equipment_interpolation(r, task, p);
        if (task->work_kind <= 1u && r->room && r->room->actor_graph_owner &&
            (p[1] == 8u || p[1] == 9u || p[1] == 17u || p[1] == 18u ||
             p[1] == 19u || p[1] == 22u || p[1] == 36u)) {
            if (p[1] == 22u && !fits(r, r->pc, 3u)) return -1;
            const unsigned width = p[1] == 8u ? 8u : p[1] == 9u ? 6u :
                p[1] == 22u && p[2] < 3u ? 6u : p[1] == 36u ? 2u : 3u;
            if (!fits(r, r->pc, width)) return -1;
            ++r->pc; /* Original Common opcode precedes the node dereference. */
            size_t consumed = 1u;
            const int result = task->work_kind == 0u ?
                recvx_room_actor_graph_player_node_write(r->room, task, r->player_pose,
                    r->player_work_count, p, width, &consumed, r->error, sizeof(r->error)) :
                recvx_room_actor_graph_node_write(r->room, task->work_index,
                    task, p, width, &consumed, r->error, sizeof(r->error));
            r->pc += (uint32_t)(consumed - 1u);
            if (result) return result == RECVX_ROOM_REQUIRED ? -2 : -1;
            return 1;
        }
        if (task->work_kind == 0u && r->room && r->room->actor_graph_owner &&
            (p[1] == 38u || p[1] == 48u || p[1] == 49u)) {
            const unsigned width = p[1] == 38u ? 10u : 4u;
            if (!fits(r, r->pc, width) || (p[1] != 38u && p[2] >= 4u)) return -1;
            r->pc += 4u; /* Authored operands precede the root/node read. */
            size_t consumed = 4u;
            const int result = recvx_room_actor_graph_player_node_access(r->room, task,
                r->player_pose, r->player_work_count, p, width, &consumed,
                r->error, sizeof(r->error));
            r->pc += (uint32_t)(consumed - 4u);
            return result ? (result == RECVX_ROOM_REQUIRED ? -2 : -1) : 1;
        }
        if (task->work_kind == 1u && r->room && r->room->actor_graph_owner &&
            (p[1] == 48u || p[1] == 49u)) {
            if (!fits(r, r->pc, 4u) || p[2] >= 4u) return -1;
            r->pc += 4u; /* Source operands precede root/node reads. */
            const int result = recvx_room_actor_graph_node_read(r->room, task->work_index,
                task, p, 4u, r->error, sizeof(r->error));
            return result ? (result == RECVX_ROOM_REQUIRED ? -2 : -1) : 1;
        }
        /* Common30-33 consume opcode/selector/padding before any work borrow.
         * Keep truncated input and the existing zero-denominator preflight out. */
        if (p[1] >= 30u && p[1] <= 33u) {
            if (!fits(r, r->pc, 3u) || !task->loop_count3) return -1;
            r->pc += 3u;
        }
        /* bhCommonCtr consumes the opcode, then Common47 consumes its selector
         * before any selected-work or model service access. */
        const uint32_t model_opcode_pc = r->pc;
        if (p[1] == 47u) r->pc += 2u;
        RecvxRoomEntityState *state = NULL;
        RecvxRoomActorState *actor = NULL;
        RecvxEffectInstance *effect = NULL;
        if (r->room) {
            if (task->work_kind == 0) {
                state = r->player_state;
            } else if (task->work_kind == 1) {
                if (task->work_index >= r->room->enemy_pool_count ||
                    task->work_index >= RECVX_ROOM_RUNTIME_MAX_ENEMIES) return -1;
                state = &r->room->enemy_state[task->work_index];
                actor = &r->room->actor_state[task->work_index];
                if (actor->pool_slot != task->work_index) {
                    if (r->pc == 0x9d2u && task->work_index == 3u)
                        fprintf(stderr, "Event RM0020 actor binding mismatch: task=%d work=%u actor_pool=%u actor_id=%u state_flags=0x%x\n",
                            r->task, task->work_index, actor->pool_slot, actor->id, state->flags);
                    return -2;
                }
            } else if (task->work_kind == 2) {
                if (!event_equipment_common_owned(r, task, p[1])) {
                    if (task->work_index >= r->room->object_count) return -1;
                    state = &r->room->object_state[task->work_index];
                }
            } else if (task->work_kind == 3) {
                if (task->work_index >= r->room->item_count) return -1;
                state = &r->room->item_state[task->work_index];
            } else if (task->work_kind == 4) {
                if (!r->effects || task->work_index >= r->room->effect_count) return -1;
                const int32_t slot = r->room->effects[task->work_index].slot;
                if (slot < 0 || slot >= RECVX_EFFECT_INSTANCE_CAPACITY) return -1;
                effect = &r->effects->instances[slot];
            }
        }
        if (p[1] == 0x0d && r->room && task->work_kind == 1 &&
            task->work_index == 3 && r->pc == 0x9d2u) {
            fprintf(stderr, "Event RM0020 Common13 dispatch: task=%d kind=%u work=%u actor=%p state=%p effect=%p fits6=%u\n",
                r->task, task->work_kind, task->work_index, (void *)actor,
                (void *)state, (void *)effect, fits(r, r->pc, 6) ? 1u : 0u);
        }
        if (task->work_kind == 2u && event_bound_transform(r, task->work_index) &&
            (p[1] == 2u || p[1] == 3u || p[1] == 4u || p[1] == 7u ||
             p[1] == 10u || p[1] == 11u || p[1] == 50u))
            return event_hand_root_control(r, task, p, NULL, 0);
        if (task->work_kind == 2u && event_bound_motion(r, task->work_index) &&
            (p[1] == 24u || p[1] == 34u || p[1] == 25u || p[1] == 35u))
            return event_hand_motion_control(r, task, p);
        switch (p[1]) {
        case 19: /* Source selected-node position then angle deltas. */
        case 22: { /* Source selected-node axis write; unknown axis keeps cursor. */
            if (task->work_kind != 2u || !event_bound_transform(r, task->work_index)) return -2;
            if (!fits(r, r->pc, 3u)) return -1;
            ++r->pc; /* Opcode precedes the original mdl borrow. */
            RecvxRoomObjectPose *pose = NULL; uint32_t count = 0;
            const int selected = event_selected_pose(r, task, &pose, &count);
            if (selected) return selected;
            if (task->model_cno >= count) return -1;
            if (p[1] == 22u && p[2] < 3u && !fits(r, r->pc, 5u)) return -1;
            const unsigned char *cursor = p + 1;
            const int source = p[1] == 19u ?
                source_EquipmentCommon19(&cursor, task, &pose[task->model_cno]) :
                source_EquipmentCommon22(&cursor, task, &pose[task->model_cno]);
            r->pc += (uint32_t)(cursor - (p + 1));
            return source ? source : 1;
        }
        case 15:
        case 16: { /* Root/world restore followed by authored node1 angles. */
            if(!fits(r,r->pc,6))return -1;
            const unsigned char signs[3]={task->bax,task->bay,task->baz};
            if (task->work_kind == 2u && event_bound_transform(r, task->work_index) && p[1] == 15u) {
                RecvxEventObjectRoot root;
                /* bhCommonCtr consumed opcode, then Common15 selector. */
                r->pc += 2u;
                const int resolved = event_hand_root(r, task->work_index, &root);
                if (resolved) return resolved;
                RecvxRoomObjectPose *pose = NULL; uint32_t count = 0;
                for (unsigned axis = 0; axis < 3u; ++axis) {
                    const int value = signs[axis] ? -(int)p[2u + axis] : (int)p[2u + axis];
                    root.angles[axis] = (int32_t)(value * 182.04445f);
                    root.previous_angles[axis] = root.angles[axis];
                    if (!axis) {
                        const int selected = event_selected_pose(r, task, &pose, &count);
                        if (selected) return selected; /* Preserve root X/backup prefix. */
                    }
                    pose[0].angles[axis] = root.angles[axis];
                    r->pc += axis == 2u ? 2u : 1u;
                }
                return 1;
            }
            if (r->room && r->room->actor_graph_owner && task->work_kind == 1u) {
                r->pc += 2u;
                size_t consumed = 2u;
                const int result = recvx_room_actor_graph_enemy_angles(r->room, task->work_index,
                    signs, p, 6u, &consumed, r->error, sizeof(r->error));
                r->pc += (uint32_t)(consumed - 2u);
                return result ? (result == RECVX_ROOM_REQUIRED ? -2 : -1) : 1;
            }
            if(r->room && r->room->actor_graph_owner && task->work_kind<=1u) {
                r->pc += 2u;
                size_t consumed = 2u;
                const int result=recvx_room_actor_graph_common_angles_reached(r->room,task->work_kind,
                    task->work_index,r->player_actor,r->player_state,r->player_pose,
                    r->player_work_count,signs,p,&consumed,r->error,sizeof(r->error));
                r->pc += (uint32_t)(consumed - 2u);
                return result ? (result==RECVX_ROOM_REQUIRED?-2:-1) : 1;
            } else {
                if(task->work_kind==2 && !event_bound_transform(r,task->work_index) &&
                    r->room && r->room->actor_graph_owner &&
                    r->room->objects[task->work_index].id==52u)return -2;
                const int hand = task->work_kind == 2u && event_bound_transform(r,task->work_index);
                if (hand) r->pc += 2u; /* Common16 selector precedes mlwP access. */
                RecvxRoomObjectPose *pose=NULL;uint32_t count=0;
                RecvxRoomActorState *motion=actor;
                if(task->work_kind==0) {
                    pose=r->player_pose;count=r->player_work_count;motion=r->player_actor;
                } else {
                    const int selected=event_selected_pose(r,task,&pose,&count);
                    if(selected)return selected;
                    if(task->work_kind==2 && r->room->object_motion_state &&
                        task->work_index<r->room->object_motion_capacity)
                        motion=&r->room->object_motion_state[task->work_index];
                    if(task->work_kind==3)motion=&r->room->item_motion_state[task->work_index];
                }
                const unsigned node=p[1]==15u?0u:1u;
                if(!pose || !count)return -2;
                if(node>=count)return -1;
                if(p[1]==15u && (!state || !motion))return -2;
                const unsigned char *cursor=p+1;
                if(p[1]==15u) {
                    int *angles[3]={&state->angles[0],&state->angles[1],&state->angles[2]};
                    int *previous[3]={&motion->previous_angles[0],&motion->previous_angles[1],&motion->previous_angles[2]};
                    source_Common15(&cursor,angles,previous,signs,pose[node].angles);
                } else source_Common16(&cursor,pose[node].angles);
                if(cursor!=p+6)return -1;
                if (hand) { r->pc += 4u; return 1; }
            }
            fprintf(stderr,"Event Common%u source: pc=0x%x task=%d kind=%u work=%u node=%u no_calc=1\n",
                p[1],r->pc,r->task,task->work_kind,task->work_index,p[1]==15u?0u:1u);
            bytes=6;break;
        }
        case 38: { /* Explicit mlwP node-local position, independent of model_cno. */
            if(!fits(r,r->pc,10))return -1;
            if(task->work_kind==1) {
                r->pc += 4u; /* Selector/node/sign prefix precedes geometry. */
                size_t consumed = 4u;
                const int result=recvx_room_actor_graph_common38(r->room,task->work_index,
                    p,10,&consumed,r->error,sizeof(r->error));
                r->pc += (uint32_t)(consumed - 4u);
                return result ? (result==RECVX_ROOM_REQUIRED?-2:-1) : 1;
            } else {
                /* Source object52 is graph-owned, not a native object pose. */
                if(task->work_kind==2 && !event_bound_transform(r,task->work_index) &&
                    r->room && r->room->actor_graph_owner &&
                    r->room->objects[task->work_index].id==52u)return -2;
                const int hand = task->work_kind == 2u && event_bound_transform(r,task->work_index);
                if (hand) r->pc += 4u; /* Explicit node/sign operands precede node read. */
                RecvxRoomObjectPose *pose=NULL;uint32_t count=0;
                const int selected=event_selected_pose(r,task,&pose,&count);
                if(selected)return selected;
                if(p[2]>=count)return -1;
                const unsigned char *cursor=p+1;
                source_Common38(&cursor,pose[p[2]].position);
                if(cursor!=p+10)return -1;
                if (hand) { r->pc += 6u; return 1; }
            }
            fprintf(stderr,"Event Common38 source: pc=0x%x task=%d kind=%u work=%u node=%u signs=0x%02x owner=model-local no_calc=1\n",
                r->pc,r->task,task->work_kind,task->work_index,p[2],p[3]);
            bytes=10;break;
        }
        case 50: { /* Source low-byte type write; no model/control evaluation. */
            if (!fits(r,r->pc,4)) return -1;
            uint16_t *type = NULL;
            if ((task->work_kind == 0 && r->room && r->room->actor_graph_owner) ||
                task->work_kind == 1 ||
                (task->work_kind == 2 && r->room && r->room->actor_graph_owner &&
                    (task->work_index >= 4u || r->room->objects[task->work_index].id == 52u)) ||
                (task->work_kind == 4 && effect &&
                    (effect->native_owner == RECVX_EFFECT_NATIVE_OWNER_ACTOR ||
                     effect->native_owner == RECVX_EFFECT_NATIVE_OWNER_SOURCE_FIRE))) {
                const int result = recvx_room_actor_graph_event_type(r->room,
                    task->work_kind,task->work_index,r->player_actor,r->effects,p,4,r->error,sizeof(r->error));
                if(result) return result == RECVX_ROOM_REQUIRED ? -2 : -1;
                bytes=4;break;
            }
            if (task->work_kind == 0) {
                /* Standalone caller without a source graph uses its existing
                 * player work; attached callers select ownership above. */
                if (r->player_actor) type=&r->player_actor->type;
            } else if (task->work_kind == 2 && r->room) {
                if (r->room->object_motion_state && task->work_index < r->room->object_motion_capacity)
                    type=&r->room->object_motion_state[task->work_index].type;
            } else if (task->work_kind == 3 && r->room) {
                type=&r->room->item_motion_state[task->work_index].type;
            } else if (task->work_kind == 4 && effect) type=&effect->type;
            if (!type) return -2;
            const unsigned char *cursor=p+1;
            source_Common50(&cursor,type);
            bytes=(unsigned)(cursor-p);
            break;
        }
        case 28: /* Two-endpoint position and angle interpolation. */
        case 29: { /* Four-control-point position spline, then angle spline. */
            if (!fits(r, r->pc, 3)) return -1;
            const int source_player = task->work_kind == 0u && r->room && r->room->actor_graph_owner;
            if (!state || (task->work_kind < 1u && !source_player) || task->work_kind > 3u) return -2;
            if (!task->loop_count3) return -1;
            RecvxRoomObjectPose *pose = NULL;
            uint32_t pose_count = 0;
            const int hand = task->work_kind == 2u && event_bound_transform(r,task->work_index);
            if (hand) r->pc += 3u;
            /* Enemy writes go directly to the generation-checked BH_PWORK.
             * The source uses work->mdl, not the active mlwP selector. */
            if (task->model_cno && task->work_kind != 1u && !hand && !source_player) {
                const int selected = event_selected_pose(r, task, &pose, &pose_count);
                if (selected) return selected;
                if (task->model_cno >= pose_count) return -1;
            }
            const float fraction = 1.0f / (float)task->loop_count3 * (float)task->loop_count2;
            const float squared = fraction * fraction, cubed = squared * fraction;
            const float w0 = -0.5f * fraction + squared - 0.5f * cubed;
            const float w1 = 1.0f - 2.5f * squared + 1.5f * cubed;
            const float w2 = 0.5f * fraction + 2.0f * squared - 1.5f * cubed;
            const float w3 = -0.5f * squared + 0.5f * cubed;
            float position[3];
            if (p[1] == 29u)
                recvx_source_event_spline(task->position_points,
                    task->loop_count2, task->loop_count3, position);
            for (unsigned axis = 0; axis < 3; ++axis) {
                /* Original endpoint order is point1 -> point0; no clamp. */
                const float p0 = task->position_points[0][axis], p1 = task->position_points[1][axis];
                if (p[1] == 28u)
                    position[axis] = p[2] ? p1 + (p0 - p1) * fraction :
                        p1 * w0 + p1 * w1 + p0 * w2 + p0 * w3;
                if (!hand && !isfinite(position[axis])) return -1;
            }
            if (hand && task->model_cno) {
                const int selected = event_selected_pose(r, task, &pose, &pose_count);
                if (selected) return selected;
                if (task->model_cno >= pose_count) return -1;
            }
            if (task->work_kind == 1u) {
                const int result = recvx_room_actor_graph_interpolate(r->room,
                    task->work_index, task->model_cno, position, 0,
                    r->error, sizeof(r->error));
                if (result) return result == RECVX_ROOM_REQUIRED ? -2 : -1;
            } else if (source_player) {
                const int result = recvx_room_actor_graph_player_interpolate(r->room,
                    r->player_state, r->player_pose, r->player_work_count,
                    task->model_cno, position, 0, r->error, sizeof(r->error));
                if (result) return result == RECVX_ROOM_REQUIRED ? -2 : -1;
            } else if (task->model_cno) {
                for (unsigned axis = 0; axis < 3u; ++axis) {
                    if (hand && !isfinite(position[axis])) return -1;
                    pose[task->model_cno].position[axis] = position[axis];
                }
            } else if (task->work_kind == 2u && event_bound_transform(r, task->work_index)) {
                RecvxEventObjectRoot root;
                const int resolved = event_hand_root(r, task->work_index, &root);
                if (resolved) return resolved;
                for (unsigned axis = 0; axis < 3u; ++axis) {
                    if (!isfinite(position[axis])) return -1;
                    root.position[axis] = position[axis];
                }
            } else memcpy(state->position, position, sizeof(position));
            /* Source commits position before sampling/converting angles.
             * A later refusal must retain that authoritative prefix. */
            float spline_angles[3];
            if (p[1] == 29u)
                recvx_source_event_spline(task->angle_points,
                    task->loop_count2, task->loop_count3, spline_angles);
            for (unsigned axis = 0; axis < 3; ++axis) {
                const float a0 = task->angle_points[0][axis], a1 = task->angle_points[1][axis];
                const float value = (p[1] == 29u ? spline_angles[axis] :
                    p[2] ? a1 + (a0 - a1) * fraction :
                    a1 * w0 + a1 * w1 + a0 * w2 + a0 * w3) * 182.04445f;
                if (!isfinite(value) || (double)value < -2147483648.0 ||
                    (double)value >= 2147483648.0) return -1;
                if (task->work_kind == 1u) {
                    const int result = recvx_room_actor_graph_interpolate_angle_axis(r->room,
                        task->work_index, task->model_cno, axis, value,
                        r->error, sizeof(r->error));
                    if (result) return result == RECVX_ROOM_REQUIRED ? -2 : -1;
                } else if (source_player) {
                    const int result = recvx_room_actor_graph_player_interpolate_angle_axis(r->room,
                        r->player_state, r->player_pose, r->player_work_count,
                        task->model_cno, axis, value, r->error, sizeof(r->error));
                    if (result) return result == RECVX_ROOM_REQUIRED ? -2 : -1;
                } else {
                    int32_t *angle_target = task->model_cno ? pose[task->model_cno].angles : state->angles;
                    if (!task->model_cno && task->work_kind == 2u && event_bound_transform(r, task->work_index)) {
                        RecvxEventObjectRoot root;
                        const int resolved = event_hand_root(r, task->work_index, &root);
                        if (resolved) return resolved;
                        angle_target = root.angles;
                    }
                    angle_target[axis] = (int32_t)value;
                }
            }
            if (task->loop_count2 == task->loop_count3)
                fprintf(stderr, "Event Common%u interpolation: pc=0x%x task=%d kind=%u work=%u node=%u "
                    "count=%d/%d owner=%s model=retained\n", p[1], r->pc, r->task,
                    task->work_kind, task->work_index, task->model_cno,
                    task->loop_count2, task->loop_count3,
                    task->work_kind == 1u ? "BH_PWORK" : "room-entity");
            /* The authored Common47/later source controller owns matrices. */
            if (hand)
                return 1; /* Hand entry already consumed opcode/selector/operand. */
            bytes = 3;
            break;
        }
        case 25: { /* Common25 player control0 or enemy source transaction. */
            if (!fits(r, r->pc, 8)) return -1;
            if (task->work_kind == 1 && actor && state && r->room && p[3] == 1 && p[6] <= 7) {
                RecvxRoomActorSourceIdentity identity = {0};
                RecvxActorGraphRoomOwner *owner = r->room->actor_graph_owner;
                RecvxRoomActorState source_parent = {0}, source_child = {0};
                char source_error[160] = {0};
                for (unsigned record = 0; record < r->room->enemy_count; ++record) {
                    if (r->room->enemy_pool_slot[record] != task->work_index) continue;
                    if (!r->room->actor_source_valid[record]) return -2;
                    identity = r->room->actor_source_identity[record];
                    break;
                }
                if (!owner || !identity.room_generation) return -2;
                size_t consumed = 1u;
                const int source_result = recvx_room_actor_graph_common(r->room, owner,
                    identity, p, 8u, task->motion_mode, task->interpolation_rate,
                    &source_parent, &source_child,
                    &consumed, source_error, sizeof(source_error));
                if (source_result) {
                    snprintf(r->error, sizeof(r->error),
                        "actor graph Common25: %.100s at EVT+0x%x",
                        source_error[0] ? source_error : "source transaction required", r->pc);
                    r->pc += (uint32_t)consumed;
                    return source_result == RECVX_ROOM_REQUIRED ? -2 : -1;
                }
                *actor = source_parent;
                fprintf(stderr, "Event enemy Common25 committed: pc=0x%x pool=%u motion=%u frame=%d service=%u bank=enemy source=atomic\n",
                    r->pc, task->work_index, actor->motion_number, actor->frame, p[6]);
                bytes = 8;
                break;
            }
            snprintf(r->error, sizeof(r->error),
                "Common25 owner/control required at EVT+0x%x kind=%u control=%u service=%u",
                r->pc, task->work_kind, p[3], p[6]);
            return -2;
        }
        case 49: { /* Root prefix then optional model-node angle snapshot. */
            if (!fits(r, r->pc, 4u) || p[2] >= 4u) return -1;
            if (task->work_kind != 2u || !event_bound_transform(r, task->work_index)) return -2;
            r->pc += 4u; /* Source operands precede all work reads. */
            RecvxEventObjectRoot root;
            const int result = event_hand_root(r, task->work_index, &root);
            if (result) return result;
            const unsigned char *cursor = p + 1;
            EquipmentAngleSelection selection = {r, task};
            const int source = source_EquipmentCommon49(&cursor, root.angles,
                task->model_cno, task->angle_points, event_equipment_angle_node, &selection);
            if (source) return source;
            return cursor == p + 4 ? 1 : -1;
        }
        case 48: { /* Common_controll: snapshot current root/node position into ips. */
            if(!fits(r,r->pc,4) || p[2]>=4u)return -1;
            const float *position=NULL;
            const int hand = task->work_kind == 2u && event_bound_transform(r, task->work_index);
            if (hand) r->pc += 4u; /* Source consumes selector/index/padding before the read. */
            if(task->model_cno==0 && hand) {
                RecvxEventObjectRoot root;
                const int resolved = event_hand_root(r, task->work_index, &root);
                if (resolved) return resolved;
                position = root.position;
            } else if(task->model_cno==0) {
                if(state)position=state->position;else if(effect)position=effect->position;
                if(!position)return -2;
            } else {
                RecvxRoomObjectPose *pose=NULL;uint32_t count=0;
                const int result=event_selected_pose(r,task,&pose,&count);
                if(result)return result;
                if(task->model_cno>=count)return -1;
                position=pose[task->model_cno].position;
            }
            for(unsigned axis=0;axis<3;++axis)task->position_points[p[2]][axis]=position[axis];
            if (hand) return 1;
            bytes=4;break;
        }
        case 42: { /* Common_controll: O_WORK bit2 masks motion sampling. */
            if (!fits(r,r->pc,4)) return -1;
            if (task->work_kind == 0u && r->room && r->room->actor_graph_owner) {
                ++r->pc;
                size_t consumed = 1u;
                const int result = recvx_room_actor_graph_player_work_mask(r->room,
                    p, 4u, &consumed, r->error, sizeof(r->error));
                r->pc += (uint32_t)(consumed - 1u);
                return result ? (result == RECVX_ROOM_REQUIRED ? -2 : -1) : 1;
            }
            if (task->work_kind == 2u && event_bound_model(r, task->work_index)) {
                ++r->pc;
                RecvxRoomObjectWork *work = NULL;
                uint32_t count = 0;
                if (!r->object_mutable_work) return -2;
                const int result = r->object_mutable_work(r->object_transform_context,
                    task->work_index, &work, &count);
                if (result) return result;
                r->pc += 3u;
                if (!work || !count || count > 256u) return -2;
                if (p[3] >= count) return -1;
                const unsigned char *cursor = p + 1;
                source_Common42(&cursor, &work[p[3]].flags);
                return cursor == p + 4 ? 1 : -1;
            }
            if (task->work_kind == 1u && r->room && r->room->actor_graph_owner) {
                ++r->pc;
                size_t consumed = 1u;
                const int result = recvx_room_actor_graph_work_mask(r->room, task->work_index,
                    p, 4u, &consumed, r->error, sizeof(r->error));
                r->pc += (uint32_t)(consumed - 1u);
                return result ? (result == RECVX_ROOM_REQUIRED ? -2 : -1) : 1;
            }
            RecvxRoomObjectWork *work = NULL; uint32_t count = 0;
            if (task->work_kind == 0) {
                if (!r->room || r->player_work != r->room->player_model_work ||
                    r->player_work_count != r->room->player_model_work_count) return -2;
                work = r->room->player_model_work; count = r->room->player_model_work_count;
            } else if (task->work_kind == 2 || task->work_kind == 3) {
                if (!r->room || (task->work_kind == 2 && r->room->objects[task->work_index].id == 52u)) return -2;
                const RecvxRoomEntityView *entity = task->work_kind == 2 ?
                    &r->room->objects[task->work_index] : &r->room->items[task->work_index];
                work = entity->object_work; count = entity->model_object_count;
            } else return -2; /* Graph enemy/procedural owners require a separate model selection. */
            if (!work || !count || count > 256u) return -2;
            if (p[3] >= count) return -1;
            const unsigned char *cursor = p+1;
            source_Common42(&cursor,&work[p[3]].flags);
            if (cursor != p+4) return -1;
            bytes=4;break;
        }
        case 41: { /* Common_controll case41: work flg, not stflg/flg2. */
            if (!fits(r, r->pc, 4)) return -1;
            const int equipment = task->work_kind == 2u && task->work_index < 3u && r->object_scalar_field;
            if (!state && !effect && !equipment) return -2;
            uint32_t *flags = state ? &state->flags : effect ? &effect->flags : NULL;
            if (task->work_kind == 2u) {
                const int result = event_object_scalar(r, task->work_index, RECVX_EVENT_OBJECT_FLAGS, &flags);
                if (result) return result;
            }
            const uint32_t before = *flags;
            const uint32_t after = read16(p+2) ? before | 0x40000u : before & ~0x40000u;
            *flags = after;
            fprintf(stderr, "Event common work flag: pc=0x%x selector=41 kind=%u work=%u value=%u flags=0x%x->0x%x\n",
                    r->pc, task->work_kind, task->work_index, read16(p+2), before, after);
            bytes = 4;
            break;
        }
        case 46: { /* Common_controll case46: toggle work flg bit 0x20. */
            if (!fits(r, r->pc, 4)) return -1;
            const int equipment = task->work_kind == 2u && task->work_index < 3u && r->object_scalar_field;
            if (!state && !effect && !equipment) return -2;
            uint32_t *flags = state ? &state->flags : effect ? &effect->flags : NULL;
            if (task->work_kind == 2u) {
                const int result = event_object_scalar(r, task->work_index, RECVX_EVENT_OBJECT_FLAGS, &flags);
                if (result) return result;
            }
            const uint32_t before = *flags;
            if (read16(p + 2) == 0)
                *flags &= ~0x20u;
            else
                *flags |= 0x20u;
            fprintf(stderr, "Event common work flag: pc=0x%x selector=46 kind=%u work=%u "
                "value=%u flags=0x%x->0x%x\n", r->pc, task->work_kind,
                task->work_index, read16(p + 2), before, *flags);
            bytes = 4;
            break;
        }
        case 36: { /* Clear mlwP->objP root local position; no matrix evaluation. */
            if (task->work_kind == 2u && event_bound_transform(r, task->work_index)) {
                RecvxRoomObjectPose *pose = NULL; uint32_t count = 0;
                r->pc += 1u; /* bhCommonCtr opcode consumed; selector follows writes. */
                const int selected = event_selected_pose(r, task, &pose, &count);
                if (selected) return selected;
                memset(pose[0].position, 0, sizeof(pose[0].position));
                r->pc += 1u;
                return 1;
            }
            if (task->work_kind == 3) {
                if (!r->room || !state || !(state->flags & 1u)) return -2;
                if (task->work_index >= r->room->item_count ||
                    task->work_index >= RECVX_ROOM_RUNTIME_MAX_ITEMS) return -1;
                RecvxRoomEntityView *item = &r->room->items[task->work_index];
                if (task->model_cno != 0 || !item->pose || !item->model_object_count)
                    return -2;
                if (item->model_object_count > 256u) return -1;
                memset(item->pose[0].position, 0, sizeof(item->pose[0].position));
                bytes = 2;
                break;
            }
            if (!actor || !r->room || !(state->flags & 1u)) return -2;
            if (r->room->enemy_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES) return -1;
            unsigned record = UINT32_MAX;
            for (unsigned i = 0; i < r->room->enemy_count; ++i) {
                if (r->room->enemy_pool_slot[i] != task->work_index) continue;
                if (record != UINT32_MAX) return -1;
                record = i;
            }
            if (record == UINT32_MAX) return -2;
            RecvxRoomEnemyContainer *container = &r->room->enemy_models[record];
            if (container->model_count > RECVX_ROOM_ENEMY_MAX_MODELS) return -1;
            if (actor->model_number >= container->model_count) return -2;
            RecvxRoomEnemyModel *model = &container->models[actor->model_number];
            RecvxRoomObjectPose *root = model->pose;
            unsigned count = model->object_count;
            if (model->face_hierarchy) {
                /* _fmSetObjP copies the expanded hierarchy in preorder.
                 * mlwP selects this active array, not the old disk pose. */
                root = RECVX_ROOM_FACE_POSE(model->face_hierarchy);
                count = model->face_hierarchy->count;
            }
            if (!root || !count) return -2;
            if (count > 256) return -1;
            memset(root[0].position, 0, sizeof(root[0].position));
            fprintf(stderr, "Event model root cleared: pc=0x%x pool=%u record=%u model=%u nodes=%u mask=%u\n",
                    r->pc, task->work_index, record, actor->model_number, count,
                    model->face_hierarchy != NULL);
            bytes = 2;
            break;
        }
        case 23: { /* Common_controll: work flag masks, opcode + three bytes. */
            if (!fits(r, r->pc, 4)) return -1;
            const int equipment = task->work_kind == 2u && task->work_index < 3u && r->object_scalar_field;
            if (!state && !effect && !equipment) return -2;
            uint32_t *flags = state ? &state->flags : effect ? &effect->flags : NULL;
            if (task->work_kind == 2u && p[2] <= 3u) {
                const int result = event_object_scalar(r, task->work_index, RECVX_EVENT_OBJECT_FLAGS, &flags);
                if (result) return result;
            }
            if (equipment && p[2] > 3u) { bytes = 4; break; }
            switch (p[2]) {
            case 0: *flags &= ~0x118u; break;
            case 1: *flags |= 0x118u; break;
            case 2: *flags &= ~0x18u; break;
            case 3: *flags |= 0x18u; break;
            default: break; /* Source accepts other values without mutation. */
            }
            fprintf(stderr, "Event common work flags: pc=0x%x kind=%u work=%u selector=%u flags=0x%08x\n",
                    r->pc, task->work_kind, task->work_index, p[2], *flags);
            bytes = 4;
            break;
        }
        case 47: { /* bhCalcModel only, opcode+selector. */
            if (task->work_kind == 2u && event_bound_model(r, task->work_index)) {
                if (!r->object_model) return -2;
                const int result = r->object_model(r->object_transform_context,
                    task->work_index, r->error, sizeof(r->error));
                return result ? (result == RECVX_ROOM_REQUIRED ? -2 : -1) : 1;
            }
            if (task->work_kind == 0 && r->room && r->room->actor_graph_owner) {
                const int result = event_player_model_service(r);
                return result ? result : 1;
            }
            if (task->work_kind == 0) {
                if (!r->player_model || !r->player_actor || !state) return -2;
                const int result = r->player_model(r->player_model_context, r->error, sizeof(r->error));
                if (result) return result == RECVX_ROOM_REQUIRED ? -2 : -1;
                fprintf(stderr, "Event player model recalculated: pc=0x%x selector=47 model=%u frame=%d position=%.4f,%.4f,%.4f motion=retained links=retained\n",
                    model_opcode_pc, r->player_actor->model_number, r->player_actor->frame,
                    state->matrix[12], state->matrix[13], state->matrix[14]);
                return 1;
            }
            if ((task->work_kind == 2 || task->work_kind == 3) && r->room && state) {
                const int result = recvx_room_calc_entity_model(r->room, task->work_index,
                    task->work_kind == 3, r->error, sizeof(r->error));
                if (result) return result == RECVX_ROOM_REQUIRED ? -2 : -1;
                fprintf(stderr, "Event room entity model calculated: pc=0x%x kind=%u index=%u "
                    "position=%.4f,%.4f,%.4f motion=retained links=retained\n", model_opcode_pc,
                    task->work_kind, task->work_index, state->matrix[12], state->matrix[13], state->matrix[14]);
                return 1;
            }
            if (effect && r->room) {
                const int32_t slot = r->room->effects[task->work_index].slot;
                const int result = recvx_room_calc_procedural_effect_model(r->room,
                    r->effects, (uint32_t)slot, r->error, sizeof(r->error));
                if (result) return result == RECVX_ROOM_REQUIRED ? -2 : -1;
                fprintf(stderr, "Event procedural effect model calculated: pc=0x%x record=%u "
                    "slot=%d id=%u position=%.4f,%.4f,%.4f tree_nodes=0 effect_tick=unexecuted\n",
                    model_opcode_pc, task->work_index, slot, effect->id,
                    effect->matrix[12], effect->matrix[13], effect->matrix[14]);
                return 1;
            }
            if (!actor || !r->room) {
                snprintf(r->error, sizeof(r->error),
                    "bhCalcModel owner required at EVT+0x%x kind=%u work=%u effect=%u",
                    model_opcode_pc, task->work_kind, task->work_index, effect ? effect->id : 0u);
                return -2;
            }
            char error[160] = {0};
            const int result = r->room->actor_graph_owner ?
                recvx_room_actor_graph_calc_model(r->room, task->work_index, error, sizeof(error)) :
                recvx_room_calc_enemy_model(r->room, task->work_index, error, sizeof(error));
            if (result) {
                snprintf(r->error, sizeof(r->error), "event model calculation: %.100s at EVT+0x%x", error, model_opcode_pc);
                return result == RECVX_ROOM_REQUIRED ? -2 : -1;
            }
            fprintf(stderr, "Event enemy model calculated: pc=0x%x pool=%u model=%u motion_frame=%d\n",
                    model_opcode_pc, task->work_index, actor->model_number, actor->frame);
            return 1;
        }
        case 34:
        case 24: { /* Room motion, followed by motion/model/link services. */
            if (r->pc == 0x192u && p[1] == 24u) {
                fprintf(stderr, "Event RM0020 Common24 dispatch: task=%d kind=%u work=%u actor_id=%u actor_pool=%u service=%u owner=%p graph_generation=%llu\n",
                    r->task, task->work_kind, task->work_index, actor ? actor->id : 0u,
                    actor ? actor->pool_slot : 0u, p[6], (void *)r->room->actor_graph_owner,
                    (unsigned long long)r->room->actor_graph_generation);
            }
            const unsigned width = p[1] == 34 ? 10u : 8u;
            if (!fits(r, r->pc, width)) return -1;
            int source_common = 0;
            if(p[1]==34 && task->work_kind==1) {
                if(!actor || !state || !r->room) return -2;
                RecvxRoomActorSourceIdentity identity={0};
                for(unsigned record=0;record<r->room->enemy_count;++record)
                    if(r->room->enemy_pool_slot[record]==task->work_index && r->room->actor_source_valid[record]) {
                        identity=r->room->actor_source_identity[record];break;
                    }
                RecvxRoomActorState parent={0},child={0};
                size_t consumed = 1u;
                const int result=recvx_room_actor_graph_common(r->room,r->room->actor_graph_owner,
                    identity,p,width,task->motion_mode,task->interpolation_rate,
                    &parent,&child,&consumed, r->error,sizeof(r->error));
                if(result) {
                    r->pc += (uint32_t)consumed;
                    return result==RECVX_ROOM_REQUIRED ? -2 : -1;
                }
                *actor=parent;
                fprintf(stderr,"Event Common34 source: pc=0x%x slot=%u frame=%d service=%u control=%u owner=BH_PWORK\n",
                    r->pc,task->work_index,actor->frame,p[6],p[3]);
                bytes=width;break;
            }
            /* Common24 controls0..3/services0..7 run once in the source owner.
             * Service0 already executes motion/model/links; return its derived
             * view here rather than entering a second host transaction. */
            if (p[1] == 24 && p[3] <= 3 && p[6] <= 7 &&
                actor && state && r->room && r->room->actor_graph_owner &&
                task->work_kind == 1 && task->work_index < r->room->enemy_pool_count) {
                RecvxRoomActorSourceIdentity identity = {0};
                RecvxActorGraphRoomOwner *owner = r->room->actor_graph_owner;
                RecvxRoomActorState source_parent = {0}, source_child = {0};
                char source_error[160] = {0};
                for (unsigned record = 0; record < r->room->enemy_count; ++record) {
                    if (r->room->enemy_pool_slot[record] != task->work_index) continue;
                    if (!r->room->actor_source_valid[record]) return -2;
                    identity = r->room->actor_source_identity[record];
                    break;
                }
                if (!owner || !identity.room_generation) return -2;
                size_t consumed = 1u;
                const int source_result = recvx_room_actor_graph_common(r->room, owner,
                    identity, p, width, task->motion_mode, task->interpolation_rate,
                    &source_parent, &source_child,
                    &consumed, source_error, sizeof(source_error));
                if (source_result) {
                    snprintf(r->error, sizeof(r->error),
                        "actor graph Common24 service%u: %.100s at EVT+0x%x",
                        p[6], source_error[0] ? source_error : "source transaction required", r->pc);
                    r->pc += (uint32_t)consumed;
                    return source_result == RECVX_ROOM_REQUIRED ? -2 : -1;
                }
                *actor = source_parent;
                fprintf(stderr,
                    "Event Common24 source: pc=0x%x slot=%u motion=%u frame=%d service=%u control=%u owner=BH_PWORK\n",
                    r->pc, task->work_index, actor->motion_number, actor->frame, p[6], p[3]);
                bytes = width;
                break;
            }
            /* Common24/34 control1/service1 writes the selected common O_WRK
             * motion prefix only. Object/item indices keep their own room-lifetime
             * storage; no motion sampling or model/link evaluation is requested. */
            if ((p[1] == 24 || p[1] == 34) && p[3] == 1 && p[6] == 1 &&
                task->work_kind == 1u && actor && actor->id != 1u && state && r->room) {
                RecvxEventRoomMotionState before = {0}, after;
                before.motion = actor->motion_number; before.motion_mode = actor->motion_mode;
                before.hokan_count = actor->interpolation_count; before.add = actor->motion_add;
                before.hokan_rate = actor->interpolation_rate; before.frame = actor->frame;
                before.counter1 = actor->counters[1]; before.counter2 = actor->counters[2];
                memcpy(before.mode, actor->mode, sizeof(before.mode));
                RecvxRoomActorState source_parent = {0}, source_child = {0};
                if (actor->id == 1u) {
                    RecvxRoomActorSourceIdentity identity = {0};
                    RecvxActorGraphRoomOwner *owner = r->room->actor_graph_owner;
                    char source_error[160] = {0};
                    for (unsigned record = 0; record < r->room->enemy_count; ++record) {
                        if (r->room->enemy_pool_slot[record] != task->work_index) continue;
                        if (!r->room->actor_source_valid[record]) return -2;
                        identity = r->room->actor_source_identity[record];
                        break;
                    }
                    if (!owner || !identity.room_generation) return -2;
                    size_t consumed = 1u;
                    const int source_result = recvx_room_actor_graph_common(r->room, owner,
                        identity, p, width, task->motion_mode, task->interpolation_rate,
                        &source_parent, &source_child,
                        &consumed, source_error, sizeof(source_error));
                    if (source_result) {
                        if (r->pc == 0x192u)
                            fprintf(stderr, "Event RM0020 Common24 source failure: result=%d reason=%s\n",
                                source_result, source_error[0] ? source_error : "empty");
                        snprintf(r->error, sizeof(r->error),
                            "actor graph Common24: %.100s at EVT+0x%x", source_error, r->pc);
                        r->pc += (uint32_t)consumed;
                        return source_result == RECVX_ROOM_REQUIRED ? -2 : -1;
                    }
                    *actor = source_parent;
                    source_common = 1;
                }
                const int prepared = recvx_event_room_motion_prepare(actor->id, p, width, &before, &after);
                if (prepared && !source_common) return prepared > 0 ? -2 : -1;
                /* Non-ID1 room actors have no admitted source graph here;
                 * service1 is the scalar-only Common24/34 form. */
                if (!source_common) {
                    actor->motion_bank = r->room->motion.room_bank;
                    actor->motion_number = after.motion; actor->motion_mode = after.motion_mode;
                    actor->interpolation_count = after.hokan_count; actor->motion_add = after.add;
                    actor->interpolation_rate = after.hokan_rate; actor->frame = after.frame;
                    actor->counters[1] = after.counter1; actor->counters[2] = after.counter2;
                    memcpy(actor->mode, after.mode, sizeof(after.mode));
                }
                fprintf(stderr,"Event room motion state committed: pc=0x%x kind=%u work=%u selector=%u motion=%u add=%d hokan=%u dispatch=%d services=none next-owner=Game\n",
                    r->pc,task->work_kind,task->work_index,p[1],actor->motion_number,actor->motion_add,
                    actor->interpolation_count,actor->counters[2]);
                bytes = width;
                break;
            }
            static const int32_t rates[26] = {
                0x8000,0x10000,0x10000,0x8000,0x5555,0x4000,0x3333,
                0x2aaa,0x8000,0x4000,0x2aaa,0x2000,0x1999,0x1555,
                0x2492,0x2000,0x1c71,0x1999,0x1745,0x1555,0x1249,
                0x1000,0xe38,0xccc,0xba2,0xaaa};
            /* Remaining fallback is the existing non-graph enemy form. */
            if (!actor || !state || !r->room || p[2] >= 26u ||
                p[3] != 1u || p[6] != 0u ||
                (p[7] != 6u && !(p[1] == 24u && p[3] == 1u))) {
                snprintf(r->error, sizeof(r->error),
                    "bhCommonCtr motion required at EVT+0x%x selector=%u rate=%u control=%u motion=%u reserved=%u service=%u hokan=%u actor=%d state=%d room=%d kind=%u work=%u",
                    r->pc, p[1], p[2], p[3], p[4], p[5], p[6], p[7],
                    actor != NULL, state != NULL, r->room != NULL,
                    task->work_kind, task->work_index);
                return -2;
            }
            RecvxRoomActorState proposed = *actor;
            proposed.motion_bank = r->room->motion.room_bank;
            proposed.motion_add = rates[p[2]];
            proposed.mode[0] = p[5] ? 5 : 1; proposed.mode[1] = p[4];
            proposed.mode[2] = proposed.mode[3] = 0;
            /* Original writes only the low byte, not a whole unsigned int. */
            proposed.motion_number = (proposed.motion_number & ~0xffu) | p[4];
            proposed.motion_mode = (p[2] == 1 || p[2] == 2) ? 0x20u : 0x28u;
            proposed.interpolation_rate = 0;
            proposed.counters[1] = p[6]; proposed.counters[2] = p[7] > 8 ? 10 : p[7];
            if (p[7] == 6) proposed.motion_mode |= 8u;
            else if (p[7] > 8) proposed.interpolation_count = p[7];
            proposed.frame = p[1] == 34 ? (int32_t)(((uint32_t)p[8] | (uint32_t)p[9] << 8) << 16) : 0;
            RecvxRoomActorState exp1_proposed = {0};
            const int has_exp1 = p[1] == 24 && p[3] == 1 && actor->id == 1u &&
                task->work_kind == 1 && task->work_index < r->room->enemy_pool_count &&
                r->room->exp1_valid[task->work_index];
            if (has_exp1) {
                exp1_proposed = r->room->exp1_state[task->work_index];
                if (!source_common) {
                    exp1_proposed.motion_bank = actor->motion_bank;
                    exp1_proposed.motion_number = proposed.motion_number + 1u;
                    exp1_proposed.motion_add = proposed.motion_add;
                    exp1_proposed.motion_mode = (p[2] == 1 || p[2] == 2) ? 0x20u : 0x28u;
                    exp1_proposed.mode[0] = 6u;
                    exp1_proposed.interpolation_rate = 0;
                    exp1_proposed.interpolation_count = p[7] == 6u ? 0u : p[7] > 8u ? p[7] : 8u;
                    exp1_proposed.frame = proposed.frame;
                    exp1_proposed.frame_mode = 0;
                }
            }
            char error[192] = {0};
            const int result = recvx_room_motion_model_links(r->room, task->work_index,
                &proposed, r->effects, error, sizeof(error));
            if (result) {
                snprintf(r->error, sizeof(r->error), "room motion transaction: %.100s at EVT+0x%x", error, r->pc);
                return result == RECVX_ROOM_REQUIRED ? -2 : -1;
            }
            if (has_exp1)
                r->room->exp1_state[task->work_index] = exp1_proposed;
            fprintf(stderr, "Event room motion committed: pc=0x%x kind=%u work=%u selector=%u control=%u motion=%u frame=%d add=%d mode=0x%x hokan_count=%u services=motion/model/links\n",
                r->pc, task->work_kind, task->work_index, p[1], p[3], actor->motion_number,
                actor->frame, actor->motion_add, actor->motion_mode, actor->interpolation_count);
            if (has_exp1)
                fprintf(stderr, "Event room exp1 motion committed: pc=0x%x pool=%u motion=%u frame=%d add=%d mode=%u/%u/%u/%u hokan=%u\n",
                    r->pc, task->work_index, exp1_proposed.motion_number, exp1_proposed.frame,
                    exp1_proposed.motion_add, exp1_proposed.mode[0], exp1_proposed.mode[1],
                    exp1_proposed.mode[2], exp1_proposed.mode[3], exp1_proposed.interpolation_count);
            bytes = width;
            break;
        }
        case 7: { /* set work position from three unsigned 16-bit values. */
            if (!fits(r, r->pc, 8)) return -1;
            if (!state && !effect) return -2;
            /* Player work is split across entity/actor views. Common7 writes
             * BH_PWORK::flr_no and pxb/pyb/pzb for players as well as enemies;
             * the local actor above is otherwise only bound for enemies. */
            RecvxRoomActorState *position_actor = task->work_kind == 0 ? r->player_actor : actor;
            if (task->work_kind == 0 && (!position_actor || !r->room)) return -2;
            const float x = ((float)read16(p + 2) / 100.0f) * (task->bpx ? -1.0f : 1.0f);
            const float y = ((float)read16(p + 4) / 100.0f) * (task->bpy ? -1.0f : 1.0f);
            const float z = ((float)read16(p + 6) / 100.0f) * (task->bpz ? -1.0f : 1.0f);
            if (!isfinite(x) || !isfinite(y) || !isfinite(z)) return -1;
            int floor = 2;
            if (position_actor) {
                for (unsigned f = 0; f < 31; ++f) {
                    const float height = r->room->state.grand[f];
                    if (!isfinite(height)) return -1;
                    if ((height != 0 || f == 2) && y >= height) floor = (int)f;
                }
                position_actor->previous_position[0] = x;
                position_actor->previous_position[1] = y;
                position_actor->previous_position[2] = z;
                position_actor->floor = (int8_t)(floor - 2);
                if (task->work_kind == 0)
                    fprintf(stderr, "Event Common7 player position: pc=0x%x task=%d position=%.4f,%.4f,%.4f floor=%d previous=published matrix=retained source=bhCheckFloorNum\n",
                        r->pc, r->task, x, y, z, position_actor->floor);
            }
            if (state) {
                state->position[0] = x; state->position[1] = y; state->position[2] = z;
                /* Actor matrices are evaluated by the later bhCalcModel. */
                if (!position_actor) {
                    state->matrix[12] = x; state->matrix[13] = y; state->matrix[14] = z;
                }
            } else {
                effect->position[0] = x; effect->position[1] = y; effect->position[2] = z;
                effect->matrix[12] = x; effect->matrix[13] = y; effect->matrix[14] = z;
            }
            bytes = 8;
            break;
        }
        case 0x0b: { /* set work angles from three byte values and padding. */
            if (!fits(r, r->pc, 6)) return -1;
            if (!state && !effect) return -2;
            const float ax = (float)(task->bax ? -(int)p[2] : (int)p[2]) * 182.04445f;
            const float ay = (float)(task->bay ? -(int)p[3] : (int)p[3]) * 182.04445f;
            const float az = (float)(task->baz ? -(int)p[4] : (int)p[4]) * 182.04445f;
            if (state) {
                state->angles[0] = (int32_t)ax; state->angles[1] = (int32_t)ay; state->angles[2] = (int32_t)az;
                if (actor) memcpy(actor->previous_angles, state->angles, sizeof(actor->previous_angles));
            } else {
                effect->angle[0] = (int32_t)ax; effect->angle[1] = (int32_t)ay; effect->angle[2] = (int32_t)az;
            }
            bytes = 6;
            break;
        }
        case 2: /* add position delta to the selected work. */
            if (!fits(r, r->pc, 3)) return -1;
            if (!state && !effect) return -2;
            {
            const float dx = task->bpx ? -task->addpx : task->addpx;
            const float dy = task->bpy ? -task->addpy : task->addpy;
            const float dz = task->bpz ? -task->addpz : task->addpz;
            if (state) {
                state->position[0] += dx; state->position[1] += dy; state->position[2] += dz;
                state->matrix[12] = state->position[0]; state->matrix[13] = state->position[1];
                state->matrix[14] = state->position[2];
            } else {
                effect->position[0] += dx; effect->position[1] += dy; effect->position[2] += dz;
                effect->matrix[12] = effect->position[0]; effect->matrix[13] = effect->position[1];
                effect->matrix[14] = effect->position[2];
            }
            }
            bytes = 3;
            break;
        case 3: /* add angle delta to the selected work. */
            if (!fits(r, r->pc, 3)) return -1;
            if (!state && !effect) return -2;
            if (state) {
                state->angles[0] += task->bax ? -task->addax : task->addax;
                state->angles[1] += task->bay ? -task->adday : task->adday;
                state->angles[2] += task->baz ? -task->addaz : task->addaz;
            } else {
                effect->angle[0] += task->bax ? -task->addax : task->addax;
                effect->angle[1] += task->bay ? -task->adday : task->adday;
                effect->angle[2] += task->baz ? -task->addaz : task->addaz;
            }
            bytes = 3;
            break;
        case 4: /* add both position and angle deltas. */
            if (!fits(r, r->pc, 3)) return -1;
            if (!state && !effect) return -2;
            {
            const float dx = task->bpx ? -task->addpx : task->addpx;
            const float dy = task->bpy ? -task->addpy : task->addpy;
            const float dz = task->bpz ? -task->addpz : task->addpz;
            if (state) {
                state->position[0] += dx; state->position[1] += dy; state->position[2] += dz;
                state->angles[0] += task->bax ? -task->addax : task->addax;
                state->angles[1] += task->bay ? -task->adday : task->adday;
                state->angles[2] += task->baz ? -task->addaz : task->addaz;
                state->matrix[12] = state->position[0]; state->matrix[13] = state->position[1];
                state->matrix[14] = state->position[2];
            } else {
                effect->position[0] += dx; effect->position[1] += dy; effect->position[2] += dz;
                effect->angle[0] += task->bax ? -task->addax : task->addax;
                effect->angle[1] += task->bay ? -task->adday : task->adday;
                effect->angle[2] += task->baz ? -task->addaz : task->addaz;
                effect->matrix[12] = effect->position[0]; effect->matrix[13] = effect->position[1];
                effect->matrix[14] = effect->position[2];
            }
            }
            bytes = 3;
            break;
        case 17: /* Add task position to the selected model node. */
        case 8: { /* Set a selected model node position (Common_controll case 8). */
            RecvxRoomObjectPose *pose = NULL;
            uint32_t pose_count = 0;
            const unsigned length = p[1] == 17 ? 3u : 8u;
            if (!fits(r, r->pc, length)) return -1;
            const int hand = task->work_kind == 2u && event_bound_transform(r,task->work_index);
            if (hand) r->pc += 1u;
            const int selected = event_selected_pose(r, task, &pose, &pose_count);
            if (selected) return selected;
            if (task->model_cno >= pose_count) return -2;
            if (p[1] == 17) {
                /* Source consumes the selector and one padding byte. This
                 * writes objP->pos, not the work root or its draw matrix. */
                pose[task->model_cno].position[0] += task->bpx ? -task->addpx : task->addpx;
                pose[task->model_cno].position[1] += task->bpy ? -task->addpy : task->addpy;
                pose[task->model_cno].position[2] += task->bpz ? -task->addpz : task->addpz;
                if (hand) { r->pc += length - 1u; return 1; }
                bytes = length;
                break;
            }
            pose[task->model_cno].position[0] =
                ((float)read16(p + 2) / 100.0f) * (task->bpx ? -1.0f : 1.0f);
            pose[task->model_cno].position[1] =
                ((float)read16(p + 4) / 100.0f) * (task->bpy ? -1.0f : 1.0f);
            pose[task->model_cno].position[2] =
                ((float)read16(p + 6) / 100.0f) * (task->bpz ? -1.0f : 1.0f);
            fprintf(stderr, "Event model node position: pc=0x%x kind=%u work=%u node=%u "
                "position=%.2f,%.2f,%.2f\n", r->pc, task->work_kind,
                task->work_index, task->model_cno, pose[task->model_cno].position[0],
                pose[task->model_cno].position[1], pose[task->model_cno].position[2]);
            if (hand) { r->pc += length - 1u; return 1; }
            bytes = 8;
            break;
        }
        case 30: /* Interpolate the selected model node position. */
        case 31: /* Interpolate the selected model node angle. */
        case 32: /* Original four-control-point position spline. */
        case 33: { /* Original four-control-point angle spline. */
            RecvxRoomObjectPose *pose = NULL;
            uint32_t pose_count = 0;
            const int hand = task->work_kind == 2u && event_bound_transform(r,task->work_index);
            const int source_player = task->work_kind == 0u && r->room && r->room->actor_graph_owner;
            if (task->model_cno != 0 && task->work_kind != 1 && !hand && !source_player) {
                const int selected = event_selected_pose(r, task, &pose, &pose_count);
                if (selected) return selected;
                if (task->model_cno >= pose_count) return -2;
            }
            if (task->model_cno == 0 && !state) {
                /* Room procedural effects borrow the instance scalar fields:
                 * weapon_fire_source_host imports them before source control.
                 * Actor-owned effects need their source-work write boundary. */
                if (!effect || (effect->native_owner != RECVX_EFFECT_NATIVE_OWNER_NONE &&
                    effect->native_owner != RECVX_EFFECT_NATIVE_OWNER_WEAPON_FIRE)) {
                    snprintf(r->error, sizeof(r->error),
                        "Common%u root interpolation owner required at EVT+0x%x kind=%u work=%u",
                        p[1], r->pc, task->work_kind, task->work_index);
                    return -2;
                }
            }
            const float frame = 1.0f / (float)task->loop_count3 * (float)task->loop_count2;
            const unsigned linear = p[2] != 0;
            const unsigned angle = p[1] == 31 || p[1] == 33;
            float value[3];
            if (p[1] >= 32)
                recvx_source_event_spline(angle ? task->angle_points : task->position_points,
                    task->loop_count2, task->loop_count3, value);
            if (hand) {
                /* Original interpolation produces all three components before
                 * the reached root/mdl borrow. Conversion/writes stay ordered. */
                if (p[1] < 32)
                    for (unsigned axis = 0; axis < 3u; ++axis)
                        value[axis] = event_common_interp(
                            angle ? task->angle_points[1][axis] : task->position_points[1][axis],
                            angle ? task->angle_points[0][axis] : task->position_points[0][axis],
                            linear, frame);
                RecvxEventObjectRoot root = {0};
                if (task->model_cno) {
                    const int selected = event_selected_pose(r, task, &pose, &pose_count);
                    if (selected) return selected;
                    if (task->model_cno >= pose_count) return -1;
                } else {
                    const int resolved = event_hand_root(r, task->work_index, &root);
                    if (resolved) return resolved;
                }
                for (unsigned axis = 0; axis < 3u; ++axis) {
                    if (!isfinite(value[axis])) return -1;
                    if (angle) {
                        const float converted = value[axis] * 182.04445f;
                        if (!isfinite(converted) || (double)converted < -2147483648.0 ||
                            (double)converted >= 2147483648.0) return -1;
                        int32_t *angle_target = task->model_cno ? pose[task->model_cno].angles : root.angles;
                        angle_target[axis] = (int32_t)converted;
                    } else {
                        float *position_target = task->model_cno ? pose[task->model_cno].position : root.position;
                        position_target[axis] = value[axis];
                    }
                }
                return 1;
            }
            for (unsigned axis = 0; axis < 3; ++axis) {
                const float from = p[1] == 30 ? task->position_points[1][axis] : task->angle_points[1][axis];
                const float to = p[1] == 30 ? task->position_points[0][axis] : task->angle_points[0][axis];
                if (p[1] < 32) value[axis] = event_common_interp(from, to, linear, frame);
                if (!isfinite(value[axis])) return -1;
                if (angle) value[axis] *= 182.04445f;
                if (!isfinite(value[axis]) ||
                    (angle && ((double)value[axis] < -2147483648.0 ||
                                    (double)value[axis] >= 2147483648.0))) return -1;
            }
            if (task->work_kind == 1) {
                const int result = recvx_room_actor_graph_interpolate(r->room,
                    task->work_index, task->model_cno, value, angle,
                    r->error, sizeof(r->error));
                if (result) return result == RECVX_ROOM_REQUIRED ? -2 : -1;
            } else if (source_player) {
                const int result = recvx_room_actor_graph_player_interpolate(r->room,
                    r->player_state, r->player_pose, r->player_work_count,
                    task->model_cno, value, angle, r->error, sizeof(r->error));
                if (result) return result == RECVX_ROOM_REQUIRED ? -2 : -1;
            } else if (!angle) {
                if (task->model_cno == 0) {
                    if (state) memcpy(state->position, value, sizeof(value));
                    else memcpy(effect->position, value, sizeof(value));
                } else {
                    memcpy(pose[task->model_cno].position, value, sizeof(value));
                }
            } else {
                if (task->model_cno == 0) {
                    for (unsigned axis = 0; axis < 3; ++axis) {
                        if (state) state->angles[axis] = (int32_t)value[axis];
                        else effect->angle[axis] = (int32_t)value[axis];
                    }
                } else {
                    for (unsigned axis = 0; axis < 3; ++axis)
                        pose[task->model_cno].angles[axis] = (int32_t)value[axis];
                }
            }
            /* Like the entity path, only write work scalars. The authored
             * model service or source effect controller owns draw publication. */
            if (effect && task->model_cno == 0 && task->loop_count2 == task->loop_count3)
                fprintf(stderr, "Event effect root interpolation: boundary=event.common.effect-root "
                    "pc=0x%x task=%d selector=%u record=%u slot=%d id=%u owner=%u "
                    "count=%u/%u value=%.4f,%.4f,%.4f publication=source-control\n",
                    r->pc, r->task, p[1], task->work_index,
                    r->room->effects[task->work_index].slot, effect->id, effect->native_owner,
                    (unsigned)task->loop_count2, (unsigned)task->loop_count3,
                    value[0], value[1], value[2]);
            return 1; /* The source cursor was consumed before work access. */
        }
        case 18: /* Add task angles to the selected model node. */
        case 9: { /* Set a selected model node angle (Common_controll case 9). */
            RecvxRoomObjectPose *pose = NULL;
            uint32_t pose_count = 0;
            const unsigned length = p[1] == 18 ? 3u : 6u;
            if (!fits(r, r->pc, length)) return -1;
            const int hand = task->work_kind == 2u && event_bound_transform(r,task->work_index);
            if (hand) r->pc += 1u;
            const int selected = event_selected_pose(r, task, &pose, &pose_count);
            if (selected) return selected;
            if (task->model_cno >= pose_count) return -2;
            if (p[1] == 18) {
                /* Original signed game angles wrap in 32 bits. Preserve that
                 * behavior without signed-overflow arithmetic on the host. */
                const int32_t delta[3] = {task->addax, task->adday, task->addaz};
                const unsigned reverse[3] = {task->bax, task->bay, task->baz};
                for (unsigned axis = 0; axis < 3; ++axis) {
                    uint32_t bits = (uint32_t)pose[task->model_cno].angles[axis];
                    bits += reverse[axis] ? 0u - (uint32_t)delta[axis] : (uint32_t)delta[axis];
                    memcpy(&pose[task->model_cno].angles[axis], &bits, sizeof(bits));
                }
                if (hand) { r->pc += length - 1u; return 1; }
                bytes = length;
                break;
            }
            const int sign_x = task->bax ? -1 : 1;
            const int sign_y = task->bay ? -1 : 1;
            const int sign_z = task->baz ? -1 : 1;
            pose[task->model_cno].angles[0] = (int)(sign_x * (int)p[2] * 182.04445f);
            pose[task->model_cno].angles[1] = (int)(sign_y * (int)p[3] * 182.04445f);
            pose[task->model_cno].angles[2] = (int)(sign_z * (int)p[4] * 182.04445f);
            fprintf(stderr, "Event model node angle: pc=0x%x kind=%u work=%u node=%u "
                "angles=%d,%d,%d\n", r->pc, task->work_kind, task->work_index,
                task->model_cno, pose[task->model_cno].angles[0],
                pose[task->model_cno].angles[1], pose[task->model_cno].angles[2]);
            if (hand) { r->pc += length - 1u; return 1; }
            bytes = 6;
            break;
        }
        case 53: { /* Original parent/ID1 child motion flags; no evaluation. */
            if (!fits(r,r->pc,4)) return -1;
            if (task->work_kind == 0u && r->room && r->room->actor_graph_owner) {
                r->pc += 4u; /* Source operands precede the parent/child writes. */
                const int result = recvx_room_actor_graph_player_common53(r->room,
                    r->player_actor, p, 4u, r->error, sizeof(r->error));
                return result ? (result == RECVX_ROOM_REQUIRED ? -2 : -1) : 1;
            }
            if (task->work_kind == 2u && event_bound_motion(r, task->work_index)) {
                r->pc += 4u; /* Source value/padding consumed before mtn_md read. */
                RecvxRoomActorState *motion = NULL;
                if (!r->object_motion_fields) return -2;
                const int result = r->object_motion_fields(r->object_transform_context,
                    task->work_index, &motion, NULL);
                if (result) return result;
                if (!motion) return -2;
                const unsigned char *cursor = p + 1;
                source_Common53(&cursor, &motion->motion_mode, NULL);
                return cursor == p + 4 ? 1 : -1;
            }
            if (task->work_kind != 1) {
                snprintf(r->error,sizeof(r->error),
                    "Common53 source work owner required at EVT+0x%x kind=%u work=%u",
                    r->pc,task->work_kind,task->work_index);
                return -2;
            }
            r->pc += 4u; /* Source consumes value/padding before the parent write. */
            const int result=recvx_room_actor_graph_common53(r->room,task->work_index,
                p,4,r->error,sizeof(r->error));
            if(result)return result==RECVX_ROOM_REQUIRED?-2:-1;
            fprintf(stderr,"Event Common53 source flags: pc=0x%x task=%d pool=%u value=%u motion_mode=0x%x child_valid=%u\n",
                r->pc,r->task,task->work_index,p[2],actor->motion_mode,
                r->room->exp1_valid[task->work_index]);
            return 1;
        }
        case 40: { /* Q16 frame scalar only; sampling remains explicit. */
            if (!fits(r, r->pc, 4u)) return -1;
            if (task->work_kind == 0u && r->room && r->room->actor_graph_owner) {
                size_t consumed = 2u;
                const int result = recvx_room_actor_graph_player_common40(r->room, r->player_actor,
                    p, 4u, &consumed, r->error, sizeof(r->error));
                r->pc += (uint32_t)consumed;
                return result ? (result == RECVX_ROOM_REQUIRED ? -2 : -1) : 1;
            }
            if (task->work_kind == 1u && r->room && r->room->actor_graph_owner) {
                size_t consumed = 2u;
                const int result = recvx_room_actor_graph_common40(r->room, task->work_index,
                    p, 4u, &consumed, r->error, sizeof(r->error));
                r->pc += (uint32_t)consumed;
                return result ? (result == RECVX_ROOM_REQUIRED ? -2 : -1) : 1;
            }
            if (task->work_kind != 2u || !event_bound_motion(r, task->work_index)) return -2;
            r->pc += 2u; /* selector/read16 precede the frame store. */
            RecvxRoomActorState *motion = NULL;
            if (!r->object_motion_fields) return -2;
            const int result = r->object_motion_fields(r->object_transform_context,
                task->work_index, &motion, NULL);
            if (result) return result;
            if (!motion) return -2;
            const unsigned char *cursor = p + 1;
            const int source = source_EquipmentCommon40(&cursor, motion);
            r->pc += (uint32_t)(cursor - (p + 2));
            return source ? source : 1;
        }
        case 52: { /* Root -> saved position control points, no model work. */
            if (!fits(r, r->pc, 4u)) return -1;
            if (task->work_kind <= 1u && r->room && r->room->actor_graph_owner) {
                r->pc += 4u;
                const unsigned char *cursor = p + 1;
                EnemySavedPositionSelection selection = {r, task, {0}};
                const int source = source_EquipmentCommon52(&cursor, task->position_points,
                    event_enemy_saved_position, &selection);
                return source ? source : cursor == p + 4 ? 1 : -1;
            }
            const int equipment = task->work_kind == 2u && event_bound_transform(r, task->work_index);
            if (!equipment && task->work_kind != 3u &&
                !(task->work_kind == 2u && task->work_index >= 4u)) return -2;
            r->pc += 4u;
            const unsigned char *cursor = p + 1;
            EquipmentAngleSelection selection = {r, task};
            const int source = source_EquipmentCommon52(&cursor, task->position_points,
                equipment ? event_equipment_saved_position : event_room_saved_position, &selection);
            return source ? source : cursor == p + 4 ? 1 : -1;
        }
        default:
            /* A missing native case is not evidence for the source default.
             * Preserve the opcode PC instead of decoding the selector as a
             * new instruction. */
            snprintf(r->error, sizeof(r->error),
                     "bhCommonCtr selector 0x%02x required at EVT+0x%x", p[1], r->pc);
            return -2;
        }
        break;
    }
    case 0x22: /* Complete bhEneSetCk, conditional source stflg write. */
    case 0x0d: { /* Complete bhDieCk, conditional source flg read/ed write. */
        if (!fits(r, r->pc, 4u)) return -1;
        const uint32_t opcode_pc = r->pc;
        const unsigned char *cursor = p;
        EventModelSetCall call = {0};
        call.runtime = r;
        const int result = r->opcode == 0x0du ?
            source_bhDieCk(r, &cursor, event_model_set_field, &call) :
            source_bhEneSetCk(r, &cursor, event_model_set_field, &call);
        r->pc = opcode_pc + (uint32_t)(cursor - p);
        /* Borrowed fields are source-owned. Publish accepted prefixes only;
         * no second controller/model evaluation or reverse scalar import. */
        for (unsigned field = 0; field < 2u; ++field) if (call.value[field]) {
            if (call.view[field]) *call.view[field] = *call.value[field];
            if (call.witness[field]) *call.witness[field] = *call.value[field];
        }
        if(result==1 && r->opcode==0x0du && r->tracking_deaths && r->task==-1 &&
           call.value[1] && !(*call.value[1]&2u) && r->room && r->room->actor_graph_owner) {
            const unsigned record=p[1]; /* Validated by event_model_set_field. */
            const uint16_t key=(uint16_t)((read16(p+2)&1023u)+1u);
            const RecvxRoomActorSourceIdentity id=r->room->actor_source_identity[record];
            const RecvxRoomActorSourceIdentity old=r->death_check[record].identity;
            const unsigned previous=r->death_check[record].bit_plus_one;
            if(previous && (previous!=key || old.slot!=id.slot ||
               old.room_generation!=id.room_generation || old.slot_generation!=id.slot_generation))
                r->death_check[record].bit_plus_one=UINT16_MAX;
            else {
                r->death_check[record].identity=id;
                r->death_check[record].bit_plus_one=key;
            }
        }
        return event_enemy_death_prefix_result(r, opcode_pc, result);
    }
    case 0xd1: { /* bhEffSSizeSet: signed scale and its source base snapshot. */
        if (!fits(r, r->pc, 10)) return -1;
        if (!r->room || !r->effects || !r->room->effects_bound) return -2;
        if (p[1] >= r->room->effect_count) return -1;
        const int32_t slot = r->room->effects[p[1]].slot;
        if (slot < 0 || slot >= RECVX_EFFECT_INSTANCE_CAPACITY) return -2;
        RecvxEffectInstance *effect = &r->effects->instances[slot];
        float scale[3];
        for (unsigned axis = 0; axis < 3; ++axis)
            scale[axis] = ((float)read16(p + 4 + axis * 2u) / 100.0f) *
                ((p[3] & (1u << axis)) ? -1.0f : 1.0f);
        if ((effect->native_owner==RECVX_EFFECT_NATIVE_OWNER_ACTOR ||
             effect->native_owner==RECVX_EFFECT_NATIVE_OWNER_SOURCE_FIRE) &&
            recvx_room_actor_graph_event_effect_scale(r->room,r->effects,p[1],scale))
            return event_effect_reject(r,p[1],slot,-2,"effect scale source owner required");
        memcpy(effect->scale, scale, sizeof(scale));
        memcpy(effect->base_scale, scale, sizeof(scale));
        bytes = 10;
        break;
    }
    case 0xd2: { /* bhEffLinkOffsetSet: signed local offset for the linked effect. */
        if (!fits(r, r->pc, 10u)) return -1;
        const unsigned char *cursor = p;
        const int result = source_bhEffLinkOffsetSet(r, &cursor);
        r->pc = (uint32_t)(cursor - r->data);
        if (result < 0) r->source_relative_failure = result;
        return result;
    }
    case 0xad: { /* Complete bhEffTypeSet; byte2 type, byte3 padding. */
        if(!fits(r,r->pc,4u))return -1;
        const uint32_t instruction_pc=r->pc;
        const unsigned char *cursor=p;
        const int result=source_bhEffTypeSet(r,&cursor);
        r->pc+=(uint32_t)(cursor-p);
        if(result<0) {
            r->source_relative_failure=result;
            return result;
        }
        fprintf(stderr,"Event bhEffTypeSet: pc=0x%x next_pc=0x%x record=%u type=%u owner=shared-work\n",
            instruction_pc,r->pc,(unsigned)p[1],(unsigned)p[2]);
        return result;
    }
    case 0x6d: { /* bhCyodanSet: ARGB, signed POINTs, WpnTab[].hiteff. */
        if(!fits(r,r->pc,22))return -1;
        if(p[12]>=23u)return -1;
        if(!r->hit_particle)return -2;
        float position[3],direction[3];
        for(unsigned axis=0;axis<3;++axis) {
            position[axis]=(float)read16(p+6+2*axis)/100.0f*((p[5]&(1u<<axis))?-1.0f:1.0f);
            direction[axis]=(float)read16(p+14+2*axis)/100.0f*((p[13]&(1u<<axis))?-1.0f:1.0f);
        }
        const uint32_t color=(uint32_t)p[1]<<24|(uint32_t)p[2]<<16|(uint32_t)p[3]<<8|p[4];
        const int result=r->hit_particle(r->hit_particle_context,p[12],color,position,direction);
        if(result)return result==-2?-1:-2;
        fprintf(stderr,"Event bhCyodanSet: pc=0x%x weapon=%u color=0x%08x position=%.4f,%.4f,%.4f direction=%.4f,%.4f,%.4f owner=source-particle302\n",
            r->pc,p[12],color,position[0],position[1],position[2],direction[0],direction[1],direction[2]);
        bytes=22;break;
    }
    case 0x6e: { /* Complete bhHEffectSet; direct shared512 source producer. */
        if (!fits(r, r->pc, 22u)) return -1;
        const uint32_t opcode_pc = r->pc;
        const unsigned char *cursor = p;
        const int result = source_bhHEffectSet(r, &cursor);
        r->pc = opcode_pc + (uint32_t)(cursor - p);
        return result;
    }
    case 0xb1: { /* Complete bhObjDposCk; side-effecting 0/1 predicate. */
        if (!fits(r, r->pc, 6u)) return -1;
        const uint32_t opcode_pc = r->pc;
        const unsigned char *cursor = p;
        const int result = recvx_room_actor_graph_obj_dpos(r->room, &cursor, 6u,
            event_obj_dpos_session_angle, r, r->error, sizeof(r->error));
        r->pc += (uint32_t)(cursor - p);
        return event_obj_dpos_prefix_result(r, opcode_pc, result);
    }
    case 0xb0: { /* Complete bhHEffectSet2; persistent SYS.ef then allocation. */
        if(!fits(r,r->pc,22u))return -1;
        const uint32_t instruction_pc=r->pc;
        RecvxRoomEquipmentEffectFields fields;
        RecvxEffectSpawn local={0};
        int result=event_animated_fields(r,&fields,&local);
        const unsigned char *cursor=p;
        if(!result)result=source_bhHEffectSet2(r,&cursor,&fields);
        r->pc+=(uint32_t)(cursor-p);
        if(result<0) {
            r->source_relative_failure=result;
            fprintf(stderr,"Event boundary=effect.animated.request caller=bhHEffectSet2 pc=0x%x next_pc=0x%x id=%u task=%d tick=%u stage=%u room=%u generation=%llu result=%d partial_writes=retained replay=refused\n",
                instruction_pc,r->pc,(unsigned)read16(p+20),r->task,r->timer,
                r->stage,r->room_number,(unsigned long long)(r->room?r->room->actor_graph_generation:0),result);
            return result;
        }
        fprintf(stderr,"Event bhHEffectSet2: pc=0x%x next_pc=0x%x id=%u type=%u owner=shared-request\n",
            instruction_pc,r->pc,(unsigned)read16(p+20),(unsigned)p[2]);
        return result;
    }
    case 0xc8: { /* bhEffBakuDrmSet: signed centimeter coordinates, then burst. */
        if (!fits(r, r->pc, 8)) return -1;
        if (!r->explosion_effect) return -2;
        float position[3];
        const unsigned sign_flags = p[1];
        for (unsigned axis = 0; axis < 3; ++axis)
            position[axis] = (float)read16(p + 2u + axis * 2u) / 100.0f *
                ((sign_flags & (1u << axis)) ? -1.0f : 1.0f);
        const int result = r->explosion_effect(r->explosion_effect_context, sign_flags, position);
        if (result < 0) return result == -2 ? -1 : -2;
        fprintf(stderr, "Event bhEffBakuDrmSet: pc=0x%x sign=0x%02x position=%.3f,%.3f,%.3f\n",
                r->pc, sign_flags, position[0], position[1], position[2]);
        bytes = 8;
        break;
    }
    case 0x21: { /* bhDieEventCk: count a range of ed_flg bits and compare. */
        if (!fits(r, r->pc, 6)) return -1;
        const unsigned count = p[1];
        const unsigned first = read16(p + 2);
        const unsigned relation = p[4];
        const unsigned expected = p[5];
        if (relation > 5) return -1;
        unsigned dead = 0;
        if (count) {
            RecvxEventFlags *flags = &r->flags[3];
            if (!flags->words) return -2;
            for (unsigned i = 0; i < count; ++i) {
                const unsigned bit = (first + count - 1u - i) & 1023u;
                const unsigned word = bit >> 5;
                if (word >= flags->count) return -1;
                if ((flags->words[word] >> (31u - (bit & 31u))) & 1u)
                    ++dead;
            }
        }
        int matched;
        switch (relation) {
        case 0: matched = dead == expected; break;
        case 1: matched = dead > expected; break;
        case 2: matched = dead >= expected; break;
        case 3: matched = dead < expected; break;
        case 4: matched = dead <= expected; break;
        default: matched = dead != expected; break;
        }
        r->pc += 6;
        return matched ? 1 : 0;
    }
    case 0x1f: { /* bhMessageSet: mode, message number, special-flag control. */
        if (!fits(r, r->pc, 4)) return -1;
        if (r->flags[6].words && r->flags[6].count && p[1] != 0) {
            r->flags[6].words[0] |= 7u;
            r->pc += 4;
            return 1;
        }
        if (r->message && r->room && r->room->resource &&
            r->flags[5].words && r->flags[5].count &&
            r->flags[6].words && r->flags[6].count &&
            r->flags[10].words && r->flags[10].count) {
            const unsigned stream = event_room_message_index(r, p[2]);
            const int result = recvx_message_set_room(r->room->resource, stream,
                r->message, r->flags[5].words, r->flags[10].words,
                r->error, sizeof(r->error));
            if (result != RECVX_ROOM_OK) return -1;
            {
                const uint64_t serial=r->message_cue.serial+1u;
                memset(&r->message_cue,0,sizeof(r->message_cue));
                r->message_cue.serial=serial;
                r->message_cue.room_generation=r->room->actor_graph_generation;
                r->message_cue.archive=r->text_archive_entry;
                r->message_cue.event_id=r->task>=0 && r->task<16?r->tasks[r->task].event_id:0u;
                r->message_cue.script_pc=r->pc;
                r->message_cue.message_index=p[2];
                r->message_cue.start=r->message->offset;
                r->message_cue.end=r->message->end;
                r->message_cue.task=r->task>=0 && r->task<16?(uint8_t)r->task:255u;
                r->message_cue.valid=1;
                RecvxVoiceRuntimeSnapshot snapshot={0};
                if(r->voice_snapshot && !r->voice_snapshot(r->voice_snapshot_context,&snapshot) &&
                   snapshot.active) {
                    r->message_cue.voice_generation=snapshot.generation;
                    r->message_cue.voice_sample_origin=snapshot.played_samples;
                    r->message_cue.voice_clock=1;
                }
                uint32_t cs=0;
                if(r->movie_check && r->movie_check(r->movie_check_context)>0 &&
                   r->movie_time && !r->movie_time(r->movie_time_context,&cs)) {
                    r->message_cue.movie_origin_cs=cs;
                    r->message_cue.movie_clock=1;
                } else if(r->flags[10].words[0]&0x04000000u) {
                    /* MovieStart is a request; the movie owner is prepared by
                     * the scheduler tail after this message opcode. */
                    r->message_cue.movie_origin_cs=0;
                    r->message_cue.movie_clock=1;
                }
            }
            if (!p[3]) r->flags[6].words[0] &= ~7u;
            r->message_selection = 0;
            fprintf(stderr, "Event message selected: index=%u offset=0x%x end=0x%x count=%d timer=%d state=0x%08x callback=0x%08x control=%u\n",
                    (unsigned)p[2], r->message->offset, r->message->end,
                    r->message->count, r->message->timer,
                    r->flags[5].words[0], r->flags[10].words[0], (unsigned)p[3]);
            fprintf(stderr, "Subtitle message context: stage=%u room=%u case=%u event_id=0x%x "
                    "task=%d script_pc=0x%x message_index=%u room_generation=%llu\n",
                    (unsigned)r->stage, (unsigned)r->room_number,
                    (unsigned)r->room_case, r->task >= 0 && r->task < 16 ?
                        r->tasks[r->task].event_id : 0u, r->task, r->pc,
                    (unsigned)p[2],
                    (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u));
            r->pc += 4;
            return 1;
        }
        snprintf(r->error, sizeof(r->error),
                 "bhMessageSet host service required at EVT+0x%x mode=%u message=%u control=%u",
                 r->pc, (unsigned)p[1], (unsigned)p[2], (unsigned)p[3]);
        return -2;
    }
    case 0x5a: { /* bhCamYureSet: three shared rand draws, or explicit stop. */
        if (!fits(r, r->pc, 4)) return -1;
        if (!r->camera_offset || (!p[1] && !r->random_state)) return -2;
        uint32_t random = r->random_state ? *r->random_state : 0;
        float offset[3] = {0};
        if (!p[1]) {
            const float amplitude = 0.01f * read16(p + 2);
            for (unsigned axis = 0; axis < 3; ++axis)
                offset[axis] = amplitude * random_fraction(&random);
        }
        const int result = r->camera_offset(r->set_camera_context, offset);
        if (result) return result == -1 ? -2 : -1;
        if (!p[1]) *r->random_state = random;
        bytes = 4;
        break;
    }
    case 0x5b: { /* Complete bhInitCamSet, including its immediate continuation. */
        if (!fits(r, r->pc, 2u)) return -1;
        const uint32_t opcode_pc = r->pc;
        const unsigned char *cursor = p;
        const int result = source_bhInitCamSet(r, &cursor);
        r->pc = opcode_pc + (uint32_t)(cursor - p);
        if (result >= 0) fprintf(stderr,
            "Event bhInitCamSet complete: pc=0x%x next_pc=0x%x Camera/Light=immediate\n",
            opcode_pc, r->pc);
        return result;
    }
    case 0x5c: { /* Complete original bhMesDispEndSet over the live message owner. */
        if (!fits(r,r->pc,2u)) return -1;
        const uint32_t opcode_pc=r->pc;
        const unsigned char *cursor=p;
        const int result=source_bhMesDispEndSet(r,&cursor);
        r->pc=opcode_pc+(uint32_t)(cursor-p);
        if (result >= 0) fprintf(stderr,"Event message display ended: pc=0x%x next_pc=0x%x state=0x%08x pointer=retained callback=retained\n",
            opcode_pc,r->pc,r->flags[5].words[0]);
        return result;
    }
    case 0x5d: { /* bhPadCheck: opcode, bit, selector, four source bytes. */
        r->scene_pad_check=1;
        if (!fits(r, r->pc, 6)) return -1;
        const int result = recvx_game_input_gate_check(
            r->pad_on, r->pad_press, r->ts_flags, p[1], p[2]);
        r->pc += 6;
        return result;
    }
    case 0x60: { /* bhTFrameCheck: opcode, reserved bytes, uint16 threshold. */
        if (!fits(r, r->pc, 6)) return -1;
        const uint16_t threshold = (uint16_t)read16(p + 4);
        const int result = recvx_game_event_timer_check(&r->event_timer,
                                                        threshold);
        r->pc += 6;
        return result;
    }
    case 0xc6: { /* bhGameOverSet: task 14 owns the subsequent transition. */
        if (!fits(r, r->pc, 2u)) return -1;
        if (!r->flags[12].words || !r->flags[12].count || !r->gameover_modes) return -2;
        const unsigned char *cursor = p;
        const int result = source_bhGameOverSet(r, &cursor);
        r->pc = (uint32_t)(cursor - r->data);
        return result;
    }
    case 0xcb: { /* bhEvtTimerSet: byte mode; distinct from Event_T_timer. */
        if (!fits(r,r->pc,2)) return -1;
        if (!r->set_countdown) return -2;
        const int result=r->set_countdown(r->set_countdown_context,p[1]);
        if (result) return result;
        r->pc+=2;
        return 1;
    }
    case 0x61: { /* bhEventTimerClr: opcode, reserved byte. */
        if (!fits(r, r->pc, 2)) return -1;
        if (recvx_game_event_timer_clear(&r->event_timer)) return -1;
        r->pc += 2;
        return 1;
    }
    case 0x5e: { /* Complete request: consume4, movie number, callback word. */
        if (!fits(r, r->pc, 4u)) return -1;
        const uint32_t opcode_pc = r->pc;
        const unsigned char *cursor = p;
        const int result = source_bhMovieStart(r, &cursor);
        r->pc = (uint32_t)(cursor - r->data);
        if (result >= 0) {
            // A previous MovieStart's message must never borrow the next PCM clock.
            if (r->message_cue.movie_clock) r->message_cue.valid = 0;
            r->movie_cue.room_generation = r->room ? r->room->actor_graph_generation : 0u;
            r->movie_cue.archive = r->text_archive_entry;
            r->movie_cue.event_id = r->task >= 0 && r->task < 16 ? r->tasks[r->task].event_id : 0u;
            r->movie_cue.script_pc = opcode_pc;
            r->movie_cue.number = p[1];
            r->movie_cue.valid = (uint8_t)(r->room != NULL);
        }
        return event_movie_prefix_result(r, opcode_pc, result);
    }
    case 0x5f: { /* bhMovieStop: cancel request; no decoder call in source. */
        if (!fits(r, r->pc, 2)) return -1;
        if (!r->flags[10].words || r->flags[10].count == 0) return -2;
        r->flags[10].words[0] &= ~0x04000000u;
        r->pc += 2;
        return 1;
    }
    case 0xb2: { /* bhItemGetGet: direct item grant to the source slot 2. */
        if (!fits(r, r->pc, 4) || !r->player_items || p[1] != r->player_id ||
            (p[3] != 0 && p[3] != 2))
            return -1;
        uint32_t item_word = (uint32_t)p[2] << 16;
        if (p[2] == 34)
            item_word += 500u;
        r->player_items[2] = item_word;
        if (p[3] == 2)
            r->player_items[2] |= 0x08000000u;
        r->player_items[0] = 2;
        r->pc += 4;
        return 1;
    }
    case 0xc0: { /* bhCyodanSetEx: two colors, signed offsets, weapon and optional node. */
        if(!fits(r,r->pc,28) || p[16]>=23u)return -1;
        if(!r->room)return -2;
        float position[3],direction[3];
        for(unsigned axis=0;axis<3;++axis) {
            position[axis]=(float)read16(p+10+2*axis)/100.0f*((p[9]&(1u<<axis))?-1.0f:1.0f);
            direction[axis]=(float)read16(p+18+2*axis)/100.0f*((p[17]&(1u<<axis))?-1.0f:1.0f);
        }
        const uint32_t source_color=(uint32_t)p[1]<<24|(uint32_t)p[2]<<16|(uint32_t)p[3]<<8|p[4];
        const uint32_t destination_color=(uint32_t)p[5]<<24|(uint32_t)p[6]<<16|(uint32_t)p[7]<<8|p[8];
        const unsigned caller_pc=r->pc,kind=p[24],index=p[25],node=p[26],weapon=p[16];
        /* Original decoder consumes all operands before node lookup/allocation. */
        r->pc+=28;
        const RecvxRoomObjectWork *work=NULL; unsigned count=0;
        if(kind==1u) {
            if(index>=r->room->enemy_count || index>=RECVX_ROOM_RUNTIME_MAX_ENEMIES)return -1;
            const unsigned slot=r->room->enemy_pool_slot[index];
            if(slot>=r->room->enemy_pool_count || slot>=RECVX_ROOM_RUNTIME_MAX_ENEMIES)return -1;
            const RecvxRoomActorState *actor=&r->room->actor_state[slot];
            const RecvxRoomEnemyContainer *container=&r->room->enemy_models[index];
            if(actor->pool_slot!=slot || actor->model_number>=container->model_count)return -2;
            const RecvxRoomEnemyModel *model=&container->models[actor->model_number];
            work=model->face_hierarchy?RECVX_ROOM_FACE_WORK(model->face_hierarchy):model->object_work;
            count=model->face_hierarchy?model->face_hierarchy->count:model->object_count;
        } else if(kind==2u) {
            if (event_bound_model(r, index)) {
                if (!r->object_work) return -2;
                uint32_t nodes = 0;
                const int result = r->object_work(r->object_transform_context, index, &work, &nodes);
                if (result) return result;
                count = nodes;
            } else {
                if(index>=r->room->object_count)return -1;
                work=r->room->objects[index].object_work;
                count=r->room->objects[index].model_object_count;
            }
        }
        if(kind==1u || kind==2u) {
            if(!work || node>=count)return -2;
            for(unsigned axis=0;axis<3;++axis)position[axis]+=work[node].matrix[12+axis];
        }
        char detail[160]={0};
        const int result=recvx_room_actor_graph_event_particle_ex(r->room,weapon,position,direction,
            source_color,destination_color,detail,sizeof(detail));
        if(result) {
            snprintf(r->error,sizeof(r->error),"bhCyodanSetEx at EVT+0x%x: %s",caller_pc,detail);
            return result==RECVX_ROOM_REQUIRED?-2:-1;
        }
        fprintf(stderr,"Event bhCyodanSetEx: pc=0x%x next=0x%x weapon=%u colors=0x%08x/0x%08x target=%u/%u/%u owner=source-particle302\n",
            caller_pc,r->pc,weapon,source_color,destination_color,kind,index,node);
        return 1;
    }
    case 0xc1: { /* bhArmsItemSet: select an existing item for the equipped slot. */
        if (!fits(r, r->pc, 2) || !r->player_items)
            return -1;
        const unsigned limit = (r->game_flags & 0x08000000u) ? 12u : 10u;
        unsigned selected = 0;
        for (unsigned slot = 2; slot < limit; ++slot) {
            if (((r->player_items[slot] >> 16) & 0xffu) == p[1]) {
                selected = slot;
                break;
            }
        }
        if (selected != 0)
            r->player_items[0] = selected;
        r->pc += 2;
        return 1;
    }
    case 0x8c: { /* bhRandTest: optional seed, then preserve float result bits. */
        if (!fits(r, r->pc, 6)) return -1;
        if (!r->random_state) return -2;
        if (p[1] == 0)
            *r->random_state = (uint32_t)read16(p + 2) << 16 | read16(p + 4);
        RecvxEventTask *task = &r->tasks[0];
        task->addpx = random_fraction(r->random_state);
        memcpy(&task->weapon_panel_number, &task->addpx, sizeof(task->weapon_panel_number));
        bytes = 6;
        break;
    }
    case 0x8d: { /* bhEvtComSet: select the source sp_evt computer. */
        if (!fits(r, r->pc, 2)) return -1;
        if (!r->flags[10].words || r->flags[10].count == 0) return -2;
        if (p[1] >= 8u) {
            snprintf(r->error, sizeof(r->error),
                     "bhEvtComSet special-event number %u outside source table at EVT+0x%x",
                     (unsigned)p[1], r->pc);
            return -2;
        }
        r->special_event_number = p[1];
        r->special_event_pending = 1;
        r->flags[10].words[0] |= 0x00400000u; /* sys->cb_flg |= 0x400000 */
        r->pc += 2;
        return 1;
    }
    case 0xab: { /* bhBGColorSet: five byte operands, source ARGB order. */
        if (!fits(r, r->pc, 6)) return -1;
        if (!r->room || !r->background_count ||
            !r->flags[11].words || !r->flags[11].count) return -2;
        r->room->state.background_color = ((uint32_t)p[1] << 24) |
            ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 8) | p[4];
        r->flags[11].words[0] |= 0x8000u;
        *r->background_count = p[5];
        bytes = 6;
        break;
    }
    case 0xac: { /* bhMovieTimeCk: compare the source GetTimeMoive() value. */
        if (!fits(r, r->pc, 6)) return -1;
        const uint32_t expected = read16(p + 2);
        const unsigned relation = p[4];
        if (relation > 5) return -1;
        if (!r->movie_check) {
            snprintf(r->error, sizeof(r->error),
                     "bhMovieTimeCk movie backend required at EVT+0x%x", r->pc);
            return -2;
        }
        const int active = r->movie_check(r->movie_check_context);
        if (active == -1) {
            snprintf(r->error, sizeof(r->error),
                     "bhMovieTimeCk movie backend required at EVT+0x%x", r->pc);
            return -2;
        }
        if (active == -2) return -1;
        if (active != 0 && active != 1) return -1;
        /* Source CheckPlayEndMovie() returns zero after terminal completion;
         * bhMovieTimeCk then returns one without reading the clock. */
        if (active == 0) {
            r->pc += 6;
            return 1;
        }
        if (!r->movie_time) {
            snprintf(r->error, sizeof(r->error),
                     "bhMovieTimeCk source clock required at EVT+0x%x", r->pc);
            return -2;
        }
        uint32_t centiseconds = 0;
        const int clock = r->movie_time(r->movie_time_context, &centiseconds);
        if (clock == -1) {
            snprintf(r->error, sizeof(r->error),
                     "bhMovieTimeCk movie backend required at EVT+0x%x", r->pc);
            return -2;
        }
        if (clock == -2) return -1;
        if (clock != 0) return -1;
        int matched;
        switch (relation) {
        case 0: matched = centiseconds == expected; break;
        case 1: matched = centiseconds > expected; break;
        case 2: matched = centiseconds >= expected; break;
        case 3: matched = centiseconds < expected; break;
        case 4: matched = centiseconds <= expected; break;
        default: matched = centiseconds != expected; break;
        }
        r->pc += 6;
        /* Source returns zero when the requested time condition is met and
         * one while it remains pending, matching bhEwhile2's loop contract. */
        return matched ? 0 : 1;
    }
    case 0x38: { /* Complete bhFrameCheck; source frame access follows consume6. */
        if (!fits(r, r->pc, 6) || p[1] > 2) return -1;
        const uint32_t opcode_pc = r->pc;
        const unsigned char *cursor = p;
        const int result = source_bhFrameCheck(r, &cursor);
        r->pc = (uint32_t)(cursor - r->data);
        /* Nested Ewhile must retain the failing leaf's actual PC/opcode. */
        return event_framecheck_prefix_result(r, opcode_pc, result);
    }
    case 0xf4: bytes = 1; break; /* bhComNext */
    case 0xf8: { /* bhSleep: the first countdown occurs in the entry frame. */
        if (!fits(r, r->pc, 4)) return -2;
        /* bhScenarioCheck retains bhCetask: scd0 borrows task0 and scd1
         * borrows the last scheduler cursor. Sleep ends this scenario pass;
         * it does not make the scenario a resumable scheduled event. */
        RecvxEventTask *task = &r->tasks[selected_work_task(r)];
        if (task->loop_depth >= RECVX_EVENT_LOOP_CAPACITY) return -1;
        const unsigned depth = task->loop_depth++;
        task->loop_kind[depth] = EVENT_LOOP_SLEEP;
        task->loop_count[depth] = r->pc>=6u && battle_card_transition(r,r->pc-6u) ?
            1 : (int32_t)read16(p + 2);
        ++r->pc;
        if (--task->loop_count[depth] == 0) {
            --task->loop_depth;
            r->pc += 3;
        }
        return 0;
    }
    case 0xf9: { /* bhSleeping: count down and skip the loop when complete. */
        if (!fits(r, r->pc, 1)) return -2;
        RecvxEventTask *task = &r->tasks[selected_work_task(r)];
        if (!task->loop_depth || task->loop_depth > RECVX_EVENT_LOOP_CAPACITY) return -1;
        const unsigned depth = task->loop_depth - 1u;
        if (task->loop_kind[depth] != EVENT_LOOP_SLEEP) return -1;
        /* Validate completion before publishing any task-local state. A
         * malformed continuation must remain retryable at the fault PC. */
        const int32_t count = task->loop_count[depth];
        const int landed = count > 0 && event_descent_landed(r, task);
        if ((count == 1 || landed) && !fits(r, r->pc, 3)) return -1;
        const int32_t remaining = landed ? 1 : count;
        task->loop_count[depth] = remaining == INT32_MIN ? INT32_MAX : remaining - 1;
        if (task->loop_count[depth] == 0) {
            --task->loop_depth;
            r->pc += 3;
            if (landed) {
                fprintf(stderr, "Event stair landing: room=%u/%u/%u generation=%llu task=%d event=%u "
                    "timer=%u pc=0x%x remaining=%d status=0x%08x next=0x%x\n",
                    (unsigned)r->stage, (unsigned)r->room_number, (unsigned)r->room_case,
                    (unsigned long long)r->room->actor_graph_generation, r->task, task->event_id,
                    r->timer, task->pc, count, *r->player_status_flags, r->pc);
                return 1; /* Release in this Event pass, before the next Pad scan. */
            }
        }
        return 0;
    }
    case 0xfe: ++r->pc; return 0; /* bhEvtNext */
    case 0xff: /* bhEvtEnd */
        if (!fits(r, r->pc, 2) || r->task < 0 || r->task >= 16) return -1;
        r->tasks[r->task].active = 0;
        r->pc += 2;
        return 0;
    case 0x81: { /* bhSubMapBusyCk: compare map-busy state against operand. */
        if (!fits(r, r->pc, 2)) return -1;
        if (!r->flags[5].words || r->flags[5].count == 0) return -2;
        const int result = recvx_game_map_busy_check(r->flags[5].words[0], p[1]);
        r->pc += 2;
        return result;
    }
    case 0x62: { /* bhCamCheck: camera, keyframe, mode and source padding. */
        if (!fits(r, r->pc, 6)) return -1;
        if (!r->flags[5].words || !r->flags[5].count ||
            !r->flags[6].words || !r->flags[6].count)
            return -2;
        const int result = recvx_game_camera_gate_check(
            r->flags[6].words[0], r->flags[5].words[0], r->camera_flags,
            r->camera_number, r->camera_keyframe, p[1], p[2], p[3] != 0);
        r->pc += 6;
        return result;
    }
    default:
        fprintf(stderr,"Native boundary failure: boundary=event.opcode.missing dependency=event-opcode-%02x caller=bhScenarioJmpT stage=%u room=%u position=%u generation=%llu tick=%u task=%d script_pc=0x%x room_offset=0x%x opcode=0x%02x\n",
                r->opcode,r->stage,r->room_number,r->position_number,
                (unsigned long long)(r->room?r->room->actor_graph_generation:0),
                r->timer,r->task,r->pc,r->room_offset,r->opcode);
        fprintf(stderr, "Event unsupported opcode bytes: pc=0x%x opcode=0x%02x next=%02x %02x %02x %02x %02x %02x %02x %02x\n",
                r->pc, r->opcode,
                fits(r, r->pc + 1u, 1) ? r->data[r->pc + 1u] : 0xff,
                fits(r, r->pc + 2u, 1) ? r->data[r->pc + 2u] : 0xff,
                fits(r, r->pc + 3u, 1) ? r->data[r->pc + 3u] : 0xff,
                fits(r, r->pc + 4u, 1) ? r->data[r->pc + 4u] : 0xff,
                fits(r, r->pc + 5u, 1) ? r->data[r->pc + 5u] : 0xff,
                fits(r, r->pc + 6u, 1) ? r->data[r->pc + 6u] : 0xff,
                fits(r, r->pc + 7u, 1) ? r->data[r->pc + 7u] : 0xff,
                fits(r, r->pc + 8u, 1) ? r->data[r->pc + 8u] : 0xff);
        return -2;
    }
    r->pc += bytes;
    return 1;
}

/* A Common47 refusal may follow accepted source matrix/tree writes or a
 * successful model service whose derived publication then refused. Keep that
 * prefix and lock the existing room interpreter until its normal rebind. */
static int event_model47_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->opcode != 0x69u || !fits(r, opcode_pc, 2u) ||
        r->data[opcode_pc + 1u] != 47u || r->pc != opcode_pc + 2u)
        return result;
    r->source_relative_failure = result;
    fprintf(stderr, "Native boundary failure: boundary=event.model47.prefix "
        "caller=bhCommonCtr/Common47 pc=0x%x next_pc=0x%x task=%d "
        "stage=%u room=%u result=%d partial_writes=retained replay=refused\n",
        opcode_pc, r->pc, r->task, (unsigned)r->stage,
        (unsigned)r->room_number, result);
    return result;
}

/* A reached motion opcode can retain bank/rate/scalar or source model
 * writes. Reuse the room interpreter lock, including post-publication refusal.
 * Preflight or snapshot-allocation failures have not consumed the opcode. */
static int event_motion_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->source_relative_failure || !fits(r, opcode_pc, 2u) ||
        r->pc <= opcode_pc) return result;
    const unsigned operand = r->data[opcode_pc + 1u];
    const int item_step = r->opcode == 0x9cu && r->pc == opcode_pc + 2u;
    if (!item_step && (r->opcode != 0x69u ||
        (operand != 24u && operand != 25u && operand != 34u && operand != 35u)))
        return result;
    r->source_relative_failure = result;
    const unsigned work_task = selected_work_task(r);
    fprintf(stderr, "Native boundary failure: boundary=event.motion.prefix "
        "caller=%s operand=%u pc=0x%x next_pc=0x%x task=%d owner_task=%u event=%u "
        "stage=%u room=%u generation=%llu timer=%u result=%d partial_writes=retained replay=refused\n",
        item_step ? "bhSetItmMotion" : "bhCommonCtr", operand, opcode_pc, r->pc, r->task,
        work_task, work_task < 16u ? (unsigned)r->tasks[work_task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
        (unsigned)r->timer, result);
    return result;
}

/* Both complete item callers consume six bytes before flags/work accesses. Preserve
 * the reached failure across resume, including actor publication afterwards.
 * Preflight/snapshot failures leave pc unchanged and never reach this lock. */
static int event_item_trigger_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result)
{
    if (result >= 0 || (r->opcode != 0x0eu && r->opcode != 0x23u) || !fits(r, opcode_pc, 6u) ||
        r->pc != opcode_pc + 6u)
        return result;
    r->source_relative_failure = result;
    if (r->opcode == 0x23u) {
        fprintf(stderr, "Native boundary failure: boundary=event.item-trigger.prefix "
            "caller=bhItmSetCk pc=0x%x next_pc=0x%x task=%d event=%u "
            "stage=%u room=%u case=%u generation=%llu item=%u flag=%u etc=%u mode=%u "
            "result=%d partial_writes=retained replay=refused\n",
            opcode_pc, r->pc, r->task,
            r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
            (unsigned)r->stage, (unsigned)r->room_number, (unsigned)r->room_case,
            (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
            (unsigned)r->data[opcode_pc + 1u], read16(r->data + opcode_pc + 2u),
            (unsigned)r->data[opcode_pc + 4u], (unsigned)r->data[opcode_pc + 5u], result);
        return result;
    }
    fprintf(stderr, "Native boundary failure: boundary=event.item-trigger.prefix "
        "caller=bhItmCk pc=0x%x next_pc=0x%x task=%d event=%u "
        "stage=%u room=%u case=%u generation=%llu flag=%u etc=%u mode=%u "
        "result=%d partial_writes=retained replay=refused\n",
        opcode_pc, r->pc, r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number, (unsigned)r->room_case,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
        read16(r->data + opcode_pc + 2u), (unsigned)r->data[opcode_pc + 4u],
        (unsigned)r->data[opcode_pc + 5u], result);
    return result;
}

/* Fog writes belong to the current task/SYS. A reached refusal, including
 * actor publication afterwards, retains that prefix until normal room rebind.
 * Preflight/snapshot failures leave pc unchanged and do not reach this lock. */
static int event_fog_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->source_relative_failure ||
        (r->opcode != 0xa8u && r->opcode != 0xa9u && r->opcode != 0x4cu)) return result;
    const unsigned width = r->opcode == 0xa8u ? 10u : r->opcode == 0x4cu ? 6u : 2u;
    if (!fits(r, opcode_pc, width) || r->pc != opcode_pc + width) return result;
    r->source_relative_failure = result;
    fprintf(stderr, "Native boundary failure: boundary=event.fog.prefix "
        "caller=%s pc=0x%x next_pc=0x%x task=%d event=%u "
        "stage=%u room=%u case=%u generation=%llu result=%d "
        "partial_writes=retained replay=refused\n",
        r->opcode == 0xa8u ? "bhFogParameterCSet" :
            r->opcode == 0x4cu ? "bhFogColorSet" : "bhFogParameterStart",
        opcode_pc, r->pc, r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number, (unsigned)r->room_case,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u), result);
    return result;
}

/* The source A4 cursor precedes all stair work/ATR writes. Keep any reached
 * refusal, including later actor publication, until normal room rebind.
 * Preflight/snapshot failures have not consumed the opcode and do not lock. */
static int event_stair_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->opcode != 0xa4u || !fits(r, opcode_pc, 4u) ||
        r->pc != opcode_pc + 4u)
        return result;
    r->source_relative_failure = result;
    fprintf(stderr, "Native boundary failure: boundary=event.stair.prefix "
        "caller=bhPlayerKaidanMotion/bhKaidanPlayerMotion pc=0x%x next_pc=0x%x "
        "task=%d event=%u stage=%u room=%u case=%u generation=%llu "
        "flg=%u idx=%u result=%d partial_writes=retained replay=refused\n",
        opcode_pc, r->pc, r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number, (unsigned)r->room_case,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
        (unsigned)r->data[opcode_pc + 1u], (unsigned)r->data[opcode_pc + 2u], result);
    return result;
}

/* bhCamSet clears CAM flags before consuming four bytes, then writes its
 * mode-specific source prefix before any resource/host service. Retain that
 * prefix on late refusal, including actor publication, until normal rebind.
 * Unconsumed preflight/snapshot failures never acquire this replay lock. */
static int event_camera_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->source_relative_failure ||
        (r->opcode != 0x13u && r->opcode != 0x2au) || !fits(r, opcode_pc, 4u) ||
        r->pc != opcode_pc + 4u)
        return result;
    r->source_relative_failure = result;
    fprintf(stderr, "Native boundary failure: boundary=event.camera.prefix "
        "caller=%s pc=0x%x next_pc=0x%x task=%d event=%u "
        "stage=%u room=%u case=%u generation=%llu mode=%u camera=%u key=%u "
        "result=%d partial_writes=retained replay=refused\n",
        r->opcode == 0x2au ? "bhCamSet2" : "bhCamSet", opcode_pc, r->pc, r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number, (unsigned)r->room_case,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
        (unsigned)r->data[opcode_pc + 1u], (unsigned)r->data[opcode_pc + 2u],
        (unsigned)r->data[opcode_pc + 3u], result);
    return result;
}

/* Complete bhCineSet consumes two bytes before its branch-specific SYS
 * accesses. Retain any reached refusal, including later actor publication,
 * until normal rebind. Unconsumed preflight/snapshot failures do not lock. */
static int event_cine_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->opcode != 0x12u || !fits(r, opcode_pc, 2u) ||
        r->pc != opcode_pc + 2u)
        return result;
    r->source_relative_failure = result;
    fprintf(stderr, "Native boundary failure: boundary=event.cine.prefix "
        "caller=bhCineSet pc=0x%x next_pc=0x%x task=%d event=%u "
        "stage=%u room=%u case=%u generation=%llu mode=%u result=%d "
        "partial_writes=retained replay=refused\n",
        opcode_pc, r->pc, r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number, (unsigned)r->room_case,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
        (unsigned)r->data[opcode_pc + 1u], result);
    return result;
}

/* bhInitModelSet consumes four bytes before reached work accesses. Retain
 * stflg/flg/sleep and cursor on late refusal, including actor publication.
 * Unconsumed operand/snapshot failures must not acquire this room lock. */
static int event_model_set_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->opcode != 0x24u || !fits(r, opcode_pc, 4u) ||
        r->pc != opcode_pc + 4u) return result;
    r->source_relative_failure = result;
    fprintf(stderr, "Native boundary failure: boundary=event.model-set.prefix "
        "caller=bhInitModelSet pc=0x%x next_pc=0x%x task=%d event=%u "
        "stage=%u room=%u case=%u generation=%llu kind=%u index=%u show=%u "
        "result=%d partial_writes=retained replay=refused\n",
        opcode_pc, r->pc, r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number, (unsigned)r->room_case,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
        (unsigned)r->data[opcode_pc + 1u], (unsigned)r->data[opcode_pc + 2u],
        (unsigned)r->data[opcode_pc + 3u], result);
    return result;
}

/* A consumed mode setter must neither continue nor replay its prefix. */
static int event_effect_mode_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->opcode != 0x91u || !fits(r, opcode_pc, 4u) ||
        r->pc != opcode_pc + 4u) return result;
    r->source_relative_failure = result;
    fprintf(stderr, "Native boundary failure: boundary=event.effect-mode.prefix "
        "caller=bhEffModeSet pc=0x%x next_pc=0x%x task=%d event=%u "
        "stage=%u room=%u case=%u generation=%llu result=%d "
        "partial_writes=retained replay=refused\n",
        opcode_pc, r->pc, r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number, (unsigned)r->room_case,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u), result);
    return result;
}

/* bhHEffectSet consumes22 bytes before its direct-pool service. Retain
 * reached service or later publication refusal until normal room/session bind.
 * Truncated operands and unconsumed snapshot allocation must not acquire it. */
static int event_heffect_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->opcode != 0x6eu || !fits(r, opcode_pc, 22u) ||
        r->pc != opcode_pc + 22u) return result;
    r->source_relative_failure = result;
    fprintf(stderr, "Native boundary failure: boundary=event.heffect.prefix "
        "caller=bhHEffectSet pc=0x%x next_pc=0x%x task=%d event=%u "
        "stage=%u room=%u case=%u generation=%llu result=%d "
        "partial_writes=retained replay=refused\n",
        opcode_pc, r->pc, r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number, (unsigned)r->room_case,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u), result);
    return result;
}

/* The original 5B prefix and its immediate services are not replayable.
 * Snapshot allocation/truncation before consume2 remain outside this lock. */
static int event_initcam_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->opcode != 0x5bu || !fits(r, opcode_pc, 2u) ||
        r->pc != opcode_pc + 2u) return result;
    r->source_relative_failure = result;
    fprintf(stderr, "Native boundary failure: boundary=event.initcam.prefix "
        "caller=bhInitCamSet pc=0x%x next_pc=0x%x task=%d event=%u "
        "stage=%u room=%u case=%u generation=%llu result=%d "
        "partial_writes=retained replay=refused\n",
        opcode_pc, r->pc, r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number, (unsigned)r->room_case,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u), result);
    return result;
}

/* DefModelSet consumes all operands before its first owner access. Preserve
 * source flags and consumed PC on source/view or later graph refusal. */
static int event_def_model_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->opcode != 0x3bu || !fits(r, opcode_pc, 6u) ||
        r->pc != opcode_pc + 6u) return result;
    r->source_relative_failure = result;
    fprintf(stderr, "Native boundary failure: boundary=event.def-model.prefix "
        "caller=bhDefModelSet pc=0x%x next_pc=0x%x task=%d event=%u "
        "stage=%u room=%u case=%u generation=%llu kind=%u index=%u node=%u value=%u "
        "result=%d partial_writes=retained replay=refused\n",
        opcode_pc, r->pc, r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number, (unsigned)r->room_case,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
        (unsigned)r->data[opcode_pc + 1u], (unsigned)r->data[opcode_pc + 2u],
        (unsigned)r->data[opcode_pc + 3u], (unsigned)r->data[opcode_pc + 4u], result);
    return result;
}

/* Source-node Common cases consume the opcode before their first owner read.
 * Keep the reached cursor and any source/pose writes on service or later graph
 * refusal. Other work routes and unconsumed preflight/snapshot failures stay out. */
static int event_source_node_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc,
    int source_node, int result)
{
    if (result >= 0 || !source_node || r->pc <= opcode_pc) return result;
    r->source_relative_failure = result;
    const RecvxEventTask *task = &r->tasks[selected_work_task(r)];
    fprintf(stderr, "Native boundary failure: boundary=event.source-node.prefix "
        "caller=bhCommonCtr/Common%u pc=0x%x next_pc=0x%x task=%d event=%u "
        "stage=%u room=%u generation=%llu kind=%u index=%u node=%u "
        "result=%d consumed_prefix=retained replay=refused\n",
        (unsigned)r->data[opcode_pc + 1u], opcode_pc, r->pc, r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number,
        (unsigned long long)r->room->actor_graph_generation,
        (unsigned)task->work_kind, (unsigned)task->work_index,
        (unsigned)task->model_cno, result);
    return result;
}

/* CamInfoSet consumes before its CUT access. Preserve that cursor and any
 * accepted flag override on service or later actor publication refusal. */
static int event_cam_info_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->opcode != 0x39u || !fits(r, opcode_pc, 4u) ||
        r->pc != opcode_pc + 4u) return result;
    r->source_relative_failure = result;
    fprintf(stderr, "Native boundary failure: boundary=event.cam-info.prefix "
        "caller=bhCamInfoSet pc=0x%x next_pc=0x%x task=%d event=%u "
        "stage=%u room=%u generation=%llu mode=%u cut=%u result=%d "
        "consumed_prefix=retained replay=refused\n",
        opcode_pc, r->pc, r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
        (unsigned)r->data[opcode_pc + 1u], (unsigned)r->data[opcode_pc + 2u], result);
    return result;
}

/* LightSet retains its consumed cursor and accepted flags on late refusal. */
static int event_light_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->opcode != 0x35u || !fits(r, opcode_pc, 4u) ||
        r->pc != opcode_pc + 4u) return result;
    r->source_relative_failure = result;
    fprintf(stderr, "Native boundary failure: boundary=event.light.prefix "
        "caller=bhLightSet pc=0x%x next_pc=0x%x task=%d event=%u "
        "stage=%u room=%u generation=%llu mode=%u light=%u table=%u result=%d "
        "consumed_prefix=retained replay=refused\n",
        opcode_pc, r->pc, r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
        (unsigned)r->data[opcode_pc + 1u], (unsigned)r->data[opcode_pc + 2u],
        (unsigned)r->data[opcode_pc + 3u], result);
    return result;
}

/* Common30-33, 44 and 52 retain consumed cursor/control points on late refusal.
 * This covers room work, bound-source routes and later actor publication. */
static int event_interpolation_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->opcode != 0x69u || !fits(r, opcode_pc, 2u)) return result;
    const unsigned selector = r->data[opcode_pc + 1u];
    const unsigned width = selector == 44u ? 5u : selector == 52u ? 4u : 3u;
    if ((selector != 44u && selector != 52u && (selector < 30u || selector > 33u)) ||
        !fits(r, opcode_pc, width) || r->pc != opcode_pc + width) return result;
    r->source_relative_failure = result;
    const RecvxEventTask *task = &r->tasks[selected_work_task(r)];
    fprintf(stderr, "Native boundary failure: boundary=event.interpolation.prefix "
        "caller=bhCommonCtr/Common%u pc=0x%x next_pc=0x%x task=%d event=%u "
        "stage=%u room=%u generation=%llu kind=%u index=%u node=%u "
        "result=%d consumed_prefix=retained replay=refused\n",
        (unsigned)r->data[opcode_pc + 1u], opcode_pc, r->pc, r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
        (unsigned)task->work_kind, (unsigned)task->work_index,
        (unsigned)task->model_cno, result);
    return result;
}

/* Player Common23/41/46 keep their reached cursor and accepted flags on
 * publication refusal. Other work routes and Common23's unknown no-op stay
 * outside this lock; unconsumed preflight/snapshot failures do not match. */
static int event_player_flags_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->opcode != 0x69u || !fits(r, opcode_pc, 4u)) return result;
    const unsigned work_task = selected_work_task(r);
    if (work_task >= 16u || r->tasks[work_task].work_kind != 0u) return result;
    const unsigned selector = r->data[opcode_pc + 1u];
    if (selector == 23u) {
        if (r->data[opcode_pc + 2u] > 3u || r->pc != opcode_pc + 4u) return result;
    } else if (selector == 41u || selector == 46u) {
        if (r->pc != opcode_pc + 2u && r->pc != opcode_pc + 4u) return result;
    } else return result;
    r->source_relative_failure = result;
    fprintf(stderr, "Native boundary failure: boundary=event.player-flags.prefix "
        "caller=bhCommonCtr/Common%u pc=0x%x next_pc=0x%x task=%d event=%u "
        "stage=%u room=%u generation=%llu kind=%u index=%u result=%d "
        "consumed_prefix=retained replay=refused\n",
        selector, opcode_pc, r->pc, r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
        (unsigned)r->tasks[work_task].work_kind,
        (unsigned)r->tasks[work_task].work_index, result);
    return result;
}

/* Sv8 consumes before its pickup-ID owner access. A reached refusal or
 * later actor publication retains that cursor and any accepted ID write.
 * Truncation, pre-execute snapshot refusal and other selectors do not match. */
static int event_sv8_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->opcode != 0x08u || !fits(r, opcode_pc, 4u) ||
        r->data[opcode_pc + 1u] != 8u || r->pc != opcode_pc + 4u) return result;
    r->source_relative_failure = result;
    fprintf(stderr, "Native boundary failure: boundary=event.sv8.prefix "
        "caller=bhSv/8 pc=0x%x next_pc=0x%x task=%d event=%u "
        "stage=%u room=%u generation=%llu item=%u result=%d "
        "consumed_prefix=retained replay=refused\n",
        opcode_pc, r->pc, r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
        (unsigned)r->data[opcode_pc + 2u], result);
    return result;
}

/* BGSeOn/On2 retain their consume6/4 and accepted sound writes on refusal
 * or later actor publication failure. Pre-execute/truncated inputs do not match. */
static int event_bgse_on_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result)
{
    const unsigned width = r->opcode == 0x1cu ? 6u : r->opcode == 0x94u ? 4u : 0u;
    if (result >= 0 || !width || !fits(r, opcode_pc, width) ||
        r->pc != opcode_pc + width) return result;
    r->source_relative_failure = result;
    if (r->opcode == 0x94u) {
        fprintf(stderr, "Native boundary failure: boundary=event.bgse-on.prefix "
            "caller=bhBGSeOn2 pc=0x%x next_pc=0x%x task=%d event=%u "
            "stage=%u room=%u generation=%llu slot=%u sound=%u result=%d "
            "consumed_prefix=retained replay=refused\n",
            opcode_pc, r->pc, r->task,
            r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
            (unsigned)r->stage, (unsigned)r->room_number,
            (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
            (unsigned)r->data[opcode_pc + 1u], read16(r->data + opcode_pc + 2u), result);
        return result;
    }
    fprintf(stderr, "Native boundary failure: boundary=event.bgse-on.prefix "
        "caller=bhBGSeOn pc=0x%x next_pc=0x%x task=%d event=%u "
        "stage=%u room=%u generation=%llu slot=%u sound=%u rate=%u result=%d "
        "consumed_prefix=retained replay=refused\n",
        opcode_pc, r->pc, r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
        (unsigned)r->data[opcode_pc + 1u], read16(r->data + opcode_pc + 2u),
        (unsigned)r->data[opcode_pc + 4u] * 10u, result);
    return result;
}

/* Both reached target selection and the later node/sound call are source
 * prefixes. A post-execute graph refusal also keeps the consumed instruction. */
static int event_easyse_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result)
{
    if (r->opcode==0x17u && result<0 && fits(r,opcode_pc,8u) && r->pc==opcode_pc+8u) {
        r->source_relative_failure=result;
        return result;
    }
    if (result >= 0 || r->opcode != 0x86u || !fits(r, opcode_pc, 16u) ||
        (r->pc != opcode_pc + 12u && r->pc != opcode_pc + 16u)) return result;
    r->source_relative_failure = result;
    fprintf(stderr, "Native boundary failure: boundary=event.easyse.prefix "
        "caller=bhEasySESet pc=0x%x next_pc=0x%x task=%d event=%u "
        "stage=%u room=%u generation=%llu type=%u slot=%u sound=0x%04x "
        "target=%u/%u/%u result=%d consumed_prefix=retained replay=refused\n",
        opcode_pc, r->pc, r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
        (unsigned)r->data[opcode_pc + 1u], (unsigned)r->data[opcode_pc + 2u],
        read16(r->data + opcode_pc + 14u), (unsigned)r->data[opcode_pc + 9u],
        (unsigned)r->data[opcode_pc + 10u], (unsigned)r->data[opcode_pc + 11u], result);
    return result;
}

/* Retain SetDispObj's consumed cursor and accepted mdflg prefix on both
 * reached owner refusal and a later generic actor publication refusal. */
static int event_setdispobj_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->opcode != 0x20u || !fits(r, opcode_pc, 4u) ||
        r->pc != opcode_pc + 4u) return result;
    r->source_relative_failure = result;
    fprintf(stderr, "Native boundary failure: boundary=event.setdispobj.prefix "
        "caller=bhSetDispObj pc=0x%x next_pc=0x%x task=%d event=%u "
        "stage=%u room=%u generation=%llu kind=%u index=%u value=%u result=%d "
        "accepted_mdflg_prefix=retained replay=refused\n",
        opcode_pc, r->pc, r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
        (unsigned)r->data[opcode_pc + 2u], (unsigned)r->data[opcode_pc + 1u],
        (unsigned)r->data[opcode_pc + 3u], result);
    return result;
}

/* A consumed failing predicate owns its leaf identity, also inside FD/F3. */
static int event_framecheck_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->source_relative_failure || r->opcode != 0x38u ||
        !fits(r, opcode_pc, 6u) || r->pc != opcode_pc + 6u) return result;
    r->source_relative_failure = result;
    fprintf(stderr, "Native boundary failure: boundary=event.framecheck.prefix "
        "caller=bhFrameCheck pc=0x%x next_pc=0x%x task=%d event=%u "
        "stage=%u room=%u generation=%llu kind=%u index=%u half=%u frame=%u result=%d "
        "accepted_cursor_prefix=retained replay=refused\n",
        opcode_pc, r->pc, r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
        (unsigned)r->data[opcode_pc + 1u], (unsigned)r->data[opcode_pc + 2u],
        (unsigned)r->data[opcode_pc + 3u], read16(r->data + opcode_pc + 4u), result);
    return result;
}

/* After a successful nested predicate the outer loop owns its accepted PC
 * and loop-depth writes. A late graph refusal retains that outer identity. */
static int event_framecheck_loop_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc,
    uint32_t condition_pc, int accepted, int result)
{
    if (result >= 0 || !accepted || r->source_relative_failure) return result;
    r->source_relative_failure = result;
    fprintf(stderr, "Native boundary failure: boundary=event.framecheck.loop-prefix "
        "caller=bhEwhile/bhEwhile2 pc=0x%x next_pc=0x%x opcode=0x%02x "
        "condition_pc=0x%x task=%d event=%u stage=%u room=%u generation=%llu result=%d "
        "accepted_loop_prefix=retained replay=refused\n",
        opcode_pc, r->pc, (unsigned)r->opcode, condition_pc, r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u), result);
    return result;
}

/* The complete deferred callers consume2/4 before the same request owner.
 * Keep immediate and post-success graph failures terminal until normal rebind. */
static int event_deferred_bgm_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc,
    int result)
{
    if (result >= 0 || r->source_relative_failure) return result;
    const unsigned width = r->opcode == 0x93u ? 2u :
        (r->opcode == 0x95u || r->opcode == 0xa7u) ? 4u : 0u;
    if (!width || !fits(r, opcode_pc, width) || r->pc != opcode_pc + width)
        return result;
    r->source_relative_failure = result;
    fprintf(stderr, "Native boundary failure: boundary=event.deferred-bgm.prefix "
        "caller=%s pc=0x%x next_pc=0x%x opcode=0x%02x task=%d event=%u "
        "stage=%u room=%u generation=%llu result=%d "
        "accepted_request_cursor_prefix=retained replay=refused\n",
        r->opcode == 0x93u ? "bhBgmOff2" :
            r->opcode == 0x95u ? "bhBgmOn2" : "bhBgmOn2Ex",
        opcode_pc, r->pc, (unsigned)r->opcode, r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u), result);
    return result;
}

/* Retain the consumed BGM request, including a later actor-graph refusal.
 * Pre-execution rejection has no consumed cursor and must not latch. */
static int event_bgmex_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->source_relative_failure || r->opcode != 0xa6u ||
        !fits(r, opcode_pc, 4u) || r->pc != opcode_pc + 4u) return result;
    r->source_relative_failure = result;
    fprintf(stderr, "Native boundary failure: boundary=event.bgmex.prefix "
        "caller=bhBgmOnEx pc=0x%x next_pc=0x%x task=%d event=%u "
        "stage=%u room=%u generation=%llu bgm=%u fade=%u volume=%d result=%d "
        "accepted_sound_cursor_prefix=retained replay=refused\n",
        opcode_pc, r->pc, r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
        (unsigned)r->data[opcode_pc + 1u], (unsigned)r->data[opcode_pc + 2u] * 10u,
        -(int)r->data[opcode_pc + 3u], result);
    return result;
}

/* A reached FootSeCall retains its cursor, slot/RNG and accepted controls.
 * The same lock also covers a later generic graph-publication refusal. */
static int event_foot_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->source_relative_failure || r->opcode != 0x48u ||
        (!fits(r, opcode_pc, 6u) && !event_castle_skip_instruction(r, opcode_pc, 6u)) ||
        r->pc != opcode_pc + 6u) return result;
    r->source_relative_failure = result;
    fprintf(stderr, "Native boundary failure: boundary=event.footse.prefix "
        "caller=bhFootSeCall pc=0x%x next_pc=0x%x task=%d event=%u "
        "stage=%u room=%u generation=%llu enabled=%u actor=%u type=%u node=%u result=%d "
        "accepted_sound_cursor_prefix=retained replay=refused\n",
        opcode_pc, r->pc, r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
        r->data[opcode_pc + 1u] == 0u ? 1u : 0u,
        (unsigned)r->data[opcode_pc + 3u], (unsigned)r->data[opcode_pc + 4u],
        (unsigned)r->data[opcode_pc + 5u], result);
    return result;
}

/* Stop/model/play failures and later graph refusal retain the source prefix.
 * Pre-execution task/fits/count/allocation refusals never reach this boundary. */
static int event_voice_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result)
{
    const unsigned width = r->opcode == 0x1au ? 2u :
        (r->opcode == 0x19u || r->opcode == 0xc4u) ? 8u : 0u;
    if (result >= 0 || r->source_relative_failure || !width ||
        !fits(r, opcode_pc, width) || r->pc != opcode_pc + width) return result;
    r->source_relative_failure = result;
    const unsigned task = selected_work_task(r);
    fprintf(stderr, "Native boundary failure: boundary=event.voice-task.prefix "
        "opcode=0x%02x pc=0x%x next_pc=0x%x task=%d owner_task=%u event=%u "
        "stage=%u room=%u generation=%llu mode2=%u result=%d "
        "accepted_cursor_task_sound_prefix=retained continuation=refused\n",
        (unsigned)r->opcode, opcode_pc, r->pc, r->task, task,
        task < 16u ? (unsigned)r->tasks[task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
        task < 16u ? (unsigned)r->tasks[task].mode2 : 0u, result);
    return result;
}

/* Player7/Common7 and player Common11 retain their reached source prefix.
 * Original position/angle writers and their differences own every store. */
static int event_player_position_prefix_result(RecvxEventRuntime *r,
    uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->source_relative_failure ||
        (r->opcode != 0x64u && r->opcode != 0x69u) ||
        !fits(r, opcode_pc, 2u)) return result;
    const unsigned selector = r->data[opcode_pc + 1u];
    const unsigned width = selector == 7u ? 8u :
        selector == 11u && r->opcode == 0x69u ? 6u : 0u;
    if (!width || !fits(r, opcode_pc, width)) return result;
    const unsigned work_task = selected_work_task(r);
    if (work_task >= 16u) return result;
    const RecvxEventTask *task = &r->tasks[work_task];
    /* Other Common work and the old native fallback have separate owners. */
    if (r->opcode == 0x69u && (task->work_kind != 0u ||
        !r->room || !r->room->actor_graph_owner)) return result;
    const uint32_t consumed = r->pc - opcode_pc;
    if (selector == 11u) {
        /* Once borrowed, all angles/backup stores have no service refusal. */
        if (consumed != 2u && consumed != 6u) return result;
    } else if (consumed != 2u && consumed != 4u && consumed != 6u && consumed != 8u)
        return result;
    r->source_relative_failure = result;
    fprintf(stderr, "Native boundary failure: boundary=event.player-position.prefix "
        "caller=%s pc=0x%x next_pc=0x%x task=%d owner_task=%u event=%u "
        "stage=%u room=%u generation=%llu kind=%u index=%u mode0=%u result=%d "
        "accepted_cursor_root_backup_prefix=retained continuation=refused\n",
        r->opcode == 0x64u ? "bhPlCtr/Player7" :
            selector == 11u ? "bhCommonCtr/Common11" : "bhCommonCtr/Common7",
        opcode_pc, r->pc, r->task, work_task, (unsigned)task->event_id,
        (unsigned)r->stage, (unsigned)r->room_number,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
        (unsigned)task->work_kind, (unsigned)task->work_index,
        (unsigned)task->mode0, result);
    return result;
}

/* Player52 consumes its selector before the global-player stand service.
 * Retain reached stand/model writes on service or later graph refusal. */
static int event_player_stand_prefix_result(RecvxEventRuntime *r,
    uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->source_relative_failure || r->opcode != 0x64u ||
        !fits(r,opcode_pc,2u) || r->data[opcode_pc+1u] != 52u ||
        r->pc != opcode_pc+2u) return result;
    const unsigned work_task=selected_work_task(r);
    if (work_task >= 16u) return result;
    r->source_relative_failure=result;
    fprintf(stderr,"Native boundary failure: boundary=event.player-stand.prefix "
        "caller=bhPlCtr/Player52 pc=0x%x next_pc=0x%x task=%d owner_task=%u "
        "event=%u stage=%u room=%u generation=%llu result=%d "
        "accepted_stand_prefix=retained continuation=refused\n",
        opcode_pc,r->pc,r->task,work_task,(unsigned)r->tasks[work_task].event_id,
        (unsigned)r->stage,(unsigned)r->room_number,
        (unsigned long long)(r->room?r->room->actor_graph_generation:0u),result);
    return result;
}

/* Player131 consumes its selector and both unsigned-byte operands before work
 * modes. Keep the consumed cursor/mode prefix on owner or later graph refusal. */
static int event_player_script_mode_prefix_result(RecvxEventRuntime *r,
    uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->source_relative_failure || r->opcode != 0x64u ||
        !fits(r,opcode_pc,4u) || r->data[opcode_pc+1u] != 131u ||
        r->pc != opcode_pc+4u) return result;
    const unsigned work_task=selected_work_task(r);
    if (work_task >= 16u) return result;
    r->source_relative_failure=result;
    fprintf(stderr,"Native boundary failure: boundary=event.player-script-mode.prefix "
        "caller=bhPlCtr/Player131 pc=0x%x next_pc=0x%x task=%d owner_task=%u "
        "event=%u stage=%u room=%u generation=%llu result=%d "
        "accepted_mode_prefix=retained continuation=refused\n",
        opcode_pc,r->pc,r->task,work_task,(unsigned)r->tasks[work_task].event_id,
        (unsigned)r->stage,(unsigned)r->room_number,
        (unsigned long long)(r->room?r->room->actor_graph_generation:0u),result);
    return result;
}

/* Player128 leaves the selector unconsumed during scalar/bank reset, then
 * Common139 consumes it. Retain either reached cursor on any later refusal. */
static int event_player_reset_prefix_result(RecvxEventRuntime *r,
    uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->source_relative_failure || r->opcode != 0x64u ||
        !fits(r,opcode_pc,2u) || r->data[opcode_pc+1u] != 128u ||
        (r->pc != opcode_pc+1u && r->pc != opcode_pc+2u)) return result;
    const unsigned work_task=selected_work_task(r);
    if (work_task >= 16u) return result;
    r->source_relative_failure=result;
    fprintf(stderr,"Native boundary failure: boundary=event.player-reset.prefix "
        "caller=bhPlCtr selector=128 pc=0x%x next_pc=0x%x task=%d owner_task=%u "
        "event=%u stage=%u room=%u generation=%llu result=%d "
        "type=%u index=%u accepted_reset_prefix=retained continuation=refused\n",
        opcode_pc,r->pc,r->task,work_task,(unsigned)r->tasks[work_task].event_id,
        (unsigned)r->stage,(unsigned)r->room_number,
        (unsigned long long)(r->room?r->room->actor_graph_generation:0u),result,
        (unsigned)r->tasks[work_task].work_kind,(unsigned)r->tasks[work_task].work_index);
    return result;
}

/* bhMesDispEndSet consumes before any message/SYS write. Preserve reached
 * clears and cursor on owner refusal or the later generic graph publication. */
static int event_message_end_prefix_result(RecvxEventRuntime *r,
    uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->source_relative_failure || r->opcode != 0x5cu ||
        !fits(r,opcode_pc,2u) || r->pc != opcode_pc+2u) return result;
    r->source_relative_failure=result;
    fprintf(stderr,"Native boundary failure: boundary=event.message-end.prefix "
        "caller=bhMesDispEndSet pc=0x%x next_pc=0x%x task=%d "
        "stage=%u room=%u generation=%llu result=%d "
        "accepted_message_clear_prefix=retained continuation=refused\n",
        opcode_pc,r->pc,r->task,(unsigned)r->stage,(unsigned)r->room_number,
        (unsigned long long)(r->room?r->room->actor_graph_generation:0u),result);
    return result;
}

/* Both original sound stops consume2 before service. Keep that cursor and
 * any accepted sound prefix terminal on service or later graph refusal. */
static int event_sound_stop_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->source_relative_failure ||
        (r->opcode != 0x16u && r->opcode != 0x18u) ||
        !fits(r,opcode_pc,2u) || r->pc != opcode_pc+2u) return result;
    r->source_relative_failure=result;
    fprintf(stderr,"Native boundary failure: boundary=event.sound-stop.prefix "
        "caller=%s pc=0x%x next_pc=0x%x task=%d event=%u stage=%u room=%u "
        "generation=%llu operand=%u result=%d accepted_sound_cursor_prefix=retained replay=refused\n",
        r->opcode==0x16u?"bhBgmOff":"bhSeOff",opcode_pc,r->pc,r->task,
        r->task>=0 && r->task<16?(unsigned)r->tasks[r->task].event_id:0u,
        (unsigned)r->stage,(unsigned)r->room_number,
        (unsigned long long)(r->room?r->room->actor_graph_generation:0u),
        (unsigned)r->data[opcode_pc+1u],result);
    return result;
}

static int event_fade_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->source_relative_failure || r->opcode != 0x36u ||
        !fits(r, opcode_pc, 6u) || r->pc != opcode_pc + 6u) return result;
    r->source_relative_failure = result;
    fprintf(stderr,"Native boundary failure: boundary=event.fade.prefix "
        "caller=bhFadeSet pc=0x%x next_pc=0x%x task=%d event=%u stage=%u room=%u "
        "generation=%llu duration=%u result=%d accepted_cursor_or_fade_prefix=retained replay=refused\n",
        opcode_pc,r->pc,r->task,
        r->task>=0 && r->task<16?(unsigned)r->tasks[r->task].event_id:0u,
        (unsigned)r->stage,(unsigned)r->room_number,
        (unsigned long long)(r->room?r->room->actor_graph_generation:0u),
        (unsigned)r->data[opcode_pc+5u],result);
    return result;
}

/* bhObjLinkSetPly consumes2 before the parent write. Retain that refusal or
 * the full accepted link on later graph failure; pre-execution stays unlocked. */
static int event_player_link_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->source_relative_failure || r->opcode != 0x34u ||
        !fits(r, opcode_pc, 12u) || r->pc <= opcode_pc || r->pc > opcode_pc + 12u)
        return result;
    r->source_relative_failure = result;
    fprintf(stderr,"Native boundary failure: boundary=event.player-object-link.prefix "
        "caller=bhObjLinkSetPly pc=0x%x next_pc=0x%x task=%d event=%u "
        "stage=%u room=%u generation=%llu object=%u result=%d accepted_cursor_or_link_prefix=retained replay=refused\n",
        opcode_pc,r->pc,r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage,(unsigned)r->room_number,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
        (unsigned)r->data[opcode_pc + 2u],result);
    return result;
}

/* Stop after bhSet's consumed word or derived-player/graph refusal.
 * A pre-dispatch snapshot or malformed instruction has no accepted prefix. */
static int event_set_flag_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->source_relative_failure || r->opcode != 0x05u ||
        !fits(r, opcode_pc, 6u) || r->pc != opcode_pc + 6u) return result;
    r->source_relative_failure = result;
    fprintf(stderr, "Native boundary failure: boundary=event.set-flag.prefix "
        "caller=bhSet pc=0x%x next_pc=0x%x task=%d event=%u stage=%u room=%u "
        "generation=%llu group=%u bit=%u operation=%u result=%d "
        "consumed_prefix=retained replay=refused\n",
        opcode_pc, r->pc, r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
        (unsigned)r->data[opcode_pc + 1u], read16(r->data + opcode_pc + 2u) & 1023u,
        (unsigned)r->data[opcode_pc + 5u], result);
    return result;
}

/* bhLoadWork case0 consumes the opcode before player work writes, then
 * skips three operands. Retain either reached prefix on a later refusal. */
static int event_player_loadwork_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->source_relative_failure || r->opcode != 0x65u ||
        !fits(r, opcode_pc, 4u) || r->data[opcode_pc + 1u] != 0u ||
        (r->pc != opcode_pc + 1u && r->pc != opcode_pc + 4u)) return result;
    r->source_relative_failure = result;
    fprintf(stderr,"Native boundary failure: boundary=event.player-loadwork.prefix "
        "caller=bhLoadWork/case0 pc=0x%x next_pc=0x%x task=%d event=%u "
        "stage=%u room=%u generation=%llu result=%d "
        "accepted_cursor_work_prefix=retained replay=refused\n",
        opcode_pc, r->pc, r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u), result);
    return result;
}

/* Collision writers keep the original cursor and accepted byte/field writes.
 * Set2's root and first record access precede different consumed prefixes. */
static int event_collision_writer_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc,
    int result)
{
    if (result >= 0 || r->source_relative_failure) return result;
    const int setter = r->opcode == 0x25u || r->opcode == 0x7bu || r->opcode == 0x7cu;
    const unsigned width = setter ? 10u :
        (r->opcode == 0x0au || r->opcode == 0x0bu || r->opcode == 0x0cu ? 4u : 0u);
    if (!width || !fits(r, opcode_pc, width)) return result;
    if (setter) {
        if (r->pc != opcode_pc + 1u && r->pc != opcode_pc + 2u &&
            r->pc != opcode_pc + 10u) return result;
    } else if (r->pc != opcode_pc + 4u) return result;
    r->source_relative_failure = result;
    fprintf(stderr, "Native boundary failure: boundary=event.collision-writer.prefix "
        "caller=bhWalEtcFlrAtariSet pc=0x%x next_pc=0x%x opcode=0x%02x task=%d event=%u "
        "stage=%u room=%u generation=%llu record=%u result=%d "
        "consumed_prefix=retained replay=refused\n",
        opcode_pc, r->pc, (unsigned)r->opcode, r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
        (unsigned)r->data[opcode_pc + 1u], result);
    return result;
}

/* Keep each original consume2 read and consume4 completed write on failure.
 * Snapshot/count/allocation preflight has not consumed either instruction. */
static int event_enemy_death_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc,
    int result)
{
    if (result >= 0 || r->source_relative_failure ||
        (r->opcode != 0x0du && r->opcode != 0x22u) || !fits(r, opcode_pc, 4u) ||
        (r->pc != opcode_pc + 2u && r->pc != opcode_pc + 4u)) return result;
    r->source_relative_failure = result;
    fprintf(stderr, "Native boundary failure: boundary=event.enemy-death-progress.prefix "
        "caller=bhDieCk/bhEneSetCk pc=0x%x next_pc=0x%x opcode=0x%02x task=%d event=%u "
        "stage=%u room=%u generation=%llu record=%u result=%d "
        "accepted_ed_source_cursor_prefix=retained replay=refused\n",
        opcode_pc, r->pc, (unsigned)r->opcode, r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
        (unsigned)r->data[opcode_pc + 1u], result);
    return result;
}

/* The inventory predicate can write the shared room flag after consume2.
 * Keep its accepted cursor/flag on reached owner or late graph refusal. */
static int event_player_item_check_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc,
    int result)
{
    if (result >= 0 || r->source_relative_failure || r->opcode != 0x11u ||
        !fits(r, opcode_pc, 2u) || r->pc != opcode_pc + 2u) return result;
    r->source_relative_failure = result;
    fprintf(stderr, "Native boundary failure: boundary=event.player-item-check.prefix "
        "caller=bhPlItemCheck pc=0x%x next_pc=0x%x task=%d event=%u "
        "stage=%u room=%u generation=%llu item=%u player=%u result=%d "
        "consumed_prefix=retained replay=refused\n",
        opcode_pc, r->pc, r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
        (unsigned)r->data[opcode_pc + 1u], (unsigned)r->player_id, result);
    return result;
}

/* Movie leaf failures own their consumed identity, including nested waits.
 * Successful requests/queries also latch a later graph refusal, never replay. */
static int event_movie_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->source_relative_failure) return result;
    const unsigned width = r->opcode == 0x5eu ? 4u : r->opcode == 0x9bu ? 6u : 0u;
    if (!width || !fits(r, opcode_pc, width) || r->pc != opcode_pc + width) return result;
    r->source_relative_failure = result;
    fprintf(stderr, "Native boundary failure: boundary=event.movie.prefix "
        "caller=bhMovieStart/bhMovieCk pc=0x%x next_pc=0x%x opcode=0x%02x task=%d event=%u "
        "stage=%u room=%u case=%u generation=%llu movie=%u result=%d "
        "consumed_prefix=retained replay=refused\n",
        opcode_pc, r->pc, (unsigned)r->opcode, r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number, (unsigned)r->room_case,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
        (unsigned)r->movie_number, result);
    return result;
}

/* A successful nested query leaves the actual outer loop PC/depth prefix.
 * Keep that identity if generic actor publication subsequently refuses. */
static int event_movie_loop_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc,
    uint32_t condition_pc, int accepted, int result)
{
    if (result >= 0 || !accepted || r->source_relative_failure) return result;
    r->source_relative_failure = result;
    fprintf(stderr, "Native boundary failure: boundary=event.movie.loop-prefix "
        "caller=bhEwhile/bhEwhile2 pc=0x%x next_pc=0x%x opcode=0x%02x condition_pc=0x%x "
        "task=%d event=%u stage=%u room=%u case=%u generation=%llu result=%d "
        "accepted_loop_prefix=retained replay=refused\n",
        opcode_pc, r->pc, (unsigned)r->opcode, condition_pc, r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number, (unsigned)r->room_case,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u), result);
    return result;
}

/* EventSkipSet owns its consumed cursor and reached SYS flag write. A
 * later graph refusal is terminal too; pre-dispatch failures have no prefix. */
static int event_skip_set_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->source_relative_failure || r->opcode != 0x6au ||
        !fits(r, opcode_pc, 2u) || r->pc != opcode_pc + 2u) return result;
    r->source_relative_failure = result;
    fprintf(stderr, "Native boundary failure: boundary=event.skip-set.prefix "
        "caller=bhEventSkipSet pc=0x%x next_pc=0x%x task=%d event=%u "
        "stage=%u room=%u case=%u generation=%llu operand=%u result=%d "
        "consumed_cursor_or_flag_prefix=retained replay=refused\n",
        opcode_pc, r->pc, r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number, (unsigned)r->room_case,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
        (unsigned)r->data[opcode_pc + 1u], result);
    return result;
}

/* Source32/53 consume2 before ETTY and the child parent write. Preserve
 * reached cursor/fields and late graph refusal, without locking preflight. */
static int event_enemy_link_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->source_relative_failure ||
        (r->opcode != 0x32u && r->opcode != 0x53u) || !fits(r, opcode_pc, 12u) ||
        r->pc < opcode_pc + 2u || r->pc > opcode_pc + 12u) return result;
    r->source_relative_failure = result;
    fprintf(stderr, "Native boundary failure: boundary=event.enemy-link.prefix "
        "caller=bhObjLinkSet/bhObjLinkSetEneItem pc=0x%x next_pc=0x%x opcode=0x%02x "
        "task=%d event=%u stage=%u room=%u case=%u generation=%llu parent_record=%u "
        "child=%u result=%d consumed_cursor_or_link_prefix=retained replay=refused\n",
        opcode_pc, r->pc, (unsigned)r->opcode, r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number, (unsigned)r->room_case,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
        (unsigned)r->data[opcode_pc + 1u], (unsigned)r->data[opcode_pc + 2u], result);
    return result;
}

/* These complete original controls/requests consume2/4 before the owner read.
 * Preserve cursor, flags and lower request prefixes on any late refusal. */
static int event_face_control_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->source_relative_failure) return result;
    unsigned width;
    const char *caller;
    switch (r->opcode) {
    case 0x8f: width = 4u; caller = "bhFacePauseSet"; break;
    case 0x90: width = 2u; caller = "bhFaceReSet"; break;
    case 0x9a: width = 4u; caller = "bhFaceRep"; break;
    case 0x3c: width = 4u; caller = "bhMaskSet"; break;
    case 0x3d: width = 4u; caller = "bhLipSet"; break;
    case 0x3e: width = 4u; caller = "bhMaskStart"; break;
    case 0x3f: width = 4u; caller = "bhLipStart"; break;
    default: return result;
    }
    if ((!fits(r, opcode_pc, width) && !event_castle_skip_instruction(r, opcode_pc, width)) ||
        r->pc != opcode_pc + width) return result;
    r->source_relative_failure = result;
    const unsigned record_offset = r->opcode >= 0x3cu && r->opcode <= 0x3fu ? 2u : 1u;
    fprintf(stderr, "Native boundary failure: boundary=event.face-control.prefix "
        "caller=%s pc=0x%x next_pc=0x%x opcode=0x%02x task=%d event=%u "
        "stage=%u room=%u case=%u generation=%llu record=%u consumed=%u result=%d "
        "cursor_or_control_request_prefix=retained replay=refused\n",
        caller, opcode_pc, r->pc, (unsigned)r->opcode, r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number, (unsigned)r->room_case,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
        (unsigned)r->data[opcode_pc + record_offset], width, result);
    return result;
}

/* Original2f consumes all four bytes before ETTY/flags/allocation. */
static int event_shadow_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->source_relative_failure || r->opcode != 0x2fu ||
        !fits(r, opcode_pc, 4u) || r->pc != opcode_pc + 4u) return result;
    r->source_relative_failure = result;
    fprintf(stderr, "Native boundary failure: boundary=event.shadow.prefix caller=bhInitSetKage "
        "pc=0x%x next_pc=0x%x task=%d record=%u selector=%u result=%d "
        "consumed_cursor_or_flag_or_allocation_prefix=retained replay=refused\n",
        opcode_pc, r->pc, r->task, (unsigned)r->data[opcode_pc+1u],
        (unsigned)r->data[opcode_pc+2u], result);
    return result;
}

/* 143 can fail after the opcode or a parent/task/child prefix.
 * 147 reaches its mode owner after consuming the opcode and selector. */
static int event_subcontrol_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->source_relative_failure || r->opcode != 0x67u ||
        !fits(r, opcode_pc, 2u) || r->pc <= opcode_pc) return result;
    const unsigned selector = r->data[opcode_pc + 1u];
    if (selector == 143u) {
        if (!fits(r, opcode_pc, 6u) || r->pc > opcode_pc + 6u) return result;
    } else if (selector != 147u || !fits(r, opcode_pc, 8u) || r->pc != opcode_pc + 2u) {
        return result;
    }
    r->source_relative_failure = result;
    fprintf(stderr, "Native boundary failure: boundary=event.sub%u.prefix caller=bhSubCtr/Sub_controll%u "
        "pc=0x%x next_pc=0x%x task=%d event=%u stage=%u room=%u case=%u "
        "generation=%llu consumed=%u result=%d accepted_prefix=retained replay=refused\n",
        selector, selector, opcode_pc, r->pc, r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number, (unsigned)r->room_case,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
        r->pc - opcode_pc, result);
    return result;
}

/* Both object-parent setters publish their own scalar fields. Retain the
 * consumed cursor on refusal; pre-consumption truncation never locks. */
static int event_object_link_prefix_result(RecvxEventRuntime *r, uint32_t opcode_pc, int result)
{
    if (result >= 0 || r->source_relative_failure ||
        (r->opcode != 0x52u && r->opcode != 0x59u) || !fits(r, opcode_pc, 12u) ||
        r->pc < opcode_pc + (r->opcode == 0x52u ? 2u : 3u) ||
        r->pc > opcode_pc + 12u) return result;
    r->source_relative_failure = result;
    fprintf(stderr, "Native boundary failure: boundary=event.object-parent-link.prefix "
        "caller=bhObjLinkSetObjItem/bhObjLinkSetObjObj pc=0x%x next_pc=0x%x opcode=0x%02x "
        "task=%d event=%u stage=%u room=%u case=%u generation=%llu parent=%u child=%u "
        "result=%d consumed_cursor_or_link_prefix=retained replay=refused\n",
        opcode_pc, r->pc, (unsigned)r->opcode, r->task,
        r->task >= 0 && r->task < 16 ? (unsigned)r->tasks[r->task].event_id : 0u,
        (unsigned)r->stage, (unsigned)r->room_number, (unsigned)r->room_case,
        (unsigned long long)(r->room ? r->room->actor_graph_generation : 0u),
        (unsigned)r->data[opcode_pc + 1u], (unsigned)r->data[opcode_pc + 2u], result);
    return result;
}

/* These controls touch only task/branch/cursor or borrowed flag words.
 * Keep all operand/resource checks in their existing dispatch. Ewhile is
 * task-only here when its nested condition reads only flags or player status;
 * camera/frame/movie and side-effecting predicates retain their own owner. */
static int event_task_control_owned(const RecvxEventRuntime *r)
{
    switch (r->opcode) {
    case 0x00: case 0x01: case 0x02: case 0x03: case 0x04:
    case 0x14: case 0x8a: case 0xae: case 0xbc:
    case 0xfa: case 0xfb: case 0xfc: case 0xfe:
        return 1;
    case 0xf3: case 0xfd: {
        if (r->task < 0 || r->task >= 16) return 0;
        const RecvxEventTask *task = &r->tasks[r->task];
        if (!task->loop_depth || task->loop_depth > RECVX_EVENT_LOOP_CAPACITY) return 0;
        const unsigned depth = task->loop_depth - 1u;
        const uint32_t condition_pc = task->loop_condition[depth];
        if (task->loop_kind[depth] != EVENT_LOOP_WHILE || !fits(r, condition_pc, 1u))
            return 0;
        const uint8_t opcode = r->data[condition_pc];
        return opcode == 0x04u || opcode == 0x8au;
    }
    default: return 0;
    }
}

static int execute_with_actor_owner(RecvxEventRuntime *r)
{
    if(r->source_relative_failure)return r->source_relative_failure;
    if (event_task_control_owned(r)) return execute(r);
    /* The map request updates live SYS parameters and callback flags. */
    if (r->opcode == 0xa0u) return execute(r);
    /* Inventory capacity is read-only SYS state with its own cursor lock. */
    if (r->opcode == 0x4du) return execute(r);
    /* Inventory writes use live SYS banks and their own consumed-prefix lock. */
    if (r->opcode == 0x31u || r->opcode == 0xbfu || r->opcode == 0xc2u)
        return execute(r);
    /* Fixed CUT has its own CAM/SYS/source continuation, no actor publication. */
    if (r->opcode == 0x2au) {
        const uint32_t opcode_pc = r->pc;
        return event_camera_prefix_result(r, opcode_pc, execute(r));
    }
    /* Pending item-use tests/retirement own no actor fields. */
    if (r->opcode == 0x0fu || r->opcode == 0x10u) return execute(r);
    /* Player look writes the live EXP1 directly and consumes its own failure prefix. */
    if (r->opcode == 0x40u || r->opcode == 0x41u) return execute(r);
    /* Ambient writes belong only to the current room, with their own prefix lock. */
    if (r->opcode == 0x44u) return execute(r);
    /* Fog color has only SYS writes; keep its own source prefix transaction. */
    if (r->opcode == 0x4cu) {
        const uint32_t opcode_pc = r->pc;
        return event_fog_prefix_result(r, opcode_pc, execute(r));
    }
    /* MIDI partition and object SE registration own only sound state and
     * their consumed cursor. Neither publishes an enemy snapshot. */
    if (r->opcode == 0x75u || r->opcode == 0x8bu) return execute(r);
    /* The ordinary object setter publishes its own scalar and cursor. */
    if (r->opcode == 0x9du || r->opcode == 0xafu) return execute(r);
    /* Source waits and task termination touch only task/cursor state.
     * Keep their yield before unrelated actor snapshot/publication admission. */
    if (r->opcode == 0xf8u || r->opcode == 0xf9u || r->opcode == 0xffu)
        return execute(r);
    /* These original controls only touch task/cursor state. Dispatch owns
     * operand/task checks and the Player mode0 difference. */
    if ((r->opcode == 0x69u || r->opcode == 0x64u || r->opcode == 0x67u) &&
        fits(r, r->pc, 2u)) {
        const unsigned selector = r->data[r->pc + 1u];
        if ((r->opcode == 0x69u && (selector == 0u || selector == 5u || selector == 6u ||
                selector == 12u || selector == 13u || selector == 26u || selector == 27u)) ||
            (r->opcode == 0x64u && (selector == 0u || selector == 12u ||
                selector == 13u || selector == 139u)) ||
            (r->opcode == 0x67u && selector == 139u))
            return execute(r);
    }
    /* 147 publishes only its selected enemy's mode and type fields. */
    if (r->opcode == 0x67u && fits(r, r->pc, 2u) && r->data[r->pc + 1u] == 147u)
        return execute(r);
    /* Sub128 on an ordinary object publishes its own source fields. */
    if (r->opcode == 0x67u && fits(r, r->pc, 2u) && r->data[r->pc + 1u] == 128u &&
        selected_work_task(r) < 16u && r->tasks[selected_work_task(r)].work_kind == 2u)
        return execute(r);
    /* Player128 on an ordinary object or effect owns no enemy snapshot or
     * publication. Its reached owner/bank failures use the same prefix lock. */
    if (r->opcode == 0x64u && fits(r, r->pc, 2u) &&
        r->data[r->pc + 1u] == 128u && selected_work_task(r) < 16u &&
        (r->tasks[selected_work_task(r)].work_kind == 4u ||
         r->tasks[selected_work_task(r)].work_kind == 2u)) {
        const uint32_t opcode_pc = r->pc;
        return event_player_reset_prefix_result(r, opcode_pc, execute(r));
    }
    const uint32_t pc = r->pc;
    if (r->opcode == 0x9cu) return event_motion_prefix_result(r, pc, execute(r));
    int source_node = 0;
    uint32_t framecheck_loop_pc = UINT32_MAX;
    uint32_t movie_loop_pc = UINT32_MAX;
    /* Common44 publishes its selected work. Ordinary Common36 writes
     * the room pose. Neither needs an unrelated enemy snapshot. */
    if (r->opcode == 0x69u && r->task < 16 &&
        selected_work_task(r) < 16u && fits(r, r->pc, 2u)) {
        const RecvxEventTask *task = &r->tasks[selected_work_task(r)];
        const unsigned selector = r->data[pc + 1u];
        if (selector == 44u)
            return event_interpolation_prefix_result(r, pc, execute(r));
        source_node = task->work_kind <= 1u && r->room && r->room->actor_graph_owner &&
            (selector == 8u || selector == 9u || selector == 17u || selector == 18u ||
             selector == 19u || selector == 22u || selector == 36u);
        /* Source root writes publish their own accepted scalar prefix. */
        if (task->work_kind == 1u &&
            (r->data[r->pc + 1u] == 7u || r->data[r->pc + 1u] == 11u))
            return execute(r);
        if (task->work_kind == 2u && r->data[r->pc + 1u] == 36u &&
            !event_bound_transform(r, task->work_index))
            return execute(r);
    }
    /* Battle services publish SYS directly and never borrow an actor snapshot. */
    if ((r->opcode >= 0xcdu && r->opcode <= 0xcfu) || r->opcode == 0xd3u)
        return execute(r);
    if ((r->ranking_pending || r->battle_exit) && r->opcode == 0xffu) return execute(r);
    /* B1 publishes its source angle itself, including nested While calls. */
    if (r->opcode == 0xb1u) return execute(r);
    /* Model-set publishes its own reached fields. Unrelated actor validation
     * must not reject a legal inactive target or an unknown-kind no-op. */
    if (r->opcode == 0x24u) return event_model_set_prefix_result(r, pc, execute(r));
    if (r->opcode == 0x2fu) return event_shadow_prefix_result(r, pc, execute(r));
    if ((r->opcode == 0xfdu || r->opcode == 0xf3u) && r->task >= 0 && r->task < 16) {
        const RecvxEventTask *task = &r->tasks[r->task];
        if (task->loop_depth && task->loop_depth <= RECVX_EVENT_LOOP_CAPACITY) {
            const unsigned depth = task->loop_depth - 1u;
            if (task->loop_kind[depth] == EVENT_LOOP_WHILE &&
                fits(r, task->loop_condition[depth], 1u) &&
                r->data[task->loop_condition[depth]] == 0xb1u) return execute(r);
            if (task->loop_kind[depth] == EVENT_LOOP_WHILE &&
                fits(r, task->loop_condition[depth], 6u) &&
                r->data[task->loop_condition[depth]] == 0x38u &&
                r->data[task->loop_condition[depth] + 1u] <= 2u)
                framecheck_loop_pc = task->loop_condition[depth];
            if (task->loop_kind[depth] == EVENT_LOOP_WHILE &&
                fits(r, task->loop_condition[depth], 6u) &&
                r->data[task->loop_condition[depth]] == 0x9bu)
                movie_loop_pc = task->loop_condition[depth];
        }
    }
    /* These effect setters resolve their own work and lock a consumed refusal. */
    if (r->opcode == 0xd2u || r->opcode == 0xaau) return execute(r);
    /* These complete source transactions publish only derived scalar views. */
    if(r->opcode==0x1bu || r->opcode==0x2du || r->opcode==0x30u || r->opcode==0x3au || r->opcode==0x43u || r->opcode==0x52u || r->opcode==0x59u || r->opcode==0x66u || r->opcode==0x6fu || r->opcode==0x96u || r->opcode==0x97u || r->opcode==0xa3u || r->opcode==0xadu || r->opcode==0xb0u)
        return execute(r);
    if (!r->room || !r->room->actor_graph_owner || !r->room->enemy_pool_count) {
        int result = event_player_flags_prefix_result(r, pc,
            event_interpolation_prefix_result(r, pc,
            event_light_prefix_result(r, pc,
            event_cam_info_prefix_result(r, pc,
            event_source_node_prefix_result(r, pc, source_node, execute(r))))));
        result = event_sv8_prefix_result(r, pc, result);
        result = event_bgse_on_prefix_result(r, pc, result);
        result = event_collision_writer_prefix_result(r, pc, result);
        result = event_player_item_check_prefix_result(r, pc, result);
        result = event_enemy_death_prefix_result(r, pc, result);
        result = event_subcontrol_prefix_result(r, pc, result);
        result = event_movie_prefix_result(r, pc, result);
        result = event_skip_set_prefix_result(r, pc, result);
        result = event_enemy_link_prefix_result(r, pc, result);
        result = event_shadow_prefix_result(r, pc, result);
        result = event_face_control_prefix_result(r, pc, result);
        result = event_easyse_prefix_result(r, pc, result);
        result = event_setdispobj_prefix_result(r, pc, result);
        result = event_framecheck_prefix_result(r, pc, result);
        result = event_deferred_bgm_prefix_result(r, pc, result);
        result = event_bgmex_prefix_result(r, pc, result);
        result = event_foot_prefix_result(r, pc, result);
        result = event_voice_prefix_result(r, pc, result);
        result = event_player_position_prefix_result(r, pc, result);
        result = event_player_stand_prefix_result(r, pc, result);
        result = event_player_script_mode_prefix_result(r, pc, result);
        result = event_player_reset_prefix_result(r, pc, result);
        result = event_message_end_prefix_result(r, pc, result);
        result = event_sound_stop_prefix_result(r, pc, result);
        result = event_fade_prefix_result(r, pc, result);
        result = event_player_link_prefix_result(r, pc, result);
        result = event_set_flag_prefix_result(r, pc, result);
        result = event_player_loadwork_prefix_result(r, pc, result);
        return event_def_model_prefix_result(r, pc,
            event_initcam_prefix_result(r, pc,
            event_effect_mode_prefix_result(r, pc,
            event_heffect_prefix_result(r, pc,
            event_model_set_prefix_result(r, pc, event_cine_prefix_result(r, pc,
                event_camera_prefix_result(r, pc, event_stair_prefix_result(r, pc,
                    event_fog_prefix_result(r, pc, event_item_trigger_result(r, pc,
                        event_model47_result(r, pc, event_motion_prefix_result(r, pc, result))))))))))));
    }
    const unsigned count = r->room->enemy_pool_count;
    if (count > RECVX_ROOM_RUNTIME_MAX_ENEMIES) return -1;
    RecvxRoomActorState *actors = malloc(count * sizeof(*actors));
    RecvxRoomEntityState *entities = malloc(count * sizeof(*entities));
    if (!actors || !entities) {
        free(actors); free(entities);
        snprintf(r->error, sizeof(r->error), "event actor snapshot allocation failed");
        return -2;
    }
    memcpy(actors, r->room->actor_state, count * sizeof(*actors));
    memcpy(entities, r->room->enemy_state, count * sizeof(*entities));
    int result = execute(r);
    const int framecheck_loop_accepted = result >= 0 && framecheck_loop_pc != UINT32_MAX;
    const int movie_loop_accepted = result >= 0 && movie_loop_pc != UINT32_MAX;
    const RecvxEventTask *owner_task = &r->tasks[selected_work_task(r)];
    const int source_motion = r->opcode == 0x69 && owner_task->work_kind == 1 &&
        owner_task->work_index < r->room->enemy_pool_count &&
        fits(r, pc, 8) && (r->data[pc + 1u] == 34u ||
        (r->data[pc + 1u] == 24u && r->data[pc + 3u] <= 3u) ||
        (r->data[pc + 1u] == 25u && r->data[pc + 3u] == 1u));
    if (result >= 0 && !source_motion && recvx_room_actor_graph_event_changes(r->room,
            actors, entities, count, r->error, sizeof(r->error))) result = -2;
    if (result >= 0 && r->opcode == 0x69 && fits(r, pc, 2)) {
        const unsigned selector = r->data[pc + 1u];
        const RecvxEventTask *task = &r->tasks[selected_work_task(r)];
        const int evaluated_motion = (selector == 24 || selector == 34) &&
            fits(r, pc, 8) && r->data[pc + 6u] == 0;
        if (task->work_kind == 1 && !source_motion && (evaluated_motion && selector!=34) &&
            recvx_room_actor_graph_event_model(r->room, task->work_index,
                r->error, sizeof(r->error))) result = -2;
    }
    free(actors); free(entities);
    result = event_framecheck_loop_prefix_result(r, pc, framecheck_loop_pc, framecheck_loop_accepted, result);
    result = event_movie_loop_prefix_result(r, pc, movie_loop_pc, movie_loop_accepted, result);
    result = event_sv8_prefix_result(r, pc, result);
    result = event_bgse_on_prefix_result(r, pc, result);
    result = event_collision_writer_prefix_result(r, pc, result);
    result = event_player_item_check_prefix_result(r, pc, result);
    result = event_enemy_death_prefix_result(r, pc, result);
    result = event_subcontrol_prefix_result(r, pc, result);
    result = event_movie_prefix_result(r, pc, result);
    result = event_skip_set_prefix_result(r, pc, result);
    result = event_enemy_link_prefix_result(r, pc, result);
    result = event_shadow_prefix_result(r, pc, result);
    result = event_face_control_prefix_result(r, pc, result);
    result = event_easyse_prefix_result(r, pc, result);
    result = event_setdispobj_prefix_result(r, pc, result);
    result = event_framecheck_prefix_result(r, pc, result);
    result = event_deferred_bgm_prefix_result(r, pc, result);
    result = event_bgmex_prefix_result(r, pc, result);
    result = event_foot_prefix_result(r, pc, result);
    result = event_voice_prefix_result(r, pc, result);
    result = event_player_position_prefix_result(r, pc, result);
    result = event_player_stand_prefix_result(r, pc, result);
    result = event_player_script_mode_prefix_result(r, pc, result);
    result = event_player_reset_prefix_result(r, pc, result);
    result = event_message_end_prefix_result(r, pc, result);
    result = event_sound_stop_prefix_result(r, pc, result);
    result = event_fade_prefix_result(r, pc, result);
    result = event_player_link_prefix_result(r, pc, result);
    result = event_set_flag_prefix_result(r, pc, result);
    result = event_player_loadwork_prefix_result(r, pc, result);
    result = event_player_flags_prefix_result(r, pc, result);
    result = event_interpolation_prefix_result(r, pc, result);
    result = event_light_prefix_result(r, pc, result);
    result = event_cam_info_prefix_result(r, pc, result);
    result = event_source_node_prefix_result(r, pc, source_node, result);
    return event_def_model_prefix_result(r, pc,
        event_initcam_prefix_result(r, pc,
        event_effect_mode_prefix_result(r, pc,
        event_heffect_prefix_result(r, pc,
        event_model_set_prefix_result(r, pc, event_cine_prefix_result(r, pc,
            event_camera_prefix_result(r, pc, event_stair_prefix_result(r, pc,
                event_fog_prefix_result(r, pc, event_item_trigger_result(r, pc,
                    event_model47_result(r, pc, event_motion_prefix_result(r, pc, result))))))))))));
}

#ifdef RECVX_EVENT_SOURCE_SPIKE
/* A separate validation target reuses leaves without invoking this file's
 * scheduler or branch unwinder. Production does not export this hook. */
int recvx_event_source_leaf(RecvxEventRuntime *r)
{
    return execute_with_actor_owner(r);
}
#endif

int recvx_event_resume(RecvxEventRuntime *r, unsigned budget)
{
    if (!r || !r->data) return RECVX_EVENT_INVALID;
    /* A consumed failing instruction may end at size. Honor its room lock
     * before fetching another opcode or clearing the accepted failure text. */
    if (r->source_relative_failure)
        return r->source_relative_failure == -2 ? RECVX_EVENT_REQUIRED : RECVX_EVENT_INVALID;
    if (r->room_case_owner) r->room_case = *r->room_case_owner;
    if (r->task < -1 || r->task >= 16 || r->current_work_task >= 16)
        return invalid(r, "event task owner out of bounds");
    r->error[0] = 0;
    for (unsigned step = 0; step < budget; ++step) {
        if (!fits(r, r->pc, 1) && !event_castle_skip_instruction(r, r->pc, 1u))
            return invalid(r, "event instruction out of bounds");
        r->opcode = r->data[r->pc];
        const uint32_t diagnostic_pc=r->pc;
        const uint16_t saver_before=r->diagnostic_screen_saver_mode ?
            *r->diagnostic_screen_saver_mode : 0;
        const uint32_t player_status_before = r->player_status_flags ?
            *r->player_status_flags : 0;
        const int result = execute_with_actor_owner(r);
        if (result>=0 && r->player_status_flags && recvx_actor_player_full_hp())
            *r->player_status_flags &= ~(unsigned)RECVX_POISON_MASK;
        if (r->instruction_trace)
            r->instruction_trace(r->instruction_trace_context, r->task,
                                 r->task >= 0 && r->task < 16 ?
                                     r->tasks[r->task].event_id : 0u,
                                 diagnostic_pc, r->opcode, result, r->pc);
        if(r->diagnostic_screen_saver_mode && *r->diagnostic_screen_saver_mode!=saver_before) {
            fprintf(stderr,"Event unrelated owner changed: task=%d event=%u pc=0x%x opcode=0x%02x "
                "screen_saver=%u->%u result=%d\n",r->task,
                r->task>=0 && r->task<16 ? r->tasks[r->task].event_id : 0,
                diagnostic_pc,r->opcode,(unsigned)saver_before,
                (unsigned)*r->diagnostic_screen_saver_mode,result);
        }
        if (r->player_status_flags && *r->player_status_flags != player_status_before) {
            fprintf(stderr,"Event player status transition: task=%d event=%u pc=0x%x opcode=0x%02x "
                "stflg=0x%08x->0x%08x result=%d\n",r->task,
                r->task>=0 && r->task<16 ? r->tasks[r->task].event_id : 0,
                diagnostic_pc,r->opcode,(unsigned)player_status_before,
                (unsigned)*r->player_status_flags,result);
        }
        if (result == -1) {
            if (r->error[0]) return RECVX_EVENT_INVALID;
            return invalid(r, "invalid event operand/control flow");
        }
        if (result == -2) {
            if (!r->error[0])
                snprintf(r->error, sizeof(r->error),
                         "event opcode 0x%02x at EVT+0x%x (RDT+0x%x)",
                         r->opcode, r->pc, r->room_offset+r->pc);
            return RECVX_EVENT_REQUIRED;
        }
        ++r->instructions;
        if (!result) {
            if (r->branch_depth > 0) {
                if (r->branch_cursor < 4 || !fits(r, r->branch_cursor-4, 1))
                    return invalid(r, "event branch target out of bounds");
                r->pc = r->branch_cursor-4;
                r->branch_cursor -= 4;
                --r->branch_depth;
            } else {
                if (r->task >= 0 && r->task < 16) r->tasks[r->task].pc = r->pc;
                return RECVX_EVENT_DONE;
            }
        }
    }
    snprintf(r->error, sizeof(r->error), "event instruction budget at EVT+0x%x", r->pc);
    return RECVX_EVENT_BUDGET;
}

int recvx_event_schedule(RecvxEventRuntime *r, int enabled, unsigned budget)
{
    if (!r || !r->data) return RECVX_EVENT_INVALID;
    if (!enabled) return RECVX_EVENT_DONE;
    int timer_advanced = 0;
    for (int task = 0; task < 16; ++task) {
        r->current_work_task = (uint8_t)task;
        if (!r->tasks[task].active) continue;
        if (!timer_advanced) {
            ++r->timer;
            if (recvx_game_event_timer_tick(&r->event_timer))
                return RECVX_EVENT_INVALID;
            timer_advanced = 1;
        }
        r->task = task;
        r->pc = r->tasks[task].pc;
        if ((r->tasks[task].event_id == 32 &&
             (r->pc == 0x1b2cu || r->pc == 0x1b30u || r->pc == 0x1b40u ||
              r->pc == 0x1b50u || r->pc == 0x1b52u)) ||
            (r->tasks[task].event_id == 31 && r->pc >= 0x1aaau && r->pc < 0x1b00u) ||
            r->tasks[task].event_id == 36 || r->tasks[task].event_id == 37) {
            if (fits(r, r->pc, 1))
                if(r->trace_arms_check)fprintf(stderr, "Event task resume: task=%d event=%u pc=0x%x opcode=0x%02x timer=%u\n",
                        task, r->tasks[task].event_id, r->pc, r->data[r->pc], r->timer);
        }
        const int result = recvx_event_resume(r, budget);
        r->tasks[task].pc = r->pc;
        if (result != RECVX_EVENT_DONE || r->battle_exit || r->ranking_pending) return result;
    }
    return RECVX_EVENT_DONE;
}
