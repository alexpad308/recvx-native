#pragma once
#include "host/disc/disc.h"
#include <cstdint>
#include <string>
#include <vector>
#include <memory>

namespace recvx
{
class SampledResource;
struct SystemSample
{
    uint32_t program = 0, sample_set = 0, sample = 0, wave = 0;
    uint32_t body_offset = 0, stored_bytes = 0, rate = 0;
    uint16_t adsr1 = 0, adsr2 = 0;
    uint8_t base_note = 0, program_volume = 0, split_volume = 0, sample_volume = 0;
    uint8_t program_pan = 0, split_pan = 0, sample_pan = 0, spu_attributes = 0;
    // Set only after all program/split/set/sample bytes match the measured
    // Start profile, including key-follow/LFO/transpose/velocity settings.
    bool start_profile_verified = false;
    std::vector<int16_t> pcm;
    std::vector<uint8_t> adpcm; // Owned original blocks for sample-clock decoding.
    std::shared_ptr<const SampledResource> resource; // Parsed records + immutable waveform.
};

// Raw waveform decode only. ADSR, synthesizer gain/pan and resampling belong to
// the voice service; these samples alone must not satisfy CallSystemSeBasic.
bool decode_spu_adpcm(const uint8_t *bytes, size_t size, std::vector<int16_t> &pcm,
                      std::string &error);
// Narrow non-looping, one-split/one-sample system bank. Every disk reference is
// read explicitly and checked within its own chunk; no runtime struct overlay.
bool parse_system_bank(const uint8_t *bytes, size_t size, std::vector<SystemSample> &samples,
                       std::string &error);
bool load_system_bank(RecvxDisc &disc, std::vector<SystemSample> &samples, std::string &error);
} // namespace recvx
