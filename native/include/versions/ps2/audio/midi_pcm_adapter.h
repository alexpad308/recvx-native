#pragma once
#include "versions/ps2/audio/midi_host_session.h"
#include "host/audio/pcm_sink.h"
#include <string>

namespace recvx
{
// Final mixed stereo is carried in core0 dry lanes. This adapter validates
// every PS2 lane before publishing any PCM; it owns no device or source state.
// Callback context is borrowed and must outlive all serialized submissions.
class MidiPcmAdapter
{
public:
    MidiPcmAdapter(StereoPcmSubmit sink, void *context) : sink_(sink), context_(context) {}
    int submit(const RecvxMidiHostBuses *frames, unsigned count);
    // Clear before a containing render transaction: an earlier Waiting must
    // not hide a new failure that occurs before this callback is reached.
    void reset_result() { last_result_ = PcmSubmitResult::invalid; last_error_.clear(); }
    bool waiting() const { return last_result_ == PcmSubmitResult::waiting; }
    const std::string &last_error() const { return last_error_; }
private:
    StereoPcmSubmit sink_;
    void *context_;
    PcmSubmitResult last_result_ = PcmSubmitResult::invalid;
    std::string last_error_;
};
int midi_pcm_adapter_callback(void *context, const RecvxMidiHostBuses *frames, unsigned count);
}
