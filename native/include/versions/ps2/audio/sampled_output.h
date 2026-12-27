#pragma once
#include "versions/ps2/audio/sampled_voice.h"
#include "versions/ps2/content/sound_voice_tick.h"

namespace recvx {
struct SampledRegisters {
    uint16_t pitch=0, left=0, right=0;
};
struct SampledStereo { int32_t left=0, right=0; };
struct SampledOutput {
    SampledVoice voice;
    SampledRegisters registers;
    uint64_t sample=0;
    bool bound=false;
};
// Signed fixed15-bit volume only. Bit15 volume slide requires another service.
// Unclipped post-voice stereo output; core accumulation/master/reverb follow it.
int sampled_fixed_volume(int32_t mono, uint16_t left, uint16_t right,
    SampledStereo &output);
int sampled_output_begin(size_t bytes, uint16_t adsr1, uint16_t adsr2,
    EnvelopeModel model, const SampledRegisters &registers, SampledOutput &output);
// Exact boundary only: past writes INVALID; future writes REQUIRED until caller
// renders the old state to that sample. No implicit catch-up/discarded PCM.
// Consumes the existing driver write batch, pitch then volume, atomically.
int sampled_output_write(SampledOutput &voice, uint64_t at_sample,
    const RecvxSoundVoiceWrites &writes);
int sampled_output_release(SampledOutput &voice, uint64_t at_sample);
// One48kHz sample through the current registers; terminal voices emit0 and
// advance host output time without fabricating hardware address walking.
int sampled_output_tick(const uint8_t *bytes, size_t size,
    SampledOutput &voice, SampledStereo &output);
int sampled_output_physical_tick(const uint8_t *bytes, size_t size,
    SampledOutput &voice, SampledStereo &output);
}
