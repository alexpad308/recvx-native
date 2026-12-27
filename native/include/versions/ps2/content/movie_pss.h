#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace recvx {
enum class MoviePssResult { ok, malformed, unsupported, budget };
struct MoviePcm {
    uint32_t rate = 0, channels = 0, block_bytes = 0;
    uint64_t first_pts = 0, last_pts = 0;
    uint32_t packets = 0;
    std::vector<int16_t> samples; // interleaved signed PCM frames
};
// Bounded US PSS profile: MPEG-2 packets, private prefix ff/a0/00/00,
// SShd codec 1, 48kHz stereo, 512-byte channel blocks. No playback/clock claim.
// Output is published only after complete framing and body validation.
MoviePssResult decode_movie_pss_pcm(const uint8_t *data, size_t size, MoviePcm &out,
                                  std::string &error, size_t max_pcm_bytes = 64u*1024u*1024u);
// Local playback bridge for tools which cannot demux the PS2 private stream.
// Standard little-endian PCM WAVE, with no resampling or gain change.
bool movie_pcm_wave(const MoviePcm &pcm, std::vector<uint8_t> &out, std::string &error);
}
