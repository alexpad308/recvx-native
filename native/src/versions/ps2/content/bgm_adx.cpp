#include "versions/ps2/content/bgm_adx.h"
#include "versions/ps2/content/adx_lifecycle.h"
#include "versions/ps2/content/adx_owner.h"
#include "versions/ps2/cri/adx_original.h"
#include "platform/pc/modern/audio/xaudio_voice.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>

namespace recvx
{
namespace
{
uint16_t be16(const uint8_t *p)
{
    return static_cast<uint16_t>((static_cast<uint16_t>(p[0]) << 8) | p[1]);
}

uint32_t be32(const uint8_t *p)
{
    return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) | p[3];
}

struct Runtime
{
    std::unique_ptr<PcmVoice> voice;
    RecvxAdxSourceState source[4]{};
    unsigned play_flag = 0; /* Original AdxPlayFlag[0], not voice existence. */
    bool stop_observed = false;
    bool looping = false;
    bool bgm2 = false;
    uint32_t entry = 0, rate = 0;
    uint64_t total_frames = 0;
    unsigned submitted_buffers = 0;
};

Runtime runtime;
bool music_cover = false;
bool gallery_muted = false;
float music_gain(int volume)
{
    return music_cover || gallery_muted ? 0.0f : volume_gain(volume);
}

void prepare_bgm_fade_in(RecvxAdxSourceState *source, int rate, int volume)
{
    source[0].Volume = -127.0f;
    source[0].LimitMaxVol = volume < -20 ? float(volume + 20) : 0.0f;
    recvx_adx_source_request(source, 0, 1, rate + 1, 1);
}
} // namespace

bool decode_bgm_adx(const std::vector<uint8_t> &bytes, std::vector<int16_t> &pcm,
                    uint32_t &rate, uint32_t &channels, std::string &error)
{
    pcm.clear();
    rate = channels = 0;
    error.clear();
    if (bytes.size() < 0x12 || be16(bytes.data()) != 0x8000)
    {
        error = "ADX header is missing";
        return false;
    }
    // ADX stores the header length after the first four bytes.  CRI's
    // decoder returns this field plus four as the first payload offset.
    const uint32_t header_size = static_cast<uint32_t>(be16(bytes.data() + 2)) + 4u;
    const uint32_t encoding = bytes[4];
    const uint32_t block_size = bytes[5];
    const uint32_t bit_depth = bytes[6];
    channels = bytes[7];
    rate = be32(bytes.data() + 8);
    const uint32_t sample_count = be32(bytes.data() + 12);
    const uint32_t cutoff = be16(bytes.data() + 16);
    if (header_size < 0x12 || header_size > bytes.size() || encoding != 3 || block_size != 18 ||
        bit_depth != 4 || (channels != 1 && channels != 2) || rate < 8000 || rate > 48000 || !sample_count ||
        !cutoff || sample_count > rate * 600u)
    {
        error = "Unsupported ADX profile";
        rate = channels = 0;
        return false;
    }
    const uint64_t pairs = (static_cast<uint64_t>(sample_count) + 31u) / 32u;
    const uint64_t payload_bytes = pairs * block_size * channels;
    if (pairs > static_cast<uint64_t>(std::numeric_limits<int32_t>::max() / 2) ||
        payload_bytes > bytes.size() - header_size ||
        payload_bytes > static_cast<uint64_t>(std::numeric_limits<size_t>::max()))
    {
        error = "ADX payload is truncated";
        rate = channels = 0;
        return false;
    }
    const size_t decoded_samples = static_cast<size_t>(pairs) * 32u;
    std::vector<int16_t> left(decoded_samples), right(decoded_samples);
    // The pinned decoder performs 16-bit reads. Use aligned storage and copy
    // the bounded disk bytes instead of overlaying a packed host structure.
    std::vector<int16_t> input(static_cast<size_t>(pairs) * block_size);
    if (channels == 1)
    {
        auto *staged = reinterpret_cast<uint8_t *>(input.data());
        for (size_t block = 0; block < static_cast<size_t>(pairs); ++block)
        {
            const auto *source = bytes.data() + header_size + block * block_size;
            std::memcpy(staged + block * block_size * 2u, source, block_size);
            std::memcpy(staged + (block * 2u + 1u) * block_size, source, block_size);
        }
    }
    else
        std::memcpy(input.data(), bytes.data() + header_size, static_cast<size_t>(payload_bytes));
    int16_t left_delay[2] = {}, right_delay[2] = {}, k0 = 0, k1 = 0;
    ADX_GetCoefficient(static_cast<int32_t>(cutoff), static_cast<int32_t>(rate), &k0, &k1);
    const int32_t decoded_blocks = ADX_DecodeSteFloatAsSte(
        reinterpret_cast<int8_t *>(input.data()), static_cast<int32_t>(pairs * 2u), left.data(),
        left_delay, right.data(), right_delay, k0, k1);
    if (decoded_blocks != static_cast<int32_t>(pairs * 2u))
    {
        char message[128];
        std::snprintf(message, sizeof(message),
                      "ADX decoder stopped at block %d of %lld (payload_offset=%u)",
                      decoded_blocks, static_cast<long long>(pairs * 2), header_size);
        error = message;
        rate = channels = 0;
        return false;
    }
    pcm.resize(static_cast<size_t>(sample_count) * channels);
    for (uint32_t i = 0; i < sample_count; ++i)
    {
        if (channels == 1)
            pcm[i] = left[i];
        else
        {
            pcm[static_cast<size_t>(i) * 2u] = left[i];
            pcm[static_cast<size_t>(i) * 2u + 1u] = right[i];
        }
    }
    return true;
}

