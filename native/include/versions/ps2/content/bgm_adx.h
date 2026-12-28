#pragma once

#include "host/disc/disc.h"
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
#include <string>
#include <vector>

namespace recvx
{
struct BgmSubtitleClock {
    uint32_t entry, rate;
    uint64_t samples, played;
};
bool bgm2_subtitle_clock(uint32_t entry, BgmSubtitleClock &clock);
float volume_gain(int volume);
class PcmVoice;
// Modal playback owns its own voice and never publishes room ADX state.
bool play_disc_bgm_loop(RecvxDisc &disc, const char *archive, uint32_t index,
                        PcmVoice &voice, float gain, std::string &error);
// Decode the narrow ADX profile used by the production BGM entry. The output
// is interleaved signed 16-bit PCM and is cleared on every failure.
bool decode_bgm_adx(const std::vector<uint8_t> &bytes, std::vector<int16_t> &pcm,
                    uint32_t &rate, uint32_t &channels, std::string &error);
}

extern "C"
{
#endif

/* Lazily creates the native BGM voice. Reset is safe before the first play and
   synchronizes/reclaims a previously submitted voice. */
void recvx_bgm_runtime_reset(void);
/* Host replacement music suppresses just the ADX BGM output. Its source
 * state, fades and completion clock keep running. Pair calls on game thread. */
int recvx_bgm_runtime_cover(int covered);
int recvx_bgm_runtime_covered(void);
/* Independent of the arena cover. A gallery session can span room resets. */
int recvx_bgm_runtime_gallery_mute(int muted);
int recvx_bgm_runtime_can_stop(void);
int recvx_bgm_runtime_stop(int rate);
/* Deferred room arrival may reach the original ADX start with a stopped BGM ID. */
int recvx_bgm_runtime_arrive_stopped(void);
int recvx_bgm_runtime_tick(void);
int recvx_bgm_runtime_fading(void);
int recvx_bgm_runtime_fade_volume(int volume, int frames);
/* Source SetVolumeAdx: device first, then Volume; fade fields stay live.
 * Explicit fade accepts unsigned-byte-negated operands without clamping. */
int recvx_bgm_runtime_set_volume(int volume);
int recvx_bgm_runtime_fade_volume_ex(int start, int last, int frames);
typedef struct RecvxBgmFadeSnapshot {
    int function, count, active;
    float volume, last, speed, limit;
} RecvxBgmFadeSnapshot;
int recvx_bgm_runtime_snapshot(RecvxBgmFadeSnapshot *output);
int recvx_bgm_runtime_idle_ready(void);
int recvx_bgm_runtime_play_bytes(RecvxDisc *disc, uint32_t entry_index, int fade_in_rate,
                                 int volume, char *error, size_t error_size,
                                 const uint8_t *encoded, size_t encoded_size);
int recvx_bgm_runtime_play(RecvxDisc *disc, const char *archive_name, uint32_t entry_index,
                           int fade_in_rate, int volume, char *error, size_t error_size);

#ifdef __cplusplus
}
#endif
