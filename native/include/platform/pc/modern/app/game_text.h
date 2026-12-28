#pragma once
#include "platform/pc/modern/app/ui_text.h"
#include "versions/ps2/runtime/message_runtime.h"
#include "versions/ps2/runtime/event_runtime.h"
#include <filesystem>

// Local, user-generated catalog. Empty path permits source-English Unicode;
// an explicitly configured malformed/missing catalog is an initialization error.
bool recvx_game_text_load(const std::filesystem::path &path);
std::wstring recvx_music_lyric(bool movie,unsigned number,unsigned frames,unsigned played,int relative);
std::wstring recvx_game_item_label(unsigned id,bool axe=false);
struct RecvxGameTextPresenter {
    RecvxUiTextTexture texture, subtitle_texture, clock_face, results, unlocks;
    uint64_t subtitle_generation = 0;
    uint64_t subtitle_observed_generation = ~uint64_t(0);
    unsigned subtitle_segment = ~0u;
    uint64_t subtitle_message_serial = 0, subtitle_message_room = 0;
    unsigned subtitle_message_segment = ~0u;
};
// Read-only presentation: accepted event identity plus the audio owner's clock.
namespace recvx { struct BgmSubtitleClock; }
using RecvxBgmSubtitleReader = bool (*)(uint32_t, recvx::BgmSubtitleClock &);
bool recvx_game_subtitle_draw(recvx::QuadRenderer &renderer,
    RecvxGameTextPresenter &presenter, const RecvxEventRuntime *event, bool movie = false,
    uint64_t movie_samples = ~uint64_t(0), RecvxBgmSubtitleReader bgm_reader = nullptr);
enum class RecvxGameTextLayout { Source, Document, DocumentTitle, InventoryPrompt, Examination, ItemBoxNames };
// Ordinary glyphs become Unicode; source symbols retain the original atlas.
// Replaced glyphs are marked only after the complete Unicode submission succeeds.
bool recvx_game_text_draw(recvx::QuadRenderer &renderer, RecvxGameTextPresenter &presenter,
    const RecvxMessageDrawList &draw, float offset_x, bool clip_canvas,
    bool (&replaced)[RECVX_MESSAGE_MAX_GLYPHS],
    RecvxGameTextLayout layout = RecvxGameTextLayout::Source,
    float document_scroll_x = 0);

// Exact actual source-call identity also admits empty regional messages.
std::wstring recvx_game_result_label(const RecvxMessageTextOrigin &origin);
bool recvx_game_computer_caption_draw(recvx::QuadRenderer &renderer,
    RecvxGameTextPresenter &presenter, const RecvxMessageTextOrigin &origin,
    float x, float y, bool &handled);
