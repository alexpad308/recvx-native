#include "versions/ps2/content/adx_lifecycle.h"
#include "versions/ps2/content/bgm_adx.h"
#include "versions/ps2/content/voice_adx.h"
#include "versions/ps2/content/adx_owner.h"
#include <cstdio>

namespace { bool sleeping = false; }
extern "C" int recvx_adx_runtime_sleeping(void) { return sleeping ? 1 : 0; }
extern "C" int recvx_adx_runtime_play_flag(unsigned slot,unsigned *flag)
{
    if(slot>=2u || !flag)return -2;
    return slot==0u?recvx::bgm_adx_play_flag(flag):recvx::voice_adx_play_flag(flag);
}
extern "C" int recvx_adx_runtime_monitor(void)
{
    const int result=recvx::bgm_adx_monitor();
    if(result)return result; /* Retain slot0 prefix if slot1 later fails. */
    return recvx::voice_adx_monitor();
}
extern "C" int recvx_adx_runtime_all_fade_slot(unsigned slot,int frames)
{
    if(slot>=2u || frames<=0 || frames>65535)return -2;
    const int result=slot==0u?recvx_bgm_runtime_fade_volume(-127,frames):
        recvx_voice_runtime_fade_volume(-127,frames);
    if(result)return result;
    if(slot==0u)recvx::bgm_adx_clear_play_flag();
    else recvx::voice_adx_clear_play_flag();
    return 0;
}
extern "C" int recvx_adx_runtime_prepare_fade_out(unsigned mask, uint16_t rate,
    RecvxAdxFadeOutStage *output)
{
    if (!output || mask & ~3u || !rate || rate > 2550) return -2;
    if (sleeping) return -1;
    recvx::AdxFadeOut bgm{}, voice{};
    if ((mask & 1u) && recvx::bgm_adx_prepare_fade_out(rate, bgm)) return -1;
    if ((mask & 2u) && recvx::voice_adx_prepare_fade_out(rate, voice)) return -1;
    RecvxAdxFadeOutStage staged{};
    staged.mask = mask;
    staged.state[0] = bgm.state;
    staged.state[1] = voice.state;
    *output = staged;
    return 0;
}
extern "C" void recvx_adx_runtime_commit_fade_out_slot(const RecvxAdxFadeOutStage *stage,
    unsigned slot)
{
    // Call-local successful admission precedes this serialized no-fail commit.
    // Do not query device health again after another source slot has changed.
    recvx::AdxFadeOut fade{};
    fade.state = stage->state[slot];
    if (slot == 0) recvx::bgm_adx_commit_fade_out(fade);
    else recvx::voice_adx_commit_fade_out(fade);
}
extern "C" int recvx_adx_runtime_fade_out(unsigned mask, uint16_t rate)
{
    RecvxAdxFadeOutStage stage{};
    const int result = recvx_adx_runtime_prepare_fade_out(mask, rate, &stage);
    if (result) return result;
    // Preserve the independent batch API: prepare every selected stream first.
    for (unsigned slot = 0; slot < 2; ++slot)
        if (mask & (1u << slot)) recvx_adx_runtime_commit_fade_out_slot(&stage, slot);
    return 0;
}
extern "C" int recvx_adx_runtime_voice_fade_in(uint16_t rate)
{
    if(sleeping)return -1;
    recvx::AdxFadeOut voice{};
    const int result=recvx::voice_adx_prepare_fade_in(rate,voice);
    if(result)return result;
    recvx::voice_adx_commit_fade_out(voice);return 0;
}
extern "C" int recvx_adx_runtime_sleep(void)
{
    if (sleeping) return 0;
    // Preflight before either destructive source stop. DestroyVoice synchronizes
    // device callbacks before releasing buffers; there is no resumable handle.
    if (!recvx_bgm_runtime_can_stop() || !recvx_voice_runtime_can_stop()) return -1;
    recvx_bgm_runtime_reset();
    std::fputs("Movie ADX handoff: StopBgm(0) device_released=true\n", stderr);
    recvx_voice_runtime_reset();
    std::fputs("Movie ADX handoff: StopVoice(0) device_released=true\n", stderr);
    sleeping = true;
    std::fputs("Movie ADX handoff: SleepAdxStream sleeping=1 live_streams=0\n", stderr);
    return 0;
}
extern "C" void recvx_adx_runtime_reset_session(void)
{
    recvx_bgm_runtime_reset();
    recvx_voice_runtime_reset();
    sleeping = false;
}
extern "C" int recvx_adx_runtime_wakeup(void)
{
    if (!sleeping) return 0; // Source WakeupAdxStream is idempotent.
    if (!recvx_voice_runtime_can_stop() || !recvx_bgm_runtime_can_stop()) return -1;
    try
    {
        // US AdxDef: 48 kHz stereo slot 0, mono slot 1. Source RecoverType=2
        // and ReloadSector=-1 concern CRI compressed-sector streaming; native
        // requests decode bounded local data before submission. No old stream
        // cursor, fade, or queued buffers survive SleepAdxStream.
        auto bgm = std::make_unique<recvx::PcmVoice>();
        auto voice = std::make_unique<recvx::PcmVoice>();
        std::string error;
        if (!bgm->open(48000, error, 2) || !voice->open(48000, error, 1) ||
            !bgm->healthy() || !voice->healthy())
        {
            std::fprintf(stderr, "Movie ADX wakeup failed: %s sleeping=1 commit=false\n", error.c_str());
            return -1;
        }
        recvx::bgm_adx_wakeup_commit(std::move(bgm));
        recvx::voice_adx_wakeup_commit(std::move(voice));
        sleeping = false;
        std::fputs("Movie ADX wakeup: streams=2 rate=48000 channels=2/1 queued=0 fades=0 sleeping=0 resumed=false\n", stderr);
        return 0;
    }
    catch (const std::bad_alloc &)
    {
        std::fputs("Movie ADX wakeup failed: allocation sleeping=1 commit=false\n", stderr);
        return -1;
    }
}
