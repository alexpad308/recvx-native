#pragma once
#include "platform/pc/modern/video/movie_video.h"
namespace recvx
{
// Reached MPEG-2 profile: BT.470BG/SMPTE170M matrix, limited-range YUV420.
// Conversion is explicit FFmpeg swscale behavior; PS2 IPU rounding is unverified.
bool movie_rgba(const MovieVideoFrame &frame, std::vector<uint8_t> &rgba, std::string &error);
}
