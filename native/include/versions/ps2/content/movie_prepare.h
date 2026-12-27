#pragma once
#include "platform/pc/modern/video/movie_video.h"
#include "versions/ps2/content/movie_pss.h"
#include "platform/pc/modern/audio/xaudio_voice.h"
#include "host/disc/disc.h"

namespace recvx
{
enum class MoviePrepareResult { ok, malformed, unsupported, budget, device, io };
// Resource preparation only. The source Movie worker must separately own ADX
// handoff, start, presentation, refill, cancel, EOF and restoration.
struct PreparedMovie
{
    MovieVideo video;
    MovieVideoFrame first;
    MoviePcm pcm;
    PcmVoice voice;
    uint64_t queued_frames = 0;
    bool hd = false;
    int64_t frame_duration_us = 0;
    unsigned display_width = 640, display_height = 320;
};
// On failure leaves previous owner unchanged. On success, owns a real first
// frame and two seconds (or remaining audio) queued to a stopped device voice.
bool replace_movie_video(PreparedMovie &movie, const wchar_t *path, int64_t expected_frames,
                         std::vector<uint8_t> &rgba, std::string &error, bool require_display);
MoviePrepareResult prepare_movie(RecvxDisc &disc, const char *path,
                                 std::unique_ptr<PreparedMovie> &out, std::string &error);
}
