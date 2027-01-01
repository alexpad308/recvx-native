#include "versions/ps2/runtime/title_state_host.h"
#include "versions/ps2/runtime/runtime_fault.h"
#include "versions/ps2/runtime/system_flow.h"
#include "versions/ps2/runtime/opening.h"
#include "versions/ps2/runtime/game_sound.h"
#include "versions/ps2/content/movie_runtime.h"
#include "versions/ps2/cri/adxf.h"
#include "versions/ps2/runtime/sound_monitor.h"
#include "host/memory/arena.h"
#include "versions/ps2/content/baseline.h"
#include "versions/ps2/input/pad.h"
#include "host/audio/output_settings.h"
#include <stdio.h>
#include <malloc.h>
#include <stdlib.h>
#include <string.h>

_Static_assert(sizeof(MEMORYCARDPORT) == 16, "Card port fields");
_Static_assert(sizeof(MEMORYCARDSTATE) == 168 && offsetof(MEMORYCARDSTATE, Port) == 136,
               "Native x64 card runtime view, never serialized as PS2 bytes");

enum
{
    /* Native x64 work and persistent startup/player adapters share this fixed
     * arena. Monitor retires room work at its checked generation boundary;
     * capacity is not increased to hide missing room reclamation. */
    TITLE_HEAP_SIZE = 25600000
};
static RecvxTitleSystem system_state;
RecvxTitleSystem *sys = &system_state;
int ReadFileRequestFlag, GenAdxfSlot, FileReadStatus, OpenDriveTrayFlag;
int EventVibrationMode;
unsigned char *DestReadPtr;
static unsigned char *heap;
static int heap_external;
static RecvxDisc *source;
static RecvxImage images[2];
static int uploaded[2], disc_present, active;
static unsigned read_ticks;
static RecvxTitleUpload upload_fn;
static RecvxTitleRelease release_fn;
static void *render_context;
static unsigned int shadow_palette[16];
static RecvxRequiredNotice required_notice;
static void *required_notice_context;
static int host_fog_enabled = 1;

static RecvxFaultSink fault_sink;
static int allow_recovery;

void recvx_fault_bind(int smoke, RecvxFaultSink sink)
{
    fault_sink = sink;
#if defined(NDEBUG) && !defined(_DEBUG)
    allow_recovery = !smoke && sink != NULL;
#else
    (void)smoke;
    allow_recovery = 0;
#endif
}

RecvxFaultAction recvx_fault_decide(RecvxFault id, unsigned detail)
{
    const char *boundary;
    RecvxFaultAction level = RECVX_FAULT_STOP;
    int existing_cancel = 0;
    switch (id) {
    case RECVX_FAULT_HEARTBEAT_DEVICE:
        boundary = "player.shoulder.heartbeat-device"; level = RECVX_FAULT_OMIT; break;
    case RECVX_FAULT_HEARTBEAT_START:
        boundary = "player.shoulder.heartbeat"; level = RECVX_FAULT_OMIT; break;
    case RECVX_FAULT_PAD_QUERY:
        boundary = "pad.actuator.query"; level = RECVX_FAULT_OMIT; break;
    case RECVX_FAULT_PAD_WRITE:
        boundary = "pad.actuator.output"; level = RECVX_FAULT_OMIT; break;
    case RECVX_FAULT_CONTROLLER_READ:
        boundary = "input.controller.read"; level = RECVX_FAULT_FALLBACK; break;
    case RECVX_FAULT_DEFAULT_LOG:
        boundary = "diagnostics.default-log"; level = RECVX_FAULT_FALLBACK; break;
    case RECVX_FAULT_AUDIO_MATRIX:
        boundary = "audio.live-matrix"; level = RECVX_FAULT_FALLBACK; break;
    case RECVX_FAULT_CARD_SORT:
        boundary = "cnk.cards.sort-scratch"; level = RECVX_FAULT_FALLBACK; break;
    case RECVX_FAULT_STATE_WORKER:
        boundary = "checkpoint.worker"; level = RECVX_FAULT_CANCEL; break;
    case RECVX_FAULT_STATE_READ:
        boundary = "checkpoint.read"; level = RECVX_FAULT_CANCEL; existing_cancel = 1; break;
    case RECVX_FAULT_STATE_WRITE:
        boundary = "checkpoint.write"; level = RECVX_FAULT_CANCEL; existing_cancel = 1; break;
    case RECVX_FAULT_STATE_BUFFER:
        boundary = "checkpoint.load-buffer"; level = RECVX_FAULT_CANCEL; break;
    case RECVX_FAULT_STARTUP_LOAD:
        boundary = "checkpoint.startup"; level = RECVX_FAULT_CANCEL; break;
    case RECVX_FAULT_STATE_APPLY:
        boundary = "checkpoint.apply"; level = RECVX_FAULT_RETURN_TITLE; break;
    case RECVX_FAULT_TITLE_RESTART: boundary = "session.restart"; break;
    case RECVX_FAULT_ROOM_FRAME: boundary = "room.frame.host"; break;
    case RECVX_FAULT_RETIREMENT: boundary = "session.resource-retirement"; break;
    case RECVX_FAULT_REQUIRED: boundary = "title.required"; break;
    default: return RECVX_FAULT_STOP;
    }
    const RecvxFaultAction action = allow_recovery || existing_cancel ? level : RECVX_FAULT_STOP;
    if (fault_sink) fault_sink(id, boundary, level, action, detail);
    return action;
}

