#pragma once
#include <cstdint>

namespace recvx
{
enum class PcmSubmitResult { accepted, waiting, invalid, failed };

// Signed 16-bit native-endian interleaved L/R frames. Borrowed input is valid
// only during the callback. Acceptance transfers a copy of the complete batch;
// every rejection transfers none. Waiting permits retry of identical frames.
// Device completion and user audibility are separate from acceptance.
using StereoPcmSubmit = PcmSubmitResult (*)(void *context,
    const int16_t *interleaved, unsigned frames);
}
