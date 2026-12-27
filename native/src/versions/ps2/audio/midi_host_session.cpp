#include "versions/ps2/audio/midi_host_session.h"
#include "versions/ps2/audio/sampled_owner.h"
#include "versions/ps2/content/sound_midi_source_scheduler.h"
#include "versions/ps2/content/sound_midi_volume.h"
#include <array>
#include <memory>
#include <map>
#include <new>
#include <cstdio>
#include <cstdlib>

static bool midi_trace_enabled()
{
#ifndef RECVX_DISTRIBUTION
    static const bool enabled = [] {
#ifdef _MSC_VER
        char *value = nullptr; size_t length = 0;
        const int result = _dupenv_s(&value, &length, "RECVX_MIDI_TRACE");
        const bool selected = !result && value && value[0] == '1' && !value[1];
        std::free(value);
        return selected;
#else
        const char *value = std::getenv("RECVX_MIDI_TRACE");
        return value && value[0] == '1' && !value[1];
#endif
    }();
    return enabled;
#else
    return false;
#endif
}

using namespace recvx;

struct RecvxMidiHostSession
{
    std::shared_ptr<const std::vector<uint8_t>> pack;
    std::shared_ptr<const std::vector<uint8_t>> program;
    uint32_t program_offset = 0, program_size = 0, program_generation = 0;
    bool split_bank1 = false;
    unsigned selected_list = 0;
    unsigned trace_bank = 0;
    RecvxSoundSequenceView view{};
    RecvxSoundMidiSourceScheduler scheduler{};
    RecvxSoundVoiceOwner owner{};
    SampledOwnerBackend backend{EnvelopeModel::Pcsx2D983b2b};
    std::array<RecvxSoundChannel,16> channels{};
    std::array<uint8_t,16> sustain{};
    using ResourceMap = std::map<unsigned,std::shared_ptr<const SampledResource>>;
    // Only a staged worker inserts, and only into a private copy on a miss.
    std::shared_ptr<ResourceMap> resources;
    RecvxSoundMidiVolume volume{};
    RecvxSoundDriverGroups groups{};
    uint32_t cadence = 0;
    unsigned port = 0;
    uint64_t workers = 0;
    bool started = false;
    bool selected = false;
    bool stopped = false;
    // Diagnostic state follows staged session copies; rejected workers emit
    // no key-on records. The lifetime cap includes Select/restart cycles.
    unsigned trace_notes = 0;
    uint64_t trace_key_on = 0;
};

static void trace_key_on(RecvxMidiHostSession &s)
{
    if (!midi_trace_enabled()) return;
    for (unsigned id = 0; id < 48 && s.trace_notes < 256; ++id) {
        if (!(s.trace_key_on & (uint64_t{1} << id))) continue;
        const auto *physical = s.backend.voice(id);
        if (!physical) continue;
        const auto &v = s.owner.slots[id];
        const auto &wave = physical->voice;
        std::fprintf(stderr, "MIDI timbre key-on: boundary=audio.midi.timbre port=%u "
            "sample=%llu worker=%llu bank=%u list=%u record=0x%x tick=%u program_generation=%u "
            "slot=%u channel=%u program=%u note=%u velocity=%u wave=%u "
            "wave_offset=0x%x wave_bytes=%u address_bytes=%u block=0x%x loop=0x%x "
            "pitch=%u volume=0x%x/0x%x adsr=0x%x/0x%x route=0x%x "
            "trace_note=%u/256 scope=accepted-worker parity=unverified\n",
            s.port, static_cast<unsigned long long>(s.backend.sample()),
            static_cast<unsigned long long>(s.workers), s.trace_bank, s.selected_list, s.view.record_offset,
            s.scheduler.source_tick, s.program_generation, id, v.channel_id % 16,
            v.view.program_index, static_cast<unsigned>(v.voice.work.key),
            static_cast<unsigned>(v.voice.velocity), v.view.wave_index,
            v.view.wave_offset, v.view.wave_size, wave.size, wave.block, wave.loop,
            static_cast<unsigned>(physical->registers.pitch),
            static_cast<unsigned>(physical->registers.left),
            static_cast<unsigned>(physical->registers.right),
            static_cast<unsigned>(wave.envelope.adsr1),
            static_cast<unsigned>(wave.envelope.adsr2),
            static_cast<unsigned>(v.view.spu_attributes), ++s.trace_notes);
    }
}

