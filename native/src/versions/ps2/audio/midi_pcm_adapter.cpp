#include "versions/ps2/audio/midi_pcm_adapter.h"
#include <algorithm>
#include <array>

namespace recvx
{
int MidiPcmAdapter::submit(const RecvxMidiHostBuses *frames, unsigned count)
{
    last_error_.clear();
    last_result_ = PcmSubmitResult::invalid;
    if (!frames || !count || count > 200) return RECVX_SOUND_SEQUENCE_INVALID;
    if (!sink_) {
        last_error_ = "Missing PCM sink";
        return RECVX_SOUND_SEQUENCE_REQUIRED;
    }
    std::array<int16_t, 400> pcm{};
    for (unsigned i = 0; i < count; ++i) {
        const auto &frame = frames[i];
        if (frame.wet_left[0] || frame.wet_right[0] ||
            frame.wet_left[1] || frame.wet_right[1]) {
            last_error_ = "Unbound DSP effect bus";
            return RECVX_SOUND_SEQUENCE_REQUIRED;
        }
        if (frame.dry_left[1] || frame.dry_right[1]) {
            last_error_ = "Unbound SPU2 core mixer";
            return RECVX_SOUND_SEQUENCE_REQUIRED;
        }
        pcm[i * 2u] = static_cast<int16_t>(std::clamp(frame.dry_left[0], -32768, 32767));
        pcm[i * 2u + 1u] = static_cast<int16_t>(std::clamp(frame.dry_right[0], -32768, 32767));
    }
    last_result_ = sink_(context_, pcm.data(), count);
    switch (last_result_) {
    case PcmSubmitResult::accepted: return RECVX_SOUND_SEQUENCE_OK;
    case PcmSubmitResult::waiting:
        last_error_ = "PCM sink waiting";
        return RECVX_SOUND_SEQUENCE_REQUIRED;
    case PcmSubmitResult::invalid:
        last_error_ = "PCM sink rejected arguments";
        return RECVX_SOUND_SEQUENCE_INVALID;
    case PcmSubmitResult::failed:
        last_error_ = "PCM sink failed";
        return RECVX_SOUND_SEQUENCE_REQUIRED;
    default:
        last_error_ = "Unsupported PCM sink result";
        return RECVX_SOUND_SEQUENCE_REQUIRED;
    }
}

int midi_pcm_adapter_callback(void *context, const RecvxMidiHostBuses *frames, unsigned count)
{
    return context ? static_cast<MidiPcmAdapter *>(context)->submit(frames, count) :
        RECVX_SOUND_SEQUENCE_INVALID;
}
}
