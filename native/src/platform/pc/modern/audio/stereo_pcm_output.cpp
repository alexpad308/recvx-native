#include "platform/pc/modern/audio/stereo_pcm_output.h"
#include <cmath>

namespace recvx
{
bool StereoPcmOutput::open(uint32_t rate, float gain, std::string &error)
{
    error.clear();
    if (opened_ || !std::isfinite(gain) || gain < 0 || gain > 1) {
        error = "PCM output already open or invalid gain";
        return false;
    }
    if (!voice_.open(rate, error, 2)) return false;
    rate_ = rate;
    gain_ = gain;
    opened_ = true;
    return true;
}

PcmSubmitResult StereoPcmOutput::submit(const int16_t *interleaved, unsigned frames)
{
    last_error_.clear();
    if (!opened_ || !interleaved || !frames || frames > rate_ * 10u) {
        last_error_ = "Invalid stereo PCM submission or unavailable output";
        return PcmSubmitResult::invalid;
    }
    std::vector<int16_t> pcm;
    try {
        pcm.assign(interleaved, interleaved + static_cast<size_t>(frames) * 2u);
    } catch (...) {
        last_error_ = "PCM output allocation failed";
        return PcmSubmitResult::failed;
    }
    const auto result = voice_.queue_result(pcm, last_error_);
    if (result != PcmSubmitResult::accepted) return result;
    if (!started_) {
        if (!voice_.start_queue(gain_, last_error_)) {
            // Queue accepted a buffer but Start failed. Synchronously destroy
            // the voice so rejection transfers no live PCM. This is terminal.
            voice_.stop();
            opened_ = false;
            return PcmSubmitResult::failed;
        }
        started_ = true;
    }
    uint64_t nonzero = 0;
    for (unsigned i = 0; i < frames; ++i)
        nonzero += pcm[i * 2u] != 0 || pcm[i * 2u + 1u] != 0;
    accepted_frames_ += frames;
    nonzero_frames_ += nonzero;
    return PcmSubmitResult::accepted;
}

bool StereoPcmOutput::wait(uint32_t milliseconds, std::string &error)
{
    if (!opened_ || !started_) {
        error = "PCM output has not started";
        return false;
    }
    return voice_.wait(milliseconds, error);
}

PcmSubmitResult stereo_pcm_output_callback(void *context, const int16_t *pcm, unsigned frames)
{
    return context ? static_cast<StereoPcmOutput *>(context)->submit(pcm, frames) :
        PcmSubmitResult::invalid;
}
}
