#include "versions/ps2/content/voice_adx.h"
#include "versions/ps2/runtime/title_state_host.h"
#include "versions/ps2/content/adx_lifecycle.h"
#include "versions/ps2/content/adx_owner.h"

#include "versions/ps2/content/bgm_adx.h"
#include "platform/pc/modern/audio/xaudio_voice.h"

#include <algorithm>
#include <cstdio>
#include <limits>
#include <memory>
#include <string>
#include <vector>

namespace
{
struct VoiceRuntime
{
    RecvxDisc *disc = nullptr;
    std::unique_ptr<recvx::PcmVoice> voice;
    uint16_t number = 0;
    uint64_t generation = 0;
    uint32_t sample_rate = 0;
    uint64_t total_samples = 0;
    bool system_voice = false;
    bool active = false;
    unsigned play_flag = 0; /* Source flag is independent of subtitle active. */
    bool stop_observed = false;
    bool paused = false;
    bool started = false;
    bool ended = false;
    bool clock_logged = false;
    RecvxAdxSourceState source[4]{};
};

VoiceRuntime runtime;

int required(const char *reason)
{
    std::fprintf(stderr, "Event ADX voice required: %s\n", reason);
    return -1;
}
}

extern "C" void recvx_voice_runtime_attach(RecvxDisc *disc)
{
    /* Monitor attach is a title/room ownership boundary even when the same
     * extracted-disc object is reused. Do not carry an old voice across it. */
    recvx_voice_runtime_reset();
    runtime.disc = disc;
}

extern "C" void recvx_voice_runtime_reset(void)
{
    runtime.voice.reset();
    runtime.number = 0;
    runtime.system_voice = false;
    ++runtime.generation;
    runtime.sample_rate = 0;
    runtime.total_samples = 0;
    runtime.active = false;
    runtime.play_flag = 0;
    runtime.stop_observed = false;
    runtime.paused = false;
    runtime.started = false;
    runtime.ended = false;
    runtime.clock_logged = false;
    std::memset(runtime.source,0,sizeof(runtime.source));
}

static int load_voice(uint16_t voice_number, uint8_t mode, uint16_t fade_rate,
                      bool paused, const char *archive_name,
                      const uint8_t *encoded = nullptr, size_t encoded_size = 0)
{
    if (!runtime.disc || mode > 2)
        return -2;
    if (recvx_adx_runtime_sleeping())
        return required("ADX streams sleeping; WakeupAdxStream required");
    /* PlayVoiceEx2 mode1 requests the existing ADX slot's fade before
     * starting its replacement stream. Preserve its current volume/limit;
     * FirstVolume=1 means keep Volume, not force a silent start. */
    if (mode != 1)
        return required("camera-relative voice pan semantics are not bound");
    RecvxAdxSourceState source[4];
    std::memcpy(source,runtime.source,sizeof(source));
    if (fade_rate) recvx_adx_source_request(source,0,1,fade_rate,1);
    else source[0].Volume=0.0f;
    const float initial_gain=recvx::volume_gain(int(source[0].Volume));

    std::vector<uint8_t> bytes;
    if (encoded) {
        if (!encoded_size || encoded_size > 16u * 1024u * 1024u) return -2;
        bytes.assign(encoded, encoded + encoded_size);
    } else {
        RecvxRange archive_range{}, entry{};
        RecvxAfs archive{};
        if (!recvx_disc_find(runtime.disc, archive_name, &archive_range) ||
            !recvx_afs_open(runtime.disc, archive_range, &archive))
            return required(runtime.disc->error);
        if (voice_number >= archive.count)
            return -2;
        if (!recvx_afs_entry(runtime.disc, &archive, voice_number, &entry) || !entry.size ||
            entry.size > 16u * 1024u * 1024u)
            return -2;

        bytes.resize(static_cast<size_t>(entry.size));
        if (!recvx_disc_read(runtime.disc, entry, 0, bytes.data(), bytes.size()))
            return required(runtime.disc->error);
    }
    std::vector<int16_t> pcm;
    uint32_t rate = 0, channels = 0;
    std::string decode_error;
    if (!recvx::decode_bgm_adx(bytes, pcm, rate, channels, decode_error) || channels != 1)
        return -2;

    /* Stage a replacement completely before publishing it. This preserves a
     * currently playing voice if allocation, decode or device submission fails. */
    auto next = std::make_unique<recvx::PcmVoice>();
    std::string voice_error;
    const bool submitted = next->open(rate, voice_error, channels) &&
        (paused ? next->play_paused(pcm, initial_gain, voice_error) :
                  next->play(pcm, initial_gain, voice_error));
    if (!submitted)
        return required(voice_error.c_str());
    runtime.voice = std::move(next);
    runtime.number = voice_number;
    runtime.system_voice = std::strcmp(archive_name,"ADV.AFS")==0;
    ++runtime.generation;
    runtime.sample_rate = rate;
    runtime.total_samples = pcm.size();
    runtime.active = true;
    runtime.play_flag = 1u;
    runtime.stop_observed = false;
    runtime.paused = paused;
    runtime.started = !paused;
    runtime.ended = false;
    runtime.clock_logged = false;
    std::memcpy(runtime.source,source,sizeof(source));
    std::fprintf(stderr,
                 "Event ADX voice accepted: archive=%s entry=%u rate=%u channels=%u "
                 "frames=%zu mode=1 fade=%u fade_ticks=%d volume=%.3f target=%.3f paused=%s output=xaudio2\n",
                 archive_name, static_cast<unsigned>(voice_number), rate, channels, pcm.size(),
                 unsigned(fade_rate),source[0].FadeCntMax,source[0].Volume,source[0].VolLast,
                 paused ? "true" : "false");
    return 0;
}

