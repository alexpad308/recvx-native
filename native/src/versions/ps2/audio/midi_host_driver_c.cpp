#include "versions/ps2/audio/midi_host_driver_c.h"
#include "versions/ps2/audio/midi_host_driver.h"
#include "host/audio/ordered_mutex.h"
#include <mutex>
#include <atomic>
#include <algorithm>
#include <array>
#include <limits>

struct RecvxMidiHostDriver {
    std::unique_ptr<recvx::MidiHostDriver> driver;
    mutable recvx::OrderedMutex mutex;
    std::atomic<bool> prepared{false};
    std::atomic<unsigned> independent_record{0};
};

extern "C" int recvx_midi_driver_load(const unsigned char *pack, size_t size,
    unsigned bank, unsigned list, RecvxMidiHostDriver **output)
{
    if (!output || *output) return RECVX_SOUND_SEQUENCE_INVALID;
    std::unique_ptr<recvx::MidiHostDriver> next;
    const int result = recvx::MidiHostDriver::load(pack, size, bank, list, next);
    if (!result) {
        try {
            auto owner = std::make_unique<RecvxMidiHostDriver>();
            owner->driver = std::move(next);
            *output = owner.release();
        } catch (const std::bad_alloc &) { return RECVX_SOUND_SEQUENCE_REQUIRED; }
    }
    return result;
}
extern "C" void recvx_midi_driver_destroy(RecvxMidiHostDriver *driver) { delete driver; }
extern "C" int recvx_midi_driver_load_bank1(const unsigned char *sequence, size_t sequence_size,
    const unsigned char *program, size_t program_size, unsigned list, RecvxMidiHostDriver **output)
{
    if (!output || *output) return RECVX_SOUND_SEQUENCE_INVALID;
    std::unique_ptr<recvx::MidiHostDriver> next;
    const int result = recvx::MidiHostDriver::load_bank1(sequence, sequence_size,
        program, program_size, list, next);
    if (!result) {
        try {
            auto owner = std::make_unique<RecvxMidiHostDriver>();
            owner->driver = std::move(next);
            *output = owner.release();
        } catch (const std::bad_alloc &) { return RECVX_SOUND_SEQUENCE_REQUIRED; }
    }
    return result;
}
extern "C" int recvx_midi_driver_replace_bank1_program(RecvxMidiHostDriver *driver,
    const unsigned char *program, size_t size)
{
    if (!driver) return RECVX_SOUND_SEQUENCE_INVALID;
    std::lock_guard<recvx::OrderedMutex> lock(driver->mutex);
    return driver->driver->replace_bank1_program(program, size);
}
extern "C" int recvx_midi_driver_prepare(RecvxMidiHostDriver *driver, const RecvxMidiHostConfig *config)
{
    if (!driver) return RECVX_SOUND_SEQUENCE_INVALID;
    std::lock_guard<recvx::OrderedMutex> lock(driver->mutex);
    if (!config) return RECVX_SOUND_SEQUENCE_REQUIRED;
    const int result = driver->driver->prepare(*config);
    if (!result) driver->prepared.store(true);
    return result;
}
extern "C" int recvx_midi_driver_prepared(const RecvxMidiHostDriver *driver)
{
    return driver && driver->prepared.load();
}
extern "C" int recvx_midi_driver_snapshot(const RecvxMidiHostDriver *driver,
    RecvxMidiHostDriverSnapshot *output)
{
    if (!driver || !output) return RECVX_SOUND_SEQUENCE_INVALID;
    std::lock_guard<recvx::OrderedMutex> lock(driver->mutex);
    const auto state = driver->driver->snapshot();
    *output = {state.session, state.completed, state.prepared,
        static_cast<unsigned>(state.phase), state.waits, state.worker_event, state.queued_pitch,
        state.queued_pan};
    return RECVX_SOUND_SEQUENCE_OK;
}
extern "C" int recvx_midi_driver_submit(RecvxMidiHostDriver *driver, const unsigned char *bytes, size_t size)
{
    if (!driver) return RECVX_SOUND_SEQUENCE_INVALID;
    std::lock_guard<recvx::OrderedMutex> lock(driver->mutex);
    return driver->driver->submit(bytes, size);
}
extern "C" int recvx_midi_driver_validate_record(RecvxMidiHostDriver *driver, unsigned bank, unsigned list)
{
    if (!driver) return RECVX_SOUND_SEQUENCE_INVALID;
    // Only embedded immutable packs with a fixed scheduler increment qualify.
    // Replacement of a split bank never shares this key. Submission and Select
    // still perform their own validation against the live session.
    const unsigned key = (bank == 2 || bank == 3) && list <= 255 ? (bank << 8) | list : 0;
    if (key && driver->independent_record.load() == key) return RECVX_SOUND_SEQUENCE_OK;
    std::lock_guard<recvx::OrderedMutex> lock(driver->mutex);
    int independent = 0;
    const int result = driver->driver->validate_record(bank,list,&independent);
    if (!result && independent && key) driver->independent_record.store(key);
    return result;
}
extern "C" int recvx_midi_driver_submit_start_change(RecvxMidiHostDriver *driver,
    const unsigned char *start, size_t start_length,
    const unsigned char *change, size_t change_length)
{
    if (!driver) return RECVX_SOUND_SEQUENCE_INVALID;
    std::lock_guard<recvx::OrderedMutex> lock(driver->mutex);
    return driver->driver->submit_start_change(start,start_length,change,change_length);
}
extern "C" int recvx_midi_driver_advance(RecvxMidiHostDriver *driver, uint32_t budget)
{
    if (!driver) return RECVX_SOUND_SEQUENCE_INVALID;
    std::lock_guard<recvx::OrderedMutex> lock(driver->mutex);
    return driver->driver->advance(budget);
}
extern "C" int recvx_midi_driver_worker(RecvxMidiHostDriver *driver, uint32_t budget)
{
    if (!driver) return RECVX_SOUND_SEQUENCE_INVALID;
    std::lock_guard<recvx::OrderedMutex> lock(driver->mutex);
    return driver->driver->worker(budget);
}
extern "C" int recvx_midi_driver_render_submit(RecvxMidiHostDriver *driver, unsigned frames,
    RecvxMidiHostSink sink, void *context)
{
    if (!driver) return RECVX_SOUND_SEQUENCE_INVALID;
    std::lock_guard<recvx::OrderedMutex> lock(driver->mutex);
    return driver->driver->render_submit(frames, sink, context);
}
extern "C" int recvx_midi_driver_period(RecvxMidiHostDriver *driver, uint32_t budget,
    RecvxMidiHostSink sink, void *context)
{
    if (!driver) return RECVX_SOUND_SEQUENCE_INVALID;
    if (!sink) return RECVX_SOUND_SEQUENCE_REQUIRED;
    std::lock_guard<recvx::OrderedMutex> lock(driver->mutex);
    const auto state = driver->driver->snapshot().session;
    if (state.workers > UINT64_MAX / 200 || state.sample > state.workers * 200)
        return RECVX_SOUND_SEQUENCE_INVALID;
    if (state.sample == state.workers * 200) {
        const int result = driver->driver->worker(budget);
        if (result) return result;
    } else if (state.workers * 200 - state.sample != 200) {
        return RECVX_SOUND_SEQUENCE_REQUIRED;
    }
    return driver->driver->render_submit(200, sink, context);
}

