// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from PCSX2 v2.6.3 SPU2/Reverb.cpp and ReverbResample.cpp.
#pragma once

#include "versions/ps2/audio/midi_host_session.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace recvx
{
/* Offline compatibility model, not native production initialization.
 * Fixed-width subset of the PCSX2 v2.6.3 V_Core reverb state. The addresses
 * are SPU2 word addresses and the delay memory is host-owned; no serialized
 * pointer or console ABI is exposed. */
struct Spu2ReverbProfile
{
    uint32_t effects_start = 0;
    uint32_t effects_end = 0;
    uint32_t same_l_src = 0, same_r_src = 0;
    uint32_t diff_l_src = 0, diff_r_src = 0;
    uint32_t same_l_dst = 0, same_r_dst = 0;
    uint32_t diff_l_dst = 0, diff_r_dst = 0;
    uint32_t comb_l_src[4]{}, comb_r_src[4]{};
    uint32_t apf_l_dst[2]{}, apf_r_dst[2]{};
    int16_t in_coef_l = 0, in_coef_r = 0;
    int16_t iir_vol = 0, wall_vol = 0;
    int16_t comb_vol[4]{};
    int16_t apf_vol[2]{};
    uint32_t apf_size[2]{};
    int32_t wet_in_l = 0, wet_in_r = 0;
    int32_t wet_sound_l = -1, wet_sound_r = -1;
    int32_t wet_ext_l = 0, wet_ext_r = 0;
    int16_t fx_volume_l = 0, fx_volume_r = 0;
    bool fx_enabled = false;
};

Spu2ReverbProfile spu2_reverb_us_v263_profile(unsigned core);
bool spu2_reverb_profile_valid(const Spu2ReverbProfile &profile);

class Spu2ReverbCore
{
public:
    static constexpr uint32_t MemoryWords = 1u << 20;

    int init(const Spu2ReverbProfile &profile, uint32_t sample_pos = 0,
        uint64_t cycles = 0);
    // Zeroed delay/FIR memory is a synthetic initial condition, NOT a
    // restored savestate. Cycle input must fit the source uint32 counter.
    int process(int32_t input_left, int32_t input_right,
        int32_t &output_left, int32_t &output_right);
    uint32_t sample_pos() const { return sample_pos_; }
    uint64_t cycles() const { return cycles_; }
    bool initialized() const { return initialized_; }
    const Spu2ReverbProfile &profile() const { return profile_; }
    // Reference export only: materialize the SPU2 address space with zero
    // outside the owned effect window. Production snapshots copy the window.
    std::vector<int16_t> memory() const;
    const std::vector<int16_t> &effect_memory() const { return memory_; }
    int restore_effect_window(const uint8_t *bytes, size_t size);
    // Same-mode effect volume writes only. Preserve delay/FIR/sample history;
    // zero gain still runs DoReverb and negative values retain signed gain.
    int set_effect_volume(int16_t left, int16_t right);
    // Publish an accepted transaction and retain both delay allocations.
    void swap(Spu2ReverbCore &other) noexcept;

private:
    static int32_t clamp_mix(int64_t value);
    uint32_t index(uint32_t offset) const;
    int32_t downsample(unsigned channel) const;
    int32_t upsample(unsigned channel) const;

    Spu2ReverbProfile profile_{};
    std::vector<int16_t> memory_;
    std::array<std::array<int16_t, 128>, 2> down_{}, up_{};
    uint32_t sample_pos_ = 0;
    uint32_t cycles_ = 0;
    bool initialized_ = false;
};

struct Spu2ReverbState
{
    Spu2ReverbCore core[2];
    bool initialized = false;
};

int spu2_reverb_init_us_v263(Spu2ReverbState *state,
    uint32_t core0_sample_pos = 0, uint32_t core1_sample_pos = 0,
    uint64_t core0_cycles = 0, uint64_t core1_cycles = 0);
int spu2_reverb_process(Spu2ReverbState *state,
    const RecvxMidiHostBuses *input, RecvxMidiHostBuses *output,
    unsigned count);
namespace detail {
// Mutates a private transaction snapshot; never pass published owner state.
int spu2_reverb_process_staged(Spu2ReverbState *state,
    const RecvxMidiHostBuses *input, RecvxMidiHostBuses *output, unsigned count);
}
int spu2_reverb_restore_effect_window(Spu2ReverbState *state, unsigned core,
    const uint8_t *bytes, size_t size);
}
