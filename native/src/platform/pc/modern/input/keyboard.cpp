#include "platform/pc/modern/input/keyboard.h"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <set>
#include <locale>
#include "platform/pc/modern/client_paths.h"

const char *recvx_hp_protection_name(RecvxHpProtection mode)
{
    switch(mode) {
    case RECVX_HP_FULL: return "full";
    case RECVX_HP_CAUTION: return "caution";
    case RECVX_HP_ONE: return "one";
    default: return "off";
    }
}

namespace
{
// Match the byte-swapped Pad_set masks, not the SDK's wire notation.
const char *actions[] = {"l2",     "r2", "l1", "r1",    "triangle", "circle", "cross", "square",
                         "select", "l3", "r3", "start", "up",       "right",  "down",  "left"};
constexpr unsigned host_count = unsigned(RecvxHostAction::Count);
static_assert(sizeof(recvx_host_actions)/sizeof(recvx_host_actions[0]) == host_count);
std::string clean(std::string value)
{
    const size_t begin = value.find_first_not_of(" \t\r\n");
    if (begin == std::string::npos)
        return {};
    value = value.substr(begin, value.find_last_not_of(" \t\r\n") - begin + 1);
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}
// Resolution presets are shared by window and scene configuration. Explicit
// WIDTHxHEIGHT remains accepted so new PC modes do not need a parser change.
bool resolution(const std::string &value,unsigned &width,unsigned &height)
{
    struct Preset {const char *name;unsigned width,height;};
    const Preset presets[]={
        {"480p_4_3",640,480},{"480p_16_9",854,480},
        {"720p_4_3",960,720},{"720p_16_9",1280,720},
        {"1080p_4_3",1440,1080},{"1080p_16_9",1920,1080},
        {"2k_4_3",1920,1440},{"2k_16_9",2560,1440},
        {"4k_4_3",2880,2160},{"4k_16_9",3840,2160},
        {"480p",640,480},{"720p",1280,720},{"1080p",1920,1080},
        {"2k",2560,1440},{"4k",3840,2160}};
    for(const auto &preset:presets)if(value==preset.name) {
        width=preset.width;height=preset.height;return true;
    }
    const auto split=value.find('x');
    if(split==std::string::npos || split==0 || split>5 || value.size()-split-1>5 ||
       split+1==value.size() || value.find_first_not_of("0123456789x")!=std::string::npos ||
       value.find('x',split+1)!=std::string::npos)return false;
    const unsigned w=static_cast<unsigned>(std::stoul(value.substr(0,split)));
    const unsigned h=static_cast<unsigned>(std::stoul(value.substr(split+1)));
    if(w<320 || h<240 || w>16384 || h>16384)return false;
    width=w;height=h;return true;
}

unsigned key_code(const std::string &value)
{
    if (value == "minus" || value == "-") return VK_OEM_MINUS;
    if (value == "plus" || value == "=" || value == "+") return VK_OEM_PLUS;
    if (value == "numadd") return VK_ADD;
    if (value == "numsubtract") return VK_SUBTRACT;
    if (value == "alt" || value == "lalt") return VK_LMENU;
    if (value == "ctrl" || value == "lctrl")
        return VK_LCONTROL;
    if (value.size() == 1 &&
        ((value[0] >= 'a' && value[0] <= 'z') || (value[0] >= '0' && value[0] <= '9')))
        return static_cast<unsigned>(std::toupper(static_cast<unsigned char>(value[0])));
    const char *names[] = {"up",  "down",  "left",    "right", "enter", "space",  "backspace",
                           "tab", "shift", "control", "home",  "end",   "insert", "delete"};
    const unsigned codes[] = {VK_UP,    VK_DOWN, VK_LEFT,   VK_RIGHT, VK_RETURN,
                              VK_SPACE, VK_BACK, VK_TAB,    VK_SHIFT, VK_LCONTROL,
                              VK_HOME,  VK_END,  VK_INSERT, VK_DELETE};
    for (unsigned i = 0; i < sizeof(codes) / sizeof(codes[0]); ++i)
        if (value == names[i])
            return codes[i];
    for (unsigned i = 1; i <= 12; ++i)
        if (value == "f" + std::to_string(i))
            return VK_F1 + i - 1;
    return 0;
}
bool state_binding(const std::string &text, RecvxStateBinding &out)
{
    if (text == "none") { out = {}; return true; }
    RecvxStateBinding parsed;
    size_t start = 0, split = 0;
    while ((split = text.find('+', start)) != std::string::npos && split+1 < text.size()) {
        const auto modifier = clean(text.substr(start, split-start));
        const unsigned bit = modifier == "shift" ? RecvxStateShift :
            (modifier == "ctrl" || modifier == "control" || modifier == "lctrl") ? RecvxStateCtrl :
            (modifier == "alt" || modifier == "lalt") ? RecvxStateAlt :
            modifier == "rctrl" ? RecvxStateRCtrl :
            modifier == "ralt" ? RecvxStateRAlt : 0u;
        if (!bit || (parsed.modifiers & bit)) return false;
        parsed.modifiers |= bit;
        start = split + 1;
    }
    parsed.key = key_code(clean(text.substr(start)));
    if (!parsed.key || parsed.key == VK_SHIFT || parsed.key == VK_LCONTROL || parsed.key == VK_LMENU ||
        parsed.key == VK_HOME) return false;
    out = parsed;
    return true;
}
bool state_matches(const RecvxStateBinding &binding, unsigned key, unsigned modifiers)
{
    if (!binding.key) return false;
    if (binding.key == VK_OEM_PLUS) {
        if (key != VK_OEM_PLUS && key != VK_ADD) return false;
        // Main-keyboard '+' needs Shift on US layouts. It remains a slot action.
        return modifiers == binding.modifiers || modifiers == (binding.modifiers | RecvxStateShift);
    }
    return (binding.key == key || (binding.key == VK_OEM_MINUS && key == VK_SUBTRACT)) &&
        modifiers == binding.modifiers;
}
RecvxStateBinding *state_named_binding(RecvxStateConfig &state, const std::string &name)
{
    if (name.size() == 6 && name.compare(0,5,"load_") == 0 && name[5] >= '0' && name[5] <= '9')
        return &state.load[unsigned(name[5]-'0')];
    if (name.size() == 6 && name.compare(0,5,"save_") == 0 && name[5] >= '0' && name[5] <= '9')
        return &state.save[unsigned(name[5]-'0')];
    if (name == "history_key") return &state.history_key;
    if (name == "previous") return &state.previous;
    if (name == "next") return &state.next;
    if (name == "save_current") return &state.save_current;
    if (name == "load_current") return &state.load_current;
    return nullptr;
}
std::string binding_name(const RecvxStateBinding &binding)
{
    if (!binding.key) return "None";
    std::string name;
    if (binding.modifiers & RecvxStateCtrl) name += "LCtrl+";
    if (binding.modifiers & RecvxStateRCtrl) name += "RCtrl+";
    if (binding.modifiers & RecvxStateAlt) name += "LAlt+";
    if (binding.modifiers & RecvxStateRAlt) name += "RAlt+";
    if (binding.modifiers & RecvxStateShift) name += "Shift+";
    if (binding.key == VK_OEM_PLUS) return name+"Plus";
    if (binding.key == VK_OEM_MINUS) return name+"Minus";
    if (binding.key == VK_ADD) return name+"NumAdd";
    if (binding.key == VK_SUBTRACT) return name+"NumSubtract";
    if (binding.key >= VK_F1 && binding.key <= VK_F12) return name+"F"+std::to_string(binding.key-VK_F1+1);
    if ((binding.key >= '0' && binding.key <= '9') || (binding.key >= 'A' && binding.key <= 'Z'))
        return name+char(binding.key);
    const char *names[] = {"Up","Down","Left","Right","Enter","Space","Backspace","Tab","End","Insert","Delete"};
    const unsigned keys[] = {VK_UP,VK_DOWN,VK_LEFT,VK_RIGHT,VK_RETURN,VK_SPACE,VK_BACK,VK_TAB,VK_END,VK_INSERT,VK_DELETE};
    for (unsigned i=0; i<sizeof(keys)/sizeof(keys[0]); ++i) if (binding.key == keys[i]) return name+names[i];
    return "None";
}
std::wstring default_state_directory()
{
#ifdef RECVX_DISTRIBUTION
    return (recvx::paths::executable_dir() / L"saves/states").wstring();
#else
    const auto fallback = std::filesystem::current_path();
    auto directory = fallback;
    wchar_t executable[32768];
    const DWORD length = GetModuleFileNameW(nullptr, executable, 32768);
    if (length && length < 32768)
        directory = std::filesystem::path(executable).parent_path();
    for (;;) {
        if (std::filesystem::is_regular_file(directory / L"CMakePresets.json") &&
            (std::filesystem::is_directory(directory / L"native") ||
             std::filesystem::is_directory(directory / L"source/private/native")))
            return (directory / L"source/runtime/saves/states").wstring();
        const auto parent = directory.parent_path();
        if (parent == directory || parent.empty())
            break;
        directory = parent;
    }
    return (fallback / L"source/runtime/saves/states").wstring();
#endif
}
} // namespace

