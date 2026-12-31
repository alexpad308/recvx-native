#include "versions/ps2/runtime/system_sound.h"
#include "versions/ps2/runtime/title_state.h"
#include "versions/ps2/runtime/title_media.h"
extern "C" {
#include "versions/ps2/runtime/game_sound_host.h"
}
#include "versions/ps2/audio/system_voice.h"
#include "platform/pc/modern/audio/xaudio_voice.h"
#include "versions/ps2/runtime/se_sound_host.h"
#include "versions/ps2/audio/shot_bank.h"
#include "platform/pc/modern/audio/stereo_pcm_output.h"
#include "versions/ps2/audio/midi_pcm_adapter.h"
#include "versions/ps2/content/sound_sequence.h"
#include "versions/ps2/content/sound_program.h"
#include "versions/ps2/content/sound_bank.h"
#include "platform/pc/common/audio/period_service.h"
#include <array>
#include <cstring>
#include <cstdio>
#include <memory>
#include <cmath>
#include <list>
#include <algorithm>
#include <cstdlib>
#include <chrono>
#include <condition_variable>
#include <atomic>
#include <mutex>

static_assert(sizeof(SND_REQ) == 24 && offsetof(SND_REQ, BankNo) == 16 &&
                  offsetof(SND_REQ, FxLevel) == 22,
              "Sound request ABI drift");
SND_REQ RequestInfo{};
int SystemSeSlotSwitch = 0;
EnemySlot EnemySlotInfo[6]{};
SDS_INFO SeInfo[20]{};
short DefEne[6] = {0, 1, 2, 3, 4, 5};
static_assert(sizeof(EnemySlot) == 12 && offsetof(EnemySlot, Flag) == 4 &&
                  offsetof(EnemySlot, EnemyNo) == 10 && sizeof(SDS_INFO) == 48,
              "Pointer-free source SE state layout drift");
static std::array<std::vector<int16_t>, 11> menu_pcm;
static std::vector<int16_t> gameplay_pcm;
static std::shared_ptr<const recvx::ShotBank> arms_bank;
static std::shared_ptr<const recvx::ShotBank> room_shot_bank;
static std::shared_ptr<const recvx::ShotBank> enemy_shot_bank;
static std::shared_ptr<const recvx::ShotBank> player_voice_bank;

namespace {
// Derived PCM only: exact bank identity and every variable synthesis control
// form the key. Bound memory across room/weapon changes; no live voice owns a
// cache pointer because PcmVoice copies accepted PCM into its own buffer.
struct ShotPcmEntry {
    std::shared_ptr<const recvx::ShotBank> source;
    unsigned bank, program;
    uint8_t pan;
    uint16_t pitch;
    uint32_t cadence;
    std::vector<int16_t> pcm;
    size_t nonzero;
    unsigned peak;
    std::unique_ptr<recvx::SampledOutput> stream_after_lead;
    bool stream_exhausted = false;
    unsigned channel_peak[2]{};
};
std::list<ShotPcmEntry> shot_pcm_cache;
size_t shot_pcm_bytes;
uint64_t shot_pcm_hits,shot_pcm_misses,shot_pcm_verified;
constexpr size_t shot_pcm_limit=16u*1024u*1024u;

void cache_shot_pcm(ShotPcmEntry &&entry)
{
    const size_t bytes = entry.pcm.capacity() * sizeof(int16_t);
    while (!shot_pcm_cache.empty() &&
           (shot_pcm_bytes + bytes > shot_pcm_limit || shot_pcm_cache.size() >= 128u)) {
        shot_pcm_bytes -= shot_pcm_cache.back().pcm.capacity() * sizeof(int16_t);
        shot_pcm_cache.pop_back();
    }
    shot_pcm_cache.push_front(std::move(entry));
    shot_pcm_bytes += bytes;
    ++shot_pcm_misses;
}

void retire_shot_pcm(unsigned bank)
{
    for(auto entry=shot_pcm_cache.begin();entry!=shot_pcm_cache.end();) {
        if(!bank || entry->bank==bank) {
            shot_pcm_bytes-=entry->pcm.capacity()*sizeof(int16_t);
            entry=shot_pcm_cache.erase(entry);
        } else ++entry;
    }
}
}

namespace {
struct RoomMidiOutput {
    uint64_t generation = 0;
    recvx::StereoPcmOutput sink;
    recvx::MidiPcmAdapter pcm{recvx::stereo_pcm_output_callback, &sink};
    recvx::Spu2ReverbState dsp;
    recvx::MidiEffectBusDelivery delivery;
    uint64_t periods = 0;
    std::array<bool,10> prepared{};
    RecvxMidiEffectBusOpaque bus{};
    std::array<RecvxMidiHostDriver *,10> drivers{};
    recvx::AudioPeriodService service;
    std::condition_variable_any command_progress;
    unsigned detach_waiters = 0;
    // Game and service exchange a single immutable prefix under this short
    // lock. The service lock still protects DSP, lifecycle and PCM retries.
    // When both locks are needed the service lock always comes first.
    std::mutex commands;
    std::condition_variable received;
    std::array<RecvxMidiOutputCommand,RECVX_MIDI_BATCH_CAPACITY> batch{};
    std::array<RecvxMidiHostDriverSnapshot,RECVX_MIDI_BATCH_CAPACITY> receipts{};
    unsigned submitted = 0, finished = 0, collected = 0;
    RecvxMidiHostDriver *running = nullptr; // service only
    std::atomic<int> failure{0};
    uint64_t commands_completed = 0, period_us = 0, peak_us = 0;
    bool trace = false;
    unsigned trace_reports = 0, trace_ports = 0;
    uint64_t trace_frames = 0;
    int64_t trace_dry_peak[2]{}, trace_wet_peak[2]{}, trace_output_peak = 0;
    uint64_t trace_dry_over16[2]{}, trace_wet_over16[2]{};
    ~RoomMidiOutput() {
        // Join while sink, DSP, delivery and all borrowed drivers still live.
        service.stop_join();
        fprintf(stderr, "Event MIDI shared service retired: joined=true periods=%llu failure=%d "
            "submitted=%llu nonzero=%llu played=%llu completed_buffers=%u "
            "device_drained=unverified\n",
            (unsigned long long)periods, failure.load(),
            (unsigned long long)sink.accepted_frames(),
            (unsigned long long)sink.nonzero_frames(),
            (unsigned long long)sink.played_frames(), sink.completed_buffers());
    }
};
std::unique_ptr<RoomMidiOutput> room_midi_output;
uint64_t room_midi_generation = 0;
int room_midi_device_sink(void *context, const RecvxMidiHostBuses *input, unsigned count)
{
    auto &output = *static_cast<RoomMidiOutput *>(context);
    recvx::MidiEffectBusState bus{};
    static_assert(sizeof(bus) <= sizeof(output.bus.bytes));
    {
        std::lock_guard<std::mutex> guard(output.commands);
        std::memcpy(&bus, output.bus.bytes, sizeof(bus));
    }
    if (!output.trace || output.trace_reports >= 600)
        return output.delivery.submit(&bus,&output.dsp,input,count,
            recvx::midi_pcm_adapter_callback,&output.pcm);
    struct Forward { RoomMidiOutput &output; const RecvxMidiHostBuses *input; };
    Forward forward{output, input};
    const auto submit = [](void *opaque, const RecvxMidiHostBuses *frames, unsigned size) -> int {
        auto &forwarded = *static_cast<Forward *>(opaque);
        auto &target = forwarded.output;
        const int result = recvx::midi_pcm_adapter_callback(&target.pcm, frames, size);
        // Observe only accepted PCM. Rejected DSP/device transactions retain
        // their original statistics and never count the same interval twice.
        if (result || !target.trace || target.trace_reports >= 600) return result;
        const auto magnitude = [](int32_t value) -> int64_t {
            return value < 0 ? -int64_t{value} : int64_t{value};
        };
        for (unsigned i = 0; i < size; ++i) {
            const auto &pre = forwarded.input[i];
            for (unsigned core = 0; core < 2; ++core) {
                target.trace_dry_peak[core] = std::max(target.trace_dry_peak[core],
                    std::max(magnitude(pre.dry_left[core]), magnitude(pre.dry_right[core])));
                target.trace_wet_peak[core] = std::max(target.trace_wet_peak[core],
                    std::max(magnitude(pre.wet_left[core]), magnitude(pre.wet_right[core])));
                target.trace_dry_over16[core] += pre.dry_left[core] < -32768 ||
                    pre.dry_left[core] > 32767 || pre.dry_right[core] < -32768 || pre.dry_right[core] > 32767;
                target.trace_wet_over16[core] += pre.wet_left[core] < -32768 ||
                    pre.wet_left[core] > 32767 || pre.wet_right[core] < -32768 || pre.wet_right[core] > 32767;
            }
            target.trace_output_peak = std::max(target.trace_output_peak,
                std::max(magnitude(frames[i].dry_left[0]), magnitude(frames[i].dry_right[0])));
        }
        target.trace_frames += size;
        if (target.trace_frames >= 48000) {
            fprintf(stderr, "MIDI timbre mix: boundary=audio.midi.timbre generation=%llu ports=0x%x "
                "period=%llu frames=%llu pre_dry_peak=%lld/%lld pre_wet_peak=%lld/%lld "
                "pre_dry_over16=%llu/%llu pre_wet_over16=%llu/%llu post_peak=%lld "
                "report=%u/600 scope=accepted-pcm clipping_cause=unverified\n",
                (unsigned long long)target.generation, target.trace_ports,
                (unsigned long long)target.periods, (unsigned long long)target.trace_frames,
                (long long)target.trace_dry_peak[0], (long long)target.trace_dry_peak[1],
                (long long)target.trace_wet_peak[0], (long long)target.trace_wet_peak[1],
                (unsigned long long)target.trace_dry_over16[0], (unsigned long long)target.trace_dry_over16[1],
                (unsigned long long)target.trace_wet_over16[0], (unsigned long long)target.trace_wet_over16[1],
                (long long)target.trace_output_peak, ++target.trace_reports);
            target.trace_frames = 0; target.trace_output_peak = 0;
            for (unsigned core = 0; core < 2; ++core) {
                target.trace_dry_peak[core] = target.trace_wet_peak[core] = 0;
                target.trace_dry_over16[core] = target.trace_wet_over16[core] = 0;
            }
        }
        return result;
    };
    return output.delivery.submit(&bus,&output.dsp,input,count,submit,&forward);
}
int room_midi_period_locked(RoomMidiOutput &output, uint64_t due);
int room_midi_validate_bus(const RoomMidiOutput &output, const RecvxMidiEffectBusOpaque &bus)
{
    recvx::MidiEffectBusState state{};
    std::memcpy(&state, bus.bytes, sizeof(state));
    return recvx::midi_effect_bus_validate_reverb(&state, &output.dsp);
}
int room_midi_failure_locked(const RoomMidiOutput &output)
{
    const int failure = output.failure.load();
    return failure ? failure :
        (output.service.failed_locked() ? RECVX_SOUND_SEQUENCE_REQUIRED : RECVX_SOUND_SEQUENCE_OK);
}
// Called under the service lock. No command lock is held across a driver
// call, a PCM interval, the DSP transaction or a device submission.
int room_midi_dispatch(RoomMidiOutput &output)
{
    if (output.delivery.pending()) return RECVX_SOUND_SEQUENCE_OK;
    // The producer may collect the last receipt and immediately hand off
    // another batch. Bound even that overlap to one batch per dispatch.
    for (unsigned i=0; i<RECVX_MIDI_BATCH_CAPACITY; ++i) {
        RecvxMidiOutputCommand cmd{};
        {
            std::lock_guard<std::mutex> guard(output.commands);
            if (output.finished == output.submitted) return RECVX_SOUND_SEQUENCE_OK;
            cmd = output.batch[output.finished];
            if (!output.prepared[cmd.port] || !recvx_midi_driver_prepared(cmd.driver))
                return RECVX_SOUND_SEQUENCE_REQUIRED;
            auto &driver = output.drivers[cmd.port];
            if (driver && driver != cmd.driver) return RECVX_SOUND_SEQUENCE_INVALID;
            driver = cmd.driver;
        }
        if (!output.running) {
            const int accepted = cmd.change_length ?
                recvx_midi_driver_submit_start_change(cmd.driver,cmd.bytes,cmd.length,cmd.change,cmd.change_length) :
                recvx_midi_driver_submit(cmd.driver,cmd.bytes,cmd.length);
            if (accepted == RECVX_MIDI_DRIVER_WAITING) return RECVX_SOUND_SEQUENCE_OK;
            if (accepted) return accepted;
            output.running = cmd.driver;
        }
        // Only the first advance or a published PCM boundary may consume
        // the current command. A new wait clears the preceding worker event.
        const int result = recvx_midi_driver_advance(cmd.driver,4096);
        if (result == RECVX_MIDI_DRIVER_WAITING) return RECVX_SOUND_SEQUENCE_OK;
        if (result) return result;
        RecvxMidiHostDriverSnapshot snapshot{};
        if (recvx_midi_driver_snapshot(cmd.driver,&snapshot) || snapshot.phase)
            return RECVX_SOUND_SEQUENCE_INVALID;
        output.running = nullptr;
        {
            std::lock_guard<std::mutex> guard(output.commands);
            output.receipts[output.finished++] = snapshot;
            ++output.commands_completed;
        }
        output.received.notify_all();
        // A CHG may finish immediately. Continue in FIFO order, stopping
        // at the first real worker wait or the end of this bounded prefix.
    }
    return RECVX_SOUND_SEQUENCE_OK;
}
recvx::AudioPeriodResult room_midi_service(void *context, uint64_t due)
{
    auto &output = *static_cast<RoomMidiOutput *>(context);
    // Preserve an accepted publication boundary until the retiring owner
    // reacquires the lock. Due audio debt remains on the same service clock.
    if (output.detach_waiters && !output.delivery.pending())
        return recvx::AudioPeriodResult::waiting;
    try {
        const int result = room_midi_period_locked(output, due);
        if (!result) return recvx::AudioPeriodResult::progress;
        if (result == RECVX_MIDI_DRIVER_WAITING) return recvx::AudioPeriodResult::waiting;
        std::lock_guard<std::mutex> guard(output.commands);
        output.failure = result;
    } catch (...) {
        {
            std::lock_guard<std::mutex> guard(output.commands);
            output.failure = RECVX_SOUND_SEQUENCE_REQUIRED;
        }
        fprintf(stderr, "Event MIDI shared service failed: reason=host-exception\n");
    }
    output.received.notify_all();
    output.command_progress.notify_all();
    fprintf(stderr,"Event MIDI worker rejected: generation=%llu periods=%llu result=%d "
        "completed_prefix=retained retry=cold-session\n",(unsigned long long)output.generation,
        (unsigned long long)output.periods,output.failure.load());
    return recvx::AudioPeriodResult::failed;
}
}

