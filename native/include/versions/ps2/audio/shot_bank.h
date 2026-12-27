#pragma once
#include "versions/ps2/audio/sampled_owner.h"

namespace recvx
{
// Native SHOT_BANK download target. Owns all bytes and immutable program
// resources. Empty authored program slots remain empty, never default sounds.
class ShotBank
{
public:
    static int create(const uint8_t *bytes, size_t size, std::shared_ptr<const ShotBank> &output);
    unsigned slots() const { return static_cast<unsigned>(programs_.size()); }
    unsigned populated() const { return populated_; }
    size_t owned_bytes() const { return bytes_.size(); }
    bool matches(const uint8_t *bytes, size_t size) const;
    int project_controls(unsigned index, uint8_t pan, uint8_t volume, uint16_t pitch,
        const uint16_t *group, const uint32_t *cadence, SampledRegisters &output) const;
    // Dry preview only; core/master gain and device submission are separate.
    int render_program(unsigned index, const SampledRegisters &registers,
        unsigned maximum_frames, std::vector<int16_t> &stereo) const;
    // Production consumes both buses, preserving source attributes routing.
    int render_buses(unsigned index, const SampledRegisters &registers,
        unsigned maximum_frames, std::vector<SampledCoreBuses> &buses) const;
    std::shared_ptr<const SampledResource> program(unsigned index) const
    { return index < programs_.size() ? programs_[index] : nullptr; }
    // Only validated in-table absent offsets/zero-split records are empty.
    // An out-of-table request is not evidence of an authored empty program.
    bool authored_empty(unsigned index) const
    { return index < programs_.size() && !programs_[index]; }
private:
    std::vector<uint8_t> bytes_;
    std::vector<std::shared_ptr<const SampledResource>> programs_;
    unsigned populated_ = 0;
};
}