#include "controls.inc"

bool recvx_flashlight_key_override(RecvxKeyboardConfig &config,const wchar_t *name)
{
    std::string token;
    for(;*name;++name) {
        if(*name>127)return false;
        token+=static_cast<char>(*name);
    }
    token=clean(token);
    const unsigned key=key_code(token);
    if(!key && token!="none")return false;
    if(key) {
        if(key==VK_HOME || recvx_keyboard_host_action(config,key)!=RecvxHostAction::Count ||
           recvx_keyboard_state_key(config,key))return false;
        for(unsigned code:config.soft_reset)if(code==key)return false;
        for(unsigned code:config.shoulder_reload)if(code==key)return false;
        for(const auto &row:config.shoulder_keys)for(unsigned code:row)if(code==key)return false;
    }
    memset(config.shoulder_flashlight,0,sizeof(config.shoulder_flashlight));
    config.shoulder_flashlight[0]=key;
    config.controls[1][unsigned(RecvxControl::Light)]={key,0,0};
    config.custom_controls[1][unsigned(RecvxControl::Light)]=true;
    return true;
}

std::string recvx_shoulder_key_name(const RecvxKeyboardConfig &config)
{
    return recvx_keyboard_key_name(config.host_keys[unsigned(RecvxHostAction::ShoulderView)]);
}

std::string recvx_keyboard_key_name(unsigned key)
{
    if (key==VK_SHIFT) return "Shift";
    if (key==VK_LCONTROL) return "LCtrl";
    if (key==VK_LMENU) return "LAlt";
    return binding_name({key,0});
}

bool recvx_render_size(const std::string &value,unsigned &width,unsigned &height)
{
    return resolution(value,width,height);
}

bool recvx_render_wide(unsigned width,unsigned height)
{
    return recvx::wide_render_size(width,height);
}

unsigned recvx_aspect_width(bool wide,unsigned height)
{
    if(wide && height==480u)return 854u;
    return wide?(height*16u+4u)/9u:(height*4u+1u)/3u;
}

void recvx_select_aspect(RecvxKeyboardConfig &config,bool wide)
{
    auto &g=config.graphics;
    const unsigned height=g.internal_height?g.internal_height:480u*g.internal_scale;
    g.internal_height=(std::min)(height,wide?9216u:12288u);
    g.internal_width=recvx_aspect_width(wide,g.internal_height);
    g.internal_scale=1;
    config.wide_aspect=wide;
}

RecvxKeyboardConfig recvx_keyboard_defaults()
{
    RecvxKeyboardConfig config;
    config.states.directory = default_state_directory();
    for (unsigned slot=0; slot<10; ++slot) {
        config.states.load[slot] = {unsigned('0')+slot, RecvxStateRCtrl};
        config.states.save[slot] = {unsigned('0')+slot, RecvxStateRAlt};
    }
    config.graphics.character_shadows=recvx::CharacterShadows::Silhouette;
    config.graphics.internal_width=1920;config.graphics.internal_height=1080;
    const unsigned first[] = {'Q',        'E',   VK_SHIFT, 'X', 'I', 'V', 'J', 'C',
                              VK_LCONTROL, 0,     'O',      'Z', 'W', 'D', 'S', 'A'};
    for (unsigned i = 0; i < 16; ++i)
        config.keys[i][0] = first[i];
    config.keys[4][1] = VK_TAB;
    config.keys[6][1] = VK_SPACE;
    config.keys[12][1] = VK_UP;
    config.keys[13][1] = VK_RIGHT;
    config.keys[14][1] = VK_DOWN;
    config.keys[15][1] = VK_LEFT;
    const unsigned shoulder[] = {'Q','E',VK_SHIFT,0,'I',VK_BACK,'J',0,
                                 VK_LCONTROL,0,'O','F','W','D','S','A'};
    for (unsigned i=0;i<16;++i) config.shoulder_keys[i][0]=shoulder[i];
    config.shoulder_keys[4][1]=VK_TAB;
    config.shoulder_keys[6][1]=VK_SPACE;
    config.shoulder_keys[7][0]=VK_RETURN;
    config.shoulder_keys[12][1]=VK_UP;
    config.shoulder_keys[13][1]=VK_RIGHT;
    config.shoulder_keys[14][1]=VK_DOWN;
    config.shoulder_keys[15][1]=VK_LEFT;
    config.shoulder_reload[0]='R';
    config.shoulder_flashlight[0]='T';
    for(unsigned p=0;p<2;++p)for(unsigned n=0;n<recvx_control_count;++n)
        config.controls[p][n]=recvx_default_slots(config,p,n,false);
    recvx_pad_region(config,"auto");
    return config;
}

bool recvx_keyboard_load(const wchar_t *path, RecvxKeyboardConfig &config, std::string &error)
{
    std::ifstream stream{std::filesystem::path(path)};
    if (!stream)
    {
        error = "Cannot read native INI configuration";
        return false;
    }
    std::ostringstream text;text<<stream.rdbuf();
    if(stream.bad()) {error="Cannot read native INI configuration";return false;}
    return recvx_keyboard_load_text(text.str(),path,config,error);
}

