#include "versions/ps2/audio/system_voice.h"
#include "versions/ps2/content/sound_program.h"
#include "versions/ps2/audio/sound_envelope.h"
#include "versions/ps2/audio/sound_interpolation.h"
#include "versions/ps2/audio/sampled_voice.h"
#include "versions/ps2/audio/sampled_output.h"
#include "versions/ps2/audio/sampled_owner.h"
#include "versions/ps2/content/sound_adpcm.h"
#include <algorithm>
#include <cstdio>

namespace recvx
{
static int floor_div(int64_t value, int divisor)
{
    return static_cast<int>(value >= 0 ? value / divisor : -((-value + divisor - 1) / divisor));
}

bool synthesize_start(const SystemSample &s, std::vector<int16_t> &pcm, std::string &error)
{
    static constexpr size_t lengths[] = {7224, 3164, 3304, 7280, 20580, 5880, 5208, 12964, 0, 8036, 16044};
    pcm.clear();
    error.clear();
    if (!s.start_profile_verified || (s.program > 7 && s.program != 9 && s.program != 10) ||
        s.rate != 32000 || s.base_note != 60 ||
        s.adsr1 != 0x80ff || s.adsr2 != 0x5fe6 || s.program_volume != 127 ||
        s.split_volume != 127 || s.sample_volume != 127 || s.program_pan != 64 ||
        s.split_pan != 64 || s.sample_pan != 64 || s.spu_attributes != 0x23 ||
        s.pcm.size() != lengths[s.program] || s.adpcm.empty() || !s.resource)
    {
        error = "Required implementation: unsupported system voice parameters";
        return false;
    }
    // MODHSYN 3a54..3a80 and 4030..4040: the original integer conversion
    // yields 2730, rather than exact 32000/48000. Channel factors are 128,
    // group factor 256; centered pan sends full volume to both sides.
    RecvxSoundProgramView pitch_view{};
    pitch_view.rate=static_cast<uint16_t>(s.rate); pitch_view.sample[11]=s.base_note;
    RecvxSoundPitch pitch_state{};
    RecvxSoundPitchInput pitch_input{};
    int32_t pitch_cache=INT32_MAX;
    auto accept_pitch=[](void *context,const RecvxSoundPitch *value) -> int {
        *static_cast<RecvxSoundPitch *>(context)=*value;
        return RECVX_SOUND_PROGRAM_OK;
    };
    if (recvx_sound_pitch_update(&pitch_view,60,&pitch_input,&pitch_cache,accept_pitch,&pitch_state) ||
        pitch_state.register_pitch!=2730) {
        error="Invalid system voice pitch projection";
        return false;
    }
    const unsigned pitch = pitch_state.register_pitch;
    std::fprintf(stderr,"System voice pitch: program=%u scale=%u note=%u fine=%d "
                 "register=%u source=MODHSYN/LIBSD\n",static_cast<unsigned>(s.program),
                 pitch_state.rate_scale,pitch_state.note,pitch_state.fine,pitch);
    constexpr int voice_volume = (127 * 127 * 127 * 127) / 16384;
    // The scoped menu profile already establishes full group, no modulation
    // and centered positive pan. Share the exact MODHSYN scalar output stage.
    const RecvxSoundVoiceVolumeInput volume_input{voice_volume,256,0,0,0,0};
    const RecvxSoundPan pan{64,128,128,1};
    RecvxSoundVoiceVolume volume{};
    if (recvx_sound_voice_volume(&volume_input,&pan,&volume) ||
        volume.register_left!=volume.register_right || volume.register_left>0x3fff) {
        error = "Invalid system voice volume projection";
        return false;
    }
    std::fprintf(stderr, "System voice MODHSYN volume: program=%u group=%u registers=%u/%u "
                 "scope=verified-menu-profile interpolation=gaussian-reference fifo=sample-clock\n",
                 static_cast<unsigned>(s.program), volume_input.group,
                 volume.register_left, volume.register_right);
    // This menu call owns a fresh resource-local rendering session. It does
    // not reset/reuse a room physical slot or supply missing room group state.
    SampledOwnerBackend backend(EnvelopeModel::Pcsx2D983b2b);
    RecvxSoundVoiceOwner owner{};
    RecvxSoundChannel channel{};
    recvx_sound_channel_init(&channel);
    channel.program=static_cast<uint8_t>(s.program);
    struct Binding { SampledOwnerBackend *backend; RecvxSoundChannel *channel; } binding{&backend,&channel};
    auto observe=[](void *context,unsigned slot,uint32_t channel_id,RecvxSoundVoiceObservation *out) -> int {
        const auto &b=*static_cast<Binding *>(context);
        RecvxSoundVoiceEndObservation end{};
        const int result=b.backend->observe(end);
        if(result) return result;
        if(channel_id || slot>=48 || !(end.envelopes_bound&(uint64_t{1}<<slot))) return RECVX_SOUND_PROGRAM_REQUIRED;
        *out={*b.channel,end.envelope[slot],256}; // Verified menu profile only.
        return RECVX_SOUND_PROGRAM_OK;
    };
    auto activate=[](void *context,const RecvxSoundVoiceActivationBatch *batch) -> int {
        return SampledOwnerBackend::activate(static_cast<Binding *>(context)->backend,batch);
    };
    unsigned slot=48;
    if(recvx_sound_voice_owner_init(&owner) || backend.offer(s.program,s.resource) ||
        recvx_sound_voice_owner_enqueue(&owner,0,&channel,s.program,&s.resource->view(),60,127,255,
            nullptr,SampledOwnerBackend::reserve,&backend,&slot) ||
        recvx_sound_voice_owner_activate(&owner,nullptr,nullptr,observe,activate,&binding)) {
        error="System owner reservation/activation unavailable";
        return false;
    }
    const auto *accepted=backend.voice(slot);
    if(!accepted || accepted->registers.pitch!=pitch || accepted->registers.left!=volume.register_left ||
        accepted->registers.right!=volume.register_right || accepted->voice.envelope.adsr1!=s.adsr1 ||
        accepted->voice.envelope.adsr2!=s.adsr2) {
        error="System owner differs from verified menu register profile";return false;
    }
    std::fprintf(stderr,"System sampled owner: core=%u slot=%u pending=%u active=%u "
        "resource_bytes=%zu routing=dry-stereo effect_send=disabled scope=fresh-menu-session\n",
        slot/24,slot%24,owner.pending[slot/24].count,owner.active[slot/24].count,s.resource->bytes().size());
    std::fprintf(stderr,"System physical sample clock: stopped_walk=bound fifo_reuse=retained "
        "loop_mapping=resource-local room_playback=unbound\n");
    std::fprintf(stderr,"System voice envelope: program=%u registers=%04x/%04x "
                 "model=pcsx2-d983b2b hardware_parity=unverified\n",
                 static_cast<unsigned>(s.program),s.adsr1,s.adsr2);
    std::vector<int16_t> rendered;
    for (unsigned tick=0;tick<48000*2;++tick)
    {
        SampledBuses buses;
        if(backend.render(buses)) {
            error="Required or invalid system sample-clock decode";return false;
        }
        const auto &stereo=buses.cores[slot/24].dry;
        if(buses.cores[0].effect_send.left || buses.cores[0].effect_send.right ||
            buses.cores[1].effect_send.left || buses.cores[1].effect_send.right) {
            error="System menu unexpectedly requests reverb";return false;
        }
        const auto &voice=*backend.voice(slot);
        if(stereo.left!=stereo.right) {error="System mono profile produced unequal channels";return false;}
        int32_t value=stereo.left;
        value = floor_div(static_cast<int64_t>(value) * 32766, 32768); // master register 0x3fff
        rendered.push_back(static_cast<int16_t>(value));
        if(voice.voice.envelope.phase==EnvelopePhase::Stopped) {
            pcm.swap(rendered);
            std::fprintf(stderr,"System sample clock: program=%u frames=%zu endx=%u "
                "fifo_remaining=%u cutoff=reference-decode-end hardware_parity=unverified\n",
                s.program,pcm.size(),voice.voice.endx ? 1u : 0u,voice.voice.write-voice.voice.read);
            std::fprintf(stderr,"System voice registers: sample=%llu pitch=%u left=%u right=%u "
                "boundary=sample-clock output=stereo-fixed\n",
                static_cast<unsigned long long>(voice.sample),voice.registers.pitch,
                voice.registers.left,voice.registers.right);
            return true;
        }
    }
    error="System sample-clock budget exhausted";
    return false;
}
} // namespace recvx