void recvx_title_set_required_notice(RecvxRequiredNotice notice, void *context)
{
    required_notice = notice;
    required_notice_context = context;
}

/* A rejected owner retirement cannot recurse through state_close or release
 * its borrowed arena/disc/backend. Preserve the diagnostic until process exit. */
static __declspec(noreturn) void title_retirement_required(void)
{
    (void)recvx_fault_decide(RECVX_FAULT_RETIREMENT, 0);
    char reason[512];
    snprintf(reason, sizeof(reason), "%s", recvx_monitor_failure());
    fprintf(stderr,"REQUIRED Title retirement: boundary=session.resource-retirement reason=%s "
        "arena=retained cleanup=stopped\n",reason);
    fflush(stderr);
    const RecvxRequiredNotice notice = required_notice;
    void *context = required_notice_context;
    recvx_title_set_required_notice(NULL, NULL);
    if (notice) notice(context, reason);
    exit(78);
}

__declspec(noreturn) void recvx_title_required(const char *operation)
{
    /* Monitor/event error storage is cleared during state_close. Keep the
     * diagnostic alive until the synchronous notice returns. */
    recvx_system_capture_required(operation);
    (void)recvx_fault_decide(RECVX_FAULT_REQUIRED, 0);
    char reason[512];
    snprintf(reason, sizeof(reason), "%s", operation && *operation ? operation : "unspecified native service");
    recvx_system_trace_required(reason);
    fprintf(stderr, "REQUIRED Title service: %s (mode=%d, file_status=%d)\n", reason,
            AdvWork.Mode, FileReadStatus);
    fflush(stderr);
    const RecvxRequiredNotice notice = required_notice;
    void *context = required_notice_context;
    recvx_title_set_required_notice(NULL, NULL);
    recvx_title_state_close();
    if (notice)
        notice(context, reason);
    exit(78);
}

