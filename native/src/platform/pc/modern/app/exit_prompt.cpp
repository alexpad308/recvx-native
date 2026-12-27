#include "platform/pc/modern/app/exit_prompt.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

RecvxExitDecision RecvxExitPrompt::step(const RecvxKeyboardConfig &config,
    const bool (&pressed)[256], bool in_game)
{
    bool confirm = false, other = false;
    for (unsigned key = 1; key < 256; ++key) {
        if (!pressed[key]) continue;
        bool mapped = false;
        for (unsigned binding : config.soft_reset) if (binding == key) mapped = true;
        if (mapped) confirm = true; else other = true;
    }
    if (active) {
        // Cancellation wins when independent keys arrive in the same frame.
        if (other || confirm) {
            active = false;
            return other ? RecvxExitDecision::Cancel : gameplay ? RecvxExitDecision::Title : RecvxExitDecision::Quit;
        }
    } else if (confirm) {
        active = true;
        gameplay = in_game;
        return RecvxExitDecision::Open;
    }
    return RecvxExitDecision::None;
}

std::string recvx_exit_key_label(const RecvxKeyboardConfig &config)
{
    for (unsigned key : config.soft_reset) {
        if (!key) continue;
        const auto name=recvx_keyboard_key_name(key);
        if(name!="None")return name;
    }
    return "the return key";
}

bool recvx_exit_prompt_release(recvx::QuadRenderer &renderer, bool &published)
{
    if (published && !renderer.release_texture(recvx::QuadRenderer::exit_prompt_texture_slot)) return false;
    published = false;
    return true;
}

bool recvx_exit_prompt_draw(recvx::QuadRenderer &renderer, const RecvxKeyboardConfig &config,
    bool gameplay, float seconds, bool &published)
{
    if (!std::isfinite(seconds) || seconds < 0) return false;
    constexpr unsigned width = 640, height = 120;
    const auto label=recvx_exit_key_label(config);
    const std::wstring key(label.begin(),label.end());
    const auto action=gameplay ? RecvxUiText::ReturnConfirm : RecvxUiText::QuitConfirm;
    const auto offset=std::wstring(recvx_ui_text(action)).find(L"{key}");
    const std::vector<std::wstring> full = {
        recvx_ui_key_text(action,key),
        recvx_ui_text(gameplay ? RecvxUiText::Resume : RecvxUiText::CancelTitle),
        gameplay ? recvx_ui_text(RecvxUiText::Unsaved) : L""
    };
    const auto next_character=[](const std::wstring &text,size_t unit) {
        const wchar_t first=text[unit++];
        if (first>=0xd800 && first<=0xdbff && unit<text.size() &&
            text[unit]>=0xdc00 && text[unit]<=0xdfff) ++unit;
        return unit;
    };
    size_t total=0;
    for (const auto &line:full)
        for (size_t unit=0;unit<line.size();unit=next_character(line,unit)) ++total;
    // The prompt is a fixed black screen with a typewriter reveal. One complete
    // message appears in just under one second; source input/state stays paused.
    const double reveal=std::clamp(seconds/0.95,0.0,1.0);
    size_t visible=static_cast<size_t>(std::floor(double(total)*reveal+1e-9));
    std::vector<RecvxUiLine> lines;
    for (unsigned i=0;i<full.size();++i) {
        size_t units=0;
        while (units<full[i].size() && visible) {
            units=next_character(full[i],units);
            --visible;
        }
        lines.push_back({full[i],0,int(i)*36,640,34,22,0xffffffffu,true});
        lines.back().visible_units=units;
        recvx_ui_menu_style(lines.back(),i==1?RecvxMenuRole::Button:RecvxMenuRole::Body);
        lines.back().region=RecvxUiRegion::ExitPrompt;
        // Keep the original text for measurement, reveal timing and art-free builds.
        if(i==0 && offset!=std::wstring::npos) {
            lines.back().key_offset=offset;
            lines.back().prompt=label;
        }
    }
    RecvxUiBitmap bitmap;
    if (!recvx_ui_raster(width,height,lines,bitmap,renderer.ui_pixel_density()) ||
        !renderer.texture_slot(recvx::QuadRenderer::exit_prompt_texture_slot,
            bitmap.width,bitmap.height,bitmap.rgba.data(),bitmap.rgba.size())) return false;
    published = true;
    const float black[4] = {0,0,0,1};
    const recvx::Quad quad = {0,180,640,180+height,0,0,1,1,{1,1,1,1}};
    return renderer.clear(black) && renderer.finish_scene() && renderer.select_texture(recvx::QuadRenderer::exit_prompt_texture_slot) &&
        renderer.draw(quad,true,true) && !renderer.debug_errors();
}
