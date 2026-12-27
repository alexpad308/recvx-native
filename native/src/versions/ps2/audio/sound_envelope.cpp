#include "versions/ps2/audio/sound_envelope.h"
#include <algorithm>

namespace recvx {
static bool valid(const SoundEnvelope &s)
{
    return s.model==EnvelopeModel::Pcsx2D983b2b &&
           static_cast<unsigned>(s.phase)<=static_cast<unsigned>(EnvelopePhase::Release) &&
           s.level<=32767 && s.counter<32768;
}

bool envelope_key_on(SoundEnvelope &s, uint16_t first, uint16_t second, EnvelopeModel model)
{
    if (model!=EnvelopeModel::Pcsx2D983b2b) return false;
    s=SoundEnvelope{first,second,0,0,EnvelopePhase::Attack,model};
    return true;
}

bool envelope_key_off(SoundEnvelope &s)
{
    if (!valid(s)) return false;
    if (s.phase!=EnvelopePhase::Stopped) {s.phase=EnvelopePhase::Release;s.counter=0;}
    return true;
}

bool envelope_stop(SoundEnvelope &s)
{
    if (!valid(s)) return false;
    s.phase=EnvelopePhase::Stopped; s.level=s.counter=0;
    return true;
}

bool envelope_tick(SoundEnvelope &s)
{
    if (!valid(s)) return false;
    if (s.phase==EnvelopePhase::Stopped) return true;
    unsigned shift=0;
    int step=0, target=0;
    bool decreasing=false, exponential=false;
    switch (s.phase) {
    case EnvelopePhase::Attack:
        shift=(s.adsr1>>10)&31; step=7-((s.adsr1>>8)&3);
        exponential=(s.adsr1&0x8000)!=0; target=32767;
        break;
    case EnvelopePhase::Decay:
        shift=(s.adsr1>>4)&15; step=-8; decreasing=exponential=true;
        target=((s.adsr1&15)+1)*2048;
        break;
    case EnvelopePhase::Sustain:
        shift=(s.adsr2>>8)&31; step=7-((s.adsr2>>6)&3);
        decreasing=(s.adsr2&0x4000)!=0; exponential=(s.adsr2&0x8000)!=0;
        if (decreasing) step=-step-1;
        break;
    case EnvelopePhase::Release:
        shift=s.adsr2&31; step=-8; decreasing=true; exponential=(s.adsr2&32)!=0;
        break;
    default: return false;
    }
    unsigned ticks=32768u >> (shift>11 ? shift-11 : 0);
    int delta=step*static_cast<int>(1u << (shift<11 ? 11-shift : 0));
    if (exponential && !decreasing && s.level>24576) ticks/=4;
    if (exponential && decreasing) {
        // Arithmetic right shift of a negative product, expressed portably.
        const int product=delta*static_cast<int>(s.level);
        delta=product>=0 ? product/32768 : -((-product+32767)/32768);
    }
    // The selected reference keeps the minimum increment even for all-ones rates.
    // Do not silently change this to a PS1 rule or claim hardware parity.
    ticks=std::max(1u,ticks);
    const unsigned counter=s.counter+ticks;
    auto next=s;
    next.counter=static_cast<uint16_t>(counter);
    if (counter>=32768) {
        next.counter=0;
        next.level=static_cast<uint16_t>(std::clamp(static_cast<int>(s.level)+delta,0,32767));
    }
    if (s.phase==EnvelopePhase::Sustain) {
        if (!next.level) next.phase=EnvelopePhase::Stopped;
    } else if ((decreasing && next.level<=target) || (!decreasing && next.level>=target)) {
        next.phase=s.phase==EnvelopePhase::Release ? EnvelopePhase::Stopped :
                   static_cast<EnvelopePhase>(static_cast<unsigned>(s.phase)+1);
    }
    s=next;
    return true;
}
} // namespace recvx