size_t recvx_title_state_heap_used(void)
{
    return heap ? (size_t)(sys->memp - heap) : 0;
}
int recvx_title_effect_scratch(size_t charge,unsigned char **scratch)
{
    if(!active || !heap || !sys || !scratch || !charge)return -1;
    const uintptr_t begin=(uintptr_t)heap,cursor=(uintptr_t)sys->memp;
    if(cursor<begin || cursor-begin>TITLE_HEAP_SIZE || cursor>UINTPTR_MAX-3u)return -1;
    const size_t offset=(size_t)(((cursor+3u)&~(uintptr_t)3u)-begin);
    *scratch=offset<=TITLE_HEAP_SIZE?heap+offset:NULL;
    if(offset>=TITLE_HEAP_SIZE || charge>=TITLE_HEAP_SIZE-offset){*scratch=NULL;return 1;}
    return recvx_arena_available(*scratch)>=charge?0:-1;
}
int recvx_title_state_prepare_rewind(const unsigned char *saved,
                                     unsigned char **prepared)
{
    if (!active || !heap || !sys || !saved || !prepared) return 2;
    const uintptr_t base = (uintptr_t)heap;
    const uintptr_t cursor = (uintptr_t)sys->memp;
    const uintptr_t target = (uintptr_t)saved;
    if (cursor < base || cursor - base > TITLE_HEAP_SIZE ||
        target < base || target - base < RECVX_SAVE_WORKSPACE_BYTES ||
        target > cursor) return 2;
    *prepared = heap + (size_t)(target - base);
    return 0;
}
unsigned recvx_title_state_read_ticks(void)
{
    return read_ticks;
}
int recvx_title_state_file_status(void)
{
    return FileReadStatus;
}

unsigned char *bhGetFreeMemory(int size, int alignment)
{
    /* PS2 callers use both 0x20 and 0x40 for typed work. The title arena
     * cursor is 0x40 aligned, so honoring either request preserves the
     * source allocation boundary without weakening malformed requests. */
    if (!active || !heap || ((uintptr_t)heap & 63u) || size <= 0 ||
        (alignment != 32 && alignment != 64))
        recvx_title_required("bhGetFreeMemory invalid request");
    const size_t cursor = (recvx_title_state_heap_used() + 63) & ~(size_t)63;
    if (cursor > TITLE_HEAP_SIZE || (size_t)size > TITLE_HEAP_SIZE - cursor) {
        fprintf(stderr,"Title arena allocation rejected: used=%zu aligned=%zu request=%d capacity=%u stage=%d room=%d\n",
            recvx_title_state_heap_used(),cursor,size,TITLE_HEAP_SIZE,sys->stg_no,sys->rom_no);
        recvx_title_required("bhGetFreeMemory exhausted");
    }
    unsigned char *result = heap + cursor;
    memset(result, 0, (size_t)size);
    sys->memp = result + size;
    return result;
}

unsigned int CheckOpenTray(void)
{
    /* Immutable mounted host ISO has no mechanical tray. Explicit logical eject
     * is a real service state used to cancel reads, not an always-success stub. */
    return source && disc_present ? 0u : 1u;
}
void recvx_title_state_disc_present(int present)
{
    disc_present = present != 0;
}

unsigned char *AdvGetResourcePtr(unsigned char *base, unsigned int resource)
{
    if (!active || base != AdvWork.ptr[0] || (resource != 0 && resource != 2))
        recvx_title_required("AdvGetResourcePtr unsupported resource");
    const size_t available = (size_t)(sys->memp - base);
    if (available < 12)
        recvx_title_required("AdvGetResourcePtr truncated table");
    unsigned int offset;
    memcpy(&offset, base + resource * 4, sizeof(offset));
    if (offset >= available)
        recvx_title_required("AdvGetResourcePtr offset outside loaded data");
    return base + offset;
}

void AdvEasySetupTextureBasic(unsigned char *resource, int list, int slot)
{
    if (list != 0 || slot < 0 || slot > 1 || !AdvWork.ptr[0] || images[slot].rgba ||
        resource != AdvGetResourcePtr(AdvWork.ptr[0], slot == 0 ? 0u : 2u) || ReadFileRequestFlag ||
        FileReadStatus)
        recvx_title_required("AdvEasySetupTextureBasic invalid state");
    RecvxDisc view;
    RecvxRange title = {0, (uint64_t)(sys->memp - AdvWork.ptr[0])};
    if (!recvx_content_view(&view, AdvWork.ptr[0], (size_t)title.size) ||
        !recvx_title_decode(&view, title, slot == 0 ? 0u : 2u, &images[slot]))
        recvx_title_required("AdvEasySetupTextureBasic decode failed");
}