extern "C" int recvx_midi_host_create(const unsigned char *pack, size_t size,
    unsigned bank, unsigned list, RecvxMidiHostSession **output)
{
    if (!pack || !output || *output || size > 16u*1024u*1024u)
        return RECVX_SOUND_SEQUENCE_INVALID;
    try {
        auto next = std::make_unique<RecvxMidiHostSession>();
        int result = recvx_sound_sequence_view(pack, size, bank, list, &next->view);
        if (result) return result;
        next->pack = std::make_shared<const std::vector<uint8_t>>(pack, pack+size);
        next->program = next->pack;
        next->program_offset = next->view.program_offset;
        next->program_size = next->view.program_size;
        next->trace_bank = bank;
        next->selected_list = list;
        result = recvx_sound_voice_owner_init(&next->owner);
        if (result) return result;
        for (auto &channel : next->channels) recvx_sound_channel_init(&channel);
        recvx_sound_midi_volume_init(&next->volume);
        *output = next.release();
        return RECVX_SOUND_SEQUENCE_OK;
    } catch (const std::bad_alloc &) { return RECVX_SOUND_SEQUENCE_REQUIRED; }
}
extern "C" void recvx_midi_host_destroy(RecvxMidiHostSession *session) { delete session; }

/* Immutable authored-note preflight. MODHSYN resolves a valid sparse table
 * null binding to no voice, for both split bank1 and embedded room banks.
 * Malformed/unsupported program data still rejects before Start. */
static int preflight_notes(const unsigned char *sequence, size_t sequence_size,
    const RecvxSoundSequenceView &record, const unsigned char *program, size_t program_size,
    const std::array<RecvxSoundChannel,16> &channels, int *independent = nullptr)
{
    RecvxSoundSequenceCursor cursor{};
    int result=recvx_sound_sequence_begin(sequence,sequence_size,&record,&cursor);
    if(result)return result;
    // Match MODMIDI's source default, including a nonzero first delta.
    cursor.tempo=500000u;
    std::array<unsigned,16> programs;
    unsigned assigned = 0;
    bool inherited = false;
    // Select resets parser caches, but keeps MODHSYN channel state alive.
    for(unsigned ch=0;ch<programs.size();++ch)programs[ch]=channels[ch].program;
    while(!cursor.ended) {
        // The supported parser is linear and every event consumes bytes.
        // The bounded owned record, rather than a song-length limit, bounds work.
        const auto previous=cursor.offset;
        RecvxSoundSequenceEvent event{};
        result=recvx_sound_sequence_next(sequence,sequence_size,&cursor,&event);
        if(result)return result;
        if(cursor.offset<=previous)return RECVX_SOUND_SEQUENCE_INVALID;
        const unsigned ch=event.status&15u,kind=event.status&0xf0u;
        if(kind==0xc0) { programs[ch]=event.data1; assigned|=1u<<ch; }
        if(kind!=0x90 || !event.data2)continue;
        if(!(assigned&(1u<<ch))) inherited=true;
        if(programs[ch]==255)return RECVX_SOUND_SEQUENCE_REQUIRED;
        RecvxSoundProgramView view{};
        result=recvx_sound_program_view_for_note(program,program_size,programs[ch],event.data1,&view);
        if(result && recvx_sound_program_authored_empty(program,program_size,programs[ch]))continue;
        if(result)return result;
        // An authored key outside every split is an intentional unselected note.
        if(!view.wave_size)continue;
        RecvxSoundProgramNote note{};
        result=recvx_sound_program_note(&view,event.data1,event.data2,&note);
        if(result)return result;
    }
    if (independent) *independent = !inherited;
    return RECVX_SOUND_SEQUENCE_OK;
}

/* Validate the concrete retained sequence's authored note bindings before
 * installing a program. Parsing is independent of worker/device progress. */
static int preflight_bank1(const unsigned char *sequence, size_t sequence_size,
    const unsigned char *program, size_t program_size, unsigned selected,
    RecvxSoundSequenceView *output)
{
    if (!sequence || !sequence_size || !program || !program_size)
        return RECVX_SOUND_SEQUENCE_REQUIRED;
    if (sequence_size > 16u*1024u*1024u || program_size > 16u*1024u*1024u)
        return RECVX_SOUND_SEQUENCE_INVALID;
    RecvxSoundSequenceView view{};
    int result = recvx_sound_sequence_payload_view(sequence, sequence_size, selected, &view);
    if (result) return result;
    if (view.sequence_count != 4) return RECVX_SOUND_SEQUENCE_REQUIRED;
    for (unsigned list = 0; list < view.sequence_count; ++list) {
        RecvxSoundSequenceView record{};
        result = recvx_sound_sequence_payload_view(sequence, sequence_size, list, &record);
        if (result) return result;
        if (record.ticks_per_quarter != 480) return RECVX_SOUND_SEQUENCE_REQUIRED;
        RecvxSoundSequenceCursor cursor{};
        result = recvx_sound_sequence_begin(sequence, sequence_size, &record, &cursor);
        if (result) return result;
        std::array<unsigned,16> programs;
        programs.fill(255);
        unsigned budget = 4096;
        while (!cursor.ended) {
            if (!budget--) return RECVX_SOUND_SEQUENCE_BUDGET;
            RecvxSoundSequenceEvent event{};
            result = recvx_sound_sequence_next(sequence, sequence_size, &cursor, &event);
            if (result) return result;
            const unsigned ch = event.status & 15u, kind = event.status & 0xf0u;
            if (kind == 0xc0) programs[ch] = event.data1;
            if (list == selected && kind == 0x90 && event.data2) {
                if (programs[ch] == 255) return RECVX_SOUND_SEQUENCE_REQUIRED;
                std::shared_ptr<const SampledResource> resource;
                result = SampledResource::load_for_note(program, program_size,
                    programs[ch], event.data1, resource);
                if (result && recvx_sound_program_authored_empty(program,program_size,programs[ch])) continue;
                if (result) return result;
                if (!resource) return RECVX_SOUND_SEQUENCE_REQUIRED;
                RecvxSoundProgramNote note{};
                result = recvx_sound_program_note(&resource->view(), event.data1, event.data2, &note);
                if (result) return result;
                if (!note.selected) return RECVX_SOUND_SEQUENCE_REQUIRED;
            }
        }
    }
    *output = view;
    return RECVX_SOUND_SEQUENCE_OK;
}

