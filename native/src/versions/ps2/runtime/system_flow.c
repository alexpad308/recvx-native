#include "versions/ps2/runtime/system_flow_host.h"
#include "versions/ps2/runtime/frame_tail.h"
#include "versions/ps2/runtime/title_media.h"
#include "versions/ps2/runtime/game_pad_host.h"
#include "versions/ps2/runtime/screen_fade.h"
#include "versions/ps2/runtime/monitor.h"
#include "versions/ps2/runtime/game_sound.h"
#include "versions/ps2/runtime/sound_monitor.h"
#include "versions/ps2/content/voice_adx.h"
#include "versions/ps2/content/bgm_adx.h"
#include "versions/ps2/runtime/background.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <time.h>
#ifndef RECVX_DISTRIBUTION
static clock_t profile_now(void) { return clock(); }
#endif

_Static_assert(sizeof(((RecvxTitleSystem *)0)->typ_md0) == 2 &&
                   offsetof(RecvxTitleSystem, typ_md1) == offsetof(RecvxTitleSystem, typ_md0) + 2,
               "Original typ_md pair must remain adjacent uint16 fields");
unsigned int Ps2_sys_cnt;
static int last_title_result;
static int requested_title_result;
static int trace_enabled;
static unsigned isolated_ticks;
static int current_slot = -1;
static unsigned task_resume_slot;
static unsigned task_waiting;
static const char *current_task;
static const char *trace_scope = "isolated_title";
static int subtitle_startup_reported;
static RecvxFrameClock frame_clock;
static uint64_t play_vblanks;
static uint64_t loading_vblanks;
uint64_t recvx_system_loading_vblanks(void) { return loading_vblanks; }
uint64_t recvx_system_play_vblanks(void) { return play_vblanks; }
typedef struct RecvxFrameRuntime
{
    unsigned peripheral_samples;
    unsigned sync_calls;
    unsigned draw_calls;
    unsigned clear_calls;
    unsigned present_calls;
    unsigned vsync_calls;
    unsigned display_buffer;
} RecvxFrameRuntime;
static RecvxFrameRuntime frame_runtime;
/* Required implementation: PS2_jikken samples the already completed host pad
 * snapshot. It must not call recvx_pad_tick(), which belongs to the Pad task
 * and would advance edge/repeat state twice in one game frame. A disconnected
 * controller is a valid empty sample for this source call; later gameplay code
 * remains responsible for deciding whether input is required. */
static int recvx_frame_peripheral(void *context, const RecvxFrameClock *clock)
{
    (void)clock;
    RecvxFrameRuntime *runtime = (RecvxFrameRuntime *)context;
    const PDS_PERIPHERAL *peripheral = recvx_pad_peripheral();
    if (!runtime)
        return 0;
    ++runtime->peripheral_samples;
    recvx_system_frame_log("Frame peripheral sample: connected=%s on=0x%08x press=0x%08x\n",
            peripheral ? "true" : "false", peripheral ? peripheral->on : 0u,
            peripheral ? peripheral->press : 0u);
    return 1;
}

static int recvx_frame_sync_path(void *context, const RecvxFrameClock *clock)
{
    (void)clock;
    RecvxFrameRuntime *runtime = (RecvxFrameRuntime *)context;
    if (!runtime)
        return 0;
    ++runtime->sync_calls;
    /* Safe no-op for the current startup boundary: no native render/DMA work
     * is queued by the tasks reached so far. A future producer must register a
     * real queue flush here rather than silently extending this assumption. */
    recvx_system_frame_log("Frame SyncPath: host barrier=empty call=%u\n", runtime->sync_calls);
    return 1;
}

static int recvx_frame_draw_ot(void *context, const RecvxFrameClock *clock)
{
    (void)clock;
    RecvxFrameRuntime *runtime = (RecvxFrameRuntime *)context;
    if (!runtime)
        return 0;
    ++runtime->draw_calls;
    /* Safe no-op for the current startup boundary: no PS2 OT/DMA packets are
     * submitted by the reached tasks. A non-empty native queue must be routed
     * through the renderer adaptor before this callback is expanded. */
    recvx_system_frame_log("Frame Ps2DrawOTag: host OT empty pass=%u\n", runtime->draw_calls);
    return 1;
}