bool recvx_keyboard_load_text(const std::string &text,const wchar_t *path,
    RecvxKeyboardConfig &config,std::string &error)
{
    std::istringstream stream(text);
    RecvxKeyboardConfig parsed = recvx_keyboard_defaults();
    unsigned section = 0;
    std::array<std::array<std::string,recvx_control_count>,4> overrides{};
    std::array<std::string,4> retired_reset{};
    bool audio_seen=false;
    bool sections[20] = {}, shoulder_seen[18] = {}, seen[18] = {}, display_seen[8] = {}, language_seen = false,
         subtitles_seen = false;
    bool host_seen[host_count] = {}, option_seen[33] = {}, shadow_lighting_seen = false, aim_ray_seen = false;
    bool classic_aim_seen=false;
    bool graphics_seen[10] = {}, character_shadows_seen = false, reduced_fog_seen = false;
    bool lighting_seen=false, quality_lights_seen=false;
    std::set<std::string> post_seen, texture_seen, font_seen, controller_seen, overlay_seen, state_seen;
    std::set<std::string> gameplay_seen;
    bool text_catalog_seen=false, hd_movies_seen=false, player_appearance_seen=false;
    bool handgun_all_seen=false, handgun_legacy_seen=false, handgun_legacy=false;
    unsigned handgun_seen=0;
    recvx::PostProcessOptions post_overrides;
    std::string post_preset = "balanced", lut_path;
    std::string line;
    unsigned number = 0;
    while (std::getline(stream, line))
    {
        ++number;
        // Accept UTF-8 BOM as emitted by some Windows editors.
        if (number == 1 && line.compare(0, 3, "\xEF\xBB\xBF") == 0)
            line.erase(0, 3);
        const std::string raw_line=line.substr(0,line.find_first_of(";#"));
        line = clean(raw_line);
        if (line.empty())
            continue;
        error = "Invalid/duplicate native INI setting at line " + std::to_string(number);
        if (line[0] == '[')
        {
            section = line == "[keyboard]" ? 1u : line == "[display]" ? 2u : line == "[ui]" ? 3u :
                line == "[graphics]" ? 4u : line == "[gameplay]" ? 5u :
                line == "[debug]" ? 6u : line == "[hotkeys]" ? 7u : line == "[postprocess]" ? 8u : line == "[textures]" ? 9u : line == "[controller]" ? 10u : line == "[overlay]" ? 11u : line == "[states]" ? 12u : line == "[movies]" ? 13u : line == "[handgun_kills]" ? 14u : line == "[shoulder_keyboard]" ? 15u :
                line == "[audio]" ? 20u : 0u;
            for(unsigned p=0;p<4;++p)
                if(line=="["+std::string(recvx_profiles[p])+"]")section=16+p;
            if (!section || sections[section-1]) return false;
            sections[section-1] = true;
            continue;
        }
        const size_t equal = line.find('=');
        if (!section || equal == std::string::npos)
            return false;
        const std::string name = clean(line.substr(0, equal));
        const std::string value = clean(line.substr(equal + 1));
        if(section==20) {
            if(name!="output" || audio_seen || (value!="stereo" && value!="mono"))return false;
            audio_seen=true;
            parsed.mono_output=value=="mono";
            continue;
        }
        if(section>=16 && section<20) {
            // Older profiles could bind the former screen calibration page.
            // Validate these entries after host reservations are known.
            if(name=="reset_layout") {
                auto &retired=retired_reset[section-16];
                if(value.empty() || !retired.empty())return false;
                retired=value;
                continue;
            }
            unsigned n=0;
            while(n<recvx_control_count && name!=recvx_controls[n].name)++n;
            if(n==recvx_control_count || value.empty() || !overrides[section-16][n].empty())return false;
            overrides[section-16][n]=value;
            continue;
        }
        if (section == 14) {
            if(value!="true" && value!="false")return false;
            if(name=="all") {
                if(handgun_all_seen)return false;
                handgun_all_seen=true;parsed.handgun_kill_all=value=="true";
            } else {
                unsigned bit=0;
#define RECVX_PARSE_HANDGUN(name_, id, boss) if(name==#name_)bit=1u<<id;
                RECVX_HANDGUN_ENEMIES(RECVX_PARSE_HANDGUN)
#undef RECVX_PARSE_HANDGUN
                if(!bit || (handgun_seen&bit))return false;
                handgun_seen|=bit;
                if(value=="true")parsed.handgun_kill_enemies|=bit;
                else parsed.handgun_kill_enemies&=~bit;
            }
            continue;
        }
        // Legacy key is read only when the canonical global setting is absent.
        if(section==6 && name=="handgun_always_headshot") {
            if(handgun_legacy_seen || (value!="true" && value!="false"))return false;
            handgun_legacy_seen=true;handgun_legacy=value=="true";continue;
        }
        if (section == 13) {
            if (name!="hd" || hd_movies_seen || (value!="true" && value!="false")) return false;
            parsed.hd_movies=value=="true"; hd_movies_seen=true;
            continue;
        }
        if (section == 12) {
            if (!state_seen.insert(name).second) return false;
            if (name == "autosave" || name == "protect_auto" || name == "overlay") {
                if (value != "true" && value != "false") return false;
                (name == "autosave" ? parsed.states.autosave :
                 name == "protect_auto" ? parsed.states.protect_auto : parsed.states.autosave_overlay) = value == "true";
            } else if (name == "history_limit") {
                if(!recvx_timer_value(recvx_history_limits,value))return false;
                parsed.states.history_limit=value;
            } else if (name == "directory") {
                auto raw = raw_line.substr(raw_line.find('=')+1);
                const auto first = raw.find_first_not_of(" \t\r\n");
                if (first == std::string::npos) return false;
                raw = raw.substr(first, raw.find_last_not_of(" \t\r\n")-first+1);
                try { parsed.states.directory = std::filesystem::u8path(raw).wstring(); }
                catch (const std::exception &) { return false; }
            } else {
                auto *binding = state_named_binding(parsed.states, name);
                if (!binding || !state_binding(value, *binding)) return false;
            }
            continue;
        }
        if(section==11) {
            if(!overlay_seen.insert(name).second || (name!="fps_row" && name!="input_row"))return false;
            int row=-2;
            if(value=="-1")row=-1;
            else if(!value.empty() && value.size()<=2 && value.find_first_not_of("0123456789")==std::string::npos)
                row=std::stoi(value);
            if(row< -1 || row>31)return false;
            (name=="fps_row"?parsed.fps_row:parsed.input_row)=row;
            continue;
        }
        if (section == 10) {
            if (!controller_seen.insert(name).second) return false;
            if(name=="region") {
                if(!recvx_pad_region(parsed,value))return false;
            } else if(name=="vibration") {
                if(value!="true" && value!="false")return false;
                parsed.pad_vibration=value=="true";
            } else if(!recvx_controller_setting(parsed.controller,name,value))return false;
            continue;
        }
        if (section == 8) {
            if (!post_seen.insert(name).second) return false;
            if (name=="preset") {
                recvx::PostProcessOptions check;
                if (!recvx::postprocess_preset(value,check)) return false;
                post_preset=value;
            } else if(name=="enabled" || name=="movies" || name=="movie_focus") {
                if(value!="true" && value!="false") return false;
                (name=="enabled"?post_overrides.enabled:name=="movies"?post_overrides.movies:post_overrides.movie_focus)=value=="true";
            } else if(name=="lut_path") {
                lut_path=raw_line.substr(raw_line.find('=')+1);
                const auto first=lut_path.find_first_not_of(" \t\r\n");
                lut_path=first==std::string::npos?"":lut_path.substr(first,lut_path.find_last_not_of(" \t\r\n")-first+1);
            } else {
                bool found=false;
                for(const auto &field:recvx::post_parameters) if(name==field.name) {
                    if(value.empty()) return false;
                    std::istringstream numeric(value); numeric.imbue(std::locale::classic());
                    float number_value=0; std::string extra;
                    if(!(numeric>>number_value) || numeric>>extra || !std::isfinite(number_value) ||
                        number_value<field.minimum || number_value>field.maximum) return false;
                    post_overrides.*(field.member)=number_value; found=true; break;
                }
                if(!found) return false;
            }
            continue;
        }
        if(section==9) {
            if(!texture_seen.insert(name).second) return false;
            if(name=="filter") {
                if(value=="authored") parsed.graphics.texture_filter=recvx::TextureFilter::Authored;
                else if(value=="nearest") parsed.graphics.texture_filter=recvx::TextureFilter::Nearest;
                else if(value=="linear") parsed.graphics.texture_filter=recvx::TextureFilter::Linear;
                else return false;
            } else if(name=="hd" || name=="hd_ui") {
                if(value!="true" && value!="false")return false;
                if(name=="hd")parsed.graphics.hd_textures=value=="true";
                else parsed.hd_ui=value=="true";
            } else if(name=="anisotropy") {
                if(value!="1" && value!="2" && value!="4" && value!="8" && value!="16") return false;
                parsed.graphics.anisotropy=static_cast<unsigned>(std::stoul(value));
            } else return false;
            continue;
        }
        if(section==4 && name=="enhanced_lighting") {
            if(lighting_seen || (value!="true" && value!="false"))return false;
            lighting_seen=true;
            parsed.enhanced_lighting=value=="true";
            continue;
        }
        if(section==4 && name=="lighting_quality") {
            if(quality_lights_seen)return false;
            quality_lights_seen=true;
            if(value=="low")parsed.lighting_quality=0;
            else if(value=="medium")parsed.lighting_quality=1;
            else if(value=="high")parsed.lighting_quality=2;
            else if(value=="ultra")parsed.lighting_quality=3;
            else return false;
            continue;
        }
        if (section == 4 && name == "reduced_fog") {
            if(reduced_fog_seen || (value!="true" && value!="false"))return false;
            reduced_fog_seen=true;
            parsed.reduced_fog=value=="true";
            continue;
        }
        if (section == 4 && name == "character_shadows") {
            if(character_shadows_seen)return false;
            character_shadows_seen=true;
            if(value=="original")parsed.graphics.character_shadows=recvx::CharacterShadows::Original;
            else if(value=="silhouette")parsed.graphics.character_shadows=recvx::CharacterShadows::Silhouette;
            else return false;
            continue;
        }
        if (section == 4 && name != "head_gore" && name != "hunter_decapitation") {
            const unsigned setting = name == "internal_resolution_scale" ? 0u : name == "msaa_samples" ? 1u :
                name == "fxaa" ? 2u : name == "temporal_aa" ? 3u : name == "dlss_quality" ? 4u : name == "upscaler" ? 5u : name == "xess_quality" ? 6u : name == "fsr_quality" ? 7u : name == "internal_resolution" ? 8u : name == "backend" ? 9u : 10u;
            if (setting == 10 || graphics_seen[setting]) return false;
            graphics_seen[setting] = true;
            if(setting==9) {
                if(value=="d3d11" || value=="dx11")parsed.graphics.backend=recvx::RenderBackend::D3D11;
                else if(value=="d3d12" || value=="dx12")parsed.graphics.backend=recvx::RenderBackend::D3D12;
                else if(value=="vulkan")parsed.graphics.backend=recvx::RenderBackend::Vulkan;
                else return false;
            } else if(setting==8) {
                if(graphics_seen[0] || !resolution(value,parsed.graphics.internal_width,parsed.graphics.internal_height))return false;
            } else if (setting < 2) {
                if (value.empty() || value.size()>2 || value.find_first_not_of("0123456789")!=std::string::npos) return false;
                const unsigned number_value = static_cast<unsigned>(std::stoul(value));
                if (setting == 0) {
                    if (number_value<1 || number_value>16) return false;
                    if(graphics_seen[8])return false;
                    parsed.graphics.internal_width=parsed.graphics.internal_height=0;
                    parsed.graphics.internal_scale=number_value;
                } else {
                    if (number_value!=1 && number_value!=2 && number_value!=4 && number_value!=8) return false;
                    parsed.graphics.msaa_samples=number_value;
                }
            } else if (setting == 2) {
                if (value!="true" && value!="false") return false;
                parsed.graphics.fxaa=value=="true";
            } else if (setting == 3) {
                if (value=="off") parsed.graphics.temporal=recvx::TemporalAA::Off;
                else if (value=="taa") parsed.graphics.temporal=recvx::TemporalAA::Taa;
                else if (value=="dlss") parsed.graphics.temporal=recvx::TemporalAA::Dlss;
                else if (value=="dlaa") parsed.graphics.temporal=recvx::TemporalAA::Dlaa;
                else if (value=="xess") parsed.graphics.temporal=recvx::TemporalAA::Xess;
                else return false;
            } else if(setting==5) {
                if(value!="off" && value!="fsr1")return false;
                parsed.graphics.fsr1=value=="fsr1";
            } else {
                const char *qualities[]={"quality","balanced","performance","ultra_performance"};
                unsigned quality=0;while(quality<4 && value!=qualities[quality])++quality;
                if(quality==4)return false;
                if(setting==4)parsed.graphics.dlss_quality=quality;
                else if(setting==6)parsed.graphics.xess_quality=quality;
                else parsed.graphics.fsr_quality=quality;
            }
            continue;
        }
        if (section == 7) {
            unsigned action = 0;
            while (action < host_count && name != recvx_host_actions[action]) ++action;
            if (action == host_count || host_seen[action]) return false;
            const unsigned key = value == "none" ? 0u : key_code(value);
            if (!key && value != "none") return false;
            parsed.host_keys[action] = key;
            host_seen[action] = true;
            continue;
        }
        if(section==5 && (name=="dc_duel" || name=="claire_costume" || name.rfind("wii_",0)==0)) {
            if(!gameplay_seen.insert(name).second)return false;
            if(name=="dc_duel") {
                if(value!="true" && value!="false")return false;
                parsed.dc_duel=value=="true";
            } else if(name=="claire_costume") {
                if(value!="auto" && value!="default" && value!="alternate")return false;
                parsed.claire_costume=value=="auto"?-1:value=="alternate"?1:0;
            } else {
                unsigned role=0;
                while(role<recvx_wii_count && "gameplay."+name!=recvx_wii_keys[role])++role;
                if(role==recvx_wii_count || value.size()!=1 || value[0]<'0' || value[0]>(role<3?'2':'1'))return false;
                parsed.wii_cast[role]=static_cast<unsigned>(value[0]-'0');
            }
            continue;
        }
        if(section==5 && name=="speedrun_link") {
            if(!gameplay_seen.insert(name).second || (value!="true" && value!="false"))return false;
            parsed.speedrun_link=value=="true";
            continue;
        }
        if(section==5 && name=="enemy_damage_numbers") {
            if(!gameplay_seen.insert(name).second || (value!="true" && value!="false"))return false;
            parsed.enemy_damage_numbers=value=="true";
            continue;
        }
        if(section==5 && name=="enemy_health") {
            if(!gameplay_seen.insert(name).second || !recvx_timer_value(recvx_enemy_health_values,value))return false;
            parsed.enemy_health=value;
            continue;
        }
        if(section==5 && name=="enemy_health_style") {
            if(!gameplay_seen.insert(name).second || !recvx_timer_value(recvx_enemy_health_style_values,value))return false;
            parsed.enemy_health_style=value;
            continue;
        }
        if(section==5 && name=="speedrun_layout") {
            if(!gameplay_seen.insert(name).second || !recvx_timer_value(recvx_speedrun_layout_values,value))return false;
            parsed.speedrun_layout=value;
            continue;
        }
        if(section==5 && name=="speedrun_route") {
            if(!gameplay_seen.insert(name).second || !recvx_timer_value(recvx_speedrun_route_values,value))return false;
            parsed.speedrun_route=value;
            continue;
        }
        if(section==5 && name=="speedrun_position") {
            if(!gameplay_seen.insert(name).second || !recvx_timer_value(recvx_speedrun_position_values,value))return false;
            parsed.speedrun_position=value;
            continue;
        }
        if(section==5 && name=="speedrun_opacity") {
            if(!gameplay_seen.insert(name).second || !recvx_timer_value(recvx_speedrun_opacity_values,value))return false;
            parsed.speedrun_opacity=value;
            continue;
        }
        if (section == 5 && name.rfind("jacket_",0)==0) {
            unsigned role=0;
            while(role<parsed.jackets.size() && "gameplay."+name!=recvx_jacket_keys[role])++role;
            if(role==parsed.jackets.size() || !gameplay_seen.insert(name).second ||
               (value!="auto" && value!="true" && value!="false"))return false;
            parsed.jackets[role]=value=="auto"?-1:value=="true"?1:0;
            continue;
        }
        if (section == 5 && name.rfind("npc_",0)==0) {
            unsigned role=0;
            while(role<RECVX_NPC_COUNT && "gameplay."+name!=recvx_npc_keys[role])++role;
            if(role==RECVX_NPC_COUNT || !gameplay_seen.insert(name).second ||
               !recvx_player_appearance_parse(value.c_str(),&parsed.npc_appearance[role]))return false;
            continue;
        }
        if (section == 5 && name == "player_appearance") {
            if (player_appearance_seen || !recvx_player_appearance_parse(value.c_str(),&parsed.player_appearance)) return false;
            player_appearance_seen = true;
            continue;
        }
        if (section == 5 && name == "classic_aim_memory") {
            if (classic_aim_seen || (value != "true" && value != "false")) return false;
            classic_aim_seen=true;
            // Legacy setting. Validate old profiles without restoring target memory.
            continue;
        }
        if (section == 6 && (name == "shadow_lighting" || name == "aim_ray")) {
            const bool ray = name == "aim_ray";
            bool &debug_seen = ray ? aim_ray_seen : shadow_lighting_seen;
            if (debug_seen || (value != "true" && value != "false")) return false;
            debug_seen = true;
            if (ray) parsed.aim_debug = value == "true";
            else parsed.shadow_lighting_debug = value == "true";
            continue;
        }
        if (section >= 4 && section != 15) {
            unsigned option = section == 4 && name == "head_gore" ? 0u :
                section == 5 && name == "auto_skip_doors" ? 1u :
                section == 6 && name == "fps_overlay" ? 2u :
                section == 5 && name == "handgun_random_headshot" ? 3u :
                section == 4 && name == "hunter_decapitation" ? 4u :
                section == 5 && name == "invincible" ? 5u :
                section == 5 && name == "lock_hp" ? 6u :
                section == 5 && name == "infinite_ammo" ? 7u :
                section == 5 && name == "shoulder_view" ? 8u :
                section == 5 && name == "classic_run_toggle" ? 9u :
                section == 5 && name == "modern_run_toggle" ? 10u :
                section == 5 && name == "modern_saves" ? 11u :
                section == 5 && name == "mouse_sensitivity" ? 12u :
                section == 5 && name == "adaptive_triggers" ? 13u :
                section == 5 && name == "terminal_keyboard" ? 14u :
                section == 5 && name == "auto_skip_cutscenes" ? 15u :
                section == 5 && name == "skip_intro" ? 16u :
                section == 5 && name == "quick_weapons" ? 17u :
                section == 5 && name == "speedrun_timer" ? 18u :
                section == 5 && name == "dc_steve" ? 19u :
                section == 5 && name == "dc_wesker" ? 20u :
                section == 5 && name == "classic_default_run" ? 21u :
                section == 5 && name == "modern_default_run" ? 22u :
                section == 5 && name == "infinite_healing" ? 23u :
                section == 5 && name == "classic_3d_default_run" ? 24u :
                section == 5 && name == "classic_3d_run_toggle" ? 25u :
                section == 5 && name == "mouse_invert_x" ? 26u :
                section == 5 && name == "mouse_invert_y" ? 27u :
                section == 5 && name == "stick_move_invert_x" ? 28u :
                section == 5 && name == "stick_move_invert_y" ? 29u :
                section == 5 && name == "stick_look_invert_x" ? 30u :
                section == 5 && name == "stick_look_invert_y" ? 31u :
                section == 5 && name == "auto_shoulder_swap" ? 32u : 33u;
            if(option==6) {
                if(option_seen[option])return false;
                if(value=="off" || value=="false")parsed.lock_hp=RECVX_HP_OFF;
                else if(value=="full" || value=="true")parsed.lock_hp=RECVX_HP_FULL;
                else if(value=="caution")parsed.lock_hp=RECVX_HP_CAUTION;
                else if(value=="one")parsed.lock_hp=RECVX_HP_ONE;
                else return false;
                option_seen[option]=true;
                continue;
            }
            if(option==12) {
                if(option_seen[option] || value.empty() || value.size()>3 ||
                   value.find_first_not_of("0123456789")!=std::string::npos)return false;
                const unsigned percent=static_cast<unsigned>(std::stoul(value));
                if(percent<25 || percent>300)return false;
                parsed.mouse_sensitivity=percent;
                option_seen[option]=true;
                continue;
            }
            if (option == 1) {
                if (option_seen[option]) return false;
                if (value == "off") parsed.door_skip_mode = -1;
                else if (value == "manual" || value == "false") parsed.door_skip_mode = 0;
                else if (value == "auto" || value == "true") parsed.door_skip_mode = 1;
                else return false;
                option_seen[option] = true;
                continue;
            }
            if (option >= std::size(option_seen) || option_seen[option] || (value != "true" && value != "false")) return false;
            bool *options[] = {&parsed.head_gore, nullptr,
                &parsed.fps_overlay, &parsed.handgun_random_headshot, &parsed.hunter_decapitation,
                &parsed.invincible, nullptr, &parsed.infinite_ammo, &parsed.shoulder_view,
                &parsed.classic_run_toggle,&parsed.modern_run_toggle,&parsed.modern_saves,nullptr,&parsed.adaptive_triggers,
                &parsed.terminal_keyboard,&parsed.auto_skip_cutscenes,&parsed.skip_intro,
                &parsed.quick_weapons,&parsed.speedrun_timer,&parsed.dc_steve,&parsed.dc_wesker,
                &parsed.classic_default_run,&parsed.modern_default_run,&parsed.infinite_healing,
                &parsed.classic_3d_default_run,&parsed.classic_3d_run_toggle,
                &parsed.mouse_invert_x,&parsed.mouse_invert_y,
                &parsed.stick_move_invert_x,&parsed.stick_move_invert_y,
                &parsed.stick_look_invert_x,&parsed.stick_look_invert_y,&parsed.auto_shoulder_swap};
            static_assert(sizeof(options)/sizeof(*options)==sizeof(option_seen)/sizeof(*option_seen));
            *options[option] = value == "true";
            option_seen[option] = true;
            continue;
        }
        if (section == 3) {
            if (name == "subtitles") {
                if (subtitles_seen || (value != "auto" && value != "true" && value != "false")) return false;
                parsed.subtitles = value == "auto" ? RecvxSubtitleMode::Automatic :
                    value == "true" ? RecvxSubtitleMode::On : RecvxSubtitleMode::Off;
                subtitles_seen = true;
                continue;
            }
            if(name=="text_catalog") {
                if(text_catalog_seen)return false;
                text_catalog_seen=true;
                auto raw=raw_line.substr(raw_line.find('=')+1);
                const auto first=raw.find_first_not_of(" \t\r\n");
                raw=first==std::string::npos ? "" : raw.substr(first,raw.find_last_not_of(" \t\r\n")-first+1);
                RecvxUiFonts decoded;
                if(!recvx_ui_font_setting(decoded,"font_en_file",raw))return false;
                parsed.text_catalog=decoded.styles[0][0].file;
                continue;
            }
            if(name.rfind("font_",0)==0) {
                if(!font_seen.insert(name).second)return false;
                const auto start=raw_line.find('=')+1;
                auto font_value=raw_line.substr(start);
                const auto first=font_value.find_first_not_of(" \t\r\n");
                font_value=first==std::string::npos ? "" : font_value.substr(first,font_value.find_last_not_of(" \t\r\n")-first+1);
                if(!recvx_ui_font_setting(parsed.fonts,name,font_value))return false;
                continue;
            }
            if (name != "language" || language_seen || !recvx_ui_language_parse(value,parsed.language)) return false;
            language_seen = true;
            continue;
        }
        if (section == 2) {
            unsigned setting = name == "width" ? 0u : name == "height" ? 1u :
                name == "fullscreen" ? 2u : name == "render_fps" ? 3u : name == "resolution" ? 4u : name == "aspect" ? 5u :
                name == "offset_x" ? 6u : name == "offset_y" ? 7u : 8u;
            if (setting == 8 || display_seen[setting]) return false;
            display_seen[setting] = true;
            if(setting==6 || setting==7) {
                const size_t start=!value.empty() && (value.front()=='-' || value.front()=='+') ? 1u : 0u;
                if(value.size()<=start || value.size()>start+2 ||
                   value.find_first_not_of("0123456789",start)!=std::string::npos)return false;
                const int offset=std::stoi(value);
                if(offset< -10 || offset>10)return false;
                (setting==6?parsed.display_offset_x:parsed.display_offset_y)=offset;
            } else if(setting==5) {
                if(value!="16:9" && value!="4:3")return false;
                parsed.wide_aspect=value=="16:9";
            } else if(setting==4) {
                if(display_seen[0] || display_seen[1] || !resolution(value,parsed.width,parsed.height))return false;
            } else if (setting == 2) {
                if (value != "true" && value != "false") return false;
                parsed.fullscreen = value == "true";
            } else if (setting == 3) {
                if (value.empty() || value.size() > 3 ||
                    value.find_first_not_of("0123456789") != std::string::npos)
                    return false;
                const unsigned fps = static_cast<unsigned>(std::stoul(value));
                if (fps != 0 && (fps < 30u || fps > 240u)) return false;
                parsed.render_fps = fps;
            } else {
                if (display_seen[4] || value.empty() || value.size() > 5 || value.find_first_not_of("0123456789") != std::string::npos)
                    return false;
                const unsigned pixels = static_cast<unsigned>(std::stoul(value));
                if (pixels < (setting ? 240u : 320u) || pixels > 16384u) return false;
                (setting ? parsed.height : parsed.width) = pixels;
            }
            continue;
        }
        if (section==1 && name == "enabled")
        {
            if (seen[16] || (value != "true" && value != "false"))
                return false;
            seen[16] = true;
            parsed.enabled = value == "true";
            continue;
        }
        unsigned action = 0;
        while (action < 16 && name != actions[action])
            ++action;
        unsigned *binding=nullptr;
        if (section==15) {
            if(action==16 && name=="flashlight")action=17;
            if ((action==16 && name!="reload") || shoulder_seen[action] || value.empty()) return false;
            shoulder_seen[action]=true;
            binding=action==17 ? parsed.shoulder_flashlight : action==16 ? parsed.shoulder_reload : parsed.shoulder_keys[action];
        } else {
            if (action == 16 && name == "soft_reset") action = 17;
            if (action == 16 || seen[action] || value.empty()) return false;
            seen[action] = true;
            binding=action==17 ? parsed.soft_reset : parsed.keys[action];
        }
        memset(binding, 0, sizeof(parsed.soft_reset));
        if (value == "none")
            continue;
        if (value.back() == ',')
            return false;
        std::istringstream tokens(value);
        std::string token;
        unsigned index = 0;
        while (std::getline(tokens, token, ','))
        {
            unsigned code = key_code(clean(token));
            if (!code || index == 4)
                return false;
            binding[index++] = code;
        }
    }
    if(!handgun_all_seen && handgun_legacy_seen)parsed.handgun_kill_all=handgun_legacy;
    if (stream.bad() || !sections[0])
    {
        error = "Unreadable native INI or missing [keyboard] section";
        return false;
    }
    if (parsed.graphics.fsr_quality > 2u) {
        error = "fsr_quality accepts quality, balanced or performance";
        return false;
    }
    if (parsed.graphics.fsr1 && parsed.graphics.temporal != recvx::TemporalAA::Off) {
        error = "fsr1 requires temporal_aa=off";
        return false;
    }
    if (parsed.graphics.temporal!=recvx::TemporalAA::Off && parsed.graphics.msaa_samples!=1) {
        error="temporal_aa requires msaa_samples=1";return false;
    }
    recvx::postprocess_preset(post_preset,parsed.graphics.post);
    for(const auto &field:recvx::post_parameters) if(post_seen.count(field.name))
        parsed.graphics.post.*(field.member)=post_overrides.*(field.member);
    if(post_seen.count("enabled")) parsed.graphics.post.enabled=post_overrides.enabled;
    if(post_seen.count("movie_focus")) parsed.graphics.post.movie_focus=post_overrides.movie_focus;
    if(post_seen.count("movies")) parsed.graphics.post.movies=post_overrides.movies;
    if(!lut_path.empty()) {
        try {
            const auto file=std::filesystem::u8path(lut_path);
            parsed.graphics.post.lut_path=(file.is_absolute()?file:std::filesystem::path(path).parent_path()/file).wstring();
        } catch(const std::exception &) { error="Invalid UTF-8 LUT path"; return false; }
    }
    if(!recvx::valid_postprocess(parsed.graphics.post)) { error="Invalid postprocess range or black/white points"; return false; }
    // Only upgrade the complete legacy preset. Partial or customized tables
    // still mean exactly what was configured, including explicit None.
    bool legacy_slots=true;
    for(unsigned slot=0;slot<10;++slot) {
        const auto &load=parsed.states.load[slot], &save=parsed.states.save[slot];
        if(load.key!='0'+slot || load.modifiers || save.key!=load.key || save.modifiers!=RecvxStateShift)
            legacy_slots=false;
    }
    if(legacy_slots)for(unsigned slot=0;slot<10;++slot) {
        parsed.states.load[slot].modifiers=RecvxStateRCtrl;
        parsed.states.save[slot].modifiers=RecvxStateRAlt;
    }
    // Existing INIs can own a newly introduced default through either input profile.
    // Explicit host assignments still go through the normal conflict checks below.
    const auto default_taken=[&](unsigned key,unsigned excluded_index) {
        const auto uses=[key](const auto &row) {
            for(unsigned code:row)if(code==key)return true;
            return false;
        };
        if(uses(parsed.soft_reset) || uses(parsed.shoulder_reload) ||
           uses(parsed.shoulder_flashlight) || recvx_keyboard_state_key(parsed,key))return true;
        for(unsigned j=0;j<host_count;++j)if(j!=excluded_index && parsed.host_keys[j]==key)return true;
        for(const auto &row:parsed.keys)if(uses(row))return true;
        for(const auto &row:parsed.shoulder_keys)if(uses(row))return true;
        const auto check_row=[&](const std::string &row) {
            std::istringstream parts(row);
            std::string token;
            while(std::getline(parts,token,','))if(key_code(clean(token))==key)return true;
            return false;
        };
        for(unsigned p=0;p<2;++p) {
            for(const auto &row:overrides[p])if(!row.empty() && check_row(row))return true;
            if(check_row(retired_reset[p]))return true;
        }
        return false;
    };
    if(!state_seen.count("history_key")) {
        const auto binding=parsed.states.history_key;
        parsed.states.history_key={};
        if(!default_taken(binding.key,host_count))parsed.states.history_key=binding;
    }
    for(auto action:{RecvxHostAction::ShoulderView,RecvxHostAction::HdTextures}) {
        const unsigned index=unsigned(action),key=parsed.host_keys[index];
        if(!host_seen[index] && key && default_taken(key,index))parsed.host_keys[index]=0;
    }
    bool assigned[256] = {};
    assigned[VK_HOME]=true; // Reserved host console key, never a source Pad action.
    for (unsigned key : parsed.host_keys) {
        if (!key) continue;
        if (assigned[key]) {
            error = "A host hotkey is assigned more than once";
            return false;
        }
        assigned[key] = true;
    }
    bool shoulder_assigned[256]={};
    memcpy(shoulder_assigned,assigned,sizeof(assigned));
    for (unsigned key:parsed.soft_reset) if (key) shoulder_assigned[key]=true;
    for (unsigned action = 0; action < 17; ++action)
        for (unsigned index = 0; index < 4; ++index)
        {
            const unsigned code = action == 16 ? parsed.soft_reset[index] : parsed.keys[action][index];
            if (code)
            {
                if (assigned[code])
                {
                    error = "A keyboard key is assigned more than once (including host hotkeys)";
                    return false;
                }
                assigned[code] = true;
            }
        }
    // Profiles are mutually exclusive. Old INIs can already own e.g. F or
    // R for a host action. Never activate a new implicit binding over it.
    for (unsigned pass=0;pass<2;++pass) for (unsigned action=0;action<18;++action) {
        const bool explicit_key=shoulder_seen[action];
        if (explicit_key!=(pass==0)) continue;
        unsigned *row=action==17 ? parsed.shoulder_flashlight : action==16 ? parsed.shoulder_reload : parsed.shoulder_keys[action];
        for (unsigned index=0;index<4;++index) {
            const unsigned code=row[index];
            if (!code) continue;
            if (shoulder_assigned[code] || recvx_keyboard_state_key(parsed,code)) {
                if (!explicit_key) {row[index]=0;continue;}
                error="Shoulder key overlaps another binding or host hotkey";
                return false;
            }
            shoulder_assigned[code]=true;
        }
    }
    // State base keys are host-owned; modifiers may retain their game mapping.
    // Reject overlapping chords including the Plus/Minus keypad aliases.
    for (unsigned key=1; key<256; ++key) {
        unsigned matches[RecvxStateModifierCount] = {};
        const auto admit = [&](const RecvxStateBinding &binding) {
            for (unsigned modifiers=0; modifiers<RecvxStateModifierCount; ++modifiers)
                if (state_matches(binding,key,modifiers)) ++matches[modifiers];
        };
        for (const auto &binding : parsed.states.load) admit(binding);
        for (const auto &binding : parsed.states.save) admit(binding);
        admit(parsed.states.previous); admit(parsed.states.next);
        admit(parsed.states.history_key); admit(parsed.states.save_current); admit(parsed.states.load_current);
        for (unsigned count : matches) if (count > 1 || (count && assigned[key])) {
            error = "State hotkeys overlap another host/game binding";
            return false;
        }
    }
    try {
        if (parsed.states.directory.empty()) { error = "State directory is empty"; return false; }
        const std::filesystem::path state_path(parsed.states.directory);
        if (state_path.is_relative())
            parsed.states.directory = std::filesystem::absolute(
                std::filesystem::path(path).parent_path()/state_path).lexically_normal().wstring();
        if(!parsed.text_catalog.empty() && std::filesystem::path(parsed.text_catalog).is_relative())
            parsed.text_catalog=(std::filesystem::path(path).parent_path()/parsed.text_catalog).wstring();
        for(auto &language:parsed.fonts.styles)for(auto &style:language)if(!style.file.empty()) {
            const std::filesystem::path file(style.file);
            if(file.is_relative())style.file=(std::filesystem::path(path).parent_path()/file).wstring();
            if(style.face.empty()) {error="A private UI font file requires its font family setting";return false;}
        }
    } catch(const std::exception &) {error="Invalid UI font file path";return false;}
    // Seed once from pre-action INIs. Never route both the legacy packet
    // and an action row. Explicit rows (including None) always win.
    using A=RecvxControl;
    const auto import_keys=[&](unsigned profile,A action,const unsigned (&source)[4],unsigned start=0) {
        auto &row=parsed.controls[profile][unsigned(action)];
        for(unsigned j=start;j<3;++j)row[j]=source[j-start];
    };
    const auto import_pad=[&](unsigned profile,A action,unsigned slot) {
        parsed.custom_controls[profile][unsigned(action)]=true;
        parsed.controls[profile][unsigned(action)]={recvx_pad_code(parsed.controller.bindings[slot]),0,0};
    };
    const auto base=recvx_keyboard_defaults();
    const auto custom=[&](unsigned slot) {
        return parsed.controller.bindings[slot]!=base.controller.bindings[slot];
    };
    const auto classic_custom=[&](unsigned slot) {
        return seen[slot] && memcmp(parsed.keys[slot],base.keys[slot],sizeof(parsed.keys[slot]))!=0;
    };
    // The device-level axis names seed independent movement, menu and
    // camera rows. After that only the chosen action may publish an axis.
    const auto half_axis=[&](unsigned index,bool negative) {
        const auto &axis=parsed.controller.axes[index];
        if(axis.empty() || axis=="none")return 0u;
        const bool invert=axis[0]=='-';
        return recvx_pad_code(axis.substr(invert?1:0)+(negative!=invert?"-":"+"));
    };
    const A look[]={A::LookUp,A::LookRight,A::LookDown,A::LookLeft};
    const A direction[]={A::Forward,A::Right,A::Back,A::Left};
    const A free_move[]={A::MoveUp,A::MoveRight,A::MoveDown,A::MoveLeft};
    const A menu[]={A::MenuUp,A::MenuRight,A::MenuDown,A::MenuLeft};
    for(unsigned j=0;j<4;++j) {
        const unsigned slot=j+12;
        for(unsigned p=0;p<2;++p) {
            const auto &source=p?parsed.shoulder_keys[slot]:parsed.keys[slot];
            if(p?shoulder_seen[slot]:seen[slot]) {
                import_keys(p,direction[j],source);
                import_keys(p,menu[j],source);
            }
            const unsigned axis=half_axis(1u-j%2u,j==0 || j==3);
            for(A action:{direction[j],menu[j]}) {
                auto &row=parsed.controls[p+2][unsigned(action)];
                row={recvx_pad_code(parsed.controller.bindings[slot]),p || action==menu[j]?axis:0u,0};
            }
            if(!p)parsed.controls[2][unsigned(free_move[j])]={axis,0,0};
            if(!p && !(j%2u))parsed.controls[2][unsigned(j?A::AimDown:A::AimUp)][1]=axis;
            if(p)parsed.controls[3][unsigned(look[j])][0]=half_axis(3u-j%2u,j==0 || j==3);
        }
    }
    if(classic_custom(3))import_keys(0,A::Aim,parsed.keys[3]);
    if(classic_custom(2))import_keys(0,A::Target,parsed.keys[2]);
    if(classic_custom(4))import_keys(0,A::Map,parsed.keys[4]);
    if(classic_custom(5)) {
        import_keys(0,A::Run,parsed.keys[5]);
        import_keys(0,A::QuickTurn,parsed.keys[5]);
        import_keys(0,A::Cancel,parsed.keys[5]);
    }
    if(classic_custom(8))import_keys(0,A::Options,parsed.keys[8]);
    if(classic_custom(11))import_keys(0,A::Inventory,parsed.keys[11]);
    if(classic_custom(10))import_keys(0,A::Inventory,parsed.keys[10],1);
    if(classic_custom(7) || classic_custom(6)) {
        const RecvxSlots aliases={parsed.keys[7][0],parsed.keys[6][0],parsed.keys[6][1]};
        for(A action:{A::Confirm,A::Interact,A::Fire})parsed.controls[0][unsigned(action)]=aliases;
    }
    if(shoulder_seen[2])import_keys(1,A::Run,parsed.shoulder_keys[2]);
    if(shoulder_seen[16])import_keys(1,A::Reload,parsed.shoulder_reload);
    if(shoulder_seen[17])import_keys(1,A::Light,parsed.shoulder_flashlight);
    if(shoulder_seen[10])import_keys(1,A::Inventory,parsed.shoulder_keys[10],1);
    // Preserve non-default custom slots while upgrading the old F/I/Tab layout.
    const auto changed=[&](unsigned slot) {
        return shoulder_seen[slot] && memcmp(parsed.shoulder_keys[slot],base.shoulder_keys[slot],
                                             sizeof(parsed.shoulder_keys[slot]))!=0;
    };
    if(changed(0))import_keys(1,A::Aim,parsed.shoulder_keys[0],1);
    if(changed(1))import_keys(1,A::Fire,parsed.shoulder_keys[1],1);
    if(changed(3))parsed.controls[1][unsigned(A::Aim)][2]=parsed.shoulder_keys[3][0];
    if(changed(4))import_keys(1,A::Map,parsed.shoulder_keys[4]);
    if(changed(5))import_keys(1,A::Cancel,parsed.shoulder_keys[5]);
    if(changed(7))import_keys(1,A::Confirm,parsed.shoulder_keys[7]);
    if(changed(8))import_keys(1,A::Options,parsed.shoulder_keys[8]);
    if(changed(11))parsed.controls[1][unsigned(A::Inventory)][0]=parsed.shoulder_keys[11][0];
    if(custom(0))import_pad(3,A::Aim,0);
    if(custom(1))import_pad(3,A::Fire,1);
    if(custom(2))import_pad(2,A::Target,2);
    if(custom(3))import_pad(2,A::Aim,3);
    if(custom(4))import_pad(2,A::Map,4);
    if(custom(5)) {
        import_pad(2,A::Run,5);
        import_pad(2,A::QuickTurn,5);
        import_pad(2,A::Cancel,5);
    }
    if(custom(6)) {
        for(A action:{A::Confirm,A::Interact,A::Fire})import_pad(2,action,6);
    }
    if(custom(8))import_pad(2,A::Options,8);
    if(custom(9))import_pad(3,A::Run,9);
    if(custom(10))import_pad(3,A::Light,10);
    if(custom(11))import_pad(2,A::Inventory,11);
    for(unsigned p=0;p<4;++p) {
        const auto &retired=retired_reset[p];
        RecvxSlots ignored{};
        if(!retired.empty() && retired!="default" && !recvx_control_parse(parsed,p>=2,retired,ignored)) {
            error="Invalid retired reset_layout binding in "+std::string(recvx_profiles[p]);
            return false;
        }
    }
    const bool japanese=recvx_japanese_buttons(parsed.pad_region);
    for(unsigned p=0;p<4;++p)for(unsigned n=0;n<recvx_control_count;++n) {
        auto &slots=parsed.controls[p][n];
        const auto &value=overrides[p][n];
        const auto defaults=recvx_default_slots(parsed,p,n,japanese);
        if(value=="default") {
            // Per-row reset bypasses old seed bindings and follows the region.
            slots=defaults;
            parsed.custom_controls[p][n]=false;
        } else if(!value.empty()) {
            parsed.custom_controls[p][n]=true;
            if(!recvx_control_parse_row(parsed,p,n,value,slots)) {
                error="Invalid bindings or reserved host key for "+recvx_control_key(p,n);
                return false;
            }
        } else for(unsigned j=0;j<3;++j) {
            if(p<2 && control_reserved(parsed,slots[j]))slots[j]=0;
            for(unsigned k=0;k<j;++k)if(slots[j]==slots[k] ||
                (p>=2 && recvx_control_button(slots[j])==recvx_control_button(slots[k])))slots[j]=0;
        }
        if(value.empty() && slots!=defaults)parsed.custom_controls[p][n]=true;
    }
    // Preserve existing bindings when an older layout inherits the keypad.
    // Mark a displaced default so the editor can explicitly restore it.
    for(A action:free_move) {
        const unsigned n=unsigned(action);
        auto &slots=parsed.controls[0][n];
        if(parsed.custom_controls[0][n] || !slots[0])continue;
        for(unsigned j=0;j<recvx_control_count;++j) {
            const auto &saved=parsed.controls[0][j];
            if(parsed.custom_controls[0][j] && std::find(saved.begin(),saved.end(),slots[0])!=saved.end()) {
                slots={};
                parsed.custom_controls[0][n]=true;
                break;
            }
        }
    }
    // A saved tank direction has priority over the inherited stick default.
    for (A action : free_move) {
        if (parsed.custom_controls[2][unsigned(action)])continue;
        auto &slots=parsed.controls[2][unsigned(action)];
        for (A tank : direction) {
            const auto &saved=parsed.controls[2][unsigned(tank)];
            if (std::find(saved.begin(),saved.end(),slots[0])!=saved.end()) {
                slots={};
                parsed.custom_controls[2][unsigned(action)]=true;
                break;
            }
        }
    }
    if(!recvx_pad_region(parsed,parsed.pad_region)) {
        error="Custom pad rows leave no separate button for Confirm, Back or Change map";
        return false;
    }
    // An explicit internal size wins a conflicting hand-edited INI, regardless
    // of section order. An aspect alone selects the corresponding default size.
    if(graphics_seen[8] || graphics_seen[0])
        parsed.wide_aspect=recvx_render_wide(parsed.graphics.internal_width?parsed.graphics.internal_width:640u,
                                            parsed.graphics.internal_height?parsed.graphics.internal_height:480u);
    else if(display_seen[5])recvx_select_aspect(parsed,parsed.wide_aspect);
    if(!gameplay_seen.count("enemy_damage_numbers"))parsed.enemy_damage_numbers=parsed.enemy_health!="off";
    config = parsed;
    error.clear();
    return true;
}

