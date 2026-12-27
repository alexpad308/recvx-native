#pragma once
#include "platform/pc/modern/renderer/d3d11/quad.h"
#include <string>
namespace recvx
{
// Source MovieDef[2] rectangle on the native 640x480 surface. No crop,
// room fade or texture-slot reuse. readback is caller-owned and optional.
bool draw_movie(QuadRenderer &renderer, const uint8_t *rgba, size_t bytes,
                std::string &error, uint8_t *readback=nullptr, size_t readback_bytes=0);
// Original MovieDef placement, or opt-in HD fit using source display aspect.
// HD is independent of scene resolution; no crop, stretch or guessed raster SAR.
bool draw_movie_frame(QuadRenderer &renderer, const uint8_t *rgba, size_t bytes,
                      unsigned width, unsigned height, std::string &error,
                      uint8_t *readback=nullptr, size_t readback_bytes=0,
                      bool hd=false, float display_aspect=2.0f);
}
