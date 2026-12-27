#include "versions/ps2/audio/sampled_voice.h"
#include "versions/ps2/content/sound_adpcm.h"
#include "versions/ps2/audio/sound_interpolation.h"
#include <cstring>

namespace recvx {
static bool valid(const SampledVoice &v)
{
    return v.size && !(v.size%16) && v.size<=16u*1024u*1024u &&
        v.block<v.size && !(v.block%16) && v.loop<v.size && !(v.loop%16) &&
        v.group<7 && v.flags<=7 && v.fraction<4096 && v.write-v.read<=16;
}
int sampled_voice_begin(size_t bytes, uint16_t first, uint16_t second,
    EnvelopeModel model, SampledVoice &output)
{
    if(!bytes || bytes%16 || bytes>16u*1024u*1024u) return RECVX_ADPCM_INVALID;
    SampledVoice next{};
    if(!envelope_key_on(next.envelope,first,second,model)) return RECVX_ADPCM_REQUIRED;
    next.size=static_cast<uint32_t>(bytes);output=next;
    return RECVX_ADPCM_OK;
}
int sampled_voice_tick(const uint8_t *bytes, size_t size, unsigned pitch,
    SampledVoice &voice, int32_t &output)
{
    if(!bytes || size!=voice.size || !valid(voice) || pitch>0x3fff) return RECVX_ADPCM_INVALID;
    auto next=voice;
    // Validate even stopped envelopes; no fabricated output from unbound state.
    auto checked=next.envelope;
    if(!envelope_tick(checked)) return RECVX_ADPCM_INVALID;
    if(next.envelope.phase==EnvelopePhase::Stopped) {output=0;return RECVX_ADPCM_STOPPED;}
    if(next.write-next.read<=12) {
        if(!next.group) {
            const int result=recvx_adpcm_block(bytes+next.block,size-next.block,
                &next.recent,&next.previous,next.decoded,&next.flags);
            if(result) return result;
            if(next.flags&4) next.loop=next.block;
        }
        for(unsigned i=0;i<4;++i) next.fifo[(next.write+i)%32]=next.decoded[next.group*4+i];
        next.write+=4;
        if(++next.group==7) {
            next.group=0;
            if(next.flags&1) {
                next.endx=true;next.block=next.loop;
                if(!(next.flags&2)) envelope_stop(next.envelope);
            } else {
                next.block+=16;
                if(next.block>=size) return RECVX_ADPCM_INVALID;
            }
        }
    }
    int32_t value=0;
    if(next.envelope.phase!=EnvelopePhase::Stopped) {
        int16_t taps[4];
        for(unsigned i=0;i<4;++i) taps[i]=next.fifo[(next.read+i)%32];
        if(!sound_gaussian(taps,next.fraction,value) || !envelope_tick(next.envelope))
            return RECVX_ADPCM_INVALID;
        const int64_t product=static_cast<int64_t>(value)*next.envelope.level;
        value=static_cast<int32_t>(product>=0 ? product/32768 : -((-product+32767)/32768));
    }
    const unsigned step=next.fraction+pitch;
    next.read+=step/4096;next.fraction=static_cast<uint16_t>(step%4096);
    voice=next;output=value;
    return RECVX_ADPCM_OK;
}
bool sampled_voice_release(SampledVoice &voice)
{
    if(!valid(voice)) return false;
    return envelope_key_off(voice.envelope);
}
int sampled_voice_restart(size_t bytes,uint32_t loop,uint16_t first,uint16_t second,
    EnvelopeModel model,SampledVoice &voice)
{
    auto checked=voice.envelope;
    if(!valid(voice) || !envelope_tick(checked) || loop>=bytes || loop%16)
        return RECVX_ADPCM_INVALID;
    SampledVoice next;
    const int result=sampled_voice_begin(bytes,first,second,model,next);
    if(result) return result;
    next.loop=loop;
    std::memcpy(next.fifo,voice.fifo,sizeof(next.fifo));
    voice=next;return RECVX_ADPCM_OK;
}
int sampled_voice_stopped_block(const uint8_t *bytes,size_t size,unsigned pitch,
    SampledVoice &voice,unsigned count)
{
    if(!bytes || size!=voice.size || !valid(voice) || pitch>0x3fff || !count || count>200 ||
        voice.envelope.phase!=EnvelopePhase::Stopped) return RECVX_ADPCM_INVALID;
    auto next=voice;
    if(!envelope_tick(next.envelope)) return RECVX_ADPCM_INVALID;
    // Stopped ADSR is invariant. A refill adds four at occupancy 0..12;
    // pitch consumes at most four, keeping unsigned occupancy in 0..16.
    for(unsigned frame=0;frame<count;++frame) {
        // DecodeSamples reads header before its FIFO occupancy gate even stopped.
        // No ADPCM decode or FIFO writes occur while stopped.
        next.flags=bytes[next.block+1];
        if(next.flags>7) return RECVX_ADPCM_REQUIRED;
        if(next.flags&4) next.loop=next.block;
        if(next.write-next.read<=12) {
            next.write+=4;
            if(++next.group==7) {
                next.group=0;
                if(next.flags&1) {next.endx=true;next.block=next.loop;}
                else {
                    next.block+=16;
                    if(next.block>=size) return RECVX_ADPCM_INVALID;
                }
            }
        }
        const unsigned step=next.fraction+pitch;
        next.read+=step/4096;next.fraction=static_cast<uint16_t>(step%4096);
    }
    voice=next;return RECVX_ADPCM_OK;
}
int sampled_voice_physical_tick(const uint8_t *bytes,size_t size,unsigned pitch,
    SampledVoice &voice,int32_t &output)
{
    if(voice.envelope.phase!=EnvelopePhase::Stopped)
        return sampled_voice_tick(bytes,size,pitch,voice,output);
    const int result=sampled_voice_stopped_block(bytes,size,pitch,voice,1);
    if(!result) output=0;
    return result;
}
}
