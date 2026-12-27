#pragma once
#include <cstdint>

namespace recvx {
// Explicit provisional model selection. See reports/SOUND_ENVELOPE_2026_09_27.md.
// These equations match PCSX2 d983b2b, not a hardware attestation.
enum class EnvelopeModel : uint8_t { Unbound, Pcsx2D983b2b };
enum class EnvelopePhase : uint8_t { Stopped, Attack, Decay, Sustain, Release };
struct SoundEnvelope {
    uint16_t adsr1=0, adsr2=0;
    uint16_t level=0, counter=0;
    EnvelopePhase phase=EnvelopePhase::Stopped;
    EnvelopeModel model=EnvelopeModel::Unbound;
};
// All failures leave the supplied state unchanged. No implicit model fallback.
bool envelope_key_on(SoundEnvelope &state, uint16_t adsr1, uint16_t adsr2, EnvelopeModel model);
bool envelope_key_off(SoundEnvelope &state);
bool envelope_stop(SoundEnvelope &state); // Explicit end/mute; not an invented release at EOF.
bool envelope_tick(SoundEnvelope &state); // One mixer sample at 48kHz for this backend.
} // namespace recvx