extern "C" int recvx_midi_host_create_bank1(const unsigned char *sequence, size_t sequence_size,
    const unsigned char *program, size_t program_size, unsigned list, RecvxMidiHostSession **output)
{
    if (!output || *output) return RECVX_SOUND_SEQUENCE_INVALID;
    try {
        auto next = std::make_unique<RecvxMidiHostSession>();
        const int result = preflight_bank1(sequence, sequence_size, program, program_size, list, &next->view);
        if (result) return result;
        next->pack = std::make_shared<const std::vector<uint8_t>>(sequence, sequence+sequence_size);
        next->program = std::make_shared<const std::vector<uint8_t>>(program, program+program_size);
        next->program_size = static_cast<uint32_t>(program_size);
        next->program_generation = 1;
        next->split_bank1 = true;
        next->trace_bank = 1;
        next->selected_list = list;
        const int initialized = recvx_sound_voice_owner_init(&next->owner);
        if (initialized) return initialized;
        for (auto &channel : next->channels) recvx_sound_channel_init(&channel);
        recvx_sound_midi_volume_init(&next->volume);
        *output = next.release();
        return RECVX_SOUND_SEQUENCE_OK;
    } catch (const std::bad_alloc &) { return RECVX_SOUND_SEQUENCE_REQUIRED; }
}

extern "C" int recvx_midi_host_replace_bank1_program(RecvxMidiHostSession *s,
    const unsigned char *program, size_t size)
{
    if (!s) return RECVX_SOUND_SEQUENCE_INVALID;
    if (!s->split_bank1) return RECVX_SOUND_SEQUENCE_REQUIRED;
    if (s->started && (!s->selected && !s->stopped && !s->scheduler.ended))
        return RECVX_SOUND_SEQUENCE_REQUIRED;
    if (s->workers > UINT64_MAX/200 || s->backend.sample() != s->workers*200 ||
        s->owner.pending[0].count || s->owner.pending[1].count ||
        s->owner.active[0].count || s->owner.active[1].count ||
        s->owner.key_off[0] || s->owner.key_off[1]) return RECVX_SOUND_SEQUENCE_REQUIRED;
    if (s->program_generation == UINT32_MAX) return RECVX_SOUND_SEQUENCE_BUDGET;
    try {
        RecvxSoundSequenceView view{};
        const int result = preflight_bank1(s->pack->data(), s->pack->size(), program, size, s->selected_list, &view);
        if (result) return result;
        auto replacement = std::make_shared<const std::vector<uint8_t>>(program, program+size);
        s->program = std::move(replacement);
        s->program_size = static_cast<uint32_t>(size);
        ++s->program_generation;
        s->resources.reset(); // Retired physical slots retain their owned waveform.
        return RECVX_SOUND_SEQUENCE_OK;
    } catch (const std::bad_alloc &) { return RECVX_SOUND_SEQUENCE_REQUIRED; }
}

static int session_record(RecvxMidiHostSession *s, unsigned bank, unsigned list,
    RecvxSoundSequenceView *view)
{
    if (s->split_bank1) {
        if (bank != 1) return RECVX_SOUND_SEQUENCE_REQUIRED;
        return preflight_bank1(s->pack->data(), s->pack->size(), s->program->data(),
            s->program_size, list, view);
    }
    return recvx_sound_sequence_view(s->pack->data(), s->pack->size(), bank, list, view);
}