uint64_t recvx_system_sound_time_us(void)
{
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}

int recvx_system_midi_trace_enabled(void)
{
#ifdef RECVX_DISTRIBUTION
    return 0;
#else
    static const bool enabled = [] {
        char *value = nullptr;
        size_t length = 0;
        const int result = _dupenv_s(&value, &length, "RECVX_MIDI_TRACE");
        const bool requested = !result && value && value[0] == '1' && !value[1];
        std::free(value);
        return requested;
    }();
    return enabled ? 1 : 0;
#endif
}

int recvx_system_midi_output_prepare(unsigned port, const RecvxMidiEffectBusOpaque *bus)
{
    if (port >= 10 || !bus) return RECVX_SOUND_SEQUENCE_INVALID;
    if (room_midi_output) {
        // A byte-identical accepted profile needs no live DSP inspection.
        {
            std::lock_guard<std::mutex> guard(room_midi_output->commands);
            if (room_midi_output->prepared[port] &&
                !std::memcmp(bus,&room_midi_output->bus,sizeof(*bus)))
                return room_midi_output->failure.load();
        }
        auto lock = room_midi_output->service.acquire();
        const int failure = room_midi_failure_locked(*room_midi_output);
        if (failure) return failure;
        const int validated = room_midi_validate_bus(*room_midi_output, *bus);
        if (validated) return validated;
        std::lock_guard<std::mutex> guard(room_midi_output->commands);
        room_midi_output->bus = *bus;
        room_midi_output->prepared[port] = true;
        return RECVX_SOUND_SEQUENCE_OK;
    }
    try {
        auto next = std::make_unique<RoomMidiOutput>();
        next->trace = recvx_system_midi_trace_enabled() != 0;
        std::string error;
        const int initialized = recvx::spu2_reverb_init_us_v263(&next->dsp);
        if (initialized) return initialized;
        const int validated = room_midi_validate_bus(*next, *bus);
        if (validated) return validated;
        // The shared SPU2 bus has already applied voice, sequence and core
        // master gains. Preserve that output scale at the device boundary.
        // The former extra quarter gain also attenuated scripted gunfire.
        if (!next->sink.open(48000, 1.0f, error)) {
            fprintf(stderr, "Event MIDI device prepare failed: port=%u reason=%s\n", port, error.c_str());
            return RECVX_SOUND_SEQUENCE_REQUIRED;
        }
        next->bus = *bus;
        next->prepared[port] = true;
        next->generation = room_midi_generation + 1;
        if (!next->service.start(240, room_midi_service, next.get()))
            return RECVX_SOUND_SEQUENCE_REQUIRED;
        room_midi_generation = next->generation;
        room_midi_output = std::move(next);
        fprintf(stderr, "Event MIDI shared device owner: first_port=%u rate=48000 period=200 "
            "clock=host-steady service=independent-thread dsp_history=synthetic-zero mixer=shared-buses "
            "initial-bus=validated empty-intervals=continuous device_gain=1.0 parity=unverified\n", port);
        return RECVX_SOUND_SEQUENCE_OK;
    } catch (const std::exception &) { return RECVX_SOUND_SEQUENCE_REQUIRED; }
}

namespace {
int room_midi_period_locked(RoomMidiOutput &output, uint64_t due)
{
    const int failure = room_midi_failure_locked(output);
    if (failure) return failure;
    // A notification can start a command between due periods, but cannot
    // advance a wait. Rejected groups retry unchanged before any new command.
    if (!output.running) {
        const int dispatched = room_midi_dispatch(output);
        if (dispatched) return dispatched;
    }
    if (output.periods >= due) return RECVX_MIDI_DRIVER_WAITING;
    const auto begin = std::chrono::steady_clock::now();
    std::array<RecvxMidiHostDriver *,10> drivers{};
    unsigned count=0, mask=0;
    for (unsigned port=0;port<10;++port)
        if (output.drivers[port]) { drivers[count++]=output.drivers[port]; mask |= 1u<<port; }
    output.trace_ports = mask;
    output.pcm.reset_result();
    // Device time and residual reverb outlive the last MIDI borrower. Render
    // each empty interval through the same accepting DSP/sink transaction;
    // otherwise the next borrower is wrongly rendered into this idle time.
    const std::array<RecvxMidiHostBuses,200> silence{};
    const int result = count ?
        recvx_midi_driver_group_period(drivers.data(),count,4096,room_midi_device_sink,&output) :
        room_midi_device_sink(&output,silence.data(),200);
    if (result) {
        if (result == RECVX_SOUND_SEQUENCE_REQUIRED && output.pcm.waiting())
            return RECVX_MIDI_DRIVER_WAITING;
        fprintf(stderr, "Event MIDI shared period rejected: ports=0x%x result=%d reason=%s device=%s\n",
            mask, result, output.pcm.last_error().c_str(), output.sink.last_error().c_str());
        return result;
    }
    ++output.periods;
    // Accepted driver commands wait on source audio-worker events, not Game
    // frames. At 30 Hz a fast host can otherwise collapse several worker
    // signals into one boolean before advance(), starving the bounded event
    // FIFO. Consume each real event after its PCM interval is published.
    // A rejected sink returns above without advancing command ownership.
    for(unsigned i=0;i<count;++i) {
        if (drivers[i] == output.running) continue; // advanced once below
        const int advanced=recvx_midi_driver_advance(drivers[i],4096);
        if(advanced!=RECVX_SOUND_SEQUENCE_OK && advanced!=RECVX_MIDI_DRIVER_WAITING) {
            fprintf(stderr,"Event MIDI audio-clock command rejected: result=%d pcm_interval=published partial_writes=retained\n",advanced);
            return advanced;
        }
    }
    const int dispatched = room_midi_dispatch(output);
    if (dispatched) return dispatched;
    output.command_progress.notify_all();
    const auto elapsed = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now() - begin).count());
    output.period_us += elapsed;
    output.peak_us = std::max(output.peak_us,elapsed);
    if (output.periods <= 4 || output.periods % 240 == 0)
        fprintf(stderr, "Event MIDI shared progress: ports=0x%x periods=%llu submitted=%llu "
            "nonzero=%llu completed_buffers=%u played=%llu due=%llu parity=unverified\n",
            mask, (unsigned long long)output.periods,
            (unsigned long long)output.sink.accepted_frames(),
            (unsigned long long)output.sink.nonzero_frames(), output.sink.completed_buffers(),
            (unsigned long long)output.sink.played_frames(), (unsigned long long)due);
    if (output.periods % 240 == 0) {
        fprintf(stderr,"Event MIDI worker cadence: generation=%llu periods=%llu debt=%llu "
            "accepted_avg_us=%llu accepted_max_us=%llu commands=%llu scope=240-accepted-intervals\n",
            (unsigned long long)output.generation, (unsigned long long)output.periods,
            (unsigned long long)(due-output.periods), (unsigned long long)(output.period_us/240),
            (unsigned long long)output.peak_us, (unsigned long long)output.commands_completed);
        output.period_us = output.peak_us = output.commands_completed = 0;
    }
    return RECVX_SOUND_SEQUENCE_OK;
}
}

int recvx_system_midi_output_period(RecvxMidiHostDriver *driver, unsigned port,
    const RecvxMidiEffectBusOpaque *bus)
{
    if (!driver || !bus || port >= 10) return RECVX_SOUND_SEQUENCE_INVALID;
    if (!room_midi_output) return RECVX_SOUND_SEQUENCE_REQUIRED;
    auto &output = *room_midi_output;
    auto lock = output.service.acquire();
    if (!output.prepared[port]) return RECVX_SOUND_SEQUENCE_REQUIRED;
    if (output.drivers[port] && output.drivers[port] != driver) return RECVX_SOUND_SEQUENCE_INVALID;
    const int validated = room_midi_validate_bus(output, *bus);
    if (validated) return validated;
    if (!output.drivers[port] && output.delivery.pending()) return RECVX_MIDI_DRIVER_WAITING;
    {
        std::lock_guard<std::mutex> guard(output.commands);
        output.drivers[port] = driver;
        output.bus = *bus;
    }
    return room_midi_period_locked(output, output.service.due_locked());
}

int recvx_system_midi_output_drain(RecvxMidiHostDriver *driver, unsigned port,
    const RecvxMidiEffectBusOpaque *bus)
{
    if (!driver || !bus || port >= 10) return RECVX_SOUND_SEQUENCE_INVALID;
    if (!room_midi_output) return RECVX_SOUND_SEQUENCE_REQUIRED;
    auto &output = *room_midi_output;
    {
        std::lock_guard<std::mutex> guard(output.commands);
        if (output.prepared[port] && output.drivers[port] == driver &&
            !std::memcmp(bus,&output.bus,sizeof(*bus))) return output.failure.load();
    }
    auto lock = output.service.acquire();
    if (!output.prepared[port]) return RECVX_SOUND_SEQUENCE_REQUIRED;
    if (output.drivers[port] && output.drivers[port] != driver) return RECVX_SOUND_SEQUENCE_INVALID;
    const int validated = room_midi_validate_bus(output, *bus);
    if (validated) return validated;
    if (!output.drivers[port] && output.delivery.pending()) return RECVX_MIDI_DRIVER_WAITING;
    const int failure = room_midi_failure_locked(output);
    if (failure) return failure;
    {
        std::lock_guard<std::mutex> guard(output.commands);
        output.bus = *bus;
        output.drivers[port] = driver;
    }
    output.service.notify();
    return RECVX_SOUND_SEQUENCE_OK;
}

