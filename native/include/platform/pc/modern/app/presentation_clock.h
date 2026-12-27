#pragma once
#include <cstdint>

// PC presentation deadline only. The caller retains the PS2 task clock.
// Samples use one monotonic counter frequency, supplied by the host.
class RecvxPresentationClock
{
public:
    RecvxPresentationClock(int64_t frequency, unsigned fps, int64_t now)
        : period_(fps ? (frequency + fps / 2u) / fps : 0), last_(now) {}

    bool due(int64_t now) const { return !period_ || now - last_ >= period_; }
    void reset(int64_t now) { last_ = now; }
    void accepted(int64_t started, int64_t completed)
    {
        if (!period_) return; // Zero has no presentation deadline.
        // Keep phase under small wake jitter; do not burst after a long stall.
        if (started - last_ < 2 * period_) last_ += period_;
        else last_ = completed;
    }
private:
    int64_t period_, last_;
};