void recvx::voice_adx_wakeup_commit(std::unique_ptr<PcmVoice> voice)
{
    recvx_voice_runtime_reset();
    runtime.voice = std::move(voice);
}
int recvx::voice_adx_play_flag(unsigned *flag)
{
    if(!flag)return -2;
    if(!runtime.disc)return -1;
    *flag=runtime.play_flag;return 0;
}
void recvx::voice_adx_clear_play_flag() { runtime.play_flag=0; }
int recvx::voice_adx_monitor()
{
    if(!runtime.play_flag)return 0;
    if(!runtime.disc)return -1;
    if(!runtime.voice) {
        if(!runtime.stop_observed)return -1;
        runtime.play_flag=0;return 0; /* Only an accepted fade StopAdx. */
    }
    if(!runtime.voice->healthy())return -1;
    if(runtime.started && !runtime.paused && runtime.total_samples &&
       runtime.voice->completed_buffers()!=0 &&
       runtime.voice->played_samples()>=runtime.total_samples)
        runtime.play_flag=0;
    return 0;
}
extern "C" int recvx_voice_runtime_idle_ready(void)
{
    return runtime.disc && !runtime.active && !runtime.paused && !runtime.source[0].FadeFunc &&
           runtime.voice && runtime.voice->healthy() &&
           runtime.voice->played_samples() == 0 && runtime.voice->completed_buffers() == 0;
}

extern "C" int recvx_voice_runtime_system(unsigned number)
{
    if(number>11u)return -2;
    return load_voice(static_cast<uint16_t>(number+16u),1,0,false,"ADV.AFS");
}

extern "C" int recvx_voice_runtime_on_bytes(uint16_t voice_number, uint8_t mode, uint16_t fade_rate,
                                             const uint8_t *encoded, size_t encoded_size)
{
    if (!sys || !encoded) return -2;
    return load_voice(voice_number, mode, fade_rate, false, "DC/VOICE.AFS", encoded, encoded_size);
}

extern "C" int recvx_voice_runtime_on(void *, uint8_t position_kind,
                                       uint8_t position_index, uint16_t voice_number,
                                       uint8_t mode, uint16_t fade_rate)
{
    (void)position_kind;
    (void)position_index;
    if (!sys) return required("event voice SYS archive selector is not attached");
    return load_voice(voice_number, mode, fade_rate, false,
        (sys->ss_flg & 1u) ? "VOICE2.AFS" : "VOICE1.AFS");
}