RecvxHostAction recvx_keyboard_host_action(const RecvxKeyboardConfig &config, unsigned key)
{
    if (key)
        for (unsigned i = 0; i < host_count; ++i)
            if (config.host_keys[i] == key) return static_cast<RecvxHostAction>(i);
    return RecvxHostAction::Count;
}

void recvx_keyboard_merge(const RecvxKeyboardConfig &config, const bool (&down)[256], bool focused,
                          uint8_t (&packet)[32], int &connected,bool shoulder)
{
    if (!focused)
    {
        recvx_input_keyboard_activity(0);
        memset(packet,0,sizeof(packet));
        connected=0;
        return;
    }
    if (!config.enabled) { recvx_input_keyboard_activity(0); return; }
    if (!connected)
        recvx_xinput_packet(XINPUT_GAMEPAD{}, packet);
    connected = 1;
    unsigned buttons = 0;
    for (unsigned i = 0; i < 16; ++i)
        for (unsigned key : (shoulder ? config.shoulder_keys : config.keys)[i])
            if (key && recvx_keyboard_host_action(config, key) == RecvxHostAction::Count && down[key])
                buttons |= 1u << i;
    // Resolve opposing keyboard directions to neutral; retain physical controller state.
    if ((buttons & 0x5000) == 0x5000)
        buttons &= ~0x5000u;
    if ((buttons & 0xA000) == 0xA000)
        buttons &= ~0xA000u;
    recvx_input_keyboard_activity(buttons);
    packet[2] &= static_cast<uint8_t>(~(buttons >> 8));
    packet[3] &= static_cast<uint8_t>(~buttons);
    const unsigned pressure[] = {0x2000, 0x8000, 0x1000, 0x4000, 0x10, 0x20,
                                 0x40,   0x80,   4,      1,      8,    2};
    for (unsigned i = 0; i < 12; ++i)
        if (buttons & pressure[i])
            packet[8 + i] = 255;
}

