#pragma once
#include "versions/ps2/audio/sampled_output.h"
#include "versions/ps2/content/sound_voice_owner.h"
#include <array>
#include <memory>
#include <vector>

namespace recvx {
// Construct only from a bounded program bank. A reservation retains immutable
// waveform storage even when its source bank or offered resource is replaced.
class SampledResource {
public:
    const RecvxSoundProgramView &view() const { return view_; }
    const std::vector<uint8_t> &bytes() const { return bytes_; }
    static int load(const uint8_t *bank, size_t size, unsigned program,
        std::shared_ptr<const SampledResource> &output);
    static int load_for_note(const uint8_t *bank, size_t size, unsigned program,
        unsigned note, std::shared_ptr<const SampledResource> &output);
    // Shared resident program identity permits retained loop addresses to cross
    // waveform boundaries within this exact immutable bank, never another bank.
    static int load_for_note(std::shared_ptr<const std::vector<uint8_t>> bank,
        size_t offset, size_t size, unsigned program, unsigned note,
        std::shared_ptr<const SampledResource> &output);
private:
    friend class SampledOwnerBackend;
    SampledResource() = default;
    RecvxSoundProgramView view_{};
    std::vector<uint8_t> bytes_;
    std::shared_ptr<const std::vector<uint8_t>> bank_;
    size_t bank_offset_=0, bank_size_=0;
};
struct SampledCoreBuses { SampledStereo dry{}, effect_send{}; };
struct SampledBuses { SampledCoreBuses cores[2]; };

// Serialized, resource-local backend. Retired slots retain their last resource
// for silent physical stepping; pending replacement commits only on key-on.
// The four buses are BEFORE core clipping/master/reverb/output. Accepting an
// owner transaction here must not by itself accept a game playback request.
class SampledOwnerBackend {
public:
    explicit SampledOwnerBackend(EnvelopeModel model) : model_(model) {}
    int offer(uint64_t id, std::shared_ptr<const SampledResource> resource);
    static int reserve(void *, unsigned, uint64_t, const RecvxSoundProgramView *);
    static int activate(void *, const RecvxSoundVoiceActivationBatch *);
    static int cancel(void *, const uint8_t *, unsigned);
    static int retire(void *, const uint8_t *, unsigned);
    static int key_off(void *, const uint32_t masks[2]);
    static int write_tick(void *, const RecvxSoundVoiceTickBatch *);
    // Modeled ENDX/envelope for active, pending and retired physical slots.
    int observe(RecvxSoundVoiceEndObservation &output) const;
    int render(SampledBuses &output); // One48kHz sample, all voices atomically.
    // A bounded interval with no intervening register writes. Stage used
    // physical voices once; all samples/voices/buses commit together. Retired
    // slots still walk their headers/FIFO counters exactly as scalar steps.
    int render_block(SampledBuses *output, unsigned count, unsigned capacity);
    // Synchronous sink, no reentry. Keep the staged physical voices private
    // until the entire driver group and the device have accepted this block.
    using BlockSink = int (*)(void *, const SampledBuses *, unsigned);
    int render_submit(unsigned count, BlockSink sink, void *context);
    uint64_t sample() const { return sample_; }
    const SampledOutput *voice(unsigned slot) const;
private:
    struct Slot {
        std::shared_ptr<const SampledResource> resource;
        std::shared_ptr<const SampledResource> playing_resource;
        uint64_t resource_id=0;
        SampledOutput output;
        uint8_t state=0; // free/pending/active
        bool used=false;
        bool bank_addressed=false;
    };
    int release_slots(const uint8_t *, unsigned, uint8_t state);
    std::array<Slot,48> slots_{};
    std::shared_ptr<const SampledResource> offered_;
    uint64_t offered_id_=0, sample_=0;
    EnvelopeModel model_;
};
}