static int recvx_frame_clear_ot(void *context, const RecvxFrameClock *clock)
{
    (void)clock;
    RecvxFrameRuntime *runtime = (RecvxFrameRuntime *)context;
    if (!runtime)
        return 0;
    ++runtime->clear_calls;
    /* Safe no-op for the current empty native OT. The queue is still observed
     * through DrawOT; this callback only completes the source clear boundary. */
    recvx_system_frame_log("Frame Ps2ClearOT: host OT reset pass=%u\n", runtime->clear_calls);
    return 1;
}

static int recvx_frame_eor(void *context, const RecvxFrameClock *clock)
{
    (void)context;
    (void)clock;
    const PDS_PERIPHERALINFO *info = recvx_pad_peripheral_info();
    if (!info)
        return 0;
    ++sys->eor_ct;
    /* Source bhControlEOR publishes the complete 1024-word palbuf before
     * pad publication. The host consumer receives sparse validity explicitly;
     * it must not invent colors for words absent from the observed source. */
    if (sys->gm_flg & 0x4u) {
        if (recvx_monitor_publish_palette())
            recvx_title_required("bhControlEOR palette upload");
        else {
            sys->gm_flg &= ~0x4u;
            recvx_system_frame_log("Frame EOR palette published: known=%u/1024\n",
                    (unsigned)0);
        }
    }
    pd_port = (info->type & 1u) ? 0 : -1;
    sys->pad_port = pd_port;
    /* Source bhControlEOR returns immediately while any of these task bits is
     * not suppressed. Once the gates are active, it still returns without a
     * renderer service when no palette, background-color, or fog transition
     * is pending. Keep that source condition visible so a normal attached
     * room can reach the Game/Event task slots. */
    const unsigned gated = 0x200u | 0x400u | 0x800u | 0x1000u | 0x4000u |
                           0x8000u | 0x10000u | 0x20000u;
    if ((sys->ts_flg & gated) == gated && !(sys->ts_flg & 0x80u)) {
        const int old_count = sys->bcl_ct;
        const unsigned old_flags = sys->gm_flg;
        const int result = recvx_background_eor(sys->ts_flg, &sys->gm_flg, &sys->bcl_ct,
                                                 recvx_monitor_publish_background, NULL);
        if (result) recvx_title_required(result == 2 ? "bhControlEOR malformed background state" :
                                            "bhControlEOR background color transition");
        if (old_flags & 0x8000u)
            fprintf(stderr,"Frame EOR background: count=%d->%d gm=0x%08x selected=%s\n",
                    old_count,sys->bcl_ct,sys->gm_flg,old_count ? "false" : "true");
        if (sys->gm_flg & (0x200000u | 0x10u)) {
            const int fog=recvx_monitor_eor_fog();
            if (fog) recvx_title_required(fog==2 ? "bhControlEOR malformed fog state" : "bhControlEOR fog state");
        }
    }
    recvx_system_frame_log("Frame EorFunc: eor_ct=%d pad_port=%d\n", sys->eor_ct, sys->pad_port);
    return 1;
}

static int recvx_frame_vblank(void *context, const RecvxFrameClock *clock)
{
    (void)context;
    (void)clock;
    /* ps2_NaSystem.c::vsync_func counts play time per interrupt, including
     * suppressed Game tasks. The existing host frame emits two VBlanks. */
    if ((sys->tk_flg & 0x80u) && (sys->gm_flg & 0x80000000u) &&
        sys->save_time < 216000000) {
        ++sys->save_time;
        ++play_vblanks;
        if(recvx_monitor_room_read_waiting())++loading_vblanks;
    }
    /* Source vsync_func increments the interrupt-side counter before calling
     * ExitHandler. Host ExitHandler is a safe no-op at this boundary: no
     * asynchronous EE/IOP thread is installed yet. */
    recvx_system_frame_log("Frame vsync_func: vblank=%llu\n",
            (unsigned long long)clock->vblanks);
    return 1;
}

