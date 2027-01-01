#include "../../../../../resources/icons/native_icons.h"
#include "versions/ps2/content/baseline.h"
#include "versions/ps2/runtime/dc_extras.h"
#include "versions/ps2/content/texture.h"
#include "platform/pc/modern/renderer/d3d11/quad.h"
#include "platform/pc/modern/app/host_overlay.h"
#include "versions/ps2/content/movie_pss.h"
#ifdef RECVX_INPUT
#include "platform/pc/modern/input/input.h"
#include "platform/pc/modern/input/keyboard.h"
#include "platform/pc/modern/app/host_console.h"
#include "versions/ps2/input/pad.h"
#endif
#ifdef RECVX_TITLE_STATE
#include "versions/ps2/runtime/title_state.h"
#include "versions/ps2/runtime/runtime_fault.h"
#include <new>
#include <system_error>
#include <cwchar>
#include "versions/ps2/runtime/title_state_host.h"
#include "versions/ps2/runtime/game_pad.h"
#include "versions/ps2/runtime/title_media.h"
#include "platform/pc/modern/audio/xaudio_voice.h"
#include "host/audio/output_settings.h"
#include <iterator>
#include "versions/ps2/runtime/system_flow.h"
#include "versions/ps2/runtime/card_query.h"
#include "versions/ps2/runtime/save_store.h"
#include "versions/ps2/runtime/room_checkpoint.h"
#include "versions/ps2/runtime/room_directory.h"
#include "versions/ps2/runtime/room_state_store.h"
#include "versions/ps2/runtime/room_history.h"
#include "versions/ps2/runtime/expand.h"
#include "versions/ps2/runtime/room_resource.h"
#include "versions/ps2/runtime/actor_graph_room_api.h"
#include "versions/ps2/runtime/screen_fade.h"
#include "versions/ps2/runtime/monitor.h"
#include "versions/ps2/runtime/mercenaries_route.h"
#include "versions/ps2/runtime/camera.h"
#include "versions/ps2/runtime/inventory_types.h"
#include "versions/ps2/runtime/item_tables.h"
#include "platform/pc/modern/app/model_texture_backend.h"
#include "platform/pc/modern/app/door_present.h"
#include "platform/pc/modern/app/room_effect_present.h"
#include "platform/pc/modern/app/room_object_present.h"
#include "wardrobe.h"
#include "story_cast.h"
#include "cinematic_rig.h"
#include "darkside.h"
#include "platform/pc/modern/app/model_preview_lighting.h"
#include "platform/pc/modern/app/cnk_packet_present.h"
#include "cnk_geometry.h"
#include "versions/ps2/runtime/cnk_strip_host.h"
#include "platform/pc/modern/app/typewriter_present.h"
#include "platform/pc/modern/app/ps2_title_present.h"
#include "platform/pc/modern/app/ui_art.h"
#include "platform/pc/modern/app/list_scroll.h"
#include "platform/pc/modern/app/menu_style.h"
#include "platform/pc/modern/app/exit_prompt.h"
#include "platform/pc/modern/app/game_text.h"
#include "platform/pc/modern/app/ps2_title_restart.h"
#include "platform/pc/modern/app/presentation_clock.h"
#include "versions/ps2/runtime/game_sound.h"
#include "versions/ps2/runtime/sound_monitor.h"
#include "versions/ps2/content/voice_adx.h"
#include "versions/ps2/content/bgm_adx.h"
#ifdef RECVX_MOVIE_DECODER
#include "versions/ps2/content/movie_runtime.h"
#include "platform/pc/modern/renderer/d3d11/movie_draw.h"
#endif
#endif
#ifdef RECVX_TITLE_DRAW
#include "versions/ps2/ninja/title_render.h"
#include "versions/ps2/ninja/adv_fade.h"
#endif
#ifdef RECVX_AFS_ORIGINAL_WRAPPERS
#include "versions/ps2/cri/title_load.h"
#endif
#include <windows.h>
#ifdef RECVX_TITLE_STATE
#include <objbase.h>
#include <wincodec.h>
#include <commdlg.h>
#pragma comment(lib, "comdlg32.lib")
#include <wrl/client.h>
#endif
#include "platform/pc/modern/client_paths.h"
#include "host/disc/hash.h"
#include <bcrypt.h>
#include <psapi.h>
#pragma comment(lib, "psapi.lib")
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")
#include <imm.h>
#include <algorithm>
#include <initializer_list>
#include <string_view>
#include <array>
#include <cmath>
#include <cstdio>
#include <io.h>
#include <share.h>
#include <cstring>
#include <vector>
#include <filesystem>
#include <string>
#include <sstream>
#include <locale>
#include <iomanip>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <future>
#include <deque>
#include <chrono>
#include <fstream>
#include <map>
#include <memory>
#ifdef RECVX_TITLE_STATE
#pragma warning(push)
#pragma warning(disable: 4668)
#include <cstdlib>
#include <atomic>
#include <livesplit_core.h>
#undef restrict
#pragma warning(pop)
#endif

namespace
{
#ifdef RECVX_TITLE_STATE
#include "runtime_fault.inc"
#endif
#ifndef RECVX_DISTRIBUTION
// CPU time excludes suspension, scheduling and blocking driver waits.
// Wall time alone cannot identify a geometry or shadow computation bottleneck.
struct NativeWorkClock {
    LARGE_INTEGER wall{};
    ULONGLONG cpu=0, cycles=0;
    bool valid=false;
    NativeWorkClock() {
        FILETIME created{}, exited{}, kernel{}, user{};
        QueryPerformanceCounter(&wall);
        valid=GetThreadTimes(GetCurrentThread(),&created,&exited,&kernel,&user)!=FALSE;
        if(valid) cpu=((ULONGLONG(kernel.dwHighDateTime)<<32)|kernel.dwLowDateTime)+
            ((ULONGLONG(user.dwHighDateTime)<<32)|user.dwLowDateTime);
        QueryThreadCycleTime(GetCurrentThread(),&cycles);
    }
};
void native_slow_work(const char *stage,const NativeWorkClock &begin,
                      const NativeWorkClock &end,uint64_t generation,unsigned frame)
{
    LARGE_INTEGER frequency{};QueryPerformanceFrequency(&frequency);
    const double wall=1000.0*double(end.wall.QuadPart-begin.wall.QuadPart)/double(frequency.QuadPart);
    if(wall<=50.0)return;
    const bool valid=begin.valid && end.valid && end.cpu>=begin.cpu;
    const double cpu=valid?double(end.cpu-begin.cpu)/10000.0:0.0;
    FILETIME utc{};GetSystemTimePreciseAsFileTime(&utc);
    const ULONGLONG utc_ticks=(ULONGLONG(utc.dwHighDateTime)<<32)|utc.dwLowDateTime;
    fprintf(stderr,"Native slow work: stage=%s wall_ms=%.3f thread_cpu_ms=%.3f "
        "noncpu_ms=%.3f thread_cycles=%llu cpu_sampled=%u generation=%llu source_frame=%u "
        "tid=%lu debugger=%u uptime_ms=%llu utc_filetime_100ns=%llu "
        "scope=cpu-vs-wall-wait-cause-unclassified\n",stage,wall,cpu,
        valid?(std::max)(0.0,wall-cpu):0.0,
        end.cycles>=begin.cycles?end.cycles-begin.cycles:0ull,valid?1u:0u,
        static_cast<unsigned long long>(generation),frame,GetCurrentThreadId(),
        unsigned(IsDebuggerPresent()!=0),GetTickCount64(),utc_ticks);
}
#endif

// All capture/trace variables in this translation unit belong to developer builds.
template<class Char>
void native_capture_env(Char **value,size_t *length,const Char *name)
{
#ifdef RECVX_DISTRIBUTION
    (void)name;
    *value=nullptr;
    *length=0;
#else
    if constexpr(sizeof(Char)==sizeof(char))_dupenv_s(value,length,name);
    else _wdupenv_s(value,length,name);
#endif
}

bool native_renderer_debug_layer()
{
#ifdef RECVX_DISTRIBUTION
    return false;
#else
    // The D3D11 debug layer is diagnostic, not a gameplay default.
    // It serializes validation around the immediate context and is costly
    // during dense cinematic shadow replay; keep it explicitly opt-in.
    char *value = nullptr; size_t length = 0;
    _dupenv_s(&value, &length, "RECVX_D3D_DEBUG_LAYER");
    const bool enabled = value && (!strcmp(value, "1") || !_stricmp(value, "true") ||
        !_stricmp(value, "on"));
    free(value);
    return enabled;
#endif
}

// Read the file actually launched. The adjacent .features file may belong
// to a different build after a manual copy. This never touches the game disc.
#ifndef RECVX_DISTRIBUTION
void native_log_executable_identity()
{
    wchar_t image_path[32768];
    const DWORD length = GetModuleFileNameW(nullptr, image_path, 32768);
    RecvxDisc image{};
    char digest[65] = {};
    bool hashed = false;
    if (length && length < 32768)
        image.file = _wfsopen(image_path, L"rb", _SH_DENYNO);
    if (image.file) {
        const auto bytes = _fseeki64(image.file, 0, SEEK_END) ? -1LL : _ftelli64(image.file);
        if (bytes > 0) {
            image.size = static_cast<uint64_t>(bytes);
            hashed = recvx_hash_range(&image, RecvxRange{0, image.size},
                                      BCRYPT_SHA256_ALGORITHM, digest) != 0;
        }
        fclose(image.file);
    }
    fprintf(stderr, "Native executable: sha256=%s bytes=%llu pid=%lu debugger=%u\n",
            hashed ? digest : "unavailable", static_cast<unsigned long long>(image.size),
            GetCurrentProcessId(), unsigned(IsDebuggerPresent() != 0));
}

bool open_runtime_log(const wchar_t *requested,bool console,bool report)
{
    if(console || (!requested && !IsDebuggerPresent() && !report))return true;
    std::filesystem::path path;
    if(requested)path=requested;
    else {
        wchar_t executable[32768];
        const DWORD count=GetModuleFileNameW(nullptr,executable,32768);
        if(!count || count>=32768)return false;
        path=std::filesystem::path(executable).parent_path()/L"logs"/
            (L"recvx-native-"+std::to_wstring(GetCurrentProcessId())+L".log");
    }
    std::error_code error;
    if(!path.parent_path().empty())std::filesystem::create_directories(path.parent_path(),error);
    if(error) {fprintf(stderr,"Runtime log directory failed: %ls (%s)\n",path.c_str(),error.message().c_str());return false;}
    FILE *file=_wfsopen(path.c_str(),L"wt",_SH_DENYNO);
    if(!file) {fprintf(stderr,"Runtime log open failed: %ls\n",path.c_str());return false;}
    fprintf(stderr,"Native runtime log: %ls (full diagnostics; --console-log restores console output)\n",path.c_str());
    fflush(stdout);fflush(stderr);
    const int descriptor=_fileno(file);
    const bool redirected=_dup2(descriptor,_fileno(stdout))==0 && _dup2(descriptor,_fileno(stderr))==0;
    fclose(file);
    if(!redirected)return false;
    // Regular file output avoids IDE console path-filter backpressure.
    // Keep failures immediately readable; no worker queue or dropped records.
    setvbuf(stdout,nullptr,_IONBF,0);setvbuf(stderr,nullptr,_IONBF,0);
    fprintf(stderr,"Native runtime log opened: debugger=%u pid=%lu path=%ls\n",
        unsigned(IsDebuggerPresent()!=0),GetCurrentProcessId(),path.c_str());
    return true;
}

bool native_runtime_log(const wchar_t *requested,bool &console,bool report)
{
#ifdef RECVX_TITLE_STATE
    // 指定文件时保留启动参数的原始错误。自动日志不可写时不把控制台交给报告服务。
    if(!requested) {
        try {
            if(open_runtime_log(nullptr,console,report))return true;
            if(recvx_fault_decide(RECVX_FAULT_DEFAULT_LOG,0)!=RECVX_FAULT_FALLBACK)return false;
        } catch(const std::system_error &) {
            if(recvx_fault_decide(RECVX_FAULT_DEFAULT_LOG,1)!=RECVX_FAULT_FALLBACK)throw;
        } catch(const std::bad_alloc &) {
            if(recvx_fault_decide(RECVX_FAULT_DEFAULT_LOG,2)!=RECVX_FAULT_FALLBACK)throw;
        }
        console=true;
        return true;
    }
#endif
    return open_runtime_log(requested,console,report);
}
#endif
// Source evidence currently identifies the 91..98 actor family as human
// character containers (Claire/Rodrigo/Steve/Chris/Ashford/Alexia variants).
// Monster IDs remain excluded until an explicit source identity mapping exists.
bool recvx_shadow_human_actor(uint32_t actor_id)
{
    return recvx::QuadRenderer::human_shadow_actor(actor_id);
}
#ifndef RECVX_DISTRIBUTION
unsigned g_movie_invocation = 0;
#endif

#ifdef RECVX_INPUT
#include "menu_prompt_source.inc"
#endif
#include "window_icons.inc"
#ifdef RECVX_TITLE_STATE
#include "weapon_sheet.inc"
#include "run_session.inc"
#include "mercenaries_hud.inc"

// Only the swap-chain overlay advances the reveal of a newly published scene.
struct MercFade {
    using Clock=std::chrono::steady_clock;
    static float progress(Clock::duration elapsed) {
        const float ms=std::chrono::duration<float,std::milli>(elapsed).count();
        const float t=(std::min)(1.0f,ms/float(RECVX_MERC_FADE_HALF_MS));
        return (std::min)(1.0f,t*t*(3.0f-2.0f*t));
    }
    float alpha=0;
    Clock::time_point start{};
    bool revealing=false;
    void reveal() { alpha=1; start={}; revealing=true; }
    float sample() {
        if(revealing) {
            const auto now=Clock::now();
            if(start==Clock::time_point{})start=now;
            alpha=1.0f-progress(now-start);
            revealing=alpha>0;
        }
        return alpha;
    }
};
#include "quick_weapons.inc"
#include "room_state_strip.inc"
struct HistoryTicket {
    room_history::Request request;
    room_history::Reply reply;
    RoomStateStrip::Photo picture;
    std::wstring directory;
    bool queued=false,ready=false,ok=false;
};
struct HistoryPanelState {
    bool shortcut=false,opening=false,active=false;
    std::shared_ptr<HistoryTicket> ticket;
    room_history::Entry selected;
    std::wstring directory;
};
#endif
class TitleOptions;
struct WindowState
{
    NativeWindowIcons icons;
    unsigned width = 1024, height = 512, selected = 0;
    unsigned resizes = 0, minimized = 0;
    bool suspended = false;
    bool input_trace = false;
    bool input_failed = false;
    unsigned input_ticks = 0;
    bool key_down[256] = {};
    bool key_pressed[256] = {};
    bool key_blocked[256] = {};
    bool debug_fps = false;
    int door_skip_mode = 0;
#ifdef RECVX_TITLE_STATE
    std::wstring startup_state;
    bool hd_textures_available = false;
    bool state_session = false;
    RunSession run;
    MercArenaHud arena_hud;
    MercFade arena_fade;
    recvx::Quad arena_vote{};
    QuickWeapons quick;
    unsigned state_slot=RECVX_ROOM_STATE_MANUAL_FIRST;
    RoomStateStrip state_strip;
    HistoryPanelState history;
    WeaponSheet::Cache weapon_icons;
    HudFade status_fade{30000,200,1500};
    bool skipping_scene=false, exit_modal=false;
    bool playing_title_demo = false;
    unsigned wardrobe_request=0;
    recvx::Quad wardrobe_prompt{}; // Client pixels, empty outside the modal loop.
    bool extra_session=false,before_extra_shoulder=false;
    struct ShoulderMouse {
        float dx=0,dy=0;
    } shoulder_mouse;
    bool shoulder_cursor_hidden=false;
    std::unique_ptr<recvx::PcmVoice> danger_heartbeat;
    uint64_t heartbeat_generation=0;
    bool heartbeat_suppressed=false;
    struct LightHistory {
        uint64_t generation=0, serial=0;
        unsigned ids[8]={};
        float weight[8]={};
        recvx::QuadRenderer::WorldLights lights{};
        unsigned quality=0;
        bool event=false, shoulder=false, flash=false, enhanced=false;
    } light_history;
    struct Flashlight {
        uint64_t cover_serial=0;
        float clearance=1;
        std::unique_ptr<recvx::PcmVoice> click;
        uint64_t generation=0, serial=0, measurement=0;
        unsigned votes=0;
        float strength=0, brightness=0;
        bool enabled=false, sampled=false;
        uint64_t manual_generation=0;
    } flashlight;
    struct Controls {
        RecvxPhysicalPad previous{},blocked{};
        bool held[258]={},claimed[258]={};
        bool pre_menu_key[256]={},pre_menu_pad[149]={};
        // Editor, pointer and host captures quarantine a binding until release.
        bool run_used_key[256]={},run_used_pad[149]={};
        bool run_held=false,run_pressed=false;
        bool aiming=false,menu=false,pad_connected=false;
        unsigned keyboard_actions=0,context=0;
        struct FireHold {
            unsigned weapon=0;
            uint64_t room=0;
            bool interrupted=false;
        } fire;
        int wheel=0,map_steps=0;
    } controls;
    bool capture_pad=false,capture_ready=false,capture_literal=false;
    unsigned captured_pad=0;
    struct ShoulderFog {
        uint64_t generation=0;
        RecvxRoomFogState mean{};
        float reduction=0;
    } shoulder_fog;
    TitleOptions *options_panel=nullptr;
    bool binding_capture=false;
    unsigned captured_key=0;
    struct MenuMouse {
        int x=0,y=0,click=0,wheel=0;
        bool moved=false;
        int anchor_x=0,anchor_y=0;
        bool anchored=false;

        ULONGLONG last_scroll=0;
        void anchor(int u,int v) {
            anchor_x=u;anchor_y=v;
            anchored=true;
            last_scroll=GetTickCount64();
        }
        MenuMouse take(bool scrollable,int options_slop=0) {
            auto edge=*this;
            moved=false;
            click=wheel=0;
            if(edge.click)edge.wheel=0;
            if(!scrollable || edge.click)anchored=false;
            else if(edge.wheel || edge.moved) {
                // Keep a fixed origin, including between notches. Briefly allow
                // more jitter in Options, but never synthesize hover on timeout.
                const int slop=options_slop?options_slop*(GetTickCount64()-last_scroll<180u?2:1):4;
                if(anchored && (std::abs(x-anchor_x)>slop || std::abs(y-anchor_y)>slop))
                    anchored=false;
                if(edge.wheel) {
                    if(!anchored)anchor(x,y);
                    else last_scroll=GetTickCount64();
                }
                if(anchored) {
                    edge.x=anchor_x;edge.y=anchor_y;
                    edge.moved=false;
                }
            }
            return edge;
        }
    } menu_mouse;
    bool inspection_anchor_lost=false;
    int wheel_remainder=0;
    float state_blackout = 0.0f;
    bool state_key_consumed[256] = {};
    unsigned keypad_owner[10] = {}; // VK selected on physical keypad down, through its up.
    unsigned quick_modified=0;
#endif
#ifdef RECVX_INPUT
    RecvxKeyboardConfig keyboard = recvx_keyboard_defaults();
    struct DisplayRequest {
        unsigned width=0,height=0;
        bool fullscreen=false,force_windowed=false;
        RECT windowed={};
    } display;
    MenuPromptSource prompts{keyboard};
    unsigned input_hint_revision = 0;
    ULONGLONG input_hint_until = 0;
    RecvxInputDevice hint_device = RecvxInputDevice::Keyboard;
    std::wstring hint_device_name;
    RecvxHostOverlay overlay;
    RecvxHostConsole console;
    bool console_controller_guard = false;
    ULONGLONG shadow_label_update = 0;
    std::function<std::wstring(const RecvxStateCommand &)> state_handler;
#endif
};

#ifdef RECVX_TITLE_STATE
// WM_INPUT supplies relative motion. Recenter only while using the foreground
// game client. No desktop-wide ClipCursor or ShowCursor counter to unwind.
void release_shoulder_mouse(WindowState &state)
{
    if (state.shoulder_cursor_hidden) SetCursor(LoadCursorW(nullptr,IDC_ARROW));
    state.shoulder_cursor_hidden=false;
    state.danger_heartbeat.reset();
    state.shoulder_mouse={};
    recvx_monitor_release_shoulder_input();
}

// An optional local cue on the same XAudio device as game effects. Build
// the quiet two-impact PCM period once, then keep one source voice alive.
void shoulder_heartbeat(WindowState &state,const RecvxMonitorDrawViewContext *view)
{
    if(!view || !view->shoulder_hud || view->shoulder_health!=3u || view->shoulder_hp<=0) {
        state.danger_heartbeat.reset();
        return;
    }
    if(state.heartbeat_suppressed && state.heartbeat_generation==view->generation)return;
    state.heartbeat_suppressed=false;
    const auto suppress=[&](RecvxFault fault,unsigned detail) {
        if(recvx_fault_decide(fault,detail)!=RECVX_FAULT_OMIT)return false;
        state.danger_heartbeat.reset();
        state.heartbeat_generation=view->generation;
        state.heartbeat_suppressed=true;
        return true;
    };
    if(state.danger_heartbeat && state.heartbeat_generation==view->generation) {
        if(!state.danger_heartbeat->healthy() && !suppress(RECVX_FAULT_HEARTBEAT_DEVICE,0))
            recvx_title_required("player.shoulder.heartbeat-device");
        return;
    }
    state.danger_heartbeat.reset();
    try {
        static const std::vector<int16_t> heartbeat=[] {
            std::vector<int16_t> pcm(26400u);
            const auto beat=[](float t,float hz) {
                if(t<0.0f || t>0.18f)return 0.0f;
                const float decay=std::exp(-32.0f*t)*(1.0f-std::exp(-290.0f*t));
                const float a=6.2831853f*t*(hz+25.0f*std::exp(-35.0f*t));
                return decay*(std::sin(a)+0.28f*std::sin(2.12f*a));
            };
            for(size_t i=0;i<pcm.size();++i) {
                const float t=float(i)/48000.0f;
                pcm[i]=int16_t(18500.0f*(beat(t,65.0f)+0.63f*beat(t-0.146f,83.0f)));
            }
            return pcm;
        }();
        auto next=std::make_unique<recvx::PcmVoice>();
        std::string error;
        if(!next->open(48000,error) ||
           !next->play_loop(heartbeat,0.24f,0u,static_cast<uint32_t>(heartbeat.size()),error)) {
            fprintf(stderr,"Native boundary failure: boundary=player.shoulder.heartbeat generation=%llu "
                "frame=%d reason=%s\n",static_cast<unsigned long long>(view->generation),view->frame,error.c_str());
            if(!suppress(RECVX_FAULT_HEARTBEAT_START,0))recvx_title_required("player.shoulder.heartbeat");
            return;
        }
        state.heartbeat_generation=view->generation;
        state.danger_heartbeat=std::move(next);
    } catch(const std::bad_alloc &) {
        if(!suppress(RECVX_FAULT_HEARTBEAT_START,1))throw;
    }
}

void track_shoulder_mouse(HWND window,WindowState &state)
{
    if (GetForegroundWindow()!=window || state.suspended) return;
    RECT bounds{};
    POINT cursor{};
    if (!GetClientRect(window,&bounds) || !GetCursorPos(&cursor) ||
        !ScreenToClient(window,&cursor) || (!state.shoulder_cursor_hidden && !PtInRect(&bounds,cursor))) return;
    POINT center{bounds.right/2,bounds.bottom/2};
    if (!ClientToScreen(window,&center) || !SetCursorPos(center.x,center.y)) return;
    state.shoulder_cursor_hidden=true;
    SetCursor(nullptr);
}
#endif

recvx::GraphicsOptions native_graphics_options(const WindowState &state)
{
#ifdef RECVX_INPUT
    return state.keyboard.graphics;
#else
    (void)state;return {};
#endif
}

#ifdef RECVX_INPUT
constexpr unsigned native_host_count=unsigned(RecvxHostAction::Count);
#else
constexpr unsigned native_host_count=4;
#endif
unsigned native_host_action(const WindowState &state, unsigned key)
{
#ifdef RECVX_INPUT
    return static_cast<unsigned>(recvx_keyboard_host_action(state.keyboard, key));
#else
    (void)state;
    const unsigned keys[] = {VK_F3, VK_F4, VK_F5, VK_F6};
    for (unsigned i = 0; i < native_host_count; ++i) if (keys[i] == key) return i;
    return native_host_count;
#endif
}

#ifdef RECVX_INPUT
bool host_overlay_frame(void *context,recvx::QuadRenderer &renderer,unsigned width,unsigned height,bool fps_ready,double fps)
{
    auto &state=*static_cast<WindowState *>(context);
#ifdef RECVX_TITLE_STATE
    // Only the swap-chain backbuffer is bound here. Keep the retained scene,
    // PS2 fade and diagnostic readbacks intact across repeated presents.
    const bool covered=state.skipping_scene && !state.exit_modal && !state.console.open();
    if(covered)state.overlay.put("scene-skip",recvx_host_localized(L"Skipping…",L"正在跳过…",L"スキップ中…"),1);
    else state.overlay.hide("scene-skip");
    const auto black_layer=[&](float alpha) {
        if(alpha<=0.0f)return true;
        constexpr unsigned slot=recvx::QuadRenderer::host_fade_texture_slot;
        static const uint8_t black[] = {0,0,0,255};
        const recvx::Quad cover = {0,0,float(width),float(height),0,0,1,1,{1,1,1,alpha}};
        if ((!renderer.texture_available(slot) && !renderer.texture_slot(slot,1,1,black,sizeof(black))) ||
            !renderer.select_texture(slot) || !renderer.draw(cover,true,false)) return false;
        return true;
    };
    if(!black_layer(covered?1.0f:state.state_blackout))return false;
#endif
    const unsigned revision=recvx_input_revision();
    if(revision!=state.input_hint_revision) {
        // Revision1 initializes the mapping and must remain silent, even if
        // first observed after two samples in the same message-loop turn.
        if(revision>1)state.input_hint_until=GetTickCount64()+3000;
        state.input_hint_revision=revision;state.hint_device=recvx_input_device();
        state.hint_device_name=recvx_input_device_name();
    }
    if(state.keyboard.controller.switch_hint && GetTickCount64()<state.input_hint_until) {
        const auto device=state.hint_device;
        const wchar_t *name=!state.hint_device_name.empty()?state.hint_device_name.c_str():
            device==RecvxInputDevice::Keyboard?recvx_host_localized(L"Keyboard",L"键盘",L"キーボード"):
            device==RecvxInputDevice::DualSense?L"DualSense Wireless Controller":
            device==RecvxInputDevice::XInput?L"XInput Controller":
            recvx_host_localized(L"Controller",L"手柄",L"コントローラー");
        state.overlay.put("input",std::wstring(recvx_host_localized(L"Input: ",L"输入方式：",L"入力："))+name,state.keyboard.input_row);
    } else state.overlay.hide("input");
    if(state.debug_fps) {
        wchar_t label[64];
        const auto prefix=recvx_host_localized(L"FPS",L"帧率",L"フレームレート");
        if(fps_ready)swprintf_s(label,L"%ls: %.1f",prefix,fps);else swprintf_s(label,L"%ls: --.-",prefix);
        state.overlay.put("fps",label,state.keyboard.fps_row);
    } else state.overlay.hide("fps");
#ifndef RECVX_DISTRIBUTION
    const auto overlay_now=GetTickCount64();
    if(state.keyboard.shadow_lighting_debug && overlay_now>=state.shadow_label_update) {
        state.shadow_label_update=overlay_now+100; // Bound text rasterization to 10 Hz.
        recvx::ShadowDebugInfo info{};
        if(renderer.shadow_debug_info(info) && info.valid) {
            wchar_t label[384],identity[64];
            if(info.target==-3)swprintf_s(identity,L"lighter");
            else if(info.source_record==UINT32_MAX)swprintf_s(identity,L"unidentified");
            else swprintf_s(identity,L"%ls#%u",info.source_event?L"event":L"room",info.source_record);
            swprintf_s(label,L"Shadow: %ls type=%u slot=%d root=(%.2f,%.2f,%.2f) pos=(%.2f,%.2f,%.2f) effective_raw=%.5f shadow_strength=%.3f visibility=%.3f dir=(%.2f,%.2f,%.2f) eligible=%u excluded=%u state=%ls",
                identity,info.source_type,info.target,info.anchor[0],info.anchor[1],info.anchor[2],
                info.light_position[0],info.light_position[1],info.light_position[2],info.effective_brightness,info.shadow_strength,info.visibility,
                info.direction[0],info.direction[1],info.direction[2],info.candidates,info.excluded,
                info.switching?L"pending-switch":info.fading?L"fade-out":info.target==-2?L"no-source":L"tracking");
            state.overlay.put("shadow-light",label,0);
        } else state.overlay.put("shadow-light",L"Shadow light: unavailable",0);
    } else if(!state.keyboard.shadow_lighting_debug) {
        state.overlay.hide("shadow-light");state.shadow_label_update=0;
    }
    state.console.publish(state.overlay,width,height);
#endif
#ifdef RECVX_TITLE_STATE
    RecvxMercHud merc_hud{};
    const bool show_merc=!covered && state.state_blackout<=0 && recvx_monitor_merc_snapshot(&merc_hud);
    if(show_merc && !merc_hud.solo)state.overlay.put("merc.practice",merc_hud_text(merc_hud),1);
    else state.overlay.hide("merc.practice");
    if(show_merc && merc_hud.solo) {
        if(!state.console.open() && !state.exit_modal && !recvx_monitor_options_active() &&
           !recvx_monitor_inventory_room_hidden() && !recvx_monitor_map_frame() &&
           !state.arena_hud.draw(renderer,width,height,merc_hud))return false;
    } else if(!recvx_monitor_merc_session() && !state.arena_hud.retire(renderer))return false;
    if(state.state_session && !state.exit_modal && !state.playing_title_demo && !state.console.open() &&
       !covered && state.wardrobe_prompt.right<=state.wardrobe_prompt.left &&
       state.state_blackout<=0 && state.keyboard.quick_weapons && state.keyboard.shoulder_view &&
       !state.quick.draw(renderer,state.keyboard,width,height,state.weapon_icons))return false;
    if(state.state_session && !state.exit_modal && !state.playing_title_demo && !state.console.open() &&
       !covered && state.wardrobe_prompt.right<=state.wardrobe_prompt.left && state.state_blackout<=0 &&
       state.keyboard.speedrun_timer && state.run.panel && !recvx_monitor_options_active() &&
       !recvx_monitor_inventory_room_hidden() && !recvx_monitor_map_frame() &&
       !recvx_monitor_terminal_open() && !recvx_monitor_typewriter_menu() &&
       !state.run.panel->draw(renderer,state.keyboard,width,height))return false;
    if(state.state_session && state.keyboard.modern_saves && state.state_strip.fade.fade_at &&
       !state.extra_session && !state.playing_title_demo && !covered && !state.console.open() &&
       !state.exit_modal && !state.suspended && state.state_blackout<=0 &&
       state.wardrobe_prompt.right<=state.wardrobe_prompt.left &&
       !recvx_monitor_options_active() && !recvx_monitor_inventory_ui_active() &&
       !recvx_monitor_typewriter_menu() && !recvx_monitor_terminal_open() &&
       !recvx_monitor_map_frame() && !recvx_monitor_door_active() && !recvx_monitor_door_blackout() &&
       !recvx_monitor_gameover_draw() && !recvx_monitor_cinematic_input() &&
#ifdef RECVX_MOVIE_DECODER
       !recvx_movie_runtime_active(nullptr) &&
#endif
       !state.state_strip.gameplay(renderer,width,height,state.keyboard.quick_weapons && state.keyboard.shoulder_view,
                                   state.keyboard.states.protect_auto))return false;
#endif
    if(!state.overlay.draw(renderer,width,height))return false;
#ifdef RECVX_TITLE_STATE
    if(state.arena_vote.right>state.arena_vote.left) {
        // Dim a fresh copy of the scene. The fade texture is solid black.
        auto panel=state.arena_vote;
        panel.color[3]=0.82f;
        if(!black_layer(0.46f) || !renderer.draw(panel,true,false) ||
           !renderer.select_texture(recvx::QuadRenderer::arena_menu_slot+3) ||
           !renderer.draw(state.arena_vote,true,true))return false;
    }
    // Redraw only the transparent menu on each fresh backbuffer copy.
    // Its texture belongs to the synchronous wardrobe loop.
    if(state.wardrobe_prompt.right>state.wardrobe_prompt.left &&
       (!renderer.select_texture(recvx::QuadRenderer::exit_prompt_texture_slot) ||
        !renderer.draw(state.wardrobe_prompt,true,true)))return false;
    if(!state.exit_modal && !state.console.open() && !black_layer(state.arena_fade.sample()))return false;
#endif
    return true;
}
// WM_SIZE owns the actual client dimensions. Compare requests separately so
// saving unrelated options preserves a manually resized or maximized window.
bool apply_window_display(HWND window,WindowState &state)
{
    const auto &config=state.keyboard;
    auto &last=state.display;
    const bool fullscreen=config.fullscreen && !last.force_windowed;
    if(last.width && last.fullscreen==fullscreen &&
       (fullscreen || (last.width==config.width && last.height==config.height))) {
        last.width=config.width;last.height=config.height;
        return true;
    }

    MONITORINFO monitor={};monitor.cbSize=sizeof(monitor);
    if(!GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&monitor))return false;
    const bool maximized=IsZoomed(window)!=FALSE;
    if(maximized)ShowWindow(window,SW_RESTORE);
    RECT previous={};
    const DWORD style=static_cast<DWORD>(GetWindowLongPtrW(window,GWL_STYLE));
    const DWORD target=(style & ~(WS_POPUP|WS_OVERLAPPEDWINDOW)) |
                       (fullscreen?WS_POPUP:WS_OVERLAPPEDWINDOW);
    const UINT flags=SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED;
    const auto set_style=[window](DWORD bits) {
        SetLastError(0);
        return SetWindowLongPtrW(window,GWL_STYLE,static_cast<LONG_PTR>(bits))!=0 || GetLastError()==0;
    };
    if(!GetWindowRect(window,&previous) || (target!=style && !set_style(target))) {
        if(maximized)ShowWindow(window,SW_MAXIMIZE);
        return false;
    }

    const RECT &area=fullscreen?monitor.rcMonitor:monitor.rcWork;
    const LONG width=fullscreen?area.right-area.left:static_cast<LONG>(config.width);
    const LONG height=fullscreen?area.bottom-area.top:static_cast<LONG>(config.height);
    RECT frame={0,0,width,height};
    bool ok=fullscreen || AdjustWindowRectEx(&frame,target,FALSE,
        static_cast<DWORD>(GetWindowLongPtrW(window,GWL_EXSTYLE)))!=FALSE;
    LONG cx=frame.right-frame.left,cy=frame.bottom-frame.top;
    const RECT &origin=last.fullscreen && last.windowed.right>last.windowed.left?last.windowed:previous;
    // System-DPI frame metrics can differ from the window's current monitor.
    // Correct once using the measured client after the non-client frame changes.
    for(int pass=0;ok && pass<2;++pass) {
        const LONG x=std::clamp(origin.left,area.left,(std::max)(area.left,area.right-cx));
        const LONG y=std::clamp(origin.top,area.top,(std::max)(area.top,area.bottom-cy));
        RECT client={};
        ok=SetWindowPos(window,nullptr,x,y,cx,cy,flags) && GetClientRect(window,&client);
        if(!ok || (client.right==width && client.bottom==height))break;
        if(fullscreen) {ok=false;break;}
        if(pass==1) {
            // A system tracking limit must not make a saved size block startup.
            fprintf(stderr,"Native display constrained: requested=%ldx%ld actual=%ldx%ld\n",
                    width,height,client.right,client.bottom);
            break;
        }
        cx+=width-client.right;cy+=height-client.bottom;
    }
    if(!ok) {
        if(target!=style)set_style(style);
        SetWindowPos(window,nullptr,previous.left,previous.top,previous.right-previous.left,
                     previous.bottom-previous.top,flags);
        if(maximized)ShowWindow(window,SW_MAXIMIZE);
        return false;
    }
    if(last.width)
        fprintf(stderr,"Native display applied: mode=%s configured=%ux%u client=%ux%u\n",
                fullscreen?"borderless-fullscreen":"windowed",config.width,config.height,state.width,state.height);
    if(fullscreen)last.windowed=previous;
    last.width=config.width;last.height=config.height;last.fullscreen=fullscreen;
    return true;
}

#ifdef RECVX_MOVIE_DECODER
static void apply_movie_selection(bool hd)
{
    const auto language=recvx_ui_language();
    const bool chinese=language==RecvxUiLanguage::Chinese || language==RecvxUiLanguage::TraditionalChinese;
    recvx_movie_runtime_set_region(chinese ? RECVX_MOVIE_ZH :
        (language==RecvxUiLanguage::Japanese ? RECVX_MOVIE_JP : RECVX_MOVIE_US));
    recvx_movie_runtime_set_hd(hd);
}
#endif

void apply_extra_assets(const RecvxKeyboardConfig &config)
{
    static_assert(recvx_wii_count==unsigned(darkside::None) && unsigned(darkside::Alfred)==3u);
    darkside::Selection selection{};
    for(unsigned role=0;role<recvx_wii_count;++role)selection.variant[role]=config.wii_cast[role];
    darkside::select(selection);
    recvx_dc_select(config.dc_steve,config.dc_wesker);
    recvx_dc_duel_select(config.dc_duel);
#ifdef RECVX_TITLE_STATE
    recvx_monitor_set_claire_costume_override(config.claire_costume);
#endif
}

void apply_console_settings(HWND window,WindowState &state)
{
    if(!apply_window_display(window,state))
        fprintf(stderr,"Native display apply failed: fullscreen=%d configured=%ux%u client=%ux%u\n",
                state.keyboard.fullscreen?1:0,state.keyboard.width,state.keyboard.height,state.width,state.height);
    recvx_ui_language_set(state.keyboard.language);
    recvx_ui_subtitles_set(state.keyboard.subtitles);
#ifdef RECVX_MOVIE_DECODER
    apply_movie_selection(state.keyboard.hd_movies);
#endif
    SetWindowTextW(window,recvx_native_window_title());
    state.debug_fps=state.keyboard.fps_overlay;state.door_skip_mode=state.keyboard.door_skip_mode;
#ifdef RECVX_TITLE_STATE
    // 仅运行中切换声道失败可沿用上次已提交的矩阵。初次设备创建仍须成功。
    if(recvx_pcm_native_output(state.keyboard.mono_output?1:0) &&
       recvx_fault_decide(RECVX_FAULT_AUDIO_MATRIX,unsigned(state.keyboard.mono_output))!=RECVX_FAULT_FALLBACK)
        recvx_title_required("Native audio output matrix update failed");
    recvx_title_vibration_enable(state.keyboard.pad_vibration?1:0);
    apply_extra_assets(state.keyboard);
#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)
    recvx_monitor_set_aim_debug(state.keyboard.aim_debug);
#endif
    if (state.playing_title_demo) return; // Defer gameplay settings to the next player session.
    recvx_monitor_set_door_skip_always(state.door_skip_mode);
    recvx_monitor_set_auto_shoulder_swap(state.keyboard.auto_shoulder_swap);
    if(state.extra_session) {
        state.keyboard.shoulder_view=recvx_monitor_merc_session()?
            recvx_monitor_merc_view()==RECVX_MERC_MODERN:recvx_monitor_battle_view()==RECVX_BATTLE_MODERN;
        state.console.synchronize(state.keyboard);
    }
    recvx_monitor_set_shoulder_view(state.keyboard.shoulder_view);
    recvx_monitor_enemy_hud_enabled(state.keyboard.enemy_health!="off" || state.keyboard.enemy_damage_numbers);
    recvx_actor_set_handgun_kills(state.keyboard.handgun_kill_all,state.keyboard.handgun_kill_enemies);
    recvx_actor_set_random_headshots(state.keyboard.handgun_random_headshot);
    recvx_actor_set_head_gore(state.keyboard.head_gore);
    recvx_actor_set_hunter_decapitation(state.keyboard.hunter_decapitation);
    recvx_actor_set_player_tests(state.keyboard.invincible,state.keyboard.lock_hp,
        state.keyboard.infinite_ammo,state.keyboard.infinite_healing);
    state.run.inspect(state.keyboard);
#endif
}
#ifdef RECVX_TITLE_STATE
void service_player_appearance(WindowState &state)
{
    // Only a published gameplay frame can acknowledge a menu change. In
    // particular, Battle's selection checkpoint installs the original player
    // before the contestant, loadout and view have been selected.
    if (!recvx_monitor_room_frame_ready() || !recvx_monitor_player_resource() ||
        recvx_monitor_ranking_frame(nullptr) || recvx_monitor_retry_loading()) return;
    if (recvx_monitor_merc_session()) return;
    if (state.extra_session) {
        const auto *events = recvx_monitor_event_runtime();
        if (recvx_monitor_battle_view() < 0 || (events && events->battle_selection_mask)) return;
    }
    const auto requested = state.keyboard.player_appearance;
    const auto current = recvx_monitor_selected_appearance();
    const bool pending = state.console.appearance_pending();
    static RecvxPlayerAppearance last_reported_request = RECVX_PLAYER_APPEARANCE_COUNT;
    const auto acknowledge=[&](bool success,const char *detail) {
        const auto saved=state.console.appearance_feedback(success,requested,detail);
        if(!pending && success)return;
        const auto *notice=!success?
            recvx_host_localized(L"Cannot switch now. Previous look retained.",L"切换失败，已保留原外观。",L"外見を変更できませんでした。"):
            saved!=RecvxHostConsole::SaveResult::Saved?
            recvx_host_localized(L"Appearance changed, but INI not saved.",L"外观已切换，配置写入失败。",L"外見を変更しましたが、保存できませんでした。"):
            recvx_host_localized(L"Appearance changed",L"已切换角色外观",L"外見を変更しました");
        state.overlay.put("appearance",notice,1,2.5);
    };
    if (requested == current) {
        last_reported_request = RECVX_PLAYER_APPEARANCE_COUNT;
        if (pending) acknowledge(true,nullptr);
        return;
    }
    if (requested != last_reported_request) {
        fprintf(stderr, "Native player appearance request: model=%s current=%s battle=%d generation=%llu\n",
            recvx_player_appearance_name(requested), recvx_player_appearance_name(current),
            int(state.extra_session), static_cast<unsigned long long>(recvx_monitor_room_generation()));
        last_reported_request = requested;
    }

    char error[192] = {};
    const int status = recvx_monitor_apply_player_appearance(requested, error, sizeof(error));
    if (status == RECVX_PLAYER_APPEARANCE_WAITING) return;
    last_reported_request = RECVX_PLAYER_APPEARANCE_COUNT;
    if (status != 0) {
        state.keyboard.player_appearance = current;
        state.console.synchronize(state.keyboard);
        fprintf(stderr, "Native player appearance rejected: model=%s reason=%s\n",
            recvx_player_appearance_name(requested), error);
    }
    acknowledge(status==0,error);
}
#endif
void clear_console_input(WindowState &state)
{
    memset(state.key_down,0,sizeof(state.key_down));memset(state.key_pressed,0,sizeof(state.key_pressed));
    for(unsigned key=0;key<256;++key)state.key_blocked[key]=(GetAsyncKeyState(int(key))&0x8000)!=0;
    state.console_controller_guard=true;
#ifdef RECVX_TITLE_STATE
    release_shoulder_mouse(state);
    state.menu_mouse={};state.wheel_remainder=0;
    state.inspection_anchor_lost=true;
    state.captured_key=state.captured_pad=0;
    memset(state.state_key_consumed,0,sizeof(state.state_key_consumed));
    memset(state.keypad_owner,0,sizeof(state.keypad_owner));
    recvx_monitor_terminal_clear();
    recvx_monitor_clear_run_input();
    state.history.shortcut=false;
    state.controls={};
    state.quick.hide();
#endif
}
#ifdef RECVX_TITLE_STATE
#include "wardrobe_target.inc"
#include "control_sample.inc"
#endif
bool sample_window_input(WindowState &state,bool focused,const bool (&keys)[256],uint8_t (&packet)[32],int &connected,bool shoulder=false,bool fixed_start=false,int *map_pressure=nullptr,bool *lamp_button=nullptr,bool lamp_active=false,unsigned *movie_buttons=nullptr,bool gameplay=false,bool cards=false)
{
    if(movie_buttons)*movie_buttons=0;
    if(map_pressure)*map_pressure=0;
    if(state.console.open()) {
        // Keep the source controller connected and neutral while the host
        // console owns input; do not manufacture a pad-unplug notification.
        recvx_xinput_packet(XINPUT_GAMEPAD{},packet);connected=1;return true;
    }
    RecvxPhysicalPad physical{};
    if(!recvx_controller_read(state.keyboard.controller,focused,packet,connected,false,nullptr,
                              &physical)) {
#ifdef RECVX_TITLE_STATE
        // 驱动已撤下执行器。清掉本次物理采样，沿用正常的无手柄键鼠合并路径。
        if(!state.keyboard.enabled ||
           recvx_fault_decide(RECVX_FAULT_CONTROLLER_READ,0)!=RECVX_FAULT_FALLBACK)return false;
        physical={};
        connected=0;
        recvx_xinput_packet(XINPUT_GAMEPAD{},packet);
#else
        return false;
#endif
    }
    if(state.console_controller_guard && focused) {
        // Controller release must not gate fresh keyboard input. Quantized
        // centered axes may be 127 or 128 (XInput reverses Y), not exactly128.
        bool held=connected && (packet[2]!=255 || packet[3]!=255);
        for(unsigned axis=4;connected && axis<8;++axis)
            if(packet[axis]<127 || packet[axis]>128)held=true;
        for(unsigned code=1;code<=132;++code)if(physical.pressure[code])held=true;
        if(held) {
            physical={};
            if(map_pressure)*map_pressure=0;
            recvx_xinput_packet(XINPUT_GAMEPAD{},packet);
        }
        else {
            state.console_controller_guard=false;
            fputs("Native console input: controller release accepted; keyboard owner independent\n",stderr);
        }
    }
    bool released_keys[256]={};
    for(unsigned key=0;key<256;++key) {
        // WM_KEYUP can be consumed during the console's modal loop. Release
        // only that key's quarantine, never wait for all devices to be idle.
        // A mouse-up outside the client need not generate a window message.
        // Only release stale levels here. The normal edge latch retains taps.
        if(key>=VK_LBUTTON && key<=VK_XBUTTON2 && key!=VK_CANCEL && state.key_down[key] &&
           !(GetAsyncKeyState(int(key))&0x8000))state.key_down[key]=false;
        bool keypad_held=false;
#ifdef RECVX_TITLE_STATE
        if(key>=VK_NUMPAD0 && key<=VK_NUMPAD9)keypad_held=state.keypad_owner[key-VK_NUMPAD0]==key;
#endif
        if(state.key_blocked[key] && !keypad_held && !(GetAsyncKeyState(int(key))&0x8000))state.key_blocked[key]=false;
        released_keys[key]=!state.key_blocked[key] && keys[key] && (state.key_down[key] || state.key_pressed[key])
#ifdef RECVX_TITLE_STATE
            && !(!fixed_start && state.state_session && state.keyboard.modern_saves && !state.extra_session && recvx_keyboard_state_key(state.keyboard,key))
#endif
            ;
    }
#ifdef RECVX_TITLE_STATE
    if(focused)
        return sample_controls(state,released_keys,packet,connected,physical,shoulder,gameplay,
                               fixed_start,map_pressure,lamp_button,lamp_active,movie_buttons,cards);
#else
    (void)cards;(void)gameplay;(void)lamp_button;(void)lamp_active;(void)fixed_start;
#endif
    recvx_controller_observe(packet,connected,map_pressure?*map_pressure:0);
    state.prompts.layout(shoulder);
    recvx_keyboard_merge(state.keyboard,released_keys,focused,packet,connected,shoulder);
    return true;
}
void consume_game_key_edges(WindowState &state)
{
    // A host-action edge pumped inside a game pacing wait belongs to the next
    // host scan, not the PS2 Pad sample that ends that wait.
    for (unsigned key=0;key<256;++key) {
        bool host_key=false;
        for (unsigned mapped:state.keyboard.soft_reset) if (mapped && mapped==key) host_key=true;
        if (!host_key) state.key_pressed[key]=false;
    }
}
#endif

bool attach_host_window(recvx::QuadRenderer &renderer,HWND window)
{
#ifdef RECVX_INPUT
    auto *state=reinterpret_cast<WindowState *>(GetWindowLongPtrW(window,GWLP_USERDATA));
    if(!state || !renderer.attach_window(window,&state->debug_fps))return false;
#ifdef RECVX_TITLE_STATE
    state->hd_textures_available=renderer.hd_textures_available();
#endif
    renderer.host_overlay(host_overlay_frame,state);
    return renderer.display_adjust(state->keyboard.display_offset_x,state->keyboard.display_offset_y);
#else
    return renderer.attach_window(window);
#endif
}

LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wp, LPARAM lp)
{
    auto *state = reinterpret_cast<WindowState *>(GetWindowLongPtrW(window, GWLP_USERDATA));
    // Split generic Win32 modifiers before binding capture or game input.
    if(message==WM_KEYDOWN || message==WM_SYSKEYDOWN || message==WM_KEYUP || message==WM_SYSKEYUP) {
        const bool extended=(lp&(1LL<<24))!=0;
#if defined(RECVX_INPUT) && defined(RECVX_TITLE_STATE)
        // NumLock and Shift may turn non-E0 keypad messages into navigation
        // keys. Keep the first mapping through repeats, F10 and modal changes.
        if(state && !extended) {
            const unsigned scan=unsigned((lp>>16)&255);
            const unsigned digit=scan==0x48 && (wp==VK_UP || wp==VK_NUMPAD8) ? 8u :
                scan==0x4c && (wp==VK_CLEAR || wp==VK_NUMPAD5) ? 5u :
                scan==0x4b && (wp==VK_LEFT || wp==VK_NUMPAD4) ? 4u :
                scan==0x4d && (wp==VK_RIGHT || wp==VK_NUMPAD6) ? 6u : 0u;
            if(digit && !state->console.open()) {
                auto &owner=state->keypad_owner[digit];
                const bool up=message==WM_KEYUP || message==WM_SYSKEYUP;
                if(!up && !(lp&(1LL<<30))) {
                    if(state->suspended || GetForegroundWindow()!=window)return 0;
                    const bool classic=state->state_session && !state->playing_title_demo &&
                        !state->keyboard.shoulder_view && !state->controls.menu && !state->exit_modal;
                    owner=(classic || state->binding_capture) ? VK_NUMPAD0+digit : unsigned(wp);
                }
                if(!owner)return 0;
                wp=owner;
                if(up)owner=0;
            }
        }
#endif
        if(wp==VK_CONTROL)wp=extended?VK_RCONTROL:VK_LCONTROL;
        if(wp==VK_MENU)wp=extended?VK_RMENU:VK_LMENU;
        if(wp==VK_RMENU || wp==VK_RCONTROL)return 0;
        if(wp==VK_LCONTROL && (message==WM_KEYDOWN || message==WM_SYSKEYDOWN)) {
            // AltGr layouts synthesize LCtrl immediately before extended Alt.
            MSG next{};
            const DWORD stamp=static_cast<DWORD>(GetMessageTime());
            if(PeekMessageW(&next,nullptr,WM_KEYFIRST,WM_KEYLAST,PM_NOREMOVE) &&
               (next.message==WM_SYSKEYDOWN || next.message==WM_KEYDOWN) &&
               next.wParam==VK_MENU && (next.lParam&(1LL<<24)) &&
               next.time==stamp)return 0;
        }
    }
    if (message == WM_NCCREATE)
    {
        state = static_cast<WindowState *>(reinterpret_cast<CREATESTRUCTW *>(lp)->lpCreateParams);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
    }
#ifdef RECVX_TITLE_STATE
    if(state && !state->suspended && !state->console.open() && GetForegroundWindow()==window) {
        const unsigned button=message==WM_LBUTTONDOWN || message==WM_LBUTTONUP ? VK_LBUTTON :
            message==WM_RBUTTONDOWN || message==WM_RBUTTONUP ? VK_RBUTTON :
            message==WM_MBUTTONDOWN || message==WM_MBUTTONUP ? VK_MBUTTON :
            message==WM_XBUTTONDOWN || message==WM_XBUTTONUP ?
                (HIWORD(wp)==XBUTTON1 ? VK_XBUTTON1 : VK_XBUTTON2) : 0u;
        if(button) {
            const bool down=message==WM_LBUTTONDOWN || message==WM_RBUTTONDOWN ||
                message==WM_MBUTTONDOWN || message==WM_XBUTTONDOWN;
            if(!down)state->key_blocked[button]=state->key_down[button]=false;
            else if(state->binding_capture) {
                if(!state->captured_key && (!state->capture_pad || button==VK_RBUTTON))
                    state->captured_key=button;
                state->key_blocked[button]=true;
                return 0;
            } else if(!state->key_blocked[button]) {
                state->key_pressed[button]=state->key_down[button]=true;
            }
        }
        if(message==WM_MOUSEWHEEL) {
            const int delta=GET_WHEEL_DELTA_WPARAM(wp);
            if(state->binding_capture) {
                if(!state->capture_pad && !state->captured_key)
                    state->captured_key=delta>0?recvx_wheel_up:recvx_wheel_down;
                return 0;
            }
            state->controls.wheel=std::clamp(state->controls.wheel+delta,-8*WHEEL_DELTA,8*WHEEL_DELTA);
            POINT point={static_cast<short>(LOWORD(lp)),static_cast<short>(HIWORD(lp))};
            auto &pointer=state->menu_mouse;
            if(!pointer.click && ScreenToClient(window,&point)) {
                pointer.x=int(point.x);pointer.y=int(point.y);
                pointer.wheel=std::clamp(pointer.wheel+int(GET_WHEEL_DELTA_WPARAM(wp)),-8*WHEEL_DELTA,8*WHEEL_DELTA);
            }
        } else if(message==WM_MOUSEMOVE || message==WM_LBUTTONDOWN || message==WM_RBUTTONDOWN) {
            auto &pointer=state->menu_mouse;
            // Latch the coordinates of the button edge, even if another
            // WM_MOUSEMOVE arrives before the next 30 Hz menu scan.
            if(!pointer.click) {
                pointer.x=static_cast<short>(LOWORD(lp));
                pointer.y=static_cast<short>(HIWORD(lp));
                pointer.moved=true;
                pointer.click=message==WM_LBUTTONDOWN ? 1 : message==WM_RBUTTONDOWN ? 2 : 0;
            }
        }
        if(state->binding_capture && wp<256 && wp!=VK_HOME &&
           (message==WM_KEYDOWN || (message==WM_SYSKEYDOWN && wp!=VK_F4))) {
            if(!(lp&(1LL<<30)) && (!state->capture_pad || wp==VK_ESCAPE || wp==VK_DELETE)) {
                state->captured_key=unsigned(wp);
                state->capture_literal=!state->capture_pad && (wp==VK_ESCAPE || wp==VK_DELETE) &&
                    (GetKeyState(VK_SHIFT)&0x8000)!=0;
            }
            state->key_blocked[wp]=true;
            state->key_pressed[wp]=state->key_down[wp]=false;
            return 0;
        }
    }
    if(state && (message==WM_KILLFOCUS || (message==WM_SIZE && wp==SIZE_MINIMIZED))) {
#ifdef RECVX_INPUT
        state->controls.fire={};
        // A minimized window can skip all subsequent input ticks. Retire
        // the active route now without sampling hardware or advancing Pad.
        if(!state->input_trace) {
            uint8_t neutral[32]{};
            int disconnected=0;
            recvx_controller_sample(state->keyboard.controller,false,neutral,disconnected);
        }
#endif
        recvx_monitor_clear_run_input();
        recvx_monitor_terminal_clear();
    }
    // Focus loss may suspend menu scans until the pointer is back inside.
    if(state && (message==WM_MOUSELEAVE || message==WM_KILLFOCUS ||
                 message==WM_ENTERSIZEMOVE || message==WM_SIZE)) {
        state->inspection_anchor_lost=true;
        state->menu_mouse.anchored=false;
    }
    if(state && (message==WM_DESTROY || message==WM_ENTERSIZEMOVE || message==WM_SIZE)) {
        state->menu_mouse={};state->wheel_remainder=0;
        if(message!=WM_SIZE || wp==SIZE_MINIMIZED) {
            recvx_input_release_triggers();
            release_shoulder_mouse(*state);
        }
    }
    if (state && state->shoulder_cursor_hidden) {
        if (message==WM_SETCURSOR && LOWORD(lp)==HTCLIENT && GetForegroundWindow()==window) {
            SetCursor(nullptr);
            return TRUE;
        }
    }
#endif
    if (state && message == WM_SIZE)
    {
        state->suspended = wp == SIZE_MINIMIZED || !LOWORD(lp) || !HIWORD(lp);
        if (state->suspended)
            state->minimized++;
        else
        {
            state->width = LOWORD(lp);
            state->height = HIWORD(lp);
            state->resizes++;
        }
        return 0;
    }
    if(state && message==WM_DPICHANGED) {
        state->icons.set(window,state->icons.current?state->icons.current:RECVX_ICON_VERONICA,LOWORD(wp));
        const auto *rect=reinterpret_cast<const RECT *>(lp);
        SetWindowPos(window,nullptr,rect->left,rect->top,rect->right-rect->left,rect->bottom-rect->top,SWP_NOZORDER|SWP_NOACTIVATE);
        return 0;
    }
#ifdef RECVX_INPUT
    if(state && message==WM_CREATE) {
        // Metadata alongside normal WM_KEY messages; never take over game input.
        RAWINPUTDEVICE keyboard{0x01,0x06,0,window};
#ifdef RECVX_TITLE_STATE
        RAWINPUTDEVICE pointer{0x01,0x02,0,window};
        if(!RegisterRawInputDevices(&pointer,1,sizeof(pointer)))
            fprintf(stderr,"Native shoulder mouse unavailable: registration_error=%lu\n",GetLastError());
#endif
        if(!RegisterRawInputDevices(&keyboard,1,sizeof(keyboard)))
            fprintf(stderr,"Native keyboard hardware name unavailable: registration_error=%lu\n",GetLastError());
    }
    if(state && message==WM_INPUT && !state->console.open() && GetForegroundWindow()==window) {
        RAWINPUT input{};UINT bytes=sizeof(input);
        if(GetRawInputData(reinterpret_cast<HRAWINPUT>(lp),RID_INPUT,&input,&bytes,sizeof(RAWINPUTHEADER))!=UINT(-1)) {
            if(input.header.dwType==RIM_TYPEKEYBOARD && !(input.data.keyboard.Flags&RI_KEY_BREAK))
                recvx_input_keyboard_source(input.header.hDevice);
#ifdef RECVX_TITLE_STATE
            if(input.header.dwType==RIM_TYPEMOUSE && state->keyboard.shoulder_view &&
               state->state_session && !state->playing_title_demo && !state->suspended) {
                const auto &mouse=input.data.mouse;
                auto &motion=state->shoulder_mouse;
                if(!(mouse.usFlags&MOUSE_MOVE_ABSOLUTE)) {
                    motion.dx+=float(mouse.lLastX);
                    motion.dy+=float(mouse.lLastY);
                }
            }
#endif
        }
        // DefWindowProc must still clean up foreground raw-input messages.
    }
#ifndef RECVX_DISTRIBUTION
    if(state && message==WM_CHAR) {
        if(state->console.open()) {
            state->console.character(wchar_t(wp),state->keyboard,[&](){apply_console_settings(window,*state);});
            if(!state->console.open())clear_console_input(*state);
        }
        return 0;
    }
    if(state && (message==WM_KEYDOWN || message==WM_SYSKEYDOWN) && wp==VK_HOME) {
        if(!(lp&(1LL<<30))) {
#ifdef RECVX_TITLE_STATE
            // A slider may still own the mouse when menu ticks are suspended.
            if(GetCapture()==window)ReleaseCapture();
#endif
            state->console.toggle();
            clear_console_input(*state);
        }
        return 0;
    }
    if(state && state->console.open() && (message==WM_KEYDOWN || message==WM_SYSKEYDOWN) && !(message==WM_SYSKEYDOWN && wp==VK_F4)) {
        state->console.key(unsigned(wp),state->keyboard,[&](){apply_console_settings(window,*state);});
        if(!state->console.open())clear_console_input(*state);
        return 0;
    }
    if(state && (message==WM_KEYUP || message==WM_SYSKEYUP) && (wp==VK_HOME || state->console.open()))return 0;
#endif
#endif
#if defined(RECVX_INPUT) && defined(RECVX_TITLE_STATE)
    // TranslateMessage may enqueue WM_SYSCHAR before the keydown is consumed.
    if(state && message==WM_SYSCHAR && wp>='0' && wp<='9' &&
       (lp&(1LL<<29)) && state->keyboard.modern_saves && state->state_session)return 0;
    if (state && wp<256 && (message==WM_KEYUP || message==WM_SYSKEYUP) && state->state_key_consumed[wp]) {
        state->state_key_consumed[wp]=false;
        state->key_down[wp]=state->key_pressed[wp]=state->key_blocked[wp]=false;
        return 0;
    }
    if(state && wp<256 && (message==WM_KEYDOWN || message==WM_SYSKEYDOWN) &&
       state->state_key_consumed[wp])return 0;
    if(state && state->state_session && !state->exit_modal && state->keyboard.enabled && state->keyboard.terminal_keyboard &&
       !state->playing_title_demo && !state->console.open() && !state->suspended &&
       GetForegroundWindow()==window && wp<256 && (message==WM_KEYDOWN || message==WM_SYSKEYDOWN) &&
       recvx_monitor_terminal_open()) {
        unsigned key=static_cast<unsigned>(wp);
        if(key>=VK_NUMPAD0 && key<=VK_NUMPAD9)key=key-VK_NUMPAD0+'0';
        if((key>='0' && key<='9') || (key>='A' && key<='Z') ||
           key==VK_RETURN || key==VK_BACK || key==VK_ESCAPE) {
            // Consume before state, hotkey and Pad dispatch, through key-up.
            if(!(lp&(1LL<<30)) && !state->key_blocked[wp] &&
               !(GetKeyState(VK_CONTROL)&0x8000) && !(GetKeyState(VK_MENU)&0x8000)) {
                recvx_monitor_terminal_key(key);
                recvx_input_menu_keyboard();
            }
            state->state_key_consumed[wp]=true;
            state->key_down[wp]=state->key_pressed[wp]=false;
            return 0;
        }
    }
    if (state && state->state_session && !state->exit_modal && state->keyboard.modern_saves && !state->extra_session &&
        !state->playing_title_demo && !state->console.open() && wp<256 &&
        GetForegroundWindow()==window && !state->suspended &&
        (message==WM_KEYDOWN || (message==WM_SYSKEYDOWN && wp!=VK_F4))) {
        unsigned modifiers=0;
        if(GetKeyState(VK_SHIFT)&0x8000)modifiers|=RecvxStateShift;
        if(GetKeyState(VK_RCONTROL)&0x8000)modifiers|=RecvxStateRCtrl;
        if(GetKeyState(VK_RMENU)&0x8000)modifiers|=RecvxStateRAlt;
        if(GetKeyState(VK_LMENU)&0x8000)modifiers|=RecvxStateAlt;
        if((GetKeyState(VK_LCONTROL)&0x8000) && (!(modifiers&RecvxStateRAlt) ||
           state->key_down[VK_LCONTROL]))modifiers|=RecvxStateCtrl;
        RecvxStateCommand command;
        if(recvx_keyboard_state_action(state->keyboard,unsigned(wp),modifiers,command)) {
            state->state_key_consumed[wp]=true;
            state->key_down[wp]=state->key_pressed[wp]=false;
            if(!state->history.active && !(lp&(1LL<<30)) && !state->key_blocked[wp] && state->state_handler)
                state->state_handler(command);
            return 0;
        }
    }
#endif
    if (state && (message == WM_KEYDOWN || (message == WM_SYSKEYDOWN && wp != VK_F4)))
    {
        // PC-only debug action: consume before Pad edges or movie skip handling.
        const unsigned host_action = native_host_action(*state, static_cast<unsigned>(wp));
#ifdef RECVX_TITLE_STATE
        if (state->playing_title_demo && host_action >= 1 && host_action < native_host_count) return 0;
#endif
        if (host_action == 0) {
            if (!(lp & (1LL << 30))) {
                state->debug_fps = !state->debug_fps;
#ifdef RECVX_INPUT
                state->keyboard.fps_overlay=state->debug_fps;
                state->console.changed_hotkey(state->keyboard,"debug.fps_overlay");
#endif
                fprintf(stderr, "Native FPS overlay: enabled=%u key=0x%02x metric=successful-present\n",
                    unsigned(state->debug_fps), static_cast<unsigned>(wp));
            }
            return 0;
        }
        if (host_action == 1) {
            if (!(lp & (1LL << 30))) {
                state->door_skip_mode = state->door_skip_mode == 1 ? -1 : state->door_skip_mode + 1;
                recvx_monitor_set_door_skip_always(state->door_skip_mode);
                fprintf(stderr, "Native door skip: mode=%d key=0x%02x\n",
                    state->door_skip_mode, static_cast<unsigned>(wp));
#ifdef RECVX_INPUT
                state->keyboard.door_skip_mode=state->door_skip_mode;
                state->console.changed_hotkey(state->keyboard,"gameplay.auto_skip_doors");
#endif
            }
            return 0;
        }
#if defined(RECVX_INPUT) && defined(RECVX_TITLE_STATE)
        if (host_action == unsigned(RecvxHostAction::HdTextures)) {
            if(!(lp&(1LL<<30)) && !state->suspended && GetForegroundWindow()==window &&
               !state->exit_modal && !state->binding_capture && !recvx_monitor_options_active()) {
                auto &enabled=state->keyboard.graphics.hd_textures;
                enabled=!enabled;
                state->console.changed_hotkey(state->keyboard,"textures.hd");
                const auto notice=!enabled?
                    recvx_host_localized(L"Original world textures",L"原版场景与角色",L"オリジナルテクスチャ"):
                    state->hd_textures_available?
                    recvx_host_localized(L"HD world textures",L"高清场景与角色",L"高解像度テクスチャ"):
                    recvx_host_localized(L"HD pack unavailable. Using originals.",L"高清贴图包不可用，沿用原图",L"HD パックを使用できないため原版を表示します");
                state->overlay.put("hd-textures",notice,1,2.0);
                fprintf(stderr,"Native HD textures: requested=%u available=%u key=0x%02x origin=hotkey persistence=process\n",
                    unsigned(enabled),unsigned(state->hd_textures_available),static_cast<unsigned>(wp));
            }
            return 0;
        }
        if (host_action == unsigned(RecvxHostAction::ShoulderView)) {
            if(state->extra_session)return 0;
            if (!(lp & (1LL<<30)) && !state->suspended && GetForegroundWindow()==window) {
                release_shoulder_mouse(*state);
                for(unsigned key=0;key<256;++key)if(state->key_down[key] || state->key_pressed[key]) {
                    state->key_blocked[key]=true;
                    state->key_pressed[key]=false;
                }
                state->controls.fire={};
                state->keyboard.shoulder_view=!state->keyboard.shoulder_view;
                state->console.changed_hotkey(state->keyboard,"gameplay.shoulder_view");
                state->quick.hide();state->run.inspect(state->keyboard);
                recvx_monitor_set_shoulder_view(state->keyboard.shoulder_view);
                fprintf(stderr,"Native shoulder view: enabled=%u key=0x%02x origin=hotkey persistence=process\n",
                    unsigned(state->keyboard.shoulder_view),static_cast<unsigned>(wp));
            }
            return 0;
        }
#endif
        if (host_action == 2 || host_action == 3) {
            if (!(lp & (1LL << 30))) {
                if (host_action == 2)
                    recvx_actor_set_handgun_kills(!recvx_actor_handgun_kills_all(),state->keyboard.handgun_kill_enemies);
                else recvx_actor_set_head_gore(!recvx_actor_head_gore_enabled());
                const int test=recvx_actor_handgun_kills_all(), gore=recvx_actor_head_gore_enabled();
                fprintf(stderr,"Native headshot options: handgun_kills_all=%d head_gore=%d key=0x%02x origin=hotkey persistence=process\n",
                    test,gore,static_cast<unsigned>(wp));
#ifdef RECVX_INPUT
                state->keyboard.handgun_kill_all=test!=0;state->keyboard.head_gore=gore!=0;
                state->console.changed_hotkey(state->keyboard,host_action==2?"handgun_kills.all":"graphics.head_gore");
#ifdef RECVX_TITLE_STATE
                state->run.inspect(state->keyboard);
#endif
#endif
            }
            return 0;
        }
        if (wp < 256)
        {
            const unsigned key = static_cast<unsigned>(wp);
            if (!(lp & (1LL<<30)) && !state->key_down[key] && !state->key_blocked[key]) {
#if defined(RECVX_INPUT) && defined(RECVX_TITLE_STATE)
                // The modifier may be released before the next Pad sample.
                if(key>='1' && key<='4') {
                    const unsigned digit=1u<<(key-'1');
                    state->quick_modified&=~digit;
                    if((GetKeyState(VK_CONTROL)|GetKeyState(VK_MENU)|GetKeyState(VK_SHIFT)|
                        GetKeyState(VK_LWIN)|GetKeyState(VK_RWIN))&0x8000)state->quick_modified|=digit;
                }
#endif
                state->key_pressed[key] = true;
            }
            state->key_down[key] = true;
        }
        if (wp == '1' || wp == '2')
            state->selected = wp == '1' ? 0 : 1;
        return 0;
    }
    if (state && (message == WM_KEYUP || message == WM_SYSKEYUP))
    {
        if (native_host_action(*state, static_cast<unsigned>(wp)) != native_host_count) return 0;
        if (wp < 256)
        {
            state->key_down[static_cast<unsigned>(wp)] = false;
            state->key_blocked[static_cast<unsigned>(wp)] = false;
        }
        return 0;
    }
    if (state && message == WM_SETFOCUS) {
        // The activation click belongs to the window, including a right
        // click used to return to the game. Wait for its physical release.
        for(unsigned button:{unsigned(VK_LBUTTON),unsigned(VK_RBUTTON),unsigned(VK_MBUTTON),
                             unsigned(VK_XBUTTON1),unsigned(VK_XBUTTON2)}) {
            state->key_pressed[button]=state->key_down[button]=false;
            state->key_blocked[button]=(GetAsyncKeyState(int(button))&0x8000)!=0;
        }
    }
    if (state && message == WM_KILLFOCUS)
    {
        memset(state->key_down, 0, sizeof(state->key_down));
        memset(state->key_pressed, 0, sizeof(state->key_pressed));
        memset(state->key_blocked, 0, sizeof(state->key_blocked));
#ifdef RECVX_TITLE_STATE
        if(GetCapture()==window)ReleaseCapture();
        recvx_input_release_triggers();
        recvx_monitor_map_pressure(0);
        release_shoulder_mouse(*state);
        state->menu_mouse={};state->wheel_remainder=0;
        state->history.shortcut=state->history.opening=false;
        state->controls={};state->captured_pad=0;
        state->quick.hide();
        state->capture_literal=false;
        state->captured_key=state->binding_capture ? VK_ESCAPE : 0u;
        memset(state->keypad_owner,0,sizeof(state->keypad_owner));
        memset(state->state_key_consumed,0,sizeof(state->state_key_consumed));
#endif
    }
#ifdef RECVX_INPUT
    if (state && state->input_trace && (message == WM_TIMER || message == WM_KILLFOCUS))
    {
        // Diagnostic sampling only. WM_TIMER coalesces and is NOT the final
        // Ps2SwapDBuff simulation/VBlank clock. Never advance Title state here.
        const bool focused =
            message != WM_KILLFOCUS && GetForegroundWindow() == window && !state->suspended;
        uint8_t packet[32];
        int connected;
        bool keys[256] = {};
        for (unsigned i = 0; i < 256; ++i)
            keys[i] = state->key_down[i] || state->key_pressed[i];
        if (!sample_window_input(*state, focused, keys, packet, connected) ||
            !recvx_pad_tick(packet, connected))
        {
            state->input_failed = true;
            fputs("XInput sampling failed\n", stderr);
            PostMessageW(window, WM_CLOSE, 0, 0);
        }
        else
        {
            memset(state->key_pressed, 0, sizeof(state->key_pressed));
            ++state->input_ticks;
            const auto *pad = recvx_pad_state(0);
            if (pad->press || pad->Rept || recvx_pad_raw()->release)
                printf("input sample=%u type=%d on=%04x press=%04x repeat=%04x release=%04x\n",
                       state->input_ticks, pad->PerType, pad->on, pad->press, pad->Rept,
                       static_cast<unsigned>(recvx_pad_raw()->release));
        }
        return 0;
    }
#endif
    if (message == WM_ERASEBKGND)
        return 1;
    if (message == WM_DESTROY)
    {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, wp, lp);
}

bool resize_client(HWND window, unsigned width, unsigned height)
{
    RECT rect = {0, 0, static_cast<LONG>(width), static_cast<LONG>(height)};
    return AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE) &&
           SetWindowPos(window, nullptr, 0, 0, rect.right - rect.left, rect.bottom - rect.top,
                        SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

bool pump()
{
    MSG msg;
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
    {
        if (msg.message == WM_QUIT)
            return false;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return true;
}

#ifdef RECVX_TITLE_STATE
// Runs only between complete source task scans. Device workers retain their
// clock and borrowers; cancelling never resets audio or room state.
struct MenuPointer {
    float x=-1,y=-1;
    int click=0,wheel=0;
    bool moved=false;
};

float inventory_side(const recvx::QuadRenderer &renderer)
{
    if(!renderer.wide_scene())return 0.0f;
    // Use the actual fitted viewport (including 854x480 and custom sizes).
    return std::clamp(-renderer.artwork_rect().left,0.0f,107.0f);
}

MenuPointer take_menu_pointer(HWND window,WindowState &state,recvx::QuadRenderer &renderer,
    const WindowState::MenuMouse &edge,float side=0.0f,bool fixed=false) {
    MenuPointer p;
    if(state.suspended || state.console.open() || GetForegroundWindow()!=window ||
       (!edge.moved && !edge.wheel) ||
       !renderer.menu_point(state.width,state.height,edge.x,edge.y,p.x,p.y) ||
       p.x< -side || p.x>=640.0f+side || p.y<0 || p.y>=480)return {};
    if(!fixed && ((edge.click && pointer_action_bound(state,edge.click==1?VK_LBUTTON:VK_RBUTTON)) ||
        (edge.wheel && pointer_action_bound(state,edge.wheel>0?recvx_wheel_up:recvx_wheel_down)))) {
        state.wheel_remainder=0;
        return {};
    }
    p.click=edge.click;p.moved=edge.moved;
    if(p.click)state.wheel_remainder=0;
    if(!p.click && edge.wheel) {
        state.wheel_remainder+=edge.wheel;
        p.wheel=state.wheel_remainder/WHEEL_DELTA;
        state.wheel_remainder%=WHEEL_DELTA;
        if(!p.wheel && !p.moved)return {}; // No hover from a partial notch.
    }
    return p;
}

RecvxExitDecision host_exit_prompt(HWND window, WindowState &state,
    recvx::QuadRenderer &renderer, bool gameplay)
{
    if(state.console.open()) {
        release_shoulder_mouse(state);
        // Modal host console is serviced between complete source task scans.
        // Preserve the source scene and movie owner; do not advance simulation
        // while typing commands or construct an in-game pause state machine.
#ifdef RECVX_MOVIE_DECODER
        const bool movie_paused=recvx_movie_runtime_active(nullptr)!=0;
        if(movie_paused && recvx_movie_runtime_host_pause(1))recvx_title_required("PC console movie pause");
#endif
        recvx_input_release_triggers();
        recvx_title_vibration_stop();
        while(state.console.open()) {
            if(!pump())return RecvxExitDecision::Quit;
            bool occluded=false;
            if(!state.suspended && !renderer.present(occluded))recvx_title_required("PC console presentation");
            MsgWaitForMultipleObjectsEx(0,nullptr,16,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
        }
#ifdef RECVX_MOVIE_DECODER
        if(movie_paused && recvx_movie_runtime_host_pause(0))recvx_title_required("PC console movie resume");
#endif
        clear_console_input(state);
        uint8_t neutral[32];recvx_xinput_packet(XINPUT_GAMEPAD{},neutral);
        recvx_pad_tick(neutral,1);recvx_pad_tick(neutral,1);
        sys->pad_on=sys->pad_oncpy=sys->pad_ps=sys->pad_rs=sys->pad_old=0;
        sys->pad_ax=sys->pad_ay=sys->pad_dx=sys->pad_dy=0;sys->pad_ar=sys->pad_al=0;
        return RecvxExitDecision::Cancel; // Existing callers reset host deadlines.
    }
    if (GetForegroundWindow() != window || state.suspended) return RecvxExitDecision::None;
    RecvxExitPrompt prompt;
    auto decision = prompt.step(state.keyboard,state.key_pressed,gameplay);
    if (decision != RecvxExitDecision::Open) return RecvxExitDecision::None;
#ifdef RECVX_MOVIE_DECODER
    const bool movie_paused=recvx_movie_runtime_active(nullptr)!=0;
    if (movie_paused && recvx_movie_runtime_host_pause(1))
        recvx_title_required("PC exit prompt movie pause");
#endif
    recvx_input_release_triggers();
    recvx_title_vibration_stop();
    // This prompt pauses the Pad task. Share its modal boundary with the
    // normal sampler so cancel can restore levels even with custom bindings.
    auto &controls=state.controls;
    if(gameplay && !controls.menu) {
        for(unsigned key=1;key<256;++key)
            controls.pre_menu_key[key]=controls.held[key] && state.key_down[key];
        for(unsigned code=1;code<=148;++code)
            controls.pre_menu_pad[code]=controls.previous.pressure[code]!=0;
        controls.fire={};
        controls.menu=true;
    }
    auto consume = [&]() {
        state.menu_mouse={};state.wheel_remainder=0;
        release_shoulder_mouse(state);
        for (unsigned key = 0; key < 256; ++key) {
            if(gameplay) {
                if(state.key_down[key]) {
                    controls.claimed[key]=true;
                    if(!controls.pre_menu_key[key])controls.run_used_key[key]=true;
                }
            } else if(state.key_down[key])state.key_blocked[key]=true;
            state.key_pressed[key] = false;
        }
        controls.wheel=0;
        recvx_monitor_clear_run_input();
        uint8_t neutral[32];recvx_xinput_packet(XINPUT_GAMEPAD{},neutral);
        recvx_pad_tick(neutral,1);
        recvx_pad_tick(neutral,1);
        sys->pad_on=sys->pad_oncpy=sys->pad_ps=sys->pad_rs=sys->pad_old=0;
        sys->pad_ax=sys->pad_ay=sys->pad_dx=sys->pad_dy=0;
        sys->pad_ar=sys->pad_al=0;
    };
    consume();
    LARGE_INTEGER frequency={}, start={}, now={};
    bool published = false;
    bool ok = QueryPerformanceFrequency(&frequency) && QueryPerformanceCounter(&start);
    fprintf(stderr,"Native exit prompt: action=open scope=%s key=%s logic=paused audio=retained\n",
        gameplay?"game":"title",recvx_exit_key_label(state.keyboard).c_str());
    recvx_monitor_terminal_clear();
    state.exit_modal=true;
    const float saved_blackout=state.state_blackout;
    state.state_blackout=0.0f; // The modal draws its own opaque black background.
    while (ok && prompt.active) {
        if (!pump()) { decision=RecvxExitDecision::Quit; break; }
        if (GetForegroundWindow() == window && !state.suspended)
            decision=prompt.step(state.keyboard,state.key_pressed,gameplay);
        const auto pointer=take_menu_pointer(window,state,renderer,state.menu_mouse.take(false),0.0f,true);
        if(prompt.active && published && pointer.click) {
            if(pointer.click==2 || (pointer.y>=216 && pointer.y<250)) {
                decision=RecvxExitDecision::Cancel;
                prompt.active=false;
            } else if(pointer.y>=180 && pointer.y<214 &&
                      double(now.QuadPart-start.QuadPart)>=0.95*double(frequency.QuadPart)) {
                decision=gameplay?RecvxExitDecision::Title:RecvxExitDecision::Quit;
                prompt.active=false;
            }
        }
        if(gameplay)for(unsigned key=1;key<256;++key)
            if(!state.key_down[key] || state.key_pressed[key])controls.pre_menu_key[key]=false;
        // The prompt can receive a release while pump() is active. The
        // sampler will clear the matching claimed edge on its next frame.
        memset(state.key_pressed,0,sizeof(state.key_pressed));
        if (!prompt.active) break;
        QueryPerformanceCounter(&now);
        bool occluded=false;
        if (!state.suspended)
            ok=recvx_exit_prompt_draw(renderer,state.keyboard,gameplay,
                float(double(now.QuadPart-start.QuadPart)/double(frequency.QuadPart)),published) &&
                renderer.present(occluded);
        MsgWaitForMultipleObjectsEx(0,nullptr,16,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
    }
    state.state_blackout=saved_blackout;
    state.exit_modal=false;
    const bool released=recvx_exit_prompt_release(renderer,published);
    consume();
    if (!ok || !released) recvx_title_required("PC exit prompt draw/release");
#ifdef RECVX_MOVIE_DECODER
    if (decision==RecvxExitDecision::Cancel && movie_paused && recvx_movie_runtime_host_pause(0))
        recvx_title_required("PC exit prompt movie resume");
#endif
    fprintf(stderr,"Native exit prompt: action=%s scope=%s\n",
        decision==RecvxExitDecision::Title?"return-title":decision==RecvxExitDecision::Quit?"quit":"cancel",
        gameplay?"game":"title");
    return decision;
}

#include "wardrobe_menu.inc"

// MV_016 has no game Pad task. Read the same configured inputs without
// advancing the source Pad clock or mutating the next Title snapshot.
struct StartupMovieInput {
    ULONGLONG next_poll=0;
    bool poll(HWND window,HWND child,bool &skip,bool cards=false) {
        skip=false;
        const ULONGLONG now=GetTickCount64();
        if(now<next_poll)return true;
        next_poll=now+8;
        auto *state=reinterpret_cast<WindowState *>(GetWindowLongPtrW(window,GWLP_USERDATA));
        if(!state)return false;
        const HWND foreground=GetForegroundWindow();
        const bool focused=!state->suspended && (foreground==window || (child && foreground==child));
        if(state->console.open())return true;
        const bool shoulder=state->keyboard.shoulder_view;
        bool keys[256]={};
        for(unsigned key=0;key<256;++key)
            keys[key]=state->key_down[key] || state->key_pressed[key];
        uint8_t packet[32]={};int connected=0;
        unsigned pad_buttons=0;
        if(!sample_window_input(*state,focused,keys,packet,connected,shoulder,false,
                                nullptr,nullptr,false,&pad_buttons,false,cards)) {
            fputs("Startup movie input sampling failed\n",stderr);
            return false;
        }
#ifdef RECVX_TITLE_STATE
        if(cards)state->menu_mouse={};
#endif
        consume_game_key_edges(*state);
        const unsigned buttons=focused && connected ? pad_buttons&RECVX_MOVIE_SKIP_BUTTONS : 0u;
        if(!buttons)return true;
        skip=true;
        fprintf(stderr,"Startup movie skip: buttons=0x%03x\n",buttons);
        return true;
    }
};

struct StartupSequenceResult
{
    bool movie_found = false;
    bool movie_started = false;
    bool movie_finished = false;
    bool movie_skipped = false;
    bool room_loaded = false;
    bool renderer_pending = false;
    bool geometry_drawn = false;
    bool geometry_visible = false;
    unsigned preview_nonblack_pixels = 0;
    unsigned geometry_vertices = 0;
    unsigned geometry_indices = 0;
    unsigned geometry_strips = 0;
};

bool read_disc_range_to_file(RecvxDisc &disc, RecvxRange range, const std::filesystem::path &path)
{
    FILE *file = nullptr;
    if (_wfopen_s(&file, path.c_str(), L"wb") != 0 || !file)
        return false;
    std::vector<unsigned char> buffer(1024 * 1024);
    uint64_t offset = 0;
    bool ok = true;
    while (offset < range.size)
    {
        const size_t chunk = static_cast<size_t>(std::min<uint64_t>(buffer.size(), range.size - offset));
        if (!recvx_disc_read(&disc, range, offset, buffer.data(), chunk) ||
            fwrite(buffer.data(), 1, chunk, file) != chunk)
        {
            ok = false;
            break;
        }
        offset += chunk;
    }
    if (fclose(file) != 0)
        ok = false;
    return ok;
}

std::filesystem::path find_ffplay(void)
{
    wchar_t path[32768] = {};
    const DWORD length = SearchPathW(nullptr, L"ffplay.exe", nullptr, 32768, path, nullptr);
    if (length && length < 32768)
        return std::filesystem::path(path);
    const wchar_t *known_paths[] = {
        L"C:\\Program Files\\FFmpeg\\bin\\ffplay.exe",
        L"C:\\Program Files (x86)\\FFmpeg\\bin\\ffplay.exe"};
    for (const wchar_t *candidate : known_paths)
        if (std::filesystem::exists(candidate))
            return std::filesystem::path(candidate);
    return {};
}

std::filesystem::path find_ffmpeg(void)
{
    wchar_t path[32768] = {};
    const DWORD length = SearchPathW(nullptr, L"ffmpeg.exe", nullptr, 32768, path, nullptr);
    if (length && length < 32768)
        return std::filesystem::path(path);
    const wchar_t *known_paths[] = {
        L"C:\\Program Files\\FFmpeg\\bin\\ffmpeg.exe",
        L"C:\\Program Files (x86)\\FFmpeg\\bin\\ffmpeg.exe"};
    for (const wchar_t *candidate : known_paths)
        if (std::filesystem::exists(candidate))
            return std::filesystem::path(candidate);
    return {};
}

struct MovieWindowSearch
{
    DWORD process_id;
    HWND window;
};

BOOL CALLBACK find_movie_window(HWND window, LPARAM parameter)
{
    auto *search = reinterpret_cast<MovieWindowSearch *>(parameter);
    DWORD process_id = 0;
    GetWindowThreadProcessId(window, &process_id);
    // SDL can create the top-level window before it marks it visible.  Do not
    // miss that window during the short startup race; play_movie() explicitly
    // shows and positions it after discovery.
    if (process_id == search->process_id && IsWindow(window) && GetWindow(window, GW_OWNER) == nullptr)
    {
        search->window = window;
        return FALSE;
    }
    return TRUE;
}

HWND wait_movie_window(DWORD process_id, unsigned timeout_ms)
{
    MovieWindowSearch search = {process_id, nullptr};
    const DWORD start = GetTickCount();
    do
    {
        search.window = nullptr;
        EnumWindows(find_movie_window, reinterpret_cast<LPARAM>(&search));
        if (search.window)
            return search.window;
        Sleep(10);
    } while (GetTickCount() - start < timeout_ms);
    return nullptr;
}

bool play_movie(HWND parent, RecvxDisc &disc, bool smoke, bool skip_movie, const wchar_t *movie_override,
                const wchar_t *movie_audio_override, unsigned movie_number,
                StartupSequenceResult &result)
{
#ifndef RECVX_DISTRIBUTION
    const unsigned invocation = ++g_movie_invocation;
#endif
    const char *kind = movie_number == 16 ? "Title PV (idle preview)" : "Story/opening";
    std::filesystem::path movie_path;
    RecvxRange movie = {};
    if (movie_override && *movie_override && std::filesystem::exists(movie_override))
    {
        movie_path = movie_override;
        result.movie_found = true;
    }
    else
    {
        char movie_name[32];
        snprintf(movie_name, sizeof(movie_name), "MOVIE/MV_%03u.PSS", movie_number);
        if (!recvx_disc_find(&disc, movie_name, &movie))
        {
            fprintf(stderr, "%s movie resource missing: %s\n", kind, disc.error);
            return false;
        }
        result.movie_found = true;
    }
    if (smoke || skip_movie)
    {
        result.movie_skipped = true;
        fprintf(stderr, "%s movie: skipped (%s)\n", kind, smoke ? "smoke" : "requested");
        return true;
    }
    // Each invocation owns a unique directory; cleanup covers every return path.
    struct TempMovie {
        std::filesystem::path directory;
        ~TempMovie() {
            std::error_code ignored;
            if (!directory.empty()) std::filesystem::remove_all(directory, ignored);
        }
    } files;
    wchar_t temp_directory[MAX_PATH+1]={}, unique[MAX_PATH+1]={};
    if (!GetTempPathW(MAX_PATH, temp_directory) || !GetTempFileNameW(temp_directory,L"rxp",0,unique))
        return false;
    if (!DeleteFileW(unique) || !CreateDirectoryW(unique,nullptr)) return false;
    files.directory=unique;
    const auto temp = files.directory / L"movie.pss";
    if (movie_path.empty() && !read_disc_range_to_file(disc, movie, temp))
    {
        fprintf(stderr, "%s movie extraction failed: %s\n", kind, disc.error);
        return false;
    }
    const auto ffplay = find_ffplay();
    if (ffplay.empty())
    {
        fprintf(stderr, "%s movie requires ffplay.exe (set PATH or install FFmpeg).\n", kind);
        std::error_code ignored;
        std::filesystem::remove(temp, ignored);
        return false;
    }
    auto playback_path = movie_path.empty() ? temp : movie_path;
    // MV_016 is stored as 320x352 but MovieDef[2] displays the centered
    // 320x320 picture in a 640x320 rectangle.  Apply that correction only to
    // the raw disc PV; converted sidecars already carry the corrected geometry.
    std::wstring video_filter;
    const bool raw_pss = movie_path.empty() || _wcsicmp(movie_path.extension().c_str(),L".pss")==0;
    if (movie_number == 16 && raw_pss)
        video_filter = L" -vf \"crop=iw:min(ih\\,iw):0:(ih-min(ih\\,iw))/2,scale=640:320:flags=lanczos,setsar=1\"";
    std::filesystem::path audio_path;
    bool private_audio = false;
    if (movie_audio_override && *movie_audio_override) audio_path=movie_audio_override;
    else if (raw_pss) {
        // Generic MPEG demuxers omit ff/a0 PS2 private audio. Reuse the bounded
        // decoder used by native story playback instead of accepting silent PV.
        const auto size=std::filesystem::file_size(playback_path);
        if (!size || size>512u*1024u*1024u) return false;
        std::vector<uint8_t> pss(static_cast<size_t>(size));
        FILE *input=nullptr;
        if (_wfopen_s(&input,playback_path.c_str(),L"rb") || !input) return false;
        const bool read=fread(pss.data(),1,pss.size(),input)==pss.size();
        fclose(input);
        recvx::MoviePcm pcm;std::string error;std::vector<uint8_t> wave;
        if (!read || recvx::decode_movie_pss_pcm(pss.data(),pss.size(),pcm,error)!=recvx::MoviePssResult::ok ||
            !recvx::movie_pcm_wave(pcm,wave,error)) {
            fprintf(stderr,"%s private audio decode failed: %s\n",kind,error.c_str());
            return false;
        }
        audio_path=files.directory/L"audio.wav";
        FILE *output=nullptr;
        if (_wfopen_s(&output,audio_path.c_str(),L"wb") || !output) return false;
        const bool written=fwrite(wave.data(),1,wave.size(),output)==wave.size();
        const bool closed=fclose(output)==0;
        if (!written || !closed) return false;
        unsigned peak=0;uint64_t nonzero=0;
        for (int16_t sample:pcm.samples) {
            const unsigned magnitude=static_cast<unsigned>(sample<0?-int(sample):int(sample));
            peak=std::max(peak,magnitude);nonzero+=sample!=0;
        }
        char hash[65]={};
        if (!recvx_sha256_bytes(pcm.samples.data(),pcm.samples.size()*sizeof(int16_t),hash)) return false;
        fprintf(stderr,"%s private audio decoded: rate=%u channels=%u frames=%zu first_pts=%llu peak=%u nonzero=%llu pcm_sha256=%s\n",
            kind,pcm.rate,pcm.channels,pcm.samples.size()/pcm.channels,
            static_cast<unsigned long long>(pcm.first_pts),peak,static_cast<unsigned long long>(nonzero),hash);
        private_audio=true;
    }
    // Keep video and its audio sidecar as independent user-owned inputs.  A
    // temporary container gives ffplay one clock without modifying either
    // source file.  The temporary mux is removed when playback ends.
    std::filesystem::path muxed_temp;
    if (!audio_path.empty())
    {
        const auto ffmpeg = find_ffmpeg();
        if (ffmpeg.empty())
        {
            fprintf(stderr, "Movie audio sidecar requires ffmpeg.exe.\n");
            std::error_code ignored;
            std::filesystem::remove(temp, ignored);
            return false;
        }
        muxed_temp = files.directory / L"movie.mkv";
        // Some MPEG-2 PES packets omit presentation timestamps. Derive those
        // from the existing stream timeline; preserve compressed video bytes.
        std::wstring mux_command = L"\"" + ffmpeg.wstring() + L"\" -y -fflags +genpts -i \"" + playback_path.wstring() +
                                   L"\" -i \"" + audio_path.wstring() +
                                   L"\" -map 0:v:0 -map 1:a:0 -c:v copy -c:a pcm_s16le \"" +
                                   muxed_temp.wstring() + L"\"";
        STARTUPINFOW mux_startup = {sizeof(mux_startup)};
        PROCESS_INFORMATION mux_process = {};
        std::vector<wchar_t> mux_line(mux_command.begin(), mux_command.end());
        mux_line.push_back(L'\0');
        if (!CreateProcessW(nullptr, mux_line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                            nullptr, nullptr, &mux_startup, &mux_process))
        {
            fprintf(stderr, "Movie audio mux launch failed (Win32 error %lu).\n", GetLastError());
            return false;
        }
        WaitForSingleObject(mux_process.hProcess, INFINITE);
        DWORD mux_exit = 1;
        GetExitCodeProcess(mux_process.hProcess, &mux_exit);
        CloseHandle(mux_process.hThread);
        CloseHandle(mux_process.hProcess);
        if (mux_exit != 0)
        {
            fprintf(stderr, "Movie audio mux failed with code %lu.\n", mux_exit);
            return false;
        }
        playback_path = muxed_temp;
#ifndef RECVX_DISTRIBUTION
        fprintf(stderr, "Movie synchronized container accepted: video=mpeg2video audio=pcm_s16le gain=unchanged\n");
        fprintf(stderr, "%s audio %s: %ls (temporary synchronized mux; full audio tail retained)\n", kind,
                private_audio ? "private PSS" : "sidecar", audio_path.c_str());
#endif
    }
    const std::wstring display_size = movie_number == 16 ? L" -x 640 -y 480" : L" -x 960 -y 480";
    const std::wstring display_aspect = movie_number == 16 ? L" -aspect 2:1" : L"";
    std::wstring command = L"\"" + ffplay.wstring() +
                           // ffplay preserves the stream display aspect ratio by
                           // default; keep the command compatible with older
                           // FFmpeg builds that do not expose -keepaspect.
                           L"\" -autoexit -loglevel warning -noborder" + display_size +
                           display_aspect + video_filter + L" -window_title \"RECVX " +
                           std::wstring(movie_number == 16 ? L"Title PV / logo movie" : L"Story / opening movie") + L"\" \"" +
                           playback_path.wstring() + L"\"";
    STARTUPINFOW startup = {sizeof(startup)};
    SECURITY_ATTRIBUTES log_security = {sizeof(log_security),nullptr,TRUE};
    const auto playback_log=files.directory/L"playback.log";
    HANDLE output_log=CreateFileW(playback_log.c_str(),GENERIC_WRITE,FILE_SHARE_READ,&log_security,
                                 CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    HANDLE input_null=CreateFileW(L"NUL",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,&log_security,
                                 OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(output_log==INVALID_HANDLE_VALUE || input_null==INVALID_HANDLE_VALUE) {
        if(output_log!=INVALID_HANDLE_VALUE) CloseHandle(output_log);
        if(input_null!=INVALID_HANDLE_VALUE) CloseHandle(input_null);
        return false;
    }
    startup.dwFlags|=STARTF_USESTDHANDLES;
    startup.hStdOutput=startup.hStdError=output_log;startup.hStdInput=input_null;
    PROCESS_INFORMATION process = {};
    std::vector<wchar_t> command_line(command.begin(), command.end());
    command_line.push_back(L'\0');
    result.movie_started = CreateProcessW(nullptr, command_line.data(), nullptr, nullptr, TRUE,
                                           0, nullptr, nullptr, &startup, &process) != FALSE;
    CloseHandle(output_log);CloseHandle(input_null);
    if (!result.movie_started)
    {
        fprintf(stderr, "%s movie launch failed (Win32 error %lu).\n", kind, GetLastError());
        std::error_code ignored;
        std::filesystem::remove(temp, ignored);
        return false;
    }
    // Keep the native host visible: the ffplay SDL surface is attached to its
    // client area below.  A visible parent is required for a cross-process
    // child window to receive a stable size and paint target.
    if (parent && IsWindow(parent))
    {
        ShowWindow(parent, SW_SHOW);
        SetWindowPos(parent, HWND_TOP, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        UpdateWindow(parent);
    }
    /* SDL creates a top-level Win32 video window.  Convert that window to a
     * borderless child of the native host after creation.  This is a narrow
     * host-side operation; the movie decoder and original game logic remain
     * untouched.  If a particular SDL build rejects SetParent, retain the
     * visible top-level window as a fallback. */
    HWND movie_window = wait_movie_window(process.dwProcessId, 2000);
    HWND movie_host = nullptr;
#ifndef RECVX_DISTRIBUTION
    fprintf(stderr, "%s movie window probe: invocation=%u pid=%lu hwnd=%p parent=%p valid=%s\n",
            kind, invocation, static_cast<unsigned long>(process.dwProcessId),
            static_cast<void *>(movie_window), static_cast<void *>(parent),
            movie_window && IsWindow(movie_window) ? "true" : "false");
#endif
    if (movie_window)
    {
        bool embedded = false;
        RECT client = {};
        if (parent && IsWindow(parent) && GetClientRect(parent, &client))
        {
            const LONG width = std::max<LONG>(1, client.right - client.left);
            const LONG height = std::max<LONG>(1, client.bottom - client.top);
            movie_host = CreateWindowExW(0, L"STATIC", nullptr,
                                         WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
                                         0, 0, width, height, parent, nullptr,
                                         GetModuleHandleW(nullptr), nullptr);
            HWND embed_parent = movie_host ? movie_host : parent;
            LONG_PTR style = GetWindowLongPtrW(movie_window, GWL_STYLE);
            style &= ~(WS_POPUP | WS_CAPTION | WS_THICKFRAME | WS_MINIMIZE | WS_MAXIMIZE | WS_SYSMENU);
            style |= WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS;
            SetWindowLongPtrW(movie_window, GWL_STYLE, style);
            SetWindowLongPtrW(movie_window, GWL_EXSTYLE,
                              GetWindowLongPtrW(movie_window, GWL_EXSTYLE) & ~WS_EX_APPWINDOW);
            SetLastError(ERROR_SUCCESS);
            SetParent(movie_window, embed_parent);
            embedded = GetLastError() == ERROR_SUCCESS && GetParent(movie_window) == embed_parent;
            if (embedded)
            {
                SetWindowPos(movie_host ? movie_host : parent, HWND_TOP, 0, 0, width, height,
                             SWP_SHOWWINDOW | SWP_NOACTIVATE | SWP_FRAMECHANGED);
                SetWindowPos(movie_window, HWND_TOP, 0, 0, width, height,
                             SWP_SHOWWINDOW | SWP_NOACTIVATE | SWP_FRAMECHANGED);
                // Keep mouse and keyboard ownership on the native window.
                // The embedded SDL surface only presents frames.
                EnableWindow(movie_host ? movie_host : movie_window, FALSE);
                ShowWindow(movie_window, SW_SHOWNOACTIVATE);
                ShowWindow(embed_parent, SW_SHOWNOACTIVATE);
                if(GetForegroundWindow()==parent)SetFocus(parent);
                BringWindowToTop(embed_parent);
                UpdateWindow(movie_window);
                UpdateWindow(embed_parent);
                InvalidateRect(movie_window, nullptr, FALSE);
                RedrawWindow(movie_window, nullptr, nullptr,
                             RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
#ifndef RECVX_DISTRIBUTION
                fprintf(stderr, "%s movie: %ls (embedded ffplay child hwnd=%p host=%p parent_ok=%s visible=%s client=%ldx%ld; aspect preserved)\n",
                        kind, playback_path.c_str(), static_cast<void *>(movie_window),
                        static_cast<void *>(embed_parent), GetParent(movie_window) == embed_parent ? "true" : "false",
                        IsWindowVisible(movie_window) && IsWindowVisible(embed_parent) ? "true" : "false",
                        width, height);
#endif
            }
        }
        if (!embedded)
        {
            ShowWindow(movie_window, SW_SHOWNORMAL);
            SetForegroundWindow(movie_window);
            BringWindowToTop(movie_window);
#ifndef RECVX_DISTRIBUTION
            fprintf(stderr, "%s movie: %ls (external ffplay fallback; aspect preserved)\n", kind,
                    playback_path.c_str());
#endif
        }
    }
#ifndef RECVX_DISTRIBUTION
    else
        fprintf(stderr, "%s movie: %ls (external ffplay host boundary; window not found)\n", kind,
                playback_path.c_str());
#endif
    // Close/resize stay live. The same Skip binding serves native and embedded playback.
    StartupMovieInput movie_input;
    bool input_ok=true;
    while (WaitForSingleObject(process.hProcess, 20) == WAIT_TIMEOUT)
    {
        if (!pump())
        {
            TerminateProcess(process.hProcess, 0);
            break;
        }
        input_ok=movie_input.poll(parent,movie_window,result.movie_skipped);
        if(!input_ok || result.movie_skipped) {
            TerminateProcess(process.hProcess, 0);
            break;
        }
        if (movie_window && movie_host && IsWindow(movie_window) && IsWindow(movie_host))
        {
            RECT client = {};
            if (GetClientRect(parent, &client))
            {
                SetWindowPos(movie_host, HWND_TOP, 0, 0, client.right, client.bottom,
                             SWP_NOACTIVATE | SWP_SHOWWINDOW);
                SetWindowPos(movie_window, HWND_TOP, 0, 0, client.right, client.bottom,
                             SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_FRAMECHANGED);
                InvalidateRect(movie_window, nullptr, FALSE);
            }
        }
    }
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD exit_code = 1;
    GetExitCodeProcess(process.hProcess, &exit_code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    FILE *diagnostics=nullptr;
    if (!_wfopen_s(&diagnostics,playback_log.c_str(),L"rb") && diagnostics) {
        char chunk[4096];size_t count;
        while ((count=fread(chunk,1,sizeof(chunk),diagnostics))!=0) fwrite(chunk,1,count,stderr);
        fclose(diagnostics);
    }
#ifndef RECVX_DISTRIBUTION
    fprintf(stderr,"%s player ended: exit=%lu audio_source=%s\n",kind,exit_code,
            private_audio?"decoded-PS2-private":audio_path.empty()?"container":"sidecar");
    fprintf(stderr, "%s movie window end: invocation=%u hwnd=%p valid=%s visible=%s\n",
            kind, invocation, static_cast<void *>(movie_window),
            movie_window && IsWindow(movie_window) ? "true" : "false",
            movie_window && IsWindowVisible(movie_window) ? "true" : "false");
#endif
    if (movie_host && IsWindow(movie_host))
        DestroyWindow(movie_host);
    if (parent && IsWindow(parent))
    {
        ShowWindow(parent, SW_SHOW);
        SetForegroundWindow(parent);
    }
    std::error_code ignored;
    if (!muxed_temp.empty())
        std::filesystem::remove(muxed_temp, ignored);
    if (movie_path.empty())
        std::filesystem::remove(temp, ignored);
    if(!input_ok)return false;
    result.movie_finished = exit_code == 0 && !result.movie_skipped;
    // A mapped skip is successful. Keep non-zero decoder exits visible.
    if (exit_code != 0)
    {
        fprintf(stderr, "%s movie process exited with code %lu.\n", kind, exit_code);
        return false;
    }
    return true;
}

bool load_first_room(RecvxDisc &disc, StartupSequenceResult &result,
                     std::unique_ptr<RecvxRoomGeometry> &decoded_geometry)
{
    RecvxRange archive_range = {}, compressed_range = {};
    RecvxAfs archive = {};
    if (!recvx_disc_find(&disc, "RDX_LNK.AFS", &archive_range) ||
        !recvx_afs_open(&disc, archive_range, &archive) ||
        !recvx_afs_entry(&disc, &archive, 0, &compressed_range))
    {
        fprintf(stderr, "First room archive lookup failed: %s\n", disc.error);
        return false;
    }
    std::vector<uint8_t> compressed(static_cast<size_t>(compressed_range.size));
    if (!recvx_disc_read(&disc, compressed_range, 0, compressed.data(), compressed.size()))
    {
        fprintf(stderr, "First room read failed: %s\n", disc.error);
        return false;
    }
    uint8_t *expanded = nullptr;
    size_t expanded_size = 0, consumed = 0;
    char expand_error[192] = {};
    if (!recvx_expand(compressed.data(), compressed.size(), 64u * 1024u * 1024u, &expanded,
                      &expanded_size, &consumed, expand_error, sizeof(expand_error)))
    {
        fprintf(stderr, "First room expansion failed: %s\n", expand_error);
        return false;
    }
    const std::unique_ptr<uint8_t, decltype(&recvx_expand_free)> expanded_owner(expanded, &recvx_expand_free);
    RecvxRoomResourceView room = {};
    RecvxRoomModelSummary model = {};
    RecvxRoomRecordSummary records = {};
    char room_error[192] = {};
    const int parse = recvx_room_parse(expanded_owner.get(), expanded_size, &room, room_error, sizeof(room_error));
    const int model_status = parse == RECVX_ROOM_OK
                                 ? recvx_room_summarize_model(&room, &model, room_error, sizeof(room_error))
                                 : parse;
    const int records_status = parse == RECVX_ROOM_OK
                                    ? recvx_room_summarize_records(&room, &records, room_error, sizeof(room_error))
                                    : parse;
    const bool ok = consumed == compressed.size() && parse == RECVX_ROOM_OK &&
                    model_status == RECVX_ROOM_OK && records_status == RECVX_ROOM_OK;
    fprintf(stderr,
            "First room RM_0000.RDX: compressed=%llu expanded=%llu model_objects=%u models=%u "
            "vlist=%u plist=%u camera=(%.3f,%.3f,%.3f) parse=%s\n",
            static_cast<unsigned long long>(compressed.size()),
            static_cast<unsigned long long>(expanded_size), model.object_count, model.model_count,
            model.vlist_commands, model.plist_commands, records.first_camera_x,
            records.first_camera_y, records.first_camera_z, ok ? "ok" : room_error);
    result.room_loaded = ok;
    result.renderer_pending = ok;
    if (!ok) return false;
    char geometry_error[192] = {};
    auto decoded = recvx::cnk::decode_node(room, 0, geometry_error, sizeof(geometry_error));
    if (!decoded) {
        fprintf(stderr, "First room geometry decode failed: %s\n", geometry_error);
        return false;
    }
    {
        const auto &geometry = *decoded;
        result.geometry_vertices = geometry.vertex_count;
        result.geometry_indices = geometry.index_count;
        result.geometry_strips = geometry.strip_count;
        fprintf(stderr, "First room model[0] geometry: vertices=%u indices=%u strips=%u corners=%u bounds=(%.3f,%.3f,%.3f)-(%.3f,%.3f,%.3f)\n",
                geometry.vertex_count, geometry.index_count, geometry.strip_count,
                geometry.strip_corner_count, geometry.min_x, geometry.min_y, geometry.min_z,
                geometry.max_x, geometry.max_y, geometry.max_z);
    }
    decoded_geometry = std::move(decoded);
    return true;
}

bool make_room_preview_matrix(const RecvxRoomGeometry &geometry, float matrix[16])
{
    const float width = geometry.max_x - geometry.min_x;
    const float depth = geometry.max_z - geometry.min_z;
    if (!(width > 0.001f) || !(depth > 0.001f))
        return false;
    // The first model is a flat room/floor mesh. This diagnostic view maps the
    // decoded X/Z extents to the host viewport and keeps Y as clip depth. It is
    // intentionally a fit camera, not a recovered PS2 camera transform.
    memset(matrix, 0, 16 * sizeof(float));
    matrix[0] = 1.8f / width;
    // With HLSL mul(row_vector, row_major_matrix), source Z contributes to
    // clip-space Y through m21 (index 9), not m02.
    matrix[9] = -1.8f / depth;
    matrix[12] = -0.9f - 1.8f * geometry.min_x / width;
    matrix[13] = 0.9f + 1.8f * geometry.min_z / depth;
    matrix[14] = 0.5f;
    matrix[15] = 1.0f;
    return true;
}

bool render_room_preview(HWND window, const recvx::GraphicsOptions &graphics, bool warp, bool smoke, const RecvxRoomGeometry &geometry,
                         StartupSequenceResult &result)
{
    recvx::QuadRenderer renderer;
    if (!renderer.configure(graphics) || !renderer.initialize(warp, native_renderer_debug_layer()) || !renderer.target(640, 480) ||
        !attach_host_window(renderer,window))
    {
        fprintf(stderr, "Room renderer: %s\n", renderer.error());
        return false;
    }
    std::vector<recvx::RoomVertex> vertices;
    vertices.reserve(geometry.vertex_count);
    for (uint32_t i = 0; i < geometry.vertex_count; ++i)
    {
        const auto &source = geometry.vertices[i];
        recvx::RoomVertex vertex = {source.x, source.y, source.z, source.nx, source.ny, source.nz};
        if (std::abs(vertex.nx) + std::abs(vertex.ny) + std::abs(vertex.nz) < 0.0001f)
            vertex.nz = 1.0f;
        vertices.push_back(vertex);
    }
    float matrix[16];
    if (!make_room_preview_matrix(geometry, matrix))
    {
        fprintf(stderr, "Room renderer: degenerate geometry bounds\n");
        return false;
    }
    const float color[4] = {0.22f, 0.72f, 0.38f, 1.0f};
    const float black[4] = {0, 0, 0, 1};
    bool occluded = false;
    if (!renderer.clear(black) ||
        !renderer.draw_room(vertices.data(), static_cast<uint32_t>(vertices.size()), geometry.indices,
                            geometry.index_count, matrix, color) || !renderer.present(occluded))
    {
        fprintf(stderr, "Room renderer draw failed: %s\n", renderer.error());
        return false;
    }
    std::vector<uint8_t> pixels(static_cast<size_t>(640) * 480 * 4);
    if (!renderer.readback(pixels.data(), pixels.size()))
    {
        fprintf(stderr, "Room renderer readback failed: %s\n", renderer.error());
        return false;
    }
    for (size_t i = 0; i + 3 < pixels.size(); i += 4)
        if (pixels[i] > 3 || pixels[i + 1] > 3 || pixels[i + 2] > 3)
            ++result.preview_nonblack_pixels;
    result.geometry_visible = result.preview_nonblack_pixels != 0;
    result.geometry_drawn = true;
    fprintf(stderr, "First room host preview: model[0] submitted as %u vertices/%u indices; "
                    "fit camera only, PS2 camera/material parity pending\n",
            geometry.vertex_count, geometry.index_count);
    fprintf(stderr, "First room host preview pixels: nonblack=%u/307200\n",
            result.preview_nonblack_pixels);
    if (smoke)
    {
        PostMessageW(window, WM_CLOSE, 0, 0);
        return true;
    }
    while (pump())
        MsgWaitForMultipleObjectsEx(0, nullptr, 50, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    return !renderer.debug_errors();
}



static const RecvxRoomActorMorphView *g_actor_morph_view = nullptr;
static unsigned g_actor_morph_slot = UINT32_MAX;
static bool g_actor_morph_rendering = false;

#ifdef RECVX_INPUT
// Keep values only. Main-view model capture may precede Present, and morph
// passes can contribute more than one part to the same source allocation.
struct EnemyBounds {
    uint64_t generation=0,serial=0;
    RecvxEnemyHealth health{};
    float lo[3]{},hi[3]{},head[3]{};
    bool valid=false,has_head=false;

    void include(float x,float y,float z) {
        const float p[3]={x,y,z};
        for(unsigned i=0;i<3;++i) {
            lo[i]=valid?(std::min)(lo[i],p[i]):p[i];
            hi[i]=valid?(std::max)(hi[i],p[i]):p[i];
        }
        valid=true;
    }
};
static thread_local EnemyBounds enemy_bounds[RECVX_ROOM_RUNTIME_MAX_ENEMIES];
#endif

struct ActorMorphRenderContext {
    recvx::QuadRenderer *renderer;
    const RecvxRoomResourceView *resource;
    const RecvxRoomCameraView *camera;
    unsigned pool_slot;
    const recvx::RoomFog *fog;
    const RecvxRoomFogState *fog_state;
    bool ok;
    bool enemy_objects;
};

bool render_room_actors(recvx::QuadRenderer &renderer, const RecvxRoomResourceView &resource,
                        const RecvxRoomCameraView &camera,
                        const recvx::RoomFog &room_fog, const RecvxRoomFogState *fog_state,
                        bool source_model_step = false, bool enemy_objects = false);

static int submit_actor_morph_render(void *opaque, const RecvxRoomActorMorphView *view)
{
    ActorMorphRenderContext *context = static_cast<ActorMorphRenderContext *>(opaque);
    if (!context || !view || !context->renderer || !context->resource ||
        !context->camera || !context->fog || g_actor_morph_view) return RECVX_ROOM_REQUIRED;
    g_actor_morph_slot = context->pool_slot;
    g_actor_morph_view = view;
    const bool ok = render_room_actors(*context->renderer, *context->resource, *context->camera,
        *context->fog, context->fog_state, false, context->enemy_objects);
    context->ok = ok;
    g_actor_morph_view = nullptr;
    g_actor_morph_slot = UINT32_MAX;
    return ok ? RECVX_ROOM_OK : RECVX_ROOM_REQUIRED;
}

static bool read_actor_morph_vertex(const RecvxRoomActorMorphView *view, unsigned node,
                                    unsigned vertex, float lanes[8])
{
    if (!view || !view->nodes || node >= view->node_count || !lanes) return false;
    const RecvxRoomActorMorphNode &source = view->nodes[node];
    if (!source.vlist || source.vlist_size < 64u || (uintptr_t)source.vlist % 4u) return false;
    const unsigned char *bytes = reinterpret_cast<const unsigned char *>(source.vlist);
    const unsigned count = (unsigned)bytes[6] | (unsigned)bytes[7] << 8;
    if (vertex >= count || source.vlist_size < 64u + ((size_t)count * 32u)) return false;
    memcpy(lanes, bytes + 64u + (size_t)vertex * 32u, sizeof(float) * 8u);
    return true;
}

#include "cinematic_appearance.inc"

// Weapon nodes and unarmed story palms share material, lighting and fog.
static bool render_hand_node(recvx::QuadRenderer &renderer, const RecvxRoomCameraView &camera,
    const recvx::RoomFog &fog, const RecvxRoomFogState *fog_state,
    const RecvxMonitorDrawViewContext *view_context, const RecvxRoomRuntimeView *room_runtime,
    const RecvxRoomGeometry &geometry, const RecvxRoomGeometryVertex *hand_vertices,
    const float *matrix, float scale, unsigned texture_base, unsigned texture_count,
    uint32_t control_flags, int32_t draw_type, bool fog_disabled, bool enemy_objects,
    unsigned &batches, unsigned &lighting_batches)
{
    char error[192]{};
    const auto *light_frame = view_context->light.valid ? &view_context->light : nullptr;
    static thread_local recvx::cnk::NodeScratch node_scratch;
    if (!node_scratch.begin(geometry)) return false;
    const auto prepare_vertex = [&](unsigned vertex_index, recvx::RoomVertex &v) {
        v = recvx::cnk::rigid(hand_vertices[vertex_index], matrix);
        if (scale != 1.0f) {
            v.nx /= scale;
            v.ny /= scale;
            v.nz /= scale;
        }
        return recvx::cnk::sample_fog(v, camera, fog_state, fog.enabled && !fog_disabled, error, sizeof(error));
    };
    for (unsigned batch_index = 0; batch_index < geometry.batch_count; ++batch_index) {
        const auto &batch = geometry.batches[batch_index];
        const unsigned texture = batch.texture_word & 0xfffu;
        if ((recvx_room_primitive_textured(batch.primitive_opcode) && (texture >= texture_count || (batch.texture_word & 0x2000u) ||
            (batch.texture_word >> 14) > 1)) || (batch.material_blend != 0x25u && batch.material_blend != 0x21u)) return false;
        if (!node_scratch.expand(geometry, batch_index, prepare_vertex)) return false;
        const uint32_t diffuse = batch.diffuse_bgra;
        const float color[4] = {((diffuse >> 16)&255)/255.0f,
            ((diffuse >> 8)&255)/255.0f, (diffuse&255)/255.0f, (diffuse >> 24)/255.0f};
        recvx::RoomLighting character_lighting = {};
        const bool auxiliary=renderer.source_target_active() || view_context->full_heat_scope;
        const bool use_character_lighting = (auxiliary || light_frame) && recvx_native_material_uses_lighting(batch.primitive_opcode, batch.strip_flags);
        if(use_character_lighting && auxiliary && !recvx_native_auxiliary_lighting(view_context->stage,camera,character_lighting))return false;
        if (use_character_lighting && !auxiliary && (!room_runtime ||
            !recvx_native_material_lighting(*light_frame, room_runtime->state, batch.ambient_bgra,
                enemy_objects ? room_runtime->state.ambient_room : room_runtime->state.ambient_character,
                enemy_objects ? 1.0f : 0.5f, character_lighting))) return false;
        RecvxNativeCnkMaterial material{};std::copy_n(color,4,material.color);
        material.texture_slot=recvx_room_primitive_textured(batch.primitive_opcode)?
            static_cast<int>(texture_base+texture):-1;
        material.linear=(batch.texture_word>>14)!=0;material.fog=fog_disabled?nullptr:&fog;
        material.lighting=use_character_lighting?&character_lighting:nullptr;
        material.camera_light=use_character_lighting && auxiliary;material.lighting_stage=view_context->stage;
        material.additive=batch.material_blend==0x21u;material.alpha_depth_write=true;
        material.source_control_flags=control_flags;
        material.source_draw_type=draw_type;
        if(!recvx_native_cnk_packet_present(renderer,geometry,batch_index,node_scratch.corners(),batch.index_count,
            camera,*view_context,material))return false;
        if (use_character_lighting) ++lighting_batches;
        ++batches;
    }
    return true;
}

// Keep unsampled diagnostics empty without constructing an MSVC Debug vector proxy.
// Each requested readback owns its pixels until the corresponding comparison or capture ends.
class RoomReadbackPixels {
    std::unique_ptr<uint8_t[]> pixels_;
public:
    static constexpr size_t bytes = 640u * 480u * 4u;
    explicit RoomReadbackPixels(bool sample) {
        if (sample) pixels_ = std::make_unique<uint8_t[]>(bytes);
    }
    size_t size() const noexcept { return pixels_ ? bytes : 0; }
    uint8_t *data() noexcept { return pixels_.get(); }
    const uint8_t *data() const noexcept { return pixels_.get(); }
    uint8_t operator[](size_t index) const noexcept { return pixels_[index]; }
};

bool render_room_actors(recvx::QuadRenderer &renderer, const RecvxRoomResourceView &resource,
                        const RecvxRoomCameraView &camera,
                        const recvx::RoomFog &room_fog, const RecvxRoomFogState *fog_state,
                        bool source_model_step, bool enemy_objects)
{
    const RecvxRoomRuntimeView *runtime = recvx_monitor_room_runtime();
    if (!runtime) return false;
    const auto *view_context = recvx_monitor_model_draw_view_context();
    if (!view_context) {
        fprintf(stderr,"Native boundary failure: boundary=renderer.view-context caller=render_room_actors reason=completed-game-view-unavailable\n");
        return false;
    }
    const auto *visibility=recvx_monitor_draw_visibility(view_context);
    if(enemy_objects) {
        if(!(view_context->part_flags&2u))return true;
        unsigned first=0;
        const int queued=recvx_room_actor_graph_enemy_object_slot(runtime,0,&first);
        if(queued<=0)return queued==0;
    }
    const auto *light_frame = view_context->light.valid ? &view_context->light : nullptr;
    char error[192] = {};
    char *clip_text = nullptr, *frame_text = nullptr, *actor_text = nullptr;
    size_t length = 0;
    native_capture_env(&clip_text, &length, "RECVX_ROOM_ACTOR_CLIP");
    native_capture_env(&frame_text, &length, "RECVX_ROOM_ACTOR_FRAME");
    native_capture_env(&actor_text, &length, "RECVX_ROOM_ACTOR_SLOT");
    const bool diagnostic = clip_text && clip_text[0];
    unsigned long clip = 0, frame = 0, actor_slot = 0;
    auto read_number = [](const char *text, unsigned long &value) {
        if (!text || !text[0]) return false;
        for (const char *p = text; *p; ++p) if (*p < '0' || *p > '9') return false;
        char *end = nullptr; value = strtoul(text, &end, 10);
        return end && !*end && value <= 65535u;
    };
    bool valid = (!diagnostic || read_number(clip_text, clip)) &&
        (!frame_text || (diagnostic && read_number(frame_text, frame))) &&
        (!actor_text || (diagnostic && read_number(actor_text, actor_slot))) &&
        (!diagnostic || actor_slot < runtime->enemy_count);
    free(clip_text); free(frame_text); free(actor_text);
    if (!valid) return false;
    const RecvxRoomMotionBank *bank = runtime->motion.room_bank;
    if (diagnostic && (!bank || clip >= bank->slot_count || !bank->slots[clip].data ||
                       frame >= bank->slots[clip].frame_count)) return false;
    unsigned total_draws = 0, total_batches = 0, total_vertices = 0, total_indices = 0;
    static thread_local recvx::cnk::NodeScratch node_scratch;
    char *node_trace_text = nullptr;
    size_t node_trace_length = 0;
    native_capture_env(&node_trace_text, &node_trace_length, "RECVX_ACTOR_NODE_TRACE");
    const bool node_pixel_trace = node_trace_text && node_trace_text[0];
    unsigned node_pixel_actor = 98u;
    if (node_pixel_trace) {
        const char *separator = std::strchr(node_trace_text, ':');
        if (separator && separator[1]) {
            char *end = nullptr;
            const unsigned parsed = static_cast<unsigned>(std::strtoul(separator + 1, &end, 10));
            if (end != separator + 1 && !*end && parsed < 256u) node_pixel_actor = parsed;
        }
    }
    free(node_trace_text);
    static RecvxNativeRoomGeometryCache actor_geometry;
    const uint64_t generation=recvx_monitor_room_generation();
    const unsigned source_actor_count=recvx_room_actor_graph_actor_count(runtime->actor_graph_owner);
    if(source_actor_count>RECVX_ROOM_RUNTIME_MAX_ENEMIES)return false;
    const unsigned draw_count=(source_model_step || enemy_objects)?source_actor_count:
        runtime->enemy_count+source_actor_count;
    for (unsigned draw_order = 0; draw_order < draw_count; ++draw_order) {
        unsigned draw_index=draw_order;
        if(source_model_step || enemy_objects) {
            unsigned queued_slot=draw_order;
            if(enemy_objects) {
                const int queued=recvx_room_actor_graph_enemy_object_slot(runtime,draw_order,&queued_slot);
                if(queued<0)return false;
                if(!queued)break;
                if(g_actor_morph_view && queued_slot!=g_actor_morph_slot)continue;
            }
            // Resolve the source pool slot to its current authored model.
            draw_index=runtime->enemy_count+queued_slot;
            for(unsigned record=0;record<runtime->enemy_count;++record)
                if(runtime->enemy_pool_slot[record]==queued_slot) {draw_index=record;break;}
            if(enemy_objects && draw_index>=runtime->enemy_count)return false;
        }
        const unsigned source_slot=draw_index<runtime->enemy_count?runtime->enemy_pool_slot[draw_index]:draw_index-runtime->enemy_count;
        if(g_actor_morph_view && source_slot!=g_actor_morph_slot)continue;
        bool static_slot=false;
        if(draw_index>=runtime->enemy_count)for(unsigned record=0;record<runtime->enemy_count;++record)
            if(runtime->enemy_pool_slot[record]==source_slot) {static_slot=true;break;}
        if(source_model_step && (view_context->part_flags&2u) && !static_slot &&
           recvx_room_actor_graph_draw_model(
            const_cast<RecvxRoomRuntimeView *>(runtime),source_slot,
            view_context->state_flags|((renderer.source_target_active() || view_context->full_heat_scope)?0x20u:0u),
            enemy_objects,error,sizeof(error)))return false;
        if(!enemy_objects && source_slot<source_actor_count) {
            unsigned egg_ordinal=0;RecvxRoomActorState egg_actor{};RecvxRoomEntityState egg_entity{};
            const int egg=recvx_room_actor_graph_egg_view(runtime,source_slot,&egg_ordinal,&egg_actor,&egg_entity);
            if(egg<0)return false;
            if(egg) {
                if(!recvx_native_player_model_present(renderer,camera,room_fog,fog_state,egg_ordinal,true,source_slot))return false;
                continue;
            }
        }
        RecvxActorAttachmentView attachment{};
        bool linked=draw_index>=runtime->enemy_count;
        unsigned enemy_index=draw_index;
        const bool authored_baby=!linked && source_slot<source_actor_count &&
            runtime->actor_state[source_slot].id==24u;
        if(linked && static_slot)continue;
        if(linked || authored_baby) {
            const int result=recvx_room_actor_graph_attachment(runtime,source_slot,&attachment);
            if(result<0) {
                fprintf(stderr,"Native boundary failure: boundary=actor.attachment.draw caller=bhDrawEnemy "
                    "room_generation=%llu slot=%u\n",static_cast<unsigned long long>(generation),source_slot);
                return false;
            }
            if(linked && !result)continue;
            if(result) {
                if(diagnostic || g_actor_morph_view)continue;
                linked=true;
                enemy_index=attachment.record;
            }
        }
        const bool animate_actor = !linked && diagnostic && actor_slot == enemy_index;
        const auto &entity = runtime->enemies[enemy_index];
        const auto &enemy = runtime->enemy_models[enemy_index];
        if (!enemy.model_count) continue;
        const unsigned pool_slot = linked?attachment.slot:runtime->enemy_pool_slot[enemy_index];
        recvx::QuadRenderer::MotionScope motion(renderer,0x100000000ull+pool_slot);
        if (pool_slot >= (linked?source_actor_count:runtime->enemy_pool_count)) return false;
        const auto &actor = linked?attachment.actor:runtime->actor_state[pool_slot];
        const auto reject_actor=[&](const char *reason,unsigned node=UINT32_MAX,unsigned batch=UINT32_MAX) {
            fprintf(stderr,"Native boundary failure: boundary=actor.draw.model caller=%s reason=%s "
                "generation=%llu frame=%d slot=%u id=%u type=%u model=%u motion=%u index=%u block=%u\n",
                enemy_objects?"bhDrawEneObject":"bhDrawEnemy",reason,static_cast<unsigned long long>(generation),
                view_context->frame,pool_slot,unsigned(actor.id),unsigned(actor.type),
                linked?unsigned(attachment.ordinal):unsigned(actor.model_number),unsigned(actor.motion_number),node,batch);
            return false;
        };
        float scanner_origin[3]={};
        const unsigned scanner_age=actor.id==11u?
            recvx_room_spotter_damage(runtime,pool_slot,scanner_origin):0u;
        if (actor.pool_slot != pool_slot || (!linked && actor.id != entity.id) ||
            actor.model_number >= enemy.model_count) return reject_actor("model-identity");
        const uint32_t draw_system_flags=view_context->state_flags | ((renderer.source_target_active() || view_context->full_heat_scope)?0x20u:0u);
        auto entity_state=linked?attachment.entity:runtime->enemy_state[pool_slot];
        if(!linked)recvx_monitor_enemy_draw_visibility(visibility,pool_slot,&entity_state);
        if(!linked && authored_baby && !recvx_room_actor_render_enabled(&entity_state,draw_system_flags))continue;
        if (!linked && !enemy.models[actor.model_number].object_count) {
            // Source draw has already evaluated the root, if requested. A NULL
            // object tree has no joints or geometry to submit or bind textures for.
            if (recvx_room_actor_graph_empty_model(runtime, enemy_index, actor.model_number,
                    error, sizeof(error))) {
                fprintf(stderr, "Actor %u empty model view failed: %s\n", enemy_index, error);
                return false;
            }
            continue;
        }
        if(enemy_objects) {
            if(!recvx_room_actor_enabled(&entity_state))continue;
            if(!(entity_state.model_flags&0x20u)) {
                /* bhCheckClipModel accepts the first visible authored joint. */
                const auto &model=enemy.models[actor.model_number];
                bool visible=false;
                for(int node:actor.clip_nodes) {
                    if(node==-1)break;
                    if(node<0 || static_cast<unsigned>(node)>=model.object_count || !model.object_work)return false;
                    int clipped=0;
                    if(recvx_camera_clip_point(&camera,model.object_work[node].matrix+12,&clipped))return false;
                    if(!clipped) {visible=true;break;}
                }
                if(!visible)continue;
            }
        } else if(!animate_actor && !recvx_room_actor_render_enabled(&entity_state,draw_system_flags))continue;
        if (linked && authored_baby && !(entity_state.model_flags&0x20u)) {
            bool visible=false;
            for(int node:actor.clip_nodes) {
                if(node==-1)break;
                if(node<0 || static_cast<unsigned>(node)>=attachment.count)return false;
                int clipped=0;
                if(recvx_camera_clip_point(&camera,attachment.work[node].matrix+12,&clipped))return false;
                if(!clipped) {visible=true;break;}
            }
            if(!visible)continue;
        }
        if (!linked && !g_actor_morph_view && !g_actor_morph_rendering &&
            recvx_room_actor_graph_morph_active(runtime, pool_slot)) {
            ActorMorphRenderContext morph = {&renderer, &resource, &camera,
                pool_slot, &room_fog, fog_state, false, enemy_objects};
            g_actor_morph_rendering = true;
            const int morph_result = recvx_room_actor_graph_morph_draw(
                const_cast<RecvxRoomRuntimeView *>(runtime), pool_slot,
                submit_actor_morph_render, &morph, error, sizeof(error));
            g_actor_morph_rendering = false;
            if (morph_result != RECVX_ROOM_OK || !morph.ok) {
                fprintf(stderr, "Native boundary failure: boundary=actor.morph.draw caller=bhDrawEnemy "
                    "generation=%llu frame=%d slot=%u id=%u reason=%s\n",
                    static_cast<unsigned long long>(generation), view_context->frame, pool_slot,
                    static_cast<unsigned>(actor.id), error[0] ? error : "morph submission failed");
                return false;
            }
            continue;
        }
        unsigned active_stream = UINT32_MAX;
        RecvxMldBlockView active_texture_model = {};
        if (recvx_room_enemy_texture_stream(runtime, enemy_index, linked?attachment.ordinal:actor.model_number,
                                            &active_stream, &active_texture_model,
                                            error, sizeof(error)) != RECVX_ROOM_OK) {
            fprintf(stderr, "Actor %u texture owner required: id=%u version=%u model=%u "
                "room_generation=%llu reason=%s\n", enemy_index, entity.id,
                entity.model_version, actor.model_number,
                static_cast<unsigned long long>(generation), error);
            return reject_actor("texture-owner");
        }
        if (!recvx_room_actor_enabled(&entity_state) && !animate_actor) {
            recvx_system_frame_log("Native actor suppressed: slot=%u pool=%u status=0x%08x\n",
                    enemy_index, pool_slot, entity_state.status_flags);
            continue;
        }
        const RecvxRoomActorMorphView *morph_view =
            pool_slot == g_actor_morph_slot ? g_actor_morph_view : nullptr;
        const unsigned geometry_ordinal = linked ? attachment.ordinal :
            (morph_view ? morph_view->model_ordinal : actor.model_number);
        if (geometry_ordinal >= enemy.model_count) return reject_actor("geometry-ordinal");
        auto active = enemy.models[linked?attachment.ordinal:actor.model_number];
        if(linked) {
            active.object_work=attachment.work;
            if(!attachment.skin_pose)active.skin=nullptr;
            active.mask_control=nullptr;
        }
        const auto &geometry_model = enemy.models[geometry_ordinal];
        const bool human_actor=recvx_shadow_human_actor(actor.id);
        bool use_mask = active.mask_control && active.mask_control->initialized;
        RecvxRoomResourceView model_resource = resource;
        // A missing stream skips the parser that normally initializes this set.
        RecvxRoomTextureSet textures = {};
        error[0] = 0;
        const int geometry_parse = recvx_effect_parse_mld(
            resource.data + geometry_model.offset, geometry_model.size, &model_resource.model);
        char texture_error[192] = {};
        const int texture_parse = (active_stream == UINT32_MAX) ? RECVX_ROOM_BAD_ARGUMENT :
            recvx_room_model_textures(&resource, &active_texture_model, active_stream,
                &textures, texture_error, sizeof(texture_error));
        const bool actor_pose_missing = !active.pose || !active.object_work;
        if (actor_pose_missing || active_stream == UINT32_MAX || geometry_parse || texture_parse) {
            uint32_t stream_offset = UINT32_MAX, stream_word = UINT32_MAX;
            uint32_t stream_next = UINT32_MAX, texture_names = UINT32_MAX, texture_count = UINT32_MAX;
            if (resource.data && resource.texture_offset <= resource.size &&
                resource.size - resource.texture_offset >= 8u) {
                const uint32_t stream_count = *reinterpret_cast<const uint32_t *>(resource.data + resource.texture_offset);
                if (active_stream < stream_count &&
                    stream_count <= (resource.size - resource.texture_offset - 4u) / 4u) {
                    stream_offset = *reinterpret_cast<const uint32_t *>(resource.data + resource.texture_offset + 4u + active_stream * 4u);
                    if (stream_offset <= resource.size && resource.size - stream_offset >= 4u)
                        stream_word = *reinterpret_cast<const uint32_t *>(resource.data + stream_offset);
                    for (uint32_t i = 0; i < stream_count; ++i) {
                        const uint32_t candidate = *reinterpret_cast<const uint32_t *>(resource.data + resource.texture_offset + 4u + i * 4u);
                        if (candidate > stream_offset && candidate < stream_next) stream_next = candidate;
                    }
                }
            }
            if (active_texture_model.data && active_texture_model.size >= 16u + active_texture_model.texture_offset + 8u &&
                active_texture_model.texture_offset != UINT32_MAX) {
                const auto *table = active_texture_model.data + 16u + active_texture_model.texture_offset;
                texture_names = *reinterpret_cast<const uint32_t *>(table);
                texture_count = *reinterpret_cast<const uint32_t *>(table + 4u);
            }
            fprintf(stderr, "Actor %u model/texture link failed: pose_missing=%u geometry_parse=%d texture_parse=%d "
                    "reason=%s record_id=%u pool=%u model=%u model_count=%u active_stream=%u "
                    "stream_offset=0x%08x stream_next=0x%08x stream_word=0x%08x active_tex=0x%08x "
                    "texture_names=0x%08x texture_count=%u geometry=%u\n",
                enemy_index, actor_pose_missing ? 1u : 0u, geometry_parse, texture_parse,
                texture_error[0] ? texture_error :
                    (error[0] ? error : "actor model owner invalid"),
                entity.id, pool_slot, actor.model_number, enemy.model_count,
                active_stream, stream_offset, stream_next, stream_word,
                active_texture_model.texture_offset, texture_names, texture_count, geometry_ordinal);
            return reject_actor("model-texture-link");
        }
        // The source selects one TEXLIST per actor. Queued draws retain their SRVs
        // before the next actor reuses this range.
        unsigned cinematic_first = 0, cinematic_count = 0;
        // The first form also owns effect models outside the humanoid rig.
        const bool body_model = actor.id != 12u || (actor.model_number == 0u && geometry_ordinal == 0u &&
            active.skin && active.object_count == RECVX_PLAYER_BODY_JOINTS);
        const bool can_project = !linked && !animate_actor && body_model && (!morph_view || actor.id == 12u);
        auto *npc = can_project ? recvx::story_cast::Session::find(actor.id) : nullptr;
        const int cinematic = npc ? 1 : (can_project ?
            recvx_monitor_cinematic_player(actor.id, &cinematic_first, &cinematic_count) : 0);
        unsigned texture_base=recvx::QuadRenderer::actor_texture_slot;
        constexpr unsigned texture_capacity=recvx::QuadRenderer::movie_texture_slot-
            recvx::QuadRenderer::actor_texture_slot;
        const RecvxModelTexture *accepted_textures = nullptr;
        unsigned accepted_count = 0;
        if (textures.count > texture_capacity ||
            !recvx_monitor_room_model_textures(active_stream,&accepted_textures,&accepted_count) ||
            accepted_count != textures.count ||
            cinematic < 0 || (!cinematic &&
                !renderer.room_model_bind(generation,active_stream,texture_base,textures.count))) {
            fprintf(stderr,"Native boundary failure: boundary=actor.draw.texture-binding caller=bhDrawEnemy "
                "generation=%llu slot=%u id=%u model=%u stream=%u count=%u resident_count=%u capacity=%u\n",
                static_cast<unsigned long long>(generation),pool_slot,static_cast<unsigned>(actor.id),
                actor.model_number,active_stream,textures.count,accepted_count,texture_capacity);
            return false;
        }
        if (recvx_room_actor_graph_model_resource(runtime,linked?runtime->enemy_pool_slot[enemy_index]:pool_slot,geometry_ordinal,&model_resource)) {
            fprintf(stderr,"Actor %u source material view required\n",enemy_index);
            return reject_actor("material-view");
        }
        const RecvxRoomObjectWork *work = active.object_work;
        const RecvxRoomSkinVertex *skin_vertices = active.skinned_vertices;
        if (morph_view && morph_view->skinned_vertices) {
            skin_vertices = morph_view->skinned_vertices;
            std::copy_n(morph_view->skinned_origin, 3, active.skinned_origin);
        }
        std::vector<RecvxRoomObjectPose> pose;
        std::vector<RecvxRoomObjectWork> animated_work;
        std::vector<RecvxRoomSkinVertex> animated_vertices;
        unsigned count = linked ? attachment.count :
            (morph_view ? morph_view->node_count : geometry_model.object_count);
        if (linked && attachment.skin_pose) {
            if(!active.skin || !active.skin_vertices) return reject_actor("skin-owner");
            animated_vertices.resize(active.skin->vertex_count);
            if(recvx_room_skin_evaluate(active.skin,active.skin_vertices,attachment.skin_pose,
                 work,count,0,entity_state.position,animated_vertices.data(),animated_vertices.size(),
                 error,sizeof(error))) {
                fprintf(stderr,"Actor attachment skin evaluation failed: slot=%u id=%u reason=%s\n",
                    pool_slot,actor.id,error);
                return reject_actor("skin-evaluate");
            }
            skin_vertices=animated_vertices.data();
            std::copy_n(entity_state.position,3,active.skinned_origin);
        }
        if (animate_actor) {
            const auto *face = active.face_hierarchy;
            if (!face || !face->buffers || !active.face_vertices || !active.skin ||
                (animate_actor && bank->slots[clip].object_count != face->body_channels)) return false;
            count = face->count;
            pose.assign(RECVX_ROOM_FACE_POSE(face), RECVX_ROOM_FACE_POSE(face)+count);
            animated_work.assign(RECVX_ROOM_FACE_WORK(face), RECVX_ROOM_FACE_WORK(face)+count);
            animated_vertices.resize(active.skin->vertex_count);
            const float zero[3] = {0};
            // Snapshot evaluation uses the production MASK pose without advancing
            // actor control or modifying its newly allocated O_WORK.
            if ((animate_actor && recvx_room_apply_motion(&bank->slots[clip], static_cast<uint32_t>(frame)<<16,
                                          pose.data(), count, animated_work.data(), error, sizeof(error))) ||
                recvx_room_calc_tree(pose.data(), count, animated_work.data(),
                                       animate_actor ? nullptr : entity_state.matrix, error, sizeof(error)) ||
                recvx_room_skin_evaluate(active.skin, active.face_vertices, pose.data(), animated_work.data(),
                                           count, 1, animate_actor ? zero : entity_state.position,
                                           animated_vertices.data(), animated_vertices.size(), error, sizeof(error))) {
                fprintf(stderr, "Actor MASK snapshot failed: %s\n", error);
                return false;
            }
            work = animated_work.data(); skin_vertices = animated_vertices.data();
        }
        else if (use_mask) {
            const auto *face = active.face_hierarchy;
            if (!face || !RECVX_ROOM_FACE_WORK(face) || !active.skinned_vertices || !active.skin) return false;
            count = face->count;
            work = RECVX_ROOM_FACE_WORK(face);
            skin_vertices = active.skinned_vertices;
        }
        RecvxCinematicDraw replacement;
        const auto *cinematic_player = npc ? npc->resource.get() :
            (cinematic ? recvx_monitor_player_resource() : nullptr);
        if (cinematic) {
            // bhEne12_MV02 morphs meshes 0/1 during the acid attack. Borrow
            // the submitted joint transforms, never its mesh indices or streams.
            const bool sampled = !morph_view || (npc && actor.id == 12u && !use_mask &&
                morph_view->skinned_vertices && replacement.sample_morph(*morph_view, active, work));
            if (!sampled || !cinematic_player || !replacement.project(*cinematic_player, actor.id, enemy.displayed_face, active,
                    use_mask, work, count, model_resource, pose, animated_work,
                    animated_vertices, error, sizeof(error))) {
                fprintf(stderr, "Native boundary failure: boundary=actor.cinematic.appearance caller=bhDrawEnemy "
                    "generation=%llu revision=%llu frame=%d record=%u slot=%u id=%u model=%u motion=%u look=%s reason=%s\n",
                    static_cast<unsigned long long>(generation),
                    static_cast<unsigned long long>(recvx_monitor_player_appearance_revision()),
                    view_context->frame, enemy_index, pool_slot, actor.id, actor.model_number,
                    actor.motion_number, npc ? recvx_player_appearance_name(npc->choice) : "player",
                    !sampled ? "first form morph pose" : error[0] ? error : "actor rig or MASK projection");
                return false;
            }
            skin_vertices = animated_vertices.data();
            active.skin_vertices = (cinematic_player->appearance_data || cinematic_player->cinematic_data) ?
                cinematic_player->appearance.bind_vertices : cinematic_player->models[0].bind_vertices;
            if (npc) {
                if (!npc->bind(renderer, npc->body)) return false;
                textures.count = static_cast<unsigned>(npc->body.size());
                recvx_system_frame_log("Native story NPC: generation=%llu slot=%u id=%u look=%s nodes=%u scale=%.5f motion=%u\n",
                    static_cast<unsigned long long>(generation), pool_slot, actor.id,
                    recvx_player_appearance_name(npc->choice), count, replacement.scale, actor.motion_number);
            } else {
                texture_base = recvx::QuadRenderer::player_texture_slot + cinematic_first;
                textures.count = cinematic_count;
            }
        }
        RecvxNativeCnkModelScope model_snapshot(0x100000000ull+pool_slot,entity_state.model_flags,
            (active.status&0x80u)!=0,human_actor && (entity_state.status_flags&8u)==0u,
            recvx::QuadRenderer::actor_shadow_group(pool_slot,actor.id),entity_state.position,work[0].matrix+12);
        const float *posed_shadow_anchor=work[0].matrix+12;
        recvx::QuadRenderer::ShadowCasterScope caster(renderer,human_actor && (entity_state.status_flags&8u)==0u,
            recvx::QuadRenderer::actor_shadow_group(pool_slot,actor.id),entity_state.position,posed_shadow_anchor);
        recvx_system_frame_log("Native actor node view: slot=%u active=%u disk=%u mask_initialized=%s evaluation=%s\n",
                enemy_index, count, active.object_count, use_mask ? "true" : "false",
                animate_actor ? "snapshot" : "runtime");
        RecvxActorHeadGoreView head_cut={};
        const int head_cut_result=recvx_room_actor_graph_head_gore(runtime,pool_slot,&head_cut);
        if(head_cut_result<0) {
            fprintf(stderr,"Native boundary failure: boundary=actor.head-gore.view room_generation=%llu slot=%u id=%u\n",
                static_cast<unsigned long long>(generation),pool_slot,actor.id);
            return false;
        }
        const bool sever_head=head_cut_result>0;
        const unsigned neck_joint=actor.id==4u?4u:10u,head_joint=neck_joint+1u;
        RecvxLegGoreView leg_cut{};
        const int leg_result=actor.id==1u && !animate_actor?
            recvx_room_actor_graph_legs(runtime,pool_slot,&leg_cut):0;
        if(leg_result<0)return false;
        std::vector<RecvxHeadCutSegment> leg_edges[2];
        std::vector<RecvxLegMaterial> leg_materials[2];
        unsigned leg_removed[2]{};
        bool collect[2]{};
        if(leg_result && leg_cut.body)for(unsigned side=0;side<2u;++side)
            collect[side]=leg_cut.legs[side].active && !leg_cut.legs[side].acid &&
                !recvx_native_leg_cached(generation,leg_cut,side);
        if(sever_head && animate_actor) {
            // Diagnostic snapshots use a local pose at the origin. Derive
            // the same neck plane from that pose, never production matrices.
            unsigned neck_node=UINT32_MAX,head_node=UINT32_MAX;
            for(unsigned n=0;n<count;++n) {
                if(active.face_hierarchy->source_nodes[n]==neck_joint)neck_node=n;
                if(active.face_hierarchy->source_nodes[n]==head_joint)head_node=n;
            }
            if(neck_node==UINT32_MAX || head_node==UINT32_MAX)return false;
            const float *neck=work[neck_node].matrix,*head=work[head_node].matrix;
            float squared=0;
            for(unsigned axis=0;axis<3;++axis) {
                head_cut.lateral[axis]=neck[axis];
                head_cut.normal[axis]=head[12+axis]-neck[12+axis];
                squared+=head_cut.normal[axis]*head_cut.normal[axis];
            }
            if(!std::isfinite(squared) || squared<=0.000001f)return false;
            const float magnitude=std::sqrt(squared);
            for(unsigned axis=0;axis<3;++axis) {
                head_cut.origin[axis]=neck[12+axis]+0.35f*head_cut.normal[axis];
                head_cut.normal[axis]/=magnitude;
            }
        }
        std::vector<RecvxHeadCutSegment> neck_segments;
        unsigned head_triangles=0, head_removed=0;
        unsigned actor_draws = 0, actor_batches = 0, lighting_batches = 0;
#ifdef RECVX_INPUT
        EnemyBounds *bounds=nullptr;
        if(!diagnostic && body_model && !renderer.source_target_active() && !view_context->mirror_phase) {
            if(const auto *health=recvx_monitor_enemy_health(view_context,pool_slot,actor.id)) {
                bounds=&enemy_bounds[health->slot];
                if(bounds->generation!=view_context->generation || bounds->serial!=view_context->view_serial ||
                   bounds->health.slot_generation!=health->slot_generation) {
                    *bounds={};
                    bounds->generation=view_context->generation;
                    bounds->serial=view_context->view_serial;
                    bounds->health=*health;
                }
                if(!linked && !sever_head && (actor.id==1u || actor.id==4u)) {
                    for(unsigned joint=0;joint<count;++joint) {
                        if((use_mask?active.face_hierarchy->source_nodes[joint]:joint)!=head_joint)continue;
                        std::copy_n(work[joint].matrix+12,3,bounds->head);
                        bounds->has_head=true;
                        break;
                    }
                }
            }
        }
#endif
        bool wii_body=false;
        static unsigned last_geometry_clip[RECVX_ROOM_RUNTIME_MAX_ENEMIES] = {};
        static bool geometry_clip_seen[RECVX_ROOM_RUNTIME_MAX_ENEMIES] = {};
        static unsigned geometry_trace_ticks[RECVX_ROOM_RUNTIME_MAX_ENEMIES] = {};
        if (!runtime->event_camera_active) geometry_trace_ticks[pool_slot] = 0;
        static const bool geometry_trace_requested=[] {
            char *value=nullptr;size_t length=0;native_capture_env(&value,&length,"RECVX_ACTOR_GEOMETRY_TRACE");
            const bool enabled=value && *value && strcmp(value,"0");free(value);return enabled;
        }();
        const bool trace_geometry = geometry_trace_requested && runtime->event_camera_active &&
            (!geometry_clip_seen[pool_slot] || last_geometry_clip[pool_slot] != actor.motion_number ||
             ++geometry_trace_ticks[pool_slot] >= 60u);
        if (trace_geometry) geometry_trace_ticks[pool_slot] = 0;
        static RecvxNativeRoomGeometryCache cinematic_geometry;
        static uint64_t cinematic_revision = 0;
        if (cinematic && cinematic_revision != recvx_monitor_player_appearance_revision()) {
            cinematic_geometry = {};
            cinematic_revision = recvx_monitor_player_appearance_revision();
        }
        auto &geometry_cache = npc ? npc->geometry : (cinematic ? cinematic_geometry : actor_geometry);
        RecvxNativeRoomGeometryCache::Model *checked_model=nullptr;
        float blades[3][16];
        const int blade_mask=actor.id==19u && !linked && !animate_actor && !cinematic ?
            recvx_room_tyrant_claws(runtime,pool_slot,actor.model_number,blades):0;
        if(blade_mask<0 || (blade_mask && count<=12u))return false;
        for (unsigned pass_node=0;pass_node<count+(blade_mask?3u:0u);++pass_node) {
            const bool claw=pass_node>=count;
            if(claw && !(blade_mask&(1<<(pass_node-count))))continue;
            const unsigned node=claw?10u+(pass_node-count):pass_node;
            if(actor.id==31u && node==1u && recvx_room_axe_detached(runtime,pool_slot))continue;
            const unsigned source = linked?attachment.first+node:((animate_actor || use_mask) ? active.face_hierarchy->source_nodes[node] : node);
            RecvxMldObjectView object = {};
            if (recvx_effect_mld_object(&model_resource.model, source, &object)) return reject_actor("node-owner",source);
            if (!active.node_flags.values || source >= active.node_flags.count) return reject_actor("node-flags",source);
            // Geometry ownership uses disk nodes; visibility uses active nodes.
            const unsigned flags = linked?attachment.flags[node]:((animate_actor || use_mask) ?
                active.face_hierarchy->eval_flags[node] :
                (morph_view && !npc ? morph_view->nodes[node].eval_flags : active.node_flags.values[source]));
            if(claw && object.model_offset==UINT32_MAX)return false;
            if (object.model_offset == UINT32_MAX || (!claw && (flags & 8u))) continue;
            if(wii_body && source>=6u && source<=10u && active.object_count==27u)continue;
            const auto *decoded=geometry_cache.get(recvx_monitor_room_generation(),model_resource,source,error,sizeof(error),checked_model);
            if (!decoded) {
                fprintf(stderr, "Actor %u node %u geometry failed: %s\n", enemy_index, source, error);
                return reject_actor("geometry",source);
            }
            if (!recvx::cnk::valid_counts(*decoded)) return reject_actor("geometry-counts",source);
            const bool trace_node_pixels = node_pixel_trace && actor.id == node_pixel_actor;
            RoomReadbackPixels node_pixels_before(trace_node_pixels);
            if (trace_node_pixels) {
                if (!renderer.readback(node_pixels_before.data(), node_pixels_before.size())) return false;
            }
            unsigned node_clip_forward = 0;
            unsigned node_clip_visible = 0;
            if (trace_geometry && (actor.id == 91u || actor.id == 93u || actor.id == 98u)) {
                fprintf(stderr, "Native cinematic node material: actor=%u id=%u active_node=%u "
                    "disk_node=%u eval_flags=0x%08x model_offset=0x%08x batches=%u vertices=%u\n",
                    pool_slot, actor.id, node, source, flags, object.model_offset,
                    decoded->batch_count, decoded->vertex_count);
                for (unsigned material = 0; material < decoded->batch_count; ++material) {
                    if (!recvx::cnk::valid_batch(*decoded, material)) return false;
                    const auto &batch = decoded->batches[material];
                    float minimum_u = 1.0f, minimum_v = 1.0f;
                    float maximum_u = 0.0f, maximum_v = 0.0f;
                    for (unsigned corner = 0; corner < batch.index_count; ++corner) {
                        const auto uv = decoded->corner_uv[batch.first_index + corner];
                        minimum_u = (std::min)(minimum_u, uv[0]);
                        minimum_v = (std::min)(minimum_v, uv[1]);
                        maximum_u = (std::max)(maximum_u, uv[0]);
                        maximum_v = (std::max)(maximum_v, uv[1]);
                    }
                    fprintf(stderr, "Native cinematic node material batch: actor=%u id=%u "
                        "active_node=%u disk_node=%u batch=%u texture=%u texture_word=0x%04x "
                        "strip_flags=0x%02x blend=0x%02x indices=%u uv=%.4f,%.4f..%.4f,%.4f "
                        "diffuse=0x%08x alpha_depth=gs-byte128 runtime_pixels=unverified\n",
                        pool_slot, actor.id, node, source, material,
                        batch.texture_word & 0xfffu, batch.texture_word, batch.strip_flags,
                        batch.material_blend, batch.index_count,
                        minimum_u, minimum_v, maximum_u, maximum_v,batch.diffuse_bgra);
                }
            }
            const RecvxRoomSkinGroup *group = nullptr;
            if (!claw && active.skin) for (const auto &candidate : active.skin->groups)
                if (candidate.vertex_count && candidate.owner_node == source) group = &candidate;
            if (group && (!skin_vertices || group->vertex_count != decoded->vertex_count)) return reject_actor("skin-shape",source);
            if(source==1u && group && !linked && (!morph_view || npc) && !sever_head && !leg_result &&
               (!animate_actor || (!recvx_monitor_cinematic_player(actor.id,nullptr,nullptr) &&
                                   !recvx::story_cast::Session::find(actor.id))) &&
               body_model && darkside::actor_parts(renderer,*runtime,pool_slot)) {
                const auto role=darkside::actor(actor.id,cinematic!=0);
                darkside::Stats stats{};
                if(!darkside::draw(renderer,role,*active.skin,work,count,pool_slot,&enemy.displayed_face,
                    enemy_objects,actor.draw_type,camera,room_fog,fog_state,*view_context,stats))return false;
                total_vertices+=stats.vertices;total_indices+=stats.indices;
                actor_batches+=stats.batches;++actor_draws;
#ifdef RECVX_INPUT
                // The optional replacement uses this same animated body rig.
                if(bounds && stats.batches)for(unsigned joint=0;joint<count;++joint) {
                    const auto *p=work[joint].matrix+12;
                    bounds->include(p[0],p[1],p[2]);
                }
#endif
                if(light_frame || renderer.source_target_active() || view_context->full_heat_scope)
                    lighting_batches+=stats.batches;
                wii_body=true;
                continue;
            }
            if (!node_scratch.begin(*decoded)) return reject_actor("vertex-storage",source);
            auto *vertices = node_scratch.positions();
            // MdlPut 的 bit31 只保留角色平移。爪刃仍优先使用自己的矩阵。
            const float actor_translation[16] = {
                1,0,0,0, 0,1,0,0, 0,0,1,0,
                animate_actor ? 0.0f : entity_state.position[0],
                animate_actor ? 0.0f : entity_state.position[1],
                animate_actor ? 0.0f : entity_state.position[2], 1};
            const bool tongue_node = !group && decoded->vertex_count && use_mask &&
                active.face_hierarchy->tongue_node != UINT32_MAX &&
                source == active.face_hierarchy->source_nodes[active.face_hierarchy->tongue_node];
            const auto *tongue = tongue_node ? active.face_hierarchy->tongue_buffers : nullptr;
            const float *node_matrix = (group || !decoded->vertex_count) ? nullptr :
                claw ? blades[pass_node-count] : (flags & 0x80000000u) ? actor_translation : work[node].matrix;
            for (unsigned v = 0; v < decoded->vertex_count; ++v) {
                auto &vertex = vertices[v];
                if (group) {
                    const auto &skinned = skin_vertices[group->first_vertex+v];
                    vertex = {skinned.position[0] + (animate_actor ? 0 : active.skinned_origin[0]),
                              skinned.position[1] + (animate_actor ? 0 : active.skinned_origin[1]),
                              skinned.position[2] + (animate_actor ? 0 : active.skinned_origin[2]),
                              skinned.normal[0], skinned.normal[1], skinned.normal[2]};
                } else {
                    auto s = decoded->vertices[v];
                    if (morph_view && !npc) {
                        float lanes[8] = {};
                        if (!read_actor_morph_vertex(morph_view, source, v, lanes)) return reject_actor("morph-vertex",source);
                        s.x = lanes[0]; s.y = lanes[1]; s.z = lanes[2];
                        s.nx = lanes[4]; s.ny = lanes[5]; s.nz = lanes[6];
                    }
                    if (tongue_node) {
                        if (!tongue || tongue->count != decoded->vertex_count) return false;
                        s.x = tongue->destination[v].position[0];
                        s.y = tongue->destination[v].position[1];
                        s.z = tongue->destination[v].position[2];
                    }
                    vertex = recvx::cnk::rigid(s, node_matrix);
                }
                if (cinematic && (group || node_matrix == work[node].matrix)) {
                    vertex.nx /= replacement.scale;
                    vertex.ny /= replacement.scale;
                    vertex.nz /= replacement.scale;
                }
            }
            wardrobe::Layer outerwear;
            if(source==1u && group && can_project && (!morph_view || npc)) {
                const unsigned wearer = cinematic && !npc ? wardrobe::live_profile() : wardrobe::actor_profile(actor.id);
                if(wardrobe::worn(wearer) && !outerwear.fit(wearer,work,count,*active.skin,
                    active.skin_vertices,*group,node_scratch.fit_positions(decoded->vertex_count)))return false;
                vertices=node_scratch.positions();
            }
            unsigned submitted = 0;
            if (trace_geometry && decoded->vertex_count) {
                float minimum[3] = {vertices[0].x, vertices[0].y, vertices[0].z};
                float maximum[3] = {minimum[0], minimum[1], minimum[2]};
                for (unsigned v = 0; v < decoded->vertex_count; ++v) {
                    const auto &vertex = vertices[v];
                    const float point[3] = {vertex.x, vertex.y, vertex.z};
                    for (unsigned axis = 0; axis < 3; ++axis) {
                        minimum[axis] = std::min(minimum[axis], point[axis]);
                        maximum[axis] = std::max(maximum[axis], point[axis]);
                    }
                }
                fprintf(stderr, "Native cinematic geometry: pool=%u id=%u model=%u clip=%u frame=%d "
                    "active_node=%u disk_node=%u eval_flags=0x%08x skinned=%u vertices=%zu batches=%u "
                    "world_bounds=%.3f,%.3f,%.3f..%.3f,%.3f,%.3f actor_position=%.3f,%.3f,%.3f "
                    "scope=transformed-geometry-not-pixels\n",
                    pool_slot, actor.id, actor.model_number, actor.motion_number, actor.frame,
                    node, source, flags, group ? 1u : 0u, size_t(decoded->vertex_count), decoded->batch_count,
                    minimum[0], minimum[1], minimum[2], maximum[0], maximum[1], maximum[2],
                    entity_state.position[0], entity_state.position[1], entity_state.position[2]);
            }
            for (unsigned b = 0; b < decoded->batch_count; ++b) {
                const auto &batch = decoded->batches[b];
                const unsigned texture = batch.texture_word & 0xfffu;
                if ((recvx_room_primitive_textured(batch.primitive_opcode) && (texture >= textures.count || (batch.texture_word & 0x2000u) ||
                    (batch.texture_word>>14) > 1)) || (batch.material_blend != 0x25u && batch.material_blend != 0x21u)) return reject_actor("material",source,b);
                if (!node_scratch.expand(*decoded, b, [&](unsigned, recvx::RoomVertex &v) {
                    return recvx::cnk::sample_fog(v, camera, fog_state, room_fog.enabled, error, sizeof(error));
                })) return reject_actor("expand-fog",source,b);
                const auto *corners = node_scratch.corners();
                // 裁剪统计仅供诊断，关闭时不再逐角判断。
                if (trace_geometry) {
                    for (unsigned i = 0; i < batch.index_count; ++i) {
                        const auto &vertex = corners[i];
                        float node_clip[4] = {};
                        for (unsigned component = 0; component < 4; ++component)
                            node_clip[component] = vertex.x * camera.view_projection[component] +
                                vertex.y * camera.view_projection[4u + component] +
                                vertex.z * camera.view_projection[8u + component] +
                                camera.view_projection[12u + component];
                        if (node_clip[3] > 0.0f) ++node_clip_forward;
                        if (node_clip[3] > 0.0f && std::abs(node_clip[0]) <= node_clip[3] &&
                            std::abs(node_clip[1]) <= node_clip[3] && node_clip[2] >= 0.0f && node_clip[2] <= node_clip[3])
                            ++node_clip_visible;
                    }
                }
                /* SKIN models commonly store the whole body on mesh node1;
                   joints10/11 may have no mesh. Classify triangles by the
                   original skin bone identity, not the mesh owner number. */
                const bool accessory=actor.id!=1u && actor.id!=4u;
                const bool cut_node=(sever_head && (accessory || group || source==neck_joint || source==head_joint)) ||
                    (leg_result && (group || (source>=2u && source<=7u)));
                const unsigned diffuse = batch.diffuse_bgra;
                const float color[4] = {((diffuse>>16)&255)/255.0f, ((diffuse>>8)&255)/255.0f,
                                        (diffuse&255)/255.0f, (diffuse>>24)/255.0f};
                recvx::RoomLighting character_lighting = {};
                const bool auxiliary=renderer.source_target_active() || view_context->full_heat_scope;
                const bool lit = (auxiliary || light_frame) && recvx_native_material_uses_lighting(batch.primitive_opcode, batch.strip_flags);
                if(lit && auxiliary && !recvx_native_auxiliary_lighting(unsigned(uint8_t(sys->stg_no)),camera,character_lighting))return false;
                /* bhDrawEneObject precedes bhSetHalfLight and uses room ambient. */
                if (lit && !auxiliary && !recvx_native_material_lighting(*light_frame, runtime->state,
                    batch.ambient_bgra, enemy_objects?runtime->state.ambient_room:runtime->state.ambient_character,
                    enemy_objects?1.0f:0.5f,character_lighting)) return reject_actor("lighting",source,b);
                RecvxHeadClip head_filter{};
                RecvxHeadClipContext filter_context{&head_filter,&neck_segments,&head_triangles,&head_removed};
                if(cut_node) {
                    if(batch.index_count%3u)return false;
                    head_filter.plane=head_cut;
                    filter_context.leg_edges=leg_edges;
                    filter_context.leg_removed=leg_removed;
                    for(unsigned side=0;side<2u;++side)head_filter.legs[side]=leg_cut.planes[side];
                    head_filter.mask.resize(batch.index_count/3u);
                    const auto section=[&](unsigned joint)->uint8_t {
                        if(sever_head && (accessory || joint==neck_joint || joint==head_joint))return 1;
                        if(leg_result && joint>=2u && joint<=7u) {
                            const unsigned side=joint<5u?0u:1u;
                            if(leg_cut.legs[side].active)return static_cast<uint8_t>(side+2u);
                        }
                        return 0;
                    };
                    for(unsigned i=0;i<batch.index_count;i+=3u) {
                        uint8_t surface=group?uint8_t{}:section(source);
                        if(group)for(unsigned j=0;j<3u;++j) {
                            const unsigned index=decoded->indices[batch.first_index+i+j];
                            const unsigned bone=skin_vertices[group->first_vertex+index].packed_weight>>24;
                            if(bone>=active.skin->bone_count)return false;
                            surface=section(active.skin->bone_nodes[bone]);
                            if(surface)break;
                        }
                        head_filter.mask[i/3u]=surface;
                    }
                    for(unsigned side=0;side<2u;++side)if(collect[side]) {
                        leg_materials[side].emplace_back();
                        filter_context.detached[side]=&leg_materials[side].back().vertices;
                    }
                }
                RecvxNativeCnkMaterial material{};std::copy_n(color,4,material.color);
                material.texture_slot=recvx_room_primitive_textured(batch.primitive_opcode)?static_cast<int>(texture_base+texture):-1;
                material.linear=(batch.texture_word>>14)!=0;material.fog=&room_fog;
                material.lighting=lit?&character_lighting:nullptr;
                material.camera_light=lit && auxiliary;material.lighting_stage=view_context->stage;
                material.additive=batch.material_blend==0x21u;
                material.alpha_depth_write=true;material.trusted=true;
                material.source_control_flags=enemy_objects?0x2400u:0u;
                material.source_draw_type=actor.draw_type;
                if(scanner_age)for(unsigned channel=0;channel<3u;++channel)material.color[channel]*=0.17f;
                const bool fitted=!cut_node && outerwear.opaque(*decoded,b,material);
                const RecvxNativeCnkTriangleFilter filter=cut_node?recvx_clip_head_triangle:
                    fitted?wardrobe::Layer::visible:nullptr;
                void *context=fitted?static_cast<void *>(&outerwear):static_cast<void *>(&filter_context);
                if(!recvx_native_cnk_packet_present(renderer,*decoded,b,corners,batch.index_count,
                    camera,*view_context,material,filter,context))return reject_actor("packet",source,b);
                if(cut_node)for(unsigned side=0;side<2u;++side)if(collect[side]) {
                    auto &piece=leg_materials[side].back();
                    if(piece.vertices.empty()) {leg_materials[side].pop_back();continue;}
                    if(material.texture_slot>=0 &&
                       !renderer.texture_binding_acquire(static_cast<unsigned>(material.texture_slot),piece.texture))return false;
                    for(auto &v:piece.vertices)for(unsigned k=0;k<3u;++k)v.tint[k]*=color[k]*0.74f;
                }
                // Observe the actual rear-head caller without skipping or replaying draws.
                if ((actor.id == 91u || actor.id == 93u) && node == 1u && runtime->event_camera_active) {
                    wchar_t *stem = nullptr;
                    size_t stem_length = 0;
                    native_capture_env(&stem, &stem_length, L"RECVX_REAR_HEAD_BATCH_STEM");
                    if (stem && *stem) {
                        std::vector<wchar_t> path(stem_length + 128u);
                        swprintf_s(path.data(), path.size(), L"%ls_actor%u_camera%u_batch%u.ppm", stem,
                            actor.id,runtime->event_camera_controller.camera_number,b);
                        if (GetFileAttributesW(path.data()) == INVALID_FILE_ATTRIBUTES) {
                            std::vector<uint8_t> pixels(640u * 480u * 4u);
                            FILE *file = nullptr;
                            if (!renderer.readback(pixels.data(), pixels.size()) ||
                                _wfopen_s(&file, path.data(), L"wb") || !file) {
                                free(stem); return false;
                            }
                            bool saved = fprintf(file, "P6\n640 480\n255\n") > 0;
                            for (size_t p = 0; saved && p < pixels.size(); p += 4)
                                saved = fwrite(pixels.data() + p, 1, 3, file) == 3;
                            saved = fclose(file) == 0 && saved;
                            fprintf(stderr, "Native rear head batch capture: actor=%u camera=%u batch=%u texture=%u strip=0x%02x "
                                "saved=%u path=%ls scope=incremental-production-draw\n",
                                actor.id,runtime->event_camera_controller.camera_number,
                                b, texture, batch.strip_flags, saved ? 1u : 0u, path.data());
                            if (!saved) { free(stem); return false; }
                        }
                    }
                    free(stem);
                }
                if (lit) ++lighting_batches;
                submitted += batch.index_count; ++actor_batches;
            }
            if (trace_geometry && (actor.id == 91u || actor.id == 98u)) {
                fprintf(stderr, "Native cinematic node clip: actor=%u id=%u active_node=%u disk_node=%u "
                    "forward_corners=%u visible_corners=%u scope=production-clip-diagnostic\n",
                    pool_slot, actor.id, node, source, node_clip_forward, node_clip_visible);
            }
            if (trace_node_pixels) {
                std::vector<uint8_t> node_pixels_after(node_pixels_before.size());
                if (!renderer.readback(node_pixels_after.data(), node_pixels_after.size())) return false;
                unsigned changed = 0, min_x = 640, min_y = 480, max_x = 0, max_y = 0;
                for (unsigned pixel = 0; pixel < 640u * 480u; ++pixel) {
                    if (!memcmp(node_pixels_before.data() + pixel * 4u,
                                node_pixels_after.data() + pixel * 4u, 3u)) continue;
                    ++changed;
                    min_x = (std::min)(min_x, pixel % 640u);
                    max_x = (std::max)(max_x, pixel % 640u);
                    min_y = (std::min)(min_y, pixel / 640u);
                    max_y = (std::max)(max_y, pixel / 640u);
                }
                fprintf(stderr, "Native cinematic actor node pixels: id=%u active_node=%u disk_node=%u "
                    "changed_rgb_pixels=%u bounds=%u,%u..%u,%u scope=explicit-node-readback\n",
                    actor.id, node, source, changed, min_x, min_y, max_x, max_y);
            }
            if (submitted != decoded->index_count) return reject_actor("index-count",source);
#ifdef RECVX_INPUT
            if(bounds && submitted && !claw) {
                for(unsigned v=0;v<decoded->vertex_count;++v)
                    bounds->include(vertices[v].x,vertices[v].y,vertices[v].z);
                if(actor.id==14u && bounds->health.id==13u) {
                    std::copy_n(work[0].matrix+12,3,bounds->head);
                    bounds->has_head=true;
                }
            }
#endif
            if(!outerwear.draw(renderer,camera,room_fog,fog_state,*view_context))return false;
            total_vertices += decoded->vertex_count; total_indices += decoded->index_count; ++actor_draws;
        }
        // ID 12 has no separate hand props. Only draw missing palms for a
        // visible projected body, inside its shadow and capture scope.
        if (npc && actor.id == 12u && npc->unarmed && actor_draws && !wii_body &&
            !(active.node_flags.values[1] & 8u) && (!use_mask || !(active.face_hierarchy->eval_flags[1] & 8u))) {
            for (unsigned side = 0; side < 2u; ++side) {
                if (npc->palms[side].empty()) continue;
                const auto &hand = npc->unarmed->hands[side];
                const unsigned wrist = replacement.wrists[side];
                RecvxRoomObjectWork palm{};
                if (wrist >= count || recvx_room_calc_tree_ordered(hand.pose, 1u, &palm,
                        work[wrist].matrix, error, sizeof(error)) ||
                    !npc->bind(renderer, npc->palms[side]) ||
                    !render_hand_node(renderer, camera, room_fog, fog_state, view_context, runtime,
                        *hand.geometry, hand.geometry->vertices, palm.matrix, replacement.scale,
                        texture_base, hand.texture_count, enemy_objects ? 0x2400u : 0u,
                        actor.draw_type, false, enemy_objects, actor_batches, lighting_batches)) return false;
                total_vertices += hand.geometry->vertex_count;
                total_indices += hand.geometry->index_count;
                ++actor_draws;
            }
        }
        if(leg_result && leg_cut.body) {
            for(unsigned side=0;side<2u;++side)
                if(!leg_removed[side] && leg_edges[side].empty())leg_cut.legs[side].active=0;
            if(!recvx_native_leg_present(renderer,camera,room_fog,
                    fog_state,leg_cut,leg_edges,leg_materials))return false;
        }
        if(scanner_age && actor_draws && !renderer.source_target_active() &&
           !recvx_native_spotter_smoke(renderer,camera,room_fog,fog_state,scanner_origin,scanner_age))return false;
        if(sever_head && head_cut.body && (head_removed || !neck_segments.empty()) &&
           !recvx_native_neck_present(renderer,camera,room_fog,fog_state,neck_segments,head_cut))return false;
        if(sever_head) recvx_system_frame_log("Native head gore submitted: room_generation=%llu slot=%u model=%u candidates=%u removed=%u cap_segments=%zu plane=%.4f,%.4f,%.4f normal=%.4f,%.4f,%.4f scope=presentation\n",
            static_cast<unsigned long long>(generation),pool_slot,actor.model_number,
            head_triangles,head_removed,neck_segments.size(),head_cut.origin[0],head_cut.origin[1],
            head_cut.origin[2],head_cut.normal[0],head_cut.normal[1],head_cut.normal[2]);
        recvx_system_frame_log("Native actor submitted: slot=%u id=%u draws=%u batches=%u textures=%u stream=%u lighting_batches=%u light_scale=0.5\n",
                enemy_index, actor.id, actor_draws, actor_batches, textures.count, active_stream, lighting_batches);
        if (trace_geometry) {
            geometry_clip_seen[pool_slot] = true;
            last_geometry_clip[pool_slot] = actor.motion_number;
        }
        if(!model_snapshot.finish())return reject_actor("snapshot");
        const auto *head_part = npc ? (npc->part.installed ? &npc->part : nullptr) :
            (cinematic_player && !cinematic_player->appearance_data ? recvx_monitor_player_hair() : nullptr);
        if (!wii_body && head_part && actor_draws && (view_context->part_flags & 4u) && count > 5u &&
            !(active.node_flags.values[1] & 8u) && (!use_mask || !(active.face_hierarchy->eval_flags[1] & 8u))) {
            // The script may already be driving model 4 on this actor. Keep
            // that original object and all its visibility/physics gates.
            const bool scripted = !npc && (head_part->flags & 0x80u) && head_part->enemy_room == runtime &&
                head_part->enemy_slot == pool_slot && head_part->link_node == 5u;
            if (scripted && (!head_part->enemy_identity_valid ||
                !recvx_room_actor_graph_link_parent_valid(runtime, head_part->enemy_identity, pool_slot))) return false;
            if (!scripted) {
                const RecvxCinematicHeadView head{pool_slot, actor.id, work, &entity_state,
                    replacement.scale, npc, pose.data(), enemy_index};
                if (!recvx_native_player_model_present(renderer, camera, room_fog, fog_state,
                        4u, false, UINT32_MAX, &head)) return false;
            }
        }
        total_draws += actor_draws; total_batches += actor_batches;
    }
    float dropped_axe[3];
    if(!enemy_objects && !diagnostic && !g_actor_morph_view && (view_context->part_flags&2u) &&
       recvx_room_axe_drop(runtime,dropped_axe,0)) {
        RecvxNativeCnkModelScope axe_scope(0x1b00000000ull,0,false);
        recvx::QuadRenderer::ShadowCasterScope dropped_caster(renderer,false);
        if(!recvx_native_axe(renderer,camera,room_fog,fog_state,nullptr,dropped_axe) ||
           !axe_scope.finish())return false;
    }
    if(!enemy_objects && !diagnostic && !g_actor_morph_view && (view_context->part_flags&2u) &&
       !recvx_native_ground_remains(renderer,camera,room_fog,fog_state,runtime))return false;
    recvx_system_frame_log("Native actors: draws=%u batches=%u vertices=%u indices=%u pose=%s clip=%lu frame=%lu actor=%lu face_deformation=pending events=pending\n",
            total_draws, total_batches, total_vertices, total_indices,
            diagnostic ? "diagnostic" : "runtime", clip, frame, actor_slot);
    return true;
}

bool render_player_hands(recvx::QuadRenderer &renderer,
                         const RecvxRoomCameraView &camera,
                         const recvx::RoomFog &fog, const RecvxRoomFogState *fog_state,
                         unsigned selected=2u, bool stored=false)
{
    RecvxSteveFinishView finish_view{};
    const bool finishing=recvx_room_steve_finish(recvx_monitor_room_runtime(),&finish_view)!=0;
    recvx::QuadRenderer::MotionScope motion(renderer,0x400000000ull);
    const auto *state = recvx_monitor_player_weapon_state();
    const bool body_visible = recvx_monitor_player_body_visible() != 0;
    if (!state || !state->initialized) return !stored;
    if (state->control_failed) return false;
    RecvxRoomObjectDrawContext context={};
    if (!recvx_monitor_object_draw_context(&context)) return false;
    if (renderer.source_target_active()) context.shoulder_main_view=0;
    if (!(context.part_flags&4u) || (!stored && !(context.part_flags&1u))) return true;
    char error[192] = {};
    unsigned batches = 0;
    unsigned lighting_batches = 0;
    const auto *view_context = recvx_monitor_model_draw_view_context();
    if (!view_context) {
        fprintf(stderr,"Native boundary failure: boundary=renderer.view-context caller=render_player_hands reason=completed-game-view-unavailable\n");
        return false;
    }
    const auto *room_runtime = recvx_monitor_room_runtime();
    const auto *player_resource = recvx_monitor_player_resource();
    if(selected>2u)return false;
    for (unsigned index=0;index<2u;++index) {
        if(selected<2u && index!=selected)continue;
        const auto &object=state->hands[index];
        const auto *hand = object.hand;
        if (!stored && (!(object.flags & 1u) || (object.model_flags & 1u))) continue;
        const bool linked=(object.flags&0x80u)!=0u;
        const bool object_linked=linked && object.object_room;
        if(finishing && (!linked || object_linked || object.enemy_room || !player_resource ||
           object.player!=player_resource || object.link_node!=9u+4u*index))continue;
        if (!stored && linked && !object.enemy_room && !object_linked && !body_visible) continue;
        /* Only a linked work reads its parent. Nonlinked Event scalar writes
         * remain authoritative; presentation never publishes a second status. */
        uint32_t draw_status=object.status_flags;
        uint32_t shadow_status=draw_status;
        if (linked) {
            uint32_t parent_status=0;
            if (recvx_player_weapon_parent_scalar(&object,room_runtime,
                0,recvx_monitor_player_draw_status(),1u,&parent_status)) return false;
            if(object_linked)parent_status=recvx_room_draw_parent_status(context.visibility,
                RECVX_ROOM_LINK_OBJECT,object.object_parent,0,parent_status);
            else if(object.enemy_room)parent_status=recvx_room_draw_parent_status(context.visibility,
                RECVX_ROOM_LINK_ENEMY,object.enemy_slot,object.enemy_identity.slot_generation,parent_status);
            draw_status=(draw_status&~0x01000000u)|(parent_status&0x01000000u);
            shadow_status=parent_status;
        }
        if(stored && linked && object.id>=1210u && !(context.part_flags&1u))continue;
        if ((draw_status&0x01000000u) && !context.sleep_count) continue;
        if ((context.game_flags&0x4000u) && (object.model_flags&0x40u)) continue;
        if (!recvx_room_object_cut_visible(&context,object.flags,object.hide)) continue;
        const auto *shadow_room=linked?object.enemy_room:nullptr;
        RecvxRoomActorParentPresentation shadow_parent={};
        if(shadow_room && recvx_room_actor_graph_parent_presentation(shadow_room,
            object.enemy_identity,&shadow_parent))return false;
        const auto shadow_owner=shadow_room?
            recvx::QuadRenderer::actor_shadow_group(shadow_parent.slot,shadow_parent.id):0x400000000ull;
        const float *shadow_anchor=!linked?object.position:
            (shadow_room?shadow_parent.position:
                (room_runtime?room_runtime->player_state.position:nullptr));
        const RecvxRoomObjectWork *shadow_work=nullptr;
        uint32_t shadow_count=0;
        bool replace_hand_mesh = false;
        const auto *npc = shadow_room && shadow_room == room_runtime && !object_linked ?
            recvx::story_cast::Session::find(shadow_parent.id) : nullptr;
        const auto *hand_owner = npc ? npc->resource.get() : player_resource;
        if (shadow_room && shadow_room == room_runtime && !object_linked &&
            hand_owner && hand_owner->appearance_data && object.player == player_resource &&
            (hand_owner->appearance_skinned_hands & (1u << index)) &&
            (npc || recvx_monitor_cinematic_player(shadow_parent.id, nullptr, nullptr) > 0) &&
            !recvx_room_actor_graph_morph_active(room_runtime, shadow_parent.slot)) {
            // Only the equipment root is the hand. Keep gun and prop children.
            const unsigned wrist = shadow_parent.id > 90u ? 18u : 9u;
            replace_hand_mesh = object.link_node == wrist + 4u * index;
        }
        if(!shadow_room && linked && !object_linked && object.player && object.player->model_count) {
            shadow_work=object.player->models[0].work;
            shadow_count=object.player->models[0].model.object_count;
            if (body_visible && object.player == player_resource && player_resource->appearance_data) {
                if (!shadow_work || object.link_node >= shadow_count ||
                    shadow_count != RECVX_PLAYER_BODY_JOINTS) return false;
                replace_hand_mesh = (player_resource->appearance_skinned_hands & (1u << index)) &&
                    object.link_node == (index == 0u ? 9u : 13u);
            }
        }
        // The imported skin includes both hands. Keep equipment children,
        // drops and object-to-object links on their original draw paths.
        if(linked && !object_linked && player_resource && object.player==player_resource) {
            const unsigned wrist=shadow_room && shadow_parent.id>90u?18u:9u;
            if(object.link_node==wrist+4u*index &&
               (shadow_room ? shadow_room==room_runtime &&
                    darkside::actor_parts(renderer,*shadow_room,shadow_parent.slot) :
                    body_visible && darkside::player_parts(renderer)))replace_hand_mesh=true;
        }
        const bool casts_character_shadow=!object_linked && (shadow_status&8u)==0u &&
            (!shadow_room || recvx::QuadRenderer::human_shadow_actor(shadow_parent.id));
        const float *shadow_root=!linked?object.matrix+12:(shadow_room?shadow_parent.root_matrix+12:
            (shadow_work && shadow_count && shadow_count<=256u?shadow_work[0].matrix+12:nullptr));
        RecvxNativeCnkModelScope model_snapshot(0x400000000ull,object.model_flags,
            hand && (hand->model.status&0x80u)!=0,casts_character_shadow,shadow_owner,shadow_anchor,shadow_root);
        recvx::QuadRenderer::ShadowCasterScope caster(renderer,casts_character_shadow,
            shadow_owner,shadow_anchor,shadow_root);
        if (!hand || !hand->geometry || !hand->pose || !hand->work) return false;
        if (!hand->model.object_count || hand->model.object_count>256u) return false;
        if (!hand->node_flags.values || hand->node_flags.count != hand->model.object_count) return false;
        /* Read the same material bytes written by entered source alpha. The
         * original decoded geometry is reusable only while bytes agree. */
        RecvxRoomResourceView material_view = {};
        if (!hand->material_data || recvx_effect_parse_mld(hand->material_data,
            hand->model.size, &material_view.model) ||
            material_view.model.object_count != hand->model.object_count ||
            material_view.model.object_offset != hand->model.object_offset) return false;
        material_view.data = hand->material_data;
        material_view.size = hand->model.size;
        const bool material_changed = std::memcmp(hand->material_data,
            hand->model.data, hand->model.size) != 0;
        static auto material_geometry = std::make_unique<RecvxRoomGeometry>();
        /* Actual hand O_WORK was evaluated once by the source ObjItm tick. */
        const RecvxRoomObjectWork *work=hand->work;
        RecvxRoomObjectWork detached[256];
        if(finishing) {
            if(!room_runtime || !recvx_native_steve_hand_pose(finish_view,room_runtime->player_state,
                *player_resource,*hand,index,detached))return false;
            work=detached;
        }
        const bool holding_axe=!index && !finishing && !shadow_room && !object_linked && linked &&
            state->installed_weapon==2u &&
            object.player==player_resource && object.link_node==9u && recvx_monitor_axe(1) && recvx::art::axe_mesh();
        if(holding_axe && !recvx_native_axe(renderer,camera,fog,fog_state,work[0].matrix,nullptr))return false;
        for (unsigned node = 0; node < hand->model.object_count; ++node) {
            if(holding_axe && node)continue;
            RecvxMldObjectView view = {};
            if (recvx_effect_mld_object(&hand->model, node, &view)) return false;
            if(finishing && finish_view.kind==1u && node!=0u)continue;
            if (view.model_offset == UINT32_MAX || (hand->node_flags.values[node] & 8u) ||
                (replace_hand_mesh && node == 0u)) continue;
            if (material_changed && recvx_room_decode_geometry(&material_view, node,
                material_geometry.get(), error, sizeof(error))) return false;
            const auto &geometry = material_changed ? *material_geometry : hand->geometry[node];
            const auto *hand_vertices=finishing && !node && finish_view.relaxed && geometry.vertex_count==43u?
                finish_view.relaxed[index]:geometry.vertices;
            const float *matrix = work[node].matrix;
            if (!render_hand_node(renderer, camera, fog, fog_state, view_context, room_runtime,
                    geometry, hand_vertices, matrix, 1.0f,
                    recvx::QuadRenderer::weapon_texture_slot + object.texture_first, hand->texture_count,
                    (object.model_flags & 8u) ? 0x2500u : 0x100u, 0,
                    (object.model_flags & 0x10u) && (view_context->state_flags & 2u),
                    false, batches, lighting_batches)) return false;
        }
        if(!model_snapshot.finish())return false;
    }
    recvx_system_frame_log("Native player hands submitted: batches=%u links=%u/%u owners=%s/%s lighting_batches=%u light_scale=0.5\n",
            batches,state->hands[0].link_node,state->hands[1].link_node,
            state->hands[0].enemy_room?"enemy":"player",
            state->hands[1].enemy_room?"enemy":"player",lighting_batches);
    return true;
}

#include "shoulder_hud.inc"
#ifdef RECVX_INPUT
#include "enemy_hud.inc"
#endif

struct MessageTextureCache
{
    ShoulderHud shoulder;
    WeaponSheet::Cache standalone_icons;
    // The map serial spans page changes. Keep both source images per device.
    recvx::art::Image map_source[2];
    unsigned map_language[2]={};
    uint64_t map_revision[2]={};
    recvx::art::Image death_source,death_art;
    RecvxUiTextTexture demo,map_prompts,battle_labels;
    bool battle_art_missing=false;

    bool draw_battle_cards(recvx::QuadRenderer &renderer,int selected,RecvxUiText heading=RecvxUiText::Battle)
    {
        using T=RecvxUiText;
        constexpr unsigned art=recvx::QuadRenderer::battle_cards_slot;
        constexpr unsigned labels=recvx::QuadRenderer::battle_labels_slot;
        constexpr T names[]={T::ThirdClassic,T::ThirdModern,T::FirstPerson};
        constexpr uint32_t gold=0xffffda8cu,white=0xffe7eef1u;
        if(!battle_art_missing && !renderer.texture_available(art)) {
            recvx::art::Image image;
            battle_art_missing=!recvx::art::battle_cards(image);
            if(!battle_art_missing && !renderer.texture_slot(art,image.width,image.height,
                    image.bytes.data(),image.bytes.size()))return false;
        }
        const auto panel=[&](float x,float y,float right,float bottom,uint32_t color) {
            return renderer.draw_solid({x,y,right,bottom,0,0,1,1,{1,1,1,1}},color,65535u);
        };
        // Full render target, including the wings outside the 640-wide UI.
        if(!renderer.draw_screen_fade(0xff081019u))return false;
        std::vector<RecvxUiLine> lines;
        const auto label=[&](T id,int x,int y,int width,unsigned pixels,uint32_t color) {
            lines.push_back({recvx_ui_text(id),x,y,width,36,pixels,color,true,true,600});
            recvx_ui_menu_style(lines.back(),id==heading?RecvxMenuRole::Title:RecvxMenuRole::Label);
        };
        label(heading,40,52,560,23,gold);
        for(int i=0;i<3;++i) {
            const int left=RECVX_CARD_LEFT+i*RECVX_CARD_PITCH;
            const float x=float(left),y=RECVX_CARD_TOP,right=x+RECVX_CARD_WIDTH,bottom=y+RECVX_CARD_HEIGHT;
            const bool active=i==selected;
            const uint32_t ink=active?gold:white;
            if(!panel(x,y,right,bottom,active?gold:0xff51606du) ||
               !panel(x+2,y+2,right-2,bottom-2,active?0xff2d2720u:0xff111b25u))return false;
            if(!battle_art_missing) {
                const float u=float(i)/3.0f,v=float(i+1)/3.0f;
                if(!renderer.select_texture(art) ||
                   !renderer.draw_ui_text({x+2,y+2,right-2,y+206,u,0,v,1,{1,1,1,1}},
                       active?0xffffffffu:0xffaab5bfu,65535u))return false;
            }
            if(!panel(x+2,y+206,right-2,y+207,active?gold:0xff51606du))return false;
            const bool compact=std::wstring_view(recvx_ui_text(names[i])).size()>15u;
            label(names[i],left,RECVX_CARD_TOP+212,RECVX_CARD_WIDTH,compact?14u:17u,ink);
            if(active && !panel(x+65,bottom+6,right-65,bottom+8,gold))return false;
        }

        recvx_ui_badge(lines,recvx_ui_prompt(recvx_game_pad_action_mask(2u)),109,426,30,24);
        recvx_ui_badge(lines,recvx_ui_prompt(recvx_game_pad_action_mask(3u)),139,426,30,24);
        label(T::MenuSelect,168,420,92,14,white);
        recvx_ui_badge(lines,recvx_ui_prompt(recvx_game_pad_action_mask(11u)),269,426,32,24);
        label(T::MenuConfirm,301,420,98,14,white);
        recvx_ui_badge(lines,recvx_ui_prompt(recvx_game_pad_action_mask(12u)),408,426,32,24);
        label(T::MenuBack,440,420,98,14,white);
        return recvx_ui_text_draw(renderer,labels,battle_labels,lines);
    }
    RecvxGameTextPresenter text;
    uint64_t generation = 0;
    bool uploaded[4] = {};

    bool prepare(recvx::QuadRenderer &renderer)
    {
        const uint64_t current = recvx_monitor_effect_generation();
        if (!current) return false;
        if (generation != current) {
            generation = current;
            for (bool &ready : uploaded) ready = false;
        }
        bool complete = true;
        for (unsigned slot = 0; slot < 4; ++slot)
            complete = complete && uploaded[slot] &&
                renderer.texture_available(recvx::QuadRenderer::message_texture_slot + slot);
        if (complete) return true;
        LARGE_INTEGER frequency = {}, begin = {}, end = {};
        QueryPerformanceFrequency(&frequency);
        QueryPerformanceCounter(&begin);
        unsigned prepared = 0;
        for (unsigned slot = 0; slot < 4; ++slot) {
            const unsigned gpu_slot = recvx::QuadRenderer::message_texture_slot + slot;
            if (uploaded[slot] && renderer.texture_available(gpu_slot)) continue;
            uint32_t width = 0, height = 0;
            if (!recvx_monitor_font_texture(slot, nullptr, 0, &width, &height) ||
                !width || !height || width > 1024u || height > 1024u) return false;
            std::vector<uint8_t> pixels(static_cast<size_t>(width) * height * 4u);
            if (!recvx_monitor_font_texture(slot, pixels.data(), pixels.size(), &width, &height) ||
                !renderer.texture_slot(gpu_slot, width, height, pixels.data(), pixels.size())) return false;
            uploaded[slot] = true;
            ++prepared;
        }
        if (prepared) {
            QueryPerformanceCounter(&end);
            fprintf(stderr, "Native message font cache: generation=%llu pages=%u prepare_ms=%.3f owner=renderer-session\n",
                static_cast<unsigned long long>(current), prepared,
                1000.0 * (end.QuadPart - begin.QuadPart) / frequency.QuadPart);
        }
        return true;
    }
};

bool render_message(recvx::QuadRenderer &renderer, MessageTextureCache &fonts,
                    const RecvxMessageDrawList *draw = nullptr, float offset_x = 0,
                    bool clip_file_canvas = false,
                    RecvxGameTextLayout layout = RecvxGameTextLayout::Source,
                    float document_scroll_x = 0)
{
    if (!draw) draw = recvx_monitor_message_draws();
    if(!draw || !draw->count) return true;
    if(draw->count>RECVX_MESSAGE_MAX_GLYPHS) return false;
    bool replaced[RECVX_MESSAGE_MAX_GLYPHS]={};
    if(!recvx_game_text_draw(renderer,fonts.text,*draw,offset_x,
            clip_file_canvas,replaced,layout,document_scroll_x))return false;
    bool symbols=false;
    for(unsigned i=0;i<draw->count;++i)symbols|=!replaced[i];
    if(symbols && !fonts.prepare(renderer)) return false;
    for(unsigned i=0;i<draw->count;++i) {
        if(replaced[i])continue;
        RecvxMessageFontPolygon polygon={};
        if(recvx_message_font_polygon_style(&draw->glyphs[i],&draw->styles[i],&polygon)!=RECVX_MESSAGE_OK)return false;
        const auto &a=polygon.vertices[0],&b=polygon.vertices[2];
        // Existing GS endpoint conversion consumes original font polygon UVs.
        recvx::Quad quad={a.x+offset_x,a.y,b.x+offset_x,b.y,(float(a.u)+0.5f)/256.0f,
            (float(a.v)+0.5f)/256.0f,(float(b.u)+0.25f)/256.0f,(float(b.v)+0.25f)/256.0f,{1,1,1,1}};
        if (clip_file_canvas) {
            // PageScroll parks text outside the PS2 640x480 canvas during
            // its source wait. The wider PC target must not expose it there.
            if (!std::isfinite(quad.left) || !std::isfinite(quad.right) ||
                !std::isfinite(quad.top) || !std::isfinite(quad.bottom)) return false;
            if (quad.right<=0 || quad.left>=640 || quad.bottom<=0 || quad.top>=480) continue;
            const float du=(quad.u1-quad.u0)/(quad.right-quad.left),
                dv=(quad.v1-quad.v0)/(quad.bottom-quad.top);
            if (quad.left<0) {quad.u0-=quad.left*du;quad.left=0;}
            if (quad.right>640) {quad.u1-=(quad.right-640)*du;quad.right=640;}
            if (quad.top<0) {quad.v0-=quad.top*dv;quad.top=0;}
            if (quad.bottom>480) {quad.v1-=(quad.bottom-480)*dv;quad.bottom=480;}
        }
        if(!renderer.select_texture(recvx::QuadRenderer::message_texture_slot+polygon.texture_slot) ||
           !renderer.draw_message(quad,polygon.argb)) return false;
    }
    return true;
}


/* Source task14 publishes one value snapshot; this pass owns no controller,
 * room camera, follow/framing or resource lifetime beyond synchronous draw. */
bool render_gameover(recvx::QuadRenderer &renderer,MessageTextureCache &fonts)
{
    static RecvxUiTextTexture text;
    const auto *draw=recvx_monitor_gameover_draw();
    if(!draw) {
        if(fonts.death_source.width) {
            fonts.death_source={};
            fonts.death_art={};
        }
        if(!text.key.empty()) {
            if(!renderer.release_texture(recvx::QuadRenderer::gameover_text_texture_slot))return false;
            text={};
        }
        return true;
    }
    const auto refuse=[&](const char *reason) {
        std::fprintf(stderr,"Native boundary detail: boundary=gameover.draw reason=%s generation=%llu strips=%u retry=%u\n",
            reason,static_cast<unsigned long long>(draw->generation),draw->count/32u,draw->retry_prompt);
        return false;
    };
    if(draw->count>480u || draw->count%32u || draw->retry_prompt>1u ||
       draw->retry_cursor>1u || draw->retry_selected>1u)return refuse("snapshot-shape");
    if(draw->count) {
        recvx::TextureLease lease;
        // SYSTEM textures belong to the existing registry, not room_models.
        // This synchronous overlay keeps no GPU borrower across room retirement.
        uint32_t width=0,height=0;RecvxTextureAddressMode address=RECVX_TEXTURE_ADDRESS_CLAMP;
        if(!recvx_monitor_effect_texture_address_mode(4u,&address) ||
           !recvx_monitor_effect_texture(4u,nullptr,0,&width,&height) || !width || !height)return refuse("system-texture4-owner");
        std::vector<uint8_t> rgba(static_cast<size_t>(width)*height*4u);
        if(!recvx_monitor_effect_texture(4u,rgba.data(),rgba.size(),&width,&height))return refuse("system-texture4-decode");
        // SYSTEM[1] slot 4 is the YOU DIED graphic. Only cache the CPU
        // overlay for this screen. Keep its animated grid and GPU lease local.
        recvx::TexturePixels image{width,height,rgba.data(),rgba.size(),static_cast<uint8_t>(address)};
        auto &original=fonts.death_source;
        if(original.width!=width || original.height!=height || original.bytes!=rgba) {
            fonts.death_art={};
            recvx::art::atlas("gameover",image,fonts.death_art);
            original={std::move(rgba),width,height};
        } else if(fonts.death_art.width) {
            image=fonts.death_art.view();
            image.address_mode=static_cast<uint8_t>(address);
        }
        if(!renderer.texture_lease_create(image,lease) ||
           !renderer.texture_lease_bind(lease,recvx::QuadRenderer::effect_texture_slot))return refuse("system-texture4-upload");
        const float white[]={1,1,1,1};
        const float distance=320.0f/std::tan(11832.0f*3.14159265358979323846f/65536.0f);
        // bhInitGameOver leaves pt.z=0 until case1 writes gv->pz. Case10
        // still submits that grid: njClipZ(-2,-20000) clips it normally.
        // Keep camera-space vertices through homogeneous GPU clipping; CPU
        // division at z=0 must not turn the explosion phase into a failure.
        // Row-vector D3D projection: w=-z, near -> 0, far -> w.
        const float near_z=2.0f,far_z=20000.0f;
        const float projection[]={distance/320.0f,0,0,0,0,distance/240.0f,0,0,
            0,0,far_z/(near_z-far_z),-1,0,0,near_z*far_z/(near_z-far_z),0};
        uint16_t indices[90]={};
        for(unsigned i=0;i<30u;++i) {
            indices[i*3]=uint16_t(i+(i&1u));indices[i*3+1]=uint16_t(i+1u-(i&1u));indices[i*3+2]=uint16_t(i+2u);
        }
        for(unsigned strip=0;strip<draw->count;strip+=32u) {
            recvx::RoomVertex vertices[32]={};
            for(unsigned i=0;i<32u;++i) {
                const auto &v=draw->vertices[strip+i];
                if(!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z) ||
                   !std::isfinite(v.u) || !std::isfinite(v.v))return refuse("nonfinite-grid");
                auto &out=vertices[i];out.x=v.x*1.174f;
                out.y=v.y;out.z=v.z;
                out.u=v.u;out.v=v.v;
                out.tint[0]=float((v.color>>16)&255u)/255.0f;out.tint[1]=float((v.color>>8)&255u)/255.0f;
                out.tint[2]=float(v.color&255u)/255.0f;out.tint[3]=float(v.color>>24)/255.0f;
            }
            if(!renderer.draw_room(vertices,32,indices,90,projection,white,
                recvx::QuadRenderer::effect_texture_slot,true,true,nullptr,nullptr,false,
                recvx::QuadRenderer::TextureAlphaRange::Byte128,false,false))return refuse("grid-submit");
        }
    }
    if(draw->retry_prompt) {
        // Fixed 24px ordinary font and 4:3-safe centered choice cells. Each
        // complete label is centered by the shared shaped-text rasterizer.
        // Source alpha controls the whole prompt; its arrow blinks separately.
        std::vector<RecvxUiLine> lines;
        const auto label=[&](std::wstring value,int x,int y,int width,uint32_t color) {
            RecvxUiLine line{std::move(value),x,y,width,36,24,color,true};
            recvx_ui_menu_style(line,y==202?RecvxMenuRole::Body:RecvxMenuRole::Button);
            lines.push_back(std::move(line));
        };
        label(recvx_ui_text(RecvxUiText::RetryConfirm),100,202,440,draw->retry_argb);
        label(recvx_ui_text(RecvxUiText::Yes),224,238,96,draw->retry_argb);
        label(recvx_ui_text(RecvxUiText::No),336,238,96,draw->retry_argb);
        const auto badge=[&](unsigned action,int x) {
            const auto button=recvx_ui_prompt(recvx_game_pad_action_mask(action));
            if(button.label.empty())return;
            recvx_ui_badge(lines,button,x,285,38,26);
            lines.back().color=draw->retry_argb;
        };
        badge(2,182);badge(3,222);badge(11,356);
        lines.push_back({recvx_ui_text(RecvxUiText::MenuSelect),244,283,104,30,15,draw->retry_argb,false,true,600});
        recvx_ui_menu_style(lines.back(),RecvxMenuRole::Button);
        lines.push_back({recvx_ui_text(RecvxUiText::MenuConfirm),378,283,120,30,15,draw->retry_argb,false,true,600});
        recvx_ui_menu_style(lines.back(),RecvxMenuRole::Button);
        if(!recvx_ui_text_draw(renderer,recvx::QuadRenderer::gameover_text_texture_slot,text,lines))
            return refuse("retry-text");
        if(draw->retry_cursor) {
            // The original atlas owns the arrow symbol. Move only its anchor
            // to the localized choice cell; no extra Unicode glyph required.
            const auto &p=draw->retry_arrow;const auto &a=p.vertices[0],&b=p.vertices[2];
            const float x=212.0f+float(draw->retry_selected)*112.0f;
            const recvx::Quad q={x,246.0f,x+b.x-a.x,246.0f+b.y-a.y,
                (float(a.u)+0.5f)/256.0f,(float(a.v)+0.5f)/256.0f,
                (float(b.u)+0.25f)/256.0f,(float(b.v)+0.25f)/256.0f,{1,1,1,1}};
            if(!fonts.prepare(renderer) ||
               !renderer.select_texture(recvx::QuadRenderer::message_texture_slot+p.texture_slot) ||
               !renderer.draw_message(q,p.argb))return refuse("retry-cursor");
        }
    }
    return true;
}

#ifdef RECVX_MOVIE_DECODER
bool play_native_title_pv(HWND window, RecvxDisc &disc, recvx::QuadRenderer &renderer,
                          bool smoke, bool skip_movie, bool *skipped)
{
    if (skipped) *skipped = smoke || skip_movie;
    if (smoke || skip_movie)
    {
        fprintf(stderr, "Native title PV: skipped (%s)\n", smoke ? "smoke" : "requested");
        return true;
    }
    recvx_movie_runtime_reset();
    recvx_movie_runtime_bind_present([](void *context, const unsigned char *rgba, size_t bytes,
                                       int64_t pts, uint64_t samples) -> int
    {
        auto &backend = *static_cast<recvx::QuadRenderer *>(context);
        std::string error;
        unsigned width=0,height=0;
        if (recvx_movie_runtime_dimensions(&width,&height) ||
            !recvx::draw_movie_frame(backend,rgba,bytes,width,height,error,nullptr,0,
                recvx_movie_runtime_hd()!=0,recvx_movie_runtime_aspect()))
        {
            fprintf(stderr, "Native title PV draw failed: %s\n", error.c_str());
            return -1;
        }
        bool occluded = false;
        if (!backend.present(occluded)) return -1;
#ifndef RECVX_DISTRIBUTION
        fprintf(stderr, "Native title PV present: pts=%lld audio_samples=%llu occluded=%u\n",
                static_cast<long long>(pts), static_cast<unsigned long long>(samples),
                unsigned(occluded));
#else
        (void)pts;
        (void)samples;
#endif
        return occluded ? 0 : 1;
    }, &renderer);
    if (recvx_movie_runtime_prepare(&disc, 16, 0, recvx_game_sound_movie_handoff) != 0)
    {
        fprintf(stderr, "Native title PV prepare required: %s\n", recvx_movie_runtime_error());
        recvx_movie_runtime_bind_present(nullptr, nullptr);
        recvx_movie_runtime_reset();
        return false;
    }
    StartupMovieInput movie_input;
    bool starting=true;
    int tick=0;
    while(tick==0)
    {
        bool skip=false;
        const bool ok=pump() && movie_input.poll(window,nullptr,skip);
        if(!ok || skip)
        {
            const bool cancelled=recvx_movie_runtime_cancel()==0;
            if(!cancelled)
                fprintf(stderr,"Native title PV cancel required: %s\n",recvx_movie_runtime_error());
            recvx_movie_runtime_bind_present(nullptr,nullptr);
            recvx_movie_runtime_reset();
            if(!ok || !cancelled)return false;
            if(skipped)*skipped=true;
            return true;
        }
        if(starting) {
            const int start=recvx_movie_runtime_start();
            if(start<0) {
                fprintf(stderr,"Native title PV start required: %s\n",recvx_movie_runtime_error());
                recvx_movie_runtime_cancel();
                recvx_movie_runtime_bind_present(nullptr,nullptr);
                recvx_movie_runtime_reset();
                return false;
            }
            starting=start==1;
        } else tick=recvx_movie_runtime_tick();
        Sleep(1);
    }
    if (tick < 0 || recvx_movie_runtime_finish() != 0)
    {
        fprintf(stderr, "Native title PV finish required: %s\n", recvx_movie_runtime_error());
        recvx_movie_runtime_cancel();
        recvx_movie_runtime_bind_present(nullptr, nullptr);
        recvx_movie_runtime_reset();
        return false;
    }
    recvx_movie_runtime_bind_present(nullptr, nullptr);
    fprintf(stderr, "Native title PV complete: movie=16\n");
    return true;
}
#endif

bool render_lighter_effect(recvx::QuadRenderer &renderer, const RecvxRoomCameraView &camera,
                           bool sample)
{
    static uint64_t uploaded_generation = 0;
    const RecvxEffectInstance *effect = recvx_monitor_lighter_effect();
    if (!effect) {
        if (!recvx_monitor_effect_generation() && uploaded_generation) {
            if (!renderer.release_texture(recvx::QuadRenderer::lighter_texture_slot)) return false;
            uploaded_generation = 0;
        }
        return true;
    }
    if (effect->id != 9u || (effect->type != 1u && effect->type != 2u) || effect->texture_id != 8 ||
        effect->blend_source != 8u || effect->blend_destination != 6u) return false;
    const auto *runtime = recvx_monitor_room_runtime();
    const unsigned event_camera = runtime && runtime->event_camera_active ?
        runtime->event_camera_controller.camera_number : UINT32_MAX;
    const unsigned event_key = runtime && runtime->event_camera_active ?
        runtime->event_camera_controller.keyframe_number : UINT32_MAX;
    static unsigned captured_camera = UINT32_MAX, captured_key = UINT32_MAX;
    wchar_t *capture_stem = nullptr;
    size_t capture_length = 0;
    native_capture_env(&capture_stem, &capture_length, L"RECVX_FLAME_CAPTURE_STEM");
    const bool capture = capture_stem && *capture_stem && effect->type == 1u &&
        event_camera != UINT32_MAX &&
        (captured_camera != event_camera || captured_key != event_key);
    const std::wstring capture_path = capture ? capture_stem : L"";
    free(capture_stem);
    if (capture) sample = true;
    uint32_t width = 0, height = 0, source_slot = 0;
    if (!recvx_monitor_lighter_texture(nullptr, 0, &width, &height, &source_slot)) return false;
    const uint64_t generation = recvx_monitor_effect_generation();
    if (!generation) return false;
    if (uploaded_generation != generation) {
        std::vector<uint8_t> rgba(static_cast<size_t>(width) * height * 4u);
        if (!recvx_monitor_lighter_texture(rgba.data(), rgba.size(), &width, &height, &source_slot) ||
            !renderer.texture_slot(recvx::QuadRenderer::lighter_texture_slot,
                width, height, rgba.data(), rgba.size())) return false;
        uploaded_generation = generation;
        fprintf(stderr, "Native lighter texture published: generation=%llu source_slot=%u\n",
            static_cast<unsigned long long>(generation), source_slot);
    }
    recvx::RoomVertex vertices[4] = {};
    // bhDrawTrsEffect3D clears the model-view rotation for flags0x100000.
    // Transposed rigid view rotation expresses that camera-facing quad in world space.
    for (unsigned corner = 0; corner < 4; ++corner) {
        float world[3];
        const float x = effect->quad_position[corner][0] * effect->scale[0];
        const float y = effect->quad_position[corner][1] * effect->scale[1];
        for (unsigned axis = 0; axis < 3; ++axis)
            world[axis] = effect->position[axis] + x * camera.view_matrix[axis * 4] +
                y * camera.view_matrix[axis * 4 + 1];
        vertices[corner] = {world[0], world[1], world[2], 0, 0, 1,
            effect->quad_uv[corner][0], effect->quad_uv[corner][1]};
    }
    const uint16_t indices[6] = {0, 1, 2, 2, 1, 3};
    const float color[4] = {224.0f/255.0f, 224.0f/255.0f, 224.0f/255.0f, 1};
    if (capture) {
        float min_sx=640, min_sy=480, max_sx=0, max_sy=0, min_depth=1, max_depth=0;
        fprintf(stderr, "Native flame projection: camera=%u key=%u vertices=",
            event_camera, event_key);
        for (unsigned corner=0; corner<4; ++corner) {
            float clip[4]={0};
            for (unsigned component=0; component<4; ++component)
                clip[component]=vertices[corner].x*camera.view_projection[component]+
                    vertices[corner].y*camera.view_projection[4+component]+
                    vertices[corner].z*camera.view_projection[8+component]+
                    camera.view_projection[12+component];
            if (clip[3] != 0 && std::isfinite(clip[3])) {
                const float sx=(clip[0]/clip[3]*0.5f+0.5f)*640.0f;
                const float sy=(1.0f-(clip[1]/clip[3]*0.5f+0.5f))*480.0f;
                const float depth=clip[2]/clip[3];
                min_sx=(std::min)(min_sx,sx);max_sx=(std::max)(max_sx,sx);
                min_sy=(std::min)(min_sy,sy);max_sy=(std::max)(max_sy,sy);
                min_depth=(std::min)(min_depth,depth);max_depth=(std::max)(max_depth,depth);
                fprintf(stderr,"%s%.3f,%.3f,%.3f",corner?" ":"",sx,sy,depth);
            }
        }
        fprintf(stderr," screen=%.1f,%.1f..%.1f,%.1f depth=%.3f..%.3f\n",
            min_sx,min_sy,max_sx,max_sy,min_depth,max_depth);
    }
    RoomReadbackPixels before(sample);
    if (sample && !renderer.readback(before.data(), before.size())) return false;
    if (!renderer.draw_room(vertices, 4, indices, 6, camera.view_projection, color,
            recvx::QuadRenderer::lighter_texture_slot, true, true, nullptr, nullptr, false)) return false;
    if (sample) {
        RoomReadbackPixels after(sample);
        if (!renderer.readback(after.data(), after.size())) return false;
        unsigned changed = 0;
        unsigned min_x=640, min_y=480, max_x=0, max_y=0;
        for (size_t i = 0; i < after.size(); i += 4)
            if (memcmp(before.data() + i, after.data() + i, 3)) {
                ++changed;
                const unsigned x=unsigned(i/4)%640u, y=unsigned(i/4)/640u;
                min_x=(std::min)(min_x,x);max_x=(std::max)(max_x,x);
                min_y=(std::min)(min_y,y);max_y=(std::max)(max_y,y);
            }
        fprintf(stderr, "Native lighter isolated GPU pixels: changed=%u texture_source_slot=%u uv_frame=%u type=%u camera=%u blend=host-approximation\n",
            changed, source_slot, effect->animation_index, effect->type, camera.cut_index);
        if (capture) {
            for (unsigned pass=0; pass<2; ++pass) {
                wchar_t path[1024]={};
                if(swprintf_s(path,L"%ls_camera%u_key%u_%ls.ppm",capture_path.c_str(),
                    event_camera,event_key,pass?L"after":L"before")<0)return false;
                if(GetFileAttributesW(path)!=INVALID_FILE_ATTRIBUTES)continue;
                FILE *file=nullptr;
                if(_wfopen_s(&file,path,L"wb") || !file)return false;
                const auto &pixels=pass?after:before;
                bool saved=fprintf(file,"P6\n640 480\n255\n")>0;
                for(size_t p=0;saved && p<pixels.size();p+=4)
                    saved=fwrite(pixels.data()+p,1,3,file)==3;
                saved=fclose(file)==0 && saved;
                if(!saved)return false;
            }
            fprintf(stderr,"Native flame capture: camera=%u key=%u changed=%u bounds=%u,%u..%u,%u "
                "position=%.4f,%.4f,%.4f scale=%.4f,%.4f uv=%u scope=incremental-device-pixels\n",
                event_camera,event_key,changed,min_x,min_y,max_x,max_y,
                effect->position[0],effect->position[1],effect->position[2],
                effect->scale[0],effect->scale[1],effect->animation_index);
            captured_camera=event_camera;captured_key=event_key;
        }
    }
    return true;
}

bool render_effects_2d(RecvxNativeRoomEffectPresenter &owner)
{
    const unsigned count=recvx_monitor_effect_2d_draws(nullptr,0);
    if(count==UINT32_MAX || count>RECVX_EFFECT_INSTANCE_CAPACITY)return false;
    std::vector<RecvxEffect2DDraw> draws(count);
    if(recvx_monitor_effect_2d_draws(draws.data(),count)!=count)return false;
    return recvx_native_room_effect_2d_present(owner,recvx_monitor_room_generation(),draws.data(),count);
}

bool render_effects_3d(RecvxNativeRoomEffectPresenter &owner, const RecvxRoomCameraView &camera,
    const recvx::SceneProjectionSample &scene_sample,
    const RecvxEffect3DPresentation *frozen_presentation=nullptr)
{
    const unsigned count = recvx_monitor_effect_3d_draws(nullptr, 0, nullptr);
    const auto reject=[count](const char *reason,unsigned result) {
        fprintf(stderr,"Native boundary failure: boundary=effect.3d.collect caller=render_effects_3d "
            "reason=%s generation=%llu count=%u result=%u\n",reason,
            static_cast<unsigned long long>(recvx_monitor_room_generation()),count,result);
        return false;
    };
    if(count==UINT32_MAX)return reject("query",count);
    RecvxEffect3DPresentation presentation{};
    const auto *view=recvx_monitor_draw_view_context();
    if(!owner.renderer || !view)return reject("view-owner",0u);
    if(frozen_presentation)presentation=*frozen_presentation;
    else if(!recvx_monitor_effect_packets_prepared(view) &&
       !owner.renderer->source_effect_clip(scene_sample,presentation.scale,presentation.shift))return reject("scene-clip",0u);
    std::vector<RecvxEffect3DDraw> draws(count);
    const unsigned filled=recvx_monitor_effect_3d_draws(draws.data(),count,&presentation);
    if(filled!=count)return reject("fill",filled);
    return recvx_native_room_effect_present(owner, recvx_monitor_room_generation(), draws.data(), count, camera);
}

bool render_effects_custom(RecvxNativeRoomEffectPresenter &owner,const RecvxRoomCameraView &camera)
{
    const unsigned count=recvx_monitor_effect_custom_draws(nullptr,0);
    if(count==UINT32_MAX)return false;
    std::vector<RecvxEffect3DDraw> draws(count);
    if(recvx_monitor_effect_custom_draws(draws.data(),count)!=count)return false;
    return recvx_native_room_effect_present(owner,recvx_monitor_room_generation(),draws.data(),count,camera);
}

bool effect_model_vertices(const RecvxRoomGeometry &mesh,const float *matrix,const float (*posed)[8],
    const RecvxRoomCameraView &camera,const recvx::RoomFog &fog,const RecvxRoomFogState *fog_state,
    recvx::cnk::NodeScratch &node_scratch, char *error, size_t error_size)
{
    if (!node_scratch.begin(mesh)) return false;
    auto *vertices = node_scratch.positions();
    // 残像和模型特效在提交首批之前就要完成全部顶点的采雾检查。
    for (unsigned i = 0; i < mesh.vertex_count; ++i) {
        auto &v = vertices[i];
        if (posed) {
            const auto &saved = posed[i];
            v = {saved[0], saved[1], saved[2], saved[4], saved[5], saved[6]};
        } else {
            v = recvx::cnk::rigid(mesh.vertices[i], matrix);
        }
        if (!recvx::cnk::sample_fog(v, camera, fog_state, fog.enabled, error, error_size)) return false;
    }
    return true;
}

bool render_afterimages(recvx::QuadRenderer &renderer, const RecvxRoomResourceView &resource,
    const RecvxRoomCameraView &camera, const RecvxMonitorDrawViewContext &view,
    const recvx::RoomFog &fog, const RecvxRoomFogState *fog_state)
{
    if(!(view.part_flags&0x10u))return true;
    const auto *room=recvx_monitor_room_runtime();
    std::array<RecvxRoomAfterimageView,512> images{};
    const unsigned count=recvx_room_actor_graph_afterimages(room,images.data(),
        static_cast<unsigned>(images.size()));
    if(count>images.size() || (count && (!room || view.generation!=room->actor_graph_generation)))
        return false;
    if(!count)return true;
    recvx::QuadRenderer::ShadowCasterScope shadow(renderer,false);
    static RecvxNativeRoomGeometryCache geometry;
    RecvxNativeRoomGeometryCache::Model *checked_model=nullptr;
    static thread_local recvx::cnk::NodeScratch node_scratch;
    char error[192]={};
    const auto scratch=recvx::QuadRenderer::effect_texture_slot;
    /* bhDraw136 uses white simple lighting, with light direction in view
     * space. The packet service still owns depth, fog and texture leases. */
    recvx::RoomLighting lighting{};
    for(unsigned axis=0;axis<3u;++axis) {
        lighting.ambient[axis]=0.8f;
        lighting.directional_rgb[axis]=1.0f;
        lighting.direction[axis]=-0.3f*camera.view_matrix[axis*4u+1u]-
            0.7f*camera.view_matrix[axis*4u+2u];
    }
    for(float axis:lighting.direction)if(!std::isfinite(axis))return false;
    for(unsigned n=0;n<count;++n) {
        const auto &image=images[n];
        RecvxRoomResourceView model_resource=resource;
        unsigned stream;
        if(image.object_parent) {
            int present=0;
            if(recvx_room_entity_model_view(room,0,image.record,&model_resource.model,
                   &present,error,sizeof(error)) || !present ||
               recvx_room_entity_texture_stream(room,0,image.record,&stream,error,sizeof(error)))
                return false;
        } else {
            const auto &model=room->enemy_models[image.record].models[image.model];
            RecvxMldBlockView texture_model{};
            if(model.offset>resource.size || model.size>resource.size-model.offset ||
               recvx_effect_parse_mld(resource.data+model.offset,model.size,&model_resource.model) ||
               recvx_room_enemy_texture_stream(room,image.record,image.model,&stream,&texture_model,error,sizeof(error)))
                return false;
        }
        const auto *mesh=geometry.get(view.generation,model_resource,image.node,error,sizeof(error),checked_model);
        if(!mesh || (image.vertices && mesh->vertex_count!=image.vertex_count) ||
           !effect_model_vertices(*mesh,image.matrix,image.vertices,camera,fog,fog_state,
               node_scratch,error,sizeof(error)))return false;
        for(unsigned b=0;b<mesh->batch_count;++b) {
            const auto &batch=mesh->batches[b];
            const bool textured=recvx_room_primitive_textured(batch.primitive_opcode)!=0;
            if(textured && ((batch.texture_word&0x2000u) || (batch.texture_word>>14)>1u ||
                !renderer.room_model_texture_bind(view.generation,stream,batch.texture_word&0xfffu,scratch)))
                return false;
            const unsigned color=batch.diffuse_bgra;
            RecvxNativeCnkMaterial material{};
            material.color[0]=float((color>>16)&255u)/255.0f;
            material.color[1]=float((color>>8)&255u)/255.0f;
            material.color[2]=float(color&255u)/255.0f;
            material.color[3]=float(image.alpha)/128.0f;
            material.texture_slot=textured?static_cast<int>(scratch):-1;
            material.linear=(batch.texture_word>>14)!=0;
            material.fog=&fog;
            material.lighting=&lighting;
            /* The textured Simple/Single strips use the direct CNK path.
             * Deferred strips still carry the packet depth contract. */
            material.source_control_flags=0x800u;
            material.source_strip_flags=0x0a;
            material.source_draw_type=3;
            if (!node_scratch.expand(*mesh, b, nullptr)) return false;
            if(!recvx_native_cnk_packet_present(renderer,*mesh,b,node_scratch.corners(),batch.index_count,
                camera,view,material))return false;
        }
    }
    return true;
}

bool render_effect_models(recvx::QuadRenderer &renderer,const RecvxRoomResourceView &resource,
    const RecvxRoomCameraView &camera,const RecvxMonitorDrawViewContext &view,
    const recvx::RoomFog &fog,const RecvxRoomFogState *fog_state)
{
    if(!(view.part_flags&0x10u))return true;
    const auto *room=recvx_monitor_room_runtime();
    std::array<RecvxRoomEffectModelView,RECVX_EFFECT_INSTANCE_CAPACITY> models{};
    const unsigned count=recvx_room_actor_graph_effect_models(room,view.game_flags,models.data(),
        static_cast<unsigned>(models.size()));
    if(count>models.size() || (count && (!room || view.generation!=room->actor_graph_generation)))
        return false;
    if(!count)return true;
    recvx::QuadRenderer::ShadowCasterScope shadow(renderer,false);
    static RecvxNativeRoomGeometryCache geometry;
    RecvxNativeRoomGeometryCache::Model *checked_model=nullptr;
    static thread_local recvx::cnk::NodeScratch node_scratch;
    constexpr unsigned scratch=recvx::QuadRenderer::effect_texture_slot;
    float view_forward[3]={camera.view_matrix[2],camera.view_matrix[6],camera.view_matrix[10]};
    const auto facing=[](void *context,uint32_t,const recvx::RoomVertex triangle[3],
        std::vector<recvx::RoomVertex> &output)->bool {
        const auto *forward=static_cast<const float *>(context);
        unsigned away=0;
        for(unsigned i=0;i<3u;++i)
            if((triangle[i].nx*forward[0]+triangle[i].ny*forward[1])+triangle[i].nz*forward[2]>0.0f)++away;
        if(away!=3u)output.insert(output.end(),triangle,triangle+3u);
        return true;
    };
    char error[192]={};
    unsigned batches=0;
    for(unsigned n=0;n<count;++n) {
        const auto &draw=models[n];
        RecvxRoomResourceView live=resource;
        if(recvx_room_actor_graph_model_resource(room,room->enemy_pool_slot[draw.record],draw.model,&live))
            return false;
        const auto *mesh=geometry.get(view.generation,live,draw.node,error,sizeof(error),checked_model);
        if(!mesh || !mesh->batch_count || !effect_model_vertices(*mesh,draw.matrix,nullptr,camera,
            fog,fog_state,node_scratch,error,sizeof(error))) {
            fprintf(stderr,"Native effect364 model refused: record=%u model=%u node=%u reason=%s\n",
                draw.record,draw.model,draw.node,error);
            return false;
        }
        unsigned texture_filter=draw.linear;
        for(unsigned b=0;b<mesh->batch_count;++b) {
            const auto &batch=mesh->batches[b];
            const bool textured=recvx_room_primitive_textured(batch.primitive_opcode)!=0;
            // A texture chunk can retain the currently selected filter.
            if(textured && !(batch.texture_word&0x2000u))texture_filter=batch.texture_word>>14;
            if(textured && (texture_filter>1u || !renderer.room_model_texture_bind(
                view.generation,draw.texture_stream,batch.texture_word&0xfffu,scratch))) {
                fprintf(stderr,"Native effect364 texture refused: record=%u model=%u batch=%u stream=%u word=0x%04x filter=%u\n",
                    draw.record,draw.model,b,draw.texture_stream,unsigned(batch.texture_word),texture_filter);
                return false;
            }
            const unsigned color=batch.diffuse_bgra;
            RecvxNativeCnkMaterial material{};
            material.color[0]=float((color>>16)&255u)/255.0f;
            material.color[1]=float((color>>8)&255u)/255.0f;
            material.color[2]=float(color&255u)/255.0f;
            material.color[3]=float(color>>24)/255.0f;
            material.texture_slot=textured?static_cast<int>(scratch):-1;
            material.linear=texture_filter!=0u;
            material.fog=&fog;
            material.additive=batch.material_blend==0x21u;
            material.alpha_depth_write=true;
            material.source_draw_type=1; // njCnkSimpleMultiDrawModel.
            recvx::RoomLighting lighting{};
            if(view.light.valid && recvx_native_material_uses_lighting(batch.primitive_opcode,batch.strip_flags)) {
                // The original callback's Simple light setters write the single-light slot.
                // SimpleMulti still reads the existing room/half-light publication and ambient.
                if(!recvx_native_material_lighting(view.light,room->state,batch.ambient_bgra,
                    room->state.ambient_room,1.0f,lighting))return false;
                material.lighting=&lighting;
            }
            material.filter_legacy_only=true;
            if (!node_scratch.expand(*mesh, b, nullptr)) return false;
            if(!recvx_native_cnk_packet_present(renderer,*mesh,b,node_scratch.corners(),batch.index_count,
                camera,view,material,(batch.strip_flags&0x10u)?nullptr:+facing,view_forward))return false;
            ++batches;
        }
    }
    static uint64_t logged_generation=0;
    if(logged_generation!=view.generation) {
        fprintf(stderr,"Native effect364 model submission: caller=bhEff_ModelDraw generation=%llu "
            "frame=%d tick=%u models=%u batches=%u queue=ef_fnc\n",
            static_cast<unsigned long long>(view.generation),view.frame,view.event_tick,count,batches);
        logged_generation=view.generation;
    }
    return true;
}

bool render_pickup_display(recvx::QuadRenderer &renderer,
                           const RecvxPickupDisplaySnapshot &snapshot,int panel_shift,
                           const RecvxInventoryDrawSnapshot &inventory)
try {
    const auto *resource = snapshot.resource;
    if (!resource || !snapshot.item_id || snapshot.item_id>=160u || !resource->geometry ||
        !resource->pose || !resource->work || !resource->model.object_count || !snapshot.texture_count ||
        snapshot.texture_count != resource->texture_count) return false;
    // Camera, screen and scissor are from the same source logic publication.
    const auto &draw_view=resource->draw_view;
    if (!draw_view.ready || !draw_view.scissor_ready || draw_view.count>RECVX_ITEM_DISPLAY_MAX_DRAWS || draw_view.light_count!=1u) return false;
    float projection[16];
    if (recvx_item_display_projection_state(draw_view.screen,draw_view.clip_depth,projection)) return false;
    // Translate clip X by the same logical displacement as parts_08. Z/W,
    // camera pose and depth sorting are untouched.
    projection[8]+=float(panel_shift)/320.0f;
    recvx::RoomScissor scissor={draw_view.scissor[0]+panel_shift,draw_view.scissor[1],
                                draw_view.scissor[2]+panel_shift,draw_view.scissor[3]};
    // The GS clip includes a margin outside MultiWindowBack. PARTS08 keeps
    // its edge positions even at zero size, so the same aperture works for
    // fully open previews and moving shutters. ViewCnt suppresses all four.
    const auto &[top,bottom,left,right]=inventory.shutters;
    if (top.submitted && bottom.submitted && left.submitted && right.submitted) {
        scissor.left=(std::max)(scissor.left,int32_t(left.x+left.width)+panel_shift);
        scissor.right=(std::min)(scissor.right,int32_t(right.x)+panel_shift);
        scissor.top=(std::max)(scissor.top,int32_t(top.y+top.height));
        scissor.bottom=(std::min)(scissor.bottom,int32_t(bottom.y));
    }
    recvx::RoomLighting lighting = {};
    memcpy(lighting.ambient,draw_view.ambient,sizeof(draw_view.ambient));
    lighting.count=draw_view.light_count;
    memcpy(lighting.points[0].position,draw_view.light_point,sizeof(draw_view.light_point));
    lighting.points[0].near_squared=draw_view.light_near_squared;
    lighting.points[0].squared_ranges=true;
    lighting.points[0].far_squared=draw_view.light_far_squared;
    memcpy(lighting.points[0].rgb,draw_view.light_color,sizeof(draw_view.light_color));
    recvx_native_model_preview_lighting(lighting);
    // The earring, ring and choker share their ViewType 2 indexed-alpha
    // ordering with the detached green, blue and red jewels respectively.
    const bool jewel_display = (resource->display_resource_id == 44u ||
        resource->display_resource_id == 46u || resource->display_resource_id == 108u) &&
        draw_view.view_type == 2u;
    struct ItemBatch {
        std::vector<recvx::RoomVertex> corners;
        std::array<float,4> color;
        int texture_slot;
        bool linear, lit, additive;
    };
    struct ItemTriangle {
        uint32_t bucket;
        size_t batch, first;
    };
    std::vector<ItemBatch> item_batches;
    std::vector<ItemTriangle> item_triangles;
    const unsigned instances=draw_view.object_instances;
    unsigned batches=0;
    unsigned geometry_vertices=0,depth_inside_vertices=0,depth_nonfinite_vertices=0;
    float view_z_min=0,view_z_max=0,clip_z_min=0,clip_z_max=0;
    bool depth_bounds_ready=false;
    const bool trace_pickup = recvx_system_frame_diagnostics() != 0;
    for (unsigned draw_index=0; draw_index<draw_view.count; ++draw_index) {
        const auto &draw=draw_view.draws[draw_index];
        const float *matrix=draw.matrix;
        if (draw.kind==1u) {
            recvx::RoomVertex vertices[4] = {};
            for (unsigned v=0;v<4u;++v) {
                const float *point=draw.points[v];
                vertices[v]={point[0]*matrix[0]+point[1]*matrix[4]+point[2]*matrix[8]+matrix[12],
                    point[0]*matrix[1]+point[1]*matrix[5]+point[2]*matrix[9]+matrix[13],
                    point[0]*matrix[2]+point[1]*matrix[6]+point[2]*matrix[10]+matrix[14],0,0,1};
                if (draw.colors[v]!=draw.colors[0]) return false;
            }
            const uint32_t color=draw.colors[0];
            const float rgba[4]={((color>>16)&255)/255.0f,((color>>8)&255)/255.0f,
                (color&255)/255.0f,(color>>24)/255.0f};
            const uint16_t indices[6]={0,1,2,0,2,3};
            // FILE dividers are interleaved with their folder models. Publish
            // the opaque tabs' own depth before the next folder is drawn.
            const bool solid_tab=resource->display_resource_id==139u && (color>>24)==255u;
            if (!renderer.draw_room(vertices,4,indices,6,projection,rgba,-1,false,false,nullptr,nullptr,solid_tab,
                recvx::QuadRenderer::TextureAlphaRange::Byte255,false,false,&scissor)) return false;
            continue;
        }
        if (draw.kind!=0u || draw.node>=resource->model.object_count) return false;
        const unsigned node=draw.node;
        if(snapshot.item_id==8u && recvx_monitor_axe(0) && recvx::art::axe_mesh()) {
            if(batches)continue;
            if(!recvx_native_axe_preview(renderer,resource->camera,projection,lighting,scissor))return false;
            ++batches;
            continue;
        }
        const auto &geometry=resource->geometry[node];
        static thread_local recvx::cnk::NodeScratch node_scratch;
        if (!node_scratch.begin(geometry)) return false;
        const auto prepare_vertex = [&](unsigned index, recvx::RoomVertex &v) {
            v = recvx::cnk::rigid(geometry.vertices[index], matrix);
            // 显示缩放只影响位置，法线去掉等比缩放后参与光照。
            v.nx /= resource->display_scale;
            v.ny /= resource->display_scale;
            v.nz /= resource->display_scale;
            return true;
        };
        for (unsigned b=0; b<geometry.batch_count; ++b) {
            const auto &batch=geometry.batches[b];
            const unsigned texture=batch.texture_word&0xfffu;
            if ((recvx_room_primitive_textured(batch.primitive_opcode) && (texture>=snapshot.texture_count || (batch.texture_word&0x2000u) ||
                (batch.texture_word>>14)>1)) || (batch.material_blend!=0x25u && batch.material_blend!=0x21u) ||
                batch.index_count>65535u) return false;
            if (!node_scratch.expand(geometry, b, prepare_vertex)) return false;
            const auto *corners = node_scratch.corners();
            // 深度范围仅供采样日志使用，仍按角点计数，保留接缝两侧的样本。
            if (trace_pickup) {
                for (unsigned i = 0; i < batch.index_count; ++i) {
                    const auto &vertex = corners[i];
                    ++geometry_vertices;
                    const float clip_z=vertex.z*projection[10]+projection[14];
                    if (!std::isfinite(vertex.z) || !std::isfinite(clip_z)) {
                        ++depth_nonfinite_vertices;
                    } else {
                        if (!depth_bounds_ready) {
                            view_z_min=view_z_max=vertex.z;
                            clip_z_min=clip_z_max=clip_z;
                            depth_bounds_ready=true;
                        } else {
                            view_z_min=(std::min)(view_z_min,vertex.z);
                            view_z_max=(std::max)(view_z_max,vertex.z);
                            clip_z_min=(std::min)(clip_z_min,clip_z);
                            clip_z_max=(std::max)(clip_z_max,clip_z);
                        }
                        if (vertex.z>0 && clip_z>=0 && clip_z<=vertex.z) ++depth_inside_vertices;
                    }
                }
            }
            const uint32_t diffuse=batch.diffuse_bgra;
            const float color[4]={((diffuse>>16)&255)/255.0f,
                ((diffuse>>8)&255)/255.0f,(diffuse&255)/255.0f,(diffuse>>24)/255.0f};
            static bool pickup_material_logged=false;
            if (!pickup_material_logged) {
                fprintf(stderr,"Native pickup material input: item=%u node=%u batch=%u "
                    "diffuse=0x%08x ambient=0x%08x strip=0x%x blend=0x%x "
                    "camera_z=%.3f light_z=12 range=4/140 ambient_rgb=0.4/0.4/0.4 "
                    "light_rgb=30/30/30 preview_ambient_floor=0.65 preview_camera_fill=0.30 light_space=unverified difamb=host-approximation\n",
                    snapshot.item_id,node,b,diffuse,batch.ambient_bgra,
                    batch.strip_flags,batch.material_blend,snapshot.camera_z);
                pickup_material_logged=true;
            }
            const bool textured = recvx_room_primitive_textured(batch.primitive_opcode) != 0;
            const int texture_slot = textured ? static_cast<int>(recvx::QuadRenderer::pickup_texture_slot+texture) : -1;
            const bool linear = (batch.texture_word>>14)!=0;
            const bool lit = recvx_native_material_uses_lighting(batch.primitive_opcode,batch.strip_flags) != 0;
            const bool additive = batch.material_blend==0x21u;
            // Items 60 and 116 use display resource 60. Only the opaque glaze
            // has reduced alpha at the atlas seam. Keep the contents separate.
            const bool ceramic_shell = textured && resource->textures &&
                resource->display_resource_id==60u && batch.primitive_opcode==0x42u &&
                batch.strip_flags==0x0au && batch.material_blend==0x25u && diffuse==0xffb2b2b2u &&
                resource->textures[texture].info.global_index==30611u;
            if (jewel_display && textured && (batch.strip_flags&8u)!=0) {
                // Ps2AddPrim3DExI ViewType 2 orders by the largest packed GS Z
                // per triangle. The source strips here all fit its split limit.
                for (size_t first=0; first<batch.index_count; first+=3u) {
                    float triangle_z = 0.0f;
                    for (size_t corner=first; corner<first+3u; ++corner) {
                        const float z = corners[corner].z;
                        if (!std::isfinite(z) || z==0.0f) return false;
                        const float reciprocal_z = 1.0f/z;
                        const float source_z = (-draw_view.clip_depth[3])*reciprocal_z-draw_view.clip_depth[2];
                        if (!std::isfinite(source_z)) return false;
                        const float clipped_z = (std::min)((std::max)(source_z,0.0f),65534.0f);
                        triangle_z = (std::max)(triangle_z,std::floor(clipped_z*16.0f)/16.0f);
                    }
                    uint32_t bucket;
                    if (recvx_cnk_packet_key_view_z(triangle_z,0,&bucket,nullptr)) return false;
                    item_triangles.push_back({bucket,item_batches.size(),first});
                }
                // 宝石在所有批次收集完后排序，两次绘制都要持有本批独立副本。
                item_batches.push_back({{},{color[0],color[1],color[2],color[3]},texture_slot,linear,lit,additive});
                if (batch.index_count) item_batches.back().corners.assign(corners, corners + batch.index_count);
            } else if (!renderer.draw_room(corners,batch.index_count,recvx::cnk::linear_indices(),
                batch.index_count,projection,color,texture_slot,(batch.strip_flags&8u)!=0 && !ceramic_shell,
                linear,nullptr,lit?&lighting:nullptr,true,recvx::QuadRenderer::TextureAlphaRange::Byte128,
                additive,true,&scissor)) return false;
            ++batches;
        }
    }
    if (!item_triangles.empty()) {
        // Ps2AddOT appends within a bucket. Ps2DrawOTagI traverses the whole
        // table with GEQUAL 128 before any LESS 128 framebuffer-only draw.
        std::stable_sort(item_triangles.begin(),item_triangles.end(),[](const auto &a,const auto &b) {
            return a.bucket < b.bucket;
        });
        static thread_local std::vector<recvx::RoomVertex> ordered_corners;
        using ItemAlphaPass = recvx::QuadRenderer::ItemAlphaPass;
        for (const auto pass : {ItemAlphaPass::Depth,ItemAlphaPass::Color}) {
            for (size_t first=0; first<item_triangles.size();) {
                const size_t batch_id = item_triangles[first].batch;
                const auto &batch = item_batches[batch_id];
                const size_t start = first;
                do {
                    ++first;
                } while (first<item_triangles.size() && item_triangles[first].batch==batch_id);
                const size_t count = (first - start) * 3u;
                if (count > batch.corners.size()) return false;
                if (ordered_corners.size() < count) ordered_corners.resize(count);
                auto *out = ordered_corners.data();
                for (size_t t = start; t < first; ++t) {
                    const auto *triangle = batch.corners.data() + item_triangles[t].first;
                    std::copy_n(triangle, 3u, out);
                    out += 3u;
                }
                const auto draw_count = static_cast<uint32_t>(count);
                if (!renderer.draw_room(ordered_corners.data(),draw_count,recvx::cnk::linear_indices(),draw_count,
                    projection,batch.color.data(),batch.texture_slot,true,batch.linear,nullptr,
                    batch.lit?&lighting:nullptr,true,recvx::QuadRenderer::TextureAlphaRange::Byte128,
                    batch.additive,false,&scissor,nullptr,false,false,recvx::QuadRenderer::SourceBlend::Existing,
                    pass)) return false;
            }
        }
    }
    if (trace_pickup) fprintf(stderr,"Native pickup display submitted: item=%u batches=%u textures=%u instances=%u source_draws=%u view_type=%u "
        "scissor=%d/%d/%d/%d source_scissor=0x%016llx clip=%.9g/%.9g zbuff=%.9g/%.9g projection_depth=%.9g/%.9g "
        "geometry_vertices=%u depth_inside_vertices=%u depth_nonfinite_vertices=%u view_z=%.9g/%.9g clip_z=%.9g/%.9g "
        "light_rr=%.9g/%.9g light_owner=source item_ot_triangles=%zu pixels=unverified\n",
        snapshot.item_id,batches,snapshot.texture_count,instances,draw_view.count,draw_view.view_type,
        scissor.left,scissor.top,scissor.right,scissor.bottom,(unsigned long long)draw_view.source_scissor,
        draw_view.clip_depth[0],draw_view.clip_depth[1],draw_view.clip_depth[2],draw_view.clip_depth[3],
        projection[10],projection[14],
        geometry_vertices,depth_inside_vertices,depth_nonfinite_vertices,view_z_min,view_z_max,clip_z_min,clip_z_max,
        draw_view.light_near_squared,draw_view.light_far_squared,item_triangles.size());
    return batches!=0;
} catch(const std::bad_alloc &) {
    fprintf(stderr,"Native boundary failure: boundary=pickup.geometry.allocation item=%u\n",snapshot.item_id);
    return false;
}

/* Consume the source SpriteSet2D derived submission without recalculating
 * PARTS attributes, angle quantization, centering or visibility in the frontend. */
bool inventory_quad(recvx::QuadRenderer &renderer,const RecvxInventoryShutterDraw &p,
                    bool panel,recvx::RotatedQuad &part)
{
    const float shift=p.source_center?recvx_monitor_inventory_offset(p.source_center,inventory_side(renderer)):0.0f;
    // The 4x PARTS atlas has an interpolated fringe from neighbouring
    // cells. Keep the shared screen edges exact, including reversed UVs.
    const bool hd=panel && ((renderer.inventory_art.localized|renderer.inventory_art.baked_hd)&2u);
    const auto inset=[&](float first,float last) {
        const float limit=(std::min)(0.32f,0.125f*std::abs(last-first));
        return (first+(hd?std::copysign(limit,last-first):0.0f))/256.0f;
    };
    if(!recvx::make_anchored_quad(p.x+p.pivot_x+shift,p.y+p.pivot_y,p.width,p.height,
        p.pivot_x,p.pivot_y,p.angle,inset(p.u0,p.u1),inset(p.v0,p.v1),inset(p.u1,p.u0),inset(p.v1,p.v0),
        p.color,part))return false;
    if(panel && std::abs(std::remainder(p.angle,90.0f))<0.01f)
        for(auto &point:part.position)for(float &axis:point)axis=std::round(axis);
    return true;
}

bool render_inventory_source_part(recvx::QuadRenderer &renderer,const RecvxInventoryShutterDraw &p,bool panel=false)
{
    if(!p.submitted || p.width<=0.0f || p.height<=0.0f)return true;
    recvx::RotatedQuad part={};
    if(p.axe_icon && recvx::art::axe_mesh()) {
        constexpr unsigned slot=recvx::QuadRenderer::axe_slot;
        if(!renderer.texture_available(slot)) {
            recvx::art::Image image;
            if(!recvx::art::axe_icon(image) ||
               !renderer.texture_slot(slot,image.width,image.height,image.bytes.data(),image.bytes.size()))return false;
        }
        // ItemSet, ArmsSet and ItemBoxIconSet already selected the weapon
        // atlas. Cell zero is its empty blue slot. Preserve partial box rows.
        auto icon=p;
        const float u=(std::min)(p.u0,p.u1),v=(std::min)(p.v0,p.v1);
        icon.u0-=u;icon.u1-=u;icon.v0-=v;icon.v1-=v;
        if(!inventory_quad(renderer,icon,false,part) || !renderer.draw_rotated(part,true,false))return false;
        icon.u0*=256.0f/34.0f;icon.u1*=256.0f/34.0f;
        icon.v0*=256.0f/24.0f;icon.v1*=256.0f/24.0f;
        return renderer.select_texture(slot) && inventory_quad(renderer,icon,false,part) &&
            renderer.draw_rotated(part,true,true);
    }
    const bool hd=panel && ((renderer.inventory_art.localized|renderer.inventory_art.baked_hd)&2u);
    return inventory_quad(renderer,p,panel,part) &&
        renderer.draw_rotated(part,(p.sprite_attributes&0x20u)!=0,hd);
}

// Only adjacent PARTS with identical draw state can share a draw. Keep
// group boundaries (especially the two sides of the command panel) intact.
template<size_t N>
static bool draw_inventory_parts(recvx::QuadRenderer &renderer, unsigned texture_count,
    const RecvxInventoryShutterDraw (&parts)[N], const unsigned (&slots)[N],
    unsigned first, unsigned end)
{
    if(first>end || end>N)return false;
    while(first<end) {
        const unsigned slot=slots[first];
        if(slot>=texture_count || !renderer.select_texture(recvx::QuadRenderer::inventory_texture_slot+slot))
            return false;
        const bool panel=slot==1u;
        const bool blend=(parts[first].sprite_attributes&0x20u)!=0;
        recvx::RotatedQuad quads[17];
        unsigned count=0;
        while(first+count<end && count<17u) {
            const auto &part=parts[first+count];
            if(slots[first+count]!=slot || !part.submitted || part.axe_icon ||
               part.width<=0 || part.height<=0 || ((part.sprite_attributes&0x20u)!=0)!=blend ||
               (count && std::memcmp(part.color,quads[0].color,sizeof(part.color))))break;
            auto &quad=quads[count];
            if(!inventory_quad(renderer,part,panel,quad))break;
            // Stop before malformed geometry. Submit the valid prefix, then
            // let the ordinary single-part path report the original error.
            bool bounded=true;
            for(const auto &point:quad.position)for(float axis:point)
                if(!std::isfinite(axis) || std::abs(axis)>32768.0f)bounded=false;
            if(!bounded)break;
            ++count;
        }
        if(!count) {
            if(!render_inventory_source_part(renderer,parts[first],panel))return false;
            ++first;
            continue;
        }
        const bool hd=panel && ((renderer.inventory_art.localized|renderer.inventory_art.baked_hd)&2u);
        if(!renderer.draw_rotated_batch(quads,count,blend,hd,false))return false;
        first+=count;
    }
    return true;
}

// On a live language switch rebuild from the still-published CPU owner,
// never from an already lettered copy. No second upload on normal entry.
bool refresh_menu_art(recvx::QuadRenderer &renderer,const RecvxInventoryResource &resource,bool file)
{
    const auto &record=file?renderer.manual_art:renderer.inventory_art;
    if(!record.language || (record.language==unsigned(recvx_ui_language()) &&
       record.font_revision==recvx_ui_font_revision()))return true;
    const RecvxModelTexture *textures[9]={};
    if(!resource.count || resource.count>5u || (!file && resource.quantity_count!=4u))return false;
    for(unsigned i=0;i<resource.count;++i)textures[i]=&resource.textures[i];
    if(!file)for(unsigned i=0;i<4u;++i)textures[resource.count+i]=&resource.quantity_textures[i];
    return recvx_native_model_textures(&renderer,file?5u:2u,textures,resource.count+(file?0u:4u))==0;
}

bool render_inventory_background(recvx::QuadRenderer &renderer, MessageTextureCache &fonts)
{
    RecvxPickupDisplaySnapshot pickup = {};
    const bool pickup_active = recvx_monitor_pickup_display_snapshot(&pickup) && pickup.active;
    RecvxManualPageSnapshot manual = {};
    if (recvx_monitor_manual_page_snapshot(&manual)) {
        if (!manual.wallpaper_generation || !manual.wallpaper || !manual.text) return false;
        if(!manual.wallpaper->count || manual.wallpaper->count>5u ||
           !refresh_menu_art(renderer,*manual.wallpaper,true))return false;
        const auto draw_part=[&](unsigned row) {
            auto part=manual.parts[row];
            // Page scrolling stays clipped to 640; only the margins move.
            if(row)part.x+=(row==1u?-1.0f:1.0f)*std::round(inventory_side(renderer)*0.625f);
            if(!part.submitted)return true;
            const unsigned slot=manual.texture_slots[row];
            return slot<manual.wallpaper->count &&
                renderer.select_texture(recvx::QuadRenderer::manual_texture_slot+slot) &&
                render_inventory_source_part(renderer,part);
        };
        /* Existing text-call timing/composition stays; live PARTS own sprites. */
        if(!draw_part(0u) ||
           !render_message(renderer, fonts, manual.text, manual.text_offset_x, true,
                manual.title_page ? RecvxGameTextLayout::DocumentTitle : RecvxGameTextLayout::Document,
                manual.text_scroll_x))return false;
        for(unsigned row=1u;row<4u;++row)if(!draw_part(row))return false;
        return true;
    }
    RecvxFileViewSnapshot file = {};
    if (recvx_monitor_file_view_snapshot(&file) && !file.selecting)
        return render_message(renderer, fonts, nullptr, 0, false, RecvxGameTextLayout::InventoryPrompt); // Source loading/collection phases own no inventory atlas.
    RecvxInventoryDrawSnapshot snapshot = {};
    if (!recvx_monitor_inventory_draw_snapshot(&snapshot)) return false;
    const RecvxInventoryResource *resource = recvx_monitor_inventory_resource();
    if (!resource || !resource->count || resource->count > 5)
        return false;
    if (resource->count < 2 || !refresh_menu_art(renderer,*resource,false) ||
        !renderer.select_texture(recvx::QuadRenderer::inventory_texture_slot + 1))
        return false;
    const float side=inventory_side(renderer);
    const float panel_shift=recvx_monitor_inventory_offset(2u,side);
    const float text_shift=recvx_monitor_inventory_offset(6u,side);
    if(snapshot.background_part_count>15u)return false;
    for(unsigned i=0;i<snapshot.background_part_count;++i) {
        const unsigned slot=snapshot.background_texture_slots[i];
        if(slot>=resource->count ||
           !renderer.select_texture(recvx::QuadRenderer::inventory_texture_slot+slot) ||
           !render_inventory_source_part(renderer,snapshot.background_parts[i],slot==1u))return false;
        // Extend each PARTS07 row with its matching reflected edge. Preserve
        // the moving/fading original and its center pixels at both aspects.
        const auto &tile=snapshot.background_parts[i];
        if(side>0 && tile.submitted && tile.width>0 && tile.height>0) {
            const bool left=tile.x==0.0f,right=tile.x+tile.width==640.0f;
            if(left || right) {
                for(float filled=0;filled<side;filled+=tile.width) {
                    auto edge=tile;
                    const auto index=unsigned(filled/tile.width);
                    edge.x=left?-filled-tile.width:640.0f+filled;
                    if(!(index&1u))std::swap(edge.u0,edge.u1);
                    if(!render_inventory_source_part(renderer,edge,true))return false;
                }
            }
        }
    }
    if (snapshot.box_active) {
        /* ItemBox owns a separate original PARTS composition. Consume its
         * derived geometry; the ordinary status panels belong to other modes. */
        if (snapshot.box_part_count>256u || snapshot.box_line_count>3u) return false;
        std::vector<unsigned> order(snapshot.box_part_count);
        for (unsigned i=0;i<snapshot.box_part_count;++i) order[i]=i;
        std::stable_sort(order.begin(),order.end(),[&](unsigned a,unsigned b) {
            return snapshot.box_parts[a].priority>snapshot.box_parts[b].priority;
        });
        for (unsigned index:order) {
            const auto &p=snapshot.box_parts[index];
            const unsigned slot=snapshot.box_texture_slots[index];
            if (slot>=9u || (slot<5u && slot>=resource->count) ||
                (slot>=5u && resource->quantity_count!=4u)) return false;
            if (!renderer.select_texture(recvx::QuadRenderer::inventory_texture_slot+slot) ||
                !render_inventory_source_part(renderer,p,slot==1u))return false;
        }
        for (unsigned i=0;i<snapshot.box_line_count;++i) {
            const uint32_t a=snapshot.box_line_colors[i][0],b=snapshot.box_line_colors[i][1];
            uint32_t shade=0;
            for (unsigned shift=0;shift<32u;shift+=8u)
                shade|=((((a>>shift)&255u)+((b>>shift)&255u))/2u)<<shift;
            const float y=snapshot.box_line_y[i];
            const recvx::Quad line={i+1u==snapshot.box_line_count?36.0f+text_shift:44.0f+text_shift,y,408.0f+text_shift,y+1,
                0,0,1,1,{1,1,1,1}};
            if (!renderer.draw_solid(line,shade,0)) return false;
        }
        if(snapshot.cursor_visible &&
           (snapshot.cursor_texture_slots[0]>=resource->count ||
            !renderer.select_texture(recvx::QuadRenderer::inventory_texture_slot+snapshot.cursor_texture_slots[0]) ||
            !render_inventory_source_part(renderer,snapshot.cursor_draws[0])))return false;
        RecvxMessageDrawList names={};
        return recvx_monitor_inventory_name_draws(&names) &&
            render_message(renderer,fonts,&names,text_shift,false,RecvxGameTextLayout::ItemBoxNames) &&
            render_message(renderer,fonts,nullptr,text_shift,false,RecvxGameTextLayout::InventoryPrompt);
    }
    /* Source parts_08 TEXANIM / parts_08b first StatusMain frame. The
       texture coordinates remain in the source 256-unit atlas space until
       this host-side normalization boundary. */
    unsigned horizontal = 0, vertical = 0;
    float panel_x = 0, panel_y = 0, items_x = 0, items_y = 0;
    if (!recvx_monitor_inventory_center(2, &panel_x, &panel_y) ||
        !recvx_monitor_inventory_center(5, &items_x, &items_y)) return false;
    panel_x+=panel_shift;
    items_x+=recvx_monitor_inventory_offset(5u,side);
    if (!recvx_monitor_inventory_shutter(&horizontal, &vertical)) return false;
    if(snapshot.status_border_count>48u)return false;
    for(unsigned i=0;i<snapshot.status_border_count;++i) {
        const unsigned slot=snapshot.status_border_texture_slots[i];
        if(slot>=resource->count ||
           !renderer.select_texture(recvx::QuadRenderer::inventory_texture_slot+slot) ||
           !render_inventory_source_part(renderer,snapshot.status_border[i],slot==1u))return false;
        // PARTS01b[12,13] each emit four 4x12 segments from PARTS11[1].
        // Tile only the extra wide travel. Preserve the original sliding gap
        // during entry and retirement, and draw behind the command panel.
        const auto &rail=snapshot.status_border[i];
        if(side>0 && rail.submitted && rail.source_center==2u && rail.u0==100 && rail.v0==124 &&
           rail.width==4 && rail.height==12 && rail.x==std::floor(panel_x-panel_shift+436.0f)) {
            const float extra=recvx_monitor_inventory_offset(5u,side)-panel_shift;
            const bool hd=((renderer.inventory_art.localized|renderer.inventory_art.baked_hd)&2u)!=0;
            recvx::RotatedQuad tiles[16]={};
            unsigned used=0;
            for(float offset=0;offset<extra;offset+=rail.width) {
                auto piece=rail;
                piece.x+=rail.width+offset; // Keep the original four-unit overlap with the socket.
                piece.width=(std::min)(rail.width,extra-offset);
                piece.u1=rail.u0+(rail.u1-rail.u0)*piece.width/rail.width;
                if(!inventory_quad(renderer,piece,true,tiles[used]))return false;
                if(++used==16u) {
                    if(!renderer.draw_rotated_batch(tiles,used,true,hd,false))return false;
                    used=0;
                }
            }
            if(used && !renderer.draw_rotated_batch(tiles,used,true,hd,false))return false;
        }
    }
    // Label uses the same complete source sprite caller as top/command/box parts.
    if (!renderer.select_texture(recvx::QuadRenderer::inventory_texture_slot + 2) ||
        !render_inventory_source_part(renderer,snapshot.label) ||
        !renderer.select_texture(recvx::QuadRenderer::inventory_texture_slot + 1))return false;
    if(!draw_inventory_parts(renderer,resource->count,snapshot.navigation_parts,
        snapshot.navigation_texture_slots,0u,snapshot.navigation_part_count))return false;
    for (unsigned layer = 0; layer < 2u; ++layer) {
        for (unsigned index = 0; index < 4u; ++index) {
            const auto &part = layer ? snapshot.main_labels[index] : snapshot.main_backings[index];
            if(!render_inventory_source_part(renderer,part,true))return false;
        }
    }
    if (snapshot.window_back.count) {
        if (snapshot.window_back.count != 4u) return false;
        const auto *vertices = snapshot.window_back.vertices;
        for (unsigned i = 1; i < 4u; ++i)
            if (vertices[i].base_color != vertices[0].base_color) return false;
        const recvx::Quad status_back = {
            panel_x + vertices[0].x, panel_y + vertices[0].y,
            panel_x + vertices[2].x, panel_y + vertices[2].y,
            0, 0, 1, 1, {1, 1, 1, 1}};
        if (!renderer.draw_solid(status_back, vertices[0].base_color, 0)) return false;
    }
    /* GetItem's 3D preview belongs to the Status backing.  The source shutter
       pass below occludes it while the panel is opening; drawing it later
       makes the preview incorrectly appear on top of the moving flap. */
    if (pickup_active && !render_pickup_display(renderer,pickup,int(panel_shift),snapshot)) return false;
    if (snapshot.decoration_visible && snapshot.pulse_frame.strip_count) {
        const auto &frame = snapshot.pulse_frame;
        if (frame.backing_count != 4u) return false;
        const auto *back = frame.backing;
        for (unsigned i = 1; i < 4u; ++i)
            if (back[i].color != back[0].color) return false;
        const recvx::Quad backing = {
            panel_x + back[0].x, panel_y + back[0].y,
            panel_x + back[2].x, panel_y + back[2].y,
            0, 0, 1, 1, {1, 1, 1, 1}};
        // PS2 orders the backing behind strips by priority, despite enqueueing
        // it last. Native immediate presentation submits it first.
        if (!renderer.draw_solid(backing, back[0].color, 0)) return false;
    }
    /* Source PARTS/atlas snapshots share SpriteSet2D with other menu groups. */
    for(unsigned i=0;i<11u;++i) {
        const auto &part=snapshot.status_parts[i];
        if(!part.submitted)continue;
        if(snapshot.status_texture_slots[i]>=resource->count ||
           !renderer.select_texture(recvx::QuadRenderer::inventory_texture_slot+
                snapshot.status_texture_slots[i]) ||
           !render_inventory_source_part(renderer,part))return false;
    }
    /* PulseMain owns geometry, atlas selection and its untextured backing.
     * This presenter consumes the last tick's derived frame only. The current
     * Quad seam still averages endpoint colors and does not implement ocol. */
    if (snapshot.decoration_visible && snapshot.pulse_frame.strip_count) {
        const auto &frame = snapshot.pulse_frame;
        if (frame.strip_count > 5u || frame.backing_count != 4u ||
            frame.health_animation >= 5u) return false;
        unsigned pulse_slot = resource->count;
        for (unsigned slot = 0; slot < resource->count; ++slot) {
            const unsigned texture_index = resource->manifest.slots[slot].texture_index;
            if (texture_index >= resource->manifest.texture_count) return false;
            if (recvx_effect_texture_identity(
                    resource->manifest.textures[texture_index].global_index, 0) == 200004u) {
                if (pulse_slot != resource->count) return false;
                pulse_slot = slot;
            }
        }
        if (pulse_slot == resource->count ||
            !renderer.select_texture(recvx::QuadRenderer::inventory_texture_slot + pulse_slot))
            return false;
        for (unsigned strip = 0; strip < frame.strip_count; ++strip) {
            const auto &draw = frame.strips[strip];
            if (draw.count != 4u) return false;
            const auto *vertices = draw.vertices;
            if (!(vertices[2].x > vertices[0].x && vertices[1].y > vertices[0].y))
                continue; // Source emits degenerate strips during init/retirement.
            float color[4] = {};
            for (unsigned i = 0; i < 4u; ++i) {
                const uint32_t argb = vertices[i].base_color;
                color[0] += ((argb >> 16) & 255u) / 1020.0f;
                color[1] += ((argb >> 8) & 255u) / 1020.0f;
                color[2] += (argb & 255u) / 1020.0f;
                color[3] += (argb >> 24) / 1020.0f;
            }
            const recvx::Quad pulse = {
                panel_x + vertices[0].x, panel_y + vertices[0].y,
                panel_x + vertices[2].x, panel_y + vertices[1].y,
                vertices[0].u, vertices[0].v, vertices[2].u, vertices[1].v,
                {color[0], color[1], color[2], color[3]}};
            if (!renderer.draw(pulse, true, false)) return false;
        }
    }
    if (snapshot.decoration_visible && snapshot.decoration.count) {
        if (snapshot.decoration.count != 4u ||
            !renderer.select_texture(recvx::QuadRenderer::inventory_texture_slot + 2))
            return false;
        for (unsigned strip = 0; strip < 4; ++strip) {
            const auto &draw = snapshot.decoration.strips[strip];
            if (draw.count != 4u) return false;
            const auto *vertices = draw.vertices;
            for (unsigned i = 0; i < 4u; ++i)
                if (vertices[i].base_color != 0xffffffffu) return false;
            const recvx::Quad decoration = {
                panel_x + vertices[0].x, panel_y + vertices[0].y,
                panel_x + vertices[2].x, panel_y + vertices[2].y,
                vertices[0].u, vertices[0].v,
                vertices[2].u, vertices[2].v, {1, 1, 1, 1}};
            if (!renderer.draw(decoration, true, false)) return false;
        }
    }
    /* Shutters occlude all StatusMain contents during opening and closing. */
    if (!renderer.select_texture(recvx::QuadRenderer::inventory_texture_slot + 1))
        return false;
    for (const auto &part : snapshot.shutters) {
        if(!render_inventory_source_part(renderer,part))return false;
    }
    if (!renderer.select_texture(recvx::QuadRenderer::inventory_texture_slot))
        return false;
    if(!draw_inventory_parts(renderer,resource->count,snapshot.description_panel,
        snapshot.description_panel_texture_slots,0u,snapshot.description_panel_count))return false;
    if(snapshot.fixed_icon.submitted &&
       (snapshot.fixed_icon_texture_slot>=resource->count ||
        !renderer.select_texture(recvx::QuadRenderer::inventory_texture_slot+snapshot.fixed_icon_texture_slot) ||
        !render_inventory_source_part(renderer,snapshot.fixed_icon)))return false;
    if (!renderer.select_texture(recvx::QuadRenderer::inventory_texture_slot)) return false;
    if(!draw_inventory_parts(renderer,resource->count,snapshot.equipment_frame,
        snapshot.equipment_frame_texture_slots,0u,snapshot.equipment_frame_count))return false;
    const auto draw_source_quantities = [&](unsigned begin,unsigned end) {
        if(begin>end || end>snapshot.quantity_count || end>40u)return false;
        for(unsigned i=begin;i<end;++i) {
            const unsigned slot=snapshot.quantity_texture_slots[i];
            if(slot>=9u || (slot<5u && slot>=resource->count) ||
               (slot>=5u && resource->quantity_count!=4u) ||
               !renderer.select_texture(recvx::QuadRenderer::inventory_texture_slot+slot) ||
               !render_inventory_source_part(renderer,snapshot.quantities[i]))return false;
        }
        return true;
    };
    if(snapshot.equipment_backing_count>8u)return false;
    for(unsigned i=0;i<snapshot.equipment_backing_count;++i) {
        const unsigned slot=snapshot.equipment_backing_texture_slots[i];
        if(slot>=resource->count ||
           !renderer.select_texture(recvx::QuadRenderer::inventory_texture_slot+slot) ||
           !render_inventory_source_part(renderer,snapshot.equipment_backing[i]))return false;
    }
    if(snapshot.equipped_icon.submitted &&
       (snapshot.equipped_icon_texture_slot>=resource->count ||
        !renderer.select_texture(recvx::QuadRenderer::inventory_texture_slot+snapshot.equipped_icon_texture_slot) ||
        !render_inventory_source_part(renderer,snapshot.equipped_icon)))return false;
    if(!draw_source_quantities(snapshot.quantity_list_count,snapshot.quantity_count))return false;
    if(!draw_inventory_parts(renderer,resource->count,snapshot.standard_frame,
        snapshot.standard_frame_texture_slots,0u,snapshot.standard_frame_count))return false;
    if (!renderer.select_texture(recvx::QuadRenderer::inventory_texture_slot)) return false;
    const auto draw_item_command = [&]() -> bool {
        if (!snapshot.command_max) return true;
        if (snapshot.command_max < 2u || snapshot.command_max > 4u) return false;
        if(!draw_inventory_parts(renderer,resource->count,snapshot.command_frame,
            snapshot.command_frame_texture_slots,0u,snapshot.command_frame_count))return false;
        if (!renderer.select_texture(recvx::QuadRenderer::inventory_texture_slot)) return false;
        if (snapshot.command_option_count > 5u) return false;
        for (unsigned index=0;index<snapshot.command_option_count;++index) {
            const RecvxInventoryShutterDraw &option=snapshot.command_options[index];
            if(!render_inventory_source_part(renderer,option))return false;
        }
        return true;
    };
    if (snapshot.item_slot_count != 8u && snapshot.item_slot_count != 10u) return false;
    const float pack_offset = snapshot.item_slot_count == 8u ? 48.0f : 0.0f;
    const recvx::Quad item_list_back = {
        items_x + 24.0f, items_y + 8.0f,
        items_x + 160.0f, items_y + 248.0f - pack_offset,
        0, 0, 1, 1, {1, 1, 1, 1}};
    if (!renderer.select_texture(recvx::QuadRenderer::inventory_texture_slot + 1))
        return false;
    if (!renderer.draw_solid(item_list_back, 0xff000030u, 0)) return false;
    if(snapshot.list_frame_count>24u || snapshot.list_frame_back_count>snapshot.list_frame_count)
        return false;
    const auto draw_list_frame = [&](unsigned first,unsigned end) -> bool {
        return draw_inventory_parts(renderer,resource->count,snapshot.list_frame,
            snapshot.list_frame_texture_slots,first,end);
    };
    if(!draw_list_frame(0u,snapshot.list_frame_back_count))return false;
    /* ItemCombination owns the second cursor and its source failure/success
       lifecycle. The ordinary ItemCommand panel must stay hidden while that
       owner is active; otherwise moving over another item appears to reopen
       USE/CHECK/COMBINE for the transient target. */
    if (!snapshot.combination_active && !draw_item_command()) return false;
    if (!renderer.select_texture(recvx::QuadRenderer::inventory_texture_slot + 1))
        return false;
    if(!draw_list_frame(snapshot.list_frame_back_count,snapshot.list_frame_count))return false;
    if(snapshot.item_icon_count>10u)return false;
    for(unsigned i=0;i<snapshot.item_icon_count;++i) {
        const unsigned slot=snapshot.item_icon_texture_slots[i];
        if(slot>=resource->count ||
           !renderer.select_texture(recvx::QuadRenderer::inventory_texture_slot+slot) ||
           !render_inventory_source_part(renderer,snapshot.item_icons[i]))return false;
    }
    if (!renderer.select_texture(recvx::QuadRenderer::inventory_texture_slot))
        return false;
    if(!draw_source_quantities(0u,snapshot.quantity_list_count))return false;
    if (!renderer.select_texture(recvx::QuadRenderer::inventory_texture_slot)) return false;
    recvx_system_frame_log("Native inventory cursor: item=%u quantity=%u list=%u x=%.1f y=%.1f\n",
            snapshot.item_id, snapshot.item_quantity, snapshot.list_cursor,
            snapshot.cursor_x, snapshot.cursor_y);
    if (!pickup_active && !snapshot.main_command_active) {
        // ItemCommand subcsr0 retains the ordinary cursor until case0 publishes
        // both source cursors. The snapshot captures no additional source tick.
        const unsigned count=snapshot.combination_active && snapshot.combination_cursor_count==2u?
            2u:(snapshot.cursor_visible?1u:0u);
        if(snapshot.combination_cursor_count!=0u && snapshot.combination_cursor_count!=2u)return false;
        for(unsigned i=0;i<count;++i) {
            const unsigned slot=snapshot.cursor_texture_slots[i];
            if(slot>=resource->count ||
               !renderer.select_texture(recvx::QuadRenderer::inventory_texture_slot+slot) ||
               !render_inventory_source_part(renderer,snapshot.cursor_draws[i]))return false;
        }
    }
    unsigned description_glyphs = 0;
    if(snapshot.inspection_part_count>4u)return false;
    for(unsigned i=0;i<snapshot.inspection_part_count;++i) {
        const unsigned slot=snapshot.inspection_texture_slots[i];
        if(slot>=resource->count ||
           !renderer.select_texture(recvx::QuadRenderer::inventory_texture_slot+slot) ||
           !render_inventory_source_part(renderer,snapshot.inspection_parts[i]))return false;
    }
    if (!pickup_active && snapshot.item_prompt_active) {
        // The modal replaces the item name without hiding the command cursor.
        const auto *prompt = recvx_monitor_message_draws();
        if (!render_message(renderer, fonts, prompt, text_shift, false, RecvxGameTextLayout::InventoryPrompt))
            return false;
        description_glyphs = prompt->count;
    } else if (pickup_active) {
        /* GetItem owns the message runtime (157/158/decline variants).  The
           ordinary cursor item is not the picked-up object and must not supply
           the description line while this modal is active. */
        if (!render_message(renderer, fonts, nullptr, text_shift, false, RecvxGameTextLayout::InventoryPrompt)) return false;
        /* FileSelect shares the preview, but its title comes from SelectTag,
           independently of ordinary item inspection and its rotation hints. */
        if (pickup.inspecting || file.selecting) {
            RecvxMessageDrawList name={};
            if (!recvx_monitor_inventory_name_draws(&name) || !render_message(renderer, fonts, &name,text_shift)) return false;
        }
    } else {
        RecvxMessageDrawList name = {};
        if (!recvx_monitor_inventory_name_draws(&name) || !render_message(renderer, fonts, &name,text_shift))
            return false;
        description_glyphs = name.count;
    }
    if (snapshot.main_command_active && !render_message(renderer, fonts, nullptr, text_shift, false, RecvxGameTextLayout::InventoryPrompt)) return false;
    /* Capture the actual modal composition before the shutters finish opening.
       The ready-only pickup capture below cannot prove moving-flap occlusion. */
    const bool partial_pickup_shutter = (horizontal > 0u && horizontal < 23u) ||
        (vertical > 0u && vertical < 46u);
    if (pickup_active && partial_pickup_shutter && !pickup.input_ready) {
        wchar_t *capture = nullptr;
        size_t length = 0;
        native_capture_env(&capture, &length, L"RECVX_PICKUP_OPENING_CAPTURE");
        if (capture && *capture && GetFileAttributesW(capture) == INVALID_FILE_ATTRIBUTES) {
            std::vector<uint8_t> pixels(static_cast<size_t>(640) * 480 * 4);
            FILE *capture_file = nullptr;
            if (!renderer.readback(pixels.data(), pixels.size()) ||
                _wfopen_s(&capture_file, capture, L"wb") || !capture_file) {
                free(capture);
                return false;
            }
            bool saved = fprintf(capture_file, "P6\n640 480\n255\n") > 0;
            for (size_t offset = 0; saved && offset < pixels.size(); offset += 4)
                saved = fwrite(pixels.data() + offset, 1, 3, capture_file) == 3;
            saved = fclose(capture_file) == 0 && saved;
            if (!saved) { free(capture); return false; }
            fprintf(stderr, "Native pickup opening capture: item=%u shutter=%u/%u "
                "status=0x%08x input_ready=%u path=%ls "
                "readback=device-inventory-frame visual_correctness=unverified\n",
                pickup.item_id, horizontal, vertical, snapshot.status_flags,
                pickup.input_ready, capture);
        }
        free(capture);
    }
    if (!horizontal && !vertical && !(snapshot.status_flags & 0x2040u)) {
        wchar_t *capture = nullptr;
        size_t length = 0;
        native_capture_env(&capture, &length, L"RECVX_INVENTORY_CAPTURE");
        if (capture && *capture && GetFileAttributesW(capture) == INVALID_FILE_ATTRIBUTES) {
            std::vector<uint8_t> pixels(static_cast<size_t>(640) * 480 * 4);
            if (!renderer.readback(pixels.data(), pixels.size())) {
                free(capture);
                return false;
            }
            FILE *capture_file = nullptr;
            if (_wfopen_s(&capture_file, capture, L"wb") || !capture_file) {
                free(capture);
                return false;
            }
            bool saved = fprintf(capture_file, "P6\n640 480\n255\n") > 0;
            for (size_t offset = 0; saved && offset < pixels.size(); offset += 4)
                saved = fwrite(pixels.data() + offset, 1, 3, capture_file) == 3;
            saved = fclose(capture_file) == 0 && saved;
            if (!saved) {
                free(capture);
                return false;
            }
            fprintf(stderr, "Native inventory capture: item=%u health=%u glyphs=%u path=%ls\n",
                    snapshot.item_id, snapshot.health, description_glyphs, capture);
        }
        free(capture);
    }
    return true;
}



/* Original computer Easy preview: static installed geometry, no enemy tick,
 * motion sampling, room camera/fog, silhouette shadow or temporal history. */
bool render_computer_character(recvx::QuadRenderer &renderer,const RecvxComputerCharacter &view)
{
    const auto *room=recvx_monitor_room_runtime();
    if(!room || view.generation!=recvx_monitor_room_generation() ||
       view.record>=room->enemy_count || view.ordinal>=room->enemy_models[view.record].model_count ||
       !view.count || view.count>256u)return false;
    const auto &model=room->enemy_models[view.record].models[view.ordinal];
    unsigned stream=UINT32_MAX;RecvxMldBlockView texture_model{};char error[192]{};
    if(recvx_room_enemy_texture_stream(room,view.record,view.ordinal,&stream,&texture_model,error,sizeof(error)) || stream==UINT32_MAX)return false;
    RecvxRoomTextureSet textures;
    if(recvx_room_model_textures(&view.resource,&texture_model,stream,&textures,error,sizeof(error)))return false;
    const RecvxModelTexture *accepted=nullptr;unsigned accepted_count=0;
    if(!recvx_monitor_room_model_textures(stream,&accepted,&accepted_count) || accepted_count!=textures.count)return false;
    const unsigned scratch=recvx::QuadRenderer::room_object_shared_texture_slot;
    if(!renderer.room_model_bind(view.generation,stream,scratch,textures.count))return false;
    // Source screen dist600, center528/336; unit near clip and original far range.
    const float far_z=room->camera.clip_far,near_z=1.0f;
    if(!std::isfinite(far_z) || far_z<=near_z)return false;
    float projection[16]={600.0f/320.0f,0,0,0,0,-600.0f/240.0f,0,0,
        528.0f/320.0f-1.0f,1.0f-336.0f/240.0f,-near_z/(far_z-near_z),1,
        0,0,near_z*far_z/(far_z-near_z),0};
    float base[16]={1,0,0,0,0,1,0,0,0,0,1,0,view.position[0],view.position[1],view.position[2],1};
    const auto rotate=[&](unsigned a,unsigned b,int angle){
        const float radians=float(int16_t(uint16_t(angle)))*0.00009587379924f;
        const float s=std::sin(radians),c=std::cos(radians);
        for(unsigned axis=0;axis<3u;++axis){const float x=base[a*4u+axis],y=base[b*4u+axis];base[a*4u+axis]=x*c+y*s;base[b*4u+axis]=y*c-x*s;}
    };
    rotate(0,1,view.angles[2]);rotate(2,0,view.angles[1]);rotate(1,2,view.angles[0]);
    for(unsigned i=0;i<12u;++i)base[i]*=0.05f;
    RecvxRoomObjectPose translations[256];RecvxRoomObjectWork origins[256]{};
    std::copy_n(view.pose,view.count,translations);
    for(unsigned n=0;n<view.count;++n)std::fill_n(translations[n].angles,3,0);
    if(recvx_room_calc_tree(translations,view.count,origins,nullptr,error,sizeof(error)))return false;
    recvx::RoomLighting light{};std::fill_n(light.ambient,3,0.2f);
    const float length=std::sqrt(152.0f);light.direction[0]=4.0f/length;light.direction[1]=6.0f/length;light.direction[2]=10.0f/length;
    std::fill_n(light.directional_rgb,3,1.0f);
    recvx_native_model_preview_lighting(light);
    const recvx::RoomScissor scissor={448,256,576,384};
    static RecvxNativeRoomGeometryCache cache;
    for(unsigned n=0;n<view.count;++n){
        if(!model.node_flags.values || n>=model.node_flags.count)return false;
        if(model.node_flags.values[n]&8u)continue;
        RecvxMldObjectView object{};if(recvx_effect_mld_object(&view.resource.model,n,&object))return false;
        if(object.model_offset==UINT32_MAX)continue;
        const auto *geometry=cache.get(view.generation,view.resource,n,error,sizeof(error));if(!geometry)return false;
        const RecvxRoomSkinGroup *group=nullptr;
        if(model.skin)for(const auto &g:model.skin->groups)if(g.vertex_count && g.owner_node==n)group=&g;
        if(group && (!model.skin_vertices || group->vertex_count!=geometry->vertex_count))return false;
        for(unsigned b=0;b<geometry->batch_count;++b){
            const auto &batch=geometry->batches[b];
            if(batch.index_count>65535u)return false;
            const unsigned tex=batch.texture_word&0xfffu;
            const bool textured=recvx_room_primitive_textured(batch.primitive_opcode)!=0;
            if(textured && tex>=textures.count)return false;
            std::vector<recvx::RoomVertex> vertices(batch.index_count);std::vector<uint16_t> indices(batch.index_count);
            for(unsigned i=0;i<batch.index_count;++i){
                const unsigned at=batch.first_index+i,v=geometry->indices[at];const auto &raw=geometry->vertices[v];
                float p[3]={raw.x,raw.y,raw.z},normal[3]={raw.nx,raw.ny,raw.nz};
                if(group){
                    const auto &skin=model.skin_vertices[group->first_vertex+v];const unsigned bone=skin.packed_weight>>24;
                    if(bone>=view.count)return false;
                    // npRetSkinConvert reverses translation-only bind conversion
                    // using current source joint positions before Easy drawing.
                    for(unsigned axis=0;axis<3u;++axis){p[axis]=skin.position[axis]+origins[bone].matrix[12u+axis]-origins[n].matrix[12u+axis];normal[axis]=skin.normal[axis];}
                }
                const auto &m=view.work[n].matrix;float posed[3],norm[3];
                for(unsigned axis=0;axis<3u;++axis){posed[axis]=p[0]*m[axis]+p[1]*m[4u+axis]+p[2]*m[8u+axis]+m[12u+axis];norm[axis]=normal[0]*m[axis]+normal[1]*m[4u+axis]+normal[2]*m[8u+axis];}
                auto &out=vertices[i];float final_normal[3];
                out.x=posed[0]*base[0]+posed[1]*base[4]+posed[2]*base[8]+base[12];
                out.y=posed[0]*base[1]+posed[1]*base[5]+posed[2]*base[9]+base[13];
                out.z=-(posed[0]*base[2]+posed[1]*base[6]+posed[2]*base[10]+base[14]);
                for(unsigned axis=0;axis<3u;++axis)final_normal[axis]=(norm[0]*base[axis]+norm[1]*base[4u+axis]+norm[2]*base[8u+axis])/0.05f;
                out.nx=final_normal[0];out.ny=final_normal[1];out.nz=-final_normal[2];
                out.u=geometry->corner_uv[at][0];out.v=geometry->corner_uv[at][1];out.fog=1;
                indices[i]=static_cast<uint16_t>(i);
            }
            const unsigned diffuse=batch.diffuse_bgra;
            const float color[4]={float((diffuse>>16)&255u)/255.0f,float((diffuse>>8)&255u)/255.0f,float(diffuse&255u)/255.0f,float(diffuse>>24)/255.0f};
            if(!renderer.draw_room(vertices.data(),batch.index_count,indices.data(),batch.index_count,projection,color,
                textured?int(scratch+tex):-1,true,(batch.texture_word>>14)!=0,nullptr,
                recvx_native_material_uses_lighting(batch.primitive_opcode,batch.strip_flags)?&light:nullptr,
                true,recvx::QuadRenderer::TextureAlphaRange::Byte128,batch.material_blend==0x21u,true,&scissor))return false;
        }
    }
    return true;
}

bool render_computer(recvx::QuadRenderer &renderer, MessageTextureCache &fonts,
    const RecvxComputerFrame &frame)
{
    const auto failed=[&](const char *stage,const RecvxComputerDraw *draw=nullptr) {
        fprintf(stderr,"Native boundary failure: boundary=computer.present caller=render_computer "
            "number=%u mode=%u/%u room=%d/%d frame=%d generation=%llu stage=%s "
            "draw=%d count=%u texture=%d color=0x%08x rect=%.6f/%.6f/%.6f/%.6f "
            "priority=%.6f renderer_error=%s\n",unsigned(sys->com_num),unsigned(sys->com_md0),
            unsigned(sys->com_md1),int(sys->stg_no),int(sys->rom_no),sys->eor_ct,
            static_cast<unsigned long long>(recvx_monitor_room_generation()),stage,
            draw ? int(draw-frame.draws) : -1,frame.count,draw ? draw->texture : -2,
            draw ? draw->color : 0u,draw ? draw->x1 : 0.0f,draw ? draw->y1 : 0.0f,
            draw ? draw->x2 : 0.0f,draw ? draw->y2 : 0.0f,draw ? draw->priority : 0.0f,
            renderer.error());
        return false;
    };
    const float black[4]={0,0,0,1};
    if(frame.count>RECVX_COMPUTER_MAX_DRAWS)return failed("draw-count");
    if(!renderer.clear(black))return failed("clear");
    if(!renderer.finish_scene())return failed("finish-scene");
    constexpr unsigned first=recvx::QuadRenderer::computer_texture_slot;
    std::vector<const RecvxComputerDraw*> ordered;
    ordered.reserve(frame.count);
    for(unsigned i=0;i<frame.count;++i)ordered.push_back(&frame.draws[i]);
    // Original reciprocal Z: larger positive priority is nearer. Stable ties
    // preserve the source submission order; presentation never advances work.
    std::stable_sort(ordered.begin(),ordered.end(),[](const auto *a,const auto *b){return a->priority<b->priority;});
    bool character_drawn=false;
    for(const auto *draw:ordered) {
        if(frame.character.active && !character_drawn && draw->priority>=1.0f) {
            if(!render_computer_character(renderer,frame.character))return failed("character");
            character_drawn=true;
        }
        if(draw->x2==draw->x1 || draw->y2==draw->y1)continue;
        if(draw->texture< -1 || draw->texture>2)return failed("texture-range",draw);
        const uint32_t color=draw->color;
        if(draw->texture<0) {
            // njDrawPolygon2D keeps RGB bytes; they are not a /128 tint.
            // Box-line endpoints are fractional during the source sine animation.
            const recvx::Quad quad={draw->x1,draw->y1,draw->x2,draw->y2,0,0,0,0,{1,1,1,1}};
            if(!renderer.draw_polygon_rect(quad,color))return failed("polygon",draw);
            continue;
        }
        if(!renderer.select_texture(first+unsigned(draw->texture)))return failed("select-texture",draw);
        const auto alpha=[&](unsigned shift) {
            return float((((color>>shift)&255u)+1u)>>1u)/128.0f;
        };
        recvx::Quad quad={draw->x1,draw->y1,draw->x2,draw->y2,
            draw->u1,draw->v1,draw->u2,draw->v2,
            {alpha(16),alpha(8),alpha(0),alpha(24)}};
        if(!renderer.draw(quad,draw->blend!=0,false))return failed("textured-quad",draw);
    }
    if(frame.character.active && !character_drawn && !render_computer_character(renderer,frame.character))return failed("character");
    bool caption_handled=false;
    if(frame.caption.bytes && !recvx_game_computer_caption_draw(renderer,fonts.text,
        frame.caption,frame.caption_x,frame.caption_y,caption_handled))return failed("caption");
    if(!caption_handled && frame.message.count && (!fonts.prepare(renderer) || !render_message(renderer,fonts,&frame.message)))
        return failed("message");
    return !renderer.debug_errors() || failed("d3d-debug");
}

constexpr float map_projection[16]={1.0f/320,0,0,0, 0,-1.0f/240,0,0, 0,0,1,0, -1,1,0,1};

// FsubZoomScreen surrounds the viewport and leaves an octagonal opening
// for FsubCompass. Submit the translucent regions together, without Z writes.
bool render_map_border(recvx::QuadRenderer &renderer,const RecvxMapFrame &frame)
{
    constexpr float d=22.627417f; // 32 * sin(8192)
    constexpr float x=585,y=64;
    constexpr recvx::RoomVertex mask[]={
        {0,0,1,0,1,0},{553,0,1,0,1,0},{553,64,1,0,1,0},{0,64,1,0,1,0},
        {617,0,1,0,1,0},{640,0,1,0,1,0},{640,480,1,0,1,0},{617,480,1,0,1,0},
        {0,64,1,0,1,0},{56,64,1,0,1,0},{56,480,1,0,1,0},{0,480,1,0,1,0},
        {56,417,1,0,1,0},{585,417,1,0,1,0},{585,480,1,0,1,0},{56,480,1,0,1,0},
        {x-d,y-d,1,0,1,0},{x,y-32,1,0,1,0},{x+d,y-d,1,0,1,0},{617,64,1,0,1,0},
        {x+d,y+d,1,0,1,0},{x,y+32,1,0,1,0}};
    constexpr uint16_t faces[]={
        0,1,2,0,2,3, 4,5,6,4,6,7, 8,9,10,8,10,11, 12,13,14,12,14,15,
        1,2,16,1,16,17,1,17,4,4,17,18,4,18,19, 7,19,20,7,20,21,7,21,14};
    constexpr float shade[]={0,0,0,128.0f/255};
    if (!renderer.draw_room(mask,static_cast<uint32_t>(std::size(mask)),faces,static_cast<uint32_t>(std::size(faces)),map_projection,
            shade,-1,true,true,nullptr,nullptr,false)) return false;
    const float c=frame.compass_cos,s=frame.compass_sin;
    auto point=[=](float u,float v) -> recvx::RoomVertex {
        const float scale=4.0f/(4.0f+u*s*4.0f/500);
        return {320+(265+1.174f*u*c)*scale,240-(178+v)*scale,1,0,1,0};
    };
    const recvx::RoomVertex needle[]={point(0,-30),point(-12,-22),point(12,-22),point(0,30)};
    constexpr uint16_t indices[]={0,1,2,2,1,3};
    constexpr float green[]={0,192.0f/255,0,96.0f/255};
    return renderer.draw_room(needle,4,indices,6,map_projection,green,-1,true,true,nullptr,nullptr,false);
}

// MapDrawBackground, FsubZoomCursor and the X/Z gauges use the same
// 640x480 projection as the atlas. Batch lines before scene resolve.
bool render_map_lines(recvx::QuadRenderer &renderer,const RecvxMapFrame &frame,bool grid)
{
    recvx::LineVertex vertices[136]; // 20+16 grid or 16 border + 2 cursor + 6 ends + 42 ticks
    unsigned used=0;
    auto line=[&](float x,float y,float u,float v,uint32_t argb) {
        const uint32_t color=(argb&0xffffffu)|((((argb>>24)+1u)>>1)<<24);
        vertices[used++]={x,y,1,color};
        vertices[used++]={u,v,1,color};
    };
    if (grid) {
        for (int x=16;x<640;x+=32) line(float(x),0,float(x),480,0xff003000u);
        for (int y=0;y<=480;y+=32) line(0,float(y),640,float(y),0xff003000u);
    } else {
        constexpr uint32_t edge=0xff006000u;
        line(56,64,553,64,edge);
        line(585,96,585,417,edge);
        line(585,417,56,417,edge);
        line(56,417,56,64,edge);
        line(0,240,56,240,edge);
        line(585,240,640,240,edge);
        line(320,0,320,64,edge);
        line(320,417,320,480,edge);
        constexpr float d=22.627417f;
        constexpr float ring[][2]={{553,64},{585-d,64-d},{585,32},{585+d,64-d},
                                    {617,64},{585+d,64+d},{585,96},{585-d,64+d},{553,64}};
        for (unsigned i=1;i<std::size(ring);++i)
            line(ring[i-1][0],ring[i-1][1],ring[i][0],ring[i][1],edge);
        if (frame.gauge_scale<=0) return renderer.draw_lines(vertices,used,map_projection,false);
        line(56,240,585,240,frame.cursor_color);
        line(320,64,320,417,frame.cursor_color);
        constexpr uint32_t gauge=0xc0a0a0a0u;
        const float dz=frame.gauge_scale,dx=1.174f*dz;
        const float top=416-100*dz,right=57+100*dx;
        const float y0=0.5f+std::floor(top),x1=0.5f+std::floor(right);
        line(49.5f,y0,56,y0,gauge);
        line(56,y0,56,416.5f,gauge);
        line(49.5f,416.5f,56,416.5f,gauge);
        line(56.5f,417,56.5f,423.5f,gauge);
        line(56.5f,417,x1,417,gauge);
        line(x1,417,x1,423.5f,gauge);
        for (int axis=0;axis<2;++axis) {
            const float start=1000+((axis?frame.gauge_z:frame.gauge_x)-50)/5;
            const float first=std::ceil(start);
            for (int i=0;i<=20;++i) {
                const float offset=5*(first-start+float(i));
                if (offset>100) break;
                const int tick=static_cast<int>(first)+i;
                const float size=tick%10==0?9.0f:tick%2==0?5.0f:3.0f;
                if (axis) {
                    const float y=0.5f+std::floor(top+offset*dz);
                    line(57,y,57+size,y,gauge);
                } else {
                    const float x=0.5f+std::floor(57+offset*dx);
                    line(x,416-size,x,416,gauge);
                }
            }
        }
    }
    return renderer.draw_lines(vertices,used,map_projection,false);
}

#include "map_prompts.inc"

bool render_map(recvx::QuadRenderer &renderer,MessageTextureCache &fonts,const RecvxMapFrame &frame)
{
    constexpr unsigned atlas=recvx::QuadRenderer::map_texture_slot;
    // The map owns a different projection and cannot borrow room temporal history.
    renderer.temporal_scene(frame.generation,0x900000000ull);
    const float background[4]={0,frame.visible?8.0f/255.0f:0.0f,0,1};
    if (!renderer.clear(background)) return false;
    if (frame.visible) {
        if (!render_map_lines(renderer,frame,true)) return false;
        for (unsigned i=0;i<frame.count;++i) {
            const auto &draw=frame.draws[i];
            const auto &geometry=*draw.geometry;
            if (!geometry.index_count) continue;
            const float *m=draw.matrix;
            std::vector<recvx::RoomVertex> transformed;
            transformed.reserve(geometry.vertex_count);
            for (unsigned j=0;j<geometry.vertex_count;++j) {
                const auto &v=geometry.vertices[j];
                transformed.push_back({
                    v.x*m[0]+v.y*m[4]+v.z*m[8]+m[12],
                    v.x*m[1]+v.y*m[5]+v.z*m[9]+m[13],
                    v.x*m[2]+v.y*m[6]+v.z*m[10]+m[14],0,1,0});
            }
            if (!renderer.draw_room(transformed.data(),geometry.vertex_count,geometry.indices,
                geometry.index_count,frame.view_projection,draw.color,-1,draw.color[3]<1.0f))
                return false;
        }
    }
    if (frame.visible && (!render_map_border(renderer,frame) || !render_map_lines(renderer,frame,false))) return false;
    if (!renderer.finish_scene()) return false;
    if (frame.visible && frame.generation) {
        for (unsigned i=0;i<2;++i) {
            auto &cache=fonts.map_source[i];
            if (!frame.rgba[i]) {
                if (renderer.texture_available(atlas+i) && !renderer.release_texture(atlas+i)) return false;
                cache={};
                continue;
            }
            const size_t bytes=size_t(frame.width[i])*frame.height[i]*4u;
            if (fonts.map_language[i]==unsigned(recvx_ui_language()) &&
                fonts.map_revision[i]==recvx_ui_font_revision() &&
                renderer.texture_available(atlas+i) && cache.width==frame.width[i] &&
                cache.height==frame.height[i] && cache.bytes.size()==bytes && bytes &&
                !std::memcmp(cache.bytes.data(),frame.rgba[i],bytes)) continue;
            recvx::TexturePixels image{frame.width[i],frame.height[i],frame.rgba[i],bytes};
            recvx::art::Image storage;
            recvx::art::atlas("map",image,storage);
            if (!renderer.texture_slot(atlas+i,image.width,image.height,image.rgba,image.size)) return false;
            cache.kind=storage.kind;
            fonts.map_language[i]=unsigned(recvx_ui_language());
            fonts.map_revision[i]=recvx_ui_font_revision();
            cache.width=frame.width[i];
            cache.height=frame.height[i];
            cache.bytes.assign(frame.rgba[i],frame.rgba[i]+bytes);
        }
        std::vector<RecvxUiLine> hints;
        bool heading=false;
        if (frame.gauge_scale>0 &&
            !renderer.draw_polygon_rect({441,353,610,417,0,0,0,0,{1,1,1,1}},0xa0000806u)) return false;
        for (unsigned i=0;i<frame.sprite_count;++i) {
            const auto &s=frame.sprites[i];
            recvx::Quad quad={s.left,s.top,s.right,s.bottom,s.u0,s.v0,s.u1,s.v1,{1,1,1,1}};
            if(s.atlas==1u) {
                if(!heading)heading=map_heading(frame.page_entry,hints);
                if(heading)continue;
            }
            if (s.atlas>1u || !frame.rgba[s.atlas] || !renderer.select_texture(atlas+s.atlas) ||
                !renderer.draw_adv(quad,s.color,true,true)) return false;
        }
        map_prompts(frame,hints);
        if(!hints.empty() && !recvx_ui_text_draw(renderer,recvx::QuadRenderer::map_prompt_slot,
            fonts.map_prompts,hints))return false;
    }
    uint32_t color;
    const int fade=recvx_screen_fade_color(&color);
    return fade>=0 && (!fade || renderer.draw_screen_fade(color)) && !renderer.debug_errors();
}

#include "mercenaries_music.inc"
#include "music_gallery.inc"
#include "title_options.inc"

bool render_options(recvx::QuadRenderer &renderer,const RecvxOptionsFrame &frame,
                    TitleOptions *page=nullptr)
{
    const float black[4]={0,0,0,1};
    if(frame.count>RECVX_OPTIONS_MAX_DRAWS || !renderer.clear(black) || !renderer.finish_scene())return false;
    if(!frame.count)return !renderer.debug_errors();
    constexpr unsigned first=recvx::QuadRenderer::options_texture_slot;
    if(!recvx::menu::ensure_white(renderer))return false;
    std::vector<const RecvxOptionsDraw*> ordered;
    ordered.reserve(frame.count);
    for(unsigned i=0;i<frame.count;++i)ordered.push_back(&frame.draws[i]);
    // Ninja submits opaque primitives immediately, then drains transparent OT.
    std::stable_sort(ordered.begin(),ordered.end(),[](const auto *a,const auto *b){
        if(a->blend!=b->blend)return a->blend<b->blend;
        return a->blend && a->priority<b->priority;
    });
    unsigned gradient=0;
    // Place the PC panel above the opaque source background and beneath
    // the original fade and screen saver. Ranking uses no panel.
    bool plate=page && page->visible();
    for(size_t index=0;index<ordered.size();++index) {
        const auto *draw=ordered[index];
        if(plate && draw->blend) {
            if(!page->draw(renderer,first+4u))return false;
            plate=false;
        }
        if(draw->texture< -1 || draw->texture>2)return false;
        const auto &source=draw->quad;
        recvx::Quad quad={source.x1,source.y1,source.x2,source.y2,source.u1,source.v1,source.u2,source.v2,{1,1,1,1}};
        if(draw->texture>=0) {
            // Only join the exact adjacent opaque source pairs. Color bars,
            // scrolling strips and the ranking notices retain their own order.
            if(index+1u<ordered.size() && !draw->blend) {
                const auto &next=*ordered[index+1u];
                const auto &q=next.quad;
                const bool rank=draw->texture==0 && next.texture==1 && source.x1==0 &&
                    source.y1==0 && source.x2==512 && source.y2==480 &&
                    q.x1==512 && q.x2==640 && q.y1==0 && q.y2==480;
                const bool option=draw->texture==2 && next.texture==2 && source.x1==0 &&
                    source.y1==96 && source.x2==321 && source.y2==383 &&
                    q.x1==320 && q.x2==641 && q.y1==96 && q.y2==383;
                const unsigned wall=first+(rank?2u:3u);
                if((rank || option) && !next.blend && draw->top_color==next.top_color &&
                   renderer.artwork_available(wall)) {
                    auto rect=rank ? renderer.artwork_rect() : renderer.artwork_rect(96,384);
                    if(option) { rect.v0=0.2f; rect.v1=0.8f; }
                    if(!renderer.select_texture(wall) || !renderer.draw_adv(rect,draw->top_color,false,true))return false;
                    ++index;
                    continue;
                }
            }
            if(!renderer.select_texture(first+unsigned(draw->texture)) ||
               !renderer.draw_adv(quad,draw->top_color,draw->blend!=0,draw->linear!=0))return false;
            continue;
        }
        if(draw->top_color==draw->bottom_color && draw->blend) {
            // njDrawPolygon keeps RGB bytes and uses alpha >> 25 for GS blending.
            if(!renderer.draw_solid(quad,draw->top_color,0))return false;
            continue;
        }
        unsigned slot=first+4u;
        bool linear=draw->linear!=0;
        if(draw->texture<0 && draw->top_color!=draw->bottom_color) {
            if(gradient>=8u)return false;
            slot=first+5u+gradient++;
            uint8_t colors[8];
            for(unsigned row=0;row<2u;++row) {
                const uint32_t color=row ? draw->bottom_color : draw->top_color;
                const unsigned shifts[4]={16,8,0,24};
                for(unsigned component=0;component<4u;++component) {
                    colors[row*4u+component]=component<3u ? uint8_t(color>>shifts[component]) : uint8_t(255);
                }
            }
            if(!renderer.texture_available(slot) && !renderer.texture_slot(slot,1,2,colors,sizeof(colors)))return false;
            quad.u0=quad.u1=0.5f;quad.v0=0.25f;quad.v1=0.75f;linear=true;
        } else {
            const uint32_t color=draw->top_color;
            quad.color[0]=float((color>>16)&255u)/255.0f;
            quad.color[1]=float((color>>8)&255u)/255.0f;
            quad.color[2]=float(color&255u)/255.0f;
            quad.color[3]=1;
        }
        if(!renderer.select_texture(slot) || !renderer.draw(quad,draw->blend!=0,linear))return false;
    }
    if(plate && !page->draw(renderer,first+4u))return false;
    return !renderer.debug_errors();
}

// Task 13 owns scoring, timing, input and retirement. Borrow only this scan's
// commands. Group 7 shares the Options atlas while the two tasks are exclusive.
bool render_ranking(recvx::QuadRenderer &renderer, MessageTextureCache &fonts,
                          const RecvxRankingFrame &frame)
{
    if (frame.notice_start > frame.count || frame.count > RECVX_MESSAGE_MAX_GLYPHS ||
        frame.background.count > 2u || !render_options(renderer, frame.background) ||
        (frame.count && !fonts.prepare(renderer))) return false;
    // 368 also holds the story retry count. Only battle results have message 264.
    bool battle=false,story=false;
    for(unsigned j=0;j<frame.notice_start;++j) {
        const auto &label=frame.origins[j];
        if(!label.bytes)continue;
        if(label.index==264u) {battle=true;break;}
        if(label.index==265u)story=true;
    }
    // Each layer owns its own cache and original fade order.
    for(unsigned layer=0;layer<2u;++layer) {
        if(layer && (frame.fade_argb>>24) && !renderer.draw_screen_fade(frame.fade_argb))return false;
        const unsigned end=layer?frame.count:frame.notice_start;
        std::vector<RecvxUiLine> lines;
        for(unsigned j=layer?frame.notice_start:0u;j<end;) {
            const auto &g=frame.characters[j];
            const auto &origin=frame.origins[j];
            const unsigned color=frame.glyphs[j].argb;
            unsigned next=j+1u;
            while(next<end && frame.origins[next].bytes==origin.bytes &&
                  (origin.bytes || (frame.characters[next].y==g.y &&
                   frame.characters[next].x>frame.characters[next-1u].x &&
                   frame.characters[next].x-frame.characters[next-1u].x<48.0f &&
                   frame.glyphs[next].argb==color)))++next;
            std::wstring text;
            if(origin.bytes)text=recvx_game_result_label(origin);
            if(text.empty())for(unsigned k=j;k<next;++k) {
                const auto code=frame.characters[k].code;
                if(code>94u) {
                    // Preserve regional glyphs when a local pack is absent.
                    for(unsigned n=j;n<next;++n) {
                        const auto &glyph=frame.glyphs[n];
                        const auto &a=glyph.vertices[0],&b=glyph.vertices[2];
                        const recvx::Quad q={a.x,a.y,b.x,b.y,(float(a.u)+0.5f)/256,(float(a.v)+0.5f)/256,
                            (float(b.u)+0.25f)/256,(float(b.v)+0.25f)/256,{1,1,1,1}};
                        if(glyph.texture_slot>=4u || !renderer.select_texture(
                            recvx::QuadRenderer::message_texture_slot+glyph.texture_slot) ||
                           !renderer.draw_message(q,glyph.argb))return false;
                    }
                    text.clear();break;
                }
                text+=wchar_t(code+32u);
            }
            j=next;
            if(text.empty())continue;
            const bool title=origin.bytes && (origin.index==264u || origin.index==265u);
            const bool split=battle && !title && !layer;
            // DispRankingData00 positions individual atlas glyphs. Anchor the
            // shaped label and the complete value to opposite column edges.
            const bool row=story && !battle && !layer && !title;
            const bool value=row && !origin.bytes;
            const int x=layer || title?24:split?(g.x>320?326:6):
                row?(value?422:26):int(std::lround(g.x))-6;
            const int width=layer || title?592:split?308:row?(value?188:372):
                origin.bytes?372:632-x;
            const int y=int(std::lround(g.y))-(value?8:6);
            RecvxUiLine box{text,x,y,width,82,
                title?30u:origin.bytes?22u:26u,color,layer!=0 || title || split};
            box.region=RecvxUiRegion::Message;
            box.right_aligned=value;
            if(!recvx_ui_paragraph(box,text.size(),renderer.ui_pixel_density(),lines,2,10))return false;
        }
        if(!lines.empty() && !recvx_ui_text_draw(renderer,layer?recvx::QuadRenderer::unlock_slot:
            recvx::QuadRenderer::result_slot,layer?fonts.text.unlocks:fonts.text.results,lines))return false;
    }
    return !renderer.debug_errors();
}

// bhDrawGeneralPurposeWater consumes the first special object in these rooms.
static bool general_purpose_water_index(const RecvxMonitorDrawViewContext &view,
    const RecvxRoomRuntimeView &room,unsigned &index)
{
    index=UINT32_MAX;
    const unsigned key=view.stage*100u+view.room;
    if(!(view.part_flags&4u) || (key!=113u && key!=306u && key!=706u && key!=710u && key!=911u))
        return true;
    // The initial draw can precede the first object-list publication.
    if(!room.object_draw_list_generation)return true;
    unsigned count=0;
    return !recvx_room_object_list_count(&room,2u,&count) &&
        (!count || !recvx_room_object_list_index(&room,2u,0u,&index));
}

int capture_room_models(recvx::QuadRenderer &renderer,
    RecvxNativeRoomObjectPresenter *owners,const RecvxMonitorDrawViewContext &view,unsigned phase,
    std::vector<RecvxNativeCnkModelSnapshot> &models)
{
    if(!owners || phase>2u || !view.model_snapshot_scope || !models.empty() ||
       view.generation!=recvx_monitor_room_generation())return -1;
    /* Readback/alternate-animation diagnostics have no valid framebuffer at
     * the source snapshot point. Refuse before texture/skin side effects. */
    const char *diagnostics[]={"RECVX_ROOM_ACTOR_CLIP","RECVX_ROOM_ACTOR_FRAME","RECVX_ROOM_ACTOR_SLOT",
        "RECVX_ACTOR_NODE_TRACE","RECVX_REAR_HEAD_BATCH_STEM","RECVX_ROOM_OBJECT_TRACE",
        "RECVX_MEDICINE_NODE_STEM","RECVX_CHAIR_NODE_STEM"};
    for(const auto *name:diagnostics) {
        char *value=nullptr;size_t n=0;native_capture_env(&value,&n,name);
        const bool requested=value && *value;free(value);if(requested)return -1;
    }
    const auto *room=recvx_monitor_room_resource();const auto *runtime=recvx_monitor_room_runtime();
    if(!room || !runtime)return -1;
    recvx::RoomFog fog{};fog.enabled=view.movie_fog>0;
    const auto *fog_state=view.fog.valid?&view.fog:nullptr;
    if(fog.enabled && !fog_state)return -1;
    if(fog_state){fog.color=fog_state->color;fog.near_z=fog_state->near_z;fog.far_z=fog_state->far_z;}
    try {
        RecvxNativeCnkCaptureScope capture(models);
        if(phase==2u) {
            if(view.part_flags&0x20u) {
                RecvxRoomDrawList list{};char error[192]{};
                if(recvx_room_build_draw_list(room,&view.camera,&list,error,sizeof(error)))return -1;
                static RecvxNativeRoomGeometryCache geometry;
                RecvxNativeRoomGeometryCache::Model *checked=nullptr;
                for(unsigned at=0;at<list.count;++at) {
                    const auto &draw=list.objects[at];
                    const auto *part=geometry.get(view.generation,*room,draw.object_index,error,sizeof(error),checked);
                    if(!part)return -1;
                    RecvxNativeCnkModelScope model(0x1700000000ull+draw.object_index,0,false);
                    static thread_local recvx::cnk::NodeScratch node_scratch;
                    recvx::cnk::MapTransform transform;
                    if (!transform.prepare(draw.world) || !node_scratch.begin(*part)) return -1;
                    // 采集只保存世界坐标，回放时再按反射视图采雾。
                    const auto prepare_vertex = [&](unsigned index, recvx::RoomVertex &v) {
                        v = transform.apply(part->vertices[index], draw.world);
                        return true;
                    };
                    for(unsigned b=0;b<part->batch_count;++b) {
                        const auto &batch=part->batches[b];
                        const unsigned texture=batch.texture_word&0xfffu;
                        const bool textured=recvx_room_primitive_textured(batch.primitive_opcode)!=0;
                        if((textured && ((batch.texture_word&0x2000u) || (batch.texture_word>>14)>1u ||
                            texture>=recvx_monitor_room_main_texture_count())) ||
                           (batch.material_blend!=0x25u && batch.material_blend!=0x21u))return -1;
                        if (!node_scratch.expand(*part, b, prepare_vertex)) return -1;
                        RecvxNativeCnkMaterial material{};const uint32_t color=batch.diffuse_bgra;
                        material.color[0]=float((color>>16)&255u)/255.0f;material.color[1]=float((color>>8)&255u)/255.0f;
                        material.color[2]=float(color&255u)/255.0f;material.color[3]=float(color>>24)/255.0f;
                        material.texture_slot=textured?static_cast<int>(texture+2u):-1;
                        material.linear=(batch.texture_word>>14)!=0;material.fog=&fog;
                        material.additive=batch.material_blend==0x21u;material.source_control_flags=0x12500u;
                        recvx::RoomLighting lighting{};
                        if(view.light.valid && recvx_native_material_uses_lighting(batch.primitive_opcode,batch.strip_flags)) {
                            if(!recvx_native_material_lighting(view.light,runtime->state,batch.ambient_bgra,
                                runtime->state.ambient_room,1.0f,lighting))return -1;
                            if(view.game_flags&0x80u) {
                                recvx::RoomLighting easy{};
                                if(!recvx_native_auxiliary_lighting(view.stage,view.camera,easy))return -1;
                                std::copy_n(lighting.ambient,3,easy.ambient);lighting=easy;
                                material.camera_light=true;material.lighting_stage=view.stage;
                            }
                            material.lighting=&lighting;
                        }
                        if(textured && wardrobe::hide_suit(view,draw.object_index,texture))continue;
                        if(!recvx_native_cnk_packet_present(renderer,*part,b,node_scratch.corners(),batch.index_count,
                            view.camera,view,material))return -1;
                    }
                    if(!wardrobe::display(draw.object_index,renderer,view.camera,fog,fog_state,view))return -1;
                    if(!model.finish())return -1;
                }
            }
        } else if(!phase) {
            unsigned water_index;
            if(!general_purpose_water_index(view,*runtime,water_index))return -1;
            if(!render_room_actors(renderer,*room,view.camera,
                    fog,fog_state,true,true))return -1;
            for(unsigned group=0;group<3u;++group) {
                unsigned count=0;if(recvx_room_object_list_count(runtime,group,&count))return -1;
                for(unsigned at=0;at<count;++at) {
                    unsigned object=0;if(recvx_room_object_list_index(runtime,group,at,&object))return -1;
                    if(group==2u && object==water_index)continue;
                    if(object<2u) {
                        if(!render_player_hands(renderer,view.camera,fog,fog_state,object,true))return -1;
                    } else if(object==2u) {
                        if(!recvx_native_player_model_present(renderer,view.camera,fog,fog_state,4,true))return -1;
                    } else {
                        if(object<4u || object>=RECVX_ROOM_RUNTIME_MAX_OBJECTS ||
                           !recvx_native_room_object_present(renderer,owners[object-4u],*room,view.camera,fog,object,false,group))return -1;
                    }
                }
            }
            if(runtime->item_count>RECVX_ROOM_RUNTIME_MAX_ITEMS)return -1;
            for(unsigned item=0;item<runtime->item_count;++item)
                if(!recvx_native_room_object_present(renderer,owners[RECVX_ROOM_RUNTIME_MAX_OBJECTS+item],
                    *room,view.camera,fog,item,true))return -1;
        } else {
            if(!render_room_actors(renderer,*room,view.camera,fog,fog_state,true) ||
               !recvx_native_player_model_present(renderer,view.camera,fog,fog_state))return -1;
            unsigned water_index;
            if(!general_purpose_water_index(view,*runtime,water_index))return -1;
            if(water_index!=UINT32_MAX && !recvx_native_room_object_present(renderer,
                owners[water_index-4u],*room,view.camera,fog,water_index,false,2u,true))return -1;
        }
        return capture.complete()?0:-1;
    } catch(const std::bad_alloc &){return -1;}
}

#include "room_camera_framing.inc"
#include "room_visibility.inc"
#include "versions/ps2/runtime/player_control.h"

static bool render_thermometer(recvx::QuadRenderer &renderer,const RecvxMonitorDrawViewContext &view)
{
    if(!(view.state_flags&0x40000000u))return true;
    const auto &draw=view.thermometer;
    const unsigned scratch=recvx::QuadRenderer::effect_texture_slot;
    if(draw.count<4u || draw.count>6u ||
       !renderer.room_model_texture_bind(view.generation,draw.texture_stream,draw.texture_slot,scratch) ||
       !renderer.select_texture(scratch))return false;
    for(unsigned i=0;i<draw.count;++i) {
        recvx::RotatedQuad quad{};
        for(unsigned vertex=0;vertex<4u;++vertex) {
            const auto &source=draw.quads[i][vertex];
            quad.position[vertex][0]=source.xyz[0]-1728.0f;
            quad.position[vertex][1]=source.xyz[1]-1808.0f;
            quad.uv[vertex][0]=source.stq[0];
            quad.uv[vertex][1]=source.stq[1];
        }
        for(unsigned channel=0;channel<4u;++channel)
            quad.color[channel]=static_cast<float>(draw.quads[i][0].rgba[channel])/128.0f;
        if(!renderer.draw_rotated_batch(&quad,1,true,false,true))return false;
    }
    return true;
}

static bool render_weapon_scope(recvx::QuadRenderer &renderer, const RecvxMonitorDrawViewContext &view)
{
    if (!(view.state_flags & 0x800000u) || (view.camera_flags & 2u) ||
        recvx_monitor_inventory_ui_active()) return true;

    const auto *weapon = recvx_monitor_player_weapon_state();
    if (!weapon || weapon->control_failed) return false;
    const auto &right = weapon->hands[0];
    const auto *hand = right.hand;
    if (!hand || !hand->textures || !hand->texture_count) return false;
    if (!weapon->resource) return false;
    const auto &resource = *weapon->resource;
    // The supplemental atlas follows both original hand lists in the same batch.
    // Other short lists preserve njSetTextureNum's original slot-zero fallback.
    const bool shared_atlas = resource.scope_atlas.rgba != nullptr;
    const unsigned atlas_index = hand->texture_count > 2u ? 2u : 0u;
    const auto &atlas = shared_atlas ? resource.scope_atlas.info : hand->textures[atlas_index].info;
    const unsigned texture_slot = shared_atlas ?
        resource.hands[0].texture_count + resource.hands[1].texture_count :
        right.texture_first + atlas_index;
    if (!atlas.width || !atlas.height || texture_slot >= recvx::QuadRenderer::weapon_texture_capacity)
        return false;
    if (!renderer.select_texture(recvx::QuadRenderer::weapon_texture_slot + texture_slot))
        return false;

    // The source tint covers the scene. The reticle below keeps the centered HUD mapping.
    if (!renderer.draw_screen_fade(right.type == 13u ? 0x20804000u : 0x20008000u))
        return false;

    // njDrawPolygon2D converts (UV * 16 + 8) from a 12-bit fixed point ST.
    const auto st = [](float uv) { return (uv * 16.0f + 8.0f) / 4096.0f; };
    recvx::RotatedQuad quads[17];
    unsigned count = 0;
    const auto rect = [&](float x, float y, float width, float height, float u, float v, float u1, float v1) {
        quads[count++] = {{{x, y}, {x + width, y}, {x + width, y + height}, {x, y + height}},
            {{st(u), st(v)}, {st(u1), st(v)}, {st(u1), st(v1)}, {st(u), st(v1)}}, {1, 1, 1, 1}};
    };
    rect(280, 232, 80, 16, 0, 160, 160, 192);
    const int perspective = view.camera.perspective;
    for (unsigned ring = 0; ring < 2u; ++ring) {
        const float half_width = ring ? 56.0f : 64.0f;
        const float top = ring ? -112.0f : -128.0f;
        const float v = ring ? 112.0f : 64.0f;
        const float corners[4][2] = {{-half_width, top}, {half_width, top},
            {half_width, top + 24.0f}, {-half_width, top + 24.0f}};
        const float u1 = st(half_width * 4.0f);
        int angle = (ring ? -1 : 1) * (perspective - 11832);
        for (unsigned piece = 0; piece < 6u; ++piece, angle += 10922) {
            float sine, cosine;
            if (recvx_player_sincos(angle, &sine, &cosine)) return false;
            recvx::RotatedQuad quad{{}, {{st(0), st(v)}, {u1, st(v)},
                {u1, st(v + 48.0f)}, {st(0), st(v + 48.0f)}}, {1, 1, 1, 1}};
            for (unsigned i = 0; i < 4u; ++i) {
                const float x = corners[i][0], z = corners[i][1];
                quad.position[i][0] = 320.0f + x * cosine + z * sine;
                quad.position[i][1] = 240.0f - x * sine + z * cosine;
            }
            quads[count++] = quad;
        }
    }
    const float zoom = 100.0f - (2.2222223f * ((0.005493164f * static_cast<float>(perspective)) - 20.0f));
    const int digits[] = {10, static_cast<int>(zoom / 100.0f),
        static_cast<int>(zoom / 10.0f) % 10, static_cast<int>(zoom) % 10};
    for (unsigned i = 0; i < 4u; ++i) {
        const int digit = digits[i];
        if (digit < 0 || digit > 10) return false;
        const float u = static_cast<float>((digit % 8) * 32);
        const float v = static_cast<float>((digit / 8) * 32);
        rect(288.0f + 16.0f * static_cast<float>(i), 264, 16, 16, u, v, u + 31.0f, v + 31.0f);
    }
    return renderer.draw_rotated_batch(quads, count, true, false, true);
}

// Count adjacent successful DXGI returns in the room loop. A separate
// series keeps partial windows out of the existing cadence averages.
#ifndef RECVX_DISTRIBUTION
struct RoomPresentBudget {
    struct Counts {
        unsigned intervals=0, below180=0, below60=0;
        void add(int64_t elapsed, int64_t frequency) {
            ++intervals;
            // Equality meets either minimum. Compare ticks before rounding to ms.
            if(elapsed>frequency/180)++below180;
            if(elapsed>frequency/60)++below60;
        }
    };
    Counts scenes, retained, inventory, unfocused, focused_transition;
    bool previous_focused=false, previous_transition=false, transition_seen=false;
    bool peak_scene=false, peak_inventory=false, peak_unfocused=false, peak_transition=false;
    recvx::QuadRenderer::PresentStamp previous{};
    unsigned intervals=0, scene_misses=0, retained_misses=0, inventory_misses=0;
    int64_t longest=0;
    unsigned stage=0, room=0, room_case=0;
    unsigned frame=0;
    uint64_t generation=0;

    static bool transitioning() {
        return recvx_monitor_door_active() || recvx_monitor_retry_loading() || recvx_monitor_room_reveal_pending();
    }

    void record(recvx::QuadRenderer::PresentStamp stamp, int64_t frequency, bool scene, HWND window) {
        const auto prior=previous;
        const bool focused=GetForegroundWindow()==window;
        const bool transition=transitioning();
        const bool background=!previous_focused || !focused;
        const bool handoff=previous_transition || transition_seen || transition;
        previous_focused=focused;
        previous_transition=transition;
        transition_seen=false;
        previous=stamp;
        if(!prior.qpc || !stamp.qpc || stamp.serial!=prior.serial+1 || stamp.qpc<prior.qpc)return;
        ++intervals;
        const int64_t elapsed=stamp.qpc-prior.qpc;
        const bool in_inventory=recvx_monitor_inventory_ui_active()!=0;
        (scene ? scenes : retained).add(elapsed,frequency);
        if(in_inventory)inventory.add(elapsed,frequency);
        // Classify by the two endpoints. A transition can also span scans without a draw.
        if(background)unfocused.add(elapsed,frequency);
        else if(handoff)focused_transition.add(elapsed,frequency);
        if(intervals==1 || elapsed>longest) {
            peak_scene=scene;
            peak_inventory=in_inventory;
            peak_unfocused=background;
            peak_transition=handoff;
            longest=elapsed;
            stage=static_cast<uint8_t>(sys->stg_no);
            room=static_cast<uint8_t>(sys->rom_no);
            room_case=static_cast<uint8_t>(sys->rcase);
            frame=static_cast<unsigned>(sys->eor_ct);
            generation=recvx_monitor_room_generation();
        }
        // Strictly above 120 Hz requires a gap below 1/120 second.
        if(elapsed < (frequency+119)/120)return;
        if(scene)++scene_misses;
        else ++retained_misses;
        if(in_inventory)++inventory_misses;
    }

    void flush(unsigned fps, int64_t frequency, bool discontinuity) {
        if(intervals) {
            fprintf(stderr,"Native present budget: target_hz=%u budget_hz=120 intervals=%u scene_ge_budget=%u "
                "retained_ge_budget=%u inventory_ge_budget=%u max_interval_ms=%.6f "
                "peak_end_room=%u/%u/%u generation=%llu frame=%u partial=%u gap_hz=180/60 "
                "scene_intervals=%u scene_below180=%u scene_below60=%u "
                "retained_intervals=%u retained_below180=%u retained_below60=%u "
                "inventory_intervals=%u inventory_below180=%u inventory_below60=%u "
                "unfocused_intervals=%u unfocused_below180=%u unfocused_below60=%u "
                "focused_transition_intervals=%u focused_transition_below180=%u focused_transition_below60=%u "
                "peak_scene=%u peak_inventory=%u peak_unfocused=%u peak_transition=%u scope=room-dxgi-s-ok\n",
                fps,intervals,scene_misses,retained_misses,inventory_misses,1000.0*static_cast<double>(longest)/static_cast<double>(frequency),
                stage,room,room_case,static_cast<unsigned long long>(generation),frame,unsigned(discontinuity),
                scenes.intervals,scenes.below180,scenes.below60,
                retained.intervals,retained.below180,retained.below60,
                inventory.intervals,inventory.below180,inventory.below60,
                unfocused.intervals,unfocused.below180,unfocused.below60,
                focused_transition.intervals,focused_transition.below180,focused_transition.below60,
                unsigned(peak_scene),unsigned(peak_inventory),unsigned(peak_unfocused),unsigned(peak_transition));
        }
        intervals=scene_misses=retained_misses=inventory_misses=0;
        longest=0;
        scenes=retained=inventory=unfocused=focused_transition={};
        if(discontinuity) {
            previous={};
            transition_seen=false;
        }
    }
};
#endif

enum RoomFrameResult { RoomFrameFailed, RoomFrameSubmitted, RoomFrameDeferred };
static RoomFrameFailureContext room_frame_failure_context()
{
    const auto *view=recvx_monitor_draw_view_context();
    return {view?view->generation:recvx_monitor_room_generation(),view?view->view_serial:0,
        recvx_monitor_effect_packet_serial(view),view?view->event_tick:0u,
        view?view->script_pc:0u,view?view->task:-1};
}

static void report_room_frame_failure(recvx::QuadRenderer &renderer, const char *stage,
                                      const RoomFrameFailureContext &context = room_frame_failure_context())
{
    stopped_frame=context;
    // All callers pass fixed stage labels. Keep a bounded copy for runtime.log.
    snprintf(stopped_frame.stage,sizeof(stopped_frame.stage),"%s",stage);
    fprintf(stderr,"Native boundary failure: boundary=room.frame.host caller=render_attached_room "
        "stage=%s room=%u/%u/%u frame=%d generation=%llu view=%llu draw=%llu "
        "tick=%u task=%d script_pc=0x%x tasks=0x%08x suppressed=0x%08x renderer=%s monitor=%s\n",
        stage,static_cast<unsigned>(static_cast<uint8_t>(sys->stg_no)),
        static_cast<unsigned>(static_cast<uint8_t>(sys->rom_no)),
        static_cast<unsigned>(static_cast<uint8_t>(sys->rcase)),sys->eor_ct,
        static_cast<unsigned long long>(context.generation),
        static_cast<unsigned long long>(context.view),
        static_cast<unsigned long long>(context.draw),
        context.tick,context.task,context.script_pc,
        sys->tk_flg,sys->ts_flg,renderer.error(),recvx_monitor_failure());
}

// Process launch options only. Keep capture existence, eligibility and per-frame
// counters live. No camera, room resource or device handles are cached here.
struct RoomCaptureOptions {
    static std::wstring option(const wchar_t *name)
    {
        wchar_t *value = nullptr;
        size_t length = 0;
        native_capture_env(&value, &length, name);
        std::wstring result = value ? value : L"";
        free(value);
        return result;
    }
    bool light = !option(L"RECVX_ROOM_LIGHT_TRACE").empty();
    bool entities = !option(L"RECVX_ROOM_ENTITY_TRACE").empty();
    bool attachments = !option(L"RECVX_ATTACHMENT_TRACE").empty();
    bool frames = !option(L"RECVX_ROOM_FRAME_TRACE").empty();
    bool actor_clip = !option(L"RECVX_ROOM_ACTOR_CLIP").empty();
    std::wstring room = option(L"RECVX_ROOM_CAPTURE");
    std::wstring cinematic = option(L"RECVX_CINEMATIC_CAPTURE_STEM");
    std::wstring hand = option(L"RECVX_HAND_SEQUENCE_STEM");
    std::wstring seated = option(L"RECVX_SEATED_SEQUENCE_STEM");
    std::wstring drop = option(L"RECVX_DROP_SEQUENCE_STEM");
    std::wstring message = option(L"RECVX_MESSAGE_CAPTURE");
    std::wstring pickup = option(L"RECVX_PICKUP_CAPTURE");
};

static int render_attached_room_impl(recvx::QuadRenderer &renderer, HWND window,
                         const RecvxRoomGeometry &geometry, RecvxNativeRoomObjectPresenter (&object_owners)[RECVX_ROOM_RUNTIME_MAX_OBJECTS+RECVX_ROOM_RUNTIME_MAX_ITEMS],
                         RecvxNativeDoorPresenter &presenter, RecvxNativeTypewriterPresenter &typewriter,
                         RecvxNativeRoomEffectPresenter &effects, MessageTextureCache &fonts,
                         unsigned sync_interval, const char *&effect_present_stage, bool *load_retry_available)
{
#ifdef RECVX_INPUT
    if(const auto *state=reinterpret_cast<WindowState *>(GetWindowLongPtrW(window,GWLP_USERDATA))) {
        renderer.character_shadows(state->keyboard.graphics.character_shadows);
        effect_present_stage="display-adjust";
        if(!renderer.display_adjust(state->keyboard.display_offset_x,state->keyboard.display_offset_y))return false;
    }
#else
    (void)window;
#endif
    const auto *map=recvx_monitor_map_frame();
    if (!map) {
        effect_present_stage="map-texture-retirement";
        constexpr unsigned prompts=recvx::QuadRenderer::map_prompt_slot;
        if(renderer.texture_available(prompts) && !renderer.release_texture(prompts))return false;
        if(!fonts.map_prompts.key.empty())fonts.map_prompts={};
        constexpr unsigned atlas=recvx::QuadRenderer::map_texture_slot;
        for (unsigned i=0;i<2u;++i) {
            if (renderer.texture_available(atlas+i) && !renderer.release_texture(atlas+i)) return false;
            if (fonts.map_source[i].width) fonts.map_source[i]={};
        }
    }
    effect_present_stage="typewriter";
    const auto *menu = recvx_monitor_typewriter_menu();
    if (menu) {
        const auto *screen=recvx_monitor_typewriter_screen();
        bool occluded=false;
        const auto draw_menu=[&]() {
            return recvx_native_typewriter_present(&typewriter,screen,menu) &&
                renderer.present(occluded,sync_interval);
        };
        if (draw_menu()) return RoomFrameSubmitted;

        // Only a fresh Load selector owns a replayable CPU screen without a room.
        // Never repeat a source tick, card transfer, input sample or audio cue.
        using Phase=RecvxNativeRoomEffectPresenter::FrameState;
        if (!load_retry_available || !*load_retry_available || !renderer.device_lost() ||
            !screen || !menu->loading || map || recvx_monitor_room_ready() ||
            (menu->phase!=RECVX_TYPEWRITER_SELECT && menu->phase!=RECVX_TYPEWRITER_CONFIRM) ||
            presenter.generation || effects.generation || effects.texture_count ||
            effects.sprite_generation || !effects.plates.empty() ||
            effects.frame.state!=Phase::Empty || effects.mirror.state!=Phase::Empty ||
            effects.full_heat.state!=Phase::Empty) return RoomFrameFailed;

        *load_retry_available=false;
        fprintf(stderr,"Native load device recovery: frame=%d slot=%u phase=%u attempt=1 renderer=%s\n",
            sys->eor_ct,menu->selected+1u,static_cast<unsigned>(menu->phase),renderer.error());
        effect_present_stage="typewriter-device-recreate";
        if (!renderer.recreate_menu_device() || !attach_host_window(renderer,window)) return RoomFrameFailed;
        typewriter=RecvxNativeTypewriterPresenter{&renderer};
        effect_present_stage="typewriter-device-redraw";
        if (!draw_menu()) return RoomFrameFailed;
        fprintf(stderr,"Native load device recovery: frame=%d slot=%u redraw=ok occluded=%u\n",
            sys->eor_ct,menu->selected+1u,static_cast<unsigned>(occluded));
        return RoomFrameSubmitted;
    }
    if (!recvx_native_typewriter_present(&typewriter, nullptr, nullptr)) return false;
    const RecvxRankingFrame *ranking = nullptr;
    if (recvx_monitor_ranking_frame(&ranking)) {
        effect_present_stage="ranking";
        bool occluded = false;
        return ranking && render_ranking(renderer, fonts, *ranking) &&
            renderer.present(occluded, sync_interval);
    }
    effect_present_stage="options";
    const RecvxOptionsFrame *options=nullptr;
    if(recvx_monitor_options_frame(&options)) {
        bool occluded=false;
        auto *owner=reinterpret_cast<WindowState *>(GetWindowLongPtrW(window,GWLP_USERDATA));
        return options && render_options(renderer,*options,owner ? owner->options_panel : nullptr) &&
            renderer.present(occluded,sync_interval);
    }
    effect_present_stage="map";
    if (map) {
        bool occluded=false;
        return render_map(renderer,fonts,*map) && renderer.present(occluded,sync_interval);
    }
    effect_present_stage="computer";
    const RecvxComputerFrame *computer=nullptr;
    if(recvx_monitor_computer_frame(&computer)) {
        bool occluded=false;
        if(!computer || !render_computer(renderer,fonts,*computer))return false;
        if(renderer.present(occluded,sync_interval))return true;
        fprintf(stderr,"Native boundary failure: boundary=computer.present caller=render_attached_room "
            "number=%u mode=%u/%u room=%d/%d frame=%d generation=%llu stage=present renderer_error=%s\n",
            unsigned(sys->com_num),unsigned(sys->com_md0),unsigned(sys->com_md1),int(sys->stg_no),
            int(sys->rom_no),sys->eor_ct,static_cast<unsigned long long>(recvx_monitor_room_generation()),
            renderer.error());
        return false;
    }
    effect_present_stage="door";
    const RecvxDoorResource *door_resource=nullptr;
    const RecvxDoorFrame *door_frame=nullptr;
    if (recvx_monitor_door_blackout()) {
        bool occluded = false;
        return !recvx_native_door_blackout(&presenter) && renderer.present(occluded, sync_interval) &&
            !renderer.debug_errors();
    }
    if (recvx_monitor_door_frame(&door_resource,&door_frame)) {
        bool occluded=false;
        return !recvx_native_door_present(&presenter,door_resource,door_frame) &&
            renderer.present(occluded, sync_interval) && !renderer.debug_errors();
    }
#ifndef RECVX_DISTRIBUTION
    static const bool effect_benchmark=[]() {
        char *value=nullptr;size_t length=0;
        native_capture_env(&value,&length,"RECVX_EFFECT_BENCHMARK");
        const bool enabled=value && *value;free(value);return enabled;
    }();
    LARGE_INTEGER timing_frequency = {}, timing_begin = {}, timing_textures = {};
    LARGE_INTEGER timing_scene = {}, timing_diagnostics = {}, timing_end = {};
    LARGE_INTEGER timing_props = {}, timing_actors = {}, timing_items = {},
        timing_player = {}, timing_effects_begin = {}, timing_effects_end = {};
    QueryPerformanceFrequency(&timing_frequency);
    QueryPerformanceCounter(&timing_begin);
    const NativeWorkClock cpu_room_begin;
#endif
    // Prepare every font page before the first room/message frame. Scrolling
    // into a previously unused page must not trigger another decode/upload.
    effect_present_stage="font-prepare";
    if (recvx_monitor_effect_generation() && !fonts.prepare(renderer)) return false;
    static unsigned light_trace_samples = 0;
    static const RoomCaptureOptions captures;
#ifndef RECVX_DISTRIBUTION
    effects.trace_effect_geometry=captures.frames;
#endif
    bool sample_light = captures.light && light_trace_samples < 30u;
    if (recvx_monitor_inventory_room_hidden()) {
        effect_present_stage="inventory-only";
        const float black[4] = {0, 0, 0, 1};
        bool occluded = false;
        if (!renderer.clear(black) || !renderer.finish_scene()) return false;
#ifndef RECVX_DISTRIBUTION
        const NativeWorkClock inventory_begin;
#endif
        if (recvx_monitor_inventory_ui_active() && !render_inventory_background(renderer, fonts)) {
            fprintf(stderr, "Native inventory composition failed: monitor=%s renderer=%s\n",
                    recvx_monitor_failure(), renderer.error());
            return false;
        }
#ifndef RECVX_DISTRIBUTION
        const NativeWorkClock inventory_composed;
#endif
        if (!renderer.present(occluded, sync_interval) || renderer.debug_errors()) return false;
#ifndef RECVX_DISTRIBUTION
        const NativeWorkClock inventory_presented;
        const uint64_t inventory_generation=recvx_monitor_room_generation();
        const unsigned inventory_frame=static_cast<unsigned>(sys->eor_ct);
        native_slow_work("inventory.prepare-clear",cpu_room_begin,inventory_begin,inventory_generation,inventory_frame);
        native_slow_work("inventory.compose",inventory_begin,inventory_composed,inventory_generation,inventory_frame);
        native_slow_work("inventory.present-debug",inventory_composed,inventory_presented,inventory_generation,inventory_frame);
#endif
        const auto *capture = captures.pickup.c_str();
        RecvxPickupDisplaySnapshot pickup={};
        const bool requested=capture && *capture && recvx_monitor_inventory_ui_active() &&
            recvx_monitor_pickup_display_snapshot(&pickup) && pickup.input_ready &&
            GetFileAttributesW(capture)==INVALID_FILE_ATTRIBUTES;
        if (requested) {
            std::vector<uint8_t> pixels(640u*480u*4u);
            if (!renderer.readback(pixels.data(),pixels.size())) {return false;}
            FILE *file=nullptr;
            if (_wfopen_s(&file,capture,L"wb") || !file) {return false;}
            bool saved=fprintf(file,"P6\n640 480\n255\n")>0;
            size_t nonblack=0;
            for(size_t i=0;saved && i<pixels.size();i+=4) {
                saved=fwrite(pixels.data()+i,1,3,file)==3;
                if(pixels[i] || pixels[i+1] || pixels[i+2]) ++nonblack;
            }
            saved=fclose(file)==0 && saved;
            if(!saved) {return false;}
            fprintf(stderr,"Native pickup capture: item=%u textures=%u nonblack=%zu/307200 "
                "readback=device-inventory-frame path=%ls visual_correctness=unverified\n",
                pickup.item_id,pickup.texture_count,nonblack,capture);
        }
        return true;
    }
    effect_present_stage="view-context";
    const auto *published_context = recvx_monitor_draw_view_context();
    if (!published_context) {
        fprintf(stderr,"Native boundary failure: boundary=renderer.view-context caller=render_attached_room "
            "reason=completed-game-view-unavailable\n");
        return false;
    }
    RecvxMonitorDrawViewContext scene_context=*published_context;
    const bool prepared_main=recvx_monitor_effect_packets_prepared(&scene_context)!=0;
    const bool full_snapshot_main=scene_context.full_heat_scope!=0;
    recvx::SceneProjectionSample scene_sample{};
    effect_present_stage="effect-frame-admission";
    if(prepared_main) {
        const int ready=recvx_native_room_effect_frame_scene(effects,scene_context,scene_sample);
        if(ready<0) {
            recvx_monitor_effect_frame_refuse(scene_context.generation,
                recvx_monitor_effect_packet_serial(&scene_context));
            return false;
        }
        /* The source draw already ran. A changed target/config discards only
         * its presentation candidate; wait for the next Game, never refill. */
        if(!ready)return RoomFrameDeferred;
    }
    struct EffectFrameCompletion {
        RecvxNativeRoomEffectPresenter &owner;
        uint64_t generation, serial;
        bool active;
        const char *&stage;
        ~EffectFrameCompletion() {
            if(active) {
                std::fprintf(stderr,"Native boundary detail: boundary=effect.frame.host.abort stage=%s\n",stage);
                recvx_native_room_effect_frame_finish_present(owner,false);
                recvx_monitor_effect_frame_refuse(generation,serial);
            }
        }
        bool accept() {
            if(!active)return true;
            if(!recvx_native_room_effect_frame_finish_present(owner,true))return false;
            active=false;return true;
        }
    } effect_completion{effects,scene_context.generation,
        recvx_monitor_effect_packet_serial(&scene_context),prepared_main,effect_present_stage};
    /* A legal candidate loss returns above before the full consumer enters
     * Presenting. Every exit after full admission retains both attempts. */
    effect_present_stage="full-frame-admission";
    RecvxMonitorFullHeatSnapshot full_snapshot{};
    if(full_snapshot_main) {
        const int ready=recvx_native_full_heat_scene(effects,scene_context,full_snapshot);
        if(ready<0) {
            recvx_monitor_full_heat_refuse(scene_context.generation,scene_context.view_serial,
                scene_context.full_draw_serial);
            return false;
        }
        if(!ready) {
            /* A consumed full receipt normally has a consumed/discarded bundle,
             * which Deferred before this admission. A ready bundle paired with
             * that receipt is inconsistent; retain it rather than roll back. */
            if(prepared_main) {
                recvx_monitor_full_heat_refuse(scene_context.generation,scene_context.view_serial,
                    scene_context.full_draw_serial);
                return false;
            }
            return RoomFrameDeferred;
        }
    }
    struct FullHeatCompletion {
        RecvxNativeRoomEffectPresenter &owner;
        uint64_t generation, view_serial, full_draw_serial;
        bool active;
        ~FullHeatCompletion() {
            if(active) {
                recvx_native_full_heat_finish_present(owner,false);
                recvx_monitor_full_heat_refuse(generation,view_serial,full_draw_serial);
            }
        }
        bool accept() {
            if(!active)return true;
            if(!recvx_native_full_heat_finish_present(owner,true))return false;
            active=false;return true;
        }
    } full_completion{effects,scene_context.generation,scene_context.view_serial,
        scene_context.full_draw_serial,full_snapshot_main};
    effect_present_stage="room-scene";
    const RecvxMonitorDrawViewContext *view_context=&scene_context;
    const RecvxRoomCameraView *camera = &view_context->camera;
    const auto *screen=full_snapshot_main?nullptr:recvx_monitor_screen_effects();
    const auto *surface=recvx_monitor_screen_surface();
    const auto *screen_room=recvx_monitor_room_runtime();
    const auto *screen_resource=recvx_monitor_room_resource();
    const auto room_framing = recvx_native_room_camera_framing(
        view_context->stage,view_context->room,view_context->room_case,
        view_context->cut,view_context->event_camera_active!=0,view_context->event_camera_number,
        (view_context->game_flags & 0x40u) != 0, view_context->shoulder_view!=0);
    /* Prepared main commands already hold this framing in their immutable
     * future scene sample. A new mutable scope would revoke its revision. */
    std::unique_ptr<recvx::QuadRenderer::WorldFramingScope> framing;
    if(!prepared_main)framing=std::make_unique<recvx::QuadRenderer::WorldFramingScope>(renderer,room_framing);
    const auto screen_generation=full_snapshot_main?full_snapshot.generation:recvx_monitor_room_generation();
    const bool frozen_screen=prepared_main || full_snapshot_main;
    const uint32_t screen_game_flags=frozen_screen?view_context->game_flags:sys->gm_flg;
    const uint32_t screen_state_flags=frozen_screen?view_context->state_flags:sys->state_flags;
    if((screen || full_snapshot_main) && !renderer.source_targets_generation(screen_generation))return false;
    effect_present_stage="small-target-init";
    // Alexia's live monitor is enlarged in the cutscene. Supersample its
    // auxiliary CUT before the existing linear screen-material sample.
    const unsigned screen_scale=surface && surface->id==111u && surface->type==5u &&
        view_context->stage==7 && view_context->room==3 ? 2u : 1u;
    const bool needs_small_target=surface && !renderer.source_target_available(screen_generation);
    if(needs_small_target && !renderer.initialize_source_target(screen_generation,screen_scale))return false;
    effect_present_stage="small-target-refresh";
    int screen_clipped=1;
    if(screen && surface && (screen_game_flags&0x200u) &&
       recvx_camera_clip_point(camera,surface->position,&screen_clipped))return false;
    if(screen && surface && !screen_clipped && (screen_game_flags&0x200u) && !(surface->status_flags&0x10u) &&
       (screen->refresh || (screen_state_flags&1u) || (screen_game_flags&0x20u) || needs_small_target)) {
        RecvxRoomCameraView auxiliary{};
        if(!screen_room || !screen_resource || recvx_camera_render_cut(screen_room,surface->type,&auxiliary) ||
           !renderer.begin_source_target(screen_generation,screen_scale))return false;
        recvx::RoomFog auxiliary_fog{};
        const bool submitted=recvx_native_screen_cut_present(renderer,*screen_resource,auxiliary) &&
            render_room_actors(renderer,*screen_resource,auxiliary,auxiliary_fog,nullptr);
        const bool restored=renderer.end_source_target(submitted);
        if(!submitted || !restored || !recvx_monitor_screen_accept(screen_generation,screen->request_serial))return false;
    }
    if(!screen && !full_snapshot_main && !renderer.retire_source_target())return false;
    effect_present_stage="room-scene";
    /* Camera already consumes the source NaView aspect, including reached
     * 110 heat writes. Do not multiply that Y projection again here. */
    recvx::RoomFog room_fog = {};
    const RecvxRoomFogState *fog_state=view_context->fog.valid ? &view_context->fog : nullptr;
    const int movie_fog=view_context->movie_fog;
    room_fog.enabled=movie_fog>0;
    if (room_fog.enabled && (!fog_state || !fog_state->valid)) {
        fprintf(stderr,"Native boundary failure: boundary=renderer.view-context.fog caller=render_attached_room "
            "reason=enabled-fog-table-unpublished generation=%llu\n",
            static_cast<unsigned long long>(view_context->generation));
        return false;
    }
    if (fog_state && fog_state->valid) {
        room_fog.color=fog_state->color;
        room_fog.near_z=fog_state->near_z; room_fog.far_z=fog_state->far_z;
    }
    const RecvxRoomResourceView *resource = recvx_monitor_room_resource();
    RecvxRoomDrawList list = {};
    char error[192] = {};
    const uint64_t room_generation = recvx_monitor_room_generation();
    RecvxRoomCameraView list_camera = *camera;
    if (resource && view_context->generation == room_generation && renderer.wide_scene())
        keep_ending_scenery(*view_context,*resource,list_camera);
    if (!camera->valid || !resource ||
        recvx_room_build_draw_list(resource, &list_camera, &list, error, sizeof(error)) != RECVX_ROOM_OK) {
        fprintf(stderr, "Room draw list failed: %s\n", error);
        return false;
    }
    const bool trace_room_projection = recvx_system_frame_diagnostics() != 0;
    if (trace_room_projection && view_context->event_camera_active) {
        const auto *source = camera->hidden_objects;
        const auto *draw = list_camera.hidden_objects;
        if (std::memcmp(source,draw,4u*sizeof(uint32_t)) != 0)
            recvx_system_frame_log("Native ending scenery: generation=%llu view=%llu room=%u/%u/%u "
                "camera=%u key=%u restored=%08x/%08x/%08x/%08x\n",
                static_cast<unsigned long long>(room_generation),static_cast<unsigned long long>(view_context->view_serial),
                view_context->stage,view_context->room,view_context->room_case,
                view_context->event_camera_number,view_context->event_camera_key,
                source[0]^draw[0],source[1]^draw[1],source[2]^draw[2],source[3]^draw[3]);
    }
    // Bind only after the auxiliary CUT, through shadow and OT color replay.
    RoomVisibilityScope visibility_scope(renderer,window,*view_context,*resource);
    RecvxRoomTextureSet textures;
    if (recvx_room_main_textures(resource, &textures, error, sizeof(error)) != 0) {
        fprintf(stderr, "Room texture stream failed: %s\n", error);
        return false;
    }
    if ((!textures.count && resource->model.texture_offset!=UINT32_MAX) ||
        textures.count > recvx::QuadRenderer::room_texture_capacity) return false;
    const recvx::QuadRenderer::SceneProjectionKey scene_key{room_generation,
        recvx_native_room_camera_view_key(camera->cut_index,view_context->event_camera_active!=0,view_context->event_camera_number,
            (view_context->game_flags & 0x40u) != 0, view_context->shoulder_view!=0),room_framing};
    /* Monitor publishes main-room textures before accepting the room. The
     * presenter consumes that receipt and never decodes/submits a second set. */
    if (recvx_monitor_room_main_texture_count() != textures.count) {
        fprintf(stderr,"Room texture owner unavailable: generation=%llu expected=%u\n",
            static_cast<unsigned long long>(room_generation), textures.count);
        return false;
    }
#ifndef RECVX_DISTRIBUTION
    const NativeWorkClock cpu_room_textures;
    const auto uploads_before_scene=renderer.room_upload_counts();
    QueryPerformanceCounter(&timing_textures);
#endif
    static thread_local recvx::cnk::NodeScratch node_scratch;
    const float black[4] = {0, 0, 0, 1};
    bool occluded = false;
    unsigned total_vertices = 0, total_indices = 0, draws = 0, batches = 0;
    unsigned material_variant_counts[4][2] = {};
    float event_world_min[3] = {INFINITY, INFINITY, INFINITY};
    float event_world_max[3] = {-INFINITY, -INFINITY, -INFINITY};
    float event_clip_min[4] = {INFINITY, INFINITY, INFINITY, INFINITY};
    float event_clip_max[4] = {-INFINITY, -INFINITY, -INFINITY, -INFINITY};
    unsigned event_projected = 0, event_inside = 0, event_forward = 0;
    uint32_t background_color = view_context->background_color;
    const int movie_background = view_context->background_valid;
    const float background[4] = {((background_color >> 16) & 255u) / 255.0f,
        ((background_color >> 8) & 255u) / 255.0f, (background_color & 255u) / 255.0f, 1};
    const bool projection_prepared = prepared_main ? renderer.scene_projection_pending(scene_sample) :
        renderer.prepare_scene_projection(scene_key,scene_sample);
    if (!projection_prepared || !renderer.clear(movie_background ? background : black,scene_sample)) {
        fprintf(stderr,"Native boundary failure: boundary=renderer.scene-projection caller=render_attached_room "
            "generation=%llu camera_identity=%llu cut=%u phase=%s reason=%s partial_writes=retained\n",
            static_cast<unsigned long long>(room_generation),
            static_cast<unsigned long long>(scene_key.camera_identity),camera->cut_index,
            projection_prepared?"clear":"prepare",
            projection_prepared?renderer.error():"prospective-scene-sample-refused");
        return false;
    }
    /* Ordinary and full main use the same committed scene and flush point,
     * with separate source invocation identities. Small/mirror stay bounded. */
    effect_present_stage="modifier-volumes";
    std::vector<recvx::ModifierVolume> modifier_volumes,mirror_modifier_volumes;
    unsigned modifier_cursor=0;
    for(;;) {
        recvx::ModifierVolume volume{};
        unsigned mirror_visible=1u;
        const int count=prepared_main ? recvx_room_actor_graph_shadow_prepared_volume(screen_room,
            scene_context.generation,scene_context.view_serial,&modifier_cursor,volume.planes,&mirror_visible) :
            recvx_room_actor_graph_shadow_volume(screen_room,&modifier_cursor,volume.planes);
        if(count<0)return false;
        if(!count)break;
        if(modifier_volumes.size()>=512u)return false;
        volume.plane_count=static_cast<float>(count);
        modifier_volumes.push_back(volume);
        if(mirror_visible)mirror_modifier_volumes.push_back(volume);
    }
    if(!renderer.modifier_volume_views(modifier_volumes.data(),static_cast<unsigned>(modifier_volumes.size()),
        mirror_modifier_volumes.data(),static_cast<unsigned>(mirror_modifier_volumes.size())))return false;
    effect_present_stage="source-ot-begin";
    const bool source_ot_main=prepared_main || full_snapshot_main;
    recvx::QuadRenderer::SourceDrawScope source_ot_scope{};uint64_t source_ot_serial=0;
    if(source_ot_main && (!recvx_native_source_ot_identity(*view_context,source_ot_scope,source_ot_serial) ||
        !renderer.begin_source_ot(scene_sample,view_context->generation,
            view_context->view_serial,source_ot_serial,source_ot_scope)))return false;
    /* Freeze the accepted full scene clip before shadow collection. The
     * reached producer later consumes this value, without borrowing a shadow
     * target or weakening the renderer's projection-pass admission. */
    RecvxEffect3DPresentation full_presentation{};
    if(full_snapshot_main && !prepared_main && !renderer.source_effect_clip(scene_sample,
        full_presentation.scale,full_presentation.shift))return false;
    effect_present_stage="shadow-setup";
    struct ShadowFrameCleanup {
        recvx::QuadRenderer &renderer;
        ~ShadowFrameCleanup() { renderer.cancel_character_shadows(); }
    } shadow_frame_cleanup{renderer};
    if(renderer.silhouette_shadows() || source_ot_main) {
        // These diagnostics compare isolated intermediate draws. Deferred shadow
        // composition cannot supply that evidence. Final room captures are supported.
        const wchar_t *diagnostics[]={L"RECVX_ROOM_LIGHT_TRACE",L"RECVX_ATTACHMENT_TRACE",
            L"RECVX_ROOM_FRAME_TRACE",L"RECVX_ACTOR_NODE_TRACE",L"RECVX_REAR_HEAD_BATCH_STEM",
            L"RECVX_ROOM_OBJECT_TRACE",L"RECVX_MEDICINE_NODE_STEM",L"RECVX_CHAIR_NODE_STEM"};
        for(const auto *name:diagnostics) {
            wchar_t *value=nullptr;size_t length=0;
            native_capture_env(&value,&length,name);const bool requested=value && *value;free(value);
            if(requested) {
                fprintf(stderr,"Native boundary failure: boundary=character-shadow.intermediate-capture "
                    "diagnostic=%ls reason=deferred-color-incomplete final-room-capture=supported\n",name);
                return false;
            }
        }
    }
    static uint64_t deferred_single_light_generation=0;
    if(renderer.silhouette_shadows()) {
        recvx::RoomLighting lights{};
        const auto *frame=view_context && view_context->light.valid ? &view_context->light : nullptr;
        const auto *runtime=recvx_monitor_room_runtime();
        // Consume the same visible flame as render_lighter_effect, including
        // the source-owned prison cinematic prop when the player is hidden.
        const auto *flame=recvx_monitor_lighter_effect();
        const bool light_owner_pending = !frame || !runtime;
        const bool lighting_valid = !light_owner_pending && recvx_native_material_lighting(*frame,runtime->state,
            0x00ffffffu,runtime->state.ambient_room,1.0f,lights,true);
        if (!light_owner_pending && !lighting_valid) {
            fprintf(stderr,"Native boundary failure: boundary=room.frame-light caller=render_attached_room "
                "reason=published-light-conversion-rejected room=%d/%d frame=%d generation=%llu\n",
                sys->stg_no,sys->rom_no,sys->eor_ct,
                static_cast<unsigned long long>(recvx_monitor_room_generation()));
            return false;
        }
        bool shadow_subject=false;
        if(runtime) {
            shadow_subject=recvx_monitor_player_body_visible() && (recvx_monitor_player_draw_status()&8u)==0u;
            const auto *hair=recvx_monitor_player_hair();
            if(hair && hair->enemy_room && (hair->flags&1u))shadow_subject=true;
            const auto *weapon=recvx_monitor_player_weapon_state();
            if(weapon && weapon->initialized)for(const auto &hand:weapon->hands)
                if(hand.enemy_room && (hand.flags&1u) && !(hand.model_flags&1u))shadow_subject=true;
            const auto *visibility=recvx_monitor_draw_visibility(view_context);
            for(unsigned i=0;!shadow_subject && i<runtime->enemy_count;++i) {
                const unsigned slot=runtime->enemy_pool_slot[i];
                if(slot>=runtime->enemy_pool_count || !runtime->enemy_models[i].model_count ||
                   !recvx_shadow_human_actor(runtime->enemies[i].id))continue;
                auto subject=runtime->enemy_state[slot];
                recvx_monitor_enemy_draw_visibility(visibility,slot,&subject);
                shadow_subject=recvx_room_actor_render_enabled(&subject,view_context->state_flags) &&
                    !(subject.status_flags&8u);
            }
        }
        if (lighting_valid && shadow_subject && !renderer.begin_character_shadows(lights,runtime->player_state.position,
                flame?flame->position:nullptr)) {
            fprintf(stderr,"Native boundary failure: boundary=room.frame-light caller=render_attached_room "
                "room=%d/%d frame=%d generation=%llu tasks=0x%08x suppressed=0x%08x "
                "source_frame=%u light_owner=%u renderer=%s\n",sys->stg_no,sys->rom_no,sys->eor_ct,
                static_cast<unsigned long long>(recvx_monitor_room_generation()),recvx_system_tasks(),sys->ts_flg,
                unsigned(recvx_monitor_room_frame_ready()),frame?1u:0u,renderer.error());
            return false;
        }
        // bhControlLight intentionally leaves the ordinary frame empty in single-light mode.
        // Log entry and periodic samples there. Keep unexpected misses and full trace intact.
        const bool single_light_deferred=runtime && !frame && (view_context->game_flags&0x80u) &&
            room_generation && room_generation==view_context->generation && recvx_monitor_room_frame_ready();
        const bool repeat_deferred=single_light_deferred && deferred_single_light_generation==room_generation;
        deferred_single_light_generation=single_light_deferred?room_generation:0;
        if (light_owner_pending && (!repeat_deferred || trace_room_projection))
            fprintf(stderr,"Native character shadow deferred: boundary=room.frame-light "
                "room=%d/%d frame=%d generation=%llu source_frame=%u light_owner=%u "
                "fallback=normal-room-without-silhouette\n",sys->stg_no,sys->rom_no,sys->eor_ct,
                static_cast<unsigned long long>(recvx_monitor_room_generation()),
                unsigned(recvx_monitor_room_frame_ready()),frame?1u:0u);
    } else deferred_single_light_generation=0;
    effect_present_stage="room-geometry";
    if (movie_fog >= 0)
        recvx_system_frame_log("Native Movie restoration render: fog=%u background=0x%08x source=host-state\n",
                unsigned(room_fog.enabled), background_color);
    const bool entity_trace_requested = captures.entities;
    // This census decodes every entity into throwaway geometry. Production
    // presenters validate their own resources; run the census only on request.
    const bool run_entity_audit = entity_trace_requested;
    if (const RecvxRoomRuntimeView *runtime = recvx_monitor_room_runtime();
        runtime && run_entity_audit) {
        // 仅在启用实体审计时申请。只在解码成功后读取，清零由解码器负责。
        static const auto audit_geometry = std::make_unique<RecvxRoomGeometry>();
        unsigned object_models = 0, item_models = 0;
        for (uint32_t i = 0; i < runtime->object_count; ++i)
            if (runtime->objects[i].model_data_offset != UINT32_MAX &&
                runtime->objects[i].model_object_count) ++object_models;
        for (uint32_t i = 0; i < runtime->item_count; ++i)
            if (runtime->items[i].model_data_offset != UINT32_MAX &&
                runtime->items[i].model_object_count) ++item_models;
        fprintf(stderr,
            "Native room runtime entities: objects=%u model_objects=%u items=%u model_items=%u "
            "renderer_submission=static_mld_and_bounded_gate other_object_item_submission=pending\n",
            runtime->object_count, object_models, runtime->item_count, item_models);
        unsigned entity_geometry_ok = 0, entity_geometry_failed = 0;
        for (unsigned group = 0; group < 2; ++group) {
            const unsigned count = group ? runtime->item_count : runtime->object_count;
            const RecvxRoomEntityView *entities = group ? runtime->items : runtime->objects;
            for (unsigned i = 0; i < count; ++i) {
                const RecvxRoomEntityView *entity = &entities[i];
                if (entity->model_data_offset == UINT32_MAX || !entity->model_object_count)
                    continue;
                    auto &entity_geometry = *audit_geometry;
                    char entity_error[128] = {};
                    const int status = recvx_room_decode_entity_geometry(
                        resource, entity, &entity_geometry, entity_error, sizeof(entity_error));
                    uint32_t entity_texture_offset = UINT32_MAX;
                    uint32_t entity_texture_count = 0;
                    if (entity->model_data_offset != UINT32_MAX && entity->model_size &&
                        entity->model_data_offset <= resource->size &&
                        entity->model_size <= resource->size - entity->model_data_offset) {
                        RecvxMldBlockView entity_block = {};
                        if (recvx_effect_parse_mld(resource->data + entity->model_data_offset,
                                                   entity->model_size, &entity_block) == RECVX_EFFECT_OK) {
                            entity_texture_offset = entity_block.texture_offset;
                            if (entity_texture_offset != UINT32_MAX &&
                                16u + entity_texture_offset + 8u <= entity_block.size)
                                entity_texture_count = *(const uint32_t *)(entity_block.data +
                                    16u + entity_texture_offset + 4u);
                        }
                    }
                    if (status == RECVX_ROOM_OK) {
                    ++entity_geometry_ok;
                    RecvxMldBlockView entity_model = {};
                    unsigned texture_streams = 0;
                    if (entity->model_data_offset != UINT32_MAX && entity->model_size &&
                        recvx_effect_parse_mld(resource->data + entity->model_data_offset,
                                                entity->model_size, &entity_model) == RECVX_EFFECT_OK) {
                        RecvxRoomTextureSet entity_textures;
                        char texture_error[96] = {};
                        uint32_t entity_stream = UINT32_MAX;
                        if (!recvx_room_entity_texture_stream(runtime, group != 0, i,
                                &entity_stream, texture_error, sizeof(texture_error)) &&
                            recvx_room_model_textures(resource, &entity_model, entity_stream,
                                                       &entity_textures, texture_error,
                                                       sizeof(texture_error)) == RECVX_ROOM_OK)
                            texture_streams = entity_textures.count;
                        fprintf(stderr,"Native entity texture binding: kind=%s index=%u stream=%u textures=%u reason=%s publication=diagnostic-only\n",
                            group ? "item" : "object",i,entity_stream,texture_streams,texture_error);
                    }
                    fprintf(stderr,
                        "Native room entity geometry: kind=%s index=%u id=%u nodes=%u "
                        "vertices=%u indices=%u batches=%u texture_stream0=%u texture_offset=0x%08x "
                        "texture_names=%u "
                        "position=%.3f,%.3f,%.3f angles=%d,%d,%d flags=0x%08x "
                        "state=0x%08x bounds=%.3f,%.3f,%.3f..%.3f,%.3f,%.3f submission=pending\n",
                        group ? "item" : "object", i, entity->id,
                        entity->model_object_count, entity_geometry.vertex_count,
                        entity_geometry.index_count, entity_geometry.batch_count, texture_streams,
                        entity_texture_offset, entity_texture_count,
                        entity->x, entity->y, entity->z, entity->ax, entity->ay, entity->az,
                        entity->flags,
                        group ? runtime->item_state[i].status_flags : runtime->object_state[i].status_flags,
                        entity_geometry.min_x, entity_geometry.min_y, entity_geometry.min_z,
                        entity_geometry.max_x, entity_geometry.max_y, entity_geometry.max_z);
                } else {
                    ++entity_geometry_failed;
                    RecvxMldBlockView entity_block = {};
                    RecvxMldObjectView entity_object = {};
                    RecvxCnkModelView entity_model = {};
                    unsigned object_count = 0;
                    int parse_status = -1, object_status = -1, model_status = -1;
                    if (entity->model_data_offset != UINT32_MAX && entity->model_size &&
                        entity->model_data_offset <= resource->size &&
                        entity->model_size <= resource->size - entity->model_data_offset) {
                        parse_status = recvx_effect_parse_mld(
                            resource->data + entity->model_data_offset, entity->model_size,
                            &entity_block);
                        object_count = entity_block.object_count;
                        if (parse_status == RECVX_EFFECT_OK && object_count)
                            object_status = recvx_effect_mld_object(&entity_block, 0, &entity_object);
                        if (object_status == RECVX_EFFECT_OK)
                            model_status = recvx_effect_mld_model(&entity_block, &entity_object, &entity_model);
                    }
                    fprintf(stderr,
                        "Native room entity geometry failed: kind=%s index=%u id=%u "
                        "nodes=%u model_offset=0x%08x model_size=%u header_valid=%u "
                        "header=%02x%02x%02x%02x mld_status=%d objects=%u object_status=%d "
                        "model_status=%d model_offset=0x%08x raw_model=0x%08x raw_child=0x%08x raw_sibling=0x%08x "
                        "vlist=0x%08x plist=0x%08x error=%s\n",
                        group ? "item" : "object", i, entity->id,
                        entity->model_object_count, entity->model_data_offset,
                        entity->model_size, entity->model_header_valid,
                        (entity->model_data_offset != UINT32_MAX &&
                         entity->model_data_offset + 4u <= resource->size) ?
                            resource->data[entity->model_data_offset + 0u] : 0u,
                        (entity->model_data_offset != UINT32_MAX &&
                         entity->model_data_offset + 4u <= resource->size) ?
                            resource->data[entity->model_data_offset + 1u] : 0u,
                        (entity->model_data_offset != UINT32_MAX &&
                         entity->model_data_offset + 4u <= resource->size) ?
                            resource->data[entity->model_data_offset + 2u] : 0u,
                        (entity->model_data_offset != UINT32_MAX &&
                         entity->model_data_offset + 4u <= resource->size) ?
                            resource->data[entity->model_data_offset + 3u] : 0u,
                        parse_status, object_count, object_status, model_status,
                        object_status == RECVX_EFFECT_OK ? entity_object.model_offset : UINT32_MAX,
                        (object_status == RECVX_EFFECT_OK && entity_block.data &&
                         entity_block.object_offset != UINT32_MAX) ?
                            *(const uint32_t *)(entity_block.data + 0x10u + entity_block.object_offset + 4u) : UINT32_MAX,
                        (object_status == RECVX_EFFECT_OK) ? entity_object.child_offset : UINT32_MAX,
                        (object_status == RECVX_EFFECT_OK) ? entity_object.sibling_offset : UINT32_MAX,
                        model_status == RECVX_EFFECT_OK ? entity_model.vlist_offset : UINT32_MAX,
                        model_status == RECVX_EFFECT_OK ? entity_model.plist_offset : UINT32_MAX,
                        entity_error);
                }
            }
        }
        fprintf(stderr, "Native room entity geometry audit: decoded=%u failed=%u publication=pending\n",
                entity_geometry_ok, entity_geometry_failed);
    }
    static RecvxNativeRoomGeometryCache scene_geometry;
    RecvxNativeRoomGeometryCache::Model *checked_scene_model=nullptr;
#ifndef RECVX_DISTRIBUTION
    // 计数在换代后首次查询时清零。节点零直接借用房间几何，不计入缓存。
    const auto hits_before = scene_geometry.generation == room_generation ? scene_geometry.hits : 0u;
    const auto misses_before = scene_geometry.generation == room_generation ? scene_geometry.misses : 0u;
#endif
    for (uint32_t object = 0; (view_context->part_flags&0x20u) && object < list.count; ++object) {
        const auto &draw = list.objects[object];
        recvx::QuadRenderer::MotionScope motion(renderer,0x700000000ull+draw.object_index);
        const RecvxRoomGeometry *part = &geometry;
        if (draw.object_index != 0) {
            part=scene_geometry.get(room_generation,*resource,draw.object_index,error,sizeof(error),checked_scene_model);
            if (!part) {
                fprintf(stderr, "Room object %u geometry failed: %s\n", draw.object_index, error);
                return false;
            }
        }
        if (!part->index_count) continue;
        if (part->vertex_count > RECVX_ROOM_GEOMETRY_MAX_VERTICES) {
            fprintf(stderr, "Room object %u vertex count invalid: %u\n", draw.object_index, part->vertex_count);
            return false;
        }
        recvx::cnk::MapTransform transform;
        if (!transform.prepare(draw.world) || !node_scratch.begin(*part)) return false;
        // 投影诊断须覆盖未引用的顶点，普通绘制只在首次引用时变换。
        if (trace_room_projection) {
            auto *vertices = node_scratch.positions();
            for (uint32_t i = 0; i < part->vertex_count; ++i) {
                auto &v = vertices[i];
                v = transform.apply(part->vertices[i], draw.world);
                const float world[3] = {v.x, v.y, v.z};
                float clip[4] = {};
                for (unsigned component = 0; component < 4; ++component) {
                    clip[component] = world[0] * camera->view_projection[component] +
                                      world[1] * camera->view_projection[4u + component] +
                                      world[2] * camera->view_projection[8u + component] +
                                      camera->view_projection[12u + component];
                    if (clip[component] < event_clip_min[component])
                        event_clip_min[component] = clip[component];
                    if (clip[component] > event_clip_max[component])
                        event_clip_max[component] = clip[component];
                }
                for (unsigned axis = 0; axis < 3; ++axis) {
                    if (world[axis] < event_world_min[axis]) event_world_min[axis] = world[axis];
                    if (world[axis] > event_world_max[axis]) event_world_max[axis] = world[axis];
                }
                ++event_projected;
                if (clip[3] > 0) ++event_forward;
                if (clip[3] > 0 && clip[0] >= -clip[3] && clip[0] <= clip[3] &&
                    clip[1] >= -clip[3] && clip[1] <= clip[3] && clip[2] >= 0 && clip[2] <= clip[3])
                    ++event_inside;
            }
        }
        const auto prepare_vertex = [&](unsigned index, recvx::RoomVertex &v) {
            if (!trace_room_projection) v = transform.apply(part->vertices[index], draw.world);
            if (!recvx::cnk::sample_fog(v, *camera, fog_state, room_fog.enabled, error, sizeof(error))) {
                fprintf(stderr, "Room fog power failed: %s\n", error);
                return false;
            }
            return true;
        };
        unsigned submitted_indices = 0, hidden_indices = 0;
        for (uint32_t b = 0; b < part->batch_count; ++b) {
            const auto &batch = part->batches[b];
            const unsigned texture = batch.texture_word & 0xfffu;
            if (batch.material_blend == 0x25u && batch.strip_flags < 4u &&
                (batch.texture_word >> 14) < 2u)
                ++material_variant_counts[batch.strip_flags][batch.texture_word >> 14];
            if ((recvx_room_primitive_textured(batch.primitive_opcode) && (texture >= textures.count || (batch.texture_word & 0x2000u) ||
                (batch.texture_word >> 14) > 1u)) || (batch.material_blend != 0x25u && batch.material_blend != 0x21u)) {
                fprintf(stderr, "Room texture/filter/blend variant pending at object %u\n", draw.object_index);
                return false;
            }
            unsigned invalid_corner = UINT32_MAX;
            if (!node_scratch.expand(*part, b, prepare_vertex, &invalid_corner)) {
                if (invalid_corner != UINT32_MAX)
                    fprintf(stderr, "Room object %u corner %u invalid vertex: %u\n", draw.object_index,
                        invalid_corner, unsigned(part->indices[invalid_corner]));
                return false;
            }
            const auto *corners = node_scratch.corners();
            if(recvx_room_primitive_textured(batch.primitive_opcode) &&
               wardrobe::hide_suit(*view_context,draw.object_index,texture)) {
                hidden_indices+=batch.index_count;
                continue;
            }
            // bhAllDrawModel selects Easy/EasyMulti: both use DoubleMain.
            // Optional evidence for camera/mesh boundaries. This reads the
            // same triangles submitted below and never changes their clipping.
            static const bool trace_event_clip=[] {
                char *value=nullptr;size_t length=0;
                native_capture_env(&value,&length,"RECVX_EVENT_CLIP_TRACE");
                const bool enabled=value && !strcmp(value,"1");free(value);return enabled;
            }();
            if(trace_event_clip && camera->cut_index==UINT32_MAX) {
                unsigned crossing=0,near_outside=0,lower_crossing=0;
                for(size_t t=0;t+2<batch.index_count;t+=3) {
                    unsigned outside=0;bool lower=false;
                    for(unsigned j=0;j<3;++j) {
                        const auto &v=corners[t+j];const float *p=camera->view_projection;
                        const float z=v.x*p[2]+v.y*p[6]+v.z*p[10]+p[14];
                        const float w=v.x*p[3]+v.y*p[7]+v.z*p[11]+p[15];
                        const float y=v.x*p[1]+v.y*p[5]+v.z*p[9]+p[13];
                        if(z>w)++outside;
                        if(w>0 && y/w < -0.5f)lower=true;
                    }
                    if(outside==3)++near_outside;
                    if(outside && outside<3){++crossing;if(lower)++lower_crossing;}
                }
                if(crossing || near_outside) {
                    const auto *runtime=recvx_monitor_room_runtime();
                    fprintf(stderr,"Native event clip boundary: generation=%llu frame=%u camera=%u key=%u ct0=%u object=%u batch=%u near=%.6g far=%.6g triangles=%zu near_crossing=%u near_outside=%u lower_crossing=%u pose=%.6g,%.6g,%.6g angles=%d,%d,%d perspective=%d expanded=%u\n",
                        static_cast<unsigned long long>(room_generation),static_cast<unsigned>(sys->eor_ct),
                        runtime?runtime->event_camera_controller.camera_number:UINT32_MAX,
                        runtime?runtime->event_camera_controller.keyframe_number:UINT32_MAX,
                        runtime?runtime->event_camera_controller.ct0:0u,draw.object_index,b,
                        camera->clip_near,camera->clip_far,size_t(batch.index_count)/3,crossing,near_outside,lower_crossing,
                        camera->px,camera->py,camera->pz,camera->ax,camera->ay,camera->az,camera->perspective,
                        renderer.expanded_view()?1u:0u);
                }
            }
            const uint32_t diffuse = batch.diffuse_bgra;
            // The hearth ironwork already has coverage in the atlas. Remove
            // the extra half-opacity only from this two-triangle material.
            const bool hearth_grate = diffuse==0x7fb2b2b2u && batch.primitive_opcode==0x42u &&
                batch.strip_flags==0x0au && batch.material_blend==0x25u && batch.index_count==6u &&
                texture<textures.count && textures.textures[texture].global_index==14222u;
            const float color[4] = {((diffuse>>16)&255)/255.0f, ((diffuse>>8)&255)/255.0f,
                                     (diffuse&255)/255.0f, hearth_grate ? 1.0f : (diffuse>>24)/255.0f};
            recvx::RoomLighting lighting = {};
            const auto *light_frame = view_context && view_context->light.valid ? &view_context->light : nullptr;
            const auto *runtime = recvx_monitor_room_runtime();
            const bool dif_amb = light_frame && recvx_native_material_uses_lighting(batch.primitive_opcode, batch.strip_flags);
            if (dif_amb) {
                if (!runtime || !recvx_native_material_lighting(*light_frame, runtime->state,
                    batch.ambient_bgra, runtime->state.ambient_room, 1.0f, lighting)) return false;
            }
            bool light_batch_in_view = false;
            if (sample_light && dif_amb) {
                for (unsigned i = 0; i < batch.index_count; ++i) {
                    const auto &vertex = corners[i];
                    float clip[4];
                    for (unsigned axis = 0; axis < 4; ++axis)
                        clip[axis] = vertex.x * camera->view_projection[axis] +
                            vertex.y * camera->view_projection[4+axis] +
                            vertex.z * camera->view_projection[8+axis] + camera->view_projection[12+axis];
                    if (clip[3] > 0 && std::abs(clip[0]) <= clip[3] && std::abs(clip[1]) <= clip[3] &&
                        clip[2] >= 0 && clip[2] <= clip[3]) { light_batch_in_view = true; break; }
                }
            }
            const bool compare_light = sample_light && light_trace_samples < 30u && dif_amb &&
                light_batch_in_view && !(batch.strip_flags & 8u);
            RoomReadbackPixels unlit_pixels(compare_light);
            if (compare_light) {
                if (!renderer.draw_room(corners, batch.index_count, recvx::cnk::linear_indices(),
                    batch.index_count, camera->view_projection, color,
                    (recvx_room_primitive_textured(batch.primitive_opcode) ? static_cast<int>(texture+2u) : -1), false, (batch.texture_word>>14)!=0, &room_fog) ||
                    !renderer.readback(unlit_pixels.data(), unlit_pixels.size())) return false;
            }
            if(batch.index_count) {
                RecvxNativeCnkMaterial material{};
                std::copy_n(color,4,material.color);
                material.texture_slot=recvx_room_primitive_textured(batch.primitive_opcode)?static_cast<int>(texture+2u):-1;
                material.linear=(batch.texture_word>>14)!=0;material.fog=&room_fog;
                material.lighting=dif_amb?&lighting:nullptr;material.additive=batch.material_blend==0x21u;
                material.source_control_flags=0x2500u; // game.c bhAllDrawModel map.
                if(!recvx_native_cnk_packet_present(renderer,*part,b,corners,batch.index_count,
                    *camera,*view_context,material))return false;
            }
            if (compare_light) {
                std::vector<uint8_t> lit_pixels(unlit_pixels.size());
                if (!renderer.readback(lit_pixels.data(), lit_pixels.size())) return false;
                unsigned changed = 0;
                for (size_t i = 0; i < lit_pixels.size(); i += 4)
                    if (memcmp(lit_pixels.data()+i, unlit_pixels.data()+i, 3)) ++changed;
                fprintf(stderr, "Native room light readback: object=%u batch=%u changed_rgb_pixels=%u "
                    "directional=%u points=%u ambient=%.6f,%.6f,%.6f\n",
                    draw.object_index, b, changed, light_frame->has_directional, lighting.count,
                    lighting.ambient[0], lighting.ambient[1], lighting.ambient[2]);
                if (changed) sample_light = false;
                ++light_trace_samples;
            }
            submitted_indices += batch.index_count;
            ++batches;
        }
        if (submitted_indices + hidden_indices != part->index_count) return false;
        if(!wardrobe::display(draw.object_index,renderer,*camera,room_fog,fog_state,*view_context))return false;
        total_vertices += part->vertex_count;
        total_indices += submitted_indices;
        ++draws;
    }
#ifndef RECVX_DISTRIBUTION
    const NativeWorkClock cpu_room_scene;
    QueryPerformanceCounter(&timing_scene);
    const auto scene_linear=renderer.room_upload_counts().linear_batches-uploads_before_scene.linear_batches;
    const auto scene_hits = scene_geometry.generation == room_generation ? scene_geometry.hits - hits_before : 0u;
    const auto scene_decodes = scene_geometry.generation == room_generation ? scene_geometry.misses - misses_before : 0u;
#endif
    effect_present_stage="enemy-objects";
    if(!view_context->model_snapshot_scope && !render_room_actors(renderer,*resource,*camera,
            room_fog,fog_state,false,true)) {
        fprintf(stderr,"Native boundary failure: boundary=enemy-object.draw caller=bhDrawEneObject "
            "stage=%u room=%u case=%u generation=%llu frame=%d tick=%u task=%d script_pc=0x%x\n",
            view_context->stage,view_context->room,view_context->room_case,
            (unsigned long long)view_context->generation,view_context->frame,view_context->event_tick,
            view_context->task,view_context->script_pc);
        return false;
    }
    // bhAllDrawModel places Albinoid TRS and model effects before bhDrawObjItm.
    if((view_context->part_flags&0x10u) &&
       ((view_context->stage==7u && view_context->room==10u) ||
        (view_context->stage==3u && view_context->room==6u))) {
        effect_present_stage="effects-albinoid-light";
        const unsigned count=recvx_monitor_albinoid_light_draws(nullptr,0);
        if(count>RECVX_EFFECT_INSTANCE_CAPACITY)return false;
        if(count) {
            std::vector<RecvxEffect3DDraw> albinoid_draws(count);
            if(recvx_monitor_albinoid_light_draws(albinoid_draws.data(),count)!=count ||
               !recvx_native_room_effect_present(effects,view_context->generation,albinoid_draws.data(),count,*camera))
                return false;
        }
        effect_present_stage="effects-model";
        if(!render_effect_models(renderer,*resource,*camera,*view_context,room_fog,fog_state)) {
            fprintf(stderr,"Native boundary failure: boundary=effect364.model-draw caller=bhEff_ModelDraw "
                "stage=%u room=%u case=%u generation=%llu frame=%d tick=%u task=%d script_pc=0x%x\n",
                view_context->stage,view_context->room,view_context->room_case,
                static_cast<unsigned long long>(view_context->generation),view_context->frame,
                view_context->event_tick,view_context->task,view_context->script_pc);
            return false;
        }
    }
    const auto *draw_runtime=recvx_monitor_room_runtime();
    effect_present_stage="room-props";
    unsigned water_index;
    if(!draw_runtime || !general_purpose_water_index(*view_context,*draw_runtime,water_index))return false;
    if (!source_ot_main && water_index!=4u &&
        !recvx_native_room_object_present(renderer,object_owners[0],*resource,*camera,room_fog)) {
        fprintf(stderr, "Native room bounded object failed: object=4 camera_cut=%u\n", camera->cut_index);
        return false;
    }
    if (!source_ot_main && water_index!=5u &&
        !recvx_native_room_object_present(renderer,object_owners[1],*resource,*camera,room_fog,5)) {
        fprintf(stderr, "Native room bounded object failed: object=5 camera_cut=%u\n", camera->cut_index);
        return false;
    }
#ifndef RECVX_DISTRIBUTION
    QueryPerformanceCounter(&timing_props);
#endif
    /* Readback maps synchronously wait for the GPU. Initial room entry and
     * player visibility changes must not request diagnostic passes. Explicit
     * attachment tracing/room capture retains the isolated pass evidence. */
    static unsigned attachment_sample_frame = 0;
    const auto *requested_capture = captures.room.c_str();
    const unsigned attachment_frame = attachment_sample_frame++;
    const bool shadow_final_capture = (renderer.silhouette_shadows() || source_ot_main) &&
        requested_capture && *requested_capture && GetFileAttributesW(requested_capture)==INVALID_FILE_ATTRIBUTES;
    const bool sample_attachments = !renderer.silhouette_shadows() && !source_ot_main && (
        (captures.attachments &&
         (attachment_frame == 0u || attachment_frame % 30u == 0u)) ||
        (requested_capture && *requested_capture &&
         GetFileAttributesW(requested_capture) == INVALID_FILE_ATTRIBUTES));
    /* Framebuffer readback is a diagnostic operation.  The old unconditional
     * 30-frame cadence allocated and copied several 640x480 buffers during
     * ordinary gameplay, which made the first room progressively feel slower
     * under Debug even when no capture was requested. */
    const bool frame_trace_requested = captures.frames;
    const bool sample_room = sample_attachments ||
        (!source_ot_main && frame_trace_requested && attachment_frame % 30u == 0u);
    RoomReadbackPixels room_pixels(sample_room);
    if(sample_room && !renderer.readback(room_pixels.data(),room_pixels.size()))return false;
    effect_present_stage="room-actors";
    if(!source_ot_main && !render_room_actors(renderer,*resource,*camera,
        room_fog,fog_state))return false;
#ifndef RECVX_DISTRIBUTION
    const auto linear_before_items=renderer.room_upload_counts().linear_batches;
    QueryPerformanceCounter(&timing_actors);
#endif
    /* bhDrawObjItm walks the complete room object work list.  Keep the
       presenter on that same owner for every room; a fixed RM_0000/RM_0030
       range dropped authored gates and their lock state in later rooms. */
    const unsigned object_end=draw_runtime ? draw_runtime->object_count : 0u;
    effect_present_stage="model-0";
    if(view_context->model_snapshot_scope) {
        if(!recvx_native_room_model_frame_present(effects,0u))return false;
    } else if(source_ot_main) {
        const auto failed_object=[&](const char *kind,unsigned group,unsigned ordinal,unsigned object) {
            std::fprintf(stderr,"Native boundary detail: boundary=room.object-list caller=bhDrawObjItm "
                "kind=%s group=%u ordinal=%u object=%u list_generation=%llu actor_generation=%llu "
                "part_flags=0x%x sleep=%d\n",kind,group,ordinal,object,
                static_cast<unsigned long long>(draw_runtime?draw_runtime->object_draw_list_generation:0),
                static_cast<unsigned long long>(draw_runtime?draw_runtime->actor_graph_generation:0),
                static_cast<unsigned>(view_context->part_flags),view_context->player_sleep_count);
            return false;
        };
        if(!draw_runtime || object_end>RECVX_ROOM_RUNTIME_MAX_OBJECTS)
            return failed_object("owner",UINT32_MAX,UINT32_MAX,object_end);
        // bhDrawObjItm consumes normal, half-light, special, then items.
        // FIFO entries0..2 borrow their dedicated session owners; ordinary4+
        // borrows room work. A frozen Game retains the actual reached list.
        for(unsigned group=0;group<3u;++group) {
            unsigned count=0;
            if(recvx_room_object_list_count(draw_runtime,group,&count))
                return failed_object("count",group,UINT32_MAX,UINT32_MAX);
            for(unsigned ordinal=0;ordinal<count;++ordinal) {
                unsigned object=0;
                if(recvx_room_object_list_index(draw_runtime,group,ordinal,&object))
                    return failed_object("index",group,ordinal,UINT32_MAX);
                if(group==2u && object==water_index)continue;
                if(object<2u) {
                    if(!render_player_hands(renderer,*camera,room_fog,fog_state,object,true))
                        return failed_object("hand",group,ordinal,object);
                    continue;
                }
                if(object==2u) {
                    if(!recvx_native_player_model_present(renderer,*camera,room_fog,fog_state,4,true))
                        return failed_object("hair",group,ordinal,object);
                    continue;
                }
                if(!recvx_native_room_object_present(renderer,object_owners[object-4u],
                    *resource,*camera,room_fog,object,false,group))
                    return failed_object("object",group,ordinal,object);
            }
        }
    } else for(unsigned object=6;object<object_end;++object)
        if(object!=water_index &&
           !recvx_native_room_object_present(renderer,object_owners[object-4],*resource,*camera,room_fog,object)) {
            fprintf(stderr, "Native room linked object failed: object=%u camera_cut=%u\n", object, camera->cut_index);
            return false;
        }
    // Every source item record owns its texture lifetime and retains source draw gates.
    effect_present_stage="room-items";
    const auto *item_runtime=recvx_monitor_room_runtime();
    if(!item_runtime || item_runtime->item_count>RECVX_ROOM_RUNTIME_MAX_ITEMS)return false;
    if(!view_context->model_snapshot_scope)for(unsigned item=0;item<item_runtime->item_count;++item)
        if(!recvx_native_room_object_present(renderer,object_owners[RECVX_ROOM_RUNTIME_MAX_OBJECTS+item],*resource,*camera,room_fog,item,true)) {
            fprintf(stderr,"Native room item failed: item=%u id=%u camera_cut=%u\n",
                item,item_runtime->items[item].id,camera->cut_index);
            return false;
        }
#ifndef RECVX_DISTRIBUTION
    QueryPerformanceCounter(&timing_items);
    const auto items_linear=renderer.room_upload_counts().linear_batches-linear_before_items;
    // Split the existing player_readback_ms interval without changing its boundaries.
    // No OT producer means zero time for the first three sections.
    // Include shoulder gameplay in slow-frame attribution, without logging every frame.
    const bool time_room_passes=effect_benchmark || scene_context.event_camera_active!=0 ||
        scene_context.shoulder_view!=0;
    LARGE_INTEGER ot_effects_end=timing_items, ot_images_end=timing_items, ot_models_end=timing_items;
    LARGE_INTEGER body_end={}, accessories_end={}, water_end={}, flush_begin={}, flush_end={};
#endif
    if(source_ot_main) {
        /* bhAllDrawModel: enemy object -> ordinary object/item -> bhDrawEffect -> enemy ->
         * player. These adopted effects only enqueue while shadow collection
         * is active; they never join its depth/color replay. Same-bucket FIFO
         * therefore follows the reached source family order. */
        /* The full legacy3D facade also serves independent actor/fire/weapon/
         * blood owners. Monitor excludes the prepared source queues here. */
        effect_present_stage="effects-ready-3d";
        if(prepared_main) {
            if(full_snapshot_main && !render_effects_3d(effects,*camera,scene_sample))return false;
            effect_present_stage="effects-packet-3d";
            if(!recvx_native_room_effect_frame_present3d(effects))return false;
            effect_present_stage="effects-packet-2d";
            if(!recvx_native_room_effect_frame_present2d(effects))return false;
        } else {
            if(!render_effects_3d(effects,*camera,scene_sample,&full_presentation))return false;
            effect_present_stage="effects-ready-2d";
            if(!render_effects_2d(effects))return false;
        }
#ifndef RECVX_DISTRIBUTION
        if(time_room_passes)QueryPerformanceCounter(&ot_effects_end);
#endif
        effect_present_stage="effects-afterimages";
        if(!render_afterimages(renderer,*resource,*camera,*view_context,room_fog,fog_state))return false;
#ifndef RECVX_DISTRIBUTION
        if(time_room_passes)QueryPerformanceCounter(&ot_images_end);
#endif
        effect_present_stage="model-1";
        if(view_context->model_snapshot_scope) {
            if(!recvx_native_room_model_frame_present(effects,1u))return false;
        } else if(!render_room_actors(renderer,*resource,*camera,
            room_fog,fog_state))return false;
#ifndef RECVX_DISTRIBUTION
        if(time_room_passes)QueryPerformanceCounter(&ot_models_end);
#endif
    }
    effect_present_stage="player-body";
    RoomReadbackPixels enemy_pixels_rgba(sample_attachments);
    if ((sample_attachments && !renderer.readback(enemy_pixels_rgba.data(), enemy_pixels_rgba.size())) ||
        (!view_context->model_snapshot_scope && !recvx_native_player_model_present(renderer, *camera, room_fog, fog_state))) {
        fprintf(stderr, "Native room actor body failed: camera_cut=%u\n", camera->cut_index);
        return false;
    }
#ifndef RECVX_DISTRIBUTION
    if(time_room_passes)QueryPerformanceCounter(&body_end);
#endif
    effect_present_stage="player-hair";
    RoomReadbackPixels body_pixels_rgba(sample_attachments);
    if ((sample_attachments && !renderer.readback(body_pixels_rgba.data(), body_pixels_rgba.size())) ||
        (!source_ot_main && !recvx_native_player_model_present(renderer, *camera, room_fog, fog_state, 4))) {
        fprintf(stderr, "Native room actor ponytail failed: camera_cut=%u\n", camera->cut_index);
        return false;
    }
    effect_present_stage="player-hands";
    RoomReadbackPixels hair_pixels_rgba(sample_attachments);
    if ((sample_attachments && !renderer.readback(hair_pixels_rgba.data(), hair_pixels_rgba.size())) ||
        (!source_ot_main && !render_player_hands(renderer, *camera, room_fog, fog_state))) return false;
#ifndef RECVX_DISTRIBUTION
    if(time_room_passes)QueryPerformanceCounter(&accessories_end);
#endif
    if(!view_context->model_snapshot_scope && water_index!=UINT32_MAX) {
        effect_present_stage="general-purpose-water";
        if(!recvx_native_room_object_present(renderer,object_owners[water_index-4u],
            *resource,*camera,room_fog,water_index,false,2u,true))return false;
    }
#ifndef RECVX_DISTRIBUTION
    if(time_room_passes)QueryPerformanceCounter(&water_end);
#endif
    effect_present_stage="character-shadows";
    if(!renderer.end_character_shadows())return false;
#if defined(RECVX_INPUT) && defined(RECVX_TITLE_STATE)
    effect_present_stage="player-mount";
    if(!visibility_scope.mount.draw(renderer,*camera,room_fog,fog_state,*view_context))return false;
#endif
#ifndef RECVX_DISTRIBUTION
#ifdef RECVX_INPUT
    if(const auto *state=reinterpret_cast<WindowState *>(GetWindowLongPtrW(window,GWLP_USERDATA)))
        if(state->keyboard.shadow_lighting_debug && !renderer.draw_shadow_debug(camera->view_projection))return false;
#endif
#endif
#ifndef RECVX_DISTRIBUTION
    QueryPerformanceCounter(&timing_player);
#endif
    /* Actor evidence precedes the source screen fade. */
    effect_present_stage="actor-readback";
    RoomReadbackPixels actor_pixels_rgba(sample_attachments);
    if (sample_attachments &&
        !renderer.readback(actor_pixels_rgba.data(), actor_pixels_rgba.size())) return false;
    const auto report_player_pass = [](const char *name, const RoomReadbackPixels &before,
                                       const RoomReadbackPixels &after) {
        unsigned changed = 0;
        unsigned min_x = 640, min_y = 480, max_x = 0, max_y = 0;
        for (size_t offset = 0; offset < after.size(); offset += 4) {
            if (!memcmp(before.data() + offset, after.data() + offset, 3)) continue;
            const unsigned x = static_cast<unsigned>(offset / 4 % 640);
            const unsigned y = static_cast<unsigned>(offset / 4 / 640);
            ++changed;
            min_x = (std::min)(min_x, x); min_y = (std::min)(min_y, y);
            max_x = (std::max)(max_x, x); max_y = (std::max)(max_y, y);
        }
        fprintf(stderr, "Native player isolated GPU pixels: pass=%s visible_gate=%u changed=%u bounds=%u,%u,%u,%u\n",
                name, recvx_monitor_player_body_visible() ? 1u : 0u, changed,
                min_x, min_y, max_x, max_y);
    };
    if (sample_attachments) {
        report_player_pass("body", enemy_pixels_rgba, body_pixels_rgba);
        report_player_pass("ponytail", body_pixels_rgba, hair_pixels_rgba);
        report_player_pass("hands", hair_pixels_rgba, actor_pixels_rgba);
        unsigned actor_pixels = 0;
        for (size_t i = 0; i < actor_pixels_rgba.size(); i += 4)
            if (memcmp(actor_pixels_rgba.data()+i, room_pixels.data()+i, 3)) ++actor_pixels;
        fprintf(stderr, "Native actor GPU pixels: changed=%u/307200\n", actor_pixels);
        unsigned player_pixels = 0;
        for (size_t offset = 0; offset < actor_pixels_rgba.size(); offset += 4)
            if (memcmp(actor_pixels_rgba.data() + offset, enemy_pixels_rgba.data() + offset, 3))
                ++player_pixels;
        fprintf(stderr, "Native player GPU pixels: visible_gate=%u changed=%u/307200\n",
                recvx_monitor_player_body_visible() ? 1u : 0u, player_pixels);
    }
    // The opaque monitor must contribute depth before the ordinary transparent
    // pass. Mirror and full-screen captures retain their own submission order.
    const bool early_surface=surface && !full_snapshot_main && !(screen_game_flags&0x100u) &&
        !view_context->mirror_draw_serial;
    if(early_surface) {
        effect_present_stage="surface";
        if(!recvx_native_screen_surface_present(renderer,*surface,*camera,true))return false;
    }
    effect_present_stage="lighter";
    if (!render_lighter_effect(renderer, *camera, sample_attachments)) {
        fprintf(stderr, "Native room lighter effect failed: camera_cut=%u\n", camera->cut_index);
        return false;
    }
    effect_present_stage="gun-sparks";
    for(unsigned slot=0;slot<RECVX_EFFECT_INSTANCE_CAPACITY;++slot) {
        const auto *spark=recvx_monitor_gun_spark(slot);
        if(!spark)continue;
        recvx::LineVertex lines[24]={};unsigned count=0;
        for(int particle=0;particle<spark->creation.parameters.count;++particle) {
            if(!spark->time[particle])continue;
            for(unsigned endpoint=0;endpoint<2;++endpoint) {
                const auto *p=spark->vertices[particle][endpoint];
                lines[count++]={p[0],p[1],p[2],spark->colors[particle][endpoint]};
            }
        }
        if(count && !renderer.draw_lines(lines,count,camera->view_projection)) {
            fprintf(stderr,"Native boundary failure: boundary=weapon.spark.draw caller=render_attached_room "
                "generation=%llu frame=%d slot=%u count=%u\n",
                static_cast<unsigned long long>(view_context->generation),view_context->frame,slot,count);
            return false;
        }
        recvx_system_frame_log("Native spark lines submitted: slot=%u lines=%u device=accepted raster=native-line GS-parity=pending\n",
            slot,count/2);
    }
#ifndef RECVX_DISTRIBUTION
    QueryPerformanceCounter(&timing_effects_begin);
    const auto effects_begin=effect_benchmark?std::chrono::steady_clock::now():std::chrono::steady_clock::time_point{};
#endif
    /* bhDrawEffect emits adopted3D before ordinary trs2d. Global GS OT
     * bucket ordering remains separate from this source caller order. */
    effect_present_stage="effects-3d";
    if ((!full_snapshot_main && !render_effects_3d(effects, *camera, scene_sample)) ||
        (prepared_main && !source_ot_main && !recvx_native_room_effect_frame_present3d(effects))) {
        fprintf(stderr, "Native room 3D effects failed: camera_cut=%u\n", camera->cut_index);
        return false;
    }
#ifndef RECVX_DISTRIBUTION
    const auto effects_3d_end=effect_benchmark?std::chrono::steady_clock::now():std::chrono::steady_clock::time_point{};
#endif
    effect_present_stage="effects-2d";
    if (prepared_main ? (!source_ot_main && !recvx_native_room_effect_frame_present2d(effects)) :
        (!full_snapshot_main && !render_effects_2d(effects))) {
        fprintf(stderr, "Native room 2D effects failed: camera_cut=%u\n", camera->cut_index);
        return false;
    }
#ifndef RECVX_DISTRIBUTION
    const auto effects_2d_end=effect_benchmark?std::chrono::steady_clock::now():std::chrono::steady_clock::time_point{};
#endif
    // Source ef_fnc follows ordinary/punch2D; global OT remains separate.
    effect_present_stage="effects-custom";
    if(!render_effects_custom(effects,*camera)) {
        fprintf(stderr,"Native room custom effects failed: camera_cut=%u\n",camera->cut_index);
        return false;
    }
    effect_present_stage="effects-afterimages";
    if(!source_ot_main && !render_afterimages(renderer,*resource,*camera,
        *view_context,room_fog,fog_state))return false;
    /* Source OT follows every reached model/effect producer and character
     * color replay, before any same-target capture or UI composition. */
    effect_present_stage="mirror";
    if(view_context->mirror_draw_serial && !full_snapshot_main &&
       !recvx_native_room_mirror_frame_present(effects))return false;
#ifndef RECVX_DISTRIBUTION
    if(time_room_passes && source_ot_main)QueryPerformanceCounter(&flush_begin);
#endif
    effect_present_stage="source-ot-flush";
    if(source_ot_main && !renderer.flush_source_ot())return false;
#ifndef RECVX_DISTRIBUTION
    if(time_room_passes && source_ot_main)QueryPerformanceCounter(&flush_end);
#endif
    effect_present_stage="surface";
    if(surface && !early_surface &&
       !recvx_native_screen_surface_present(renderer,*surface,*camera,false))return false;
    if(full_snapshot_main) {
    effect_present_stage="full-heat";
        if(!recvx_native_screen_heat_present(effects,full_snapshot,scene_sample))return false;
        if(view_context->mirror_draw_serial) {
            effect_present_stage="full-mirror";
            if(!recvx_native_room_mirror_frame_present(effects))return false;
            effect_present_stage="full-ot-flush";
            if(!renderer.flush_source_ot())return false;
        }
    } else if(screen && (screen_game_flags&0x100u) && !recvx_native_screen_heat_present(renderer,*screen,
            view_context->depth_coefficients[0],view_context->depth_coefficients[1]))return false;
#ifndef RECVX_DISTRIBUTION
    QueryPerformanceCounter(&timing_effects_end);
    if(effect_benchmark) {
        const auto effects_end=std::chrono::steady_clock::now();
        static unsigned samples=0;
        static double sprite_ms=0,particle_ms=0;
        particle_ms+=std::chrono::duration<double,std::milli>(effects_3d_end-effects_begin).count()+
            std::chrono::duration<double,std::milli>(effects_end-effects_2d_end).count();
        sprite_ms+=std::chrono::duration<double,std::milli>(effects_2d_end-effects_3d_end).count();
        if(++samples==60u) {
            fprintf(stderr,"Native effect timing: samples=60 2d_ms=%.4f 3d_ms=%.4f\n",sprite_ms/60,particle_ms/60);
            samples=0;sprite_ms=particle_ms=0;
        }
    }
#endif
#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)
    if(recvx_monitor_aim_debug() && view_context->shoulder_aim && view_context->shoulder_trace.weapon &&
       !full_snapshot_main && !view_context->mirror_phase && !recvx_monitor_inventory_ui_active() &&
       !ShoulderHud::draw_trace(renderer,*camera,view_context->shoulder_trace))return false;
#endif
#ifdef RECVX_INPUT
    float enemy_projection[16];
    renderer.world_projection(camera->view_projection,enemy_projection);
#endif
    if(framing)framing->restore(); // Inventory models/UI and later passes own their framing.
    effect_present_stage="finish-scene";
    /* The completion-save prompt is authored over a retained black fade.
     * Its source input/reveal stays live; only presentation follows the fade. */
    const auto *prompt_event=recvx_monitor_event_runtime();
    const bool midpoint_prompt = sys && (sys->event_flags[1] & 0x80u) &&
        prompt_event && prompt_event->message && prompt_event->message->valid &&
        !prompt_event->message->system_table && prompt_event->message->index==34u &&
        prompt_event->stage==5u && prompt_event->room_number==0u &&
        !recvx_monitor_inventory_ui_active();
    if (!renderer.finish_scene()) return false;
    visibility_scope.restore();
#ifdef RECVX_INPUT
    if(auto *client=reinterpret_cast<WindowState *>(GetWindowLongPtrW(window,GWLP_USERDATA))) {
        if(client->state_session && client->keyboard.modern_saves && !client->extra_session &&
           !client->playing_title_demo && !client->skipping_scene && !client->suspended &&
           !client->console.open() && !client->exit_modal && !view_context->mirror_phase)
            client->state_strip.entry.capture(renderer,*view_context);
        effect_present_stage="enemy-hud";
        if(!client->playing_title_demo && !client->skipping_scene && !client->suspended &&
           !client->exit_modal && !EnemyHud::draw(renderer,*view_context,enemy_projection,client->keyboard))
            return false;
    }
#endif
    effect_present_stage="shoulder-hud";
    float status_opacity=1.0f;
    auto *hud_icons=&fonts.standalone_icons;
#ifdef RECVX_INPUT
    if(view_context->shoulder_hud) {
        auto *host=reinterpret_cast<WindowState *>(GetWindowLongPtrW(window,GWLP_USERDATA));
        if(host && host->state_session && !host->playing_title_demo) {
            hud_icons=&host->weapon_icons;
            status_opacity=host->status_fade.status_opacity();
        }
    }
#endif
    if (!fonts.shoulder.draw(renderer,*view_context,status_opacity,*hud_icons)) return false;
    effect_present_stage="grenade-overlay";
    std::array<uint32_t,128> grenade_overlays{};
    const unsigned overlay_count=recvx_monitor_grenade_overlays(grenade_overlays.data(),
        static_cast<unsigned>(grenade_overlays.size()));
    if(overlay_count>grenade_overlays.size())return false;
    for(unsigned i=0;i<overlay_count;++i) {
        // njDrawPolygon floors the vertex alpha before GS blending.
        const uint32_t color=grenade_overlays[i]&0xfeffffffu;
        if((color>>24) && !renderer.draw_screen_fade(color))return false;
    }
    effect_present_stage="scope";
    if (!render_weapon_scope(renderer, *view_context)) {
        fprintf(stderr, "Native boundary failure: boundary=player.firearm.scope-draw caller=bhDrawScope "
            "room=%u/%u/%u generation=%llu frame=%d perspective=%d reason=weapon-texture-or-draw\n",
            view_context->stage, view_context->room, view_context->room_case,
            static_cast<unsigned long long>(view_context->generation), view_context->frame, camera->perspective);
        return false;
    }
    effect_present_stage="thermometer";
    if (!render_thermometer(renderer,*view_context)) {
        fprintf(stderr,"Native boundary failure: boundary=effect.thermometer.present caller=bhDrawThermometer "
            "room=%u/%u/%u generation=%llu frame=%d stream=%u slot=%u quads=%u\n",
            view_context->stage,view_context->room,view_context->room_case,
            static_cast<unsigned long long>(view_context->generation),view_context->frame,
            view_context->thermometer.texture_stream,view_context->thermometer.texture_slot,
            view_context->thermometer.count);
        return false;
    }
    effect_present_stage="message";
    if (!midpoint_prompt && !render_message(renderer, fonts, nullptr, 0, false,
        RecvxGameTextLayout::Examination)) {
        fprintf(stderr, "Native room message failed: camera_cut=%u\n", camera->cut_index);
        return false;
    }
    if(sample_attachments && recvx_monitor_message_draws()->count) {
        std::vector<uint8_t> text_pixels(actor_pixels_rgba.size());
        if(!renderer.readback(text_pixels.data(),text_pixels.size())) return false;
        unsigned changed=0;
        for(size_t i=0;i<text_pixels.size();i+=4)
            if(memcmp(text_pixels.data()+i,actor_pixels_rgba.data()+i,3)) ++changed;
        fprintf(stderr,"Native message GPU pixels: glyphs=%u changed=%u/307200\n",
            recvx_monitor_message_draws()->count,changed);
    }
#ifndef RECVX_DISTRIBUTION
    const NativeWorkClock cpu_room_actors;
    QueryPerformanceCounter(&timing_diagnostics);
#endif
    const auto *gameover=recvx_monitor_gameover_draw();
    effect_present_stage="gameover-black";
    if(gameover && gameover->black && !renderer.draw_screen_fade(0xff000000u))return false;
    effect_present_stage="gameover";
    if (!render_gameover(renderer,fonts))return false;
    const int battle_choice=recvx_monitor_battle_card();
    if(battle_choice>=0 && !fonts.draw_battle_cards(renderer,battle_choice))return false;
    uint32_t fade_color = 0;
    const int fade_active = recvx_screen_fade_color(&fade_color);
    if (fade_active < 0) {
        fputs("Native room composition failed: screen fade state malformed\n", stderr);
        return false;
    }
#ifndef RECVX_DISTRIBUTION
    static int previous_fade_active = -2;
    static uint32_t previous_fade_color = 0;
    if (fade_active != previous_fade_active || fade_color != previous_fade_color) {
        fprintf(stderr, "Native room final fade: active=%d color=0x%08x inventory=%d "
                "generation=%llu view=%llu frame=%d visibility_key=%u view_case=%u cut=%u "
                "event=%u shoulder=%u fog=%u rgb=%06x near=%.3f far=%.3f shoulder_reduction=%.3f "
                "lights=%u beam=%.3f\n",
                fade_active,fade_color,recvx_monitor_inventory_ui_active(),
                static_cast<unsigned long long>(scene_context.generation),
                static_cast<unsigned long long>(scene_context.view_serial),scene_context.frame,
                room_visibility_key(scene_context,*resource),scene_context.room_case,scene_context.cut,
                unsigned(scene_context.event_camera_active),unsigned(scene_context.shoulder_view),
                unsigned(room_fog.enabled),room_fog.color&0xffffffu,double(room_fog.near_z),double(room_fog.far_z),
                double(scene_context.shoulder_fog_reduction),visibility_scope.light_count,double(visibility_scope.beam));
        previous_fade_active = fade_active;
        previous_fade_color = fade_color;
    }
#endif
    effect_present_stage="fade";
    if (battle_choice<0 && fade_active > 0 && !renderer.draw_screen_fade(fade_color))
        return false;
    if (midpoint_prompt && !render_message(renderer, fonts, nullptr, 0, false,
        RecvxGameTextLayout::Examination)) return false;
    effect_present_stage="inventory";
    if (recvx_monitor_inventory_ui_active() && !render_inventory_background(renderer, fonts))
        return false;
    // Source ScreenSaver timer overlay follows room, fade and inventory.
    RecvxMessageDrawList countdown={};
    effect_present_stage="countdown";
    if(!recvx_monitor_countdown_draw(&countdown))return false;
    effect_present_stage="countdown-draw";
    if(countdown.count) {
        // Cache one row of type. The hundredths only change UVs.
        constexpr unsigned slot=recvx::QuadRenderer::clock_slot;
        std::vector<RecvxUiLine> cells;
        const wchar_t alphabet[]=L"0123456789:." ;
        for(int j=0;j<12;++j)
            cells.push_back({std::wstring(1,alphabet[j]),32*j,0,32,40,26,0xffffffffu,true});
        if(!recvx_ui_text_prepare(renderer,slot,fonts.text.clock_face,cells,384,40) ||
           !renderer.select_texture(slot))return false;
        for(unsigned j=0;j<countdown.count;++j) {
            const auto &g=countdown.glyphs[j];
            const unsigned cell=g.code==7u?10u:g.code==2u?11u:unsigned(g.code)-16u;
            if(cell>=12u)return false;
            const float mid=g.x+(cell>=10u?0.5f*recvx_message_font_size(g.code):10.0f);
            const recvx::Quad digit={mid-16,g.y-7,mid+16,g.y+33,float(cell)/12,0,float(cell+1u)/12,1,
                {g.color==2u?1.0f:0.15f,g.color==2u?0.16f:1.0f,0.16f,1}};
            if(!renderer.draw(digit,true,true))return false;
        }
    }
    // Opening narration runs over a source-authored black scene fade. Submit
    // its Unicode overlay after that fade, using the same shared room path.
    effect_present_stage="subtitle";
    if (!recvx_monitor_inventory_ui_active() &&
        !recvx_game_subtitle_draw(renderer, fonts.text, recvx_monitor_event_runtime(),
                                  false, ~uint64_t(0), recvx::bgm2_subtitle_clock))
        return false;
    if ((sys->ss_flg & 0xc00000u) == 0x400000u && sys->pdm_alpha && !(sys->cb_flg & 2u)) {
        effect_present_stage="demo-play";
        constexpr unsigned slot=recvx::QuadRenderer::demo_text_texture_slot;
        RecvxUiLine heading{recvx_ui_text(RecvxUiText::DemoPlay),16,88,608,32,22,0xffe0e000u,true};
        RecvxUiLine start{recvx_ui_text(RecvxUiText::PressStart),16,392,608,32,20,0xffe0e000u,true};
        recvx_ui_menu_style(heading,RecvxMenuRole::Title);
        recvx_ui_menu_style(start,RecvxMenuRole::Label);
        std::vector<RecvxUiLine> demo_lines{heading,start};
        recvx_ui_start_badge(demo_lines);
        const recvx::Quad label_quad={0,0,640,480,0,0,1,1,{1,1,1,float(sys->pdm_alpha)/255.0f}};
        if (!recvx_ui_text_prepare(renderer,slot,fonts.demo,demo_lines,640,480) ||
            !renderer.select_texture(slot) || !renderer.draw(label_quad,true,true)) return false;
    }
#ifndef RECVX_DISTRIBUTION
    LARGE_INTEGER compose_end{}, present_end{}, retirement_end{};
    if(time_room_passes)QueryPerformanceCounter(&compose_end);
#endif
    effect_present_stage="device-present";
    if (!renderer.present(occluded, sync_interval))
        return false;
#ifndef RECVX_DISTRIBUTION
    if(time_room_passes)QueryPerformanceCounter(&present_end);
#endif
    /* Full retirement can refuse after present. Keep the effect commands and
     * their leases until it accepts; phase2 effect completion only releases
     * its already-consumed bundle after that last resource consumer. */
    effect_present_stage="pre-accept";
    if(prepared_main && (effects.frame.state!=RecvxNativeRoomEffectPresenter::FrameState::Presenting ||
        effects.frame.present_phase!=2u))return false;
    const unsigned capture_camera = view_context->event_camera_number;
    const unsigned capture_key = view_context->event_camera_key;
    unsigned tank_black_smoke = 0, tank_dust = 0;
    if (prepared_main && view_context->stage == 7u && view_context->room == 0u &&
        view_context->room_case == 0u && capture_camera == 4u) {
        for (const auto &command : effects.frame.draws3d) {
            if (command.family != 1u) continue;
            if (command.draw.id == 2u && command.draw.type == 1u) ++tank_black_smoke;
            if (command.draw.id == 182u && command.draw.type == 62u) ++tank_dust;
        }
    }
    effect_present_stage="frame-retirement";
    if(!full_completion.accept() || !effect_completion.accept())return false;
#ifndef RECVX_DISTRIBUTION
    if(time_room_passes)QueryPerformanceCounter(&retirement_end);
#endif
    effect_present_stage="cinematic-capture";
    // Capture concrete cinematic shots after all source composition layers.
    const auto *capture_runtime = recvx_monitor_room_runtime();
    const bool seated_capture = capture_camera == 33u && capture_key == 2u;
    const bool hand_capture = capture_camera == 35u && capture_key == 0u;
    const bool claire_capture = capture_camera == 1u && capture_key == 0u;
    const auto *cinematic_capture_stem = captures.cinematic.c_str();
    const auto &hand_sequence_path = captures.hand;
    static unsigned hand_sequence_frames = 0;
    const bool hand_sequence = !hand_sequence_path.empty() && hand_capture;
    const unsigned hand_sequence_frame = hand_sequence ? hand_sequence_frames++ : 0u;
    const auto &seated_sequence_path = captures.seated;
    static unsigned seated_sequence_frames = 0;
    const bool seated_sequence = !seated_sequence_path.empty() && seated_capture;
    const unsigned seated_sequence_frame = seated_sequence ? seated_sequence_frames++ : 0u;
    const auto &drop_sequence_path = captures.drop;
    static unsigned drop_sequence_frames = 0;
    const bool drop_sequence = !drop_sequence_path.empty() && capture_runtime &&
        capture_runtime->event_camera_active && capture_runtime->item_count > 1u &&
        capture_runtime->item_motion_state[1].motion_number == 3u &&
        !(capture_runtime->item_state[1].status_flags & 0x01000000u) &&
        !(capture_runtime->item_state[1].model_flags & 1u);
    const unsigned drop_sequence_frame = drop_sequence ? drop_sequence_frames++ : 0u;
    bool cinematic_sampled=false;
    const bool capture_all_shots = !captures.cinematic.empty();
    if (capture_runtime && view_context->event_camera_active &&
        (seated_capture || hand_capture || claire_capture || capture_all_shots || hand_sequence || seated_sequence || drop_sequence) &&
        !recvx_monitor_inventory_ui_active() && !(fade_color >> 24)) {
        wchar_t *event_capture = nullptr;
        size_t event_capture_length = 0;
        native_capture_env(&event_capture, &event_capture_length,
            seated_capture ? L"RECVX_SEATED_CAPTURE" :
                claire_capture ? L"RECVX_CLAIRE_CAPTURE" : L"RECVX_HAND_CAPTURE");
        const unsigned tank_smoke_state = (tank_black_smoke >= 4u ? 1u : 0u) | (tank_dust >= 8u ? 2u : 0u);
        bool capture_tank_smoke = false;
        if (drop_sequence) {
            free(event_capture);
            const size_t capacity = drop_sequence_path.size() + 65u;
            event_capture = static_cast<wchar_t *>(calloc(capacity, sizeof(wchar_t)));
            if (!event_capture) { return false; }
            if (drop_sequence_frame % 3u == 0u && drop_sequence_frame < 120u) {
                swprintf_s(event_capture, capacity, L"%ls_frame%u.ppm", drop_sequence_path.c_str(), drop_sequence_frame);
                const auto &item = capture_runtime->items[1];
                const auto &state = capture_runtime->item_state[1];
                const auto &motion = capture_runtime->item_motion_state[1];
                fprintf(stderr, "Native bottle drop sample: sample=%u camera=%u key=%u motion=%u frame=%d add=%d "
                    "position=%.4f,%.4f,%.4f root=%.4f,%.4f,%.4f child=%.4f,%.4f,%.4f "
                    "held_model_flags=0x%08x item_status=0x%08x scope=production-owner\n",
                    drop_sequence_frame, capture_camera, capture_key, motion.motion_number, motion.frame, motion.motion_add,
                    state.position[0], state.position[1], state.position[2],
                    item.pose[0].position[0], item.pose[0].position[1], item.pose[0].position[2],
                    item.pose[1].position[0], item.pose[1].position[1], item.pose[1].position[2],
                    capture_runtime->object_state[14].model_flags, state.status_flags);
            }
        } else if (seated_sequence) {
            free(event_capture);
            const size_t capacity = seated_sequence_path.size() + 65u;
            event_capture = static_cast<wchar_t *>(calloc(capacity, sizeof(wchar_t)));
            if (!event_capture) { return false; }
            // Bounded final-frame observations retain source pose, depth and draw order.
            if (seated_sequence_frame % 15u == 0u && seated_sequence_frame < 180u) {
                swprintf_s(event_capture, capacity, L"%ls_frame%u.ppm",
                    seated_sequence_path.c_str(), seated_sequence_frame);
                const auto &chair = capture_runtime->object_state[5];
                fprintf(stderr, "Native seated sequence: sample=%u camera=%u key=%u chair_position=%.4f,%.4f,%.4f "
                    "chair_yaw=%d chair_flags=0x%08x chair_status=0x%08x chair_model_flags=0x%08x "
                    "scope=final-device-frame parity=unverified\n",
                    seated_sequence_frame, capture_camera, capture_key,
                    chair.position[0], chair.position[1], chair.position[2], chair.angles[1],
                    chair.flags, chair.status_flags, chair.model_flags);
                for (unsigned slot = 0; slot < capture_runtime->enemy_pool_count; ++slot) {
                    const auto &actor = capture_runtime->actor_state[slot];
                    const auto &state = capture_runtime->enemy_state[slot];
                    fprintf(stderr, "Native seated actor: sample=%u pool=%u id=%u model=%u motion=%u frame=%d add=%d "
                        "position=%.4f,%.4f,%.4f angles=%d,%d,%d\n",
                        seated_sequence_frame, slot, actor.id, actor.model_number, actor.motion_number,
                        actor.frame, actor.motion_add, state.position[0], state.position[1], state.position[2],
                        state.angles[0], state.angles[1], state.angles[2]);
                }
            }
        } else if (hand_sequence) {
            free(event_capture);
            const size_t capacity = hand_sequence_path.size() + 65u;
            event_capture = static_cast<wchar_t *>(calloc(capacity, sizeof(wchar_t)));
            if (!event_capture) { return false; }
            if (hand_sequence_frame % 30u == 0u && hand_sequence_frame < 120u)
                swprintf_s(event_capture, capacity, L"%ls_frame%u.ppm", hand_sequence_path.c_str(), hand_sequence_frame);
        } else if (capture_all_shots) {
            free(event_capture);
            const size_t capacity = captures.cinematic.size() + 65u;
            event_capture = static_cast<wchar_t *>(calloc(capacity, sizeof(wchar_t)));
            if (!event_capture) { return false; }
            if (tank_smoke_state) {
                capture_tank_smoke = true;
                swprintf_s(event_capture, capacity, L"%ls_camera%u_key%u_smoke%u.ppm",
                    cinematic_capture_stem, capture_camera, capture_key, tank_smoke_state);
            } else {
                swprintf_s(event_capture, capacity, L"%ls_camera%u_key%u.ppm",
                    cinematic_capture_stem, capture_camera, capture_key);
            }
        }
        if (event_capture && *event_capture &&
            GetFileAttributesW(event_capture) == INVALID_FILE_ATTRIBUTES) {
            cinematic_sampled=true;
            std::vector<uint8_t> final_pixels(RoomReadbackPixels::bytes);
            FILE *file = nullptr;
            if (!renderer.readback(final_pixels.data(), final_pixels.size()) ||
                _wfopen_s(&file, event_capture, L"wb") || !file) {
                free(event_capture);
                return false;
            }
            bool saved = fprintf(file, "P6\n640 480\n255\n") > 0;
            for (size_t i = 0; saved && i < final_pixels.size(); i += 4)
                saved = fwrite(final_pixels.data() + i, 1, 3, file) == 3;
            saved = fclose(file) == 0 && saved;
            fprintf(stderr,"Native cinematic %s capture: camera=%u key=%u fade=0x%08x saved=%u path=%ls readback=device-final-frame visual_correctness=unverified\n",
                capture_all_shots?"shot":seated_capture?"seated":claire_capture?"claire":"hand",capture_camera,capture_key,
                fade_color,saved?1u:0u,event_capture);
            if (capture_tank_smoke && saved)
                fprintf(stderr, "Native tank smoke capture: generation=%llu view=%llu draw=%llu "
                    "frame=%d tick=%u camera=%u key=%u id2_commands=%u id182_commands=%u occluded=%u\n",
                    static_cast<unsigned long long>(view_context->generation),
                    static_cast<unsigned long long>(view_context->view_serial),
                    static_cast<unsigned long long>(recvx_monitor_effect_packet_serial(view_context)),
                    view_context->frame, view_context->event_tick, capture_camera, capture_key,
                    tank_black_smoke, tank_dust, occluded ? 1u : 0u);
            free(event_capture);
            if (!saved) { return false; }
        } else {
            free(event_capture);
        }
    }
    effect_present_stage="final-frame-readback";
    static unsigned final_sample_frame = 0;
    const auto *pickup_capture_request = captures.pickup.c_str();
    RecvxPickupDisplaySnapshot pickup_capture = {};
    const bool capture_pickup = pickup_capture_request && *pickup_capture_request &&
        recvx_monitor_inventory_ui_active() &&
        recvx_monitor_pickup_display_snapshot(&pickup_capture) && pickup_capture.input_ready &&
        GetFileAttributesW(pickup_capture_request) == INVALID_FILE_ATTRIBUTES;
    const bool sample_final = shadow_final_capture || sample_room ||
        (frame_trace_requested && (++final_sample_frame % 30u) == 0u) ||
        !captures.message.empty() || capture_pickup;
    RoomReadbackPixels pixels(sample_final);
    if (sample_final && !renderer.readback(pixels.data(), pixels.size())) {
        return false;
    }
    effect_present_stage="pickup-capture";
    // Capture the final device-rendered frame after the independent pickup draw.
    // Existing files are preserved; a submitted batch is not pixel correctness.
    if (capture_pickup) {
        FILE *file=nullptr;
        if (_wfopen_s(&file,pickup_capture_request,L"wb") || !file) {
            return false;
        }
        bool saved=fprintf(file,"P6\n640 480\n255\n")>0;
        size_t nonblack=0;
        for (size_t i=0;saved && i<pixels.size();i+=4) {
            saved=fwrite(pixels.data()+i,1,3,file)==3;
            if (pixels[i] || pixels[i+1] || pixels[i+2]) ++nonblack;
        }
        saved=fclose(file)==0 && saved;
        if (!saved) {return false;}
        fprintf(stderr,"Native pickup capture: item=%u textures=%u nonblack=%zu/%zu "
            "readback=device-final-frame path=%ls visual_correctness=unverified\n",
            pickup_capture.item_id,pickup_capture.texture_count,nonblack,pixels.size()/4,
            pickup_capture_request);
    }
    effect_present_stage="message-capture";
    // Opt-in local screenshot of an actually submitted message frame.
    if (recvx_monitor_message_draws()->count >= 47) {
        const auto *message_capture = captures.message.c_str();
        if(message_capture && *message_capture && GetFileAttributesW(message_capture)==INVALID_FILE_ATTRIBUTES) {
            FILE *file=nullptr;
            if(_wfopen_s(&file,message_capture,L"wb") || !file) {return false;}
            bool saved=fprintf(file,"P6\n640 480\n255\n")>0;
            for(size_t i=0;saved && i<pixels.size();i+=4) saved=fwrite(pixels.data()+i,1,3,file)==3;
            saved=fclose(file)==0 && saved;
            if(!saved) {return false;}
            fprintf(stderr,"Native message capture: glyphs=%u path=%ls\n",recvx_monitor_message_draws()->count,message_capture);
        }
    }
    unsigned nonblack = 0;
    for (size_t i = 0; i + 3 < pixels.size(); i += 4)
        if (pixels[i] > 3 || pixels[i + 1] > 3 || pixels[i + 2] > 3)
            ++nonblack;
    unsigned pre_fade_nonblack = 0;
    for (size_t i = 0; i + 3 < room_pixels.size(); i += 4)
        if (room_pixels[i] > 3 || room_pixels[i + 1] > 3 || room_pixels[i + 2] > 3)
            ++pre_fade_nonblack;
    if (sample_room && camera->cut_index == UINT32_MAX) {
        unsigned min_x = 640, min_y = 480, max_x = 0, max_y = 0;
        for (unsigned y = 0; y < 480; ++y) {
            for (unsigned x = 0; x < 640; ++x) {
                const size_t at = (static_cast<size_t>(y) * 640u + x) * 4u;
                if (room_pixels[at] > 3 || room_pixels[at + 1] > 3 || room_pixels[at + 2] > 3) {
                    if (x < min_x) min_x = x;
                    if (y < min_y) min_y = y;
                    if (x > max_x) max_x = x;
                    if (y > max_y) max_y = y;
                }
            }
        }
        if (min_x < 640) {
            fprintf(stderr,
                    "Native event camera readback: pre_fade_nonblack=%u/307200 "
                    "bounds=[%u,%u]-[%u,%u]\n",
                    pre_fade_nonblack, min_x, min_y, max_x, max_y);
        } else {
            fprintf(stderr,
                    "Native event camera readback: pre_fade_nonblack=0/307200 bounds=none\n");
        }
    }
    if (trace_room_projection) {
        recvx_system_frame_log(
                "Native %s camera projection: vertices=%u inside=%u forward=%u "
                "world=[%.3f,%.3f,%.3f]-[%.3f,%.3f,%.3f] "
                "clip=[%.3f,%.3f,%.3f,%.3f]-[%.3f,%.3f,%.3f,%.3f]\n",
                camera->cut_index == UINT32_MAX ? "event" : "static", event_projected, event_inside, event_forward,
                event_world_min[0], event_world_min[1], event_world_min[2],
                event_world_max[0], event_world_max[1], event_world_max[2],
                event_clip_min[0], event_clip_min[1], event_clip_min[2], event_clip_min[3],
                event_clip_max[0], event_clip_max[1], event_clip_max[2], event_clip_max[3]);
    }
    // Startup and apply_console_settings own the title. Sending WM_SETTEXT on
    // every submitted frame needlessly invalidates the non-client area.
    effect_present_stage="room-capture";
    /* Optional local GPU evidence; caller supplies an ignored output path. */
    const auto *capture = captures.room.c_str();
    const bool actor_capture = captures.actor_clip;
    if (*capture && camera->cut_index != UINT32_MAX && GetFileAttributesW(capture) == INVALID_FILE_ATTRIBUTES)
    {
        FILE *output = nullptr;
        /* Preserve the first static CUT capture; event cameras may be dark or
         * outside the room and must not overwrite the static evidence. */
        if (_wfopen_s(&output, capture, L"wb") != 0 || !output) {
            return false;
        } else {
            bool saved = fprintf(output, "P6\n640 480\n255\n") > 0;
            const auto &capture_pixels = (renderer.silhouette_shadows() || source_ot_main) ? pixels :
                (actor_capture ? actor_pixels_rgba : room_pixels);
            for (size_t i = 0; saved && i < capture_pixels.size(); i += 4)
                saved = fwrite(capture_pixels.data() + i, 1, 3, output) == 3;
            saved = fclose(output) == 0 && saved;
            if (!saved) return false;
        }
    }
    recvx_system_frame_log(
            "Native room materials: textures=%u batches=%u uv=cnk_1023 lighting=room-difamb-only blend=host_approximation\n",
            textures.count, batches);
    recvx_system_frame_log("Native room material variants: flags0=%u/%u flags1=%u/%u flags2=%u/%u flags3=%u/%u\n",
        material_variant_counts[0][0],material_variant_counts[0][1],material_variant_counts[1][0],material_variant_counts[1][1],
        material_variant_counts[2][0],material_variant_counts[2][1],material_variant_counts[3][0],material_variant_counts[3][1]);
    const unsigned reported_nonblack = camera->cut_index != UINT32_MAX ? pre_fade_nonblack : nonblack;
    recvx_system_frame_log(
            "Native room frame submitted: RM_%04u models=%u visited=%u hidden=%u vertices=%u indices=%u "
            "nonblack=%u/307200 fit_camera=false cut=%u snapshot=true "
            "pre_fade_nonblack=%u final_nonblack=%u room_sampled=%u final_sampled=%u fade_active=%d fade_color=0x%08x inventory=%d\n",
             (unsigned)(uint8_t)sys->stg_no*1000u+(unsigned)(uint8_t)sys->rom_no*10u,
             draws, list.visited_count, list.hidden_count, total_vertices, total_indices,
             reported_nonblack, camera->cut_index, pre_fade_nonblack, nonblack,
             sample_room ? 1u : 0u, sample_final ? 1u : 0u, fade_active, fade_color, recvx_monitor_inventory_ui_active());
    /* Event cameras are not CUT cameras. A source event may legitimately point
     * outside the currently decoded room (for example during a dark transition),
     * so the frame remains a submitted production frame even when readback is
     * uniformly black. Static CUT snapshots still require visible pixels. */
    /* A newly attached static CUT is intentionally black while the source
     * fade is still opaque.  Keep submitting those frames so the Game-task
     * can advance the fade and expose the room on a later frame. */
#ifndef RECVX_DISTRIBUTION
    const NativeWorkClock cpu_room_end;
    QueryPerformanceCounter(&timing_end);
    const auto uploads_end=renderer.room_upload_counts();
    const auto room_b0_maps=uploads_end.b0_maps-uploads_before_scene.b0_maps;
    const auto room_b0_reuses=uploads_end.b0_reuses-uploads_before_scene.b0_reuses;
    const auto shared_binds=uploads_end.shared_texture_binds-uploads_before_scene.shared_texture_binds;
    const auto shared_scans=uploads_end.shared_texture_scans-uploads_before_scene.shared_texture_scans;
    const double render_frame_ms = 1000.0 *
        (timing_end.QuadPart - timing_begin.QuadPart) / timing_frequency.QuadPart;
    static int memory_trace_mode = -1;
    static unsigned memory_trace_frame = 0;
    if (memory_trace_mode < 0) {
        char *value = nullptr;
        size_t length = 0;
        native_capture_env(&value, &length, "RECVX_MEMORY_TRACE");
        memory_trace_mode = value && *value ? 1 : 0;
        free(value);
    }
    if (memory_trace_mode && (++memory_trace_frame % 300u) == 0u) {
        PROCESS_MEMORY_COUNTERS_EX counters = {};
        counters.cb = sizeof(counters);
        const BOOL sampled = GetProcessMemoryInfo(GetCurrentProcess(),
            reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&counters), sizeof(counters));
        const size_t title_heap = recvx_title_state_heap_used();
        fprintf(stderr, "Native memory sample: frame=%u render_ms=%.3f working_set=%llu "
                "private_bytes=%llu title_heap=%zu room_generation=%llu sampled=%u\n",
                memory_trace_frame, render_frame_ms,
                sampled ? static_cast<unsigned long long>(counters.WorkingSetSize) : 0ull,
                sampled ? static_cast<unsigned long long>(counters.PrivateUsage) : 0ull,
                title_heap, static_cast<unsigned long long>(room_generation), sampled ? 1u : 0u);
    }
    if(render_frame_ms>50.0) {
        const unsigned source_frame=static_cast<unsigned>(sys->eor_ct);
        native_slow_work("room.total",cpu_room_begin,cpu_room_end,room_generation,source_frame);
        native_slow_work("room.textures",cpu_room_begin,cpu_room_textures,room_generation,source_frame);
        native_slow_work("room.static",cpu_room_textures,cpu_room_scene,room_generation,source_frame);
        native_slow_work("room.actors-finish",cpu_room_scene,cpu_room_actors,room_generation,source_frame);
        native_slow_work("room.compose-present",cpu_room_actors,cpu_room_end,room_generation,source_frame);
    }
    if (render_frame_ms > 50.0) {
        // Reuse the seven actor timestamps already sampled for the rolling report.
        const auto actor_ms=[&](LARGE_INTEGER begin,LARGE_INTEGER end) {
            return 1000.0*double(end.QuadPart-begin.QuadPart)/double(timing_frequency.QuadPart);
        };
        fprintf(stderr, "Native room slow render: total_ms=%.3f texture_decode_upload_ms=%.3f "
                "static_scene_ms=%.3f actors_readback_diagnostics_ms=%.3f "
                "composition_present_final_readback_ms=%.3f generation=%llu cut=%u "
                "glyphs=%u attachment_sampled=%u final_sampled=%u camera=%s "
                "room=%u/%u/%u view=%llu frame=%d props_ms=%.4f enemies_ms=%.4f objects_items_ms=%.4f "
                "player_bucket_ms=%.4f attachments_ms=%.4f effects_ms=%.4f finish_ms=%.4f "
                "scene_node_hits=%llu scene_node_decodes=%llu scene_linear_batches=%llu items_linear_batches=%llu "
                "room_b0_maps=%llu room_b0_reuses=%llu shared_texture_binds=%llu shared_texture_scans=%llu\n",
                render_frame_ms,
                1000.0 * (timing_textures.QuadPart - timing_begin.QuadPart) / timing_frequency.QuadPart,
                1000.0 * (timing_scene.QuadPart - timing_textures.QuadPart) / timing_frequency.QuadPart,
                1000.0 * (timing_diagnostics.QuadPart - timing_scene.QuadPart) / timing_frequency.QuadPart,
                1000.0 * (timing_end.QuadPart - timing_diagnostics.QuadPart) / timing_frequency.QuadPart,
                static_cast<unsigned long long>(room_generation), camera->cut_index,
                recvx_monitor_message_draws()->count,
                sample_attachments ? 1u : 0u, sample_final ? 1u : 0u,
                camera->cut_index == UINT32_MAX ? "event" : "static",
                scene_context.stage,scene_context.room,scene_context.room_case,
                static_cast<unsigned long long>(scene_context.view_serial),scene_context.frame,
                actor_ms(timing_scene,timing_props),actor_ms(timing_props,timing_actors),
                actor_ms(timing_actors,timing_items),actor_ms(timing_items,timing_player),
                actor_ms(timing_player,timing_effects_begin),actor_ms(timing_effects_begin,timing_effects_end),
                actor_ms(timing_effects_end,timing_diagnostics),
                static_cast<unsigned long long>(scene_hits),static_cast<unsigned long long>(scene_decodes),
                static_cast<unsigned long long>(scene_linear),static_cast<unsigned long long>(items_linear),
                static_cast<unsigned long long>(room_b0_maps),static_cast<unsigned long long>(room_b0_reuses),
                static_cast<unsigned long long>(shared_binds),static_cast<unsigned long long>(shared_scans));
    }
    if(effect_benchmark || (time_room_passes && render_frame_ms>50.0)) {
        // Only real room draws reach this point. Extra retained Presents have no
        // source submission. The main OT flush is part of effects_ms, outside the
        // seven contiguous intervals below. The optional full mirror has its own flush.
        const auto ms=[&](LARGE_INTEGER start,LARGE_INTEGER finish) {
            return 1000.0*double(finish.QuadPart-start.QuadPart)/double(timing_frequency.QuadPart);
        };
        fprintf(stderr,"Native room pass timing: generation=%llu view=%llu room=%u/%u/%u cut=%u "
            "event=%u camera=%u key=%u frame=%d prepared=%u full=%u model=%u silhouette=%u "
            "sampled=%u room_ms=%.4f player_bucket_ms=%.4f ot_effects_ms=%.4f ot_images_ms=%.4f "
            "ot_models_ms=%.4f body_capture_ms=%.4f accessories_capture_ms=%.4f water_ms=%.4f "
            "shadow_end_ms=%.4f main_flush_ms=%.4f shoulder=%u beam=%.3f meter=%u lights=%u chest=%u "
            "compose_ms=%.4f present_ms=%.4f retirement_ms=%.4f post_ms=%.4f scope=cpu-wall-includes-driver-waits\n",
            static_cast<unsigned long long>(scene_context.generation),
            static_cast<unsigned long long>(scene_context.view_serial),
            scene_context.stage,scene_context.room,scene_context.room_case,camera->cut_index,
            unsigned(scene_context.event_camera_active),scene_context.event_camera_number,
            scene_context.event_camera_key,scene_context.frame,prepared_main?1u:0u,full_snapshot_main?1u:0u,
            scene_context.model_snapshot_scope,renderer.silhouette_shadows()?1u:0u,
            sample_room || sample_final || cinematic_sampled ? 1u:0u,render_frame_ms,ms(timing_items,timing_player),
            ms(timing_items,ot_effects_end),ms(ot_effects_end,ot_images_end),ms(ot_images_end,ot_models_end),
            ms(ot_models_end,body_end),ms(body_end,accessories_end),ms(accessories_end,water_end),
            ms(water_end,timing_player),ms(flush_begin,flush_end),
            unsigned(scene_context.shoulder_view),double(visibility_scope.beam),unsigned(visibility_scope.meter),
            visibility_scope.light_count,unsigned(visibility_scope.attached),
            ms(timing_diagnostics,compose_end),ms(compose_end,present_end),
            ms(present_end,retirement_end),ms(retirement_end,timing_end));
    }
    static unsigned timing_samples = 0;
    static double timing_sum[4] = {};
    static uint64_t scene_linear_sum=0, items_linear_sum=0;
    static uint64_t room_b0_maps_sum=0, room_b0_reuses_sum=0;
    static uint64_t shared_binds_sum=0, shared_scans_sum=0;
    static double detail_sum[7] = {};
    static uint64_t detail_generation = 0;
    if (detail_generation != room_generation) {
        timing_samples=0;
        for (double &value : timing_sum) value=0;
        for (double &value : detail_sum) value=0;
        scene_linear_sum=items_linear_sum=0;
        room_b0_maps_sum=room_b0_reuses_sum=0;
        shared_binds_sum=shared_scans_sum=0;
        detail_generation=room_generation;
    }
    const LONGLONG detail_boundaries[] = {timing_scene.QuadPart, timing_props.QuadPart,
        timing_actors.QuadPart, timing_items.QuadPart, timing_player.QuadPart,
        timing_effects_begin.QuadPart, timing_effects_end.QuadPart, timing_diagnostics.QuadPart};
    for (unsigned index=0; index<7; ++index)
        detail_sum[index] += 1000.0*(detail_boundaries[index+1]-detail_boundaries[index])/
            timing_frequency.QuadPart;
    const LONGLONG boundaries[] = {timing_begin.QuadPart, timing_textures.QuadPart,
        timing_scene.QuadPart, timing_diagnostics.QuadPart, timing_end.QuadPart};
    for (unsigned index = 0; index < 4; ++index)
        timing_sum[index] += 1000.0 * (boundaries[index + 1] - boundaries[index]) /
            timing_frequency.QuadPart;
    scene_linear_sum+=scene_linear;
    items_linear_sum+=items_linear;
    room_b0_maps_sum+=room_b0_maps;
    room_b0_reuses_sum+=room_b0_reuses;
    shared_binds_sum+=shared_binds;
    shared_scans_sum+=shared_scans;
    if (++timing_samples == 30) {
        fprintf(stderr, "Native room render timing: samples=30 texture_decode_upload_ms=%.3f "
            "static_scene_ms=%.3f actors_readback_diagnostics_ms=%.3f "
            "composition_present_final_readback_ms=%.3f\n",
            timing_sum[0] / 30, timing_sum[1] / 30, timing_sum[2] / 30, timing_sum[3] / 30);
        fprintf(stderr,"Native room actor timing: samples=30 generation=%llu room=%u/%u cut=%u "
            "props_ms=%.3f enemies_readback_ms=%.3f objects_items_ms=%.3f player_readback_ms=%.3f "
            "attachments_lighter_sparks_ms=%.3f effects_ms=%.3f finish_scene_message_ms=%.3f "
            "effect_batches=%u attachment_sampled=%u scene_linear_batches=%llu items_linear_batches=%llu "
            "room_b0_maps=%llu room_b0_reuses=%llu shared_texture_binds=%llu shared_texture_scans=%llu "
            "scope=cpu-wall-includes-driver-waits\n",
            static_cast<unsigned long long>(room_generation),unsigned(sys->stg_no),unsigned(sys->rom_no),
            camera->cut_index,detail_sum[0]/30,detail_sum[1]/30,detail_sum[2]/30,detail_sum[3]/30,
            detail_sum[4]/30,detail_sum[5]/30,detail_sum[6]/30,effects.submitted_batches,
            sample_attachments?1u:0u,static_cast<unsigned long long>(scene_linear_sum),
            static_cast<unsigned long long>(items_linear_sum),
            static_cast<unsigned long long>(room_b0_maps_sum),static_cast<unsigned long long>(room_b0_reuses_sum),
            static_cast<unsigned long long>(shared_binds_sum),static_cast<unsigned long long>(shared_scans_sum));
        scene_linear_sum=items_linear_sum=0;
        room_b0_maps_sum=room_b0_reuses_sum=0;
        shared_binds_sum=shared_scans_sum=0;
        timing_samples = 0;
        for (double &value : timing_sum) value = 0;
        for (double &value : detail_sum) value = 0;
    }
#endif
    /* When final_sampled is false, pixels is intentionally empty to avoid a
     * readback on every gameplay frame. An empty sample is not evidence of a
     * black frame; keep the static CUT alive until the next scheduled sample. */
    effect_present_stage="final-frame-visibility";
    if(sample_final && !nonblack && camera->cut_index != UINT32_MAX && fade_active <= 0)return false;
    effect_present_stage="device-diagnostics";
    return !renderer.debug_errors();
}

/* Deferred means no clear/submit/present occurred. Only a later Game can
 * supply another source bundle; callers must not copy or count the old scene. */
int render_attached_room(recvx::QuadRenderer &renderer, HWND window,
                         const RecvxRoomGeometry &geometry, RecvxNativeRoomObjectPresenter (&object_owners)[RECVX_ROOM_RUNTIME_MAX_OBJECTS+RECVX_ROOM_RUNTIME_MAX_ITEMS],
                         RecvxNativeDoorPresenter &presenter, RecvxNativeTypewriterPresenter &typewriter,
                         RecvxNativeRoomEffectPresenter &effects, MessageTextureCache &fonts,
                         unsigned sync_interval = 1, bool *load_retry_available = nullptr)
{
    const char *stage="room-present-entry";
    // A failed effect submission can retire the published view during unwinding.
    const auto context=room_frame_failure_context();
    const int result=render_attached_room_impl(renderer,window,geometry,object_owners,
        presenter,typewriter,effects,fonts,sync_interval,stage,load_retry_available);
    if(result==RoomFrameFailed) {
        report_room_frame_failure(renderer,stage,context);
        (void)recvx_fault_decide(RECVX_FAULT_ROOM_FRAME,1);
    }
    return result;
}

bool run_startup_sequence(HWND window, const recvx::GraphicsOptions &graphics, RecvxDisc &disc, bool smoke, bool skip_movie,
                          const wchar_t *movie_override, const wchar_t *movie_audio_override,
                          unsigned movie_number)
{
    StartupSequenceResult result;
    SetWindowTextW(window, recvx_native_window_title());
    ShowWindow(window, SW_SHOWNORMAL);
    UpdateWindow(window);
    // 预览接收已解码的堆对象，避免再申请并复制整块几何。
    std::unique_ptr<RecvxRoomGeometry> geometry;
    if (!play_movie(window, disc, smoke, skip_movie, movie_override, movie_audio_override,
                    movie_number, result) ||
        !load_first_room(disc, result, geometry))
        return false;
    SetWindowTextW(window, recvx_native_window_title());
    const bool preview_ok = render_room_preview(window, graphics, false, smoke, *geometry, result);
    // A solid-color model preview is now available. Renderer parity remains
    // pending for textures/materials/camera, so retain that distinction in
    // the machine-readable result.
    result.renderer_pending = true;
    printf("{\"mode\":\"startup_sequence\",\"movie_found\":%s,\"movie_started\":%s,"
           "\"movie_finished\":%s,\"movie_skipped\":%s,\"room_loaded\":%s,"
           "\"geometry_vertices\":%u,\"geometry_indices\":%u,\"geometry_strips\":%u,"
           "\"renderer_pending\":%s,\"geometry_drawn\":%s,\"geometry_visible\":%s,"
           "\"preview_nonblack_pixels\":%u}\n",
           result.movie_found ? "true" : "false", result.movie_started ? "true" : "false",
           result.movie_finished ? "true" : "false", result.movie_skipped ? "true" : "false",
           result.room_loaded ? "true" : "false", result.geometry_vertices,
           result.geometry_indices, result.geometry_strips,
           result.renderer_pending ? "true" : "false", result.geometry_drawn ? "true" : "false",
           result.geometry_visible ? "true" : "false", result.preview_nonblack_pixels);
    return preview_ok;
}

#include "startup_cards.inc"

bool run_startup_media_boundary(HWND window, RecvxDisc &disc, recvx::QuadRenderer &renderer,
                                bool smoke, bool skip_movie, const wchar_t *movie_override,
                                const wchar_t *audio_override, bool *movie_skipped)
{
    if (movie_skipped)
        *movie_skipped = false;
    // Init, Warning and IPL still require the original platform services. This
    // boundary only validates/plays the source-confirmed IPL movie and does
    // not pretend that those three original task bodies have run.
#ifndef RECVX_DISTRIBUTION
    fprintf(stderr,
            "Startup host boundary: bhSysCallInit/bhSysCallWarning/bhSysCallIpl "
            "not executed; IPL movie handoff=MV_016.PSS\n");
#endif
    StartupSequenceResult pv = {};
#ifdef RECVX_MOVIE_DECODER
    (void)movie_override;
    (void)audio_override;
    if (!play_native_title_pv(window, disc, renderer, smoke, skip_movie, &pv.movie_skipped))
        return false;
    pv.movie_finished = !pv.movie_skipped;
#else
    (void)renderer;
    if (!play_movie(window, disc, smoke, skip_movie, movie_override, audio_override, 16, pv))
        return false;
#endif
    if(movie_skipped)*movie_skipped=pv.movie_skipped;
#ifndef RECVX_DISTRIBUTION
    fprintf(stderr, "Startup PV boundary complete: movie=16 skipped=%s finished=%s\n",
            pv.movie_skipped ? "true" : "false", pv.movie_finished ? "true" : "false");
#endif
    return true;
}

#include "room_state_photos.inc"
#include "room_states_host.inc"
#include "mercenaries_records.inc"
#include "mercenaries_menu.inc"

/* --goto is a single shared Monitor travel request, consumed once per session. It is
 * declared here because the parser and the gameplay loop live on either side of
 * run_original_title. */
static int goto_stage = -1, goto_room = -1, goto_case = 0, goto_position = 0;
static bool goto_fired = false, goto_reported = false;

int run_original_title(HWND window, WindowState &state, RecvxDisc &disc,
                       const std::filesystem::path &game_path, bool warp, bool smoke,
                       bool skip_movie, const wchar_t *movie_override,
                       const wchar_t *movie_audio_override, bool startup_flow,
                       bool auto_new_game, bool no_required_dialog, bool door_room_smoke)
{
    struct Backend
    {
        recvx::QuadRenderer renderer;
        MessageTextureCache message_fonts;
        RecvxNativeDoorPresenter door_presenter{&renderer};
        RecvxNativeRoomEffectPresenter effect_presenter{&renderer};
        RecvxNativeTypewriterPresenter typewriter_presenter{&renderer};
        RecvxNativeTitlePresenter title_presenter;
        RecvxNativeRoomObjectPresenter gate_owner[RECVX_ROOM_RUNTIME_MAX_OBJECTS+RECVX_ROOM_RUNTIME_MAX_ITEMS];
        unsigned uploads = 0, releases = 0;
        bool ok = true;
    } backend;
    backend.effect_presenter.capture_context=&backend;
    backend.effect_presenter.capture_models=[](void *context,const RecvxMonitorDrawViewContext &view,
        unsigned phase,std::vector<RecvxNativeCnkModelSnapshot> &models)->int {
        auto &b=*static_cast<Backend *>(context);
        return capture_room_models(b.renderer,b.gate_owner,view,phase,models);
    };
    if (!backend.renderer.configure(native_graphics_options(state)) || !backend.renderer.initialize(warp, native_renderer_debug_layer()) || !backend.renderer.target(640, 480) ||
        !attach_host_window(backend.renderer,window)) {
        fprintf(stderr, "Startup renderer: %s\n", backend.renderer.error());
        return 1;
    }
    recvx_monitor_set_shoulder_output(state.keyboard.graphics.internal_width,
        state.keyboard.graphics.internal_height);
    // Apply after a completed frame and before the next projection is issued.
    // A retained-only Present must never see a freshly allocated empty target.
    const auto sync_scene_size=[&]() {
        using Phase=RecvxNativeRoomEffectPresenter::FrameState;
        const auto busy=[](Phase phase) {
            return phase==Phase::Building || phase==Phase::Published || phase==Phase::Presenting;
        };
        const auto &owner=backend.effect_presenter;
        if(busy(owner.frame.state) || busy(owner.mirror.state) || busy(owner.full_heat.state) ||
           backend.renderer.source_ot_pending() || backend.renderer.source_target_active())return true;
        const auto &g=state.keyboard.graphics;
        backend.renderer.hd_textures(g.hd_textures);
        if(backend.renderer.apply_postprocess(g.post) &&
           backend.renderer.resize_scene(g.internal_width?g.internal_width:640u*g.internal_scale,
                                         g.internal_height?g.internal_height:480u*g.internal_scale)) {
            recvx_monitor_set_shoulder_output(g.internal_width,g.internal_height);
            return true;
        }
        fprintf(stderr,"Native live graphics update failed: %s\n",backend.renderer.error());
        return false;
    };
    /* The startup PV is rendered by this renderer before the Title loop
     * reaches its normal ShowWindow path. Keep the single host HWND visible
     * for both the initial PV and the later Title state. */
    ShowWindow(window, startup_flow && !smoke && !skip_movie && state.startup_state.empty() ? SW_SHOW : SW_SHOWNOACTIVATE);
    UpdateWindow(window);
    auto upload = [](void *context, unsigned slot, const RecvxImage *im) -> int
    {
        auto &b = *static_cast<Backend *>(context);
        ++b.uploads;
        if(!b.renderer.texture_slot(slot,im->info.width,im->info.height,im->rgba,im->size))return 0;
        return slot!=0u || recvx::art::title(b.renderer,
            {im->info.width,im->info.height,im->rgba,im->size},b.title_presenter.japanese_voice);
    };
    auto release = [](void *context, unsigned slot)
    {
        auto &b = *static_cast<Backend *>(context);
        ++b.releases;
        if(slot==0u) {
            b.ok=recvx::art::release_title(b.renderer) && b.ok;
            b.ok=b.renderer.release_texture(recvx::QuadRenderer::title_legal_slot) && b.ok;
            b.title_presenter.legal={};
            b.title_presenter.japanese_voice.clear();
        }
        b.ok = b.renderer.release_texture(slot) && b.ok;
    };
    if (!recvx_title_state_open(&disc, upload, release, &backend))
        return 1;
    /* Card presence is independent of the optional system settings file. */
    if (!recvx_card_mount_native_default()) {
        recvx_title_state_close();
        return 1;
    }
#ifndef RECVX_DISTRIBUTION
    fprintf(stderr,"Native save directory: %ls card_ports=%d/%d\n",
        recvx_save_store_directory(),CheckMcSelectPortInfoType(0),CheckMcSelectPortInfoType(1));
#endif
    if (!recvx_monitor_bind_door_present(recvx_native_door_present, &backend.door_presenter) ||
        !recvx_monitor_bind_room_model_textures(recvx_native_room_effect_textures, &backend.effect_presenter) ||
        !recvx_native_room_effect_frame_bind(backend.effect_presenter) ||
        !recvx_monitor_bind_model_textures(recvx_native_model_textures, &backend.renderer)) {
        recvx_title_state_close();
        return 1;
    }
    if (!recvx_monitor_bind_palette(recvx_native_palette, &backend.renderer) ||
        !recvx_monitor_bind_room_restore(recvx_native_room_restore, &backend.renderer)) {
        recvx_title_state_close();
        return 1;
    }
    NativeRoomStates room_states(state,backend.renderer);
    if (!room_states.initialize(disc)) {recvx_title_state_close();return 1;}
    state.state_session=!smoke;
    state.state_handler=[&](const RecvxStateCommand &command) {return room_states.request(command);};
    state.console.bind_state_handler(state.state_handler);
    struct StateBindingScope {
        WindowState &window;
        ~StateBindingScope() {
            recvx_monitor_set_shoulder_fog(nullptr,nullptr);
            recvx_input_release_triggers();
            release_shoulder_mouse(window);
            window.heartbeat_suppressed=false;
            window.flashlight={};window.light_history={};
            window.shoulder_fog={};
            window.state_session=false;window.state_handler={};window.console.bind_state_handler({});
            window.weapon_icons={};
            window.state_strip={};window.history={};
            window.quick.clear();window.status_fade.clear();window.run.stop(window.overlay);
            memset(window.state_key_consumed,0,sizeof(window.state_key_consumed));
        }
    } state_binding_scope{state};
    recvx_monitor_set_shoulder_fog(prepare_shoulder_fog,&state);
    bool startup_load=!state.startup_state.empty();
    if (startup_load) {
        RecvxStateCommand command;command.kind=RecvxStateCommand::Kind::Load;
        command.latest=state.startup_state==L"latest";
        command.slot=command.latest ? -1 : int(state.startup_state[0]-L'0');
        room_states.request(command);room_states.service();
        // Startup has no live gameplay yet. Pump UI while the same IO worker
        // resolves --load-state; normal in-game service never waits for disk.
        while(room_states.busy()) {
            if(!pump()) {recvx_title_state_close();return 1;}
            MsgWaitForMultipleObjectsEx(0,nullptr,1,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
            room_states.service();
        }
        if (!room_states.has_load()) {
            if(recvx_fault_decide(RECVX_FAULT_STARTUP_LOAD,0)!=RECVX_FAULT_CANCEL) {
                recvx_title_state_close();return 1;
            }
            startup_load=false;
            clear_console_input(state);
        }
    }
    auto bind_required_notice = [&]() {
    if (!smoke && !no_required_dialog)
        recvx_title_set_required_notice([](void *context, const char *operation)
        {
            const HWND owner = static_cast<HWND>(context);
#ifdef RECVX_DISTRIBUTION
            (void)operation;
            MessageBoxW(IsWindow(owner)?owner:nullptr,
                L"The game cannot continue. Please restart from your latest save. (78)",
                L"RECVX",MB_OK | MB_ICONERROR);
#else
            const std::string message =
                "The native startup flow reached a required host boundary:\n\n" +
                std::string(operation) +
                "\n\nThe source event cannot continue until this boundary is implemented."
                "\nThe program will close with diagnostic exit code 78."
                "\nSee the launcher logs for the exact event PC and opcode.";
            MessageBoxA(IsWindow(owner) ? owner : nullptr, message.c_str(),
                        "RECVX - Native port incomplete", MB_OK | MB_ICONINFORMATION);
#endif
        }, window);
    };
    bind_required_notice();
    int result = 0;
    bool merc_return=false;
    MusicGallery gallery(game_path);
    MercMenu::Restart merc_next{};
    auto restart_title = [&]() {
        merc_return=false;
        state.arena_fade={};
        state.flashlight={};state.light_history={};
        state.shoulder_fog={};
        release_shoulder_mouse(state);
        state.heartbeat_suppressed=false;
        if (!recvx_native_ps2_title_restart(&disc,upload,release,&backend,backend.renderer,
            backend.door_presenter,backend.typewriter_presenter,backend.effect_presenter) || !backend.ok) {
            (void)recvx_fault_decide(RECVX_FAULT_TITLE_RESTART,0);
            return false;
        }
        for(auto &counter:fault_counts)counter={};
        const auto capture_models=backend.effect_presenter.capture_models;
        void *capture_context=backend.effect_presenter.capture_context;
        backend.effect_presenter = RecvxNativeRoomEffectPresenter{&backend.renderer};
        backend.effect_presenter.capture_models=capture_models;
        backend.effect_presenter.capture_context=capture_context;
        backend.message_fonts=MessageTextureCache{};
        state.weapon_icons={};
        backend.title_presenter=RecvxNativeTitlePresenter{};
        if(state.extra_session) {
            state.extra_session=false;
            state.keyboard.shoulder_view=state.before_extra_shoulder;
            state.console.synchronize(state.keyboard);
            recvx_monitor_set_shoulder_view(state.keyboard.shoulder_view);
        }
        state.quick.clear();state.status_fade.clear();state.run.stop(state.overlay);
        for (auto &owner : backend.gate_owner) owner=RecvxNativeRoomObjectPresenter{};
        auto_new_game=false;
        bind_required_notice();
        recvx_system_trace_enable(startup_flow);
        room_states.new_title();
        if (state.playing_title_demo || result==6) {
            state.playing_title_demo=false;
            // Never turn a pending live request into an accepted startup choice.
            recvx_monitor_set_player_appearance(state.console.appearance_pending() ?
                RECVX_PLAYER_APPEARANCE_ORIGINAL : state.keyboard.player_appearance);
            apply_console_settings(window,state);
            clear_console_input(state);
        }
        fprintf(stderr,"Native soft restart: session=fresh target=title old-room/audio/tasks=retired\n");
        return true;
    };
    recvx_system_trace_enable(startup_flow);
    if (startup_flow && !room_states.has_load() && !state.keyboard.skip_intro &&
        ((!smoke && !skip_movie && !startup_cards(window,disc,backend.renderer)) ||
         !run_startup_media_boundary(window,disc,backend.renderer,smoke,skip_movie,
                                     movie_override,movie_audio_override,nullptr)))
    {
        recvx_title_set_required_notice(nullptr, nullptr);
        recvx_title_state_close();
        return 1;
    }
    LARGE_INTEGER frequency = {}, last = {}, now = {};
    bool ok = true;
    unsigned ticks = 0, draws = 0, resizes = 0, mode6_ticks = 0, menu_ticks = 0, new_game_ticks = 0;
#ifndef RECVX_DISTRIBUTION
    int previous = -1;
#endif
    unsigned read_ticks = 0;
    bool restored = false;
#ifndef RECVX_DISTRIBUTION
    bool title_suspended = false;
#endif
    bool host_quit = false, return_title = false, state_handoff = false, typewriter_load=false;
    // A fresh Title clears SYS. Carry only the next disc/record across sessions.
    unsigned next_demo=0;
    auto finish_session = [&]() {
        const bool replay_pv=result==1 && recvx_monitor_title_handoff_ready() && sys->tk_flg==0x300004u;
        return_title=false;
        if (!restart_title()) return false;
        if (result==1) {
            fprintf(stderr,"Title PDM return: next=%u pv=%u\n",next_demo+4u,unsigned(replay_pv));
        }
        return !replay_pv || run_startup_media_boundary(window,disc,backend.renderer,smoke,skip_movie,
            movie_override,movie_audio_override,nullptr);
    };
    for (;;) {
    SetWindowTextW(window, recvx_native_window_title());
    // Loading and returning to Title reuse this HWND and its current placement.
    if (!IsWindowVisible(window)) ShowWindow(window, SW_SHOWNA);
    ok = QueryPerformanceFrequency(&frequency) && QueryPerformanceCounter(&last);
    ticks = draws = resizes = mode6_ticks = menu_ticks = new_game_ticks = 0;
    state_handoff=false;
    recvx_monitor_set_outfits(0);
    state.icons.set(window,RECVX_ICON_VERONICA);
    recvx_input_release_triggers();
    const MercMenu::Restart replay=merc_next;
    merc_next={};
    if (room_states.has_load()) {
        startup_flow=true;
        if (!room_states.fade_to_black(backend.renderer, startup_load, host_quit)) {ok=false;break;}
        if (host_quit) break;
        // --load-state already owns a fresh, mounted Title with all callbacks
        // bound. Interactive handoffs must retire the live session first.
        if (!startup_load && !restart_title()) {ok=false;break;}
        if (!room_states.apply_load()) {
            // 只有写入 SYS 之前的拒绝才会到这里。请求已消费，不重放旧会话。
            if(recvx_fault_decide(RECVX_FAULT_STATE_APPLY,0)!=RECVX_FAULT_RETURN_TITLE ||
               !restart_title()) {ok=false;break;}
            startup_load=false;
            typewriter_load=false;
            return_title=false;
            room_states.rejected_load();
            continue;
        }
        startup_load=false;
        clear_console_input(state);
        result=3;
    } else if(typewriter_load) {
        typewriter_load=false;
        clear_console_input(state);
        if(!recvx_system_open_typewriter_load())recvx_title_required("Session typewriter Load handoff");
        result=3;
    } else if(replay.action!=MercMenu::After::Title) {
        clear_console_input(state);
        if(!recvx_system_restart_merc())recvx_title_required("merc.restart.firstmovie");
        result=6;
    } else result=0;
#ifndef RECVX_DISTRIBUTION
    previous = -1;
#endif
    restored = false;
#ifndef RECVX_DISTRIBUTION
    title_suspended = false;
#endif
    while (ok && !result && pump())
    {
        gallery.service(window,state,false);
        if (!smoke) {
            const auto decision=host_exit_prompt(window,state,backend.renderer,false);
            if (decision==RecvxExitDecision::Quit) {host_quit=true;break;}
            if (decision==RecvxExitDecision::Cancel) QueryPerformanceCounter(&last);
        }
        room_states.service();
        if (room_states.has_load()) {state_handoff=true;break;}
#ifndef RECVX_DISTRIBUTION
        if (startup_flow && title_suspended != state.suspended)
        {
            title_suspended = state.suspended;
            fprintf(stderr, "Native Title window: tick=%u suspended=%u size=%ux%u minimized=%u\n",
                    ticks, title_suspended ? 1u : 0u, state.width, state.height, state.minimized);
        }
#endif
        if (state.suspended)
        {
            recvx_title_vibration_stop();
            QueryPerformanceCounter(&last);
            if (smoke && !restored)
            {
                ShowWindow(window, SW_SHOWNOACTIVATE);
                restored = true;
            }
            else
                MsgWaitForMultipleObjectsEx(0, nullptr, 100, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
            continue;
        }
        QueryPerformanceCounter(&now);
        if (!smoke && now.QuadPart - last.QuadPart < frequency.QuadPart / 30)
        {
            MsgWaitForMultipleObjectsEx(0, nullptr, 1, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
            continue;
        }
        last = now;
        if (GetForegroundWindow() != window)
            recvx_title_vibration_stop();
        uint8_t packet[32] = {};
        int connected = 0;
        if (startup_flow && (smoke || auto_new_game))
        {
            // Deterministic smoke path: Start at Press Start, then confirm
            // the first New Game entry. Physical input remains unchanged.
            memset(packet, 255, sizeof(packet));
            packet[4] = packet[5] = packet[6] = packet[7] = 128;
            connected = 1;
            if (AdvWork.Mode == 6)
            {
                ++mode6_ticks;
                if (mode6_ticks == 3)
                    packet[2] = 247;
            }
            else if (AdvWork.Mode == 9)
            {
                ++menu_ticks;
                // Mounted cards put Load first. Both automatic New Game
                // paths must navigate through source input rather than
                // confirming a different command in that entry path.
                if (menu_ticks == 2 && AdvWork.Cursor[0] == 0)
                    packet[2] = 191;
                if (menu_ticks == 8)
                    packet[2] = 247;
            }
            else if (AdvWork.Mode == 12 && (++new_game_ticks == 8 || new_game_ticks == 16))
                packet[2] = 247;
        }
        bool title_keys[256]={};
        for (unsigned key=0; key<256; ++key)
            title_keys[key]=!state.key_blocked[key] && (state.key_down[key] || state.key_pressed[key]);
        if (!(smoke || auto_new_game) && !sample_window_input(state, GetForegroundWindow() == window,
                                               title_keys, packet, connected,false,AdvWork.Mode==5 || AdvWork.Mode==6))
        {
            ok = false;
            break;
        }
        consume_game_key_edges(state);
        RecvxTitleFrame frame;
        recvx::TitlePlan plan;
        if(!sync_scene_size()){ok=false;break;}
        recvx_title_media_plate([](const void *owner,size_t *size)->const unsigned char * {
            const auto &host=*static_cast<const Backend *>(owner);
            const auto &plate=host.title_presenter;
            if(plate.artwork(host.renderer)!=RecvxNativeTitlePresenter::Artwork::JP)return nullptr;
            *size=plate.japanese_voice.size();
            return plate.japanese_voice.data();
        },&backend);
        const int scan_mode=AdvWork.Mode;
        const auto &title_plate=backend.title_presenter;
        MenuPointer pointer;
        if(smoke || auto_new_game || title_plate.target_mode!=scan_mode) {
            state.menu_mouse={};state.wheel_remainder=0;
        } else pointer=take_menu_pointer(window,state,backend.renderer,state.menu_mouse.take(true));
        constexpr bool panel_active=false;
        int row=-1;
        float distance=1000;
        if(pointer.moved && !panel_active)for(const auto &target:title_plate.targets) {
            if(pointer.x<target.left || pointer.x>=target.right ||
               pointer.y<target.top || pointer.y>=target.bottom)continue;
            const float dy=std::abs(pointer.y-(target.top+target.bottom)*0.5f);
            if(dy>=distance)continue;
            using T=RecvxUiText;
            const T id=target.id;
            int index=-1;
            if(scan_mode==6 && id==T::PressStart)index=0;
            if(scan_mode==9)index=id==T::LoadGame?0:id==T::NewGame?1:id==T::ExtraGame?2:
                id==T::Options?3:id==T::ExitGame?4:-1;
            if(scan_mode==12 && recvx_title_style_active())index=id==T::Classic?0:id==T::Modern?1:-1;
            else if(scan_mode==12)index=id==T::Normal?0:id==T::Easy?1:id==T::VeryEasy?2:id==T::Hard?3:-1;
            if(scan_mode==15)index=id==T::Battle?0:id==T::Mercenaries?1:-1;
            if(index>=0) {distance=dy;row=index;}
        }
        recvx_title_style_default(state.keyboard.shoulder_view);
        recvx_title_pointer(row,pointer.click);
        ok = recvx_title_state_tick(&frame, packet, connected, &result) != 0;
        // The fresh Title has just published its own black-to-background
        // request. Keep its original fade task as the sole title animator.
        if(ok && merc_return && scan_mode==3 && AdvWork.Mode==4 && AdvWork.FadeType==2) {
            AdvWork.FadeSpeed=recvx_merc_title_fade_speed();
            merc_return=false;
        }
        recvx_title_media_plate(nullptr,nullptr);
        if(ok && recvx_title_quit_requested()){host_quit=true;break;}
        backend.title_presenter.play_style=recvx_title_style_active()?recvx_title_style_modern():-1;
        ++ticks;
#ifndef RECVX_DISTRIBUTION
        if (previous != AdvWork.Mode)
        {
            printf("Title tick=%u mode=%d result=%d\n", ticks, AdvWork.Mode, result);
            previous = AdvWork.Mode;
        }
#endif
        // Smoke executes the entire unaccelerated state sequence, but only
        // presents selected frames. Simulation calls never depend on Present.
        if (ok && (!smoke || ticks % 16 == 0 || ticks == 53 || result))
        {
            bool occluded = false;
#ifndef RECVX_DISTRIBUTION
            if (startup_flow)
                fprintf(stderr, "Native Title submit: tick=%u mode=%d phase=draw-enter\n", ticks, AdvWork.Mode);
#endif
            ok = backend.renderer.display_adjust(state.keyboard.display_offset_x,state.keyboard.display_offset_y) &&
                recvx_native_title_present(backend.renderer, frame, plan,backend.title_presenter);
            backend.title_presenter.target_mode=scan_mode;
#ifndef RECVX_DISTRIBUTION
            if (startup_flow)
                fprintf(stderr, "Native Title submit: tick=%u mode=%d phase=draw-return ok=%u\n",
                        ticks, AdvWork.Mode, ok ? 1u : 0u);
#endif
            if (ok)
            {
#ifndef RECVX_DISTRIBUTION
                if (startup_flow)
                    fprintf(stderr, "Native Title submit: tick=%u mode=%d phase=present-enter\n", ticks, AdvWork.Mode);
#endif
                ok = backend.renderer.present(occluded);
#ifndef RECVX_DISTRIBUTION
                if (startup_flow)
                    fprintf(stderr, "Native Title submit: tick=%u mode=%d phase=present-return ok=%u occluded=%u\n",
                            ticks, AdvWork.Mode, ok ? 1u : 0u, occluded ? 1u : 0u);
#endif
            }
            ++draws;
        }
        if (smoke)
        {
            if (ticks == 60 || ticks == 120)
            {
                ok = ok && resize_client(window, ticks == 60 ? 800 : 640, ticks == 60 ? 600 : 480);
                ++resizes;
            }
            if (ticks == 90)
                ShowWindow(window, SW_MINIMIZE);
            if (ticks > 1100)
            {
                ok = false;
                break;
            }
        }
        /* bhSysCallFirstmovie has already transitioned the source task mask
         * when it returns 1. Do not call the isolated Title dispatcher again
         * before Opening consumes that result. */
        if (startup_flow && !smoke && result == 1)
            break;
    }
    read_ticks = recvx_title_state_read_ticks();
    if (state_handoff)continue;
    if (host_quit) break;
    if (ok && result == 4) {
        /* Firstmovie has already selected task16. Keep the source Options
         * owner and real task20/21 services in this session, then resume
         * Title with FromTitle=2; reopening would lose its authored return. */
        if (!recvx_monitor_options_title_begin())
            recvx_title_required(recvx_monitor_failure());
        TitleOptions title_options(window,state,backend.renderer,gallery);
        unsigned options_ticks=0;
        QueryPerformanceCounter(&last);
        while (ok && (recvx_system_tasks() & 0x10000u)) {
            if (!pump()) {host_quit=true;break;}
            title_options.music_focus(false);
            if (!smoke) {
                const auto decision=host_exit_prompt(window,state,backend.renderer,false);
                if (decision==RecvxExitDecision::Quit) {host_quit=true;break;}
                if (decision==RecvxExitDecision::Cancel) QueryPerformanceCounter(&last);
            }
            room_states.service();
            if (room_states.has_load()) {state_handoff=true;break;}
            if (state.suspended) {
                recvx_title_vibration_stop();QueryPerformanceCounter(&last);
                MsgWaitForMultipleObjectsEx(0,nullptr,100,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
                continue;
            }
            QueryPerformanceCounter(&now);
            if (now.QuadPart-last.QuadPart<frequency.QuadPart/30) {
                MsgWaitForMultipleObjectsEx(0,nullptr,1,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
                continue;
            }
            last=now;
            const bool focused=GetForegroundWindow()==window;
            if (!focused)recvx_title_vibration_stop();
            uint8_t packet[32]={};int connected=0;bool keys[256]={};
            for (unsigned key=0;key<256;++key)
                keys[key]=!state.key_blocked[key] && (state.key_down[key] || state.key_pressed[key]);
            if (!sample_window_input(state,focused,keys,packet,connected)) {ok=false;break;}
            consume_game_key_edges(state);
            if (!recvx_system_sound_healthy() || !recvx_title_media_healthy())
                recvx_title_required("Options title audio device failure");
            recvx_title_state_service_files();
            title_options.tick();
            ok=recvx_pad_tick(packet,connected)!=0;
            const RecvxOptionsFrame *frame=nullptr;RecvxOptionsFrame empty={};
            recvx_monitor_options_frame(&frame);
            bool occluded=false;
            ok=ok && sync_scene_size() && backend.renderer.display_adjust(state.keyboard.display_offset_x,state.keyboard.display_offset_y) &&
                render_options(backend.renderer,frame ? *frame : empty,&title_options) &&
                backend.renderer.present(occluded);
            ++options_ticks;
        }
        if(!title_options.release(backend.renderer)) {ok=false;break;}
        if (state_handoff)continue;
        if (!ok || host_quit)break;
        if (recvx_system_tasks()!=0x300008u || sys->ts_flg)
            recvx_title_required("Options title return task owner malformed");
        fprintf(stderr,"Native title Options returned: boundary=options.title-handoff ticks=%u "
            "tasks=0x%08x from_title=%d session=retained\n",options_ticks,recvx_system_tasks(),AdvWork.FromTitle);
        continue;
    }
    if (!startup_flow)
        break;
    const bool demo_play=!smoke && result==1;
    const bool merc_session=recvx_monitor_merc_session()!=0;
    if(ok && merc_session && result!=6)recvx_title_required("merc.entry.title-result");
    MercMenu arena_menu;
    MercMusic arena_music;
    bool arena_result=false;
    auto finish_game=[&]() {
        if(arena_result && !MercMenu::fade_game(window,state,backend.renderer,arena_music)) {
            host_quit=true;
            return true;
        }
        arena_music.stop();
        if(!finish_session())return false;
        if(arena_result) {
            // Only the by-value snapshot survives room and sound retirement.
            state.extra_session=true;
            const auto action=arena_menu.show(window,state,backend.renderer,backend.message_fonts,disc,gallery,true);
            state.extra_session=false;
            host_quit=action==RecvxExitDecision::Quit;
            if(!host_quit)merc_next=arena_menu.restart;
        }
        merc_return=merc_session && !smoke && !host_quit && merc_next.action==MercMenu::After::Title;
        return true;
    };
    if(ok && (result==2 || result==6)) {
        release_shoulder_mouse(state);
        state.extra_session=result==6;
        state.before_extra_shoulder=state.keyboard.shoulder_view;
        if(merc_session && !smoke) {
            using After=MercMenu::After;
            if(replay.action!=After::Title) {
                arena_menu.fighter=replay.fighter;
                arena_menu.view=replay.view;
                arena_menu.map=replay.map;
            }
            if(replay.action==After::Retry || replay.action==After::Shuffle) {
                const RecvxMercSeat seat{MercMenu::fighters[replay.fighter].id,static_cast<RecvxMercView>(replay.view)};
                const auto map=MercMenu::maps[replay.map];
                if(!(replay.action==After::Retry?recvx_monitor_merc_replay(map,seat,replay.seed):
                     recvx_monitor_merc_select(map,seat)))recvx_title_required("merc.restart.selection");
            } else {
                const auto action=arena_menu.show(window,state,backend.renderer,backend.message_fonts,disc,gallery,false);
                if(action==RecvxExitDecision::Quit) {host_quit=true;break;}
                if(action!=RecvxExitDecision::None) {
                    ok=finish_game();
                    if(!ok)break;
                    continue;
                }
            }
            arena_menu.records.observe(state.keyboard);
            arena_music.prepare();
        }
        state.keyboard.shoulder_view=merc_session?recvx_monitor_merc_view()==RECVX_MERC_MODERN:
            result==2 && recvx_title_style_modern()!=0;
        state.console.synchronize(state.keyboard);
        recvx_monitor_set_shoulder_view(state.keyboard.shoulder_view);
    }
    state.quick.clear();state.status_fade.clear();
    state.run.begin((smoke || merc_session)?0:result,state.keyboard,state.overlay);
    state.wardrobe_request=0;
    if (ok && startup_flow && (demo_play || result == 6 || result == 2 || result == 3))
    {
        if (result == 6) {
            if (sys->gm_mode!=(merc_session?0:3) || sys->tk_flg!=0x300010u || (sys->ss_flg&0x200u))
                recvx_title_required("Extra Game title handoff");
            if(!merc_session || smoke)recvx_monitor_set_player_appearance(merc_session?
                RECVX_PLAYER_APPEARANCE_CLAIRE:RECVX_PLAYER_APPEARANCE_ORIGINAL);
        }
        if (demo_play) {
            if ((sys->ss_flg & 0x400200u)!=0x400200u || sys->tk_flg!=0x300010u)
                recvx_title_required("Title PDM Firstmovie handoff");
            sys->ss_flg=(sys->ss_flg & ~1u) | (next_demo/3u);
            sys->pdm_no=int(next_demo%3u);
            // Recorded movement and combat depend on the original actor and damage rules.
            state.playing_title_demo=true;
            recvx_monitor_set_player_appearance(RECVX_PLAYER_APPEARANCE_ORIGINAL);
            recvx_monitor_set_door_skip_always(0);
            recvx_actor_set_handgun_kills(0,0u);
            recvx_actor_set_random_headshots(0);
            recvx_actor_set_player_tests(0,0,0,0);
            recvx_monitor_set_shoulder_view(0);
            fprintf(stderr,"Title timeout: SYSTEM.AFS entry=%u selector=%u pdm_no=%d\n",
                next_demo+4u,next_demo/3u,sys->pdm_no);
            next_demo=(next_demo+1u)%6u;
        }
        if (demo_play || result == 6 || result == 2)
        {
            /* New Game and PDM hand control to Opening while retaining the shared
             * source arena and ADXF session. Title dispatch is already
             * inactive; the final teardown owns this session after Opening. */
            fprintf(stderr, "Title state handed off to Opening: shared arena retained\n");
        }
        else
            fprintf(stderr, "Title state handed off to native Load: shared arena retained\n");
#ifdef RECVX_MOVIE_DECODER
        recvx_movie_runtime_bind_present([](void *context,const unsigned char *rgba,size_t bytes,
                                            int64_t pts,uint64_t samples) -> int
        {
            auto &b=*static_cast<Backend *>(context);
            std::string error;
            unsigned width=0,height=0;
            if (recvx_movie_runtime_dimensions(&width,&height) ||
                !recvx::draw_movie_frame(b.renderer,rgba,bytes,width,height,error,nullptr,0,
                    recvx_movie_runtime_hd()!=0,recvx_movie_runtime_aspect())) {
                fprintf(stderr,"Movie draw failed: %s\n",error.c_str()); return -1;
            }
            bool occluded=false;
            if(!recvx_game_subtitle_draw(b.renderer,b.message_fonts.text,
                  recvx_monitor_event_runtime(),true,samples))return -1;
            if (!b.renderer.present(occluded)) return -1;
#ifndef RECVX_DISTRIBUTION
            fprintf(stderr,"Native movie present: pts=%lld audio_samples=%llu occluded=%u source=%ux%u hd=%u display_aspect=%.6f\n",
                static_cast<long long>(pts),static_cast<unsigned long long>(samples),unsigned(occluded),width,height,
                unsigned(recvx_movie_runtime_hd()),double(recvx_movie_runtime_aspect()));
#else
            (void)pts;
#endif
            return occluded ? 0 : 1;
        }, &backend);
#endif
        // Preserve the original caller's live state. The independent movie/room
        // preview is never substituted for game initialization after New Game.
        // Both paths wait for the real Monitor/Game handoff. File, sound
        // and opening work can span many scans before the first usable frame.
        const unsigned frame_budget = 600u;
        unsigned continuation_frames = 0;
        unsigned room_frames = 0;
#ifndef RECVX_DISTRIBUTION
        bool input_owner_observed = false, previous_input_focus = false;
#endif
        bool load_retry_available = !smoke && result==3;
        bool load_cancelled = false;
#ifndef RECVX_DISTRIBUTION
        unsigned previous_keyboard_actions = 0;
        unsigned previous_run_sample=0,previous_input_context=0;
#endif
        recvx::story_cast::Session story_cast;
        wardrobe::StoryJackets story_jackets(!demo_play && result!=6 && !merc_session ?
            &state.keyboard.jackets : nullptr);
        TitleOptions game_options(window,state,backend.renderer,gallery,true);
        // Only the host clock and presentation change during linear scenes.
        // Retain every original scan, draw, voice clock and teardown.
        struct ScenePlayback {
            WindowState &host;
            ULONGLONG since=0;
            void update(bool active) {
                const auto scene_time=GetTickCount64();
                if(!active)since=0;
                else if(!since)since=scene_time;
                // Fail visible if a script waits on an unknown input owner.
                const bool cover=active && scene_time-since<8000;
                if(cover!=host.skipping_scene && recvx_pcm_scene_mute(cover))
                    recvx_title_required("cinematic PCM gain");
                host.skipping_scene=cover;
            }
            ~ScenePlayback() {
                recvx_monitor_auto_skip(0);
                recvx_monitor_terminal_clear();
                update(false);
            }
        } playback{state};
        bool vote_resumed=false;
        auto consume_session=[&]() {
            vote_resumed=false;
            uint64_t preview=0;
            if(merc_session && !smoke && recvx_monitor_merc_preview(&preview)) {
                arena_music.suspend(true);
                gallery.suspend(true);
                const auto choice=MercMenu::extraction(window,state,backend.renderer,preview);
                if(choice==RecvxExitDecision::Quit) {host_quit=true;return true;}
                if(choice==RecvxExitDecision::Title) {return_title=true;return true;}
                recvx_monitor_merc_vote(choice==RecvxExitDecision::None);
                arena_music.suspend(false);
                vote_resumed=choice==RecvxExitDecision::Cancel;
            }
            // Both schedulers arrive here after the full source scan. Copy
            // the final score before the regular title restart retires it.
            if(recvx_monitor_merc_finished()) {
                arena_result=!smoke && recvx_monitor_merc_snapshot(&arena_menu.result)!=0;
                clear_console_input(state);
                return_title=true;
                return true;
            }
            if(arena_music.ready()) {
                RecvxMercHud live{};
                if(recvx_monitor_merc_snapshot(&live) && live.player.visible)arena_music.start(gallery.audible());
            }
            using Action=TitleOptions::Session;
            int slot=0;
            const auto action=game_options.take_session(slot);
            if(action==Action::Resume)return false;
            // Saving, a refused request or an in-session teleport keeps the
            // same player. Successful loads clear input at the actual handoff.
            if(action==Action::Title || action==Action::Quit)clear_console_input(state);
            if(action==Action::Inventory) {
                game_options.queue_inventory();
                return false;
            }
            if(action==Action::Travel) {
                const bool can_submit=!smoke && !demo_play && !room_states.rebuilding() &&
                    !room_states.has_load() && !recvx_monitor_ranking_frame(nullptr);
                if(game_options.submit_travel(can_submit)!=0)
                    state.overlay.put("travel",recvx_host_localized(L"Room travel unavailable",
                        L"当前无法穿越房间",L"現在は移動できません"),1,3.0);
                return false;
            }
            if(action==Action::Quit) {host_quit=true;return true;}
            if(action==Action::Title) {return_title=true;return true;}
            if(state.extra_session || demo_play || sys->gm_mode==3)return false;
            if(action==Action::Typewriter) {
                typewriter_load=return_title=true;
                return true;
            }
            if(state.keyboard.modern_saves) {
                if(action==Action::History) {
                    room_states.request_history();
                    return false;
                }
                // The regular scan certifies the room before the next service pass.
                RecvxStateCommand command;
                command.kind=RecvxStateCommand::Kind::Save;
                command.slot=slot;
                room_states.request(command);
            }
            return false;
        };
        auto service_travel=[&]() {
            if(smoke || demo_play || room_states.rebuilding() || room_states.has_load() ||
               recvx_monitor_ranking_frame(nullptr))return;
            const int progress=recvx_monitor_teleport_service();
            if(progress<0 || progress==3) {
                const wchar_t *notice=progress==3?
                    (sys->gm_mode==3?
                        recvx_host_localized(L"Practice room loaded",L"已进入练习房间",L"練習用の部屋に移動しました"):
                        recvx_host_localized(L"Arrived at destination",L"已到达目标房间",L"移動先の部屋に到着しました")):
                    recvx_monitor_teleport_state()==6?
                    recvx_host_localized(L"Room transition timed out",L"房间切换超时",L"部屋の切り替えがタイムアウトしました"):
                    recvx_host_localized(L"Travel cancelled. Check control and entry.",
                        L"穿越已取消，请检查操控状态和入口",L"移動を中止しました。操作状態と入口をご確認ください");
                state.overlay.put("travel",notice,1,3.0);
                if(goto_fired && !goto_reported) {
                    goto_reported=true;
                    fprintf(stderr,"Native --goto %s: target=%d/%d/%d\n",
                        progress==3?"attached":"stopped",goto_stage,goto_room,goto_case);
                }
            }
        };
        auto advance_game=[&]() {
            // Publish the entire cast before the scan can capture a model or
            // any linked object. Frozen packets keep their own texture leases.
            if (!demo_play && result != 6 && !merc_session && !state.console.open() &&
                !story_cast.apply(backend.renderer, state.keyboard.npc_appearance)) {
                state.console.reject_story_cast(state.keyboard, story_cast.installed());
                state.overlay.put("npc-appearance",recvx_host_localized(L"Cannot switch now. Previous look retained.",
                    L"切换失败，已保留原外观。",L"外見を変更できませんでした。"),1,2.5);
            }
            const bool interactive_scan=!smoke && !demo_play && !state.playing_title_demo && !room_states.rebuilding() &&
                !room_states.has_load() && !state.suspended && !state.console.open() &&
                !game_options.visible() && GetForegroundWindow()==window;
            if(!interactive_scan || !state.keyboard.quick_weapons || !state.keyboard.shoulder_view)
                state.quick.hide();
            // The previous scan retired ADV. Recheck the live bag after Pad
            // sampling and before Game or a shortcut can consume its items.
            game_options.service_inventory(interactive_scan && !room_states.busy() &&
                !recvx_monitor_options_active() && !recvx_monitor_door_active());
            const bool switched=state.quick.apply();
            if(!interactive_scan || switched)state.controls.fire={};
            if(switched)state.run.mark(RecvxRunQuick);
            if(merc_session && !smoke)arena_menu.records.observe(state.keyboard,switched);
            if(!smoke && !demo_play && !room_states.rebuilding())state.run.inspect(state.keyboard);
            if(!interactive_scan || !state.keyboard.enabled || !state.keyboard.terminal_keyboard)
                recvx_monitor_terminal_clear();
            recvx_monitor_auto_skip(interactive_scan && state.keyboard.auto_skip_cutscenes);
            if(smoke || demo_play || room_states.rebuilding()) {
                state.menu_mouse={};state.wheel_remainder=0;
                recvx_system_continue();
            } else {
                game_options.tick();
                if(!recvx_monitor_options_active())state.history.opening=false;
            }
            if(!smoke && !demo_play && !merc_session && !room_states.rebuilding() && !room_states.has_load())
                state.run.tick(state.keyboard,state.overlay);
            playback.update(!game_options.visible() && recvx_monitor_skipping_scene()!=0);
            recvx_monitor_auto_skip(0);
        };
        fprintf(stderr, "Native continuation input: source=%s title_auto_new_game=%u\n",
                smoke ? "smoke-neutral" : "host-keyboard-xinput", auto_new_game ? 1u : 0u);
        auto gameplay_prompt = [&](bool gameplay) {
            game_options.music_focus(gameplay);
            if(merc_session) {
                RecvxExitPrompt reset;
                arena_music.gallery_mute(gallery.audible());
                arena_music.suspend(state.suspended || GetForegroundWindow()!=window || state.console.open() ||
                    game_options.visible() || recvx_monitor_options_active() ||
                    reset.step(state.keyboard,state.key_pressed,gameplay)==RecvxExitDecision::Open);
            }
            const unsigned requested=state.wardrobe_request;
            state.wardrobe_request=0;
            if(!smoke && !demo_play && !state.extra_session && !room_states.rebuilding() &&
               !room_states.has_load() && !state.console.open() && recvx_monitor_take_midpoint_prompt()) {
                gallery.suspend(true);
                return host_wardrobe_prompt(window,state,backend.renderer,wardrobe::Midpoint);
            }
            if(requested && gameplay && !demo_play && !room_states.rebuilding() &&
                GetForegroundWindow()==window && !state.suspended && wardrobe_target(state)==requested) {
                gallery.suspend(true);
                return host_wardrobe_prompt(window,state,backend.renderer,requested);
            }
            return host_exit_prompt(window,state,backend.renderer,gameplay);
        };
        auto sample_continuation_input = [&]() {
            state.controls.run_held=state.controls.run_pressed=false;
            recvx_monitor_weapon_input(0,0,0,0,0,0);
            if(!smoke && !demo_play && !room_states.rebuilding())state.icons.update(window);
            if(state.extra_session) {
                const bool modern=merc_session?recvx_monitor_merc_view()==RECVX_MERC_MODERN:
                    recvx_monitor_battle_view()==RECVX_BATTLE_MODERN;
                if(state.keyboard.shoulder_view!=modern) {
                    release_shoulder_mouse(state);
                    state.keyboard.shoulder_view=modern;
                    state.console.synchronize(state.keyboard);
                    recvx_monitor_set_shoulder_view(modern);
                }
            }
            uint8_t packet[32]; int connected=1;
            // Auto New Game owns only the Title sequence. Resume physical input
            // through the original Pad task as soon as that sequence returns.
            if (smoke) {
                memset(packet,255,sizeof(packet));
                packet[4]=packet[5]=packet[6]=packet[7]=128;
            } else if (room_states.rebuilding()) {
                // Neutral buttons, axes and pressure for the previous Pad
                // snapshot consumed by the first Game scan.
                recvx_xinput_packet(XINPUT_GAMEPAD{},packet);
            } else {
                bool keys[256] = {};
                for (unsigned i = 0; i < 256; ++i)
                    /* Use the same window-message owner as Title. The edge
                     * latch retains a short tap between 30 Hz samples; a global
                     * async high bit must not reassert a released or unfocused key. */
                    keys[i] = native_host_action(state, i) == native_host_count && !state.key_blocked[i] &&
                              (state.key_down[i] || state.key_pressed[i]);
                const bool focused = IsWindow(window) && GetForegroundWindow() == window && !state.suspended;
                const bool shoulder=state.keyboard.shoulder_view && !demo_play;
                const bool map_active=!demo_play && recvx_monitor_map_frame() && !recvx_monitor_options_active();
                state.controls.keyboard_actions=0;
                const auto *lamp_view=shoulder && focused && !state.console.open() && !map_active ?
                    recvx_monitor_draw_view_context() : nullptr;
                const bool lamp_active=lamp_view && lamp_view->shoulder_view && lamp_view->shoulder_hud &&
                    lamp_view->shoulder_hp>0 && !lamp_view->event_camera_active &&
                    !recvx_monitor_inventory_ui_active() && !recvx_monitor_options_active() &&
                    !recvx_monitor_door_active() && !recvx_monitor_pointer_modal() &&
                    !recvx_monitor_typewriter_menu() && !recvx_monitor_ranking_frame(nullptr)
#ifdef RECVX_MOVIE_DECODER
                    && !recvx_movie_runtime_active(nullptr)
#endif
                    ;
                bool lamp_button=false;
                int zoom_pressure=0;
                if (!sample_window_input(state,
                        focused,
                        keys,packet,connected,shoulder,demo_play,map_active?&zoom_pressure:nullptr,
                        &lamp_button,lamp_active,nullptr,!demo_play)) return false;
                if(state.wardrobe_request) {
                    state.controls.run_held=state.controls.run_pressed=false;
                    recvx_xinput_packet(XINPUT_GAMEPAD{},packet);
                    state.controls.keyboard_actions=0;
                    lamp_button=false;
                }
                if(lamp_active && lamp_button) {
                    auto &lamp=state.flashlight;
                    lamp.enabled=!lamp.enabled;
                    lamp.manual_generation=lamp_view->generation;
                    lamp.votes=0;lamp.sampled=false;
                    flashlight_click(lamp);
                }
                if(map_active)recvx_monitor_map_pressure(zoom_pressure);
#ifndef RECVX_DISTRIBUTION
                const unsigned keyboard_actions=state.controls.keyboard_actions;
                const auto &controls=state.controls;
                const unsigned profile=shoulder?1u:0u;
                const unsigned run=unsigned(RecvxControl::Run);
                bool used=false;
                for(unsigned key:state.keyboard.controls[profile][run])
                    if(key && key<256 && controls.run_used_key[key])used=true;
                for(unsigned code:state.keyboard.controls[profile+2][run])
                    if(code && code<=148 && controls.run_used_pad[code])used=true;
                const unsigned sample=unsigned(controls.run_held) | (unsigned(controls.run_pressed)<<1) |
                    (unsigned(used)<<2);
                if (!input_owner_observed || previous_input_focus != focused ||
                    previous_keyboard_actions != keyboard_actions || previous_run_sample!=sample ||
                    previous_input_context!=controls.context) {
                    fprintf(stderr, "Native continuation input owner: focused=%u keyboard_actions=0x%04x connected=%d "
                        "source=window-message-keyboard-controller context=%u run_held=%u run_pressed=%u "
                        "run_used=%u generation=%llu\n",focused ? 1u : 0u,keyboard_actions,connected,
                        controls.context,unsigned(controls.run_held),unsigned(controls.run_pressed),
                        unsigned(used),static_cast<unsigned long long>(recvx_monitor_room_generation()));
                    previous_run_sample=sample;
                    previous_input_context=controls.context;
                    input_owner_observed = true;
                    previous_input_focus = focused;
                    previous_keyboard_actions = keyboard_actions;
                }
#endif
                consume_game_key_edges(state);
            }
            if (demo_play && connected) {
                // Only the mapped demo exit may project Start. Keep the soft reset
                // chord and auxiliary pressure/axes out of the recorded session.
                XINPUT_GAMEPAD interrupt_pad{};
                if (!(packet[2] & 8u)) interrupt_pad.wButtons=XINPUT_GAMEPAD_START;
                recvx_xinput_packet(interrupt_pad,packet);
            }
            // Raw shoulder motion stays separate from modal pointer edges.
            // Never convert a menu click into gameplay or movie input.
            auto &mouse=state.shoulder_mouse;
            const auto *view=state.keyboard.shoulder_view && !smoke && !demo_play &&
                !room_states.rebuilding() && !state.console.open() && !state.suspended &&
                GetForegroundWindow()==window ? recvx_monitor_draw_view_context() : nullptr;
            if (!view || (!view->shoulder_hud && !recvx_monitor_scope_active()) || recvx_monitor_inventory_room_hidden() ||
                recvx_monitor_options_active() || recvx_monitor_door_active() || recvx_monitor_typewriter_menu() ||
                recvx_monitor_map_frame() || recvx_monitor_pointer_modal() || recvx_monitor_message_input()
#ifdef RECVX_MOVIE_DECODER
                || recvx_movie_runtime_active(nullptr)
#endif
                ) release_shoulder_mouse(state);
            else {
                if(view->shoulder_hud)shoulder_heartbeat(state,view);
                else state.danger_heartbeat.reset();
                if(state.keyboard.enabled && (mouse.dx!=0.0f || mouse.dy!=0.0f)) {
                    recvx_input_menu_keyboard();
                    if(!state.quick.editing() && !recvx_monitor_quick_busy() && !state.playing_title_demo &&
                       !state.exit_modal && !recvx_monitor_cinematic_input())
                        state.status_fade.show(GetTickCount64(),true);
                }
                if(mouse.dx!=0.0f || mouse.dy!=0.0f || state.controls.aiming)track_shoulder_mouse(window,state);
            }
            const float speed=state.keyboard.enabled?float(state.keyboard.mouse_sensitivity)*0.01f:0.0f;
            if(state.quick.editing() || recvx_monitor_quick_busy())mouse={};
            recvx_monitor_shoulder_mouse(mouse.dx*(state.keyboard.mouse_invert_x ? -speed : speed),
                                         mouse.dy*(state.keyboard.mouse_invert_y ? -speed : speed));
            const bool reset_run=smoke || demo_play || state.suspended || state.console.open() ||
                room_states.rebuilding() || recvx_monitor_door_active() || recvx_monitor_map_frame() ||
                recvx_monitor_typewriter_menu() ||
                GetForegroundWindow()!=window || recvx_monitor_options_active() ||
                recvx_monitor_inventory_room_hidden() || recvx_monitor_pointer_modal() || !connected;
            // The monitor additionally checks the installed weapon and
            // ordinary shoulder control before enabling resistance.
            const bool armed=view && !reset_run && !state.quick.editing() &&
                !recvx_monitor_quick_busy() && state.keyboard.adaptive_triggers &&
                !view->event_camera_active && !recvx_monitor_ranking_frame(nullptr)
#ifdef RECVX_MOVIE_DECODER
                && !recvx_movie_runtime_active(nullptr)
#endif
                ;
            const auto trigger_mask=[&](RecvxControl action) {
                unsigned result=0;
                for(unsigned code:state.keyboard.controls[3][unsigned(action)]) {
                    if(code==7 || code==139)result|=1;
                    if(code==8 || code==141)result|=2;
                }
                return result;
            };
            recvx_input_trigger_weapon(trigger_mask(RecvxControl::Aim),trigger_mask(RecvxControl::Fire),
                armed ? recvx_monitor_trigger_weapon() : 0u,armed && (view->game_flags&0x10000000u));
            recvx_monitor_run_mode(reset_run?-1:int(state.keyboard.shoulder_view?
                state.keyboard.modern_run_toggle:state.keyboard.classic_run_toggle),
                state.keyboard.shoulder_view?state.keyboard.modern_default_run:state.keyboard.classic_default_run,
                state.keyboard.classic_3d_run_toggle,state.keyboard.classic_3d_default_run,
                state.controls.run_held,state.controls.run_pressed);
            mouse.dx=mouse.dy=0;
            // Source Pad task consumes the previous snapshot, as in Title.
            state.history.shortcut=false;
            return recvx_pad_tick(packet,connected)!=0;
        };
        LARGE_INTEGER continuation_last={};
        QueryPerformanceCounter(&continuation_last);
#ifndef RECVX_DISTRIBUTION
        LARGE_INTEGER continuation_actual_last = continuation_last;
#endif
        for (unsigned frame = 0; continuation_frames < frame_budget; ++frame)
        {
            // This loop owns the game clock after the title/movie handoff, so
            // it must also dispatch WM_KEYDOWN/WM_KEYUP before Pad samples.
            if (!pump()) { ok = false; break; }
            if (!smoke) {
                const auto decision=gameplay_prompt(result==2 || recvx_monitor_room_ready()!=0);
                if (decision==RecvxExitDecision::Quit) {host_quit=true;break;}
                if (decision==RecvxExitDecision::Title) {return_title=true;break;}
                if (decision==RecvxExitDecision::Cancel) {
                    QueryPerformanceCounter(&continuation_last);
#ifndef RECVX_DISTRIBUTION
                    continuation_actual_last=continuation_last;
#endif
                }
            }
            room_states.service();
            if (room_states.has_load()) {state_handoff=true;break;}
            if (!smoke) {
                // Host scheduling only. Movie time comes from consumed PCM.
                for (;;) {
                    if (!pump()) { ok=false; break; }
#ifdef RECVX_MOVIE_DECODER
                    recvx_movie_runtime_service();
#endif
                    // Presentation can wait for vblank; sample after that wait.
                    LARGE_INTEGER current={}; QueryPerformanceCounter(&current);
                    if (current.QuadPart-continuation_last.QuadPart>=frequency.QuadPart/(state.skipping_scene?240:30)) break;
                    MsgWaitForMultipleObjectsEx(0,nullptr,1,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
                }
                if (!ok) break;
            }
            LARGE_INTEGER continuation_now = {};
            QueryPerformanceCounter(&continuation_now);
#ifndef RECVX_DISTRIBUTION
            const double continuation_interval_ms = 1000.0 *
                (continuation_now.QuadPart - continuation_actual_last.QuadPart) / frequency.QuadPart;
            continuation_actual_last = continuation_now;
#endif
            const LONGLONG continuation_period = frequency.QuadPart / (state.skipping_scene?240:30);
            if (!smoke && continuation_now.QuadPart - continuation_last.QuadPart <
                              2 * continuation_period)
                continuation_last.QuadPart += continuation_period;
            else
                continuation_last = continuation_now;
            recvx_system_frame_log("Startup continuation frame=%u/%u title_result=%d\n", frame + 1,
                    frame_budget, result);
            // Service queued ADXF/FileManager work once per game tick, before
            // tasks observe completion; title ticks no longer own this loop.
            if (!smoke && !demo_play && !room_states.rebuilding() && !room_states.has_load())
                service_player_appearance(state);
            if(!sync_scene_size()){ok=false;break;}
#ifndef RECVX_DISTRIBUTION
            const NativeWorkClock cpu_startup_begin;
#endif
            service_travel();
            recvx_title_state_service_files();
            advance_game();
            if(consume_session())break;
            if(vote_resumed) {
                QueryPerformanceCounter(&continuation_last);
#ifndef RECVX_DISTRIBUTION
                continuation_actual_last=continuation_last;
#endif
            }
            if ((demo_play || result == 6) && recvx_monitor_title_handoff_ready()) {return_title=true;break;}
            if (!smoke)room_states.after_scan();
            if (!sample_continuation_input()) recvx_title_required("continuation input sampling failed");
#ifndef RECVX_DISTRIBUTION
            const NativeWorkClock cpu_startup_end;
            native_slow_work("startup.tick-files-input",cpu_startup_begin,cpu_startup_end,
                recvx_monitor_room_generation(),static_cast<unsigned>(sys->eor_ct));
#endif
            /* Waiting for a human in the modal consumes no startup watchdog
             * budget. Opening still receives its complete attach budget. */
            if (smoke || !recvx_monitor_typewriter_menu()) ++continuation_frames;
            if (result == 3 && sys->tk_flg == 0x300008u) {
                room_states.cancel_load();
                load_cancelled = true;
                break;
            }
#ifndef RECVX_DISTRIBUTION
            const RecvxRoomRuntimeView *continuation_runtime = recvx_monitor_room_runtime();
            if (continuation_runtime && continuation_runtime->event_camera_active) {
                fprintf(stderr, "Native startup cinematic cadence: frame=%u interval_ms=%.3f "
                    "target_hz=30 scheduling=%s logic_calls=1 actors=%u scope=production-clock\n",
                    frame + 1, continuation_interval_ms, smoke ? "unpaced-smoke" : "paced",
                    continuation_runtime->enemy_pool_count);
            }
#endif
#ifdef RECVX_MOVIE_DECODER
            if (recvx_movie_runtime_active(nullptr)) continue;
#endif
            if (recvx_monitor_typewriter_menu()) {
                // Immutable modal placeholder must not reserve another geometry
                // array in the startup caller's stack frame.
                static const RecvxRoomGeometry modal_only = {};
                if (render_attached_room(backend.renderer, window, modal_only,
                        backend.gate_owner, backend.door_presenter, backend.typewriter_presenter,
                        backend.effect_presenter, backend.message_fonts, 1u,
                        room_states.rebuilding() || room_states.has_load() ? nullptr : &load_retry_available)!=RoomFrameSubmitted)
                    recvx_title_required("typewriter production draw failed");
                continue;
            }
            if (!room_states.refresh_blackout(backend.renderer)) {ok=false;break;}
            if (recvx_monitor_room_ready() && !recvx_monitor_room_frame_ready()) {
                // Monitor(task20) can attach after Game(task7) was passed.
                // Wait for the next original scan; drawing here would borrow
                // an unpublished camera/pose/light frame. Never tick Game here.
                continue;
            }
            if (recvx_monitor_room_ready())
            {
                // Startup owns attachment only. Every interactive room,
                // including its opening cinematic, uses the session's shared
                // 30 Hz source clock and independently configured presenter.
                if (!smoke) {
                    fprintf(stderr,"Native room scheduler handoff: startup_ticks=%u stage=%u room=%u source_hz=30 presenter=session\n",
                        continuation_frames,unsigned(sys->stg_no),unsigned(sys->rom_no));
                    break;
                }
                const RecvxRoomGeometry *room = recvx_monitor_room_geometry();
                const RecvxRoomRuntimeView *runtime = recvx_monitor_room_runtime();
                recvx_system_frame_log("Native production frame attempt: frame=%u room=attached "
                        "actor_pose=runtime camera=%s effects=static\n",
                        frame + 1,
                        runtime && runtime->event_camera_active ? "event" : "static");
                const int submitted=room?render_attached_room(backend.renderer, window, *room,
                    backend.gate_owner, backend.door_presenter, backend.typewriter_presenter,
                    backend.effect_presenter, backend.message_fonts):RoomFrameFailed;
                if (submitted==RoomFrameFailed) {
                    fprintf(stderr, "Room draw error: %s\n", backend.renderer.error());
                    recvx_title_required("room CUT draw/readback failed");
                }
                if(submitted==RoomFrameDeferred)continue;
                // A deferred frame never counts as a submitted smoke draw.
                if (++room_frames == 1u) break;
            }
        }
        if (state_handoff)continue;
        if (host_quit) break;
        if (return_title) {
            ok=finish_game();
            if (!ok || host_quit) break;
            continue;
        }
        if (!ok) break;
        if (load_cancelled) {
            if (!recvx_native_typewriter_present(&backend.typewriter_presenter, nullptr, nullptr)) {
                ok = false;
                break;
            }
            recvx_title_state_close();
            if (!recvx_title_state_open(&disc, upload, release, &backend) ||
                !recvx_monitor_bind_door_present(recvx_native_door_present, &backend.door_presenter) ||
                !recvx_monitor_bind_room_model_textures(recvx_native_room_effect_textures, &backend.effect_presenter) ||
                !recvx_native_room_effect_frame_bind(backend.effect_presenter) ||
                !recvx_monitor_bind_model_textures(recvx_native_model_textures, &backend.renderer) ||
                !recvx_monitor_bind_palette(recvx_native_palette, &backend.renderer) ||
                !recvx_monitor_bind_room_restore(recvx_native_room_restore, &backend.renderer)) {
                ok = false;
                break;
            }
            result = 0;
            state.heartbeat_suppressed=false;
            for(auto &counter:fault_counts)counter={};
            bind_required_notice();
            recvx_system_flow_reset();
            recvx_system_trace_enable(startup_flow);
            continue;
        }
        if (demo_play || result == 6 || result == 2 || result == 3)
        {
            const RecvxRoomGeometry *room = recvx_monitor_room_geometry();
            if (!room)
            {
                fprintf(stderr, "New Game room attach produced no drawable host geometry.\n");
                ok = false;
            }
            else if (smoke)
            {
                if (!room_frames) recvx_title_required("startup continuation frame budget (New Game)");
                fprintf(stderr,"Native New Game smoke: scans=%u draws=%u stage=%u room=%u input=neutral\n",
                    continuation_frames,room_frames,unsigned(sys->stg_no),unsigned(sys->rom_no));
                if(door_room_smoke) {
                    sys->door_stage=0;sys->door_room=1;sys->door_position=0;sys->door_type=0;
                    sys->cb_flg|=1u;sys->door_demo_mode=0;
                    bool attached=false;
                    for(unsigned tick=0;tick<512;++tick) {
                        recvx_title_state_service_files();
                        /* Use the production scheduler for type100 WAITING:
                         * hold later tasks and advance the existing Vsync owner once. */
                        recvx_system_continue();
                        if(sys->door_demo_mode==2u) {attached=true;break;}
                        Sleep(33);
                    }
                    if(!attached)recvx_title_required("door room smoke attach budget");
                    for(unsigned tick=0;tick<30;++tick)
                        recvx_system_continue();
                    const auto *target=recvx_monitor_room_geometry();
                    if(!target || render_attached_room(backend.renderer,window,*target,backend.gate_owner,backend.door_presenter,backend.typewriter_presenter,backend.effect_presenter, backend.message_fonts)!=RoomFrameSubmitted)
                        recvx_title_required("door room smoke production draw failed");
                    wchar_t *capture=nullptr;size_t capture_length=0;
                    native_capture_env(&capture,&capture_length,L"RECVX_DOOR_CAPTURE");
                    if(capture && *capture) {
                        if(GetFileAttributesW(capture)!=INVALID_FILE_ATTRIBUTES) {
                            free(capture);recvx_title_required("door capture path already exists");
                        }
                        std::vector<uint8_t> pixels(640u*480u*4u);
                        FILE *file=nullptr;
                        if(!backend.renderer.readback(pixels.data(),pixels.size()) ||
                            _wfopen_s(&file,capture,L"wb") || !file) {
                            free(capture);recvx_title_required("door final capture unavailable");
                        }
                        bool saved=fprintf(file,"P6\n640 480\n255\n")>0;
                        for(size_t i=0;saved && i<pixels.size();i+=4)
                            saved=fwrite(pixels.data()+i,1,3,file)==3;
                        saved=fclose(file)==0 && saved;
                        if(!saved) {free(capture);recvx_title_required("door final capture write failed");}
                        fprintf(stderr,"Door final capture: room=RM_0010 path=%ls source=production-device-final-frame parity=unverified\n",capture);
                    }
                    free(capture);
                    fprintf(stderr,"Door room smoke: target=RM_0010 production-render=submitted natural-input=unexecuted parity=unverified\n");
                }
                // Exit via the normal title teardown, preserving backend errors.
                break;
            }
            else
            {
                if(merc_session && !smoke)state.arena_fade.reveal();
                const int initial_render=room_frames?RoomFrameSubmitted:
                    render_attached_room(backend.renderer, window, *room, backend.gate_owner,
                        backend.door_presenter, backend.typewriter_presenter, backend.effect_presenter, backend.message_fonts, 0);
                if (initial_render==RoomFrameFailed)ok=false;
                if (initial_render==RoomFrameSubmitted)room_states.room_presented();
                if (ok)
                {
#ifndef RECVX_DISTRIBUTION
                    fprintf(stderr,
                            "Native room session active: stage=%u room=%u source=Monitor presenter=shared\n",
                            unsigned(sys->stg_no),unsigned(sys->rom_no));
#endif
                    LARGE_INTEGER gameplay_last = {};
                    QueryPerformanceCounter(&gameplay_last);
#ifndef RECVX_DISTRIBUTION
                    LARGE_INTEGER gameplay_actual_last = gameplay_last;
#endif
                    // Present independently of the 30 Hz source. Only dirty scenes
                    // own a new frame's resource preparation and draw callbacks.
                    unsigned render_fps = state.keyboard.render_fps;
                    RecvxPresentationClock render_clock(frequency.QuadPart, render_fps, gameplay_last.QuadPart);
#ifndef RECVX_DISTRIBUTION
                    RoomPresentBudget present_budget;
                    if(!room_frames && initial_render==RoomFrameSubmitted)
                        present_budget.record(backend.renderer.last_present(),frequency.QuadPart,true,window);
                    unsigned scene_samples = 0;
#endif
                    bool scene_dirty=initial_render==RoomFrameDeferred;
                    bool scene_waiting_for_game=scene_dirty;
                    bool present_yielded_to_gameplay = false;
#ifndef RECVX_DISTRIBUTION
                    unsigned render_samples = 0;
                    double render_interval_ms = 0.0;
                    LARGE_INTEGER render_actual_last = gameplay_last;
                    fprintf(stderr, "Native presentation cadence: target_hz=%s logic_hz=30 interpolation=off scope=room-session\n",
                            render_fps ? std::to_string(render_fps).c_str() : "unlimited");
                    unsigned cadence_samples = 0;
                    double cadence_interval_ms = 0, cadence_tick_ms = 0, cadence_render_ms = 0;
                    double cadence_max_interval_ms = 0;
                    unsigned cadence_overdue_ticks = 0;
                    unsigned cadence_present_yields = 0;
                    unsigned motion_trace_samples = 0;
                    int32_t motion_trace_before = 0, motion_trace_after = 0;
                    int64_t motion_trace_delta_sum = 0;
                    double motion_trace_interval_ms = 0;
                    int motion_trace_valid = 0;
#endif
                    const auto resume_game_clock=[&]() {
#ifndef RECVX_DISTRIBUTION
                        present_budget.flush(render_fps,frequency.QuadPart,true);
#endif
                        QueryPerformanceCounter(&gameplay_last);
#ifndef RECVX_DISTRIBUTION
                        gameplay_actual_last=gameplay_last;
                        render_actual_last=gameplay_last;
#endif
                        render_clock.reset(gameplay_last.QuadPart);
#ifndef RECVX_DISTRIBUTION
                        scene_samples=render_samples=0;render_interval_ms=0;
#endif
                        scene_dirty=true;
                    };
                    while (ok && pump())
                    {
                        const auto decision=gameplay_prompt(true);
                        if (decision==RecvxExitDecision::Quit) {host_quit=true;break;}
                        if (decision==RecvxExitDecision::Title) {return_title=true;break;}
                        if (decision==RecvxExitDecision::Cancel)resume_game_clock();
                        room_states.service();
                        if (room_states.has_load()) {state_handoff=true;break;}
                        if (state.suspended) {
#ifndef RECVX_DISTRIBUTION
                            present_budget.flush(render_fps,frequency.QuadPart,true);
#endif
                            recvx_title_vibration_stop();
                            QueryPerformanceCounter(&gameplay_last);
#ifndef RECVX_DISTRIBUTION
                            gameplay_actual_last=render_actual_last=gameplay_last;
#endif
                            render_clock.reset(gameplay_last.QuadPart);
#ifndef RECVX_DISTRIBUTION
                            scene_samples=render_samples=0;render_interval_ms=0;
#endif
                            MsgWaitForMultipleObjectsEx(0,nullptr,100,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
                            continue;
                        }
#ifdef RECVX_MOVIE_DECODER
                        recvx_movie_runtime_service();
#endif
                        LARGE_INTEGER gameplay_now = {};
                        QueryPerformanceCounter(&gameplay_now);
                        const bool accelerating=state.skipping_scene;
                        const LONGLONG gameplay_period = frequency.QuadPart / (accelerating?240:30);
                        const LONGLONG gameplay_elapsed = gameplay_now.QuadPart - gameplay_last.QuadPart;
                        const bool logic_tick = gameplay_elapsed >= gameplay_period;
#ifndef RECVX_DISTRIBUTION
                        double interval_ms = 0.0;
                        LARGE_INTEGER tick_done = {};
#endif
                        LARGE_INTEGER render_done = {};
                        if (logic_tick)
                        {
#ifndef RECVX_DISTRIBUTION
                            interval_ms = 1000.0 *
                                (gameplay_now.QuadPart - gameplay_actual_last.QuadPart) / frequency.QuadPart;
                            gameplay_actual_last = gameplay_now;
#endif
                            /* Uncapped presentation can recover one overdue tick
                             * after a slow submission. Capped presentation keeps its
                             * deadline so a new tick cannot outrun its pending draw. */
                            if (gameplay_elapsed < 2 * gameplay_period)
                                gameplay_last.QuadPart += gameplay_period;
                            else if (!render_fps && gameplay_elapsed < 3 * gameplay_period)
                                gameplay_last.QuadPart = gameplay_now.QuadPart - gameplay_period;
                            else
                                gameplay_last = gameplay_now;
                            if (!pump()) {
                                report_room_frame_failure(backend.renderer,"pre-scan-window-quit");
                                ok = false;
                                break;
                            }
#ifndef RECVX_DISTRIBUTION
                            const RecvxRoomRuntimeView *motion_before_room = recvx_monitor_room_runtime();
                            if (motion_before_room && motion_before_room->event_camera_active &&
                                motion_before_room->enemy_pool_count) {
                                motion_trace_before = motion_before_room->actor_state[0].frame;
                                motion_trace_valid = 1;
                            } else {
                                motion_trace_valid = 0;
                            }
#endif
                            // Service queued ADXF/FileManager work once per game tick, before
                            // tasks observe completion; title ticks no longer own this loop.
                            if(!sync_scene_size()){ok=false;break;}
#ifndef RECVX_DISTRIBUTION
                            const NativeWorkClock cpu_game_tick_begin;
#endif
                            if (!smoke && !demo_play && !room_states.rebuilding() && !room_states.has_load() &&
                                goto_stage >= 0 && !goto_fired && !recvx_monitor_ranking_frame(nullptr)) {
                                const int queued = recvx_monitor_teleport_request(
                                    (unsigned)goto_stage, (unsigned)goto_room,
                                    (unsigned)goto_case, (unsigned)goto_position);
                                if (queued == 0) {
                                    goto_fired = true;
                                    fprintf(stderr, "Native --goto queued: target=%d/%d/%d pos=%d\n",
                                        goto_stage, goto_room, goto_case, goto_position);
                                } else if (queued == -4) {
                                    goto_fired = goto_reported = true;
                                    fprintf(stderr, "Native --goto rejected: target=%d/%d/%d or entry unavailable in this mode\n",
                                        goto_stage, goto_room, goto_case);
                                }
                            }
                            if (!demo_play && !room_states.rebuilding() && !room_states.has_load())
                                service_player_appearance(state);
                            service_travel();
                            recvx_title_state_service_files();
#ifndef RECVX_DISTRIBUTION
                            const NativeWorkClock game_files_done;
#endif
                            advance_game();
#ifndef RECVX_DISTRIBUTION
                            const NativeWorkClock game_scan_done;
#endif
                            if(consume_session())break;
                            if(vote_resumed)resume_game_clock();
                            if(sys->tk_flg==0x300008u || sys->tk_flg==0x300004u) {return_title=true;break;}
                            if (!recvx_monitor_ranking_frame(nullptr)) room_states.after_scan();
                            if (!sample_continuation_input()) recvx_title_required("continuation input sampling failed");
#ifndef RECVX_DISTRIBUTION
                            const NativeWorkClock cpu_game_tick_end;
                            if(room_states.rebuilding() || RoomPresentBudget::transitioning())
                                present_budget.transition_seen=true;
                            const uint64_t game_generation=recvx_monitor_room_generation();
                            const unsigned game_frame=static_cast<unsigned>(sys->eor_ct);
                            native_slow_work("game.tick-files-input",cpu_game_tick_begin,cpu_game_tick_end,
                                game_generation,game_frame);
                            // Subsets of the total above. Preserve the exact file / task / input order.
                            native_slow_work("game.before-scan",cpu_game_tick_begin,game_files_done,game_generation,game_frame);
                            native_slow_work("game.advance",game_files_done,game_scan_done,game_generation,game_frame);
                            native_slow_work("game.after-scan-input",game_scan_done,cpu_game_tick_end,game_generation,game_frame);
#endif
                            scene_dirty = true;
                            scene_waiting_for_game=false;
#ifndef RECVX_DISTRIBUTION
                            QueryPerformanceCounter(&tick_done);
#endif
#ifdef RECVX_MOVIE_DECODER
                            if (recvx_movie_runtime_active(nullptr)) {
#ifndef RECVX_DISTRIBUTION
                                // 本次扫描因影片接管不进入逻辑窗口，单独保留长间隔。
                                if(interval_ms>50.0)
                                    std::fprintf(stderr,"Native movie scan gap: generation=%llu source_frame=%u "
                                        "interval_ms=%.6f scope=movie-active-after-scan\n",
                                        static_cast<unsigned long long>(game_generation),game_frame,interval_ms);
                                present_budget.flush(render_fps,frequency.QuadPart,true);
#endif
                                continue;
                            }
#endif
                            const RecvxDoorResource *active_door=nullptr;
                            const RecvxDoorFrame *active_frame=nullptr;
                            if (!recvx_monitor_room_ready() && !recvx_monitor_retry_loading() &&
                                !recvx_monitor_ranking_frame(nullptr) &&
                                !recvx_monitor_door_frame(&active_door,&active_frame) &&
                                !recvx_monitor_door_active())
                            {
                                report_room_frame_failure(backend.renderer,"post-scan-room-readiness");
                                (void)recvx_fault_decide(RECVX_FAULT_ROOM_FRAME,2);
                                ok = false;
                                break;
                            }
                        }
                        const LARGE_INTEGER present_now = [&]() {
                            LARGE_INTEGER value = {};
                            QueryPerformanceCounter(&value);
                            return value;
                        }();
                        const RecvxDoorResource *present_door = nullptr;
                        const RecvxDoorFrame *present_frame = nullptr;
                        const bool ranking_active = recvx_monitor_ranking_frame(nullptr) != 0;
                        const bool presentable = ranking_active || recvx_monitor_room_frame_ready() || recvx_monitor_map_frame() ||
                            recvx_monitor_door_blackout() ||
                            recvx_monitor_door_frame(&present_door, &present_frame);
                        bool movie_active = false;
#ifdef RECVX_MOVIE_DECODER
                        movie_active = recvx_movie_runtime_active(nullptr) != 0;
#ifndef RECVX_DISTRIBUTION
                        if(movie_active)present_budget.flush(render_fps,frequency.QuadPart,true);
#endif
#endif
                        if(render_fps!=state.keyboard.render_fps) {
#ifndef RECVX_DISTRIBUTION
                            present_budget.flush(render_fps,frequency.QuadPart,true);
#endif
                            render_fps=state.keyboard.render_fps;
                            render_clock=RecvxPresentationClock(frequency.QuadPart,render_fps,present_now.QuadPart);
#ifndef RECVX_DISTRIBUTION
                            render_actual_last=present_now;
                            scene_samples=render_samples=0;render_interval_ms=0;
#endif
                        }
                        const bool accelerated_tick=logic_tick && (accelerating || state.skipping_scene);
                        const bool present_due = accelerated_tick || render_clock.due(present_now.QuadPart);
                        const bool can_present = present_due && presentable && !movie_active &&
                            !scene_waiting_for_game;
                        const auto *present_view = can_present && !ranking_active ? recvx_monitor_draw_view_context() : nullptr;
                        // Give an already due 30 Hz task scan one turn before ordinary presentation.
                        // The next due presentation must run even if gameplay remains behind.
                        const bool yield_present = !accelerated_tick && logic_tick && scene_dirty && !present_yielded_to_gameplay &&
                            present_now.QuadPart - gameplay_last.QuadPart >= gameplay_period &&
                            present_view && present_view->effect_prepare_scope == 1u &&
                            !present_view->event_camera_active && !present_view->mirror_draw_serial &&
                            !(sys->cb_flg & 0x27u) && !(sys->state_flags & 0x300u) &&
                            (sys->sp_flg & 1u) && !recvx_monitor_inventory_ui_active() &&
                            !recvx_monitor_door_active();
                        bool retained_visible = false;
                        if (yield_present) {
                            present_yielded_to_gameplay = true;
#ifndef RECVX_DISTRIBUTION
                            ++cadence_present_yields;
#endif
                        } else if (can_present) {
                            present_yielded_to_gameplay = false;
                            const RecvxRoomGeometry *present_room = recvx_monitor_room_geometry();
                            static const RecvxRoomGeometry cinematic_only = {};
#ifndef RECVX_DISTRIBUTION
                            const bool submitted_scene = scene_dirty;
#endif
                            if (scene_dirty) {
                                const int submitted=render_attached_room(backend.renderer, window,
                                    present_room ? *present_room : cinematic_only, backend.gate_owner,
                                    backend.door_presenter, backend.typewriter_presenter, backend.effect_presenter, backend.message_fonts, 0);
                                ok=submitted!=RoomFrameFailed;
                                if (submitted==RoomFrameSubmitted) {
#ifndef RECVX_DISTRIBUTION
                                    ++scene_samples;
#endif
                                    if (!ranking_active) room_states.room_presented();
                                }
                                scene_waiting_for_game=submitted==RoomFrameDeferred;
                                scene_dirty=scene_waiting_for_game;
                            } else {
                                // Additional display passes only copy the completed scene.
                                // Resource preparation and source/model state never run here.
                                bool occluded = false;
                                ok = backend.renderer.present(occluded, 0);
                                retained_visible = ok && !occluded;
                                if(!ok) {
                                    report_room_frame_failure(backend.renderer,"retained-scene-present");
                                    (void)recvx_fault_decide(RECVX_FAULT_ROOM_FRAME,3);
                                }
                            }
                            if (ok && !scene_waiting_for_game) {
                                QueryPerformanceCounter(&render_done);
#ifndef RECVX_DISTRIBUTION
                                present_budget.record(backend.renderer.last_present(),frequency.QuadPart,submitted_scene,window);
                                const double present_interval_ms = 1000.0 *
                                    (render_done.QuadPart - render_actual_last.QuadPart) / frequency.QuadPart;
                                render_actual_last = render_done;
                                render_interval_ms += present_interval_ms;
                                ++render_samples;
                                if (render_samples >= (render_fps ? render_fps : 120u) && render_interval_ms >= 1000.0) {
                                    fprintf(stderr, "Native presentation cadence: samples=%u target_hz=%u observed_hz=%.3f logic_hz=30 interpolation=off scenes=%u retained=%u\n",
                                        render_samples, render_fps,
                                        render_interval_ms > 0.0 ?
                                            1000.0 * render_samples / render_interval_ms : 0.0,
                                        scene_samples, render_samples - scene_samples);
                                    present_budget.flush(render_fps,frequency.QuadPart,false);
                                    scene_samples = render_samples = 0;
                                    render_interval_ms = 0.0;
                                }
#endif
                                if(accelerated_tick)render_clock.reset(render_done.QuadPart);
                                else render_clock.accepted(present_now.QuadPart, render_done.QuadPart);
                            }
                        }
                        if (!ok) break;
#ifndef RECVX_DISTRIBUTION
                        if (logic_tick)
                        {
                            // 长间隔、均值和最大值必须来自同一组实际入窗的扫描。
                            if (interval_ms > 50.0) ++cadence_overdue_ticks;
                            cadence_interval_ms += interval_ms;
                            cadence_max_interval_ms = std::max(cadence_max_interval_ms, interval_ms);
                            cadence_tick_ms += 1000.0 *
                                (tick_done.QuadPart - gameplay_now.QuadPart) / frequency.QuadPart;
                            cadence_render_ms += 1000.0 *
                                (logic_tick && render_done.QuadPart > tick_done.QuadPart ?
                                    render_done.QuadPart - tick_done.QuadPart : 0) / frequency.QuadPart;
                            const RecvxRoomRuntimeView *motion_after_room = recvx_monitor_room_runtime();
                            if (motion_trace_valid && motion_after_room && motion_after_room->event_camera_active &&
                                motion_after_room->enemy_pool_count) {
                                motion_trace_after = motion_after_room->actor_state[0].frame;
                                motion_trace_delta_sum += (int64_t)motion_trace_after - motion_trace_before;
                                motion_trace_interval_ms += interval_ms;
                                motion_trace_samples++;
                                /* Fixed-point subtraction is intentionally logged without
                                 * changing the source frame or loop handling. */
                                if (motion_trace_samples == 10) {
                                    fprintf(stderr, "Native motion cadence: samples=10 wall_hz=%.3f "
                                        "raw_frame_delta_sum=%lld raw_frame_delta_avg=%.1f target_hz=30 wrap_or_clip_change=unclassified\n",
                                        10000.0 / motion_trace_interval_ms,
                                        (long long)motion_trace_delta_sum,
                                        ((double)motion_trace_delta_sum) / 10.0);
                                    motion_trace_samples = 0;
                                    motion_trace_delta_sum = 0;
                                    motion_trace_interval_ms = 0;
                                }
                            }
                            if (++cadence_samples == 30) {
                                fprintf(stderr, "Native gameplay cadence: samples=%u target_hz=30 "
                                    "observed_hz=%.3f interval_ms=%.3f max_interval_ms=%.3f "
                                    "tick_input_ms=%.3f render_present_readback_ms=%.3f "
                                    "overdue_gt50ms=%u present_yields=%u overdue_scope=window\n",
                                    cadence_samples, 30000.0 / cadence_interval_ms,
                                    cadence_interval_ms / cadence_samples, cadence_max_interval_ms,
                                    cadence_tick_ms / cadence_samples, cadence_render_ms / cadence_samples,
                                    cadence_overdue_ticks, cadence_present_yields);
                                cadence_samples = 0;
                                cadence_interval_ms = cadence_tick_ms = cadence_render_ms = 0;
                                cadence_max_interval_ms = 0;
                                cadence_overdue_ticks = cadence_present_yields = 0;
                            }
                        }
#endif
                        // A display-only submission can cross the next game deadline.
                        // Return through pump() immediately in that case, with the
                        // same game clock, input scan and presentation admission.
                        const bool tick_due_after_draw = render_done.QuadPart &&
                            render_done.QuadPart - gameplay_last.QuadPart >= gameplay_period;
                        if (!logic_tick && !tick_due_after_draw && (render_fps || !retained_visible))
                            MsgWaitForMultipleObjectsEx(0, nullptr, 1, QS_ALLINPUT,
                                                        MWMO_INPUTAVAILABLE);
                    }
#ifndef RECVX_DISTRIBUTION
                    present_budget.flush(render_fps,frequency.QuadPart,true);
                    if (motion_trace_samples) {
                        fprintf(stderr, "Native motion cadence partial: samples=%u wall_hz=%.3f "
                            "raw_frame_delta_sum=%lld raw_frame_delta_avg=%.1f target_hz=30 wrap_or_clip_change=unclassified\n",
                            motion_trace_samples,
                            motion_trace_interval_ms > 0.0 ?
                                (1000.0 * motion_trace_samples / motion_trace_interval_ms) : 0.0,
                            (long long)motion_trace_delta_sum,
                            (double)motion_trace_delta_sum / motion_trace_samples);
                    }
#endif
                }
            }
        }
    }
    if (state_handoff)continue;
    /* New Game consumed the isolated Title owner. Closing its native session
     * must release resources rather than dispatch Title with the game mask. */
    if (return_title) {
        ok=finish_game();
        if (!ok || host_quit) break;
        continue;
    }
    break; // All fresh-session handoffs continue above, including PDM and Load.
    }
    recvx_title_set_required_notice(nullptr, nullptr);
#ifdef RECVX_MOVIE_DECODER
    recvx_movie_runtime_bind_present(nullptr,nullptr);
#endif
    gallery.shutdown();
    recvx_title_state_close();
    ok = ok && backend.ok && !backend.renderer.debug_errors();
#ifdef RECVX_DISTRIBUTION
    if(!ok && session_stopped && !smoke && !no_required_dialog && !host_quit)
        MessageBoxW(IsWindow(window)?window:nullptr,
            L"The game cannot continue. Please restart from your latest save. (1)",
            L"RECVX",MB_OK | MB_ICONERROR);
#endif
    if (smoke && !startup_flow)
        ok = ok && ticks == 984 && result == 1 && read_ticks == 19 && backend.uploads == 2 &&
             backend.releases == 2 && resizes == 2 && restored && state.minimized;
#ifndef RECVX_DISTRIBUTION
    printf("{\"mode\":\"original_title_isolated\",\"passed\":%s,\"ticks\":%u,\"draws\":%u,"
           "\"result\":%d,\"read_ticks\":%u,\"uploads\":%u,\"releases\":%u,\"startup_executed\":"
           "false}\n",
           ok ? "true" : "false", ticks, draws, result, read_ticks, backend.uploads,
           backend.releases);
    if (result) fprintf(stderr,"Original Title returned %d through bhSysCallFirstmovie\n",result);
#else
    (void)draws;
#endif
    return ok ? 0 : 1;
}
#endif

#ifdef RECVX_TITLE_DRAW
int run_title(HWND window, WindowState &state, RecvxDisc &disc, RecvxImage (&images)[2], bool warp,
              bool smoke, bool fade_cycle)
{
    recvx::QuadRenderer renderer;
    if (!renderer.configure(native_graphics_options(state)) || !renderer.initialize(warp, native_renderer_debug_layer()) || !renderer.target(640, 480) ||
        !attach_host_window(renderer,window))
    {
        fprintf(stderr, "Title renderer: %s\n", renderer.error());
        return 1;
    }
    unsigned ticks = 0;
    ShowWindow(window, SW_SHOWNOACTIVATE);
#ifdef RECVX_AFS_ORIGINAL_WRAPPERS
    if (!recvx_load_title_original(
            &disc, images, [](void *) -> int { return pump() ? 1 : 0; }, nullptr, &ticks))
    {
        fprintf(stderr, "Title load cancelled/failed: %s\n", disc.error);
        return 1;
    }
#else
    (void)disc;
#endif
    for (unsigned i = 0; i < 2; ++i)
        if (!renderer.texture_slot(i, images[i].info.width, images[i].info.height, images[i].rgba,
                                   images[i].size))
            return 1;
    const uint32_t widths[] = {images[0].info.width, images[1].info.width};
    const uint32_t heights[] = {images[0].info.height, images[1].info.height};
    const float fades[] = {0, 64, 128, 255};
    const char *hashes[] = {"765a470ecded946ce14c4da9ef6b0e7c46d6687831bcdc092189c1f551c6bf17",
                            "c9634de772d126d7b576bc0de64c9988d1b9a54a765556da1eca499692301477",
                            "3d88a08d3fa1d6979c249a75a4f7b67d7e6effb28b92dda3afadaeebf335a592",
                            "c8780f7698bcf0b8fda0dcd0c62217c84f57f1f3bb26c8ea8b7dd31efd4e69d4"};
    unsigned frames = 0, verified = 0, resizes = 0;
    unsigned fade_ticks = 0;
    LARGE_INTEGER fade_frequency = {}, fade_last = {}, fade_now = {};
    if (fade_cycle)
    {
        if (!QueryPerformanceFrequency(&fade_frequency) || !QueryPerformanceCounter(&fade_last))
            return 1;
        memset(&AdvWork, 0, sizeof(AdvWork));
        StopAdvScreenSaver(1);
        RequestAdvFade(2, GetSamurai(50));
        puts("ADV fade diagnostic: original fade/saver functions; not Adv_BioCvTitle.");
    }
    bool ok = true, restored = false;
    while (pump())
    {
        if (state.suspended)
        {
            if (fade_cycle)
                QueryPerformanceCounter(&fade_last);
            if (smoke && !restored)
            {
                ShowWindow(window, SW_SHOWNOACTIVATE);
                restored = true;
            }
            else
                MsgWaitForMultipleObjectsEx(0, nullptr, 100, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
            continue;
        }
        const unsigned index = smoke ? frames / 3 : 3;
        RecvxTitleFrame frame;
        recvx::TitlePlan plan;
        bool captured;
        if (fade_cycle)
        {
            // Temporary diagnostic cadence, independent of Present rate. Do not
            // treat this as the original EOR/VBlank scheduler. Slow hosts slow
            // this diagnostic; no unbounded catch-up or invented state ticks.
            QueryPerformanceCounter(&fade_now);
            if (!smoke && fade_now.QuadPart - fade_last.QuadPart < fade_frequency.QuadPart / 30)
            {
                MsgWaitForMultipleObjectsEx(0, nullptr, 1, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
                continue;
            }
            fade_last = fade_now;
            const unsigned cycle_tick = fade_ticks % 64;
            if (cycle_tick == 0 || cycle_tick == 32)
                RequestAdvFade(cycle_tick == 0 ? 2 : 3, GetSamurai(50));
            captured = recvx_title_begin(&frame, widths, heights) != 0;
            if (captured)
            {
                ExecuteAdvFade();
                ExecuteAdvScreenSaver();
                DisplayPressStartPlate(255);
                captured = recvx_title_end() != 0;
            }
            ++fade_ticks;
        }
        else
            captured = recvx_title_capture(&frame, widths, heights, fades[index]) != 0;
        if (!captured || !recvx::render_title(renderer, frame, plan))
        {
            ok = false;
            break;
        }
        const unsigned phase_tick = (frames % 32) + 1;
        const bool fade_check = fade_cycle && (phase_tick == 1 || phase_tick == 15 ||
                                               phase_tick == 30 || phase_tick == 31);
        if (smoke && (fade_cycle ? fade_check : frames % 3 == 0))
        {
            std::vector<uint8_t> rgba(640 * 480 * 4);
            char hash[65];
            const char *fade_hashes[] = {
                "4750349fabb877722024ffd66e6981a20007c3de996753355290c16a6501113b",
                "466173c006fa1fe53f4caa19dfc53cc414d6a473af8ecc7085aa2d59b55d07eb",
                "326d5f2f7cb33f0af888aaf5ca3a85e0206476b16c878690b8ae3e40d79a0a0a",
                "326d5f2f7cb33f0af888aaf5ca3a85e0206476b16c878690b8ae3e40d79a0a0a",
                "450c3f23c2901f920c81550d35ebb14e4ae80992933bb9499e3fcfc87bb7136e",
                "466173c006fa1fe53f4caa19dfc53cc414d6a473af8ecc7085aa2d59b55d07eb",
                "9a373efdae9a12ea960b295ecca83a79ecdd72caa5f31d6b10368c5411c14c1e",
                "326d5f2f7cb33f0af888aaf5ca3a85e0206476b16c878690b8ae3e40d79a0a0a"};
            if (!renderer.readback(rgba.data(), rgba.size()) ||
                !recvx_sha256_bytes(rgba.data(), rgba.size(), hash) ||
                strcmp(hash, fade_cycle ? fade_hashes[verified] : hashes[index]))
            {
                ok = false;
                break;
            }
            ++verified;
        }
        bool occluded;
        if (!renderer.present(occluded))
        {
            ok = false;
            break;
        }
        if (occluded)
            MsgWaitForMultipleObjectsEx(0, nullptr, 100, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        ++frames;
        if (smoke)
        {
            if (frames == 3 || frames == 9)
            {
                if (!resize_client(window, frames == 3 ? 800 : 640, frames == 3 ? 600 : 480))
                {
                    ok = false;
                    break;
                }
                ++resizes;
            }
            if (frames == 6)
                ShowWindow(window, SW_MINIMIZE);
            if (frames == (fade_cycle ? 64u : 12u))
                PostMessageW(window, WM_CLOSE, 0, 0);
        }
    }
    const bool debug_errors = renderer.debug_errors();
    ok = ok && !debug_errors;
    if (smoke)
        ok = ok && frames == (fade_cycle ? 64u : 12u) && verified == (fade_cycle ? 8u : 4u) &&
             resizes == 2 && restored && state.minimized > 0 && !IsWindow(window);
    printf("{\"mode\":\"title_composition\",\"passed\":%s,\"load_ticks\":%u,"
           "\"frames\":%u,\"readback_checks\":%u,\"window_resizes\":%u,"
           "\"debug_warnings_errors\":%s,\"original_state_executed\":false}\n",
           ok ? "true" : "false", ticks, frames, verified, resizes,
           debug_errors ? "true" : "false");
    if (!ok)
        fprintf(stderr, "Title composition failed: %s\n", renderer.error());
    if (fade_cycle)
        printf("{\"fade_ticks\":%u,\"fade_state_executed\":true,\"title_state_executed\":false}\n",
               fade_ticks);
    return ok ? 0 : 1;
}
#endif

int run(HWND window, WindowState &state, RecvxDisc &disc, RecvxImage (&images)[2], bool warp,
        bool smoke)
{
    recvx::QuadRenderer renderer;
    if (!renderer.configure(native_graphics_options(state)) || !renderer.initialize(warp, native_renderer_debug_layer()) || !renderer.target(state.width, state.height) ||
        !attach_host_window(renderer,window))
    {
        fprintf(stderr, "Renderer: %s\n", renderer.error());
        return 1;
    }
    unsigned width = state.width, height = state.height, selected = 2;
    unsigned frames = 0, verified = 0, uploads = 0, target_changes = 0, occlusions = 0;
    LARGE_INTEGER start, now, frequency;
    if (!QueryPerformanceFrequency(&frequency) || !QueryPerformanceCounter(&start))
        return 1;
    bool ok = true, restored = false;
    ShowWindow(window, SW_SHOWNOACTIVATE);
    unsigned load_ticks = 0;
#ifdef RECVX_AFS_ORIGINAL_WRAPPERS
    if (!recvx_load_title_original(
            &disc, images, [](void *) -> int { return pump() ? 1 : 0; }, nullptr, &load_ticks))
    {
        fprintf(stderr, "Original file path cancelled/failed: %s\n", disc.error);
        return 1;
    }
    const char *pipeline = "original_afs_wrappers";
#else
    (void)disc;
    const char *pipeline = "direct_iso";
#endif
    while (pump())
    {
        if (state.suspended)
        {
            if (smoke && !restored)
            {
                ShowWindow(window, SW_SHOWNOACTIVATE);
                restored = true;
            }
            else
                MsgWaitForMultipleObjectsEx(0, nullptr, 100, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
            continue;
        }
        if (width != state.width || height != state.height)
        {
            if (!renderer.target(state.width, state.height))
            {
                ok = false;
                break;
            }
            width = state.width;
            height = state.height;
            target_changes++;
        }
        const auto &image = images[state.selected];
        if (selected != state.selected)
        {
            if (!renderer.texture(image.info.width, image.info.height, image.rgba, image.size))
            {
                ok = false;
                break;
            }
            selected = state.selected;
            uploads++;
        }
        // Resource preview: preserve the stored texture aspect ratio, not game composition.
        const float scale = std::min(static_cast<float>(width) / image.info.width,
                                     static_cast<float>(height) / image.info.height);
        const float w = image.info.width * scale, h = image.info.height * scale;
        const float left = (width - w) * 0.5f, top = (height - h) * 0.5f;
        const recvx::Quad quad = {left, top, left + w, top + h, 0, 0, 1, 1, {1, 1, 1, 1}};
        const float black[4] = {0, 0, 0, 1};
        if (!renderer.clear(black) || !renderer.draw(quad, false, false))
        {
            ok = false;
            break;
        }
        if (smoke && (frames == 0 || frames == 11))
        {
            std::vector<uint8_t> pixels(static_cast<size_t>(width) * height * 4);
            if (!renderer.readback(pixels.data(), pixels.size()) || pixels.size() != image.size ||
                memcmp(pixels.data(), image.rgba, image.size))
            {
                fputs("Window smoke: render target readback mismatch\n", stderr);
                ok = false;
                break;
            }
            verified++;
        }
        bool occluded;
        if (!renderer.present(occluded))
        {
            ok = false;
            break;
        }
        if (occluded)
        {
            occlusions++;
            MsgWaitForMultipleObjectsEx(0, nullptr, 100, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        }
        frames++;
        if (smoke)
        {
            if (frames == 3 && !resize_client(window, 800, 600))
            {
                ok = false;
                break;
            }
            if (frames == 6)
            {
                ShowWindow(window, SW_MINIMIZE);
                PostMessageW(window, WM_KEYDOWN, '2', 0);
            }
            if (frames == 9)
            {
                PostMessageW(window, WM_KEYDOWN, '1', 0);
                if (!resize_client(window, 1024, 512))
                {
                    ok = false;
                    break;
                }
            }
            if (frames == 12)
                PostMessageW(window, WM_CLOSE, 0, 0);
        }
    }
    QueryPerformanceCounter(&now);
    const bool debug_errors = renderer.debug_errors();
    ok = ok && !debug_errors;
    if (smoke)
        ok = ok && frames == 12 && verified == 2 && restored && state.minimized > 0 &&
             uploads == 3 && target_changes == 2 && !IsWindow(window);
    printf("{\"mode\":\"resource_preview\",\"loader\":\"%s\",\"load_ticks\":%u,\"driver\":\"%s\","
           "\"frames\":%u,"
           "\"readback_checks\":%u,\"target_resizes\":%u,\"minimize_events\":%u,"
           "\"texture_uploads\":%u,\"occluded_presents\":%u,\"elapsed_seconds\":%.6f,"
           "\"debug_warnings_errors\":%s,\"passed\":%s}\n",
           pipeline, load_ticks, warp ? "warp" : "hardware", frames, verified, target_changes,
           state.minimized, uploads, occlusions,
           static_cast<double>(now.QuadPart - start.QuadPart) /
               static_cast<double>(frequency.QuadPart),
           debug_errors ? "true" : "false", ok ? "true" : "false");
    if (!ok)
        fprintf(stderr, "Native preview failed: %s (Win32 error %lu)\n", renderer.error(),
                GetLastError());
    return ok ? 0 : 1;
}
} // namespace

static int native_application(int argc, wchar_t **argv)
{
    // Request native client pixels before the first HWND. A DPI-virtualized
    // process causes Windows to stretch even an otherwise sharp text bitmap.
    using SetDpiContext=BOOL (WINAPI *)(HANDLE);
    SetDpiContext set_dpi=nullptr;
    const auto dpi_function=GetProcAddress(GetModuleHandleW(L"user32.dll"),"SetProcessDpiAwarenessContext");
    static_assert(sizeof(set_dpi)==sizeof(dpi_function),"Win32 function pointer extent");
    memcpy(&set_dpi,&dpi_function,sizeof(set_dpi));
    if(!set_dpi || !set_dpi(reinterpret_cast<HANDLE>(INT_PTR(-4))))SetProcessDPIAware();
    /* Match the message-loop's 1ms waits; release even on early returns. */
    struct TimerResolution {
        bool active = timeBeginPeriod(1) == TIMERR_NOERROR;
        ~TimerResolution() { if (active) timeEndPeriod(1); }
    } timer_resolution;
#ifndef RECVX_DISTRIBUTION
    const wchar_t *runtime_log_path=nullptr;bool console_log=false;
#endif
    bool warp = false, smoke = false, title_compose = false, input_trace = false;
    bool auto_new_game = false, no_required_dialog = false, door_room_smoke = false;
#ifdef RECVX_INPUT
    const wchar_t *config_argument = nullptr;
    int terminal_override=-1, cutscenes_override=-1, intro_override=-1;
    int quick_override=-1, timer_override=-1;
    int speedrun_link_override=-1;
    std::string speedrun_layout_override;
    std::string speedrun_route_override;
    std::string speedrun_position_override;
    std::string speedrun_opacity_override;
    int steve_override=-1, wesker_override=-1, duel_override=-1;
    darkside::Selection wii_cast{};
    for(auto &variant:wii_cast.variant)variant=3u; // Unspecified roles inherit the INI.
    std::vector<std::wstring> assignments;
    RecvxHostConsole::Edits launch_settings;
    const auto read_feature=[&](int &index) {
        if(!wcscmp(argv[index],L"--set") && index+1<argc) {
            assignments.emplace_back(argv[++index]);
            return true;
        }
        const auto timer_choice=[&](const auto &choices,std::string &selected) {
            if(index+1>=argc)return false;
            for(const char *choice:choices) {
                const std::string name=choice;
                if(!_wcsicmp(argv[index+1],std::wstring(name.begin(),name.end()).c_str())) {
                    selected=name;++index;return true;
                }
            }
            return false;
        };
        if(!wcscmp(argv[index],L"--speedrun-layout"))return timer_choice(recvx_speedrun_layout_values,speedrun_layout_override);
        if(!wcscmp(argv[index],L"--speedrun-route"))return timer_choice(recvx_speedrun_route_values,speedrun_route_override);
        if(!wcscmp(argv[index],L"--speedrun-position"))return timer_choice(recvx_speedrun_position_values,speedrun_position_override);
        if(!wcscmp(argv[index],L"--speedrun-opacity"))return timer_choice(recvx_speedrun_opacity_values,speedrun_opacity_override);
        if(index+1<argc && wii_cast.parse(argv[index],argv[index+1])) {
            ++index;
            return true;
        }
        const wchar_t *arg=argv[index];
        int *target=!wcscmp(arg,L"--terminal-keyboard")?&terminal_override:
            !wcscmp(arg,L"--auto-skip-cutscenes")?&cutscenes_override:
            !wcscmp(arg,L"--quick-weapons")?&quick_override:
            !wcscmp(arg,L"--speedrun-timer")?&timer_override:
            !wcscmp(arg,L"--speedrun-link")?&speedrun_link_override:
            !wcscmp(arg,L"--dc-steve")?&steve_override:
            !wcscmp(arg,L"--dc-wesker")?&wesker_override:
            !wcscmp(arg,L"--dc-duel")?&duel_override:
            !wcscmp(arg,L"--skip-intro")?&intro_override:nullptr;
        if(!target || index+1>=argc)return false;
        const wchar_t *word=argv[index+1];
        if(!_wcsicmp(word,L"on"))*target=1;
        else if(!_wcsicmp(word,L"off"))*target=0;
        else return false;
        ++index;
        return true;
    };
    const wchar_t *flashlight_key=nullptr;
    std::vector<std::wstring> control_overrides;
    const wchar_t *pad_region_override=nullptr;
    int mono_override=-1,vibration_override=-1;
    int offset_x_override=0,offset_y_override=0;
    bool offset_override=false;
    RecvxKeyboardConfig keyboard = recvx_keyboard_defaults();
    int aspect_override=-1;
    bool language_override = false;
    RecvxUiLanguage requested_language = RecvxUiLanguage::Automatic;
    bool subtitle_override = false;
    auto subtitle_override_value = RecvxSubtitleMode::Automatic;
    int lighting_override=-1, lighting_quality_override=-1;
    int fog_override=-1, hd_ui_override=-1, hd_textures_override=-1, hd_movies_override=-1, movie_focus_override=-1, hunter_decapitation_override=-1;
    int mouse_override=0,classic_toggle=-1,modern_toggle=-1,saves_override=-1,triggers_override=-1;
    int shoulder_override=-1, invincible_override=-1, lock_hp_override=-1, infinite_ammo_override=-1;
    int infinite_healing_override=-1,classic_move=-1,modern_move=-1;
    int classic_3d_move=-1,classic_3d_toggle=-1;
    bool handgun_cli=false, handgun_cli_all=true;unsigned handgun_cli_enemies=0;
    bool shadow_override = false; recvx::CharacterShadows shadow_override_value = recvx::CharacterShadows::Original;
    bool shadow_debug_override = false, shadow_debug_override_value = false;
#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)
    int aim_debug_override=-1;
#endif
#endif
#ifdef RECVX_TITLE_DRAW
    bool fade_cycle = false;
#endif
#ifdef RECVX_TITLE_STATE
    bool original_title = false;
    bool startup_flow = false;
    bool startup_sequence = false;
    bool skip_movie = false;
    const wchar_t *movie_override = nullptr;
    const wchar_t *movie_audio_override = nullptr;
    unsigned movie_number = 16;
    const wchar_t *card_directories[2] = {};
    const wchar_t *load_state = nullptr, *state_directory = nullptr;
    int state_autosave = -1, state_protect = -1, claire_costume_override = -2;
    RecvxPlayerAppearance player_appearance = RECVX_PLAYER_APPEARANCE_ORIGINAL;
#ifdef RECVX_INPUT
    bool player_appearance_override = false;
#endif
#endif
#ifdef RECVX_INPUT
    if(argc==2 && !wcscmp(argv[1],L"--list-settings")) {
        for(const auto &key:RecvxHostConsole::setting_keys())printf("%s\n",key.c_str());
        return 0;
    }
    const auto usage_settings=[] {
        fputs(" [--list-settings] [--set SECTION.KEY=VALUE] (repeatable, before named overrides)"
              " [--claire-costume auto|default|alternate]"
              " [--player-appearance original|claire|claire-racing|chris|steve|wesker|alexia-first-form|rodrigo|alfred|alexia-dress|zombie-prisoner"
              "|zombie-anatomist|zombie-scripted-prisoner|zombie-<model>]"
              " [zombie models: 01-10,21,31-42]"
              " [--handgun-kills all|none|ENEMY[,ENEMY...]] [--hunter-decapitation on|off]"
              " [--invincible on|off] [--lock-hp off|full|caution|one] [--infinite-ammo on|off] [--infinite-healing on|off] [--shoulder-view on|off] [--flashlight-key KEY|None] [--mouse-sensitivity 25..300]"
              " [--set gameplay.auto_shoulder_swap=true|false]"
              " [--set gameplay.mouse_invert_x=true|false] [--set gameplay.mouse_invert_y=true|false]"
              " [--set gameplay.enemy_health=always|damaged|off] [--set gameplay.enemy_health_style=both|bar|number]"
              " [--set gameplay.enemy_damage_numbers=true|false]"
              " [--set gameplay.stick_move_invert_x=true|false] [--set gameplay.stick_move_invert_y=true|false]"
              " [--set gameplay.stick_look_invert_x=true|false] [--set gameplay.stick_look_invert_y=true|false]"
              " [--set controller.device=default|w-<32hex>|d-<32hex>]"
              " [--audio-output stereo|mono] [--display-offset X Y] (each -10..10) [--vibration on|off]"
              " [--pad-region auto|jp|us] [--bind PROFILE.ACTION=KEY[,KEY,KEY]] (repeatable, e.g. --bind modern_keys.scope=Mouse3,V)"
              " [--classic-default-move walk|run] [--modern-default-move walk|run]"
              " [--classic-3d-default-move walk|run] [--classic-3d-run hold|toggle]"
              " [--classic-run hold|toggle] [--modern-run hold|toggle] [--modern-saves on|off] [--adaptive-triggers on|off]"
              " [--aspect 16:9|4:3] [--language auto|en|zh-CN|ja|zh-TW|fr|de|es|ru|ko|it|pt-BR|pl|tr|uk|es-419|pt-PT|cs|ar]"
              " [--subtitles auto|on|off] [--hd-textures on|off] [--hd-ui on|off] [--set hotkeys.hd_textures=F11|None] [--hd-movies on|off] [--movie-focus on|off] [--character-shadows original|silhouette] [--reduced-fog on|off]"
              " [--enhanced-lighting on|off] [--lighting-quality low|medium|high|ultra]"
              " [--terminal-keyboard on|off] [--auto-skip-cutscenes on|off] [--skip-intro on|off] [--quick-weapons on|off] [--speedrun-timer on|off] [--speedrun-link on|off] [--speedrun-layout compact|full|window|both] [--speedrun-route chapters|boss|any|any-ds|rocket|rocket-ds|knife|knife-ds|srank|srank-ds|srank-glitch|rooms|custom] [--speedrun-position right|left] [--speedrun-opacity 90|100|75|60|45] [--dc-steve on|off] [--dc-wesker on|off] [--dc-duel on|off] [--wii-cast off|on|alt] [--wii-claire 0|1|2] [--wii-chris 0|1|2] [--wii-steve 0|1|2] [--wii-alfred 0|1] [--wii-alexia 0|1] [--wii-alexia-form 0|1]"
              " [--set states.history_limit=3|10|30|100|unlimited] [--set states.history_key=F2|None]"
              " [--state-dir DIR] [--autosave on|off] [--state-protect-auto on|off]\n",stderr);
    };
#endif
#ifdef RECVX_DISTRIBUTION
    if(argc>=2 && !wcscmp(argv[1],L"--help")) {
        fputs("recvx-native-release [ISO or extracted directory] [--config INI] [--startup-flow]",stderr);
        usage_settings();
        return 0;
    }
    original_title=title_compose=startup_flow=true;
    const bool bundled_game=argc<2 || !wcsncmp(argv[1],L"--",2);
    const int first_option=bundled_game?1:2;
#else
    const bool help_requested = argc == 2 && !wcscmp(argv[1], L"--help");
    if (argc < 2 || help_requested)
    {
        fputs("Usage: recvx_native <US PS2 ISO or extracted directory> [--config INI] [--warp] "
              "[--smoke] [--title-compose] [--log-file PATH | --console-log]"
              " [--input-trace] [--fade-cycle] [--title-state] [--startup-sequence]"
              " [--startup-flow] [--shadow-debug on|off]"
#if defined(_DEBUG) && defined(RECVX_INPUT)
              " [--aim-debug on|off]"
#endif
              " [--door-room-smoke] [--goto stage:room[:position]]"
              " [--skip-movie] [--auto-new-game] [--no-required-dialog] [--movie PATH] [--movie-audio PATH] [--movie-number N]"
              " [--card0 DIR] [--card1 DIR]"
              " [--load-state 0..9|latest]"
              "\n"
              "--set gameplay.npc_steve=wesker sets a story NPC look. Use npc_steve, npc_claire, npc_chris, npc_alfred, npc_alexia, npc_alexia_form, npc_rodrigo or npc_wesker.\n"
              "--set gameplay.jacket_claire=true sets a story jacket. Use jacket_claire, jacket_chris or jacket_steve with auto/true/false.\n"
              "--player-appearance overrides [gameplay] player_appearance in the INI for this launch.\n"
              "Press Home and use set gameplay.player_appearance NAME. Close the console to apply, then reopen and save.\n"
              "Use --handgun-kills albinoid_adult for the adult Albinoid alone (1 accepted hit).\n"
              "Use --handgun-kills all for the global rule or --handgun-kills none to disable the test rules.\n"
              "Resource preview only. Keys 1/2 select textures; window close or Alt+F4 exits.\n",
              stderr);
#ifdef RECVX_INPUT
        usage_settings();
#endif
        return help_requested ? 0 : 2;
    }
    const int first_option=2;
#endif
    for (int i = first_option; i < argc; i++)
    {
#ifdef RECVX_INPUT
        if(read_feature(i))continue;
#endif
#ifdef RECVX_DISTRIBUTION
        if(!wcscmp(argv[i],L"--startup-flow"))continue;
#else
        if (!wcscmp(argv[i], L"--warp"))
            warp = true;
        else if (!wcscmp(argv[i], L"--log-file") && i+1<argc)
            runtime_log_path=argv[++i];
        else if (!wcscmp(argv[i], L"--console-log"))
            console_log=true;
        else if (!wcscmp(argv[i], L"--smoke"))
            smoke = true;
#ifdef RECVX_TITLE_DRAW
        else if (!wcscmp(argv[i], L"--title-compose"))
            title_compose = true;
        else if (!wcscmp(argv[i], L"--fade-cycle"))
            title_compose = fade_cycle = true;
#endif
#endif
#ifdef RECVX_INPUT
        else if (!wcscmp(argv[i], L"--config") && i + 1 < argc)
            config_argument = argv[++i];
        else if (!wcscmp(argv[i], L"--handgun-kills") && i+1<argc) {
            const std::wstring value=argv[++i];handgun_cli=true;handgun_cli_enemies=0;
            handgun_cli_all=value==L"all";
            if(!handgun_cli_all && value!=L"none") {
                std::wistringstream tokens(value);std::wstring name;
                if(value.empty() || value.back()==L',')return 2;
                while(std::getline(tokens,name,L',')) {
                    unsigned bit=0;
#define RECVX_CLI_HANDGUN(name_, id, boss) if(name==L"" #name_)bit=1u<<id;
                    RECVX_HANDGUN_ENEMIES(RECVX_CLI_HANDGUN)
#undef RECVX_CLI_HANDGUN
                    if(!bit || (handgun_cli_enemies&bit)) {
                        fputs("--handgun-kills requires all, none or comma-separated enemy keys.\n",stderr);return 2;
                    }
                    handgun_cli_enemies|=bit;
                }
            }
        }
        else if (!wcscmp(argv[i], L"--character-shadows") && i + 1 < argc) {
            const wchar_t *value=argv[++i];
            if(!wcscmp(value,L"original"))shadow_override_value=recvx::CharacterShadows::Original;
            else if(!wcscmp(value,L"silhouette"))shadow_override_value=recvx::CharacterShadows::Silhouette;
            else {fputs("--character-shadows requires original/silhouette.\n",stderr);return 2;}
            shadow_override=true;
        }
        else if (!wcscmp(argv[i], L"--enhanced-lighting") && i+1<argc) {
            const auto *value=argv[++i];
            if(!wcscmp(value,L"on"))lighting_override=1;
            else if(!wcscmp(value,L"off"))lighting_override=0;
            else {fputs("--enhanced-lighting requires on/off.\n",stderr);return 2;}
        }
        else if (!wcscmp(argv[i], L"--lighting-quality") && i+1<argc) {
            const auto *value=argv[++i];
            if(!wcscmp(value,L"low"))lighting_quality_override=0;
            else if(!wcscmp(value,L"medium"))lighting_quality_override=1;
            else if(!wcscmp(value,L"high"))lighting_quality_override=2;
            else if(!wcscmp(value,L"ultra"))lighting_quality_override=3;
            else {fputs("--lighting-quality requires low/medium/high/ultra.\n",stderr);return 2;}
        }
        else if (!wcscmp(argv[i], L"--reduced-fog") && i + 1 < argc) {
            const wchar_t *value=argv[++i];
            if(!wcscmp(value,L"on") || !wcscmp(value,L"true"))fog_override=1;
            else if(!wcscmp(value,L"off") || !wcscmp(value,L"false"))fog_override=0;
            else {fputs("--reduced-fog requires on/off.\n",stderr);return 2;}
        }
#ifndef RECVX_DISTRIBUTION
#ifdef _DEBUG
        else if (!wcscmp(argv[i],L"--aim-debug") && i+1<argc) {
            const wchar_t *value=argv[++i];
            if(!wcscmp(value,L"on"))aim_debug_override=1;
            else if(!wcscmp(value,L"off"))aim_debug_override=0;
            else {fputs("--aim-debug requires on/off.\n",stderr);return 2;}
        }
#endif
        else if (!wcscmp(argv[i], L"--shadow-debug") && i + 1 < argc) {
            const wchar_t *value=argv[++i];
            if(!wcscmp(value,L"on") || !wcscmp(value,L"true"))shadow_debug_override_value=true;
            else if(!wcscmp(value,L"off") || !wcscmp(value,L"false"))shadow_debug_override_value=false;
            else {fputs("--shadow-debug requires on/off.\n",stderr);return 2;}
            shadow_debug_override=true;
        }
#endif
        else if(!wcscmp(argv[i],L"--mouse-sensitivity") && i+1<argc) {
            const wchar_t *value=argv[++i];
            if(!*value || wcslen(value)>3 || wcsspn(value,L"0123456789")!=wcslen(value))return 2;
            mouse_override=_wtoi(value);
            if(mouse_override<25 || mouse_override>300)return 2;
        }
        else if(!wcscmp(argv[i],L"--audio-output") && i+1<argc) {
            const wchar_t *mode=argv[++i];
            if(!_wcsicmp(mode,L"mono"))mono_override=1;
            else if(!_wcsicmp(mode,L"stereo"))mono_override=0;
            else {fputs("--audio-output requires stereo or mono\n",stderr);return 2;}
        }
        else if(!wcscmp(argv[i],L"--display-offset") && i+2<argc) {
            const auto offset=[](const wchar_t *value,int &out) {
                const auto *digits=value+(*value==L'-' || *value==L'+'?1:0);
                if(!*digits || wcslen(digits)>2 || wcsspn(digits,L"0123456789")!=wcslen(digits))return false;
                out=_wtoi(value);return out>=-10 && out<=10;
            };
            if(!offset(argv[i+1],offset_x_override) || !offset(argv[i+2],offset_y_override)) {
                fputs("--display-offset requires two integers in -10..10\n",stderr);return 2;
            }
            i+=2;offset_override=true;
        }
        else if(!wcscmp(argv[i],L"--pad-region") && i+1<argc)pad_region_override=argv[++i];
        else if(!wcscmp(argv[i],L"--bind") && i+1<argc)control_overrides.emplace_back(argv[++i]);
        else if(!wcscmp(argv[i],L"--flashlight-key") && i+1<argc)flashlight_key=argv[++i];
        else if((!wcscmp(argv[i],L"--modern-default-move") || !wcscmp(argv[i],L"--classic-default-move") ||
                 !wcscmp(argv[i],L"--classic-3d-default-move")) && i+1<argc) {
            int &movement=!wcscmp(argv[i],L"--modern-default-move") ? modern_move :
                !wcscmp(argv[i],L"--classic-3d-default-move") ? classic_3d_move : classic_move;
            const wchar_t *mode=argv[++i];
            if(!wcscmp(mode,L"walk"))movement=0;
            else if(!wcscmp(mode,L"run"))movement=1;
            else return 2;
        }
        else if((!wcscmp(argv[i],L"--modern-run") || !wcscmp(argv[i],L"--classic-run") ||
                 !wcscmp(argv[i],L"--classic-3d-run")) && i+1<argc) {
            int &toggle=!wcscmp(argv[i],L"--modern-run") ? modern_toggle :
                !wcscmp(argv[i],L"--classic-3d-run") ? classic_3d_toggle : classic_toggle;
            const wchar_t *mode=argv[++i];
            if(!wcscmp(mode,L"hold"))toggle=0;
            else if(!wcscmp(mode,L"toggle"))toggle=1;
            else return 2;
        }
        else if ((!wcscmp(argv[i],L"--vibration") || !wcscmp(argv[i],L"--adaptive-triggers") || !wcscmp(argv[i],L"--modern-saves") || !wcscmp(argv[i],L"--invincible") || !wcscmp(argv[i],L"--lock-hp") ||
                  !wcscmp(argv[i],L"--shoulder-view") || !wcscmp(argv[i],L"--infinite-ammo") ||
                  !wcscmp(argv[i],L"--infinite-healing")) && i+1<argc) {
            const wchar_t *key=argv[i];
            const wchar_t *value=argv[++i];
            int &option=!wcscmp(key,L"--vibration") ? vibration_override :
                !wcscmp(key,L"--adaptive-triggers") ? triggers_override :
                !wcscmp(key,L"--modern-saves") ? saves_override :
                !wcscmp(key,L"--shoulder-view") ? shoulder_override :
                !wcscmp(key,L"--invincible") ? invincible_override :
                !wcscmp(key,L"--infinite-healing") ? infinite_healing_override :
                !wcscmp(key,L"--lock-hp") ? lock_hp_override : infinite_ammo_override;
            if(!wcscmp(key,L"--lock-hp") && !wcscmp(value,L"full"))option=RECVX_HP_FULL;
            else if(!wcscmp(key,L"--lock-hp") && !wcscmp(value,L"caution"))option=RECVX_HP_CAUTION;
            else if(!wcscmp(key,L"--lock-hp") && !wcscmp(value,L"one"))option=RECVX_HP_ONE;
            else if(!wcscmp(value,L"on") || !wcscmp(value,L"true"))option=1;
            else if(!wcscmp(value,L"off") || !wcscmp(value,L"false"))option=0;
            else {fprintf(stderr,"%ls requires %s.\n",key,!wcscmp(key,L"--lock-hp")?"off/full/caution/one":"on/off");return 2;}
        }
        else if (!wcscmp(argv[i], L"--hunter-decapitation") && i+1<argc) {
            const wchar_t *value=argv[++i];
            if (!wcscmp(value,L"on") || !wcscmp(value,L"true")) hunter_decapitation_override=1;
            else if (!wcscmp(value,L"off") || !wcscmp(value,L"false")) hunter_decapitation_override=0;
            else { fputs("--hunter-decapitation requires on/off.\n",stderr); return 2; }
        }
        else if ((!wcscmp(argv[i], L"--hd-textures") || !wcscmp(argv[i], L"--hd-ui")) && i+1<argc) {
            const wchar_t *key=argv[i];
            int &target=!wcscmp(key,L"--hd-ui")?hd_ui_override:hd_textures_override;
            const wchar_t *value=argv[++i];
            if (!wcscmp(value,L"on") || !wcscmp(value,L"true")) target=1;
            else if (!wcscmp(value,L"off") || !wcscmp(value,L"false")) target=0;
            else { fprintf(stderr,"%ls requires on/off.\n",key); return 2; }
        }
        else if (!wcscmp(argv[i], L"--hd-movies") && i+1<argc) {
            const wchar_t *value=argv[++i];
            if (!wcscmp(value,L"on") || !wcscmp(value,L"true")) hd_movies_override=1;
            else if (!wcscmp(value,L"off") || !wcscmp(value,L"false")) hd_movies_override=0;
            else { fputs("--hd-movies requires on/off.\n",stderr); return 2; }
        }
        else if (!wcscmp(argv[i], L"--movie-focus") && i+1<argc) {
            const wchar_t *value=argv[++i];
            if (!wcscmp(value,L"on") || !wcscmp(value,L"true")) movie_focus_override=1;
            else if (!wcscmp(value,L"off") || !wcscmp(value,L"false")) movie_focus_override=0;
            else { fputs("--movie-focus requires on/off.\n",stderr); return 2; }
        }
        else if (!wcscmp(argv[i], L"--aspect"))
        {
            if(aspect_override>=0 || ++i>=argc ||
               (wcscmp(argv[i],L"16:9") && wcscmp(argv[i],L"4:3"))) {
                fputs("--aspect requires 16:9 or 4:3, once.\n",stderr);return 2;
            }
            aspect_override=!wcscmp(argv[i],L"16:9")?1:0;
        }
        else if (!wcscmp(argv[i], L"--language"))
        {
            std::string code;
            if (i + 1 < argc) {
                for (const wchar_t *ch = argv[++i]; *ch; ++ch) {
                    if (*ch > 127) { code.clear(); break; }
                    code.push_back(static_cast<char>(*ch));
                }
            }
            if (language_override || code.empty() || !recvx_ui_language_parse(code, requested_language)) {
                fputs("--language requires one of auto, en, zh-CN, ja, zh-TW, fr, de, es, ru, ko, it, pt-BR, pl, tr, uk, es-419, pt-PT, cs, ar.\n", stderr);
                return 2;
            }
            language_override = true;
        }
        else if (!wcscmp(argv[i], L"--subtitles") && i + 1 < argc)
        {
            const wchar_t *value = argv[++i];
            if (!wcscmp(value, L"auto"))
                subtitle_override_value = RecvxSubtitleMode::Automatic;
            else if (!wcscmp(value, L"on") || !wcscmp(value, L"true"))
                subtitle_override_value = RecvxSubtitleMode::On;
            else if (!wcscmp(value, L"off") || !wcscmp(value, L"false"))
                subtitle_override_value = RecvxSubtitleMode::Off;
            else
            {
                fputs("--subtitles requires auto/on/off (or true/false).\n", stderr);
                return 2;
            }
            subtitle_override = true;
        }
#ifndef RECVX_DISTRIBUTION
        else if (!wcscmp(argv[i], L"--input-trace"))
            input_trace = true;
#endif
#endif
#ifdef RECVX_TITLE_STATE
#ifndef RECVX_DISTRIBUTION
        else if (!wcscmp(argv[i], L"--title-state"))
            title_compose = original_title = true;
        else if (!wcscmp(argv[i], L"--startup-flow"))
            title_compose = original_title = startup_flow = true;
#endif
        else if (!wcscmp(argv[i], L"--claire-costume")) {
            if (i + 1 < argc && !wcscmp(argv[i + 1], L"auto")) claire_costume_override = -1;
            else if (i + 1 < argc && !wcscmp(argv[i + 1], L"default")) claire_costume_override = 0;
            else if (i + 1 < argc && !wcscmp(argv[i + 1], L"alternate")) claire_costume_override = 1;
            else {
                fputs("--claire-costume requires auto, default or alternate.\n", stderr);
                return 2;
            }
            ++i;
        }
        else if (!wcscmp(argv[i], L"--player-appearance")) {
            std::string name;
            if (i + 1 < argc) {
                for (const wchar_t *ch = argv[i + 1]; *ch; ++ch) {
                    if (*ch > 127) { name.clear(); break; }
                    name.push_back(static_cast<char>(*ch));
                }
            }
            if (!recvx_player_appearance_parse(name.c_str(), &player_appearance)) {
                fputs("Invalid --player-appearance value. See --help for supported appearances.\n", stderr);
                return 2;
            }
#ifdef RECVX_INPUT
            player_appearance_override = true;
#endif
            ++i;
        }
#ifndef RECVX_DISTRIBUTION
        else if (!wcscmp(argv[i], L"--door-room-smoke"))
            door_room_smoke = true;
        else if (!wcscmp(argv[i], L"--goto") && i + 1 < argc) {
            unsigned stage = 0, room = 0, position = 0;
            const wchar_t *value = argv[++i];
            const int fields = swscanf_s(value, L"%u:%u:%u", &stage, &room, &position);
            if (fields < 2 || stage > 9u || room > 99u || position > 255u) {
                fputs("--goto requires stage:room[:position] with stage 0..9, room 0..99, a valid room POS.\n", stderr);
                return 2;
            }
            goto_stage = int(stage); goto_room = int(room); goto_position = int(position);
            goto_case = recvx_room_directory_find(stage, room, 0u);
            if (goto_case < 0)
                for (unsigned candidate = 1; candidate < 10u && goto_case < 0; ++candidate)
                    goto_case = recvx_room_directory_find(stage, room, candidate);
            if (goto_case < 0) {
                fputs("--goto target is not in the pinned room directory.\n", stderr);
                return 2;
            }
            if (!recvx_room_travel_visible(unsigned(goto_case))) {
                fputs("--goto target is hidden from room travel in this mode.\n", stderr);
                return 2;
            }
            if (position >= recvx_room_route(unsigned(goto_case))->positions) {
                fputs("--goto requires an existing POS in the selected room.\n", stderr);
                return 2;
            }
            goto_case = recvx_room_directory_entry(unsigned(goto_case))->room_case;
        }
        else if (!wcscmp(argv[i], L"--load-state") && i + 1 < argc) {
            load_state=argv[++i];
            if (wcscmp(load_state,L"latest") &&
                !(load_state[0]>=L'0' && load_state[0]<=L'9' && !load_state[1])) {
                fputs("--load-state requires one slot 0..9 or latest.\n",stderr);return 2;
            }
            title_compose=original_title=startup_flow=true;
        }
#endif
        else if (!wcscmp(argv[i], L"--state-dir") && i + 1 < argc)
            state_directory=argv[++i];
        else if ((!wcscmp(argv[i], L"--autosave") || !wcscmp(argv[i], L"--state-protect-auto")) && i + 1 < argc) {
            int &value=!wcscmp(argv[i], L"--autosave") ? state_autosave : state_protect;
            const wchar_t *word=argv[++i];
            if (!wcscmp(word,L"on") || !wcscmp(word,L"true"))value=1;
            else if (!wcscmp(word,L"off") || !wcscmp(word,L"false"))value=0;
            else {fputs("State boolean overrides require on/off.\n",stderr);return 2;}
        }
#ifndef RECVX_DISTRIBUTION
        else if (!wcscmp(argv[i], L"--startup-sequence"))
            startup_sequence = true;
        else if (!wcscmp(argv[i], L"--skip-movie"))
            skip_movie = true;
        else if (!wcscmp(argv[i], L"--auto-new-game"))
            auto_new_game = true;
        else if (!wcscmp(argv[i], L"--no-required-dialog"))
            no_required_dialog = true;
        else if (!wcscmp(argv[i], L"--movie") && i + 1 < argc)
            movie_override = argv[++i];
        else if (!wcscmp(argv[i], L"--movie-audio") && i + 1 < argc)
            movie_audio_override = argv[++i];
        else if (!wcscmp(argv[i], L"--movie-number") && i + 1 < argc)
        {
            wchar_t *end = nullptr;
            const unsigned long parsed = wcstoul(argv[++i], &end, 10);
            if (!end || *end || parsed > 999)
            {
                fputs("--movie-number requires an integer from 0 to 999.\n", stderr);
                return 2;
            }
            movie_number = static_cast<unsigned>(parsed);
        }
        else if ((!wcscmp(argv[i], L"--card0") || !wcscmp(argv[i], L"--card1")) && i + 1 < argc)
        {
            const unsigned port = argv[i][6] == L'0' ? 0u : 1u;
            card_directories[port] = argv[++i];
        }
#endif
#endif
        else
        {
            fprintf(stderr, "Unsupported argument in this build: %ls\n", argv[i]);
            return 2;
        }
    }
#ifndef RECVX_DISTRIBUTION
    if(console_log && runtime_log_path) {fputs("--log-file and --console-log are mutually exclusive\n",stderr);return 2;}
#endif
#ifdef RECVX_TITLE_STATE
    recvx_fault_bind(smoke,native_fault_record);
#endif
#ifndef RECVX_DISTRIBUTION
    if(!native_runtime_log(runtime_log_path,console_log,false))return 2;
    native_log_executable_identity();
#endif
#ifdef RECVX_TITLE_STATE
    if (saves_override==0 && (load_state || state_autosave==1)) {
        fputs("--modern-saves off conflicts with --load-state or --autosave on.\n",stderr);return 2;
    }
    if (load_state && (smoke || startup_sequence || auto_new_game)) {
        fputs("--load-state cannot be combined with smoke/startup-sequence/auto-new-game.\n",stderr);return 2;
    }
    if(door_room_smoke && (!startup_flow || !smoke)) {
        fputs("--door-room-smoke requires --startup-flow --smoke\n",stderr);
        return 2;
    }
#endif
#ifdef RECVX_INPUT
    std::filesystem::path config_path;
    if (config_argument)
        config_path = config_argument;
    else
    {
        wchar_t executable[32768];
        DWORD length = GetModuleFileNameW(nullptr, executable, 32768);
        if (!length || length >= 32768)
            return 1;
        auto parent = std::filesystem::path(executable).parent_path();
#ifdef RECVX_DISTRIBUTION
        config_path=parent / "config.ini";
        if(!std::filesystem::exists(config_path))config_path.clear();
#else
        for (unsigned i = 0; i < 8 && !parent.empty(); ++i)
        {
            auto candidate = parent / "config.ini";
            if (!std::filesystem::exists(candidate)) candidate = parent / "source/runtime/config.ini";
            if (!std::filesystem::exists(candidate)) candidate = parent / "native/config/default.ini";
            if (!std::filesystem::exists(candidate)) candidate = parent / "source/private/native/config/default.ini";
            if (std::filesystem::exists(candidate))
            {
                config_path = candidate;
                break;
            }
            if (parent == parent.parent_path())
                break;
            parent = parent.parent_path();
        }
#endif
    }
    std::string config_error;
    if (!RecvxHostConsole::load_config(config_path,assignments,keyboard,launch_settings,config_error))
    {
        fprintf(stderr, "Configuration: %s\n", config_error.c_str());
        return 2;
    }
    if(flashlight_key && !recvx_flashlight_key_override(keyboard,flashlight_key)) {
        fputs("Invalid or conflicting --flashlight-key\n",stderr);
        return 2;
    }
    if(pad_region_override) {
        const char *region=!_wcsicmp(pad_region_override,L"auto")?"auto":
            !_wcsicmp(pad_region_override,L"jp")?"jp":!_wcsicmp(pad_region_override,L"us")?"us":"";
        if(!recvx_pad_region(keyboard,region)) {
            fputs("--pad-region requires auto, jp or us\n",stderr);
            return 2;
        }
    }
    for(const auto &assignment:control_overrides)if(!recvx_bind(keyboard,assignment)) {
        fputs("Invalid --bind profile.action=value or reserved host key\n",stderr);
        return 2;
    }
    if(!control_overrides.empty() && !recvx_pad_region(keyboard,keyboard.pad_region)) {
        fputs("Conflicting pad menu defaults and --bind overrides\n",stderr);
        return 2;
    }
    if(handgun_cli) {keyboard.handgun_kill_all=handgun_cli_all;keyboard.handgun_kill_enemies=handgun_cli_enemies;}
#ifdef RECVX_TITLE_STATE
    if (player_appearance_override) keyboard.player_appearance = player_appearance;
    else player_appearance = keyboard.player_appearance;
#endif
    if(lighting_override>=0)keyboard.enhanced_lighting=lighting_override!=0;
    if(lighting_quality_override>=0)keyboard.lighting_quality=unsigned(lighting_quality_override);
    if (fog_override>=0)keyboard.reduced_fog=fog_override!=0;
    if (shadow_override)keyboard.graphics.character_shadows=shadow_override_value;
    if (shadow_debug_override)keyboard.shadow_lighting_debug=shadow_debug_override_value;
#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)
    if(aim_debug_override>=0) {
        keyboard.aim_debug=aim_debug_override!=0;
        launch_settings["debug.aim_ray"]=keyboard.aim_debug?"true":"false";
    }
#endif
    if (language_override) keyboard.language = requested_language;
    if(hd_ui_override>=0) {
        keyboard.hd_ui=hd_ui_override!=0;
        launch_settings["textures.hd_ui"]=keyboard.hd_ui?"true":"false";
    }
    if(aspect_override>=0)recvx_select_aspect(keyboard,aspect_override!=0);
#ifdef RECVX_TITLE_STATE
    // A missing optional axe must not expose an invisible pickup. Existing
    // saves still keep their variant word and can use the stock item views.
    recvx_room_axe_assets(recvx::art::axe_mesh()!=nullptr);
    keyboard.wide_available=recvx::art::initialize_ui_art(keyboard.hd_ui);
    if(keyboard.wide_aspect && !keyboard.wide_available) {
        recvx_select_aspect(keyboard,false);
        fprintf(stderr,"Native display: HD interface disabled or unavailable, using 4:3 %ux%u for this session\n",
            keyboard.graphics.internal_width,keyboard.graphics.internal_height);
    }
#endif
    if (subtitle_override)
        keyboard.subtitles = subtitle_override_value;
    if (hd_textures_override>=0) {
        keyboard.graphics.hd_textures=hd_textures_override!=0;
        launch_settings["textures.hd"]=keyboard.graphics.hd_textures?"true":"false";
    }
    if (hd_movies_override>=0) keyboard.hd_movies=hd_movies_override!=0;
    if (movie_focus_override>=0) keyboard.graphics.post.movie_focus=movie_focus_override!=0;
    if (hunter_decapitation_override>=0) keyboard.hunter_decapitation=hunter_decapitation_override!=0;
    if (invincible_override>=0) keyboard.invincible=invincible_override!=0;
    if (lock_hp_override>=0) keyboard.lock_hp=static_cast<RecvxHpProtection>(lock_hp_override);
    if(mouse_override)keyboard.mouse_sensitivity=unsigned(mouse_override);
    if(modern_move>=0)keyboard.modern_default_run=modern_move!=0;
    if(classic_move>=0)keyboard.classic_default_run=classic_move!=0;
    if(classic_3d_move>=0)keyboard.classic_3d_default_run=classic_3d_move!=0;
    if(classic_3d_toggle>=0)keyboard.classic_3d_run_toggle=classic_3d_toggle!=0;
    if(modern_toggle>=0)keyboard.modern_run_toggle=modern_toggle!=0;
    if(classic_toggle>=0)keyboard.classic_run_toggle=classic_toggle!=0;
    if(triggers_override>=0)keyboard.adaptive_triggers=triggers_override!=0;
    if(mono_override>=0)keyboard.mono_output=mono_override!=0;
    if(vibration_override>=0)keyboard.pad_vibration=vibration_override!=0;
    if(offset_override) {
        keyboard.display_offset_x=offset_x_override;
        keyboard.display_offset_y=offset_y_override;
    }
    if(saves_override>=0)keyboard.modern_saves=saves_override!=0;
    if(terminal_override>=0)keyboard.terminal_keyboard=terminal_override!=0;
    if(cutscenes_override>=0)keyboard.auto_skip_cutscenes=cutscenes_override!=0;
    if(intro_override>=0)keyboard.skip_intro=intro_override!=0;
    if(quick_override>=0)keyboard.quick_weapons=quick_override!=0;
    if(timer_override>=0)keyboard.speedrun_timer=timer_override!=0;
    if(speedrun_link_override>=0)keyboard.speedrun_link=speedrun_link_override!=0;
    if(!speedrun_layout_override.empty())keyboard.speedrun_layout=speedrun_layout_override;
    if(!speedrun_route_override.empty())keyboard.speedrun_route=speedrun_route_override;
    if(!speedrun_position_override.empty())keyboard.speedrun_position=speedrun_position_override;
    if(!speedrun_opacity_override.empty())keyboard.speedrun_opacity=speedrun_opacity_override;
    if(steve_override>=0)keyboard.dc_steve=steve_override!=0;
    if(wesker_override>=0)keyboard.dc_wesker=wesker_override!=0;
    if(duel_override>=0)keyboard.dc_duel=duel_override!=0;
    for(unsigned role=0;role<recvx_wii_count;++role)
        if(wii_cast.variant[role]!=3u)keyboard.wii_cast[role]=wii_cast.variant[role];
#ifdef RECVX_TITLE_STATE
    if(claire_costume_override!=-2)keyboard.claire_costume=claire_costume_override;
    if(saves_override<0 && launch_settings.count("gameplay.modern_saves") &&
       !keyboard.modern_saves && (load_state || state_autosave==1)) {
        fputs("gameplay.modern_saves=false conflicts with --load-state or --autosave on.\n",stderr);
        return 2;
    }
    if(state_directory && *state_directory)keyboard.states.directory=state_directory;
    if(state_autosave>=0)keyboard.states.autosave=state_autosave!=0;
    if(state_protect>=0)keyboard.states.protect_auto=state_protect!=0;
    if(load_state || state_autosave==1)keyboard.modern_saves=true;
#endif
    apply_extra_assets(keyboard);
    if (shoulder_override>=0) keyboard.shoulder_view=shoulder_override!=0;
    if (infinite_healing_override>=0) keyboard.infinite_healing=infinite_healing_override!=0;
    if (infinite_ammo_override>=0) keyboard.infinite_ammo=infinite_ammo_override!=0;
#ifndef RECVX_DISTRIBUTION
    if (!config_path.empty())
        fprintf(stderr, "Native config: %ls\n", config_path.c_str());
    else
        fputs("Native config: built-in defaults\n", stderr);
#endif
    recvx_ui_language_set(keyboard.language);
#ifdef RECVX_MOVIE_DECODER
    apply_movie_selection(keyboard.hd_movies);
#endif
    recvx_ui_subtitles_set(keyboard.subtitles);
    if(!recvx_ui_fonts_set(keyboard.fonts))return 2;
    if(!recvx_game_text_load(keyboard.text_catalog))return 2;
#ifdef RECVX_TITLE_STATE
    recvx_actor_set_handgun_kills(keyboard.handgun_kill_all,keyboard.handgun_kill_enemies);
#ifndef RECVX_DISTRIBUTION
    fprintf(stderr,"Native handgun kill policy: global=%u species_mask=0x%08x\n",
        unsigned(keyboard.handgun_kill_all),keyboard.handgun_kill_enemies);
#endif
    recvx_actor_set_random_headshots(keyboard.handgun_random_headshot);
#ifndef RECVX_DISTRIBUTION
    fprintf(stderr,"Native configured critical option: handgun_random_headshot=%u\n",unsigned(keyboard.handgun_random_headshot));
#endif
    recvx_actor_set_head_gore(keyboard.head_gore);
    recvx_actor_set_hunter_decapitation(keyboard.hunter_decapitation);
    recvx_actor_set_player_tests(keyboard.invincible,keyboard.lock_hp,keyboard.infinite_ammo,keyboard.infinite_healing);
    recvx_monitor_set_door_skip_always(keyboard.door_skip_mode);
    recvx_monitor_set_shoulder_view(keyboard.shoulder_view);
    recvx_monitor_set_auto_shoulder_swap(keyboard.auto_shoulder_swap);
#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)
    recvx_monitor_set_aim_debug(keyboard.aim_debug);
#endif
    recvx_monitor_enemy_hud_enabled(keyboard.enemy_health!="off" || keyboard.enemy_damage_numbers);
#ifndef RECVX_DISTRIBUTION
    fprintf(stderr,"Native shoulder view: enabled=%u key=0x%02x origin=%s\n",
        unsigned(keyboard.shoulder_view),keyboard.host_keys[unsigned(RecvxHostAction::ShoulderView)],
        shoulder_override>=0 ? "command-line" : "ini-or-defaults");
    fprintf(stderr,"Native configured options: fps_overlay=%u auto_skip_doors=%d handgun_kills_all=%u head_gore=%u hunter_decapitation=%u subtitles=%u hotkeys=0x%02x/0x%02x/0x%02x/0x%02x origin=ini-or-defaults\n",
        unsigned(keyboard.fps_overlay),keyboard.door_skip_mode,
        unsigned(keyboard.handgun_kill_all),unsigned(keyboard.head_gore),unsigned(keyboard.hunter_decapitation),unsigned(recvx_ui_subtitles_enabled()),
        keyboard.host_keys[0],keyboard.host_keys[1],keyboard.host_keys[2],keyboard.host_keys[3]);
#endif
#endif
#endif
#ifdef RECVX_TITLE_STATE
#ifndef RECVX_INPUT
    recvx_monitor_set_claire_costume_override(claire_costume_override);
#endif
    recvx_monitor_set_player_appearance(player_appearance);
    recvx_card_reset();
    for (unsigned port = 0; port < 2; ++port)
        if (card_directories[port] &&
            (!original_title || !recvx_card_mount(port, card_directories[port])))
        {
            fputs("Card query mount requires --title-state and an existing regular directory.\n",
                  stderr);
            return 2;
        }
    if (original_title && (input_trace || fade_cycle))
    {
        fputs("Title state owns input/fade; separate diagnostic flags cannot be combined.\n",
              stderr);
        return 2;
    }
#endif
    RecvxDisc disc = {};
    RecvxImage images[2] = {};
    char fingerprint[65];
#ifndef RECVX_DISTRIBUTION
    const bool bundled_game=argc<2;
#endif
    const auto game = bundled_game ? recvx::paths::executable_dir()/L"game" : std::filesystem::path(argv[1]);
    bool loaded = recvx_disc_open(&disc, game.c_str()) && recvx_verify_us_baseline(&disc, fingerprint);
#ifndef RECVX_AFS_ORIGINAL_WRAPPERS
    RecvxAfs afs = {};
    RecvxRange adv = {}, title = {};
    loaded = loaded && recvx_disc_find(&disc, "ADV.AFS", &adv) &&
             recvx_afs_open(&disc, adv, &afs) && recvx_afs_entry(&disc, &afs, 2, &title) &&
             recvx_title_decode(&disc, title, 0, &images[0]) &&
             recvx_title_decode(&disc, title, 2, &images[1]);
#endif
    if (!loaded)
        fprintf(stderr, "Content: %s\n", disc.error);
    int result = 1;
    if (loaded)
    {
        WindowState state;
        state.input_trace = input_trace;
#ifdef RECVX_TITLE_STATE
        if (load_state)state.startup_state=load_state;
#endif
#ifdef RECVX_INPUT
        state.keyboard = keyboard;
#ifdef RECVX_TITLE_STATE
        if(recvx_pcm_native_output(keyboard.mono_output?1:0)) {
            fputs("Native audio output initialization failed\n",stderr);return 2;
        }
        recvx_title_vibration_enable(keyboard.pad_vibration?1:0);
#endif
        state.debug_fps = keyboard.fps_overlay;
        state.door_skip_mode = keyboard.door_skip_mode;
        if(!state.console.initialize(config_path,keyboard,launch_settings)) {fputs("Console INI initialization failed\n",stderr);return 2;}
#endif
        const HINSTANCE instance = GetModuleHandleW(nullptr);
        WNDCLASSW cls = {};
        cls.lpfnWndProc = window_proc;
        cls.hInstance = instance;
        cls.hIcon = LoadIconW(instance,MAKEINTRESOURCEW(RECVX_ICON_VERONICA));
        cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        cls.lpszClassName = L"RecvxResourcePreview";
        if (RegisterClassW(&cls))
        {
            HWND window = CreateWindowExW(
                0, cls.lpszClassName,
                recvx_native_window_title(),
                WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 1024, 512, nullptr, nullptr,
                instance, &state);
            // Commands use ASCII keys/values. Keep this HWND's IME detached so
            // physical game keys and console commands share predictable input;
            // localized help/output remains Unicode. System IME is untouched.
            state.icons.set(window,RECVX_ICON_VERONICA);
            if (window) ImmAssociateContext(window, nullptr);
            bool display_ok = window != nullptr;
#ifdef RECVX_INPUT
            state.display.force_windowed=smoke;
            if(display_ok)display_ok=apply_window_display(window,state);
            fprintf(stderr,"Native display: mode=%s configured=%ux%u client=%ux%u internal=640x480\n",
                keyboard.fullscreen && !smoke?"borderless-fullscreen":"windowed",
                keyboard.width,keyboard.height,state.width,state.height);
#else
            if (display_ok) display_ok=resize_client(window,title_compose?640:1024,title_compose?480:512);
#endif
            if (display_ok)
            {
#ifdef RECVX_INPUT
                if (input_trace)
                {
                    recvx_pad_reset();
                    if (!SetTimer(window, 1, 33, nullptr))
                    {
                        fputs("Input diagnostic timer failed\n", stderr);
                        state.input_failed = true;
                    }
                    puts("XInput user 0 diagnostic: 33ms coalesced samples; no Title state "
                         "updates.");
                }
#endif
#ifdef RECVX_TITLE_DRAW
#ifdef RECVX_TITLE_STATE
                if (startup_sequence)
                    result = run_startup_sequence(window, native_graphics_options(state), disc, smoke, skip_movie || state.keyboard.skip_intro, movie_override,
                                                  movie_audio_override, movie_number) ? 0 : 1;
                else if (original_title)
                    result = run_original_title(window, state, disc, game, warp, smoke, skip_movie,
                                                movie_override, movie_audio_override, startup_flow,
                                                auto_new_game, no_required_dialog, door_room_smoke);
                else
#endif
                    if (title_compose)
                    result = run_title(window, state, disc, images, warp, smoke, fade_cycle);
                else
#endif
                    result = run(window, state, disc, images, warp, smoke);
#ifdef RECVX_INPUT
                if (input_trace)
                {
                    KillTimer(window, 1);
                    recvx_pad_tick(nullptr, 0);
                    printf("input_samples=%u input_failed=%s\n", state.input_ticks,
                           state.input_failed ? "true" : "false");
                    if (state.input_failed || (smoke && !state.input_ticks))
                        result = 1;
                }
#endif
            }
            if (window && IsWindow(window))
                DestroyWindow(window);
            UnregisterClassW(cls.lpszClassName, instance);
        }
        if (result)
            fprintf(stderr, "Window/preview failed (Win32 error %lu)\n", GetLastError());
    }
    for (auto &image : images)
        recvx_image_free(&image);
    recvx_disc_close(&disc);
    return result;
}

int wmain(int argc, wchar_t **argv)
{
    const int result=native_application(argc,argv);
    return result;
}
