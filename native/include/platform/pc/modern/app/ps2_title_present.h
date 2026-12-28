#pragma once
#include "platform/pc/modern/app/ui_text.h"
#include "versions/ps2/ninja/title_render.h"
#include <array>
struct RecvxNativeTitlePresenter {
    std::vector<uint8_t> japanese_voice;
    RecvxUiTextTexture legal;
    struct Target {RecvxUiText id;float left,top,right,bottom;};
    std::vector<Target> targets;
    int target_mode=-1;
    int play_style=-1;
    enum class Artwork { Original, US, JP };
    Artwork artwork(const recvx::QuadRenderer &renderer) const {
        // The original plate already includes the US wordmark. Keep each
        // replacement logo paired with its clean background and title call.
        constexpr unsigned art=recvx::QuadRenderer::title_art_slot;
        if(!renderer.artwork_available(art))return Artwork::Original;
        if(recvx_ui_japanese_brand() && !japanese_voice.empty() && renderer.texture_available(art+2u))
            return Artwork::JP;
        return renderer.texture_available(art+1u) ? Artwork::US : Artwork::Original;
    }
    std::array<RecvxUiTextTexture,recvx::QuadRenderer::title_text_texture_capacity> text;
};
// Exact reviewed US Title atlas rectangles from Display*Plate, not OCR.
bool recvx_native_title_label(const RecvxTitleCommand &command, RecvxUiText &id);
// PC-only menu geometry; source command capture stays intact.
void recvx_native_title_layout(const RecvxTitleFrame &source, RecvxTitleFrame &output);
bool recvx_native_title_present(recvx::QuadRenderer &renderer, const RecvxTitleFrame &frame,
    recvx::TitlePlan &plan, RecvxNativeTitlePresenter &presenter);
