#pragma once
#include "platform/pc/modern/input/keyboard.h"
#include "platform/pc/modern/renderer/d3d11/quad.h"

enum class RecvxExitDecision { None, Open, Cancel, Title, Quit };

// PC-owned confirmation. The caller supplies non-repeating keyboard edges.
struct RecvxExitPrompt {
    bool active = false, gameplay = false;
    RecvxExitDecision step(const RecvxKeyboardConfig &config, const bool (&pressed)[256],
                          bool in_game);
};
std::string recvx_exit_key_label(const RecvxKeyboardConfig &config);
bool recvx_exit_prompt_draw(recvx::QuadRenderer &renderer, const RecvxKeyboardConfig &config,
                           bool gameplay, float seconds, bool &published);
bool recvx_exit_prompt_release(recvx::QuadRenderer &renderer, bool &published);
