#include "versions/ps2/audio/sampled_output.h"
#include "versions/ps2/content/sound_adpcm.h"
#include <algorithm>
#include <limits>

namespace recvx {
static int32_t volume(int32_t sample, uint16_t reg)
{
    const int32_t bits=(reg*2u)&65535u;
    const int32_t level=bits>=32768 ? bits-65536 : bits;
    const int64_t product=static_cast<int64_t>(sample)*level;
    return static_cast<int32_t>(product>=0 ? product/32768 : -((-product+32767)/32768));
}
int sampled_fixed_volume(int32_t mono, uint16_t left, uint16_t right,
    SampledStereo &output)
{
    // The Gaussian sum can extend slightly beyond16-bit. Keep wide sample
    // arithmetic with a conservative17-bit bound, without clamping PCM.
    if(mono< -65536 || mono>65535) return RECVX_ADPCM_INVALID;
    if((left|right)&0x8000) return RECVX_ADPCM_REQUIRED;
    const SampledStereo next{volume(mono,left),volume(mono,right)};
    output=next;return RECVX_ADPCM_OK;
}
int sampled_output_begin(size_t bytes, uint16_t first, uint16_t second,
    EnvelopeModel model, const SampledRegisters &registers, SampledOutput &output)
{
    SampledStereo check;
    const int supported=sampled_fixed_volume(0,registers.left,registers.right,check);
    if(supported) return supported;
    SampledOutput next;
    const int result=sampled_voice_begin(bytes,first,second,model,next.voice);
    if(result) return result;
    next.registers=registers;next.bound=true;
    output=next;return RECVX_ADPCM_OK;
}
static int boundary(const SampledOutput &voice,uint64_t at)
{
    if(!voice.bound || at<voice.sample) return RECVX_ADPCM_INVALID;
    if(at>voice.sample) return RECVX_ADPCM_REQUIRED;
    return RECVX_ADPCM_OK;
}
int sampled_output_write(SampledOutput &voice, uint64_t at,
    const RecvxSoundVoiceWrites &writes)
{
    const int ready=boundary(voice,at);
    if(ready) return ready;
    if(writes.pitch_write>1 || writes.volume_write>1) return RECVX_ADPCM_INVALID;
    auto next=voice.registers;
    if(writes.pitch_write) next.pitch=writes.pitch.register_pitch;
    if(writes.volume_write) {
        next.left=writes.volume.register_left;next.right=writes.volume.register_right;
        SampledStereo check;
        const int result=sampled_fixed_volume(0,next.left,next.right,check);
        if(result) return result;
    }
    voice.registers=next;return RECVX_ADPCM_OK;
}
int sampled_output_release(SampledOutput &voice,uint64_t at)
{
    const int ready=boundary(voice,at);
    if(ready) return ready;
    if(!sampled_voice_release(voice.voice)) return RECVX_ADPCM_INVALID;
    return RECVX_ADPCM_OK;
}
static int tick(const uint8_t *bytes,size_t size,
    SampledOutput &voice,SampledStereo &output,bool physical)
{
    if(!voice.bound || voice.sample==std::numeric_limits<uint64_t>::max()) return RECVX_ADPCM_INVALID;
    auto next=voice;
    int32_t mono=0;
    const auto advance=physical ? sampled_voice_physical_tick : sampled_voice_tick;
    const int result=advance(bytes,size,std::min<unsigned>(voice.registers.pitch,0x3fff),next.voice,mono);
    if(result!=RECVX_ADPCM_OK && result!=RECVX_ADPCM_STOPPED) return result;
    SampledStereo stereo;
    const int gain=sampled_fixed_volume(mono,voice.registers.left,voice.registers.right,stereo);
    if(gain) return gain;
    ++next.sample;
    voice=next;output=stereo;return RECVX_ADPCM_OK;
}
int sampled_output_tick(const uint8_t *bytes,size_t size,SampledOutput &voice,SampledStereo &output)
{ return tick(bytes,size,voice,output,false); }
int sampled_output_physical_tick(const uint8_t *bytes,size_t size,SampledOutput &voice,SampledStereo &output)
{ return tick(bytes,size,voice,output,true); }
}
