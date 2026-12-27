#pragma once
#include <cstdint>

namespace recvx {
// Four-tap filter matching the pinned PCSX2 reference table. Coefficients are
// constructed from the documented windowed-sinc equations, not loaded from
// proprietary data. Input order is decoder read position0..3; fraction0..4095
// selects the upper8 fractional bits. No FIFO, pitch advance or ENDX timing.
bool sound_gaussian(const int16_t samples[4], unsigned fraction, int32_t &output);
} // namespace recvx