static int recvx_frame_present(void *context, const RecvxFrameClock *clock)
{
    (void)clock;
    RecvxFrameRuntime *runtime = (RecvxFrameRuntime *)context;
    if (!runtime)
        return 0;
    ++runtime->present_calls;
    runtime->display_buffer = (runtime->display_buffer + 1u) & 1u;
    /* Temporary host boundary: the native scheduler has no renderer context
     * attached to this service yet, so this records the source buffer flip but
     * does not claim a desktop Present. */
    recvx_system_frame_log("Frame PS2_swap/sceGsSwapDBuffDc: buffer=%u present=%u\n",
            runtime->display_buffer, runtime->present_calls);
    return 1;
}

static int recvx_frame_vsync(void *context, const RecvxFrameClock *clock)
{
#ifndef RECVX_DISTRIBUTION
    static unsigned profile_count;
    static double sound_ms;
    const char *profile_value=getenv("RECVX_GAME_TICK_PROFILE");
    const int profiling=profile_value && !strcmp(profile_value,"1");
    const clock_t sound_start=profiling ? profile_now() : 0;
#endif
    RecvxFrameRuntime *runtime = (RecvxFrameRuntime *)context;
    if (!runtime)
        return 0;
    /* Ps2SwapDBuff -> VsyncFunc -> bhControlVSync -> ExecSoundSynchProgram.
     * Once after the swap, independent of task21's mask. This is only the
     * implemented host sound state subset, not a completed sound driver init. */
    const int sound_result = recvx_game_sound_tick();
    recvx_system_frame_log("Frame sound sync: frame=%llu boundary=VsyncFunc result=%d "
            "scope=host-controls midi_backend=required\n",
            (unsigned long long)(clock->frames + 1), sound_result);
    if (sound_result != 0)
        recvx_title_required(sound_result == -2 ?
            "VsyncFunc sound control malformed" : "VsyncFunc sound control required");
#ifndef RECVX_DISTRIBUTION
    const clock_t sound_end=profiling ? profile_now() : 0;
    if(profiling) {
        sound_ms+=(sound_end-sound_start)*1000.0/CLOCKS_PER_SEC;
        if(++profile_count==120u) {
            fprintf(stderr,"Frame audio profile: room=%d/%d samples=%u sound_controls_and_streams_ms=%.3f\n",
                sys->stg_no,sys->rom_no,profile_count,sound_ms/profile_count);
            profile_count=0;sound_ms=0;
        }
    }
#endif
    /* sync.c::bhControlVSync advances stv_tm once after sound, independently
     * of the play-time gate and ts_flg. Event bit3 uses source MSB numbering. */
    if ((sys->tk_flg & 0x80u) && (sys->event_flags[0] & 0x10000000u) &&
        sys->standby_time < 216000000)
        ++sys->standby_time;
    /* Original display countdown is 60-Hz units, decremented by two at
     * this one 30-Hz VsyncFunc boundary, including suppressed Game tasks. */
    if(!sys->countdown_reloading && (sys->tk_flg&0x80u) && (sys->sp_flg&0x200u) && sys->evt_tim &&
       !(sys->ss_flg&0x80000000u)) {
        sys->evt_tim-=2;
        const unsigned bit=sys->evt_tmd==1?69u:sys->evt_tmd==2?67u:70u;
        if(sys->evt_tmd>=1 && sys->evt_tmd<=3 &&
           !(sys->event_flags[bit/32u]&(0x80000000u>>(bit%32u))))
            sys->evt_tmd=sys->evt_tim=0;
    }
    ++runtime->vsync_calls;
    recvx_system_frame_log("Frame VsyncFunc: count=%u\n", runtime->vsync_calls);
    return 1;
}

/* Native frame boundaries. Sound state runs at VsyncFunc; renderer callbacks
 * above still report their limited host scope rather than PS2 DMA completion. */
