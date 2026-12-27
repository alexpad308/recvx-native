#pragma once
#include "platform/pc/modern/audio/xaudio_voice.h"
#include <memory>
#include "adx_fade_source.h"
#include <cstddef>

static_assert(sizeof(RecvxAdxSourceState) == 72 &&
    offsetof(RecvxAdxSourceState, FadeFunc) == 24 &&
    offsetof(RecvxAdxSourceState, Volume) == 32,
    "Review native x64 ADX owner layout; PS2 layout is not a host ABI");

// Internal, single-threaded ownership transfer after both wakeup devices have
// been staged. No source state or serialized pointer is exposed here.
namespace recvx
{
// Prepared on the serialized game thread. Commit only changes fade scalars;
// device failure is reported by the existing Vsync worker without consuming it.
struct AdxFadeOut {
    RecvxAdxSourceState state{};
};
int bgm_adx_play_flag(unsigned *flag);
int voice_adx_play_flag(unsigned *flag);
void bgm_adx_clear_play_flag();
void voice_adx_clear_play_flag();
int bgm_adx_monitor();
int voice_adx_monitor();
int bgm_adx_prepare_fade_out(int rate, AdxFadeOut &output);
int voice_adx_prepare_fade_out(uint16_t rate, AdxFadeOut &output);
int voice_adx_prepare_fade_in(uint16_t rate, AdxFadeOut &output);
void bgm_adx_commit_fade_out(const AdxFadeOut &fade);
void voice_adx_commit_fade_out(const AdxFadeOut &fade);
void bgm_adx_wakeup_commit(std::unique_ptr<PcmVoice> voice);
void voice_adx_wakeup_commit(std::unique_ptr<PcmVoice> voice);
}
