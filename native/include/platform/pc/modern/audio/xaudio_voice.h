#pragma once
#include "host/audio/pcm_sink.h"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace recvx
{
// Owns the buffer until the source voice is destroyed or finished. No silent
// output fallback: initialization/submission/device failures are returned.
class PcmVoice
{
  public:
    PcmVoice();
    ~PcmVoice();
    PcmVoice(const PcmVoice &) = delete;
    PcmVoice &operator=(const PcmVoice &) = delete;
    bool open(uint32_t rate, std::string &error, unsigned channels = 1);
    bool play(const std::vector<int16_t> &pcm, float gain, std::string &error);
    bool play_paused(const std::vector<int16_t> &pcm, float gain, std::string &error);
    bool play_loop(const std::vector<int16_t> &pcm, float gain, uint32_t begin,
                   uint32_t end, std::string &error);
    bool resume(std::string &error);
    // Retain queued PCM and SamplesPlayed for a host confirmation overlay.
    bool pause(std::string &error);
    // Single producer; queue copies data and never starts playback. Up to16
    // buffers, each <=10 seconds. Full queue is backpressure, never a drop.
    // start_queue fixes gain for this stream; later queue calls append without
    // stopping/resetting the device. Queued mode cannot mix with play().
    bool queue(const std::vector<int16_t> &pcm, std::string &error);
    // Typed acceptance/backpressure; queue() preserves the existing bool API.
    PcmSubmitResult queue_result(const std::vector<int16_t> &pcm, std::string &error);
    bool start_queue(float gain, std::string &error);
    // Updates the gain of an already submitted stream without changing its
    // queued PCM or playback position.
    bool set_volume(float gain, std::string &error);
    bool set_stereo_gain(float left, float right, std::string &error);
    bool wait(uint32_t milliseconds, std::string &error);
    // Terminal stop for this voice. Recreate the object for another stream.
    void stop();
    uint64_t played_samples() const; // Frames per channel, not interleaved scalar samples.
    unsigned completed_buffers() const;
    bool healthy() const;
    uint64_t device_generation() const;

  private:
    bool play_impl(const std::vector<int16_t> &pcm, float gain, std::string &error,
                  bool start, uint32_t loop_begin = 0, uint32_t loop_end = 0);
    struct State;
    std::unique_ptr<State> state;
};
} // namespace recvx
