#pragma once
#include "platform/pc/modern/renderer/d3d11/quad.h"
#include "versions/ps2/runtime/typewriter_screen.h"
#include "platform/pc/modern/app/ui_text.h"
/* PC presenter owns the reserved texture generation. PS2 screen/menu own
 * source layout, resources and scalar transitions; no window/input calls. */
struct RecvxNativeTypewriterPresenter {
    recvx::QuadRenderer *renderer;
    bool published = false;
    RecvxUiTextTexture text;
};
bool recvx_native_typewriter_present(RecvxNativeTypewriterPresenter *presenter,
    const RecvxTypewriterScreen *screen, const RecvxTypewriterMenu *menu);
bool recvx_native_typewriter_lines(const RecvxTypewriterMenu &menu, std::vector<RecvxUiLine> &lines);