bool recvx_host_input_sample(const RecvxKeyboardConfig &config, bool focused, uint8_t (&packet)[32],
                             int &connected)
{
    if (!recvx_controller_sample(config.controller, focused, packet, connected))
        return false;
    bool down[256] = {};
    if (focused && config.enabled)
        for (const auto &binding : config.keys)
            for (unsigned key : binding)
                if (key && recvx_keyboard_host_action(config, key) == RecvxHostAction::Count)
                    down[key] = (GetAsyncKeyState(static_cast<int>(key)) & 0x8000) != 0;
    recvx_keyboard_merge(config, down, focused, packet, connected);
    return true;
}

bool recvx_host_input_sample_keys(const RecvxKeyboardConfig &config, bool focused,
                                  const bool (&down)[256], uint8_t (&packet)[32], int &connected)
{
    if (!focused)
    {
        recvx_input_keyboard_activity(0);
        recvx_controller_sample(config.controller,false,packet,connected);
        return true;
    }
    if (!recvx_controller_sample(config.controller, focused, packet, connected))
        return false;
    recvx_keyboard_merge(config, down, focused, packet, connected);
    return true;
}

std::string recvx_state_setting_value(const RecvxStateConfig &state, const std::string &name)
{
    if (name == "history_limit") return state.history_limit;
    if (name == "autosave") return state.autosave ? "true" : "false";
    if (name == "protect_auto") return state.protect_auto ? "true" : "false";
    if (name == "overlay") return state.autosave_overlay ? "true" : "false";
    if (name == "directory") return std::filesystem::path(state.directory).u8string();
    // Lookup does not mutate the configuration.
    auto copy = state;
    const auto *binding = state_named_binding(copy,name);
    return binding ? binding_name(*binding) : std::string();
}
bool recvx_keyboard_state_action(const RecvxKeyboardConfig &config, unsigned key,
    unsigned modifiers, RecvxStateCommand &command)
{
    if (modifiers >= RecvxStateModifierCount) return false;
    for (unsigned slot=0; slot<10; ++slot) {
        if (state_matches(config.states.save[slot],key,modifiers)) {
            command = {RecvxStateCommand::Kind::Save, int(slot), false}; return true;
        }
        if (state_matches(config.states.load[slot],key,modifiers)) {
            command = {RecvxStateCommand::Kind::Load, int(slot), false}; return true;
        }
    }
    const RecvxStateBinding *bindings[] = {&config.states.previous,&config.states.next,
        &config.states.save_current,&config.states.load_current,&config.states.history_key};
    const RecvxStateCommand::Kind kinds[] = {RecvxStateCommand::Kind::Previous,RecvxStateCommand::Kind::Next,
        RecvxStateCommand::Kind::Save,RecvxStateCommand::Kind::Load,RecvxStateCommand::Kind::History};
    for (unsigned i=0; i<std::size(bindings); ++i) if (state_matches(*bindings[i],key,modifiers)) {
        command = {kinds[i], -1, false}; return true;
    }
    return false;
}
bool recvx_keyboard_state_key(const RecvxKeyboardConfig &config, unsigned key)
{
    RecvxStateCommand command;
    for (unsigned modifiers=0; modifiers<RecvxStateModifierCount; ++modifiers)
        if (recvx_keyboard_state_action(config,key,modifiers,command)) return true;
    return false;
}