int recvx_system_midi_output_submit(const RecvxMidiOutputCommand *commands, unsigned count,
    const RecvxMidiEffectBusOpaque *bus)
{
    if (!commands || !bus || !count || count > RECVX_MIDI_BATCH_CAPACITY) return RECVX_SOUND_SEQUENCE_INVALID;
    if (!room_midi_output) return RECVX_SOUND_SEQUENCE_REQUIRED;
    auto &output = *room_midi_output;
    // Keep the pending PCM group intact. Only dispatch attaches a new
    // participant, immediately after the retained group has been accepted.
    auto publish_locked = [&]() -> int {
        if (output.submitted) return RECVX_SOUND_SEQUENCE_INVALID;
        const int failure = output.failure.load();
        if (failure) return failure;
        for (unsigned i=0; i<count; ++i) {
            const auto &cmd = commands[i];
            if (!cmd.driver || cmd.port >= 10 || cmd.port != cmd.bytes[1])
                return RECVX_SOUND_SEQUENCE_INVALID;
            const bool start = cmd.bytes[0] == 0x20 && cmd.length == 5 && cmd.change_length == 8 &&
                cmd.change[0] == 0x27 && cmd.change[1] == cmd.port;
            const bool single = !cmd.change_length && ((cmd.bytes[0] == 0x21 && cmd.length == 2) ||
                (cmd.bytes[0] == 0x27 && cmd.length == 8));
            if (!start && !single) return RECVX_SOUND_SEQUENCE_INVALID;
            // Check route ownership when each command reaches the driver.
            // A conflict on a later port cannot cancel an earlier command.
        }
        const auto &first = commands[0];
        if (!output.prepared[first.port]) return RECVX_SOUND_SEQUENCE_REQUIRED;
        if (output.drivers[first.port] && output.drivers[first.port] != first.driver)
            return RECVX_SOUND_SEQUENCE_INVALID;
        output.bus = *bus;
        std::copy_n(commands,count,output.batch.begin());
        output.submitted = count;
        return RECVX_SOUND_SEQUENCE_OK;
    };
    // Identical profiles were validated at prepare, including the first
    // command when the output has no attached drivers yet.
    bool changed;
    {
        std::lock_guard<std::mutex> guard(output.commands);
        changed = std::memcmp(bus,&output.bus,sizeof(*bus)) != 0;
        if (!changed) {
            const int result = publish_locked();
            if (result) return result;
        }
    }
    if (changed) {
        auto lock = output.service.acquire();
        const int failure = room_midi_failure_locked(output);
        if (failure) return failure;
        const int validated = room_midi_validate_bus(output,*bus);
        if (validated) return validated;
        std::lock_guard<std::mutex> guard(output.commands);
        const int result = publish_locked();
        if (result) return result;
    }
    output.service.notify();
    return RECVX_SOUND_SEQUENCE_OK;
}

int recvx_system_midi_output_collect(RecvxMidiHostDriverSnapshot *snapshots,
    unsigned capacity, unsigned *count, unsigned wait_us)
{
    if (!snapshots || !capacity || !count) return RECVX_SOUND_SEQUENCE_INVALID;
    *count = 0;
    if (!room_midi_output) return RECVX_SOUND_SEQUENCE_REQUIRED;
    auto &output = *room_midi_output;
    std::unique_lock<std::mutex> guard(output.commands);
    if (!output.submitted || capacity != output.submitted - output.collected)
        return RECVX_SOUND_SEQUENCE_INVALID;
    if (wait_us) output.received.wait_for(guard,std::chrono::microseconds(wait_us),[&output] {
        return output.finished == output.submitted || output.failure.load() != 0;
    });
    *count = output.finished - output.collected;
    std::copy_n(output.receipts.data()+output.collected,*count,snapshots);
    output.collected = output.finished;
    if (output.collected == output.submitted)
        output.collected = output.finished = output.submitted = 0;
    const int failure = output.failure.load();
    if (failure) return failure;
    return output.submitted ? RECVX_MIDI_DRIVER_WAITING : RECVX_SOUND_SEQUENCE_OK;
}

int recvx_system_midi_output_detach_batch(const RecvxMidiOutputBorrow *borrows,
    unsigned count)
{
    if (!borrows || !count || count > 10) return RECVX_SOUND_SEQUENCE_INVALID;
    if (!room_midi_output) return RECVX_SOUND_SEQUENCE_REQUIRED;
    auto &output = *room_midi_output;
    auto lock = output.service.acquire();
    {
        std::lock_guard<std::mutex> guard(output.commands);
        for (unsigned i=0; i<count; ++i)
            for (unsigned j=output.collected; j<output.submitted; ++j)
                if (borrows[i].driver == output.batch[j].driver) return RECVX_MIDI_DRIVER_WAITING;
    }
    /* A rejected group PCM block belongs to every attached participant until
     * the identical batch is retried. Removing one participant would change
     * the group transaction, so retain all borrows until it is accepted. */
    if (output.delivery.pending()) {
        // A 30 Hz retirement poll can repeatedly land after the worker fills
        // the device queue again. Yield the service lock across one device
        // period and observe its real publication instead of waiting another
        // game frame. The worker retries the exact retained group/DSP block;
        // this caller never renders ahead, discards PCM or detaches early.
        ++output.detach_waiters;
        output.service.notify();
        output.command_progress.wait_for(lock, std::chrono::milliseconds(6), [&]() {
            return room_midi_failure_locked(output) || !output.delivery.pending();
        });
        --output.detach_waiters;
        output.service.notify();
        const int failure = room_midi_failure_locked(output);
        if (failure) return failure;
        if (output.delivery.pending()) return RECVX_MIDI_DRIVER_WAITING;
    }
    std::array<bool, 10> ports{};
    std::array<RecvxMidiHostDriver *, 10> drivers{};
    for (unsigned i = 0; i < count; ++i) {
        const auto &borrow = borrows[i];
        if (!borrow.driver || borrow.port >= 10 || ports[borrow.port])
            return RECVX_SOUND_SEQUENCE_INVALID;
        ports[borrow.port] = true;
        drivers[i] = borrow.driver;
        for (unsigned j = 0; j < i; ++j)
            if (drivers[j] == borrow.driver) return RECVX_SOUND_SEQUENCE_INVALID;
        if (!output.prepared[borrow.port] || output.drivers[borrow.port] != borrow.driver)
            return RECVX_SOUND_SEQUENCE_INVALID;
        RecvxMidiHostDriverSnapshot state{};
        if (recvx_midi_driver_snapshot(borrow.driver, &state) != RECVX_SOUND_SEQUENCE_OK)
            return RECVX_SOUND_SEQUENCE_INVALID;
        if (!state.prepared || state.phase != 0 || state.session.pending ||
            state.session.active || state.session.releasing ||
            (!state.session.stopped && !state.session.ended && !state.session.selected))
            return RECVX_MIDI_DRIVER_WAITING;
    }
    {
        std::lock_guard<std::mutex> guard(output.commands);
        for (unsigned i = 0; i < count; ++i) {
            output.drivers[borrows[i].port] = nullptr;
            output.prepared[borrows[i].port] = false;
        }
    }
    output.service.notify();
    fprintf(stderr, "Event MIDI ports detached: count=%u borrow=released "
        "session_idle=true device_drained=unverified remaining_ports=live\n", count);
    return RECVX_SOUND_SEQUENCE_OK;
}

int recvx_system_midi_output_refresh(const RecvxMidiOutputBorrow *borrows,
    unsigned count, const RecvxMidiEffectBusOpaque *bus, unsigned *borrowed_mask)
{
    if ((!borrows && count) || count > 10 || !bus || !borrowed_mask)
        return RECVX_SOUND_SEQUENCE_INVALID;
    unsigned seen=0;
    for(unsigned i=0;i<count;++i) {
        if(!borrows[i].driver || borrows[i].port>=10 || (seen&(1u<<borrows[i].port)))
            return RECVX_SOUND_SEQUENCE_INVALID;
        seen|=1u<<borrows[i].port;
        for(unsigned j=0;j<i;++j)if(borrows[i].driver==borrows[j].driver)
            return RECVX_SOUND_SEQUENCE_INVALID;
    }
    if(!room_midi_output) { *borrowed_mask=0; return RECVX_SOUND_SEQUENCE_OK; }
    auto &output=*room_midi_output;
    // Most ticks reuse exactly the same accepted controls. Never read DSP
    // state under the command lock. A changed profile takes the slow path.
    auto refresh_locked = [&](bool validated) -> int {
        const int failure=output.failure.load();
        if (failure) return failure;
        if (!validated && std::memcmp(&output.bus,bus,sizeof(*bus))) return RECVX_MIDI_DRIVER_WAITING;
        unsigned mask=0;
        for (unsigned i=0;i<count;++i) {
            const auto &borrow=borrows[i];
            if (!output.drivers[borrow.port]) continue;
            if (output.drivers[borrow.port]!=borrow.driver || !output.prepared[borrow.port])
                return RECVX_SOUND_SEQUENCE_INVALID;
            mask|=1u<<borrow.port;
        }
        if (mask && validated) output.bus=*bus;
        *borrowed_mask=mask;
        return RECVX_SOUND_SEQUENCE_OK;
    };
    {
        std::lock_guard<std::mutex> guard(output.commands);
        const int result=refresh_locked(false);
        if (result!=RECVX_MIDI_DRIVER_WAITING) return result;
    }
    auto lock=output.service.acquire();
    const int failure=room_midi_failure_locked(output);
    if (failure) return failure;
    const int validated=room_midi_validate_bus(output,*bus);
    if (validated) return validated;
    std::lock_guard<std::mutex> guard(output.commands);
    return refresh_locked(true);
}

int recvx_system_midi_output_detach(RecvxMidiHostDriver *driver, unsigned port)
{
    const RecvxMidiOutputBorrow borrow = {driver, port};
    return recvx_system_midi_output_detach_batch(&borrow, 1);
}

int recvx_system_midi_output_borrowed(RecvxMidiHostDriver *driver, unsigned port)
{
    if (!driver || port >= 10) return -2;
    if (!room_midi_output) return 0;
    auto &output = *room_midi_output;
    std::lock_guard<std::mutex> guard(output.commands);
    if (output.failure.load()) return -1;
    if (!output.drivers[port]) return 0;
    return output.drivers[port] == driver ? 1 : -2;
}

int recvx_system_midi_output_snapshot(RecvxMidiOutputSnapshot *snapshot)
{
    if (!snapshot) return -2;
    RecvxMidiOutputSnapshot next{};
    if (room_midi_output) {
        auto &output = *room_midi_output;
        auto lock = output.service.acquire();
        next.generation = output.generation;
        next.periods = output.periods;
        next.due_periods = output.service.due_locked();
        next.accepted_frames = output.sink.accepted_frames();
        next.nonzero_frames = output.sink.nonzero_frames();
        next.failure = room_midi_failure_locked(output);
        for (unsigned port = 0; port < 10; ++port) {
            if (output.drivers[port]) next.borrowed_mask |= 1u << port;
            if (output.prepared[port]) next.prepared_mask |= 1u << port;
        }
    }
    *snapshot = next;
    return 0;
}

void recvx_system_midi_output_reset(void)
{
    room_midi_output.reset();
}

struct RecvxShotBankStage {
    unsigned bank;
    std::shared_ptr<const recvx::ShotBank> resource;
};
int recvx_system_sound_stage_shot(unsigned bank, const unsigned char *data, size_t size,
    RecvxShotBankStage **output)
{
    RecvxSePortSnapshot snapshot{};
    if (!output || *output) return -2;
    if (bank < 1 || bank > 4 || recvx_system_sound_snapshot(&snapshot)) return -1;
    try {
        auto staged = std::make_unique<RecvxShotBankStage>();
        staged->bank = bank;
        const int result = recvx::ShotBank::create(data, size, staged->resource);
        if (result) return result == RECVX_SOUND_PROGRAM_INVALID ? -2 : -1;
        *output = staged.release();
    } catch (const std::bad_alloc &) { return -1; }
    return 0;
}
void recvx_system_sound_commit_shot(RecvxShotBankStage *stage)
{
    if (!stage) return;
    retire_shot_pcm(stage->bank);
    auto &target = stage->bank == 1u ? arms_bank :
        (stage->bank == 2u ? room_shot_bank :
         (stage->bank == 3u ? enemy_shot_bank : player_voice_bank));
    target = std::move(stage->resource);
    fprintf(stderr, "Native SHOT_BANK installed: bank=%u bytes=%zu slots=%u populated=%u "
        "owner=native-se playback=unrequested\n", stage->bank, target->owned_bytes(), target->slots(), target->populated());
    for(unsigned i=0;i<target->slots();++i)if(target->program(i))fprintf(stderr,"Native SHOT_BANK program present: bank=%u program=%u\n",stage->bank,i);
    delete stage;
}
void recvx_system_sound_discard_shot(RecvxShotBankStage *stage) { delete stage; }
int recvx_system_sound_install_shot(unsigned bank, const unsigned char *data, size_t size)
{
    RecvxShotBankStage *stage = nullptr;
    const int result = recvx_system_sound_stage_shot(bank, data, size, &stage);
    if (result) return result;
    recvx_system_sound_commit_shot(stage);
    return 0;
}