extern "C" int recvx_midi_host_prepare(RecvxMidiHostSession *s, const RecvxMidiHostConfig *config)
{
    if (!s) return RECVX_SOUND_SEQUENCE_INVALID;
    if (!config) return RECVX_SOUND_SEQUENCE_REQUIRED;
    if (s->started || config->port >= 10 || config->master > 127 || config->pan > 127 ||
        config->pitch > 16383 || config->clock.phase || config->clock.ticks ||
        config->clock.pending_ticks) return RECVX_SOUND_SEQUENCE_INVALID;
    if (config->clock.source_hz != 36864000 || config->clock.timer_count != 153600 ||
        config->interval_us != 4167 || config->pan != 64 || config->pitch != 8192)
        return RECVX_SOUND_SEQUENCE_REQUIRED;
    for (unsigned ch = 0; ch < 16; ++ch) {
        uint16_t route = 0, group = 0;
        int result = recvx_sound_driver_group_route(&config->groups, config->port, ch, &route);
        if (result) return result;
        if (route != (1u << config->port)) return RECVX_SOUND_SEQUENCE_REQUIRED;
        result = recvx_sound_driver_group_value(&config->groups, config->port, &group);
        if (result) return result;
    }
    RecvxSoundMidiSourceScheduler scheduler{};
    int result = recvx_sound_midi_source_begin(s->pack->data(), s->pack->size(),
        &s->view, config->interval_us << 7, 256, &scheduler);
    if (result) return result;
    auto volume = s->volume;
    result = recvx_sound_midi_volume_set(&volume, 255, config->master, 0, nullptr, nullptr);
    if (result) return result;
    s->scheduler = scheduler;
    s->volume = volume;
    s->groups = config->groups;
    s->port = config->port;
    s->cadence = recvx_sound_synth_step(config->interval_us);
    s->started = true;
    s->selected = true;
    return RECVX_SOUND_SEQUENCE_OK;
}

extern "C" int recvx_midi_host_begin(RecvxMidiHostSession *s, const RecvxMidiHostConfig *config)
{
    const int result = recvx_midi_host_prepare(s, config);
    if (!result) s->selected = false;
    return result;
}

static int select_idle(RecvxMidiHostSession *s, const RecvxSoundSequenceView &view,
    bool allow_selected = false)
{
    if (!s) return RECVX_SOUND_SEQUENCE_INVALID;
    if (!s->started || (!s->scheduler.ended && !s->stopped && !(allow_selected && s->selected)) ||
        (s->selected && !allow_selected))
        return RECVX_SOUND_SEQUENCE_REQUIRED;
    if (s->workers > UINT64_MAX/200 || s->backend.sample() > s->workers*200)
        return RECVX_SOUND_SEQUENCE_INVALID;
    if (s->backend.sample() != s->workers*200) return RECVX_SOUND_SEQUENCE_REQUIRED;
    RecvxSoundMidiSourceScheduler scheduler{};
    int result = recvx_sound_midi_source_begin(s->pack->data(), s->pack->size(),
        &view, s->scheduler.increment, 256, &scheduler);
    if (result) return result;
    auto volume = s->volume;
    result = recvx_sound_midi_volume_sequence_reset(&volume);
    if (result) return result;
    // MODMIDI 0x1994 clears parser caches to 0xff. Consequently 0x1620
    // replays no cached controls at Play after Select. MODHSYN stays intact.
    s->view = view;
    s->scheduler = scheduler;
    s->volume = volume;
    s->selected = true;
    s->stopped = false;
    return RECVX_SOUND_SEQUENCE_OK;
}

extern "C" int recvx_midi_host_select_ended(RecvxMidiHostSession *s)
{
    if (!s) return RECVX_SOUND_SEQUENCE_INVALID;
    if (!s->scheduler.ended) return RECVX_SOUND_SEQUENCE_REQUIRED;
    return select_idle(s, s->view);
}

extern "C" int recvx_midi_host_select_stopped(RecvxMidiHostSession *s)
{
    if (!s) return RECVX_SOUND_SEQUENCE_INVALID;
    return select_idle(s, s->view);
}

extern "C" int recvx_midi_host_validate_record(RecvxMidiHostSession *s, unsigned bank, unsigned list)
{
    return recvx_midi_host_check_record(s, bank, list, nullptr);
}

extern "C" int recvx_midi_host_check_record(RecvxMidiHostSession *s, unsigned bank, unsigned list,
    int *independent)
{
    if (independent) *independent = 0;
    if (!s) return RECVX_SOUND_SEQUENCE_INVALID;
    RecvxSoundSequenceView view{};
    int result = session_record(s, bank, list, &view);
    if (result) return result;
    if(!s->split_bank1) {
        result=preflight_notes(s->pack->data(),s->pack->size(),view,
            s->program->data()+view.program_offset,view.program_size,s->channels,
            s->started ? independent : nullptr);
        if(result)return result;
    }
    RecvxSoundMidiSourceScheduler scheduler{};
    return recvx_sound_midi_source_begin(s->pack->data(), s->pack->size(), &view,
        s->scheduler.increment, 256, &scheduler);
}

extern "C" int recvx_midi_host_select_record(RecvxMidiHostSession *s, unsigned bank, unsigned list)
{
    if (!s) return RECVX_SOUND_SEQUENCE_INVALID;
    RecvxSoundSequenceView view{};
    const int result = session_record(s, bank, list, &view);
    if (result) return result;
    if(!s->split_bank1) {
        const int notes=preflight_notes(s->pack->data(),s->pack->size(),view,
            s->program->data()+view.program_offset,view.program_size,s->channels);
        if(notes)return notes;
    }
    const int selected = select_idle(s, view, true);
    if (!selected) { s->selected_list = list; s->trace_bank = bank; }
    return selected;
}