float volume_gain(int volume)
{
    const int index = -std::clamp(volume, -127, 0);
    const int attenuation = index <= 32 ? index * 2 :
                            index <= 64 ? 64 + (index - 32) * 6 :
                            index <= 96 ? 256 + (index - 64) * 8 :
                            index < 127 ? 512 + (index - 96) * 16 : 999;
    const float db = -static_cast<float>(attenuation) / 10.0f;
    return std::clamp(std::pow(10.0f, db / 20.0f), 0.0f, 1.0f);
}
} // namespace recvx

extern "C" int recvx_bgm_runtime_covered(void) { return recvx::music_cover ? 1 : 0; }

// Hosts own independent requests. Only the combined transition touches the
// current BGM voice. Release a request even if a lost device cannot restore
// gain, so the next room's voice does not inherit stale suppression.
static int change_bgm_mute(bool &request, bool next, bool other)
{
    if (request == next) return 0;
    auto &state = recvx::runtime;
    if (!other && state.voice) {
        std::string error;
        const float v = state.source[0].Volume;
        if (!std::isfinite(v) || v <= -128.0f || v >= 1.0f ||
            !state.voice->set_volume(next ? 0.0f : recvx::volume_gain(static_cast<int>(v)),error)) {
            request = false;
            return -1;
        }
    }
    request = next;
    return 0;
}
extern "C" int recvx_bgm_runtime_cover(int covered)
{
    return change_bgm_mute(recvx::music_cover,covered != 0,recvx::gallery_muted);
}
extern "C" int recvx_bgm_runtime_gallery_mute(int muted)
{
    return change_bgm_mute(recvx::gallery_muted,muted != 0,recvx::music_cover);
}

bool recvx::bgm2_subtitle_clock(uint32_t entry, BgmSubtitleClock &clock)
{
    if (!runtime.bgm2 || runtime.entry!=entry || music_cover || gallery_muted || !runtime.play_flag ||
        !runtime.voice || recvx_adx_runtime_sleeping() || !runtime.voice->healthy()) return false;
    clock = {runtime.entry,runtime.rate,runtime.total_frames,runtime.voice->played_samples()};
    return clock.played < clock.samples;
}

extern "C" void recvx_bgm_runtime_reset(void)
{
    recvx::runtime = {};
}
void recvx::bgm_adx_wakeup_commit(std::unique_ptr<PcmVoice> voice)
{
    runtime = {};
    runtime.voice = std::move(voice);
}
int recvx::bgm_adx_play_flag(unsigned *flag)
{
    if(!flag)return -2;
    *flag=runtime.play_flag;return 0;
}
void recvx::bgm_adx_clear_play_flag() { runtime.play_flag=0; }
int recvx::bgm_adx_monitor()
{
    if(!runtime.play_flag)return 0;
    if(!runtime.voice) {
        if(!runtime.stop_observed)return -1;
        runtime.play_flag=0;return 0; /* Only an accepted fade StopAdx. */
    }
    if(!runtime.voice->healthy())return -1;
    if(!runtime.looping && runtime.total_frames && runtime.submitted_buffers &&
       runtime.voice->completed_buffers()>=runtime.submitted_buffers &&
       runtime.voice->played_samples()>=runtime.total_frames)
        runtime.play_flag=0;
    return 0;
}
extern "C" int recvx_bgm_runtime_idle_ready(void)
{
    return recvx::runtime.voice && recvx::runtime.voice->healthy() &&
           recvx::runtime.voice->played_samples() == 0 &&
           recvx::runtime.voice->completed_buffers() == 0;
}
extern "C" int recvx_bgm_runtime_can_stop(void)
{
    return !recvx::runtime.voice || recvx::runtime.voice->healthy();
}