static std::array<size_t, 20> submitted_frames{};
static std::array<std::unique_ptr<recvx::PcmVoice>, 20> voices;
static std::array<bool, 20> registered{};
static std::array<unsigned long long, 20> stop_deliveries{};
static std::array<bool, 20> bounded_shot{};
struct ShotSpatialOwner {
    std::shared_ptr<const recvx::ShotBank> source;
    unsigned program = 0;
    recvx::SampledRegisters center{};
    uint16_t pitch = 0;
};
static std::array<ShotSpatialOwner, 20> shot_spatial;
static bool shot_pan_registers(const ShotSpatialOwner &owner, uint8_t pan,
    recvx::SampledRegisters &output)
{
    const uint16_t group = 256;
    const uint32_t cadence = recvx_sound_synth_step(4167);
    return owner.source && owner.center.left && owner.center.right &&
        !owner.source->project_controls(owner.program, pan, 127, owner.pitch,
            &group, &cadence, output);
}
// Render bounded SHOT at full channel volume and apply source attenuation at
// the device. Room fade-in may raise the level above the original request;
// baking that request into16-bit PCM loses both headroom and silent samples.
static bool ready;
// Both managers may retain a source/device prefix before any later refusal.
// This one receipt follows the cold SE session across room/Stop/game reopen.
static RecvxSoundControlFailure sound_control_failure{};
static uint64_t se_port_generation;

int recvx_system_sound_control_status(void)
{
    return sound_control_failure.result;
}

int recvx_system_sound_control_reject(const RecvxSoundControlFailure *failure)
{
    if (sound_control_failure.result) return sound_control_failure.result;
    if (!failure || failure->result >= 0) return -2;
    sound_control_failure = *failure;
    sound_control_failure.result = failure->result == -2 ? -2 : -1;
    sound_control_failure.se_port_generation = se_port_generation;
    sound_control_failure.source_sha256[64] = 0;
    sound_control_failure.adapted_sha256[64] = 0;
    fprintf(stderr, "Continuous sound source rejected: boundary=SOUND-CONTINUOUS-SOURCE-OWNER-01 "
        "phase=%u lane=%u slot=%u service=%u result=%d tick=%llu source_session=%llu room_generation=%llu "
        "bank_generation=%llu se_generation=%llu room_key=%u route=%u archive=%u key=%u "
        "pending=%u queue_head=%u queue_count=%u delivery_stage=%u delivery_port=%u "
        "driver=%p disc=%p source_sha256=%s adapted_sha256=%s source_prefix=retained "
        "replay=refused retirement=joint-midi-se-cold-close\n",
        sound_control_failure.phase, sound_control_failure.lane, sound_control_failure.slot,
        sound_control_failure.service, sound_control_failure.result,
        static_cast<unsigned long long>(sound_control_failure.vsync_tick),
        static_cast<unsigned long long>(sound_control_failure.source_session),
        static_cast<unsigned long long>(sound_control_failure.room_generation),
        static_cast<unsigned long long>(sound_control_failure.bank_generation),
        static_cast<unsigned long long>(sound_control_failure.se_port_generation),
        sound_control_failure.room_key, sound_control_failure.route,
        sound_control_failure.archive, sound_control_failure.key,
        sound_control_failure.pending_count, sound_control_failure.queue_head,
        sound_control_failure.queue_count, sound_control_failure.delivery_stage,
        sound_control_failure.delivery_port,
        reinterpret_cast<void *>(sound_control_failure.driver_identity),
        reinterpret_cast<void *>(sound_control_failure.disc_identity),
        sound_control_failure.source_sha256, sound_control_failure.adapted_sha256);
    return sound_control_failure.result;
}

int recvx_system_sound_control_snapshot(RecvxSoundControlFailure *failure)
{
    if (!failure) return -2;
    *failure = sound_control_failure;
    return 0;
}

void recvx_system_sound_control_retire(void)
{
    // Each close reaches here only after its device borrowers are joined.
    // Either still-open owner keeps the refused shared source prefix alive.
    if (!ready && !recvx_game_sound_is_open()) sound_control_failure = {};
}
/* Semantic sdShotOpenPort/SND_WORK controls, distinct from game-side SeInfo.
 * Every native/source SHOT producer publishes into this one port owner. */
static std::array<RecvxShotControls, 20> source_shot_controls{};
char SdcSeDefaultVolume = 0; // InitSoundProgram/SetSeDefaultVolume(0).
static int system_sound_play_shot_batch(const RecvxShotSubmission *requests,
    unsigned count, bool source_request);
int recvx_system_sound_prepare_fade_out(unsigned mask)
{
    if (!ready || (mask & ~0xfffffu)) return -2;
    for (unsigned slot = 0; slot < voices.size(); ++slot) if (mask & (1u << slot)) {
        const auto &info = SeInfo[slot];
        if (!registered[slot] || info.Flag != 1 || !std::isfinite(info.Volume) ||
            info.Volume < -128 || info.Volume > 127) return -2;
        if (voices[slot] && !voices[slot]->healthy()) return -1;
    }
    return 0;
}
void recvx_system_sound_commit_fade_out(unsigned mask, short timer)
{
    // Serialized owner call; prepare must precede every no-fail commit.
    for (unsigned slot = 0; slot < voices.size(); ++slot)
        if (mask & (1u << slot)) RequestSeFadeFunction(static_cast<int>(slot), 2, timer);
}
static float shot_gain(unsigned volume)
{
    // MODHSYN channel control7 expands0..127 into0..128 before gain.
    return static_cast<float>(volume * 128u / 127u) / 128.0f;
}
int recvx_system_sound_tick_fades(void)
{
    if (const int failure = recvx_system_sound_control_status()) return failure;
    if (!ready) {
        for (const auto &info : SeInfo) if (info.FadeFunc) return -2;
        return 0;
    }
    unsigned slot = 0;
    const int result = recvx_source_se_fade_tick(&slot);
    if (result < 0) {
        RecvxSoundControlFailure failure{};
        failure.result = result;
        failure.phase = 1u; // Fade manager, isolated SE compatibility entry.
        failure.lane = 1u;
        failure.slot = slot;
        return recvx_system_sound_control_reject(&failure);
    }
    // Source 1 means a fade is still pending, not a failed host Vsync service.
    return 0;
}
/* Repeating and long ADPCM keep their decoder/envelope alive. This owner
 * feeds the existing copied device queue from retained source state, with a
 * target of 100 ms of audio lead. */
static constexpr unsigned shot_prerender_frames = 48000u * 5u;
struct ShotStream {
    std::shared_ptr<const recvx::SampledResource> resource;
    recvx::SampledOutput output;
    uint64_t submitted=0;
    bool exhausted=false;
};
static std::array<std::unique_ptr<ShotStream>,20> shot_streams;
static int shot_stream_policy(const recvx::SampledResource &resource, uint16_t pitch,
    bool &repeat, bool &streamed)
{
    const auto &bytes=resource.bytes();
    for(size_t at=0;at<bytes.size();at+=16u) {
        const unsigned flags=bytes[at+1u];
        if(!(flags&1u)) continue;
        // The first END stops playback or loops immediately. Later padding
        // blocks (including flag 7) are beyond that authored endpoint.
        repeat=(flags&2u)!=0;
        const uint64_t samples=(at/16u+1u)*28u;
        const uint64_t frame_budget=uint64_t{shot_prerender_frames-1u}*pitch;
        streamed=repeat || samples*4096u>frame_budget;
        return 0;
    }
    return -1;
}
static int shot_stream_decode(const recvx::SampledResource &resource, unsigned frames,
    recvx::SampledOutput &next, std::vector<int16_t> &pcm, bool &exhausted)
{
    pcm.reserve(frames * 2u);
    exhausted = false;
    for(unsigned i=0;i<frames;++i) {
        recvx::SampledStereo sample;
        const int result=recvx::sampled_output_tick(resource.bytes().data(),resource.bytes().size(),next,sample);
        if(result)return -1;
        const unsigned route=resource.view().spu_attributes;
        pcm.push_back(static_cast<int16_t>(std::clamp((route&1u)?sample.left:0,-32768,32767)));
        pcm.push_back(static_cast<int16_t>(std::clamp((route&2u)?sample.right:0,-32768,32767)));
        if(next.voice.envelope.phase==recvx::EnvelopePhase::Stopped) {exhausted=true;break;}
    }
    return 0;
}

static int shot_stream_submit(ShotStream &stream, recvx::PcmVoice &voice,
    const std::vector<int16_t> &pcm, const recvx::SampledOutput &next, bool exhausted)
{
    std::string error;
    const auto accepted = voice.queue_result(pcm, error);
    if (accepted == recvx::PcmSubmitResult::waiting) return 1;
    if (accepted != recvx::PcmSubmitResult::accepted) {
        fprintf(stderr, "SHOT stream queue refused: reason=%s\n", error.c_str());
        return -1;
    }
    stream.output = next;
    stream.exhausted = exhausted;
    stream.submitted += pcm.size() / 2u;
    return 0;
}

static int shot_stream_queue(ShotStream &stream, recvx::PcmVoice &voice, unsigned frames)
{
    auto next = stream.output;
    std::vector<int16_t> pcm;
    bool exhausted = false;
    if (shot_stream_decode(*stream.resource, frames, next, pcm, exhausted)) return -1;
    return shot_stream_submit(stream, voice, pcm, next, exhausted);
}