static const RecvxFrameServices frame_services = {
    {recvx_frame_peripheral, recvx_frame_sync_path, recvx_frame_draw_ot, recvx_frame_clear_ot,
     recvx_frame_eor, recvx_frame_vblank, recvx_frame_present, recvx_frame_vsync},
    &frame_runtime};

int recvx_system_frame_diagnostics(void)
{
#ifdef RECVX_DISTRIBUTION
    return 0;
#else
    static int configured, full;
    if (!configured) {
        char *value = NULL; size_t length = 0;
        _dupenv_s(&value, &length, "RECVX_FRAME_TRACE");
        full = value && *value && strcmp(value,"0"); free(value); configured = 1;
    }
    return full || Ps2_sys_cnt < 4u || Ps2_sys_cnt % 120u == 0u;
#endif
}
void recvx_system_frame_log(const char *format, ...)
{
    if (!recvx_system_frame_diagnostics()) return;
    va_list args; va_start(args,format); vfprintf(stderr,format,args); va_end(args);
}

void recvx_system_trace_enable(int enabled)
{
    trace_enabled = enabled != 0;
}
static void trace_row(const char *event, const char *operation)
{
    if (strcmp(event,"required") && (!trace_enabled || !recvx_system_frame_diagnostics()))
        return;
    fprintf(stderr, "{\"mode\":\"task_trace\",\"scope\":\"%s\",\"frame\":%u,"
                    "\"isolated_tick\":%u,\"event\":\"%s\",\"slot\":%d,\"task\":\"%s\","
                    "\"tk_flg\":\"0x%08x\",\"ts_flg\":\"0x%08x\",\"adv_mode\":%d,"
                    "\"cursor0\":%d,\"cursor1\":%d,\"title_return\":%d,\"gm_mode\":%d,"
                    "\"mvi_no\":null,\"stg_no\":%d,\"rom_no\":%d,\"rcase\":%d,"
                    "\"player\":%d,\"required\":\"",
            trace_scope, Ps2_sys_cnt, isolated_ticks, event, current_slot,
            current_task ? current_task : "none", sys->tk_flg, sys->ts_flg, AdvWork.Mode,
            AdvWork.Cursor[0], AdvWork.Cursor[1], last_title_result, sys->gm_mode,
            sys->stg_no, sys->rom_no, sys->rcase, sys->ply_id);
    // Escape diagnostic strings so a service name cannot break JSONL.
    for (const unsigned char *p = (const unsigned char *)(operation ? operation : ""); *p; ++p)
    {
        if (*p == '"' || *p == '\\')
            fputc('\\', stderr);
        if (*p < 32)
            fprintf(stderr, "\\u%04x", (unsigned)*p);
        else
            fputc(*p, stderr);
    }
    fputs("\"}\n", stderr);
    fflush(stderr);
}
void recvx_system_trace_task(unsigned slot, const char *name, const char *event)
{
#ifndef RECVX_DISTRIBUTION
    static clock_t starts[32];
    static double elapsed[32];
    static unsigned samples[32];
    const char *profile=getenv("RECVX_GAME_TICK_PROFILE");
    if(profile && !strcmp(profile,"1") && slot<32u) {
        if(!strcmp(event,"enter")) starts[slot]=profile_now();
        else if(!strcmp(event,"return")) {
            elapsed[slot]+=(profile_now()-starts[slot])*1000.0/CLOCKS_PER_SEC;
            if(++samples[slot]==120u) {
                fprintf(stderr,"Task profile: room=%d/%d task=%s samples=120 mean_ms=%.3f\n",
                    sys->stg_no,sys->rom_no,name,elapsed[slot]/120.0);
                elapsed[slot]=0;samples[slot]=0;
            }
        }
    }
    /* No supported task currently changes this owner. Locate unexpected
     * writes at the next task boundary without clearing the failed state. */
    static unsigned short observed_saver_mode;
    static unsigned observed_special;
    if ((observed_special ^ sys->sp_flg) & 4u) {
        fprintf(stderr,"Item motion gate transition: previous_task=%s next_task=%s "
            "boundary=%s special=0x%08x->0x%08x frame=%u\n",
            current_task ? current_task : "none",name,event,
            observed_special,sys->sp_flg,Ps2_sys_cnt);
    }
    observed_special=sys->sp_flg;
    if (observed_saver_mode != sys->ssv_md0) {
        fprintf(stderr,"Screen saver mode transition observed: previous_task=%s next_task=%s "
            "boundary=%s mode=%u->%u frame=%u timer=%d\n",
            current_task ? current_task : "none",name,event,
            (unsigned)observed_saver_mode,(unsigned)sys->ssv_md0,
            Ps2_sys_cnt,sys->ssv_tim);
        observed_saver_mode=sys->ssv_md0;
    }
#endif
    current_slot = (int)slot;
    current_task = name;
    trace_row(event, NULL);
}
/* Never project arbitrary service text (paths, input or local errors)
 * into a crash report. Only these literal categories cross that boundary. */