namespace {
struct GroupPeriod {
    std::array<RecvxMidiHostDriver *,10> drivers{};
    std::array<RecvxMidiHostBuses,200> sum{};
    unsigned count = 0, cursor = 0;
    uint32_t budget = 0;
    RecvxMidiHostSink sink = nullptr;
    void *context = nullptr;
};
int group_period_sink(void *opaque, const RecvxMidiHostBuses *input, unsigned frames)
{
    auto &group = *static_cast<GroupPeriod *>(opaque);
    if (frames != 200) return RECVX_SOUND_SEQUENCE_INVALID;
    for (unsigned frame=0;frame<frames;++frame) {
        for (unsigned core=0;core<2;++core) {
            const int32_t values[4] = {input[frame].dry_left[core],input[frame].dry_right[core],
                input[frame].wet_left[core],input[frame].wet_right[core]};
            int32_t *outputs[4] = {&group.sum[frame].dry_left[core],&group.sum[frame].dry_right[core],
                &group.sum[frame].wet_left[core],&group.sum[frame].wet_right[core]};
            for (unsigned lane=0;lane<4;++lane) {
                const int64_t sum=int64_t(*outputs[lane])+values[lane];
                if (sum<std::numeric_limits<int32_t>::min() || sum>std::numeric_limits<int32_t>::max())
                    return RECVX_SOUND_SEQUENCE_INVALID;
                *outputs[lane]=static_cast<int32_t>(sum);
            }
        }
    }
    if (++group.cursor == group.count)
        return group.sink(group.context,group.sum.data(),frames);
    // Each session's private render snapshot stays live until the final sink
    // accepts. Rejection unwinds every render without backend publication.
    return recvx_midi_driver_period(group.drivers[group.cursor],group.budget,
        group_period_sink,&group);
}
}
extern "C" int recvx_midi_driver_group_period(RecvxMidiHostDriver *const *drivers,
    unsigned count, uint32_t budget, RecvxMidiHostSink sink, void *context)
{
    if (!drivers || !count || count>10) return RECVX_SOUND_SEQUENCE_INVALID;
    if (!sink) return RECVX_SOUND_SEQUENCE_REQUIRED;
    GroupPeriod group{};
    group.count=count;group.budget=budget;group.sink=sink;group.context=context;
    for (unsigned i=0;i<count;++i) {
        if (!drivers[i]) return RECVX_SOUND_SEQUENCE_INVALID;
        group.drivers[i]=drivers[i];
    }
    std::sort(group.drivers.begin(),group.drivers.begin()+count,std::less<RecvxMidiHostDriver *>{});
    for (unsigned i=1;i<count;++i)
        if (group.drivers[i]==group.drivers[i-1]) return RECVX_SOUND_SEQUENCE_INVALID;
    return recvx_midi_driver_period(group.drivers[0],budget,group_period_sink,&group);
}