static int tick_shot_streams(void)
{
    for(unsigned slot=0;slot<shot_streams.size();++slot) {
        auto &stream=shot_streams[slot];if(!stream)continue;
        auto &voice=voices[slot];
        if(!voice || !voice->healthy() || !registered[slot] || SeInfo[slot].Flag!=1)return -1;
        const auto played=voice->played_samples();
        if(played>stream->submitted)return -1;
        if(stream->exhausted && played==stream->submitted) {
            voice.reset();stream.reset();shot_spatial[slot]={};submitted_frames[slot]=0;continue;
        }
        while(!stream->exhausted && stream->submitted-played<4800u) {
            const int result=shot_stream_queue(*stream,*voice,800u);
            if(result<0)return result;
            if(result>0)break; // Preserve decoder on real device backpressure.
        }
        submitted_frames[slot]=static_cast<size_t>(stream->submitted);
    }
    return 0;
}
int recvx_system_sound_tick_shot(void)
{
    if (!ready || tick_shot_streams()) return -1;
    std::array<unsigned, 20> completed{};
    std::array<uint64_t, 20> played{};
    for (unsigned slot = 0; slot < voices.size(); ++slot) {
        if (!bounded_shot[slot]) continue;
        if (!registered[slot] || SeInfo[slot].Flag != 1 || !voices[slot] ||
            !voices[slot]->healthy() || !submitted_frames[slot]) {
            fprintf(stderr, "SHOT native completion rejected: slot=%u reason=owner-or-device "
                "state_unchanged=true\n", slot);
            return -1;
        }
        completed[slot] = voices[slot]->completed_buffers();
        played[slot] = voices[slot]->played_samples();
        // OnBufferEnd runs on the audio thread before GetState necessarily
        // publishes the final processing pass's SamplesPlayed. Retain the
        // voice until both observations agree; a short sample count is pending.
        if (completed[slot] && (completed[slot] != 1 || played[slot] > submitted_frames[slot])) {
            fprintf(stderr, "SHOT native completion rejected: slot=%u submitted_frames=%zu "
                "played_frames=%llu completed_buffers=%u state_unchanged=true\n",
                slot, submitted_frames[slot], static_cast<unsigned long long>(played[slot]),
                completed[slot]);
            return -1;
        }
    }
    for (unsigned slot = 0; slot < voices.size(); ++slot) {
        if (!bounded_shot[slot]) continue;
        if (!completed[slot] || played[slot] != submitted_frames[slot]) continue;
        fprintf(stderr, "SHOT native completion: slot=%u submitted_frames=%zu played_frames=%llu "
            "completed_buffers=%u retirement=device-buffer-end source_spu_retirement=unproven\n",
            slot, submitted_frames[slot],
            static_cast<unsigned long long>(played[slot]), completed[slot]);
        voices[slot].reset();
        shot_spatial[slot] = {};
        submitted_frames[slot] = 0;
        bounded_shot[slot] = false;
    }
    return 0;
}
int recvx_system_sound_slot_active(unsigned slot)
{
    if (!ready || slot >= voices.size() || !registered[slot] || SeInfo[slot].Flag != 1)
        return 0;
    if (!voices[slot]) return 0;
    if (bounded_shot[slot] && voices[slot]->completed_buffers()) return 0;
    return voices[slot]->healthy() ? 1 : 0;
}
int recvx_system_sound_prepare_shot(unsigned bank, unsigned program)
{
    if (bank < 1u || bank > 4u) return -2;
    const auto &source = bank == 1u ? arms_bank :
        (bank == 2u ? room_shot_bank : (bank == 3u ? enemy_shot_bank : player_voice_bank));
    if (!ready || !source) return -1;
    if (program >= source->slots() || !source->program(program)) {
        fprintf(stderr,"Native SHOT preflight missing: bank=%u program=%u slots=%u populated=%u\n",
            bank,program,source->slots(),source->populated());
        return -1;
    }
    fprintf(stderr, "Native SHOT preflight: bank=%u program=%u resource=bound delivery=required\n",
        bank, program);
    return 0;
}
int recvx_system_sound_shot_bank_ready(unsigned bank)
{
    if (bank < 1u || bank > 4u) return -2;
    const auto &source = bank == 1u ? arms_bank :
        (bank == 2u ? room_shot_bank :
         (bank == 3u ? enemy_shot_bank : player_voice_bank));
    return !ready || !source ? -1 : 0;
}
int recvx_system_sound_shot_bank_matches(unsigned bank, const unsigned char *data, size_t size)
{
    if (bank < 1u || bank > 4u || !data || !size) return -2;
    const auto &source = bank == 1u ? arms_bank :
        (bank == 2u ? room_shot_bank : (bank == 3u ? enemy_shot_bank : player_voice_bank));
    if (!ready || !source) return -1;
    return source->matches(data, size) ? 0 : -2;
}
static constexpr int shot_above_bank_maximum = 2;
static int shot_program_state(unsigned bank, unsigned program)
{
    if (bank < 1u || bank > 4u) return -2;
    const auto &source = bank == 1u ? arms_bank :
        (bank == 2u ? room_shot_bank : (bank == 3u ? enemy_shot_bank : player_voice_bank));
    if (!ready || !source) return -1;
    // MODHSYN 0x07a0..0x07f4 clears the program when a 7-bit program
    // change exceeds this bank's inclusive maximum. No table read follows.
    if (program >= source->slots()) return program < 128u ? shot_above_bank_maximum : -2;
    return source->authored_empty(program) ? 1 : 0;
}
int recvx_system_sound_shot_authored_empty(unsigned bank, unsigned program)
{
    const int state = shot_program_state(bank, program);
    return state == shot_above_bank_maximum ? -2 : state;
}
int recvx_system_sound_play_shot(unsigned bank, unsigned program, unsigned slot,
    uint8_t pan, uint8_t volume, uint16_t pitch)
{
    const RecvxShotSubmission request{bank,program,slot,pan,volume,pitch};
    return recvx_system_sound_play_shot_batch(&request,1);
}
int recvx_system_sound_play_shot_batch(const RecvxShotSubmission *requests,unsigned count)
{
    return system_sound_play_shot_batch(requests,count,false);
}
static int system_sound_play_shot_batch(const RecvxShotSubmission *requests,
    unsigned count,bool source_request)
{
    if(!requests || !count || count>2)return -2;
    std::array<std::unique_ptr<recvx::PcmVoice>,2> staged;
    std::array<size_t,2> frames{};
    std::array<ShotSpatialOwner,2> spatial;
    std::array<std::unique_ptr<ShotStream>,2> streams;
    for(unsigned i=0;i<count;++i) {
    const auto &request=requests[i];
    const unsigned bank=request.bank,program=request.program,slot=request.slot;
    const uint8_t pan=request.pan,volume=request.volume;const uint16_t pitch=request.pitch;
    for(unsigned j=0;j<i;++j)if(requests[j].slot==slot)return -2;
    if (bank < 1u || bank > 4u || slot >= voices.size() || pan > 127u ||
        pitch < 512u || pitch > 16383u) return -2;
    const auto &source = bank == 1u ? arms_bank :
        (bank == 2u ? room_shot_bank :
         (bank == 3u ? enemy_shot_bank : player_voice_bank));
    if (!ready || !source || program >= source->slots() || !source->program(program)) return -1;
    if (!registered[slot] || SeInfo[slot].Flag != 1) {
        fprintf(stderr, "SHOT native delivery rejected: bank=%u program=%u slot=%u "
            "registered=%u source_flag=%u state_unchanged=true reason=port-owner\n",
            bank, program, slot, registered[slot] ? 1u : 0u,
            static_cast<unsigned>(SeInfo[slot].Flag));
        return -2;
    }
    /* SdrSeReq omits signed-negative volume bytes; the consumer defaults
     * that omitted control to 127, rather than amplifying with 128..255. */
    const unsigned effective_volume = volume < 128u ? volume : 127u;
    // Bounded native delivery uses fresh channel controls and the driver's
    // initial group gain. Persistent context/group worker ownership is pending.
    const uint16_t group = 256;
    const uint32_t cadence = recvx_sound_synth_step(4167);
    recvx::SampledRegisters registers{};
    if (source->project_controls(program, 64, 127, pitch, &group, &cadence, registers)) return -1;
    spatial[i] = {source,program,registers,pitch};
    auto cached = shot_pcm_cache.begin();
    for (; cached != shot_pcm_cache.end(); ++cached)
        if (cached->source == source && cached->bank == bank && cached->program == program &&
            cached->pan == 64u && cached->pitch == pitch && cached->cadence == cadence) break;
    const bool cache_hit = cached != shot_pcm_cache.end();
    bool repeat=false, streamed=false;
    if(shot_stream_policy(*source->program(program),registers.pitch,repeat,streamed))return -1;
    if (streamed) {
        auto stream = std::make_unique<ShotStream>();
        stream->resource = source->program(program);
        // The original port restarts from key-on. A repeating automatic gun's
        // next shot can reuse the same initial PCM and exact decoder state.
        const bool cache_lead = bank == 1u && (slot == 8u || slot == 9u);
        const auto &view = stream->resource->view();
        auto voice = std::make_unique<recvx::PcmVoice>();
        std::string error;
        if (!voice->open(48000, error, 2)) return -1;
        if (cache_hit) {
            if (shot_stream_submit(*stream, *voice, cached->pcm, *cached->stream_after_lead,
                    cached->stream_exhausted)) return -1;
            shot_pcm_cache.splice(shot_pcm_cache.begin(), shot_pcm_cache, cached);
            ++shot_pcm_hits;
        } else {
            if (recvx::sampled_output_begin(stream->resource->bytes().size(), view.adsr1, view.adsr2,
                    recvx::EnvelopeModel::Pcsx2D983b2b, registers, stream->output)) return -1;
            if (cache_lead) {
                ShotPcmEntry entry{source, bank, program, 64, pitch, cadence, {}, 0, 0,
                    std::make_unique<recvx::SampledOutput>(stream->output)};
                if (shot_stream_decode(*stream->resource, 4800u, *entry.stream_after_lead,
                        entry.pcm, entry.stream_exhausted) ||
                    shot_stream_submit(*stream, *voice, entry.pcm, *entry.stream_after_lead,
                        entry.stream_exhausted)) return -1;
                cache_shot_pcm(std::move(entry));
            } else if (shot_stream_queue(*stream, *voice, 4800u)) return -1;
        }
        recvx::SampledRegisters positioned{};
        if(!shot_pan_registers(spatial[i],pan,positioned) ||
           !voice->set_stereo_gain(static_cast<float>(positioned.left)/registers.left,
                static_cast<float>(positioned.right)/registers.right,error))return -1;
        frames[i]=static_cast<size_t>(stream->submitted);staged[i]=std::move(voice);streams[i]=std::move(stream);
        fprintf(stderr, "SHOT stream prepared: bank=%u program=%u slot=%u authored_repeat=%s "
            "lead_frames=%zu lead_cache=%s decoder=retained envelope=source stop=original-port\n",
            bank, program, slot, repeat ? "true" : "false", frames[i],
            cache_hit ? "hit" : cache_lead ? "miss" : "off");
        continue;
    }
    if (!cache_hit) {
        ShotPcmEntry entry{source, bank, program, 64, pitch, cadence, {}, 0, 0, nullptr};
        const int render=source->render_program(program,registers,shot_prerender_frames,entry.pcm);
        if(render || entry.pcm.empty())return render?-1:-2;
        for(size_t frame=0;frame+1<entry.pcm.size();frame+=2) {
            if(entry.pcm[frame] || entry.pcm[frame+1])++entry.nonzero;
            for(unsigned channel=0;channel<2;++channel) {
                const int sample=entry.pcm[frame+channel];
                const unsigned magnitude=static_cast<unsigned>(sample<0?-sample:sample);
                entry.channel_peak[channel]=(std::max)(entry.channel_peak[channel],magnitude);
            }
        }
        entry.peak=(std::max)(entry.channel_peak[0],entry.channel_peak[1]);
        cache_shot_pcm(std::move(entry));
        cached = shot_pcm_cache.begin();
    } else {
#ifndef RECVX_DISTRIBUTION
        static const bool verify=[] {
            char *value=nullptr;size_t length=0;
            _dupenv_s(&value,&length,"RECVX_SHOT_PCM_CACHE_VERIFY");
            const bool enabled=value && !strcmp(value,"1");free(value);return enabled;
        }();
        if(verify) {
            std::vector<int16_t> reference;
            if(source->render_program(program,registers,shot_prerender_frames,reference) || reference!=cached->pcm) {
                fprintf(stderr,"SHOT PCM cache verification rejected: bank=%u program=%u pan=%u pitch=%u\n",bank,program,pan,pitch);
                return -1;
            }
            ++shot_pcm_verified;
        }
#endif
        shot_pcm_cache.splice(shot_pcm_cache.begin(),shot_pcm_cache,cached);
        cached=shot_pcm_cache.begin();++shot_pcm_hits;
    }
    const auto &pcm=cached->pcm;
    const size_t nonzero_frames=cached->nonzero;
    const unsigned peak=cached->peak;
    auto voice = std::make_unique<recvx::PcmVoice>();
    std::string error;
    if (!voice->open(48000, error, 2) || !voice->play_paused(pcm, shot_gain(effective_volume), error)) {
        fprintf(stderr, "SHOT native delivery failed: bank=%u program=%u slot=%u reason=%s\n",
            bank, program, slot, error.c_str());
        return -1;
    }
    recvx::SampledRegisters positioned{};
    if (!shot_pan_registers(spatial[i],pan,positioned) ||
        !voice->set_stereo_gain(static_cast<float>(positioned.left) / registers.left,
            static_cast<float>(positioned.right) / registers.right,error)) return -1;
    frames[i]=pcm.size()/2u;staged[i]=std::move(voice);
    fprintf(stderr, "SHOT native delivery prepared: bank=%u program=%u slot=%u "
        "request_volume=%u effective_volume=%u registers=pan:%u volume:%u/%u pitch:%u pcm_frames=%zu nonzero_frames=%zu peak=%u "
        "request_pitch=%u key=%u group=%u cadence=%u positioned_lr=%u/%u pcm_cache=%s pcm_peak_lr=%u/%u channel_owner=fresh-bounded "
        "device_submission=paused source_commit=pending lifecycle=bounded-one-shot parity=pending\n",
        bank, program, slot, volume, effective_volume, pan, registers.left, registers.right, registers.pitch,
        pcm.size() / 2u, nonzero_frames, peak, pitch, source->program(program)->view().base_note, group, cadence,
        unsigned(positioned.left), unsigned(positioned.right), cache_hit ? "hit" : "miss",
        cached->channel_peak[0], cached->channel_peak[1]);
    }
    for(unsigned i=0;i<count;++i) {
        std::string error;
        const auto &r=requests[i];const unsigned volume=r.volume<128u?r.volume:127u;
        if(!(streams[i]?staged[i]->start_queue(shot_gain(volume),error):staged[i]->resume(error))) {
            fprintf(stderr,"SHOT native batch rejected: index=%u reason=%s staged_voices=destroyed old_slots=retained\n",
                i,error.c_str());return -1;
        }
    }
    for(unsigned i=0;i<count;++i) {
        const auto &r=requests[i];
        submitted_frames[r.slot]=frames[i];voices[r.slot]=std::move(staged[i]);
        shot_streams[r.slot]=std::move(streams[i]);bounded_shot[r.slot]=!shot_streams[r.slot];
        source_shot_controls[r.slot] = {r.pan,r.volume,r.pitch};
        shot_spatial[r.slot] = spatial[i];
        /* Source SetVolumeSeEx already wrote its gameplay Volume, including
         * active fades. Native atomic callers retain their old publication. */
        if(!source_request)
            SeInfo[r.slot].Volume = static_cast<float>(static_cast<int>(r.volume) - 128);
        fprintf(stderr,"SHOT native delivery accepted: bank=%u program=%u slot=%u pcm_frames=%zu "
            "device_submission=true batch=%u lifecycle=bounded-one-shot parity=pending\n",
            r.bank,r.program,r.slot,frames[i],count);
    }
    return 0;
}
void SetFxLevelSe(unsigned int slot, char level)
{
    (void)level;
    if (slot >= 20 || !ready)
        recvx_title_required("SetFxLevelSe without initialized sound owner");
    // US sdShotSetFxLev 0x2dc180 has the same 28 bytes as sdMidiSetFxLev:
    // handle and level are unused; the initialized path has no DSP writes.
}