void AdvEasyTransTextureBasic(int list, int count, int flag)
{
    if (list != 0 || count != 2 || flag != 0 || AdvWork.SetTexture[0])
        recvx_title_required("AdvEasyTransTextureBasic unsupported upload");
    for (unsigned i = 0; i < 2; ++i)
    {
        if (!images[i].rgba || !upload_fn(render_context, i, &images[i]))
            recvx_title_required("AdvEasyTransTextureBasic native upload failed");
        uploaded[i] = 1;
        recvx_image_free(&images[i]);
    }
    AllFreeAdvMemory();
    AdvWork.Count = 0;
    AdvWork.SetTexture[0] = 1;
}

void AdvEasyReleaseTexture(void)
{
    for (unsigned i = 0; i < 2; ++i)
    {
        if (uploaded[i])
            release_fn(render_context, i);
        uploaded[i] = 0;
        recvx_image_free(&images[i]);
    }
    AdvWork.SetTexture[0] = 0;
}

void njSetPaletteData(int start, int count, void *data)
{
    if (start != 16 || count != 16 || !data)
        recvx_title_required("njSetPaletteData unsupported palette");
    memcpy(shadow_palette, data, sizeof(shadow_palette));
    for (unsigned i = 0; i < 16; ++i)
        if (shadow_palette[i] != (i ? 0xff000000u : 0x00ffffffu))
            recvx_title_required("Title shadow palette differs from decoded alpha contract");
    /* Existing Title shader represents these black shadow colors/alpha through
     * a zero-RGB tint and decoded texture alpha. Store and validate the request;
     * no attempt to emulate global PS2 palette RAM. */
}
void njSetBackColor(unsigned int a, unsigned int b, unsigned int c)
{
    if (a || b || c)
        recvx_title_required("Title background supports black only");
    /* Implemented by render_title's black clear each frame. */
}
void njFogDisable(void)
{
    /* Fog state is host-owned. The original call carries no data and is valid
     * during map/game startup as well as the isolated 2D Title session. */
    host_fog_enabled = 0;
}
void RequestAllStopSoundEx(int adx, int internal, int fade)
{
    if (!active || fade<0 || (adx != 0 && adx != 1) || (internal != 0 && internal != 1))
        recvx_title_required("RequestAllStopSoundEx unsupported request");
    if(fade) {
        if(recvx_game_sound_all_fade(adx && !recvx_movie_runtime_active(NULL),internal,fade))
            recvx_title_required("RequestAllStopSoundEx source fade delivery");
        return;
    }
    if (internal)
        recvx_system_sound_stop();
    if (adx)
        StopAdx(0);
}
void StopVibrationEx(void)
{
    if (!active)
        recvx_title_required("StopVibrationEx outside isolated session");
    recvx_title_vibration_stop();
}
void StartVibrationEx(int attribute, int pattern)
{
    if (!active || pattern != 16 || attribute != 0 || CurrentPortId != 0)
        recvx_title_required("StartVibrationEx unsupported pattern/port/attribute");
    if (recvx_title_vibration_enabled() && !(sys->ss_flg & 0x400000) && EventVibrationMode == 0)
        recvx_title_vibration_start();
}
void ExitApplication(void)
{
    recvx_title_required("ExitApplication");
}
void syCfgSetSoundMode(int mode)
{
    if(recvx_pcm_sound_mode_set(mode))recvx_title_required("syCfgSetSoundMode device delivery");
}
unsigned int recvx_menu_fptoui(float value)
{
    if (!(value >= -64.0f && value <= 0.0f))
        recvx_title_required("Menu pulse outside audited fptoui range");
    return 0; // Original runtime fptoui returns zero for negative values and zero.
}
void DisplayNewGamePlate(int cursor, float fade, int flag)
{
    /* This is the original New Game plate geometry from adv.c, kept at the
     * Ninja command boundary.  The host already owns Qtex, texture dimensions,
     * palette validation and OT ordering, so no PS2 pointer-bearing texture
     * structures are introduced here. */
    ADV_WORK *ap = &AdvWork;
    QUAD *qp;
    int i;
    unsigned int alpha;
    int div_tbl[4] = {2, 2, 2, 2};

    if (cursor < 0 || cursor >= 4)
    {
        recvx_title_required("DisplayNewGamePlate cursor");
        return;
    }
    if (recvx_title_style_active() || AdvWork.Mode==17) {
        FlushPlate();
        DisplayTitleBg();
        return;
    }
    div_tbl[cursor] = 1;
    qp = &Qtex[1];

    SetQuadPos(224.0f, 336.0f, 193.0f, 33.0f, qp);
    SetQuadUv2(0, 320.0f, 193.0f, 33.0f, 1, qp);
    SetQuadPos(224.0f, 368.0f, 193.0f, 33.0f, &qp[1]);
    SetQuadUv2(0, 288.0f, 193.0f, 33.0f, 1, &qp[1]);
    SetQuadPos(224.0f, 400.0f, 193.0f, 33.0f, &qp[2]);
    SetQuadUv2(0, 256.0f, 193.0f, 33.0f, 1, &qp[2]);
    /* Native text identifies Hard by the 193-wide row at V=352. */
    SetQuadPos(224.0f, 304.0f, 193.0f, 33.0f, &qp[3]);
    SetQuadUv2(0, 352.0f, 193.0f, 33.0f, 1, &qp[3]);
    SetQuadPos(64.0f, 272.0f, 513.0f, 33.0f, &qp[4]);
    SetQuadUv2(0, 160.0f, 513.0f, 33.0f, 1, &qp[4]);

    for (i = 0; i < 4; ++i)
    {
        alpha = (unsigned int)fade;
        if (div_tbl[i] == 1)
        {
            alpha += recvx_menu_fptoui(ap->FlushCount2);
            alpha <<= 24;
            if (flag == 0)
                alpha = 0xFF000000;
            AdvEasyDrawTextureS(1, alpha | ap->FontBaseColor, &Qtex[i + 1], 0.5f, 1,
                                 (unsigned int)fade);
        }
        else
        {
            alpha <<= 24;
            if (flag == 0)
                alpha = 0xFF000000;
            AdvEasyDrawTextureS(1, alpha | 0x7F7F7F, &Qtex[i + 1], 0.5f, 1,
                                 (unsigned int)fade);
        }
    }

    AdvEasyDrawTextureS(1, ((unsigned int)fade << 24) | 0xFFFFFF, &Qtex[5], 0.5f, 1,
                         (unsigned int)fade);
    FlushPlate();
    DisplayTitleBg();
}
void DisplayExtraGamePlate(int cursor, float fade, int flag)
{
    if (AdvWork.Cursor[0] == 2) {
        if ((unsigned)cursor >= 2u || !(fade >= 0.0f && fade <= 255.0f))
            recvx_title_required("Extra cursor/fade");
        const unsigned opacity=(unsigned)fade;
        for (int row=0; row<2; ++row) {
            QUAD *q=&Qtex[1+row];
            SetQuadPos(64.0f,288.0f+32.0f*(float)row,513.0f,33.0f,q);
            SetQuadUv2(0,384.0f+32.0f*(float)row,513.0f,33.0f,1,q);
            const unsigned alpha=flag ? opacity : 255u;
            const unsigned color=row==cursor ? (unsigned)AdvWork.FontBaseColor : 0x7F7F7Fu;
            AdvEasyDrawTextureS(1,(alpha<<24)|color,q,0.5f,1,opacity);
        }
    }
    FlushPlate();
    DisplayTitleBg();
}