static const char *required_service_category(const char *operation)
{
    static const struct { const char *prefix, *category; } services[] = {
        {"bhEasySESet PlayGameSe4Event", "event.se.play"},
        {"bhEasySESet", "event.se.target"},
        {"bhBgmOn", "event.bgm"},
        {"room.checkpoint.enemy-shot", "checkpoint.enemy-shot"},
        {"room MIDI bank binding", "room.bank"},
        {"native room checkpoint RDX", "checkpoint.rdx"},
        {"VsyncFunc sound control", "sound.vsync"},
        {"bhControlEOR", "frame.eor"},
        {"bhMainSequence fixed examine", "examine.fixed"},
        {"bhMainSequence message", "message.modal"},
        {"bhControlMessage", "message.control"},
        {"message pointer", "message.navigation"},
        {"bhCheckExmAtari", "examine.trigger"},
        {"bhControlPlayer", "player.control"},
        {"bhPlCtr", "player.event"},
        {"bhControlEvent", "event.control"},
        {"event ", "event.runtime"},
        {"bhCheckCut", "camera.cut"},
        {"bhControlActiveCamera", "camera.active"},
        {"bhControlCamera", "camera.control"},
        {"camera ", "camera.view"},
        {"room actor graph frame", "actor.frame"},
        {"Game requires a published room", "game.entry"},
        {"bhCheckSubTask", "game.subtask"},
        {"object entry parent", "object.parent"},
        {"object live controller", "object.type"},
        {"object stored-list", "object.list"},
        {"bhControlObjItm equipment", "object.equipment"},
        {"bhControlObjItm ordered item", "object.item"},
        {"bhControlObjItm", "object.control"},
        {"bhControlEffect", "effect.control"},
        {"Game draw", "game.draw"},
        {"Game source draw", "game.source"},
        {"Game full", "game.full"},
        {"Monitor case16", "room.arrival"},
        {"Monitor post-InitEvent sound", "room.sound"},
        {"bhStartDoorDemo departure", "door.departure"},
        {"bhControlDoor skipped BGM", "door.bgm"},
        {"player.sound", "player.sound"},
        {"bhControlDoor", "door.control"}
    };
    if (operation) {
        if (!strcmp(operation, "bhSysCallSndMonitor sound-bank request"))
            return recvx_sound_monitor_failure();
        for (size_t i = 0; i < sizeof(services) / sizeof(services[0]); ++i)
            if (!strncmp(operation, services[i].prefix, strlen(services[i].prefix)))
                return services[i].category;
    }
    return "unclassified";
}

/* The local release log has no detailed stderr stream. Capture only fixed
 * labels and scalars before the synchronous fatal sink and session close.
 * The published draw view can still point at the preceding event tick. */
static char required_context[192];