static int source_shot_port(unsigned slot)
{
    if(slot>=source_shot_controls.size())return -2;
    if(!ready || !registered[slot] || SeInfo[slot].Flag!=1)return -1;
    return 0;
}

int recvx_system_sound_enemy_status(unsigned slot, int *playing)
{
    if (!playing || slot >= 6u) return -2;
    const int owner = source_shot_port(slot);
    if (owner) return owner;
    // Check the device before completion: a failed voice is never a free slot.
    if (voices[slot] && !voices[slot]->healthy()) return -1;
    if (bounded_shot[slot] && (!voices[slot] || !submitted_frames[slot])) return -1;
    unsigned completed = 0;
    if (bounded_shot[slot]) {
        completed = voices[slot]->completed_buffers();
        const uint64_t played = voices[slot]->played_samples();
        /* The manager may replace a completed slot before tick_shot runs.
         * Keep that owner's existing malformed completion rejection visible. */
        if (completed && (completed != 1u || played > submitted_frames[slot])) return -1;
    }
    const int active = voices[slot] && !(bounded_shot[slot] && completed) ? 1 : 0;
    *playing = active;
    return 0;
}

int recvx_system_sound_enemy_stop(unsigned slot)
{
    if (slot >= 6u) return -2;
    const int owner = source_shot_port(slot);
    if (owner) return owner;
    StopSe(slot); // Keep the existing real port retirement and stop receipt.
    return 0;
}

int recvx_system_sound_source_pan_driver(unsigned slot,float pan,short delay)
{
    const int owner=source_shot_port(slot);if(owner)return owner;
    if(!std::isfinite(pan) || pan < -128 || pan > 127)return -2;
    if(delay!=0)return -1; // SND_WORK pan timer/server is not yet adopted.
    const int value=static_cast<int>(pan); // Original float -> signed byte.
    const auto control=static_cast<uint8_t>(value/2+64);
    if (voices[slot]) {
        recvx::SampledRegisters positioned{};
        const auto &spatial=shot_spatial[slot];
        std::string error;
        if ((!bounded_shot[slot] && !shot_streams[slot]) || !shot_pan_registers(spatial,control,positioned) ||
            !voices[slot]->set_stereo_gain(static_cast<float>(positioned.left)/spatial.center.left,
                static_cast<float>(positioned.right)/spatial.center.right,error)) return -1;
    }
    source_shot_controls[slot].pan=control;
    return 0;
}

int recvx_system_sound_source_volume_driver(unsigned slot,float volume,short delay)
{
    const int owner=source_shot_port(slot);if(owner)return owner;
    if(!std::isfinite(volume) || volume < -128 || volume > 127)return -2;
    if(delay!=0)return -1; // Never acknowledge an absent timed-control owner.
    const auto control=static_cast<uint8_t>(static_cast<int>(volume)+128);
    if (voices[slot]) {
        std::string error;
        if (!voices[slot]->set_volume(shot_gain(control<128u?control:127u),error)) return -1;
    }
    source_shot_controls[slot].volume=control;
    return 0;
}

int recvx_system_sound_source_fade_stop(unsigned slot)
{
    if (slot >= voices.size()) return -2;
    // StopSe's original Flag gate follows the live manager arithmetic.
    if (!SeInfo[slot].Flag) return 0;
    const int owner = source_shot_port(slot);
    if (owner) return owner;
    StopSe(slot); // Real owned voice retirement, including a registered idle port.
    return 0;
}

int recvx_system_sound_source_fade_volume(unsigned slot,float volume)
{
    if (slot >= voices.size()) return -2;
    // SetVolumeSeEx suppresses all lower consumption for an unregistered slot.
    if (!SeInfo[slot].Flag) return 0;
    const int owner = source_shot_port(slot);
    if (owner) return owner;
    // Validate at this service, after the live source fade prefix, never per-sweep.
    if (!std::isfinite(volume) || volume < -128 || volume > 127) return -2;
    // Keep the source flag1/fallthrough/driver writes before fallible PCM delivery.
    const int result = recvx_source_se_volume(slot,volume,0,1);
    if (result) return result;
    if (voices[slot]) {
        if (!voices[slot]->healthy()) return -1;
        const unsigned control = source_shot_controls[slot].volume;
        const unsigned effective = control < 128u ? control : 127u;
        std::string error;
        if (!voices[slot]->set_volume(shot_gain(effective), error)) {
            fprintf(stderr, "SE fade output rejected: slot=%u count=%d reason=%s "
                "source_prefix=retained driver_prefix=retained\n",
                slot, SeInfo[slot].FadeCntMax, error.c_str());
            return -1;
        }
    }
    return 0;
}

int recvx_system_sound_source_pan_tick(unsigned slot,float pan)
{
    if (slot >= voices.size()) return -2;
    // The manager has already retained Pan/count/terminal writes. Consume the
    // actual port only after SetPanSe2's original registered gate.
    if (!SeInfo[slot].Flag) return 0;
    const int owner = source_shot_port(slot);
    if (owner) return owner;
    if (!std::isfinite(pan) || pan < -128 || pan > 127) return -2;
    const int result = recvx_source_se_pan(slot,pan,0);
    if (result) return result;
    return 0;
}

int recvx_system_sound_source_pan(unsigned slot,char pan,short delay)
{
    const int owner=source_shot_port(slot);if(owner)return owner;
    return recvx_source_se_pan(slot,static_cast<float>(pan),delay);
}

int recvx_system_sound_source_volume(unsigned slot,char volume,short delay)
{
    const int owner=source_shot_port(slot);if(owner)return owner;
    return recvx_source_se_volume(slot,static_cast<float>(volume),delay,0);
}

int recvx_system_sound_source_pitch(unsigned slot,short pitch,short delay)
{
    const int owner=source_shot_port(slot);if(owner)return owner;
    if(delay!=0)return -1;
    unsigned value=static_cast<uint16_t>(3*static_cast<int>(pitch)+8192);
    if(value<512u)value=512u;else if(value>16383u)value=16383u;
    if(shot_streams[slot]) {
        auto &stream=*shot_streams[slot];
        RecvxSoundVoiceWrites writes{};writes.pitch_write=1;writes.pitch.register_pitch=static_cast<uint16_t>(value);
        if(recvx::sampled_output_write(stream.output,stream.output.sample,writes))return -1;
        shot_spatial[slot].pitch=static_cast<uint16_t>(value);
    }
    source_shot_controls[slot].pitch=static_cast<uint16_t>(value);
    return 0;
}

int recvx_system_sound_source_fx(unsigned slot,char level)
{
    const int owner=source_shot_port(slot);if(owner)return owner;
    SetFxLevelSe(slot,level); // Verified US API makes no DSP writes.
    return 0;
}

int recvx_system_sound_source_float_int(float value,int *output)
{
    if(!output || !std::isfinite(value) || value < -2147483648.0f ||
        value >= 2147483648.0f)return -2;
    *output=static_cast<int>(value);
    return 0;
}

int recvx_system_sound_source_fade_request(unsigned slot,int start,float last,int frames)
{
    const int owner=source_shot_port(slot);if(owner)return owner;
    int target;
    if(frames<0 || recvx_system_sound_source_float_int(last,&target))return -2;
    return recvx_source_se_fade_request(static_cast<int>(slot),start,target,frames);
}

int recvx_system_sound_source_play(unsigned slot,char bank,char list,char priority)
{
    const int owner=source_shot_port(slot);if(owner)return owner;
    // Original PlaySe does not dereference bank or start a voice for ListNo=-1.
    // ExPlaySe already applied the reached pan/volume controls to the live voice.
    if(list==-1)return 0;
    if(bank<1 || bank>4 || priority!=0)return -1;
    const unsigned program=static_cast<unsigned char>(list);
    // Slot 10 is CallYakkyouSe's cartridge port. With no weapon bank
    // installed (for example Claire's cold unarmed load), MODHSYN 0x0798
    // takes the same null-program path as an authored empty program.
    const bool unloaded_casing=slot==10u && bank==1 && program==6u && !arms_bank;
    const int state=unloaded_casing ? 1 : shot_program_state(static_cast<unsigned>(bank),program);
    if(state<0)return state;
    if(state) {
        /* sdShotPlay cancels the previous channel before its new program request.
         * MODHSYN binds a null program here. 0x5ff0 returns before
         * sample allocation. ExPlaySe's earlier controls and source fades
         * remain accepted, as does the port owner. */
        const bool replaced=voices[slot]!=nullptr;
        if(replaced)StopSe(slot);
        fprintf(stderr,"SHOT source null-program: bank=%u program=%u slot=%u reason=%s "
            "old_voice_retired=%u controls=retained voice=unallocated source=MODHSYN\n",
            static_cast<unsigned>(bank),program,slot,
            unloaded_casing?"unloaded-casing-bank":
                (state==shot_above_bank_maximum?"above-bank-maximum":"authored-empty"),
            replaced?1u:0u);
        return 0;
    }
    const int resource=recvx_system_sound_prepare_shot(static_cast<unsigned>(bank),program);
    if(resource)return resource;
    const auto &controls=source_shot_controls[slot];
    const RecvxShotSubmission request{static_cast<unsigned>(bank),program,slot,
        controls.pan,controls.volume,controls.pitch};
    return system_sound_play_shot_batch(&request,1,true);
}

int recvx_system_sound_prepare_shot_controls(const SND_REQ *request,
    RecvxShotControls *controls)
{
    if (!request || !controls || request->SlotNo >= 20u) return -2;
    // Timed/retained controls require the previous port owner.
    if (request->PanDelayTime || request->VolumeDelayTime || request->PitchDelayTime)
        return -1;
    RecvxShotControls staged{};
    staged.pan = static_cast<uint8_t>(request->Pan / 2 + 64);
    staged.volume = static_cast<uint8_t>(static_cast<int>(request->Volume) + 128);
    unsigned pitch = static_cast<uint16_t>(3 * static_cast<int>(request->Pitch) + 8192);
    if (pitch < 512u) pitch = 512u;
    else if (pitch > 16383u) pitch = 16383u;
    staged.pitch = static_cast<uint16_t>(pitch);
    *controls = staged;
    return 0;
}

int recvx_system_sound_resolve_shot_controls(const SND_REQ *request,
    const RecvxShotControls *previous, int default_volume, RecvxShotControls *controls)
{
    if (!request || !previous || !controls || request->SlotNo >= 20u ||
        default_volume < -128 || default_volume > 127 || previous->pan > 127u ||
        previous->pitch < 512u || previous->pitch > 16383u) return -2;
    if (request->PanDelayTime < -2 || request->VolumeDelayTime < -2 ||
        request->PitchDelayTime < -2) return -2;
    if (request->PanDelayTime > 0 || request->VolumeDelayTime > 0 ||
        request->PitchDelayTime > 0) return -1;
    SND_REQ immediate = *request;
    immediate.PanDelayTime = immediate.VolumeDelayTime = immediate.PitchDelayTime = 0;
    if (request->PanDelayTime == -2) immediate.Pan = 0;
    if (request->VolumeDelayTime == -2) immediate.Volume = static_cast<char>(default_volume);
    if (request->PitchDelayTime == -2) immediate.Pitch = 0;
    RecvxShotControls staged{};
    const int result = recvx_system_sound_prepare_shot_controls(&immediate, &staged);
    if (result) return result;
    if (request->PanDelayTime == -1) staged.pan = previous->pan;
    if (request->VolumeDelayTime == -1) staged.volume = previous->volume;
    if (request->PitchDelayTime == -1) staged.pitch = previous->pitch;
    *controls = staged;
    return 0;
}

