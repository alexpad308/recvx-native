#pragma once
#include "host/audio/pcm_sink.h"
#include "platform/pc/modern/audio/xaudio_voice.h"

namespace recvx
{
// Single serialized producer. Owns device buffers, never PS2 buses/commands.
class StereoPcmOutput
{
public:
    StereoPcmOutput() = default;
    StereoPcmOutput(const StereoPcmOutput &) = delete;
    StereoPcmOutput &operator=(const StereoPcmOutput &) = delete;
    bool open(uint32_t rate, float gain, std::string &error);
    PcmSubmitResult submit(const int16_t *interleaved, unsigned frames);
    bool wait(uint32_t milliseconds, std::string &error);
    bool started() const { return started_; }
    uint64_t accepted_frames() const { return accepted_frames_; }
    uint64_t nonzero_frames() const { return nonzero_frames_; }
    unsigned completed_buffers() const { return voice_.completed_buffers(); }
    uint64_t played_frames() const { return voice_.played_samples(); }
    const std::string &last_error() const { return last_error_; }
private:
    PcmVoice voice_;
    uint32_t rate_ = 0;
    float gain_ = 0;
    bool opened_ = false;
    bool started_ = false;
    uint64_t accepted_frames_ = 0;
    uint64_t nonzero_frames_ = 0;
    std::string last_error_;
};
PcmSubmitResult stereo_pcm_output_callback(void *context,
    const int16_t *interleaved, unsigned frames);
}