void recvx_system_capture_required(const char *operation)
{
    const RecvxEventRuntime *runtime = recvx_monitor_event_runtime();
    const int task = runtime ? runtime->task : -1;
    const unsigned event_id = runtime && task >= 0 && task < 16 ?
        runtime->tasks[task].event_id : UINT32_MAX;
    const char *service = required_service_category(operation);
    snprintf(required_context, sizeof(required_context),
        " service=%s sys_slot=%d evt_tick=%u evt_task=%d event=%u evt_pc=%x opcode=%02x bank3=%d entry=%u arrival=%u",
        service, current_slot, runtime ? runtime->timer : 0u, task, event_id,
        runtime ? runtime->pc : 0u, runtime ? (unsigned)runtime->opcode : 0u,
        recvx_system_sound_shot_bank_ready(3u), sys ? (unsigned)sys->pos_no : UINT32_MAX,
        recvx_monitor_arrival_flags());
}

const char *recvx_system_required_context(void)
{
    return required_context;
}

void recvx_system_trace_required(const char *operation)
{
    const RecvxEventRuntime *runtime = recvx_monitor_event_runtime();
    fprintf(stderr, "Native boundary failure: boundary=title.service caller=recvx_title_required "
        "reason=%s slot=%d room=%d/%d/%d generation=%llu frame=%u tick=%u task=%d "
        "script_pc=0x%x opcode=0x%02x flags=0x%08x status=0x%08x "
        "index=%u flag=%u event=%u result=%d\n",
        required_service_category(operation), current_slot,
        sys ? (int)sys->stg_no : -1, sys ? (int)sys->rom_no : -1, sys ? (int)sys->rcase : -1,
        (unsigned long long)recvx_monitor_room_generation(), Ps2_sys_cnt,
        runtime ? runtime->timer : 0u, runtime ? runtime->task : -1,
        runtime ? runtime->pc : 0u, runtime ? (unsigned)runtime->opcode : 0u,
        sys ? sys->tk_flg : 0u, sys ? sys->ts_flg : 0u,
        sys ? (unsigned)sys->pos_no : UINT32_MAX, recvx_monitor_arrival_flags(),
        runtime && runtime->task >= 0 && runtime->task < 16 ?
            (unsigned)runtime->tasks[runtime->task].event_id : UINT32_MAX,
        recvx_system_sound_shot_bank_ready(3u));
    if (sys) trace_row("required", operation);
}

unsigned recvx_system_task_resume_slot(void)
{
    if (task_resume_slot &&
        (!(sys->tk_flg & (1u << task_resume_slot)) ||
         (sys->ts_flg & (1u << task_resume_slot))))
        recvx_title_required("njUserMain suspended task mask changed");
    return task_resume_slot;
}
void recvx_system_task_set_resume_slot(unsigned slot)
{
    if (slot > 22u)
        recvx_title_required("njUserMain task resume slot");
    task_resume_slot = slot;
}
void recvx_system_task_waiting(void)
{
    if (current_slot != 7 || task_waiting)
        recvx_title_required("njUserMain Game WAITING owner");
    task_waiting = 1u;
}
int recvx_system_task_waiting_latched(void)
{
    return task_waiting != 0u;
}
void recvx_system_task_waiting_clear(void)
{
    task_waiting = 0u;
}
void recvx_system_task_continuation_retire(void)
{
    task_resume_slot = 0u;
    task_waiting = 0u;
}

void recvx_system_flow_reset(void)
{
    // Explicit isolated Title entry (as before), NOT a completed njUserInit.
    sys->tk_flg = 0x300008;
    sys->ts_flg = 0;
    sys->loop_ct = 1;
    sys->loop_now = 0;
    /* Source bhSysCallInit scalar producer, retained by the isolated entry. */
    sys->fog_cngct = (sys->ss_flg & 2u) ? 3 : 2;
    sys->fog_ct = 0;
    Ps2_sys_cnt = 0;
    last_title_result = 0;
    requested_title_result = 0;
    isolated_ticks = 0;
    trace_enabled = 0;
    current_slot = -1;
    recvx_system_task_continuation_retire();
    current_task = NULL;
    trace_scope = "isolated_title";
    subtitle_startup_reported = 0;
    memset(&frame_runtime, 0, sizeof(frame_runtime));
    play_vblanks=0;
    loading_vblanks=0;
    recvx_frame_clock_reset(&frame_clock);
}
int recvx_capture_title_result(void)
{
    last_title_result = requested_title_result ? requested_title_result : Adv_BioCvTitle();
    requested_title_result = 0;
    return last_title_result;
}
/* Fresh mounted session only. Use Firstmovie's original Load arm and
 * Typewriter task, without replaying any menu input or restoring live SYS. */