int recvx_system_sound_allocate_shot(const RecvxShotAllocation *previous,
    unsigned bank, unsigned program, unsigned priority,
    RecvxShotAllocation *output, int *cancel_channel)
{
    if (!previous || !output || !cancel_channel || bank >= 3u || program > 127u ||
        priority > 127u || previous->bank >= 3u || previous->channel < -1 ||
        previous->channel > 15) return -2;
    for (unsigned i = 0; i < 3u; ++i)
        if ((previous->used[i] | previous->pending[i]) & ~0xffu) return -2;
    const unsigned bit = 1u << (static_cast<unsigned>(previous->channel) & 7u);
    if (previous->pending[bank] & bit) return -1;
    if (previous->channel != -1 && previous->bank != bank) return -1;
    RecvxShotAllocation staged = *previous;
    int cancel = -1;
    if (staged.channel == -1) {
        unsigned channel = 0;
        while (channel < 8u && (staged.used[bank] & (1u << channel))) ++channel;
        if (channel == 8u) return -1;
        staged.channel = static_cast<int32_t>(channel);
        staged.used[bank] |= static_cast<uint16_t>(1u << channel);
    } else {
        if (!(staged.used[bank] & bit)) return -2;
        if (staged.active[bank] & (1u << staged.channel)) {
            cancel = staged.channel;
            staged.channel ^= 8;
        }
    }
    staged.bank = static_cast<uint8_t>(bank);
    staged.program = static_cast<uint8_t>(program);
    staged.priority = static_cast<uint8_t>(priority);
    staged.pending[bank] = static_cast<uint16_t>(1u << (staged.channel & 7));
    staged.active[bank] |= static_cast<uint16_t>(1u << staged.channel);
    staged.request = 1;
    *output = staged;
    *cancel_channel = cancel;
    return 0;
}

int recvx_system_sound_encode_shot(const RecvxShotAllocation *allocation,
    const RecvxShotControls *controls, int cancel, uint8_t *bytes,
    size_t capacity, unsigned *length)
{
    if (!allocation || !controls || !bytes || !length || allocation->bank >= 3u ||
        allocation->program > 127u || allocation->channel < 0 || allocation->channel > 15 ||
        controls->pan > 127u || controls->pitch < 512u || controls->pitch > 16383u ||
        (cancel != 0 && cancel != 1)) return -2;
    uint8_t staged[9]{};
    unsigned n = 0;
    // SdrSeReq takes signed char controls, while makebuff_tq emits unsigned bytes.
    const unsigned mask = cancel ? 8u : ((controls->volume < 128u ? 1u : 0u) | 2u | 4u);
    staged[n++] = static_cast<uint8_t>(mask);
    staged[n++] = allocation->bank;
    staged[n++] = allocation->program;
    staged[n++] = static_cast<uint8_t>(allocation->channel);
    if (!cancel) {
        if (mask & 1u) staged[n++] = controls->volume;
        staged[n++] = controls->pan;
        staged[n++] = static_cast<uint8_t>(controls->pitch >> 8);
        staged[n++] = static_cast<uint8_t>(controls->pitch);
    }
    staged[n] = 0xff;
    if (capacity <= n) return -1;
    std::copy(staged, staged + n + 1u, bytes);
    *length = n;
    return 0;
}

int recvx_system_sound_decode_shot(const uint8_t *bytes, size_t length,
    RecvxShotAllocation *allocation, RecvxShotControls *controls)
{
    if (!bytes || !allocation || !controls || length < 4u) return -2;
    const unsigned mask = bytes[0];
    if (mask > 7u) return -1;
    const size_t expected = 4u + ((mask & 1u) ? 1u : 0u) +
        ((mask & 2u) ? 1u : 0u) + ((mask & 4u) ? 2u : 0u);
    if (length != expected || bytes[1] >= 3u || bytes[2] > 127u || bytes[3] > 15u) return -2;
    RecvxShotAllocation staged = *allocation;
    RecvxShotControls values{64,127,8192};
    unsigned cursor = 4;
    if (mask & 1u) values.volume = bytes[cursor++];
    if (mask & 2u) values.pan = bytes[cursor++];
    if (mask & 4u) {
        values.pitch = static_cast<uint16_t>((bytes[cursor] << 8) | bytes[cursor + 1]);
    }
    if (values.volume > 127u || values.pan > 127u || values.pitch < 512u || values.pitch > 16383u)
        return -2;
    staged.bank = bytes[1]; staged.program = bytes[2]; staged.channel = bytes[3];
    *allocation = staged;
    *controls = values;
    return 0;
}

// Optional presentation sounds. Never install the zombie bank over a live
// room's SHOT bank or allocate a source enemy slot for a player effect.
namespace {
struct ContactAudio {
    std::vector<int16_t> impact, roll, drag;
    std::unique_ptr<recvx::PcmVoice> landing, stroke, discharge;
    bool attempted=false;

    bool load(RecvxDisc *disc)
    {
        RecvxRange file{},entry{};
        RecvxAfs archive{};
        if(!disc || !recvx_disc_find(disc,"MULTSPQ1.AFS",&file) ||
           !recvx_afs_open(disc,file,&archive) || !recvx_afs_entry(disc,&archive,2u,&entry))
            return false;
        // RM0020, SPQ type 2, bank 3. Verify the actual samples on both discs.
        for(unsigned i=0;i<64u;++i) {
            uint32_t record[4]{};
            if(!recvx_disc_read(disc,entry,i*16u,record,sizeof(record)) || !record[0])break;
            if(record[2]!=2u || record[3]!=3u)continue;
            if(record[1]!=489920u || uint64_t(record[0])+record[1]>entry.size)return false;
            std::vector<uint8_t> section(record[1]);
            if(!recvx_disc_read(disc,entry,record[0],section.data(),section.size()))return false;
            const auto read=[&](unsigned index,uint32_t expected,std::vector<int16_t> &pcm) {
                RecvxSoundProgramView sample{};
                if(recvx_sound_program_view(section.data(),section.size(),index,&sample) ||
                   sample.rate!=22050u || uint64_t(sample.wave_offset)+sample.wave_size>section.size())return false;
                const auto *bytes=section.data()+sample.wave_offset;
                uint32_t hash=2166136261u;
                for(unsigned j=0;j<sample.wave_size;++j)hash=(hash^bytes[j])*16777619u;
                std::string error;
                return hash==expected && recvx::decode_spu_adpcm(bytes,sample.wave_size,pcm,error);
            };
            // en01_mtn_tbl2: motions 11/12 use 8963, 201/232 use 70415.
            // Program 12 supplies the two low, close-spaced secondary impacts.
            return read(3u,0x4c036cbcu,impact) && read(12u,0x49e3e951u,roll) &&
                   read(15u,0x55f61d7au,drag);
        }
        return false;
    }

    bool play(RecvxDisc *disc,unsigned cue)
    {
        if(!attempted) {
            attempted=true;
            if(!load(disc)) {
                drag.clear();
                fprintf(stderr,"Contact sound unavailable: MULTSPQ1[2] bank 3 programs 3/12/15\n");
                return false;
            }
        }
        if(drag.empty())return false;
        const bool scrape=cue==RECVX_CONTACT_LEFT || cue==RECVX_CONTACT_RIGHT;
        const bool head=cue==RECVX_CONTACT_HEAD;
        const uint32_t rate=scrape?(cue==RECVX_CONTACT_LEFT?21700u:22500u):(head?24400u:20900u);
        const auto &base=scrape?drag:impact;
        // Take the friction lead-in before the hard foot plant. Window edits
        // at both ends, and mix the short bounce tail before device submission.
        // The head cue must outlive the dry impact, including both quieter
        // bounces and a short friction tail as the roll slows down.
        const size_t length=head?std::max({impact.size(),6050u+roll.size(),
            8600u+std::min<size_t>(drag.size(),6420u)}):
            scrape?std::min<size_t>(base.size(),6420u):base.size();
        std::vector<int16_t> pcm(length);
        const auto layer=[&](const std::vector<int16_t> &wave,size_t offset,float gain) {
            if(offset>=length)return;
            const bool friction=head && &wave==&drag;
            const size_t available=friction?std::min<size_t>(wave.size(),6420u):wave.size();
            const size_t count=std::min(length-offset,available);
            for(size_t i=0;i<count;++i) {
                const float fade=std::min({1.0f,static_cast<float>(i)/44.0f,
                    static_cast<float>(count-1u-i)/((scrape || friction)?540.0f:140.0f)});
                auto &value=pcm[offset+i];
                value=static_cast<int16_t>(std::clamp(static_cast<float>(value)+wave[i]*fade*gain,
                                                      -32768.0f,32767.0f));
            }
        };
        layer(base,0,scrape?0.86f:(head?0.34f:0.52f));
        if(!scrape) {
            layer(roll,head?2900u:3550u,head?0.24f:0.19f);
            layer(roll,head?6050u:7050u,head?0.11f:0.075f);
            if(head)layer(drag,8600u,0.085f);
        }
        auto voice=std::make_unique<recvx::PcmVoice>();
        std::string error;
        if(!voice->open(rate,error) || !voice->play(pcm,1.0f,error)) {
            fprintf(stderr,"Contact sound device refused: cue=%u reason=%s\n",cue,error.c_str());
            return false;
        }
        (scrape?stroke:landing)=std::move(voice);
        fprintf(stderr,"Contact sound submitted: cue=%u rate=%u frames=%zu\n",cue,rate,length);
        return true;
    }
};
ContactAudio contact_audio;
}

void recvx_contact_sound_stop(void)
{
    contact_audio.stroke.reset();
    contact_audio.landing.reset();
    contact_audio.discharge.reset();
}

void recvx_contact_sound_discharge(void)
{
    if(!ready)return;
    try {
        // One short, non-looping spark. Keep its noise independent of gameplay RNG.
        constexpr unsigned rate=48000u;
        constexpr unsigned length=rate*3u/20u;
        std::vector<int16_t> pcm(length);
        uint32_t noise=0x11ab51u;
        double phase=0.0, previous=0.0;
        for(unsigned i=0;i<length;++i) {
            const double t=static_cast<double>(i)/rate;
            const double attack=std::min(1.0,i/36.0);
            const double fade=std::min(1.0,(length-1u-i)/480.0);
            const double pulse=std::exp(-42.0*t)
                + (i>=1200u?0.57*std::exp(-75.0*(t-0.025)):0.0)
                + (i>=3120u?0.34*std::exp(-95.0*(t-0.065)):0.0);
            noise=noise*1664525u+1013904223u;
            const double white=static_cast<double>(noise>>16)/32768.0-1.0;
            phase+=6.283185307179586*(180.0+1960.0*std::exp(-30.0*t))/rate;
            const double spark=4800.0*(white-previous)+4200.0*std::sin(phase);
            pcm[i]=static_cast<int16_t>(spark*pulse*attack*fade);
            previous=white;
        }
        auto voice=std::make_unique<recvx::PcmVoice>();
        std::string error;
        if(!voice->open(rate,error) || !voice->play(pcm,1.0f,error)) {
            fprintf(stderr,"Scanner discharge unavailable: %s\n",error.c_str());
            return;
        }
        contact_audio.discharge=std::move(voice);
    } catch(const std::bad_alloc &) {
        fprintf(stderr,"Scanner discharge allocation failed\n");
    }
}

void recvx_contact_sound_play(RecvxDisc *disc,unsigned cue)
{
    if(!ready || cue>static_cast<unsigned>(RECVX_CONTACT_RIGHT))return;
    try {
        contact_audio.play(disc,cue);
    } catch(const std::bad_alloc &) {
        contact_audio.drag.clear();
        fprintf(stderr,"Contact sound allocation failed: cue=%u\n",cue);
    }
}