extern "C" int recvx_midi_host_play_selected(RecvxMidiHostSession *s)
{
    if (!s) return RECVX_SOUND_SEQUENCE_INVALID;
    if (!s->started || !s->selected) return RECVX_SOUND_SEQUENCE_REQUIRED;
    if (s->workers > UINT64_MAX/200 || s->backend.sample() > s->workers*200)
        return RECVX_SOUND_SEQUENCE_INVALID;
    if (s->backend.sample() != s->workers*200) return RECVX_SOUND_SEQUENCE_REQUIRED;
    s->selected = false;
    return RECVX_SOUND_SEQUENCE_OK;
}

static int dispatch(void *context, const RecvxSoundSequenceEvent *event)
{
    auto &s = *static_cast<RecvxMidiHostSession *>(context);
    if (event->status == 0xff)
        return event->data1 == 0x51 ? RECVX_SOUND_SEQUENCE_OK : RECVX_SOUND_SEQUENCE_REQUIRED;
    const unsigned ch = event->status & 15u, kind = event->status & 0xf0u;
    auto &channel = s.channels[ch];
    const uint32_t channel_id = s.port*16+ch;
    if (kind == 0x90 && event->data2) {
        if (channel.program == 255) return RECVX_SOUND_SEQUENCE_REQUIRED;
        const unsigned resource_id = channel.program*128u+event->data1;
        std::shared_ptr<const SampledResource> resource;
        if (s.resources) {
            const auto found = s.resources->find(resource_id);
            if (found != s.resources->end()) resource = found->second;
        }
        if (!resource) {
            const auto offset = s.split_bank1 ? s.program_offset : s.view.program_offset;
            const auto size = s.split_bank1 ? s.program_size : s.view.program_size;
            const int result = SampledResource::load_for_note(s.program,offset,
                size, channel.program, event->data1, resource);
            if (result &&
                recvx_sound_program_authored_empty(s.program->data()+offset,size,channel.program)) {
                std::fprintf(stderr,"MIDI authored empty program: bank=%u list=%u program=%u key=%u binding=null voice=unallocated source=MODHSYN-075c\n",
                    s.trace_bank,s.selected_list,channel.program,event->data1);
                return RECVX_SOUND_SEQUENCE_OK;
            }
            if (result) return result;
            if (!resource) return RECVX_SOUND_SEQUENCE_OK;
            // Session access is serialized. The published table must remain
            // untouched if a later event or a voice sweep rejects this wake.
            using Resources = RecvxMidiHostSession::ResourceMap;
            if (!s.resources) s.resources = std::make_shared<Resources>();
            else if (s.resources.use_count() != 1)
                s.resources = std::make_shared<Resources>(*s.resources);
            s.resources->emplace(resource_id, resource);
        }
        int result = s.backend.offer(resource_id, resource);
        if (result) return result;
        unsigned slot = UINT32_MAX;
        return recvx_sound_voice_owner_enqueue(&s.owner, channel_id, &channel,
            resource_id, &resource->view(), event->data1, event->data2, 255,
            &s.cadence, SampledOwnerBackend::reserve, &s.backend, &slot);
    }
    if (kind == 0x80 || (kind == 0x90 && !event->data2))
        return recvx_sound_voice_owner_note_off(&s.owner, channel_id, &channel,
            event->data1, 255, &s.sustain[ch], SampledOwnerBackend::cancel, &s.backend);
    if (kind == 0xb0 && event->data1 == 64)
        return recvx_sound_voice_owner_sustain(&s.owner, channel_id, &s.sustain[ch],
            event->data2, SampledOwnerBackend::cancel, &s.backend);
    if (kind == 0xb0 && event->data1 == 123)
        return recvx_sound_voice_owner_all_notes_off(&s.owner, channel_id,
            SampledOwnerBackend::cancel, &s.backend);
    return recvx_sound_voice_owner_control(&s.owner, channel_id, &channel,
        event->status, event->data1, event->data2, 1);
}
static int authored(void *context, const RecvxSoundSequenceEvent *event)
{
    auto &s = *static_cast<RecvxMidiHostSession *>(context);
    return recvx_sound_midi_volume_dispatch(&s.volume, event, dispatch, &s);
}
static int cleanup(void *context, unsigned ch, unsigned controller)
{
    auto &s = *static_cast<RecvxMidiHostSession *>(context);
    if (ch >= 16) return RECVX_SOUND_SEQUENCE_INVALID;
    if (controller == 123)
        return recvx_sound_voice_owner_all_notes_off(&s.owner, s.port*16+ch,
            SampledOwnerBackend::cancel, &s.backend);
    if (controller != 64) return RECVX_SOUND_SEQUENCE_REQUIRED;
    return recvx_sound_voice_owner_sustain(&s.owner, s.port*16+ch, &s.sustain[ch],
        0, SampledOwnerBackend::cancel, &s.backend);
}
extern "C" int recvx_midi_host_stop(RecvxMidiHostSession *s, uint32_t budget)
{
    if (!s) return RECVX_SOUND_SEQUENCE_INVALID;
    if (!s->started) return RECVX_SOUND_SEQUENCE_REQUIRED;
    // PlaySwitch(mode0) on non-playing work is an actual no-op, including EOT.
    if (s->stopped || s->selected || s->scheduler.ended) return RECVX_SOUND_SEQUENCE_OK;
    if (s->workers > UINT64_MAX/200 || s->backend.sample() > s->workers*200)
        return RECVX_SOUND_SEQUENCE_INVALID;
    if (s->backend.sample() != s->workers*200) return RECVX_SOUND_SEQUENCE_REQUIRED;
    try {
        auto next = *s;
        for (unsigned ch = 0; ch < 16; ++ch) if (next.scheduler.used_channels & (1u << ch)) {
            for (unsigned controller : {64u, 123u}) {
                if (!budget) return RECVX_SOUND_SEQUENCE_BUDGET;
                const int result = cleanup(&next, ch, controller);
                if (result) return result;
                --budget;
            }
        }
        next.scheduler.used_channels = 0;
        next.stopped = true;
        *s = std::move(next);
        return RECVX_SOUND_SEQUENCE_OK;
    } catch (const std::bad_alloc &) { return RECVX_SOUND_SEQUENCE_REQUIRED; }
}

