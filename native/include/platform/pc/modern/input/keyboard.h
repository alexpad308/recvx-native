#pragma once
#include "platform/pc/modern/input/input.h"
#include "versions/ps2/runtime/player_health.h"
#include <array>
#include <string>
#include "platform/pc/modern/input/controls.h"
#include "versions/ps2/runtime/handgun_kills.h"
#include "versions/ps2/runtime/player_appearance.h"
#include "platform/pc/modern/app/ui_text.h"

enum class RecvxHostAction : unsigned { FpsOverlay, DoorSkip, HandgunHeadshots, HeadGore, ShoulderView, HdTextures, Count };
inline constexpr const char *recvx_host_actions[]={"fps_overlay","door_skip","handgun_headshots","head_gore","shoulder_view","hd_textures"};

// Host state commands are requests. The main thread accepts them between task scans.
struct RecvxStateCommand {
    enum class Kind { Save, Load, Select, Previous, Next, List, Info, History };
    Kind kind = Kind::List;
    int slot = -1; // -1 means the selected slot; latest selects the newest automatic slot.
    bool latest = false;
};
enum RecvxStateModifiers : unsigned { RecvxStateShift = 1u, RecvxStateCtrl = 2u, RecvxStateAlt = 4u,
    RecvxStateRCtrl = 8u, RecvxStateRAlt = 16u, RecvxStateModifierCount = 32u };
struct RecvxStateBinding {
    unsigned key = 0, modifiers = 0;
};
inline constexpr const char *recvx_history_limits[]={"3","10","30","100","unlimited"};
struct RecvxStateConfig {
    std::string history_limit="10";
    RecvxStateBinding history_key{VK_F2,0};
    bool autosave = true, protect_auto = true, autosave_overlay = true;
    std::wstring directory = L"source/runtime/saves/states";
    RecvxStateBinding load[10], save[10];
    RecvxStateBinding previous{VK_OEM_MINUS, 0}, next{VK_OEM_PLUS, 0};
    RecvxStateBinding save_current{VK_F7, 0}, load_current{VK_F8, 0};
};

inline constexpr const char *recvx_speedrun_layout_values[]={"compact","full","window","both"};
inline constexpr const char *recvx_enemy_health_values[]={"off","always","damaged"};
inline constexpr const char *recvx_enemy_health_style_values[]={"both","bar","number"};
inline constexpr const char *recvx_speedrun_route_values[]={"chapters","boss","any","any-ds","rocket","rocket-ds","knife","knife-ds","srank","srank-ds","srank-glitch","rooms","custom"};
inline constexpr const char *recvx_speedrun_position_values[]={"right","left"};
inline constexpr const char *recvx_speedrun_opacity_values[]={"90","100","75","60","45"};
template<size_t Count>
inline bool recvx_timer_value(const char *const (&choices)[Count],const std::string &value) {
    for(const char *choice:choices)if(value==choice)return true;
    return false;
}

inline constexpr const char *recvx_jacket_keys[]={
    "gameplay.jacket_claire","gameplay.jacket_chris","gameplay.jacket_steve"
};
using RecvxJackets=std::array<int,sizeof(recvx_jacket_keys)/sizeof(recvx_jacket_keys[0])>;
inline constexpr RecvxJackets recvx_story_jackets{-1,-1,-1};
inline constexpr const char *recvx_npc_keys[]={
    "gameplay.npc_steve","gameplay.npc_claire","gameplay.npc_alfred",
    "gameplay.npc_alexia","gameplay.npc_rodrigo","gameplay.npc_wesker",
    "gameplay.npc_chris","gameplay.npc_alexia_form"
};
static_assert(sizeof(recvx_npc_keys)/sizeof(recvx_npc_keys[0])==RECVX_NPC_COUNT);
using RecvxStoryCast=std::array<RecvxPlayerAppearance,RECVX_NPC_COUNT>;

inline constexpr const char *recvx_wii_keys[]={
    "gameplay.wii_claire","gameplay.wii_chris","gameplay.wii_steve",
    "gameplay.wii_alfred","gameplay.wii_alexia","gameplay.wii_alexia_form"
};
inline constexpr unsigned recvx_wii_count=sizeof(recvx_wii_keys)/sizeof(recvx_wii_keys[0]);

