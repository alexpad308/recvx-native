#pragma once

#include <condition_variable>
#include <cstdint>
#include <mutex>

namespace recvx
{
// Standard-concurrency serialization for the audio callback and its controls.
// A continuously progressing worker must not overtake an already queued owner.
// This bounds overtaking, not callback duration or OS scheduling latency.
class OrderedMutex
{
public:
    void lock()
    {
        std::unique_lock<std::mutex> lock(mutex_);
        const uint64_t ticket = next_++;
        changed_.wait(lock, [&] { return ticket == serving_; });
    }

    void unlock()
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            ++serving_;
        }
        changed_.notify_all();
    }

private:
    std::mutex mutex_;
    std::condition_variable changed_;
    uint64_t next_ = 0;
    uint64_t serving_ = 0;
};
}