extern "C" int recvx_bgm_runtime_arrive_stopped(void)
{
    if (recvx_adx_runtime_sleeping() || !recvx_bgm_runtime_can_stop()) return -1;
    auto &state = recvx::runtime;
    // ADXT_StartAfs stops the old stream before rejecting file ID -1.
    // The sound monitor then retires AdxPlayFlag[0] for the stopped slot.
    recvx::prepare_bgm_fade_in(state.source, 120, -127);
    state.voice.reset();
    state.stop_observed = true;
    state.play_flag = 1u;
    state.looping = false;
    state.total_frames = 0;
    state.submitted_buffers = 0;
    return 0;
}

extern "C" int recvx_bgm_runtime_stop(int rate)
{
    if (rate < 0 || rate > 2550) return -2;
    if (!recvx_bgm_runtime_can_stop()) return -1;
    if (!rate) { recvx_bgm_runtime_reset(); return 0; }
    recvx::AdxFadeOut fade{};
    const int result = recvx::bgm_adx_prepare_fade_out(rate, fade);
    if (result) return result;
    recvx::bgm_adx_commit_fade_out(fade);
    return 0;
}
int recvx::bgm_adx_prepare_fade_out(int rate, AdxFadeOut &output)
{
    if (rate <= 0 || rate > 2550) return -2;
    if (!recvx_bgm_runtime_can_stop()) return -1;
    AdxFadeOut staged{};staged.state=runtime.source[0];
    recvx_adx_source_request(&staged.state,0,2,rate,1);
    output = staged;
    return 0;
}
void recvx::bgm_adx_commit_fade_out(const AdxFadeOut &fade)
{
    auto &state = runtime;
    state.source[0]=fade.state;
    std::fprintf(stderr, "BGM fade accepted: ticks=%d volume=%.3f output=%s\n",
                 state.source[0].FadeCntMax, state.source[0].Volume, state.voice ? "xaudio2" : "none");
}
extern "C" int recvx_bgm_runtime_fading(void) { return recvx::runtime.source[0].FadeFunc!=0; }
extern "C" int recvx_bgm_runtime_fade_volume(int volume,int frames)
{
    if(volume < -127 || volume > 0 || frames<0 || frames>65535)return -2;
    if(recvx_adx_runtime_sleeping() || !recvx_bgm_runtime_can_stop())return -1;
    recvx_adx_source_request_ex(recvx::runtime.source,0,-1,volume,frames);
    return 0;
}
extern "C" int recvx_bgm_runtime_set_volume(int volume)
{
    if (volume < -255 || volume>0) return -2;
    if (recvx_adx_runtime_sleeping() || !recvx_bgm_runtime_can_stop()) return -1;
    auto &state=recvx::runtime;
    /* The original table has128 entries. Only a used output dereferences it;
     * absent playback still receives the source Volume write. */
    if (state.voice) {
        if (volume < -127 || volume>0) return -2;
        std::string error;
        if (!state.voice->set_volume(recvx::music_gain(volume),error)) return -1;
    }
    state.source[0].Volume=static_cast<float>(volume);
    return 0;
}
extern "C" int recvx_bgm_runtime_fade_volume_ex(int start,int last,int frames)
{
    if (start < -255 || start>0 || last < -255 || last>0 || frames<0 || frames>65535) return -2;
    if (recvx_adx_runtime_sleeping() || !recvx_bgm_runtime_can_stop()) return -1;
    const auto &owner=recvx::runtime.source[0];
    if (start==-1 && (!std::isfinite(owner.Volume) || owner.Volume < -2147483648.0f ||
        owner.Volume>=2147483648.0f)) return -2;
    /* Existing whole RequestAdxFadeFunctionEx; frame0 retains VolSpeed. */
    recvx_adx_source_request_ex(recvx::runtime.source,0,start,last,frames);
    return 0;
}
extern "C" int recvx_bgm_runtime_snapshot(RecvxBgmFadeSnapshot *output)
{
    if(!output)return -2;
    const auto &s=recvx::runtime.source[0];
    *output={s.FadeFunc,s.FadeCntMax,recvx::runtime.voice?1:0,s.Volume,s.VolLast,s.VolSpeed,s.LimitMaxVol};
    return 0;
}
extern "C" int recvx_bgm_runtime_tick(void)
{
    auto &state = recvx::runtime;
    if (!state.source[0].FadeFunc || recvx_adx_runtime_sleeping()) return 0;
    if (!recvx_bgm_runtime_can_stop()) return -1;
    /* The original manager writes Volume/count/terminal fields before output.
     * Retain that accepted CPU prefix if the later device/table service fails. */
    const auto &owner=state.source[0];
    if (owner.FadeCntMax==std::numeric_limits<int>::min() ||
        !std::isfinite(owner.Volume) || !std::isfinite(owner.VolSpeed) ||
        !std::isfinite(owner.VolLast)) return -2;
    const float next=owner.Volume-owner.VolSpeed;
    const float terminal=owner.FadeCntMax<=0 ? owner.VolLast : next;
    if (!std::isfinite(next) || !std::isfinite(terminal) ||
        terminal < -2147483648.0f || terminal>=2147483648.0f) return -2;
    unsigned stop=0;recvx_adx_source_tick(state.source,&stop);
    if(stop&1u) {state.voice.reset();state.stop_observed=true;} /* Accepted StopAdx. */
    const float volume=state.source[0].Volume;
    std::string error;
    if (state.voice) {
        /* Preserve the real AdxVolTbl[128] boundary at the used output read.
         * Never clamp newly admitted byte-negated requests into that table. */
        const float index=-volume;
        if (index<=-1.0f || index>=128.0f) return -2;
        const int table_index=static_cast<int>(index);
        if (!state.voice->set_volume(recvx::music_gain(-table_index),error)) return -1;
    }
    if (!state.source[0].FadeFunc) {
        std::fprintf(stderr,"BGM fade complete: volume=%.3f stop=%u worker=VsyncFunc source=ExecAdxFadeManager\n",volume,stop&1u);
    }
    return 0;
}

