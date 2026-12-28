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
    bool japanese() const {
        return !japanese_voice.empty() && recvx_ui_japanese_brand();
    }
    std::array<RecvxUiTextTexture,recvx::QuadRenderer::title_text_texture_capacity> text;
};
// Exact reviewed US Title atlas rectangles from Display*Plate, not OCR.
bool recvx_native_title_label(const RecvxTitleCommand &command, RecvxUiText &id);
// PC-only menu geometry; source command capture stays intact.
void recvx_native_title_layout(const RecvxTitleFrame &source, RecvxTitleFrame &output);
bool recvx_native_title_present(recvx::QuadRenderer &renderer, const RecvxTitleFrame &frame,
    recvx::TitlePlan &plan, RecvxNativeTitlePresenter &presenter);