/* Valid only for the next Title task scan. No mouse bits enter the Pad
 * history, including when a confirmation dispatches another task. */

static int pointer_row=-1,pointer_click;
void recvx_title_pointer(int row,int click)
{
    pointer_row=row;
    pointer_click=click;
}

unsigned recvx_title_pointer_press(int level,int load_available)
{
    const unsigned port=(unsigned)AdvWork.PortId;
    if(Pad[port].press || Pad[port].Rept)return 0;
    if(level<0)return pointer_click==1 && pointer_row==0 ? 0x800u : 0;
    if(level>2)return 0;
    if(pointer_click==2)return AdvGetCancelButton();
    if(level==1 && recvx_title_style_active())
        return pointer_click==1 && pointer_row>=0 && pointer_row<2 ? 0x800u:0;
    if(pointer_row<0 || pointer_row>=AdvWork.CursorMax[level] ||
       (!level && !pointer_row && !load_available) ||
       (pointer_row>=4 ? level!=0 : !AdvWork.CursorFlag[level][pointer_row]))return 0;
    StopAdvScreenSaver(0);
    if(AdvWork.Cursor[level]!=pointer_row) {
        AdvWork.Cursor[level]=(char)pointer_row;
        if(!pointer_click)CallSystemSe(0,2);
    }
    return pointer_click==1 ? 0x800u : 0;
}