extern "C" int recvx_voice_runtime_wait(void *, uint8_t position_kind,
                                         uint8_t position_index, uint16_t voice_number,
                                         uint8_t mode, uint16_t fade_rate)
{
    (void)position_kind;
    (void)position_index;
    if (!sys) return required("event voice SYS archive selector is not attached");
    return load_voice(voice_number, mode, fade_rate, true,
        (sys->ss_flg & 1u) ? "VOICE2.AFS" : "VOICE1.AFS");
}

extern "C" int recvx_voice_runtime_start(void *)
{
    if (recvx_adx_runtime_sleeping())
        return required("ADX streams sleeping; WakeupAdxStream required");
    if (!runtime.active || !runtime.voice || !runtime.paused)
        return required("ContinuePlayVoice requested without a paused host voice");
    std::string error;
    if (!runtime.voice->resume(error))
        return required(error.c_str());
    runtime.paused = false;
    runtime.started = true;
    runtime.clock_logged = false;
    std::fprintf(stderr, "Event ADX voice continued: output=xaudio2 accepted=true\n");
    return 0;
}

extern "C" int recvx_voice_runtime_can_stop(void)
{
    return runtime.disc && (!runtime.voice || runtime.voice->healthy());
}
extern "C" int recvx_voice_runtime_is_paused(void)
{
    return runtime.active && runtime.paused && runtime.voice && runtime.voice->healthy() &&
           runtime.voice->played_samples()==0;
}

extern "C" int recvx_voice_runtime_snapshot(RecvxVoiceRuntimeSnapshot *snapshot)
{
    if (!snapshot) return -2;
    snapshot->generation = runtime.generation;
    snapshot->voice_number = runtime.system_voice ? UINT16_MAX : runtime.number;
    snapshot->active = runtime.active && !runtime.system_voice ? 1u : 0u;
    snapshot->paused = runtime.paused ? 1u : 0u;
    snapshot->started = runtime.started ? 1u : 0u;
    snapshot->ended = runtime.ended ? 1u : 0u;
    snapshot->sample_rate = runtime.sample_rate;
    snapshot->total_samples = runtime.total_samples;
    snapshot->played_samples = runtime.voice ? runtime.voice->played_samples() : 0;
    return runtime.disc ? 0 : -1;
}

extern "C" int recvx_voice_runtime_off(void *, uint16_t stop_rate)
{
    if (!runtime.disc)
        return required("voice archive owner is not attached");
    if (stop_rate != 0)
    {
        recvx::AdxFadeOut fade{};
        const int result = recvx::voice_adx_prepare_fade_out(stop_rate, fade);
        if (result) return result;
        recvx::voice_adx_commit_fade_out(fade);
        return 0;
    }
    if (runtime.active && (!runtime.voice || !runtime.voice->healthy()))
        return required("zero-rate stop requested with an unhealthy host voice");
    if (!runtime.active || !runtime.voice) {
        runtime.play_flag=0;
        /* StopAdx retains Volume/Limit/fade; session reset owns their clear. */
        std::fprintf(stderr, "Event ADX voice stopped: fade=0 active=false output=none accepted=true\n");
        return 0;
    }
    RecvxAdxSourceState controls[4];
    std::memcpy(controls, runtime.source, sizeof(controls));
    recvx_voice_runtime_reset();
    std::memcpy(runtime.source, controls, sizeof(controls));
    std::fprintf(stderr, "Event ADX voice stopped: fade=0 output=xaudio2 accepted=true\n");
    return 0;
}

