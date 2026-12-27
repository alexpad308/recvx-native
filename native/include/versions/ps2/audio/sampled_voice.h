#pragma once
#include "versions/ps2/audio/sound_envelope.h"
#include <cstddef>
#include <cstdint>

namespace recvx {
// One fresh resource-local voice, selected PCSX2 reference model. Caller owns
// immutable ADPCM storage. No SPU RAM/IRQ, noise, pitch modulation or manual
// loop-address override; stopped hardware address walking is outside scope.
struct SampledVoice {
    SoundEnvelope envelope;
    uint32_t size=0, block=0, loop=0, read=0, write=0;
    uint16_t fraction=0;
    int16_t recent=0, previous=0, decoded[28]{}, fifo[32]{};
    uint8_t group=0, flags=0;
    bool endx=false;
};
// Initializes fresh FIFO storage. Reused physical-voice FIFO retention is not
// represented by this API. All failures preserve state/output.
int sampled_voice_begin(size_t bytes, uint16_t adsr1, uint16_t adsr2,
    EnvelopeModel model, SampledVoice &output);
// One48kHz sample: refill <=4 samples when occupancy<=12, handle block end,
// filter, tick/apply envelope, then add pitch and consume integer samples.
// Pitch may change each call;0 is legal and fills at most16 FIFO entries.
// Result uses RECVX_ADPCM_*; output is mono post-envelope/pre-volume.
// STOPPED is a normal terminal read: returns0 audio without advancing state.
int sampled_voice_tick(const uint8_t *bytes, size_t size, unsigned pitch,
    SampledVoice &voice, int32_t &output);
bool sampled_voice_release(SampledVoice &voice);
// Physical reference step, including stopped address/ENDX walking inside the
// immutable resource. No RAM wrap/IRQ: leaving this resource is INVALID.
int sampled_voice_physical_tick(const uint8_t *bytes, size_t size, unsigned pitch,
    SampledVoice &voice, int32_t &output);
// Walk a stopped physical voice with constant pitch for 1..200 samples.
// The immutable storage and register boundary must span the whole interval.
// Retains the input on any error so callers may replay in scalar error order.
int sampled_voice_stopped_block(const uint8_t *bytes, size_t size, unsigned pitch,
    SampledVoice &voice, unsigned count);
// Explicit retained loop offset in the new resource; caller proves its mapping.
// Key-on preserves FIFO bytes but resets counters/history and clears ENDX.
int sampled_voice_restart(size_t bytes, uint32_t loop, uint16_t adsr1, uint16_t adsr2,
    EnvelopeModel model, SampledVoice &voice);
}
