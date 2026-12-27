#pragma once

#include "host/audio/ordered_mutex.h"
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>

namespace recvx
{
enum class AudioPeriodResult { progress, waiting, failed };

// One-shot serial callback service. The owner serializes start/stop_join and
// must stop_join before releasing callback context or any borrowed resources.
    // Callbacks run under acquire()'s mutex; they must not reenter this service.
    // Successful callbacks are serviced in bounded bursts so wall-clock debt
    // cannot monopolize the owner while a synchronous caller is waiting.
class AudioPeriodService
{
public:
    using Callback = AudioPeriodResult (*)(void *context, uint64_t due);
    AudioPeriodService() = default;
    ~AudioPeriodService();
    AudioPeriodService(const AudioPeriodService &) = delete;
    AudioPeriodService &operator=(const AudioPeriodService &) = delete;

    // Failure publishes no worker. The clock starts with the worker, not with
    // the first attached participant. No device or source timing is inferred.
    bool start(unsigned periods_per_second, Callback callback, void *context) noexcept;
    std::unique_lock<OrderedMutex> acquire();
    // Call only while holding acquire(), including inside a callback.
    uint64_t due_locked() const;
    bool failed_locked() const { return failed_; }
    void notify();
    // Call outside acquire() and outside the worker. Waits for in-flight work;
    // repeated calls are harmless. Join does not imply device buffer completion.
    void stop_join();

private:
    void run();
    OrderedMutex mutex_;
    std::condition_variable_any wake_;
    std::thread worker_;
    std::chrono::steady_clock::time_point origin_{};
    Callback callback_ = nullptr;
    void *context_ = nullptr;
    unsigned rate_ = 0;
    bool started_ = false;
    bool stopping_ = false;
    bool failed_ = false;
};
}