int recvx::voice_adx_prepare_fade_out(uint16_t rate, AdxFadeOut &output)
{
    if (!rate) return -2;
    if (!runtime.disc || (runtime.voice && !runtime.voice->healthy()) ||
        (runtime.active && !runtime.voice)) return -1;
    AdxFadeOut staged{};staged.state=runtime.source[0];
    recvx_adx_source_request(&staged.state,0,2,rate,1);
    output = staged;
    return 0;
}
int recvx::voice_adx_prepare_fade_in(uint16_t rate, AdxFadeOut &output)
{
    if(!rate || rate>2550)return -2;
    if(!runtime.disc || (runtime.voice && !runtime.voice->healthy()) ||
       (runtime.active && !runtime.voice))return -1;
    AdxFadeOut staged{};staged.state=runtime.source[0];
    recvx_adx_source_request(&staged.state,0,1,rate,1);
    output=staged;return 0;
}
void recvx::voice_adx_commit_fade_out(const AdxFadeOut &fade)
{
    runtime.source[0]=fade.state;
    std::fprintf(stderr,"Event ADX voice fade accepted: ticks=%d volume=%.3f->%.3f worker=vsync source=adxwrap output=%s\n",
        fade.state.FadeCntMax,fade.state.Volume,fade.state.VolLast,runtime.voice?"xaudio2":"none");
}

extern "C" int recvx_voice_runtime_fade_volume(int volume,int frames)
{
    if(volume < -127 || volume > 0 || frames < 0 || frames > 65535)return -2;
    if(recvx_adx_runtime_sleeping() || !recvx_voice_runtime_can_stop())return -1;
    recvx_adx_source_request_ex(runtime.source,0,-1,volume,frames);
    return 0;
}
extern "C" int recvx_voice_runtime_tick(void)
{
    if (runtime.voice && !runtime.voice->healthy())
        return required("ADX voice lost its host voice");
    /* The voice clock advances independently of the optional source fade
     * worker. Natural one-shot completion must therefore be observed even
     * when no bhVoiceOff fade is active. */
    if (runtime.active && runtime.started && runtime.voice &&
        runtime.voice->completed_buffers() != 0 &&
        runtime.total_samples != 0 &&
        runtime.voice->played_samples() >= runtime.total_samples) {
        runtime.active = false;
        runtime.ended = true;
        std::fprintf(stderr, "Event ADX voice ended: generation=%llu voice=%u samples=%llu\n",
            static_cast<unsigned long long>(runtime.generation),
            static_cast<unsigned>(runtime.number),
            static_cast<unsigned long long>(runtime.total_samples));
        std::fprintf(stderr,
            "Subtitle voice clock: generation=%llu voice=%u started=1 active=0 ended=1 "
            "played_samples=%llu total_samples=%llu sample_rate=%u boundary=VsyncFunc\n",
            static_cast<unsigned long long>(runtime.generation),
            static_cast<unsigned>(runtime.number),
            static_cast<unsigned long long>(runtime.voice->played_samples()),
            static_cast<unsigned long long>(runtime.total_samples), runtime.sample_rate);
    }
    if (runtime.active && runtime.started && runtime.voice && !runtime.clock_logged) {
        runtime.clock_logged = true;
        std::fprintf(stderr,
            "Subtitle voice clock: generation=%llu voice=%u started=1 active=1 ended=0 "
            "played_samples=%llu total_samples=%llu sample_rate=%u boundary=VsyncFunc\n",
            static_cast<unsigned long long>(runtime.generation),
            static_cast<unsigned>(runtime.number),
            static_cast<unsigned long long>(runtime.voice->played_samples()),
            static_cast<unsigned long long>(runtime.total_samples), runtime.sample_rate);
    }
    if(recvx_adx_runtime_sleeping() || !runtime.source[0].FadeFunc)return 0;
    RecvxAdxSourceState staged[4];std::memcpy(staged,runtime.source,sizeof(staged));
    unsigned stop=0;recvx_adx_source_tick(staged,&stop);
    std::string error;
    if(runtime.voice && !runtime.voice->set_volume(recvx::volume_gain(int(staged[0].Volume)),error))
        return required(error.c_str());
    std::memcpy(runtime.source,staged,sizeof(staged));
    if(stop&1u) {runtime.voice.reset();runtime.active=false;runtime.stop_observed=true;}
    if(!runtime.source[0].FadeFunc)
        std::fprintf(stderr,"Event ADX voice fade complete: volume=%.3f stop=%u output=%s\n",
            runtime.source[0].Volume,stop&1u,runtime.voice?"xaudio2":"none");
    return 0;
}
