#include "platform/pc/common/audio/period_service.h"

namespace recvx
{
AudioPeriodService::~AudioPeriodService()
{
    stop_join();
}

bool AudioPeriodService::start(unsigned rate, Callback callback, void *context) noexcept
{
    try {
        auto lock = acquire();
        if (!rate || !callback || started_ || stopping_) return false;
        rate_ = rate;
        callback_ = callback;
        context_ = context;
        origin_ = std::chrono::steady_clock::now();
        try {
            worker_ = std::thread(&AudioPeriodService::run, this);
        } catch (...) {
            rate_ = 0;
            callback_ = nullptr;
            context_ = nullptr;
            return false;
        }
        started_ = true;
        return true;
    } catch (...) {
        return false;
    }
}

std::unique_lock<OrderedMutex> AudioPeriodService::acquire()
{
    return std::unique_lock<OrderedMutex>(mutex_);
}

uint64_t AudioPeriodService::due_locked() const
{
    if (!started_) return 0;
    const auto elapsed = static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now() - origin_).count());
    return (elapsed / 1000000) * rate_ + (elapsed % 1000000) * rate_ / 1000000;
}

void AudioPeriodService::notify()
{
    wake_.notify_one();
}

void AudioPeriodService::stop_join()
{
    {
        auto lock = acquire();
        stopping_ = true;
    }
    wake_.notify_all();
    if (worker_.joinable()) worker_.join();
}

void AudioPeriodService::run()
{
    auto lock = acquire();
    unsigned progress_burst = 0;
    while (!stopping_) {
        if (!failed_) {
            AudioPeriodResult result = AudioPeriodResult::failed;
            try {
                result = callback_(context_, due_locked());
            } catch (...) {
                // Contain callback exceptions; the owner observes a terminal
                // service failure under the same lock before accepting work.
            }
            failed_ = result == AudioPeriodResult::failed;
            if (result == AudioPeriodResult::progress) {
                // Queue behind waiting controls before the next callback. A
                // wall-clock backlog must not turn into an unbounded tight
                // loop that monopolizes the service while the caller is
                // synchronously waiting for the same owner. The callback has
                // already accepted this interval; the remaining due debt is
                // retained and retried after a short scheduling window.
                if (++progress_burst < 8) {
                    lock.unlock();
                    lock.lock();
                    continue;
                }
                progress_burst = 0;
                wake_.wait_for(lock, std::chrono::milliseconds(1));
                continue;
            }
            progress_burst = 0;
        }
        wake_.wait_for(lock, std::chrono::milliseconds(1));
    }
}
}
