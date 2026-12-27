#include "versions/ps2/audio/sampled_owner.h"
#include <algorithm>
#include <cstring>
#include <new>
#include <tuple>
#include <cstdio>

namespace recvx {
static bool same_view(const RecvxSoundProgramView &a,const RecvxSoundProgramView &b)
{
    return std::tie(a.program_index,a.set_index,a.sample_index,a.wave_index,
        a.wave_offset,a.wave_size,a.body_size,a.rate,a.adsr1,a.adsr2,a.base_note,
        a.velocity_curve,a.loop,a.spu_attributes)==
        std::tie(b.program_index,b.set_index,b.sample_index,b.wave_index,
        b.wave_offset,b.wave_size,b.body_size,b.rate,b.adsr1,b.adsr2,b.base_note,
        b.velocity_curve,b.loop,b.spu_attributes) &&
        !std::memcmp(a.program,b.program,sizeof(a.program)) &&
        !std::memcmp(a.split,b.split,sizeof(a.split)) &&
        !std::memcmp(a.sample_set,b.sample_set,sizeof(a.sample_set)) &&
        !std::memcmp(a.sample,b.sample,sizeof(a.sample));
}
int SampledResource::load(const uint8_t *bank,size_t size,unsigned program,
    std::shared_ptr<const SampledResource> &output)
{
    if(!bank || size>16u*1024u*1024u) return RECVX_SOUND_PROGRAM_INVALID;
    RecvxSoundProgramView view{};
    const int result=recvx_sound_program_view(bank,size,program,&view);
    if(result) return result;
    if(view.wave_offset>size ||
        view.wave_size>size-view.wave_offset) return RECVX_SOUND_PROGRAM_INVALID;
    try {
        auto resource=std::shared_ptr<SampledResource>(new SampledResource);
        resource->view_=view;
        resource->bytes_.assign(bank+view.wave_offset,bank+view.wave_offset+view.wave_size);
        output=std::move(resource);
    } catch(const std::bad_alloc &) { return RECVX_SOUND_PROGRAM_REQUIRED; }
    return RECVX_SOUND_PROGRAM_OK;
}
int SampledResource::load_for_note(const uint8_t *bank,size_t size,unsigned program,
    unsigned note,std::shared_ptr<const SampledResource> &output)
{
    if(!bank || size>16u*1024u*1024u) return RECVX_SOUND_PROGRAM_INVALID;
    RecvxSoundProgramView view{};
    const int result=recvx_sound_program_view_for_note(bank,size,program,note,&view);
    if(result) return result;
    if(!view.wave_size) return RECVX_SOUND_PROGRAM_OK;
    if(view.wave_offset>size || view.wave_size>size-view.wave_offset)
        return RECVX_SOUND_PROGRAM_INVALID;
    try {
        auto resource=std::shared_ptr<SampledResource>(new SampledResource);
        resource->view_=view;
        resource->bytes_.assign(bank+view.wave_offset,bank+view.wave_offset+view.wave_size);
        output=std::move(resource);
    } catch(const std::bad_alloc &) { return RECVX_SOUND_PROGRAM_REQUIRED; }
    return RECVX_SOUND_PROGRAM_OK;
}
int SampledOwnerBackend::offer(uint64_t id,std::shared_ptr<const SampledResource> resource)
{
    if(!resource) return RECVX_SOUND_PROGRAM_INVALID;
    for(const auto &slot:slots_) if(slot.state && slot.resource_id==id && slot.resource!=resource)
        return RECVX_SOUND_PROGRAM_INVALID;
    offered_id_=id;offered_=std::move(resource);
    return RECVX_SOUND_PROGRAM_OK;
}
int SampledResource::load_for_note(std::shared_ptr<const std::vector<uint8_t>> bank,
    size_t offset,size_t size,unsigned program,unsigned note,
    std::shared_ptr<const SampledResource> &output)
{
    if(!bank || offset>bank->size() || size>bank->size()-offset)
        return RECVX_SOUND_PROGRAM_INVALID;
    std::shared_ptr<const SampledResource> loaded;
    const int result=load_for_note(bank->data()+offset,size,program,note,loaded);
    if(result || !loaded) return result;
    // This object is still private; publish only after its resident owner binds.
    auto resource=std::const_pointer_cast<SampledResource>(loaded);
    resource->bank_=std::move(bank);resource->bank_offset_=offset;resource->bank_size_=size;
    output=std::move(loaded);
    return RECVX_SOUND_PROGRAM_OK;
}
int SampledOwnerBackend::reserve(void *context,unsigned id,uint64_t resource,
    const RecvxSoundProgramView *view)
{
    if(!context || !view || id>=48) return RECVX_SOUND_PROGRAM_INVALID;
    auto &self=*static_cast<SampledOwnerBackend *>(context);
    auto &slot=self.slots_[id];
    if(slot.state) return RECVX_SOUND_PROGRAM_INVALID;
    if(!self.offered_ || resource!=self.offered_id_) return RECVX_SOUND_PROGRAM_REQUIRED;
    if(!same_view(*view,self.offered_->view())) return RECVX_SOUND_PROGRAM_INVALID;
    const unsigned core=view->spu_attributes&0x30u;
    if((core==0x10 && id>=24) || (core==0x20 && id<24)) return RECVX_SOUND_PROGRAM_INVALID;
    slot.resource=self.offered_;slot.resource_id=resource;slot.state=1;
    return RECVX_SOUND_PROGRAM_OK;
}
int SampledOwnerBackend::activate(void *context,const RecvxSoundVoiceActivationBatch *batch)
{
    if(!context || !batch || !batch->count || batch->count>48) return RECVX_SOUND_PROGRAM_INVALID;
    auto &self=*static_cast<SampledOwnerBackend *>(context);
    std::array<SampledOutput,48> staged{};
    std::array<bool,48> bank_addressed{};
    uint32_t masks[2]{};
    unsigned previous_core=0;
    for(unsigned i=0;i<batch->count;++i) {
        const auto &entry=batch->voices[i];
        if(entry.slot>=48) return RECVX_SOUND_PROGRAM_INVALID;
        const unsigned core=entry.slot/24,bit=1u<<(entry.slot%24);
        const auto &slot=self.slots_[entry.slot];
        if(core<previous_core || (masks[core]&bit) || slot.state!=1 ||
            slot.resource_id!=entry.resource_id || !slot.resource ||
            !same_view(entry.view,slot.resource->view())) return RECVX_SOUND_PROGRAM_INVALID;
        previous_core=core;masks[core]|=bit;
        // MODHSYN sample41 low nibble selects dryL/dryR/wetL/wetR;
        // bits4/5 select allocation core. Unknown high attributes stay required.
        if(entry.view.spu_attributes&0xc0u || entry.initial.work.pitch_input.instrument_mode ||
            entry.initial.work.pitch_input.extra_mode) return RECVX_SOUND_PROGRAM_REQUIRED;
        const SampledRegisters regs{entry.initial.pitch.register_pitch,
            entry.initial.volume.register_left,entry.initial.volume.register_right};
        size_t memory_size=slot.resource->bytes().size();
        uint32_t loop=0,start=0;
        if(slot.used) {
            if(!slot.playing_resource || slot.output.sample!=self.sample_) return RECVX_SOUND_PROGRAM_INVALID;
            if(slot.resource==slot.playing_resource) {
                loop=slot.output.voice.loop;
                bank_addressed[entry.slot]=slot.bank_addressed;
            } else if(!(slot.resource->bytes()[1]&4)) {
                const auto &previous=*slot.playing_resource;
                const auto &next=*slot.resource;
                if(!next.bank_ || next.bank_!=previous.bank_ ||
                    next.bank_offset_!=previous.bank_offset_ || next.bank_size_!=previous.bank_size_) {
                    std::fprintf(stderr,"MIDI sampled activation rejected: slot=%u resource=%llu "
                        "previous_wave=0x%x next_wave=0x%x retained_loop=0x%x "
                        "reason=unmapped-retained-loop\n",entry.slot,
                        static_cast<unsigned long long>(entry.resource_id),
                        previous.view_.wave_offset,entry.view.wave_offset,slot.output.voice.loop);
                    return RECVX_SOUND_PROGRAM_REQUIRED;
                }
                bank_addressed[entry.slot]=true;
                loop=slot.output.voice.loop+(slot.bank_addressed ? 0 : previous.view_.wave_offset);
            }
        }
        if(bank_addressed[entry.slot]) {
            memory_size=slot.resource->bank_size_;
            start=entry.view.wave_offset;
        }
        const int result=sampled_output_begin(memory_size,entry.initial.note.adsr.adsr1,
            entry.initial.note.adsr.adsr2,self.model_,regs,staged[entry.slot]);
        if(result) return result;
        if(slot.used) {
            if(!slot.playing_resource || slot.output.sample!=self.sample_) return RECVX_SOUND_PROGRAM_INVALID;
            // Key-on preserves FIFO and the old loop register. Promote local
            // offsets only when both waves prove the same resident program.
            auto reused=slot.output.voice;
            const int restarted=sampled_voice_restart(memory_size,loop,
                entry.initial.note.adsr.adsr1,entry.initial.note.adsr.adsr2,self.model_,reused);
            if(restarted) return restarted;
            staged[entry.slot].voice=reused;
        }
        staged[entry.slot].voice.block=start;
        staged[entry.slot].sample=self.sample_;
    }
    if(masks[0]!=batch->key_on[0] || masks[1]!=batch->key_on[1]) return RECVX_SOUND_PROGRAM_INVALID;
    for(unsigned i=0;i<batch->count;++i) {
        auto &slot=self.slots_[batch->voices[i].slot];
        slot.output=staged[batch->voices[i].slot];slot.state=2;slot.used=true;
        slot.playing_resource=slot.resource;
        slot.bank_addressed=bank_addressed[batch->voices[i].slot];
    }
    return RECVX_SOUND_PROGRAM_OK;
}
int SampledOwnerBackend::release_slots(const uint8_t *ids,unsigned count,uint8_t state)
{
    if((count && !ids) || count>48) return RECVX_SOUND_PROGRAM_INVALID;
    uint64_t seen=0;
    for(unsigned i=0;i<count;++i) {
        if(ids[i]>=48 || (seen&(uint64_t{1}<<ids[i])) || slots_[ids[i]].state!=state)
            return RECVX_SOUND_PROGRAM_INVALID;
        seen|=uint64_t{1}<<ids[i];
    }
    for(unsigned i=0;i<count;++i)
        if(state==2 && slots_[ids[i]].output.voice.envelope.phase!=EnvelopePhase::Stopped)
            return RECVX_SOUND_PROGRAM_REQUIRED;
    for(unsigned i=0;i<count;++i) {slots_[ids[i]].resource.reset();slots_[ids[i]].state=0;}
    return RECVX_SOUND_PROGRAM_OK;
}
int SampledOwnerBackend::cancel(void *context,const uint8_t *ids,unsigned count)
{
    return context ? static_cast<SampledOwnerBackend *>(context)->release_slots(ids,count,1) :
        RECVX_SOUND_PROGRAM_INVALID;
}
int SampledOwnerBackend::retire(void *context,const uint8_t *ids,unsigned count)
{
    return context ? static_cast<SampledOwnerBackend *>(context)->release_slots(ids,count,2) :
        RECVX_SOUND_PROGRAM_INVALID;
}
int SampledOwnerBackend::key_off(void *context,const uint32_t masks[2])
{
    if(!context || !masks || ((masks[0]|masks[1])&0xff000000u)) return RECVX_SOUND_PROGRAM_INVALID;
    auto &self=*static_cast<SampledOwnerBackend *>(context);
    std::array<SampledOutput,48> staged{};
    for(unsigned id=0;id<48;++id) if(masks[id/24]&(1u<<(id%24))) {
        if(self.slots_[id].state!=2) return RECVX_SOUND_PROGRAM_INVALID;
        staged[id]=self.slots_[id].output;
        const int result=sampled_output_release(staged[id],self.sample_);
        if(result) return result;
    }
    for(unsigned id=0;id<48;++id) if(masks[id/24]&(1u<<(id%24))) self.slots_[id].output=staged[id];
    return RECVX_SOUND_PROGRAM_OK;
}
int SampledOwnerBackend::write_tick(void *context,const RecvxSoundVoiceTickBatch *batch)
{
    if(!context || !batch || batch->count>48) return RECVX_SOUND_PROGRAM_INVALID;
    auto &self=*static_cast<SampledOwnerBackend *>(context);
    std::array<SampledOutput,48> staged{};
    uint64_t seen=0;unsigned surviving=0,previous_core=0;
    for(unsigned i=0;i<batch->count;++i) {
        const auto &entry=batch->entries[i];
        if(entry.slot>=48 || (seen&(uint64_t{1}<<entry.slot)) || self.slots_[entry.slot].state!=2 ||
            entry.slot/24<previous_core || entry.retire>1 || entry.envelope_feedback_valid>1)
            return RECVX_SOUND_PROGRAM_INVALID;
        seen|=uint64_t{1}<<entry.slot;previous_core=entry.slot/24;
        if(entry.retire) {
            if(entry.writes.pitch_write || entry.writes.volume_write) return RECVX_SOUND_PROGRAM_INVALID;
            if(self.slots_[entry.slot].output.voice.envelope.phase!=EnvelopePhase::Stopped)
                return RECVX_SOUND_PROGRAM_REQUIRED;
            continue;
        }
        ++surviving;staged[entry.slot]=self.slots_[entry.slot].output;
        const int result=sampled_output_write(staged[entry.slot],self.sample_,entry.writes);
        if(result) return result;
    }
    if(surviving!=batch->surviving) return RECVX_SOUND_PROGRAM_INVALID;
    for(unsigned i=0;i<batch->count;++i) {
        const auto &entry=batch->entries[i];auto &slot=self.slots_[entry.slot];
        if(entry.retire) {slot.resource.reset();slot.state=0;}
        else slot.output=staged[entry.slot];
    }
    return RECVX_SOUND_PROGRAM_OK;
}
const SampledOutput *SampledOwnerBackend::voice(unsigned id) const
{
    return id<48 && slots_[id].state==2 ? &slots_[id].output : nullptr;
}
int SampledOwnerBackend::observe(RecvxSoundVoiceEndObservation &output) const
{
    if(model_!=EnvelopeModel::Pcsx2D983b2b) return RECVX_SOUND_PROGRAM_REQUIRED;
    RecvxSoundVoiceEndObservation next{};
    next.cores_bound=3;
    for(unsigned id=0;id<48;++id) {
        const auto &slot=slots_[id];
        next.envelopes_bound|=uint64_t{1}<<id;
        next.envelope[id]=slot.output.voice.envelope.level;
        if(slot.output.voice.endx) next.endx[id/24]|=1u<<(id%24);
    }
    output=next;return RECVX_SOUND_PROGRAM_OK;
}
int SampledOwnerBackend::render(SampledBuses &output)
{
    if(model_!=EnvelopeModel::Pcsx2D983b2b) return RECVX_SOUND_PROGRAM_REQUIRED;
    if(sample_==UINT64_MAX) return RECVX_SOUND_PROGRAM_INVALID;
    std::array<SampledOutput,48> staged{};
    SampledBuses next{};
    for(unsigned id=0;id<48;++id) if(slots_[id].used) {
        const auto &slot=slots_[id];staged[id]=slot.output;
        if(staged[id].sample!=sample_) return RECVX_SOUND_PROGRAM_INVALID;
        SampledStereo value;
        const auto &resource=*slot.playing_resource;
        const auto *bytes=slot.bank_addressed ? resource.bank_->data()+resource.bank_offset_ : resource.bytes().data();
        const auto size=slot.bank_addressed ? resource.bank_size_ : resource.bytes().size();
        const int result=sampled_output_physical_tick(bytes,size,staged[id],value);
        if(result) return result;
        const unsigned flags=slot.playing_resource->view().spu_attributes;
        auto &core=next.cores[id/24];
        if(flags&1) core.dry.left+=value.left;
        if(flags&2) core.dry.right+=value.right;
        if(flags&4) core.effect_send.left+=value.left;
        if(flags&8) core.effect_send.right+=value.right;
    }
    for(unsigned id=0;id<48;++id) if(slots_[id].used) slots_[id].output=staged[id];
    ++sample_;output=next;return RECVX_SOUND_PROGRAM_OK;
}
int SampledOwnerBackend::render_block(SampledBuses *output,unsigned count,unsigned capacity)
{
    if(!output || !count || capacity<count) return RECVX_SOUND_PROGRAM_INVALID;
    const auto copy=[](void *target,const SampledBuses *block,unsigned frames) -> int {
        std::copy_n(block,frames,static_cast<SampledBuses *>(target));
        return RECVX_SOUND_PROGRAM_OK;
    };
    return render_submit(count,copy,output);
}
int SampledOwnerBackend::render_submit(unsigned count,BlockSink sink,void *context)
{
    if(!sink || !count) return RECVX_SOUND_PROGRAM_INVALID;
    if(count>200) return RECVX_SOUND_PROGRAM_REQUIRED;
    if(model_!=EnvelopeModel::Pcsx2D983b2b) return RECVX_SOUND_PROGRAM_REQUIRED;
    if(sample_>UINT64_MAX-count) return RECVX_SOUND_PROGRAM_INVALID;
    std::array<SampledOutput,48> staged{};
    std::array<SampledBuses,200> block{};
    // Each slot holds its immutable playing resource until the block commits.
    // Pending replacements and retired slots still use that same resource.
    struct Lane {
        SampledOutput *state;
        const uint8_t *bytes;
        size_t size;
        unsigned core,flags;
    };
    Lane lanes[48]{};
    unsigned lane_count=0;
    for(unsigned id=0;id<48;++id) if(slots_[id].used) {
        const auto &slot=slots_[id];
        auto &state=staged[id];
        state=slot.output;
        const auto &resource=*slot.playing_resource;
        const auto *bytes=slot.bank_addressed ? resource.bank_->data()+resource.bank_offset_ : resource.bytes().data();
        const auto size=slot.bank_addressed ? resource.bank_size_ : resource.bytes().size();
        if(state.voice.envelope.phase==EnvelopePhase::Stopped && state.bound && state.sample==sample_) {
            const auto &regs=state.registers;
            SampledStereo silence;
            if(!sampled_fixed_volume(0,regs.left,regs.right,silence) &&
                !sampled_voice_stopped_block(bytes,size,std::min<unsigned>(regs.pitch,0x3fff),state.voice,count)) {
                state.sample+=count;
                continue;
            }
            // A later bad header must not hide an earlier fault in another
            // slot. Replay this unchanged voice in original frame/slot order.
        }
        lanes[lane_count++]={&state,bytes,size,id/24,resource.view().spu_attributes};
    }
    for(unsigned frame=0;frame<count;++frame) {
        for(unsigned i=0;i<lane_count;++i) {
            const auto &lane=lanes[i];
            if(lane.state->sample!=sample_+frame) return RECVX_SOUND_PROGRAM_INVALID;
            SampledStereo value;
            const int result=sampled_output_physical_tick(lane.bytes,lane.size,*lane.state,value);
            if(result) return result;
            auto &core=block[frame].cores[lane.core];
            const unsigned flags=lane.flags;
            //48 wide17-bit voices fit int32; preserve slot-order addition.
            if(flags&1) core.dry.left+=value.left;
            if(flags&2) core.dry.right+=value.right;
            if(flags&4) core.effect_send.left+=value.left;
            if(flags&8) core.effect_send.right+=value.right;
        }
    }
    const int accepted=sink(context,block.data(),count);
    if(accepted) return accepted;
    for(unsigned id=0;id<48;++id) if(slots_[id].used) slots_[id].output=staged[id];
    sample_+=count;
    return RECVX_SOUND_PROGRAM_OK;
}
}
