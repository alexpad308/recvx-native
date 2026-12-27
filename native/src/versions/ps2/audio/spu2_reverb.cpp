// SPDX-FileCopyrightText: 2002-2025 PCSX2 Dev Team
// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from PCSX2 v2.6.3 Reverb.cpp/ReverbResample.cpp (SSE path).
#include "versions/ps2/audio/spu2_reverb.h"
#include "versions/ps2/content/sound_sequence.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <new>
#include <utility>
#if defined(_MSC_VER) && defined(_M_X64) && !defined(_M_ARM64EC)
#include <intrin.h>
#include <tmmintrin.h>
#endif

namespace recvx
{
namespace
{
// Keep the 39-tap phase. The last zero pads the fifth eight-lane load.
constexpr std::array<int16_t, 40> DownCoefficients = {
    -1, 0, 2, 0, -10, 0, 35, 0, -103, 0, 266, 0, -616, 0,
    1332, 0, -2960, 0, 10246, 16384, 10246, 0, -2960, 0, 1332,
    0, -616, 0, 266, 0, -103, 0, 35, 0, -10, 0, 2, 0, -1, 0,
};
constexpr std::array<int16_t, 40> UpCoefficients = {
    -2, 0, 4, 0, -20, 0, 70, 0, -206, 0, 532, 0, -1232, 0,
    2664, 0, -5920, 0, 20492, 32767, 20492, 0, -5920, 0, 2664,
    0, -1232, 0, 532, 0, -206, 0, 70, 0, -20, 0, 4, 0, -2, 0,
};

int16_t clamp_i16(int64_t value)
{
    return static_cast<int16_t>(std::clamp<int64_t>(value, -0x8000, 0x7fff));
}

int32_t mul15(int32_t left, int32_t right)
{
    // Model the reference build's low-32-bit multiply and arithmetic shift
    // explicitly, avoiding signed overflow and implementation-defined shifts.
    const uint32_t bits = static_cast<uint32_t>(static_cast<int64_t>(left) * right);
    const int64_t signed_value = bits < 0x80000000u ? bits : int64_t{bits} - 0x100000000ll;
    // Arithmetic right shift is the source MUL contract. Spell out the
    // negative floor division so this remains independent of C++ shift rules.
    return static_cast<int32_t>(signed_value >= 0 ? signed_value / 32768 :
        -((-signed_value + 32767) / 32768));
}

#if defined(_MSC_VER) && defined(_M_X64) && !defined(_M_ARM64EC)
// Isolate SSSE3 instructions from the baseline path even with optimization.
__declspec(noinline) int32_t resample_ssse3(const int16_t *samples, const int16_t *coefficients)
{
    __m128i sums = _mm_setzero_si128();
    for (unsigned i = 0; i < 40; i += 8) {
        const auto values = _mm_loadu_si128(reinterpret_cast<const __m128i *>(samples + i));
        const auto weights = _mm_loadu_si128(reinterpret_cast<const __m128i *>(coefficients + i));
        sums = _mm_adds_epi16(sums, _mm_mulhrs_epi16(values, weights));
    }
    sums = _mm_hadds_epi16(sums, sums);
    sums = _mm_hadds_epi16(sums, sums);
    sums = _mm_hadds_epi16(sums, sums);
    // Sign-extend the low word without narrowing an out-of-range integer.
    return _mm_cvtsi128_si32(_mm_srai_epi32(_mm_slli_epi32(sums, 16), 16));
}
#endif

int32_t resample(const std::array<int16_t, 128> &buffer, uint32_t pos,
    const std::array<int16_t, 40> &coefficients)
{
    // PCSX2 v2.6.3 dispatches to SSE/AVX, not its scalar reference function.
    // SSE rounds each product (PMULHRSW), saturates eight lane sums, then
    // performs three saturating horizontal reductions. Wide FIR sums differ.
    const unsigned begin = (pos + 64u - 39u) & 63u;
#if defined(_MSC_VER) && defined(_M_X64) && !defined(_M_ARM64EC)
    static const bool has_ssse3 = [] {
        int cpu[4]{};
        __cpuid(cpu, 1);
        return (cpu[2] & (1 << 9)) != 0;
    }();
    // Both delay rings are mirrored. Even begin=63 reads only through index 102.
    if (has_ssse3) return resample_ssse3(buffer.data() + begin, coefficients.data());
#endif
    int16_t lanes[8]{};
    for (unsigned i = 0; i < 40; ++i) {
        const int32_t product = i < 39 ? buffer[begin + i] * coefficients[i] : 0;
        const int32_t biased = product + 16384;
        const int32_t rounded = biased >= 0 ? biased / 32768 :
            -((-biased + 32767) / 32768);
        // PMULHRSW wraps its sole +32768 corner case to -32768.
        const int32_t lane = rounded == 32768 ? -32768 : rounded;
        lanes[i % 8] = clamp_i16(lanes[i % 8] + lane);
    }
    for (unsigned width = 8; width > 1; width /= 2)
        for (unsigned i = 0; i < width / 2; ++i)
            lanes[i] = clamp_i16(lanes[2 * i] + lanes[2 * i + 1]);
    return lanes[0];
}
}

void Spu2ReverbCore::swap(Spu2ReverbCore &other) noexcept
{
    // No vector move construction (even a debug iterator proxy can allocate).
    memory_.swap(other.memory_);
    std::swap(profile_, other.profile_);
    down_.swap(other.down_);
    up_.swap(other.up_);
    std::swap(sample_pos_, other.sample_pos_);
    std::swap(cycles_, other.cycles_);
    std::swap(initialized_, other.initialized_);
}

int Spu2ReverbCore::set_effect_volume(int16_t left, int16_t right)
{
    if (!initialized_) return RECVX_SOUND_SEQUENCE_REQUIRED;
    profile_.fx_volume_l = left;
    profile_.fx_volume_r = right;
    return RECVX_SOUND_SEQUENCE_OK;
}

Spu2ReverbProfile spu2_reverb_us_v263_profile(unsigned core)
{
    Spu2ReverbProfile p{};
    if (core > 1) return p;
    if (core == 0) {
        p.effects_start = 0x0a910;
        p.effects_end = 0x0ffff;
        p.diff_l_src = 0x2708;
        p.diff_r_src = 0x1704;
        p.diff_l_dst = 0x3700;
        p.diff_r_dst = 0x2704;
    } else {
        p.effects_start = 0xfa910;
        p.effects_end = 0xfffff;
        p.diff_l_src = 0x1704;
        p.diff_r_src = 0x2708;
        p.diff_l_dst = 0x3700;
        p.diff_r_dst = 0x2704;
    }
    p.same_l_src = 0x4700;
    p.same_r_src = 0x370c;
    p.same_l_dst = 0x56e8;
    p.same_r_dst = 0x46ec;
    p.comb_l_src[0] = 0x5308;
    p.comb_r_src[0] = 0x42f4;
    p.comb_l_src[1] = 0x46f0;
    p.comb_r_src[1] = 0x3704;
    p.comb_l_src[2] = 0x2f10;
    p.comb_r_src[2] = 0x1f04;
    p.comb_l_src[3] = 0x2800;
    p.comb_r_src[3] = 0x1b34;
    p.apf_l_dst[0] = 0x1700;
    p.apf_r_dst[0] = 0x1068;
    p.apf_l_dst[1] = 0x09d0;
    p.apf_r_dst[1] = 0x04e8;
    p.in_coef_l = -32768;
    p.in_coef_r = -32768;
    p.iir_vol = 24576;
    p.wall_vol = -16384;
    p.comb_vol[0] = 20480;
    p.comb_vol[1] = 19456;
    p.comb_vol[2] = -18432;
    p.comb_vol[3] = -17408;
    p.apf_vol[0] = 24576;
    p.apf_vol[1] = 23552;
    p.apf_size[0] = 1684;
    p.apf_size[1] = 1252;
    p.fx_volume_l = 4096;
    p.fx_volume_r = 4096;
    p.wet_sound_l = p.wet_sound_r = -1;
    p.fx_enabled = true;
    return p;
}

bool spu2_reverb_profile_valid(const Spu2ReverbProfile &p)
{
    if (p.effects_start >= p.effects_end || p.effects_end >= Spu2ReverbCore::MemoryWords)
        return false;
    // This module accepts canonical bounded windows and voice-only input.
    // Input/external routing requires the complete core mixer.
    if ((p.effects_end & 0xffffu) != 0xffffu ||
        p.wet_in_l || p.wet_in_r || p.wet_ext_l || p.wet_ext_r ||
        (p.wet_sound_l != 0 && p.wet_sound_l != -1) ||
        (p.wet_sound_r != 0 && p.wet_sound_r != -1))
        return false;
    if (p.apf_size[0] == 0 || p.apf_size[1] == 0 ||
        p.apf_size[0] > Spu2ReverbCore::MemoryWords ||
        p.apf_size[1] > Spu2ReverbCore::MemoryWords)
        return false;
    const uint32_t addresses[] = {
        p.same_l_src, p.same_r_src, p.diff_l_src, p.diff_r_src,
        p.same_l_dst, p.same_r_dst, p.diff_l_dst, p.diff_r_dst,
        p.comb_l_src[0], p.comb_r_src[0], p.comb_l_src[1], p.comb_r_src[1],
        p.comb_l_src[2], p.comb_r_src[2], p.comb_l_src[3], p.comb_r_src[3],
        p.apf_l_dst[0], p.apf_r_dst[0], p.apf_l_dst[1], p.apf_r_dst[1],
    };
    for (uint32_t address : addresses)
        if (address >= Spu2ReverbCore::MemoryWords)
            return false;
    return true;
}

int32_t Spu2ReverbCore::clamp_mix(int64_t value)
{
    return static_cast<int32_t>(std::clamp<int64_t>(value, -0x8000, 0x7fff));
}

uint32_t Spu2ReverbCore::index(uint32_t offset) const
{
    const uint32_t start = profile_.effects_start & 0x3fffff;
    const uint32_t end = (profile_.effects_end & 0x3fffff) | 0xffff;
    const uint32_t length = end - start + 1;
    const uint32_t phase_offset = (cycles_ >> 1) + offset;
    const uint32_t at = phase_offset % length + start;
    return (at & (MemoryWords - 1)) - start;
}

std::vector<int16_t> Spu2ReverbCore::memory() const
{
    std::vector<int16_t> output(MemoryWords, 0);
    if (initialized_)
        std::copy(memory_.begin(), memory_.end(), output.begin() + profile_.effects_start);
    return output;
}

int32_t Spu2ReverbCore::downsample(unsigned channel) const
{
    return resample(down_[channel], sample_pos_, DownCoefficients);
}

int32_t Spu2ReverbCore::upsample(unsigned channel) const
{
    return resample(up_[channel], sample_pos_, UpCoefficients);
}

int Spu2ReverbCore::init(const Spu2ReverbProfile &profile, uint32_t sample_pos,
    uint64_t cycles)
{
    if (!spu2_reverb_profile_valid(profile) || sample_pos >= 64 || cycles > UINT32_MAX)
        return RECVX_SOUND_SEQUENCE_INVALID;
    try {
        std::vector<int16_t> memory(profile.effects_end - profile.effects_start + 1u, 0);
        profile_ = profile;
        memory_ = std::move(memory);
        down_ = {};
        up_ = {};
        sample_pos_ = sample_pos;
        cycles_ = static_cast<uint32_t>(cycles);
        initialized_ = true;
        return RECVX_SOUND_SEQUENCE_OK;
    } catch (const std::bad_alloc &) {
        return RECVX_SOUND_SEQUENCE_REQUIRED;
    }
}

int Spu2ReverbCore::restore_effect_window(const uint8_t *bytes, size_t size)
{
    if (!initialized_ || !bytes) return RECVX_SOUND_SEQUENCE_INVALID;
    const uint32_t start = profile_.effects_start;
    const uint32_t words = profile_.effects_end - start + 1;
    if (size != size_t(words) * sizeof(int16_t)) return RECVX_SOUND_SEQUENCE_INVALID;
    try {
        std::vector<int16_t> next = memory_;
        for (uint32_t i = 0; i < words; ++i) {
            const uint16_t raw = uint16_t(bytes[i * 2]) |
                uint16_t(bytes[i * 2 + 1]) << 8;
            next[i] = static_cast<int16_t>(raw);
        }
        memory_ = std::move(next);
        return RECVX_SOUND_SEQUENCE_OK;
    } catch (const std::bad_alloc &) { return RECVX_SOUND_SEQUENCE_REQUIRED; }
}

int Spu2ReverbCore::process(int32_t input_left, int32_t input_right,
    int32_t &output_left, int32_t &output_right)
{
    if (!initialized_ || memory_.size() != profile_.effects_end - profile_.effects_start + 1u)
        return RECVX_SOUND_SEQUENCE_REQUIRED;
    const int32_t gated_left = input_left & profile_.wet_sound_l;
    const int32_t gated_right = input_right & profile_.wet_sound_r;
    const int16_t left = clamp_i16(gated_left);
    const int16_t right = clamp_i16(gated_right);
    down_[0][sample_pos_] = left;
    down_[0][sample_pos_ | 64] = left;
    down_[1][sample_pos_] = right;
    down_[1][sample_pos_ | 64] = right;
    const bool right_phase = (cycles_ & 1) != 0;
    const unsigned channel = right_phase ? 1u : 0u;
    const int32_t in = mul15(channel ? profile_.in_coef_r : profile_.in_coef_l,
        downsample(channel));
    const uint32_t same_src = index(right_phase ? profile_.same_r_src : profile_.same_l_src);
    const uint32_t same_dst = index(right_phase ? profile_.same_r_dst : profile_.same_l_dst);
    const uint32_t same_prev = index((right_phase ? profile_.same_r_dst : profile_.same_l_dst) - 1);
    const uint32_t diff_src = index(right_phase ? profile_.diff_l_src : profile_.diff_r_src);
    const uint32_t diff_dst = index(right_phase ? profile_.diff_r_dst : profile_.diff_l_dst);
    const uint32_t diff_prev = index((right_phase ? profile_.diff_r_dst : profile_.diff_l_dst) - 1);
    const uint32_t comb_src[4] = {
        index(right_phase ? profile_.comb_r_src[0] : profile_.comb_l_src[0]),
        index(right_phase ? profile_.comb_r_src[1] : profile_.comb_l_src[1]),
        index(right_phase ? profile_.comb_r_src[2] : profile_.comb_l_src[2]),
        index(right_phase ? profile_.comb_r_src[3] : profile_.comb_l_src[3]),
    };
    const uint32_t apf_src[2] = {
        index((right_phase ? profile_.apf_r_dst[0] : profile_.apf_l_dst[0]) - profile_.apf_size[0]),
        index((right_phase ? profile_.apf_r_dst[1] : profile_.apf_l_dst[1]) - profile_.apf_size[1]),
    };
    const uint32_t apf_dst[2] = {
        index(right_phase ? profile_.apf_r_dst[0] : profile_.apf_l_dst[0]),
        index(right_phase ? profile_.apf_r_dst[1] : profile_.apf_l_dst[1]),
    };
    const int32_t same = mul15(profile_.iir_vol,
        in + mul15(profile_.wall_vol, memory_[same_src]) - memory_[same_prev]) + memory_[same_prev];
    const int32_t diff = mul15(profile_.iir_vol,
        in + mul15(profile_.wall_vol, memory_[diff_src]) - memory_[diff_prev]) + memory_[diff_prev];
    int32_t out = 0;
    for (unsigned i = 0; i < 4; ++i)
        out += mul15(profile_.comb_vol[i], memory_[comb_src[i]]);
    int32_t apf1 = out - mul15(profile_.apf_vol[0], memory_[apf_src[0]]);
    out = memory_[apf_src[0]] + mul15(profile_.apf_vol[0], apf1);
    int32_t apf2 = out - mul15(profile_.apf_vol[1], memory_[apf_src[1]]);
    out = memory_[apf_src[1]] + mul15(profile_.apf_vol[1], apf2);
    if (profile_.fx_enabled) {
        memory_[same_dst] = clamp_i16(same);
        memory_[diff_dst] = clamp_i16(diff);
        memory_[apf_dst[0]] = clamp_i16(apf1);
        memory_[apf_dst[1]] = clamp_i16(apf2);
    }
    out = clamp_mix(out);
    up_[channel][sample_pos_] = static_cast<int16_t>(out);
    up_[channel][sample_pos_ | 64] = static_cast<int16_t>(out);
    up_[channel ^ 1u][sample_pos_] = 0;
    up_[channel ^ 1u][sample_pos_ | 64] = 0;
    sample_pos_ = (sample_pos_ + 1) & 63;
    output_left = mul15(upsample(0), profile_.fx_volume_l);
    output_right = mul15(upsample(1), profile_.fx_volume_r);
    ++cycles_;
    return RECVX_SOUND_SEQUENCE_OK;
}

int spu2_reverb_init_us_v263(Spu2ReverbState *state, uint32_t core0_sample_pos,
    uint32_t core1_sample_pos, uint64_t core0_cycles, uint64_t core1_cycles)
{
    if (!state) return RECVX_SOUND_SEQUENCE_INVALID;
    Spu2ReverbState next{};
    int result = next.core[0].init(spu2_reverb_us_v263_profile(0), core0_sample_pos, core0_cycles);
    if (result) return result;
    result = next.core[1].init(spu2_reverb_us_v263_profile(1), core1_sample_pos, core1_cycles);
    if (result) return result;
    next.initialized = true;
    *state = std::move(next);
    return RECVX_SOUND_SEQUENCE_OK;
}

int detail::spu2_reverb_process_staged(Spu2ReverbState *state, const RecvxMidiHostBuses *input,
    RecvxMidiHostBuses *output, unsigned count)
{
    if (!state || !input || !output || !count || count > 200)
        return RECVX_SOUND_SEQUENCE_INVALID;
    if (!state->initialized) return RECVX_SOUND_SEQUENCE_REQUIRED;
    if (!state->core[0].initialized() || !state->core[1].initialized())
        return RECVX_SOUND_SEQUENCE_REQUIRED;
    std::array<RecvxMidiHostBuses, 200> block{};
    for (unsigned i = 0; i < count; ++i) {
        RecvxMidiHostBuses next = input[i];
        for (unsigned core = 0; core < 2; ++core) {
            int32_t wet_left = 0, wet_right = 0;
            const int result = state->core[core].process(input[i].wet_left[core],
                input[i].wet_right[core], wet_left, wet_right);
            if (result) return result;
            next.dry_left[core] = clamp_i16(input[i].dry_left[core]) + wet_left;
            next.dry_right[core] = clamp_i16(input[i].dry_right[core]) + wet_right;
            next.wet_left[core] = 0;
            next.wet_right[core] = 0;
        }
        block[i] = next;
    }
    std::copy_n(block.data(), count, output);
    return RECVX_SOUND_SEQUENCE_OK;
}

int spu2_reverb_process(Spu2ReverbState *state, const RecvxMidiHostBuses *input,
    RecvxMidiHostBuses *output, unsigned count)
{
    if (!state || !input || !output || !count || count > 200)
        return RECVX_SOUND_SEQUENCE_INVALID;
    try {
        Spu2ReverbState staged = *state;
        std::array<RecvxMidiHostBuses,200> block{};
        const int result = detail::spu2_reverb_process_staged(&staged,input,block.data(),count);
        if (result) return result;
        *state = std::move(staged);
        std::copy_n(block.data(),count,output);
        return RECVX_SOUND_SEQUENCE_OK;
    } catch (const std::bad_alloc &) { return RECVX_SOUND_SEQUENCE_REQUIRED; }
}

int spu2_reverb_restore_effect_window(Spu2ReverbState *state, unsigned core,
    const uint8_t *bytes, size_t size)
{
    if (!state || core >= 2 || !bytes)
        return RECVX_SOUND_SEQUENCE_INVALID;
    return state->core[core].restore_effect_window(bytes, size);
}
}