int recvx_system_sound_open(RecvxDisc *disc)
{
    if (ready || !disc)
        return 0;
    std::vector<recvx::SystemSample> samples;
    std::string error;
    if (!recvx::load_system_bank(*disc, samples, error) || samples.size() != 11)
    {
        fprintf(stderr, "System sound initialization failed: %s\n", error.c_str());
        return 0;
    }
    /* FileView uses programs 4/6. The Map task uses COMMON program 5. */
    for (unsigned i : {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 9u, 10u})
        if (!recvx::synthesize_start(samples[i], menu_pcm[i], error)) {
            fprintf(stderr,"System voice initialization failed: program=%u reason=%s\n",i,error.c_str());
            return 0;
        }
    if (!recvx::synthesize_start(samples[0], gameplay_pcm, error))
    {
        fprintf(stderr, "Gameplay system voice initialization failed: %s\n", error.c_str());
        return 0;
    }
    RequestInfo = {};
    SystemSeSlotSwitch = 0;
    /* Cold session ownership, before any accepted shot. InitSoundProgram
     * registers all twenty slots; registered != playing. ResetEnemySeInfo is
     * deliberately not used here: it is empty in the matching US ELF. */
    for (unsigned i = 0; i < voices.size(); ++i)
    {
        voices[i].reset();shot_streams[i].reset();
        shot_spatial[i] = {};
        SeInfo[i] = {};
        SeInfo[i].Flag = 1;
        source_shot_controls[i] = {64,127,8192};
        registered[i] = true;
        submitted_frames[i] = 0;
        bounded_shot[i] = false;
        stop_deliveries[i] = 0;
    }
    for (auto &enemy : EnemySlotInfo)
        enemy = {};
    SdcSeDefaultVolume = 0;
    // An earlier refused MIDI prefix survives an independent SE reopen.
    // Joint terminal close, not opening or registration, retires the receipt.
    ++se_port_generation;
    ready = true;
    fprintf(stderr, "SE owner opened: registered=20 enemy_slots=6 accepted_playback=17/18 "
                    "enemy_playback=required initialization=cold-session\n");
    return 1;
}
void recvx_system_sound_stop(void)
{
    recvx_contact_sound_stop();
    for (auto &voice : voices)
        voice.reset(); // DestroyVoice synchronizes outstanding output before buffer free.
    for(auto &stream:shot_streams)stream.reset();
    shot_spatial.fill(ShotSpatialOwner{});
    bounded_shot.fill(false);
    // DestroyVoice joined every borrower; no submitted PCM owner remains.
    submitted_frames.fill(0);
}
void recvx_system_sound_close(void)
{
    recvx_system_sound_stop();
    if(shot_pcm_hits || shot_pcm_misses)fprintf(stderr,
        "SHOT PCM cache: hits=%llu misses=%llu verified=%llu entries=%zu bytes=%zu limit=%zu key=bank-program-pan-pitch-cadence\n",
        (unsigned long long)shot_pcm_hits,(unsigned long long)shot_pcm_misses,
        (unsigned long long)shot_pcm_verified,
        shot_pcm_cache.size(),shot_pcm_bytes,shot_pcm_limit);
    retire_shot_pcm(0);
    shot_pcm_hits=shot_pcm_misses=shot_pcm_verified=0;
    for (auto &pcm : menu_pcm)
        pcm.clear();
    gameplay_pcm.clear();
    contact_audio=ContactAudio{};
    arms_bank.reset();
    room_shot_bank.reset();
    enemy_shot_bank.reset();
    player_voice_bank.reset();
    registered.fill(false);
    source_shot_controls.fill(RecvxShotControls{});
    for (auto &info : SeInfo)
        info.Flag = 0;
    ready = false;
    recvx_system_sound_control_retire();
}
void StopSe(unsigned int slot)
{
    if (!ready || slot >= voices.size() || !registered[slot] || SeInfo[slot].Flag != 1)
        recvx_title_required("StopSe unbound native port");
    /* A registered idle port is a real owned state: every accepted native SE
     * playback lives in this array. DestroyVoice synchronizes live output.
     * Stop does not unregister the source port or reset its fade controls. */
    voices[slot].reset();shot_streams[slot].reset();
    shot_spatial[slot] = {};
    bounded_shot[slot] = false;
    submitted_frames[slot] = 0;
    ++stop_deliveries[slot];
}
int recvx_system_sound_snapshot(RecvxSePortSnapshot *snapshot)
{
    if (!ready || !snapshot)
        return -2;
    RecvxSePortSnapshot result{};
    for (unsigned i = 0; i < voices.size(); ++i)
    {
        if (registered[i] != (SeInfo[i].Flag == 1))
            return -2;
        result.registered_ports += registered[i];
        result.owned_voices += voices[i] != nullptr;
        result.stop_deliveries[i] = stop_deliveries[i];
    }
    *snapshot = result;
    return 0;
}
int recvx_system_sound_stop_enemies(void)
{
    if (!ready)
        return -2;
    unsigned fade_mask = 0;
    /* AllStopEnemySe fades occupied enemy slots and immediately stops the
     * others. Validate the complete batch before changing any slot. */
    for (unsigned i = 0; i < 6; ++i)
    {
        const int slot = DefEne[i];
        if (slot != static_cast<int>(i) || !registered[i] || SeInfo[i].Flag != 1 ||
            (voices[i] && !voices[i]->healthy()))
            return -2;
        /* The shared loop also demands completion ownership at each slot.
         * Its independent atomic facade must admit that same domain up front. */
        int playing;
        const int status = recvx_system_sound_enemy_status(i, &playing);
        if (status) return status;
        if (EnemySlotInfo[i].Flag)
        {
            if (SeInfo[i].PanFunc)
                return -1;
            fade_mask |= 1u << i;
        }
    }
    if (recvx_system_sound_prepare_fade_out(fade_mask))
        return -1;

    /* Preserve the independent preflight contract, then execute the same
     * original per-slot controller used by inventory and in-game Options. */
    return recvx_game_sound_stop_enemies_atomic();
}
void ExPlaySe(SND_REQ *r)
{
    if (!ready || r != &RequestInfo || (r->SlotNo != 17 && r->SlotNo != 18) ||
        !registered[r->SlotNo] || SeInfo[r->SlotNo].Flag != 1 || r->BankNo != 0 ||
        (r->ListNo < 0 || (r->ListNo > 7 && r->ListNo != 9)) ||
        r->Priority != 0 || r->Volume != 0 ||
        r->PanDelayTime != -2 || r->VolumeDelayTime != 0 || r->PitchDelayTime != -2 ||
        r->SpeedDelayTime != -1 || r->FxInput != -2 || r->FxLevel != 0)
    {
        if (r)
            fprintf(stderr,
                    "ExPlaySe required: ready=%d slot=%u bank=%d program=%d "
                    "priority=%d volume=%d pan_delay=%d volume_delay=%d "
                    "pitch_delay=%d speed_delay=%d fx_input=%d fx_level=%d\n",
                    ready ? 1 : 0, r->SlotNo, r->BankNo, r->ListNo,
                    r->Priority, r->Volume, r->PanDelayTime, r->VolumeDelayTime,
                    r->PitchDelayTime, r->SpeedDelayTime, r->FxInput, r->FxLevel);
        recvx_title_required("ExPlaySe unsupported request");
    }
    const auto &pcm = menu_pcm[static_cast<unsigned char>(r->ListNo)];
    auto voice = std::make_unique<recvx::PcmVoice>();
    std::string error;
    if (!voice->open(48000, error) || !voice->play(pcm, 1.0f, error))
    {
        fprintf(stderr, "System sound device error: %s\n", error.c_str());
        recvx_title_required("ExPlaySe native output failed");
    }
    shot_streams[r->SlotNo].reset();
    voices[r->SlotNo] = std::move(voice);
    bounded_shot[r->SlotNo] = false;
    submitted_frames[r->SlotNo] = pcm.size();
    SeInfo[r->SlotNo].Volume = r->Volume;
    source_shot_controls[r->SlotNo] = {64,128,8192};
    fprintf(stderr,
            "Title sound: slot=%u program=%d frames=%zu pitch=2730; "
            "Gaussian/FIFO reference sample clock; PS2 parity unverified\n",
            r->SlotNo, r->ListNo, pcm.size());
}
int recvx_system_sound_play_menu(unsigned program)
{
    if (!ready || (program > 4u && program != 6u && program != 7u && program != 9u) ||
        (SystemSeSlotSwitch != 0 && SystemSeSlotSwitch != 1)) return -1;
    const unsigned slot = 17u + static_cast<unsigned>(SystemSeSlotSwitch);
    if (!registered[slot] || SeInfo[slot].Flag != 1 || menu_pcm[program].empty()) return -1;
    auto voice = std::make_unique<recvx::PcmVoice>();
    std::string error;
    if (!voice->open(48000, error) || !voice->play(menu_pcm[program], 1.0f, error)) {
        fprintf(stderr,"Menu sound delivery failed: slot=%u program=%u reason=%s\n",slot,program,error.c_str());
        return -1;
    }
    shot_streams[slot].reset();
    voices[slot] = std::move(voice);
    bounded_shot[slot] = false;
    submitted_frames[slot] = menu_pcm[program].size();
    SeInfo[slot].Volume = 0;
    source_shot_controls[slot] = {64,128,8192};
    SystemSeSlotSwitch = !SystemSeSlotSwitch;
    fprintf(stderr,"Menu sound delivered: slot=%u program=%u frames=%zu device=submitted parity=unverified\n",
        slot,program,submitted_frames[slot]);
    return 0;
}

int recvx_system_sound_wait(void)
{
    if (!ready)
        return 0;
    for (size_t i = 0; i < voices.size(); ++i)
    {
        auto &voice = voices[i];
        if (!voice)
            continue;
        std::string error;
        if (!voice->wait(2000, error) || voice->completed_buffers() != 1 ||
            voice->played_samples() != submitted_frames[i])
        {
            fprintf(
                stderr,
                "Title sound wait failed: slot=%zu reason=%s buffers=%u frames=%llu expected=%zu\n",
                i, error.c_str(), voice->completed_buffers(),
                static_cast<unsigned long long>(voice->played_samples()), submitted_frames[i]);
            return 0;
        }
        fprintf(stderr, "Title sound completed: frames=%llu buffers=%u\n",
                static_cast<unsigned long long>(voice->played_samples()),
                voice->completed_buffers());
    }
    return 1;
}
int recvx_system_sound_healthy(void)
{
    if (!ready)
        return 0;
    for (const auto &voice : voices)
        if (voice && !voice->healthy())
            return 0;
    return 1;
}

// Event and door requests share the verified COMMON bank and the next SE port.
// Preserve the existing gameplay override for program 5. Unsynthesized slots stay empty.
static const std::vector<int16_t> *system_se_pcm(unsigned bank, unsigned program)
{
    if (!ready || bank != 0 || program >= menu_pcm.size()) return nullptr;
    const auto &pcm = program == 5u ? gameplay_pcm : menu_pcm[program];
    return pcm.empty() ? nullptr : &pcm;
}

static unsigned system_se_slot()
{
    return 17u + (SystemSeSlotSwitch ? 1u : 0u);
}

int recvx_system_sound_call_sys_se(void *context, unsigned short sound_number)
{
    (void)context;
    const unsigned bank = (sound_number / 256u) & 0x0fu;
    const unsigned program = static_cast<unsigned char>(sound_number);
    const auto *pcm = system_se_pcm(bank, program);
    if (!pcm)
    {
        fprintf(stderr,
                "bhCallSysSe required: sound=%u bank=%u program=%u backend=system-se-gameplay\n",
                static_cast<unsigned>(sound_number), bank, program);
        return -1;
    }

    const unsigned voice_slot = system_se_slot();
    if (!registered[voice_slot] || SeInfo[voice_slot].Flag != 1)
        return -2;
    auto voice = std::make_unique<recvx::PcmVoice>();
    std::string error;
    if (!voice->open(48000, error) || !voice->play(*pcm, 1.0f, error))
    {
        fprintf(stderr, "bhCallSysSe native output failed: slot=%u reason=%s\n", voice_slot,
                error.c_str());
        return -1;
    }
    shot_streams[voice_slot].reset();
    voices[voice_slot] = std::move(voice);
    bounded_shot[voice_slot] = false;
    submitted_frames[voice_slot] = pcm->size();
    source_shot_controls[voice_slot] = {64,128,8192};
    SystemSeSlotSwitch = !SystemSeSlotSwitch;
    fprintf(stderr,
            "bhCallSysSe accepted: sound=%u bank=%u program=%u slot=%u source=COMMON.MLT[0] "
            "profile=%s output_parity=pending\n",
            static_cast<unsigned>(sound_number), bank, program, voice_slot,
            program == 10 ? "puru_system_se" : "verified_start_voice");
    return 0;
}

int recvx_system_sound_prepare_sys_se(unsigned short sound_number)
{
    const unsigned bank = (sound_number / 256u) & 0x0fu;
    const unsigned program = static_cast<unsigned char>(sound_number);
    if (!system_se_pcm(bank, program)) return -1;
    const unsigned slot = system_se_slot();
    return registered[slot] && SeInfo[slot].Flag == 1 ? 0 : -1;
}

int recvx_system_sound_prepare_game_vibration(int attribute, int pattern)
{
    if (!ready || attribute != 2 || pattern < 0 || pattern > 31) return -1;
    return 0;
}

int recvx_system_sound_start_game_vibration(int attribute, int pattern)
{
    if (recvx_system_sound_prepare_game_vibration(attribute, pattern)) return -1;
    return recvx_title_event_vibration(NULL,(unsigned)attribute,(unsigned)pattern);
}
void ExPlayMidi(SND_REQ *request)
{
    const int result=recvx_game_sound_system_midi(request);
    if(result) {
        fprintf(stderr,"Native boundary failure: boundary=audio.midi.system-request caller=ExPlayMidi "
            "slot=%u bank=%d list=%d result=%d partial_writes=retained\n",
            request?request->SlotNo:UINT32_MAX,request?request->BankNo:-1,
            request?request->ListNo:-1,result);
        recvx_title_required("ExPlayMidi system request rejected");
    }
}