struct RecvxKeyboardConfig
{
    bool enabled = true;
    std::array<RecvxLayout,4> controls{};
    // Only inherited bindings follow a change of regional defaults.
    std::string pad_region="auto";
    std::array<std::array<bool,recvx_control_count>,4> custom_controls{};
    RecvxStateConfig states;
    RecvxControllerConfig controller = recvx_controller_defaults();
    unsigned keys[16][4] = {};
    unsigned shoulder_keys[16][4] = {};
    unsigned shoulder_reload[4] = {};
    unsigned shoulder_flashlight[4] = {};
    // PC-only action, never composed into the original Pad packet.
    unsigned soft_reset[4] = {VK_F9};
    // Host-only toggles. These keys never enter the source Pad packet.
    unsigned host_keys[unsigned(RecvxHostAction::Count)] = {VK_F3, VK_F4, VK_F5, VK_F6, VK_F10, VK_F11};
    bool shoulder_view = false;
    bool auto_shoulder_swap = true;
    bool adaptive_triggers=true;
    bool pad_vibration=true;
    unsigned mouse_sensitivity=125;
    bool mouse_invert_x=false,mouse_invert_y=false;
    bool stick_move_invert_x=false,stick_move_invert_y=false;
    bool stick_look_invert_x=false,stick_look_invert_y=false;
    bool classic_run_toggle=false,modern_run_toggle=true,modern_saves=false;
    bool classic_default_run=false,modern_default_run=false;
    bool classic_3d_default_run=true,classic_3d_run_toggle=true;
    bool terminal_keyboard=true, auto_skip_cutscenes=false, skip_intro=false;
    bool quick_weapons=true, speedrun_timer=false;
    bool speedrun_link=false;
    std::string speedrun_layout="compact";
    std::string enemy_health="off";
    std::string enemy_health_style="both";
    bool enemy_damage_numbers=false;
    std::string speedrun_route="chapters";
    std::string speedrun_position="right";
    std::string speedrun_opacity="90";
    bool dc_steve=false, dc_wesker=false;
    bool dc_duel=false;
    int claire_costume=-1;
    std::array<unsigned,recvx_wii_count> wii_cast{};
    int door_skip_mode = 0; // -1 disabled, 0 manual, 1 automatic
    bool fps_overlay = false, shadow_lighting_debug = false;
    bool aim_debug = false;
    bool reduced_fog = true;
    bool enhanced_lighting = true;
    unsigned lighting_quality = 1;
    bool handgun_kill_all = true, head_gore = true;
    bool hunter_decapitation = true;
    unsigned handgun_kill_enemies = 0; // Independent switches, masked by kill_all.
    bool handgun_random_headshot = true;
    bool invincible = false, infinite_ammo = false, infinite_healing = false;
    RecvxHpProtection lock_hp = RECVX_HP_OFF;
    RecvxStoryCast npc_appearance{};
    RecvxJackets jackets=recvx_story_jackets;
    RecvxPlayerAppearance player_appearance = RECVX_PLAYER_APPEARANCE_ORIGINAL;
    recvx::GraphicsOptions graphics;
    unsigned width = 1920, height = 1080;
    bool wide_aspect = true;
    bool hd_ui = true; // Select replacement artwork before the startup aspect check.
    bool wide_available = true; // Session capability, never serialized.
    bool fullscreen = false; // Borderless desktop fullscreen; no display-mode switch.
    // Host presentation cadence only. PS2 gameplay/input/audio remain 30 Hz.
    // Zero means unlimited presentation (the desktop/compositor remains the
    // only external limiter); otherwise the renderer submits at this rate.
    unsigned render_fps = 0;
    int display_offset_x=0,display_offset_y=0;
    bool mono_output=false;
    RecvxUiLanguage language = RecvxUiLanguage::Automatic;
    // Dialogue/narration subtitle presentation. Defaults to enabled; the
    // subtitle owner may suppress only its own overlay when this is false.
    RecvxSubtitleMode subtitles = RecvxSubtitleMode::Automatic;
    bool hd_movies = true; // Select replacements on the next movie request.
    RecvxUiFonts fonts;
    std::wstring text_catalog;
    int fps_row = -1, input_row = 0;
};