static int volume_controls(void *context, const RecvxSoundMidiVolumeBatch *batch)
{
    auto &s = *static_cast<RecvxMidiHostSession *>(context);
    for (unsigned i = 0; i < batch->count; ++i) {
        const unsigned ch = batch->channel[i];
        const int result = recvx_sound_voice_owner_control(&s.owner, s.port*16+ch,
            &s.channels[ch], 0xb0 | ch, 7, batch->value[i], 1);
        if (result) return result;
        // MODMIDI da4 marks every dispatched channel, including CC7 sent by
        // external MidiSetVolume rather than authored sequence messages.
        s.scheduler.used_channels |= static_cast<uint16_t>(1u << ch);
    }
    return RECVX_SOUND_SEQUENCE_OK;
}

extern "C" int recvx_midi_host_set_volume(RecvxMidiHostSession *s, unsigned selector, unsigned value)
{
    if (!s || (selector >= 16 && selector != 255) || value > 255)
        return RECVX_SOUND_SEQUENCE_INVALID;
    if (!s->started) return RECVX_SOUND_SEQUENCE_REQUIRED;
    if (s->workers > UINT64_MAX/200 || s->backend.sample() > s->workers*200)
        return RECVX_SOUND_SEQUENCE_INVALID;
    if (s->backend.sample() != s->workers*200) return RECVX_SOUND_SEQUENCE_REQUIRED;
    try {
        auto next = *s;
        const unsigned playing = !next.stopped && !next.selected && !next.scheduler.ended;
        const int result = recvx_sound_midi_volume_set(&next.volume, selector, value,
            playing, volume_controls, &next);
        if (result) return result;
        *s = std::move(next);
        return RECVX_SOUND_SEQUENCE_OK;
    } catch (const std::bad_alloc &) { return RECVX_SOUND_SEQUENCE_REQUIRED; }
}
static int observe(void *context, unsigned slot, uint32_t channel_id,
    RecvxSoundVoiceObservation *output)
{
    auto &s = *static_cast<RecvxMidiHostSession *>(context);
    if (!output || slot >= 48 || channel_id/16 != s.port)
        return RECVX_SOUND_SEQUENCE_INVALID;
    RecvxSoundVoiceEndObservation end{};
    int result = s.backend.observe(end);
    if (result) return result;
    uint16_t group = 0;
    result = recvx_sound_driver_group_value(&s.groups, s.port, &group);
    if (result) return result;
    *output = {s.channels[channel_id%16], end.envelope[slot], group};
    return RECVX_SOUND_SEQUENCE_OK;
}
static int activate(void *context, const RecvxSoundVoiceActivationBatch *batch)
{
    auto &s = *static_cast<RecvxMidiHostSession *>(context);
    const int result = SampledOwnerBackend::activate(&s.backend, batch);
    if (!result && midi_trace_enabled())
        s.trace_key_on |= batch->key_on[0] | (uint64_t{batch->key_on[1]} << 24);
    return result;
}
static int worker_rejected(const RecvxMidiHostSession &s, const char *stage, int result)
{
    std::fprintf(stderr,"MIDI session worker rejected: port=%u stage=%s result=%d workers=%llu "
        "sample=%llu cursor=0x%x tick=%u selected=%u stopped=%u ended=%u pending=%u/%u active=%u/%u\n",
        s.port,stage,result,static_cast<unsigned long long>(s.workers),
        static_cast<unsigned long long>(s.backend.sample()),s.scheduler.cursor.offset,
        s.scheduler.cursor.tick,static_cast<unsigned>(s.selected),static_cast<unsigned>(s.stopped),
        static_cast<unsigned>(s.scheduler.ended),s.owner.pending[0].count,s.owner.pending[1].count,
        s.owner.active[0].count,s.owner.active[1].count);
    return result;
}
extern "C" int recvx_midi_host_worker_controls_pan(RecvxMidiHostSession *s, uint32_t budget,
    unsigned value, unsigned pitch, unsigned pan)
{
    if (!s || (value > 127 && value != 256) || pitch > 16384 || pan > 128)
        return RECVX_SOUND_SEQUENCE_INVALID;
    if (!s->started) return RECVX_SOUND_SEQUENCE_REQUIRED;
    if (s->workers > UINT64_MAX/200 || s->backend.sample() > s->workers*200)
        return RECVX_SOUND_SEQUENCE_INVALID;
    // Finish the previous sample interval before applying its successor's
    // register writes. A delayed device sink cannot move those writes earlier.
    if (s->backend.sample() < s->workers*200)
        return RECVX_SOUND_SEQUENCE_REQUIRED;
    try {
        // All callbacks mutate this owned copy; external state is published
        // only after parser, pending and active sweeps have all accepted.
        auto next = *s;
        // FD01/02 affect only existing voices. Validate the lists before
        // skipping empty channels, including pending and releasing voices in
        // the mask. Every message still consumes its original budget slot.
        unsigned occupied = 0;
        if (pan != 128 || pitch != 16384) {
            if (!budget) return RECVX_SOUND_SEQUENCE_BUDGET;
            if (!recvx_sound_voice_owner_valid(&next.owner)) return RECVX_SOUND_PROGRAM_INVALID;
            for (const auto &slot : next.owner.slots)
                if (slot.state && slot.channel_id / 16 == next.port)
                    occupied |= 1u << (slot.channel_id % 16);
        }
        if (pan != 128) {
            for (unsigned ch = 0; ch < 16; ++ch) {
                if (!budget) return RECVX_SOUND_SEQUENCE_BUDGET;
                --budget;
                if (!(occupied & (1u << ch))) continue;
                const int result = recvx_sound_voice_owner_extended_pan(&next.owner,
                    next.port*16+ch, pan, 1);
                if (result) return result;
            }
        }
        if (pitch != 16384) {
            for (unsigned ch = 0; ch < 16; ++ch) {
                if (!budget) return RECVX_SOUND_SEQUENCE_BUDGET;
                --budget;
                if (!(occupied & (1u << ch))) continue;
                const int result = recvx_sound_voice_owner_extended_pitch(&next.owner,
                    next.port*16+ch, pitch & 127u, pitch >> 7);
                if (result) return result;
            }
        }
        unsigned events = 0;
        int result = (next.selected || next.stopped) ? RECVX_SOUND_SEQUENCE_OK :
            recvx_sound_midi_source_wake(&next.scheduler, 1, budget,
                authored, cleanup, &next, &events);
        if (result) return worker_rejected(next,"sequence",result);
        result = recvx_sound_voice_owner_flush_key_off(&next.owner,
            SampledOwnerBackend::key_off, &next.backend);
        if (result) return worker_rejected(next,"key-off",result);
        result = recvx_sound_voice_owner_activate(&next.owner, &next.cadence,
            nullptr, observe, activate, &next);
        if (result && result != RECVX_SOUND_VOICE_WAIT) return worker_rejected(next,"activation",result);
        RecvxSoundVoiceTickObservation observation{};
        result = next.backend.observe(observation.end);
        if (result) return worker_rejected(next,"observation",result);
        uint16_t group = 0;
        result = recvx_sound_driver_group_value(&next.groups, next.port, &group);
        if (result) return worker_rejected(next,"group",result);
        for (unsigned id = 0; id < 48; ++id) {
            observation.groups_bound |= uint64_t{1} << id;
            observation.group[id] = group;
        }
        result = recvx_sound_voice_owner_tick(&next.owner, &observation, nullptr,
            SampledOwnerBackend::write_tick, &next.backend);
        if (result) return worker_rejected(next,"voice-tick",result);
        if (value != 256 && !next.selected && !next.stopped && !next.scheduler.ended) {
            result = recvx_sound_midi_volume_set(&next.volume, 255, value, 1,
                volume_controls, &next);
            if (result) return worker_rejected(next,"volume",result);
        }
        ++next.workers;
        *s = std::move(next);
        trace_key_on(*s);
        s->trace_key_on = 0;
        return RECVX_SOUND_SEQUENCE_OK;
    } catch (const std::bad_alloc &) { return RECVX_SOUND_SEQUENCE_REQUIRED; }
}
extern "C" int recvx_midi_host_worker(RecvxMidiHostSession *s, uint32_t budget)
{
    return recvx_midi_host_worker_volume(s, budget, 256);
}
extern "C" int recvx_midi_host_worker_controls(RecvxMidiHostSession *s, uint32_t budget,
    unsigned value, unsigned pitch)
{
    return recvx_midi_host_worker_controls_pan(s, budget, value, pitch, 128);
}
extern "C" int recvx_midi_host_worker_volume(RecvxMidiHostSession *s, uint32_t budget, unsigned value)
{
    return recvx_midi_host_worker_controls(s, budget, value, 16384);
}
static int copy_buses(void *context, const SampledBuses *sampled, unsigned frames)
{
    auto *block = static_cast<RecvxMidiHostBuses *>(context);
    for (unsigned i = 0; i < frames; ++i) {
        for (unsigned core = 0; core < 2; ++core) {
            const auto &buses = sampled[i].cores[core];
            block[i].dry_left[core] = buses.dry.left;
            block[i].dry_right[core] = buses.dry.right;
            block[i].wet_left[core] = buses.effect_send.left;
            block[i].wet_right[core] = buses.effect_send.right;
        }
    }
    return RECVX_SOUND_SEQUENCE_OK;
}