static int quit_requested,style_active,style_modern,style_default;
void recvx_title_menu_reset(void)
{
    quit_requested=style_active=style_modern=0;
}
void recvx_title_request_quit(void) { quit_requested=1; }
int recvx_title_quit_requested(void) { return quit_requested; }
void recvx_title_style_default(int modern) { style_default=modern!=0; }
int recvx_title_style_active(void) { return style_active && AdvWork.Mode==12; }
int recvx_title_style_modern(void) { return style_modern; }
int recvx_title_style_confirm(void)
{
    if(style_active) {
        style_active=0;
        return 1;
    }
    style_active=1;
    style_modern=style_default;
    CallSystemSe(0,3);
    return 0;
}

int recvx_title_style_input(unsigned press)
{
    if(!recvx_title_style_active())return 0;
    const unsigned port=(unsigned)AdvWork.PortId;
    const unsigned repeat=Pad[port].Rept;
    const int before=style_modern;
    if(!Pad[port].press && !repeat && pointer_row>=0 && pointer_row<2) {
        StopAdvScreenSaver(0);
        style_modern=pointer_row;
    }
    if(press&AdvGetCancelButton()) {
        style_active=0;
        CallSystemSe(0,0);
        return 1;
    }
    if(press&(0x800u|AdvGetOkButton()))return 0;
    if(repeat&0xf000u)style_modern=!style_modern;
    if(before!=style_modern)CallSystemSe(0,2);
    return 1;
}
int recvx_title_state_open(RecvxDisc *disc, RecvxTitleUpload upload, RecvxTitleRelease release,
                           void *context)
{
    char fingerprint[65];
    if (active || !disc || !upload || !release || !recvx_verify_us_baseline(disc, fingerprint))
        return 0;
    /* Reject stale graph borrowers before overwriting SYS or creating a new
     * arena. Normal reopen has already detached; this remains a checked edge. */
    if (!recvx_monitor_detach()) title_retirement_required();
    if (!recvx_adxf_attach(disc))
        return 0;
    recvx_reset_file_wrappers();
    syMallocInit(NULL, 0);
    /* Keep the source-compatible syMalloc arena available for ADXF/file
     * services, while the native title owner gets a separate linear backing
     * store large enough to retain room projections across transitions. */
    /* bhGetFreeMemory rounds arena-relative offsets to 64. The backing base
     * must carry that alignment too: source services also align absolute
     * pointers (bhInitEffect's 32-byte TEXLIST), not only relative offsets. */
    heap = (unsigned char *)_aligned_malloc(TITLE_HEAP_SIZE, 64);
    heap_external = heap != NULL;
    recvx_arena_register_external(heap, heap ? TITLE_HEAP_SIZE : 0);
    if (!heap)
    {
        recvx_adxf_finish();
        return 0;
    }
    system_state = (RecvxTitleSystem){0};
    /* bhInitSystem runtime masks precede Title/New Game/Load startup.
     * In particular bhSetPlayer must reach its source bhCheckCut(1). */
    system_state.pt_flg = UINT32_MAX;
    system_state.sp_flg = UINT32_MAX;
    system_state.random_state = 1; /* Baseline US CRT initialized state. */
    system_state.ef_pbnk = 32; /* bhInitSystem: live SYSTEM texture cursor. */
    system_state.vibration = 1; /* mcCreateConfigInit default. */
    if(recvx_pcm_sound_mode_set(0))recvx_title_required("Initial stereo device delivery");
    system_state.memp = heap;
    recvx_system_flow_reset();
    memset(&AdvWork, 0, sizeof(AdvWork));
    recvx_title_menu_reset();
    memset(images, 0, sizeof(images));
    memset(uploaded, 0, sizeof(uploaded));
    recvx_pad_reset();
    ReadFileRequestFlag = FileReadStatus = OpenDriveTrayFlag = EventVibrationMode = 0;
    GenAdxfSlot = -1;
    DestReadPtr = NULL;
    read_ticks = 0;
    source = disc;
    required_notice = NULL;
    required_notice_context = NULL;
    if (!recvx_monitor_attach(disc)) title_retirement_required();
    recvx_sound_monitor_reset();
    disc_present = 1;
    upload_fn = upload;
    release_fn = release;
    render_context = context;
    active = 1;
    recvx_opening_reset();
    if (!recvx_game_sound_is_open())
        recvx_game_sound_open();
    // Reserve original pointer-free save scratch, then original typewriter
    // allocation. This executes workspace semantics, not all of bhInitSystem.
    sys->memp = heap + RECVX_SAVE_WORKSPACE_BYTES;
    recvx_opening_workspace_init();
    unsigned char token = 0;
    AFS_PATINFO partitions[] = {{"ADV.AFS", 3, 128, &token}, {NULL, 0, 0, NULL}};
    recvx_file_pump_set(NULL, NULL);
    if (CreatePartitionEx(partitions) != 0)
    {
        recvx_title_state_close();
        return 0;
    }
    AdvWork.PatId = 3;
    if (!recvx_system_sound_open(disc) || !recvx_title_media_open(disc))
    {
        recvx_title_state_close();
        return 0;
    }
    if(!recvx_monitor_load_system_settings()) {
        fprintf(stderr,"Native system settings rejected: %s\n",recvx_monitor_failure());
        recvx_title_state_close();return 0;
    }
    return 1;
}