int recvx_system_open_typewriter_load(void)
{
    if(!sys || sys->tk_flg!=0x300008u || sys->ts_flg || last_title_result || isolated_ticks)return 0;
    requested_title_result=3;
    return recvx_system_title_tick()==3 && sys->tk_flg==0x308040u;
}

/* A result-menu choice arrives after a full title restart. Like a direct
 * Typewriter load, feed it through Firstmovie once. The source still owns
 * the transition to Title and Opening, including both task masks. */
int recvx_system_restart_merc(void)
{
    if(!sys || sys->tk_flg!=0x300008u || sys->ts_flg || last_title_result || isolated_ticks ||
        requested_title_result || recvx_monitor_merc_session()) return 0;
    sys->hard_story=0;
    sys->gm_mode=0;
    recvx_monitor_select_merc();
    requested_title_result=6;
    return recvx_system_title_tick()==6 && sys->tk_flg==0x300010u && !(sys->ss_flg&0x200u);
}
int recvx_system_title_tick(void)
{
    if (sys->tk_flg != 0x300008 || sys->ts_flg)
    {
        fprintf(stderr, "Isolated Title state mismatch: tk_flg=0x%08x ts_flg=0x%08x "
                       "isolated_tick=%u last_title_result=%d\n",
                sys->tk_flg, sys->ts_flg, isolated_ticks, last_title_result);
        recvx_title_required("Isolated Title called after original task transition");
    }
    ++isolated_ticks;
    trace_scope = "isolated_title";
    if (!subtitle_startup_reported) {
        subtitle_startup_reported = 1;
        fprintf(stderr,
            "Subtitle startup context: stage=%d room=%d movie=firstmovie "
            "audio_clock=movie-or-title-owner cue=unbound subtitles=deferred "
            "reason=bhSysCallFirstmovie-path\n",
            sys ? sys->stg_no : -1, sys ? sys->rom_no : -1);
    }
    recvx_system_trace_task(3, "bhSysCallFirstmovie", "enter");
    bhSysCallFirstmovie();
    recvx_system_trace_task(3, "bhSysCallFirstmovie", "return");
    fprintf(stderr,
        "Subtitle startup result: movie=firstmovie result=%d cue=unbound "
        "subtitles=deferred reason=title-startup-track-not-bound\n", last_title_result);
    return last_title_result;
}
uint32_t recvx_system_tasks(void)
{
    return sys->tk_flg;
}
void recvx_system_continue(void)
{
    /* One 30 Hz actuator step per continuation scan. Shared by play, doors,
     * modal waits and Options. Isolated Title has its own disjoint scan. */
    recvx_title_vibration_tick();
    trace_scope = "njUserMain";
    recvx_system_frame_log("Original njUserMain: tasks=0x%08x suppressed=0x%08x\n", sys->tk_flg,
            sys->ts_flg);
    const int game_scheduled = (sys->tk_flg & 0x80u) && !(sys->ts_flg & 0x80u);
    (void)njUserMain();
    if (recvx_system_task_waiting_latched())
    {
        recvx_system_task_waiting_clear();
        return;
    }
    if (!game_scheduled && !recvx_monitor_room_reveal_pending() && (sys->cb_flg & 0x2u))
        bhControlScreenFade();
}
void PS2_jikken(void)
{
    current_slot = -1;
    current_task = "PS2_jikken";
    trace_row("enter", NULL);
    if (!recvx_frame_tail_step(&frame_clock, &frame_services))
        recvx_title_required(frame_clock.failure);
    trace_row("return", NULL);
}
void njUserExit(void)
{
    recvx_title_required("njUserExit: original system shutdown");
}
