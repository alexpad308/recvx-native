#pragma once
#include "versions/ps2/content/sound_bank.h"

namespace recvx
{
// Scoped COMMON.MLT programs 0..3, 7 and 9 at their base notes. Uses measured SPU pitch,
// gain and ADSR, with reference FIFO/Gaussian sample timing for fresh voices.
// No physical-voice reuse/IRQ/reverb; this is not verified PS2 audio parity.
bool synthesize_start(const SystemSample &sample, std::vector<int16_t> &pcm, std::string &error);
} // namespace recvx