void recvx_title_state_service_files(void)
{
    if (!active) return;
    if (ReadFileRequestFlag) ++read_ticks;
    ADXF_ExecServer();
    ExecFileManager();
}

int recvx_title_state_tick(RecvxTitleFrame *frame, const uint8_t packet[32], int connected,
                           int *return_code)
{
    static const uint32_t widths[] = {1024, 512}, heights[] = {512, 512};
    if (!active || !return_code || (connected != 0 && connected != 1) || (connected && !packet))
        return 0;
    if (!recvx_system_sound_healthy() || !recvx_title_media_healthy())
        recvx_title_required("Title audio device failure");
    if (!recvx_title_begin(frame, widths, heights))
        return 0;
    *return_code = recvx_system_title_tick();
    recvx_title_pointer(-1,0);
    int ok = recvx_title_end();
    if (!recvx_pad_tick(packet, connected))
        return 0;
    recvx_title_vibration_tick();
    /* Cooperative server after task dispatch. This is not the complete
     * ExecSoundSynchProgram/EOR/VBlank loop, which still requires audio. */
    recvx_title_state_service_files();
    return ok;
}

void recvx_title_state_close(void)
{
    if (!active)
        return;
    /* Monitor must release actor/effect borrowers before any session service,
     * Opening pointer or backing arena is destroyed. Failure is terminal. */
    if (!recvx_monitor_detach()) title_retirement_required();
    recvx_title_media_close();
    recvx_game_sound_close();
    recvx_system_sound_close();
    if (ReadFileRequestFlag && GenAdxfSlot >= 0)
        StopAfsInsideFile(GenAdxfSlot);
    ReadFileRequestFlag = 0;
    AdvEasyReleaseTexture();
    AllFreeAdvMemory();
    recvx_opening_close();
    recvx_sound_monitor_reset();
    recvx_reset_file_wrappers();
    recvx_adxf_finish();
    recvx_file_pump_set(NULL, NULL);
    recvx_arena_unregister_external(heap);
    if (heap_external)
        _aligned_free(heap);
    else
        syFree(heap);
    heap = NULL;
    heap_external = 0;
    sys->memp = NULL;
    source = NULL;
    active = 0;
    AdvWork.Active = 0;
}
