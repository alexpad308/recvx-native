#include "versions/ps2/audio/shot_bank.h"
#include <cstring>
#include <new>
#include <cstdio>
#include <algorithm>

namespace recvx
{
bool ShotBank::matches(const uint8_t *bytes, size_t size) const
{
    return bytes && size == bytes_.size() && !std::memcmp(bytes, bytes_.data(), size);
}

int ShotBank::project_controls(unsigned index, uint8_t pan, uint8_t volume, uint16_t pitch,
    const uint16_t *group, const uint32_t *cadence, SampledRegisters &output) const
{
    if (pan > 127 || pitch < 512 || pitch > 16383) return RECVX_SOUND_PROGRAM_INVALID;
    const auto resource = program(index);
    if (!resource) return RECVX_SOUND_PROGRAM_REQUIRED;
    RecvxSoundChannel channel{};
    recvx_sound_channel_init(&channel);
    int result = recvx_sound_channel_control(&channel, 0xb0, 7, volume < 128 ? volume : 127);
    if (result) return result;
    result = recvx_sound_channel_control(&channel, 0xb0, 10, pan);
    if (result) return result;
    result = recvx_sound_channel_pitch_bend(&channel, pitch & 127, pitch >> 7, nullptr, 0);
    if (result) return result;
    RecvxSoundPendingVoice pending{};
    result = recvx_sound_voice_stage(&channel, resource->view().base_note, 127, 0, cadence, &pending);
    if (result) return result;
    const uint16_t envelope = 0;
    RecvxSoundVoiceInitial initial{};
    result = recvx_sound_voice_initial_prepare(&resource->view(), &channel, &pending,
        &envelope, group, cadence, nullptr, &initial);
    if (result) return result;
    output = {initial.pitch.register_pitch, initial.volume.register_left,
        initial.volume.register_right};
    return RECVX_SOUND_PROGRAM_OK;
}

int ShotBank::render_program(unsigned index, const SampledRegisters &registers,
    unsigned maximum_frames, std::vector<int16_t> &stereo) const
{
    std::vector<SampledCoreBuses> buses;
    const int result = render_buses(index, registers, maximum_frames, buses);
    if (result) return result;
    try {
        std::vector<int16_t> staged;
        staged.reserve(buses.size() * 2u);
        for (const auto &sample : buses) {
            staged.push_back(static_cast<int16_t>(std::clamp(sample.dry.left, -32768, 32767)));
            staged.push_back(static_cast<int16_t>(std::clamp(sample.dry.right, -32768, 32767)));
        }
        stereo.swap(staged);
        return RECVX_SOUND_PROGRAM_OK;
    } catch (const std::bad_alloc &) { return RECVX_SOUND_PROGRAM_REQUIRED; }
}

int ShotBank::render_buses(unsigned index, const SampledRegisters &registers,
    unsigned maximum_frames, std::vector<SampledCoreBuses> &buses) const
{
    const auto resource = program(index);
    if (!resource || !maximum_frames || maximum_frames > 48000u * 30u)
        return RECVX_SOUND_PROGRAM_INVALID;
    SampledOutput output;
    const auto &view = resource->view();
    int result = sampled_output_begin(resource->bytes().size(), view.adsr1, view.adsr2,
        EnvelopeModel::Pcsx2D983b2b, registers, output);
    if (result) return result;
    try {
        std::vector<SampledCoreBuses> staged;
        staged.reserve(maximum_frames);
        for (unsigned frame = 0; frame < maximum_frames; ++frame) {
            SampledStereo sample;
            result = sampled_output_tick(resource->bytes().data(), resource->bytes().size(),
                output, sample);
            if (result) {fprintf(stderr,"SHOT synthesis boundary: program=%u frame=%u result=%d bytes=%zu adsr=%04x/%04x pitch=%u\n",index,frame,result,resource->bytes().size(),view.adsr1,view.adsr2,registers.pitch);return result;}
            SampledCoreBuses routed;
            if (view.spu_attributes & 1u) routed.dry.left = sample.left;
            if (view.spu_attributes & 2u) routed.dry.right = sample.right;
            if (view.spu_attributes & 4u) routed.effect_send.left = sample.left;
            if (view.spu_attributes & 8u) routed.effect_send.right = sample.right;
            staged.push_back(routed);
            if (output.voice.envelope.phase == EnvelopePhase::Stopped) {
                buses.swap(staged);
                return RECVX_SOUND_PROGRAM_OK;
            }
        }
        fprintf(stderr,"SHOT synthesis bound: program=%u frames=%u bytes=%zu adsr=%04x/%04x pitch=%u phase=%u\n",index,maximum_frames,resource->bytes().size(),view.adsr1,view.adsr2,registers.pitch,(unsigned)output.voice.envelope.phase);
        return RECVX_SOUND_PROGRAM_REQUIRED;
    } catch (const std::bad_alloc &) { return RECVX_SOUND_PROGRAM_REQUIRED; }
}

static uint32_t word(const uint8_t *p)
{
    return static_cast<uint32_t>(p[0]) | static_cast<uint32_t>(p[1]) << 8 |
        static_cast<uint32_t>(p[2]) << 16 | static_cast<uint32_t>(p[3]) << 24;
}
static bool span(size_t at, size_t bytes, size_t size)
{
    return at <= size && bytes <= size - at;
}
int ShotBank::create(const uint8_t *bytes, size_t size, std::shared_ptr<const ShotBank> &output)
{
    if (!bytes || size < 16 || size > 16u * 1024u * 1024u || output) return RECVX_SOUND_PROGRAM_INVALID;
    const uint32_t head = word(bytes), head_size = word(bytes + 4);
    const uint32_t body = word(bytes + 8), body_size = word(bytes + 12);
    if (head < 16 || head_size < 80 || !span(head, head_size, size) ||
        body < static_cast<uint64_t>(head) + head_size || !span(body, body_size, size))
        return RECVX_SOUND_PROGRAM_INVALID;
    const uint8_t *h = bytes + head;
    if (memcmp(h, "IECSsreV", 8) || word(h + 8) != 16 ||
        memcmp(h + 16, "IECSdaeH", 8) || word(h + 24) != 64 ||
        !word(h + 32) || word(h + 32) > body_size) return RECVX_SOUND_PROGRAM_INVALID;
    const uint32_t logical_header = word(h + 28);
    if (logical_header < 80 || logical_header > head_size) return RECVX_SOUND_PROGRAM_INVALID;
    for (uint32_t i = logical_header; i < head_size; ++i)
        if (h[i]) return RECVX_SOUND_PROGRAM_REQUIRED;
    if (word(h + 12) != 0x01010000u) return RECVX_SOUND_PROGRAM_REQUIRED;
    const uint32_t table = word(h + 36);
    if (table < 80 || !span(table, 16, logical_header) || memcmp(h + table, "IECSgorP", 8))
        return RECVX_SOUND_PROGRAM_INVALID;
    const uint32_t length = word(h + table + 8), maximum = word(h + table + 12);
    if (maximum >= 128 || length < 16 || !span(table, length, logical_header) ||
        !span(16, (maximum + 1ull) * 4, length)) return RECVX_SOUND_PROGRAM_INVALID;
    try
    {
        auto staged = std::shared_ptr<ShotBank>(new ShotBank);
        staged->bytes_.assign(bytes, bytes + size);
        staged->programs_.resize(maximum + 1);
        const uint8_t *p = h + table;
        for (unsigned i = 0; i <= maximum; ++i)
        {
            const uint32_t at = word(p + 16 + i * 4);
            if (at == UINT32_MAX) continue;
            if (at < 16 + (maximum + 1) * 4 || at >= length) return RECVX_SOUND_PROGRAM_INVALID;
            uint32_t end = length;
            for (unsigned j = 0; j <= maximum; ++j)
            {
                const uint32_t next = word(p + 16 + j * 4);
                if (next == UINT32_MAX) continue;
                if (next < 16 + (maximum + 1) * 4 || next >= length) return RECVX_SOUND_PROGRAM_INVALID;
                if (next > at && next < end) end = next;
            }
            if (end - at < 36) return RECVX_SOUND_PROGRAM_INVALID;
            const uint32_t split = word(p + at);
            if (split < 36 || split > end - at) return RECVX_SOUND_PROGRAM_INVALID;
            if (!p[at + 4]) continue; // No split, no sample reservation/play.
            const int result = SampledResource::load(staged->bytes_.data(), size, i, staged->programs_[i]);
            if (result) { fprintf(stderr, "SHOT_BANK program=%u result=%d\n", i, result); return result; }
            ++staged->populated_;
        }
        output = std::move(staged);
        return RECVX_SOUND_PROGRAM_OK;
    }
    catch (const std::bad_alloc &) { return RECVX_SOUND_PROGRAM_REQUIRED; }
}
}