static int read_bgm_entry(RecvxDisc *disc, const char *archive_name, uint32_t entry_index,
                          std::vector<uint8_t> &bytes, char *error, size_t error_size)
{
    auto report = [&](const char *message, int result) {
        if (error && error_size)
            std::snprintf(error, error_size, "%s", message);
        return result;
    };
    RecvxRange archive{}, entry{};
    RecvxAfs afs{};
    if (!recvx_disc_find(disc, archive_name, &archive) || !recvx_afs_open(disc, archive, &afs))
        return report(disc->error, -1);
    if (entry_index >= afs.count)
        return report("BGM entry outside AFS table", -2);
    if (!recvx_afs_entry(disc, &afs, entry_index, &entry) || !entry.size)
        return report(disc->error, -2);
    if (entry.size > static_cast<uint64_t>(std::numeric_limits<size_t>::max()))
        return report("BGM entry exceeds host address space", -2);
    bytes.resize(static_cast<size_t>(entry.size));
    if (!recvx_disc_read(disc, entry, 0, bytes.data(), bytes.size()))
        return report(disc->error, -1);
    return 0;
}

static bool authored_loop(const std::vector<uint8_t> &bytes, uint32_t &begin, uint32_t &end)
{
    if (bytes.size() < 48 || recvx::be16(bytes.data()+22)!=1 || recvx::be16(bytes.data()+26)!=1)
        return false;
    begin=recvx::be32(bytes.data()+28);
    end=recvx::be32(bytes.data()+36);
    return true;
}

bool recvx::play_disc_bgm_loop(RecvxDisc &disc, const char *archive, uint32_t index,
                               PcmVoice &voice, float gain, std::string &error)
{
    char detail[192]{};
    std::vector<uint8_t> bytes;
    if (!archive || !*archive) { error="Missing BGM archive"; return false; }
    if (read_bgm_entry(&disc,archive,index,bytes,detail,sizeof(detail))) {
        error=detail;
        return false;
    }
    std::vector<int16_t> pcm;
    uint32_t rate=0, channels=0, begin=0, end=0;
    if (!decode_bgm_adx(bytes,pcm,rate,channels,error)) return false;
    if (!authored_loop(bytes,begin,end)) { error="Missing authored ADX loop"; return false; }
    return voice.open(rate,error,channels) && voice.play_loop(pcm,gain,begin,end,error);
}