extern "C" int recvx_midi_host_render(RecvxMidiHostSession *s, unsigned frames,
    RecvxMidiHostBuses *output, unsigned capacity)
{
    if (!s || !output || !frames || capacity < frames) return RECVX_SOUND_SEQUENCE_INVALID;
    if (!s->started) return RECVX_SOUND_SEQUENCE_REQUIRED;
    if (frames > 200) return RECVX_SOUND_SEQUENCE_BUDGET;
    if (s->workers > UINT64_MAX/200 || s->backend.sample() > s->workers*200)
        return RECVX_SOUND_SEQUENCE_INVALID;
    if (frames > s->workers*200-s->backend.sample()) return RECVX_SOUND_SEQUENCE_REQUIRED;
    return s->backend.render_submit(frames, copy_buses, output);
}
extern "C" int recvx_midi_host_render_submit(RecvxMidiHostSession *s, unsigned frames,
    RecvxMidiHostSink sink, void *context)
{
    if (!s || !frames) return RECVX_SOUND_SEQUENCE_INVALID;
    if (!sink) return RECVX_SOUND_SEQUENCE_REQUIRED;
    if (frames > 200) return RECVX_SOUND_SEQUENCE_BUDGET;
    if (!s->started) return RECVX_SOUND_SEQUENCE_REQUIRED;
    if (s->workers > UINT64_MAX/200 || s->backend.sample() > s->workers*200)
        return RECVX_SOUND_SEQUENCE_INVALID;
    if (frames > s->workers*200-s->backend.sample()) return RECVX_SOUND_SEQUENCE_REQUIRED;
    // The backend already stages all physical voices. Let the device decide
    // publication inside that transaction, without copying the whole backend.
    struct Submission { RecvxMidiHostSink sink; void *context; } submission{sink, context};
    const auto submit = [](void *opaque, const SampledBuses *sampled, unsigned count) -> int {
        const auto &target = *static_cast<const Submission *>(opaque);
        std::array<RecvxMidiHostBuses,200> block{};
        copy_buses(block.data(), sampled, count);
        const int result = target.sink(target.context, block.data(), count);
        return result && result != RECVX_SOUND_SEQUENCE_INVALID ? RECVX_SOUND_SEQUENCE_REQUIRED : result;
    };
    try {
        return s->backend.render_submit(frames, submit, &submission);
    } catch (const std::bad_alloc &) { return RECVX_SOUND_SEQUENCE_REQUIRED; }
}