// Stable local categories used by PB files, splits and snapshot metadata.
// A category difference alone does not disqualify a continuous run.
enum RecvxRunReason : unsigned {
    RecvxRunModern=1,RecvxRunView=2,RecvxRunLook=4,RecvxRunBoost=8,
    RecvxRunCrit=16,RecvxRunGod=32,RecvxRunHealth=64,RecvxRunAmmo=128,
    RecvxRunQuick=256,RecvxRunContinue=512,RecvxRunTravel=1024,RecvxRunHealing=2048
};
inline constexpr unsigned recvx_run_restrictions(unsigned reasons)
{
    // Ignore only known preferences. Mixed views, loads, practice and all
    // assists stay latched, including any future unclassified reason.
    constexpr unsigned preferences=RecvxRunModern|RecvxRunView|RecvxRunLook|RecvxRunCrit|RecvxRunQuick;
    return reasons&~preferences;
}
inline unsigned recvx_run_rules(const RecvxKeyboardConfig &c,int /*mode*/,int shoulder=-1)
{
    unsigned mask=0;
    if(c.modern_saves)mask|=RecvxRunModern;
    if(shoulder<0?c.shoulder_view:shoulder!=0)mask|=RecvxRunView;
    if(c.player_appearance!=RECVX_PLAYER_APPEARANCE_ORIGINAL)mask|=RecvxRunLook;
    if(c.handgun_kill_all || c.handgun_kill_enemies)mask|=RecvxRunBoost;
    if(!c.handgun_random_headshot)mask|=RecvxRunCrit;
    if(c.invincible)mask|=RecvxRunGod;
    if(c.lock_hp!=RECVX_HP_OFF)mask|=RecvxRunHealth;
    if(c.infinite_ammo)mask|=RecvxRunAmmo;
    if(c.infinite_healing)mask|=RecvxRunHealing;
    return mask;
}

RecvxKeyboardConfig recvx_keyboard_defaults();
// Both menu drafts and console edits project the pair with the INI preset parser.
bool recvx_render_size(const std::string &value,unsigned &width,unsigned &height);
bool recvx_render_wide(unsigned width,unsigned height);
unsigned recvx_aspect_width(bool wide,unsigned height);
void recvx_select_aspect(RecvxKeyboardConfig &config,bool wide);
bool recvx_keyboard_load(const wchar_t *path, RecvxKeyboardConfig &config, std::string &error);
// Same full-document validation for console edits; relative resources still
// resolve against the active INI directory. No temporary file or device writes.
bool recvx_keyboard_load_text(const std::string &text, const wchar_t *path,
    RecvxKeyboardConfig &config, std::string &error);
// Returns Count for an unbound/non-host key. None disables a host binding.
RecvxHostAction recvx_keyboard_host_action(const RecvxKeyboardConfig &config, unsigned key);
// Composition seam: original PS2 packet bytes remain the game-facing contract;
// mapped keyboard edges also update the host-only last-input notification.
void recvx_keyboard_merge(const RecvxKeyboardConfig &config, const bool (&down)[256], bool focused,
                          uint8_t (&packet)[32], int &connected, bool shoulder=false);
bool recvx_host_input_sample(const RecvxKeyboardConfig &config, bool focused, uint8_t (&packet)[32],
                             int &connected);
// Use a window-owned key snapshot. The snapshot may contain a one-sample
// press latch for keys that went down and up between 30 Hz game ticks.
bool recvx_host_input_sample_keys(const RecvxKeyboardConfig &config, bool focused,
                                  const bool (&down)[256], uint8_t (&packet)[32],
                                  int &connected);
// Chords use physical virtual keys; both Shift keys share RecvxStateShift.
// Plus additionally accepts Shift+= and keypad Add; Minus accepts keypad Subtract.
bool recvx_keyboard_state_action(const RecvxKeyboardConfig &, unsigned key,
    unsigned modifiers, RecvxStateCommand &);
bool recvx_keyboard_state_key(const RecvxKeyboardConfig &, unsigned key);
const char *recvx_hp_protection_name(RecvxHpProtection mode);
std::string recvx_keyboard_key_name(unsigned key);
bool recvx_flashlight_key_override(RecvxKeyboardConfig &config,const wchar_t *name);
std::string recvx_shoulder_key_name(const RecvxKeyboardConfig &config);
std::string recvx_state_setting_value(const RecvxStateConfig &, const std::string &name);