static int play_bgm(RecvxDisc *disc, const char *archive_name, uint32_t entry_index,
                    int fade_in_rate, int volume, char *error, size_t error_size,
                    const uint8_t *encoded, size_t encoded_size)
{
    auto report = [&](const char *message, int result) {
        if (error && error_size)
            std::snprintf(error, error_size, "%s", message);
        return result;
    };
    if (!disc || !archive_name || !*archive_name || fade_in_rate < 0 || fade_in_rate > 2550 ||
        volume < -255 || volume > 0)
        return report("invalid BGM parameters", -2);
    if (recvx_adx_runtime_sleeping())
        return report("ADX streams sleeping; WakeupAdxStream required", -1);
    std::vector<uint8_t> bytes;
    if (encoded) {
        if (!encoded_size || encoded_size > 16u * 1024u * 1024u) return -2;
        bytes.assign(encoded, encoded + encoded_size);
    } else {
        const int result=read_bgm_entry(disc,archive_name,entry_index,bytes,error,error_size);
        if (result) return result;
    }
    std::vector<int16_t> pcm;
    uint32_t rate = 0, channels = 0;
    std::string decode_error;
    if (!recvx::decode_bgm_adx(bytes, pcm, rate, channels, decode_error))
        return report(decode_error.c_str(), -2);
    auto next = std::make_unique<recvx::PcmVoice>();
    std::string voice_error;
    if (!next->open(rate, voice_error, channels))
        return report(voice_error.c_str(), -1);
    // Prime bounded device buffers before starting; replacement is published
    // only after all submissions and Start succeed. Existing BGM survives any
    // staging failure. This is PCM delivery, not a source synth/IOP clock.
    RecvxAdxSourceState source[4]{};
    recvx::prepare_bgm_fade_in(source, fade_in_rate, volume);
    const float initial_gain=recvx::music_gain(int(source[0].Volume));
    const size_t chunk_samples=static_cast<size_t>(rate)*8u*channels;
    unsigned buffers=0;
    uint32_t begin=0, end=0;
    const bool loop=authored_loop(bytes,begin,end);
    if (loop) {
        if (!next->play_loop(pcm,initial_gain,begin,end,voice_error))
            return report(voice_error.c_str(),-1);
        std::fprintf(stderr,"BGM authored loop accepted: begin=%u end=%u stop=script-owned\n",begin,end);
    } else if (pcm.size()>chunk_samples*16u) {
        // Preserve the existing whole-buffer path's supported rate/length
        // envelope until incremental ADX decoding is connected.
        if (!next->play(pcm,initial_gain,voice_error))
            return report(voice_error.c_str(),-1);
    } else {
        for (size_t offset=0;offset<pcm.size();offset+=chunk_samples) {
            const size_t count=std::min(chunk_samples,pcm.size()-offset);
            const std::vector<int16_t> chunk(pcm.begin()+offset,pcm.begin()+offset+count);
            if (!next->queue(chunk,voice_error)) return report(voice_error.c_str(),-1);
            ++buffers;
        }
        if (!next->start_queue(initial_gain,voice_error))
            return report(voice_error.c_str(),-1);
    }
    recvx::runtime = {};
    std::memcpy(recvx::runtime.source,source,sizeof(source));
    recvx::runtime.voice = std::move(next);
    recvx::runtime.play_flag = 1u;
    recvx::runtime.looping = loop;
    recvx::runtime.bgm2 = !encoded && archive_name && std::strcmp(archive_name,"BGM2.AFS")==0;
    recvx::runtime.entry = entry_index;
    recvx::runtime.rate = rate;
    recvx::runtime.total_frames = pcm.size()/channels;
    recvx::runtime.submitted_buffers = buffers?buffers:1u;
    if (buffers)
        std::fprintf(stderr,"BGM PCM queue accepted: buffers=%u capacity=16 "
                     "ownership=per-buffer completion=asynchronous\n",buffers);
    if (error && error_size)
        error[0] = 0;
    std::fprintf(stderr,
                 "BGM ADX playback accepted: archive=%s entry=%u rate=%u channels=%u "
                 "frames=%zu fade=%d volume=%d\n",
                 archive_name, entry_index, rate, channels, pcm.size() / channels, fade_in_rate,
                 volume);
    return 0;
}

extern "C" int recvx_bgm_runtime_play(RecvxDisc *disc, const char *archive_name,
                                       uint32_t entry_index, int fade_in_rate, int volume,
                                       char *error, size_t error_size)
{
    return play_bgm(disc, archive_name, entry_index, fade_in_rate, volume, error, error_size,
                    nullptr, 0);
}

extern "C" int recvx_bgm_runtime_play_bytes(RecvxDisc *disc, uint32_t entry_index,
                                             int fade_in_rate, int volume, char *error, size_t error_size,
                                             const uint8_t *encoded, size_t encoded_size)
{
    if (!encoded) return -2;
    return play_bgm(disc, "DC/BGM.AFS", entry_index, fade_in_rate, volume, error, error_size,
                    encoded, encoded_size);
}