extern "C" int recvx_midi_host_snapshot(const RecvxMidiHostSession *s, RecvxMidiHostSnapshot *output)
{
    if (!s || !output) return RECVX_SOUND_SEQUENCE_INVALID;
    RecvxMidiHostSnapshot next{};
    next.sample = s->backend.sample(); next.workers = s->workers;
    next.offset = s->scheduler.cursor.offset; next.tick = s->scheduler.source_tick;
    next.events = s->scheduler.dispatched;
    next.residual = s->scheduler.residual;
    next.pending = s->owner.pending[0].count+s->owner.pending[1].count;
    next.active = s->owner.active[0].count+s->owner.active[1].count;
    next.releasing = s->owner.release_order.count;
    next.owned_bytes = static_cast<uint32_t>(s->pack->size() +
        (s->split_bank1 ? s->program->size() : 0));
    next.sequence_bytes = s->view.sequence_size;
    next.program_bytes = s->split_bank1 ? s->program_size : s->view.program_size;
    next.program_generation = s->program_generation;
    next.split_bank1 = s->split_bank1;
    next.started = s->started; next.ended = s->scheduler.ended; next.selected = s->selected;
    next.stopped = s->stopped; next.master = s->volume.master;
    next.channel_volume = s->channels[0].volume;
    for (unsigned id = 0; id < 48; ++id) if (s->owner.slots[id].state == 2) {
        next.gain = s->owner.slots[id].initialized_note.controls.gain;
        next.pitch = s->backend.voice(id)->registers.pitch;
        break;
    }
    *output = next;
    return RECVX_SOUND_SEQUENCE_OK;
}
