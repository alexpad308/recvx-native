#include "versions/ps2/audio/midi_host_driver.h"
#include <new>
#include <algorithm>

namespace recvx
{
int MidiHostDriver::load(const unsigned char *pack, size_t size, unsigned bank, unsigned list,
    std::unique_ptr<MidiHostDriver> &output)
{
    if (output || bank >= 4 || list > 255) return RECVX_SOUND_SEQUENCE_INVALID;
    try {
        std::unique_ptr<MidiHostDriver> next(new MidiHostDriver);
        RecvxMidiHostSession *session = nullptr;
        int result = recvx_midi_host_create(pack, size, bank, list, &session);
        if (result) return result;
        next->session_.reset(session);
        next->bank_ = bank; next->list_ = list;
        output = std::move(next);
        return RECVX_SOUND_SEQUENCE_OK;
    } catch (const std::bad_alloc &) { return RECVX_SOUND_SEQUENCE_REQUIRED; }
}

int MidiHostDriver::load_bank1(const unsigned char *sequence, size_t sequence_size,
    const unsigned char *program, size_t program_size, unsigned list,
    std::unique_ptr<MidiHostDriver> &output)
{
    if (output) return RECVX_SOUND_SEQUENCE_INVALID;
    try {
        std::unique_ptr<MidiHostDriver> next(new MidiHostDriver);
        RecvxMidiHostSession *session = nullptr;
        const int result = recvx_midi_host_create_bank1(sequence, sequence_size,
            program, program_size, list, &session);
        if (result) return result;
        next->session_.reset(session);
        next->bank_ = 1; next->list_ = list;
        output = std::move(next);
        return RECVX_SOUND_SEQUENCE_OK;
    } catch (const std::bad_alloc &) { return RECVX_SOUND_SEQUENCE_REQUIRED; }
}

int MidiHostDriver::replace_bank1_program(const unsigned char *program, size_t size)
{
    if (phase_ != Phase::Idle) return Waiting;
    return recvx_midi_host_replace_bank1_program(session_.get(), program, size);
}

int MidiHostDriver::prepare(const RecvxMidiHostConfig &config)
{
    if (prepared_) return RECVX_SOUND_SEQUENCE_INVALID;
    const int result = recvx_midi_host_prepare(session_.get(), &config);
    if (result) return result;
    port_ = config.port;
    prepared_ = true;
    return RECVX_SOUND_SEQUENCE_OK;
}

int MidiHostDriver::create(const unsigned char *pack, size_t size, unsigned bank, unsigned list,
    const RecvxMidiHostConfig &config, std::unique_ptr<MidiHostDriver> &output)
{
    if (output) return RECVX_SOUND_SEQUENCE_INVALID;
    std::unique_ptr<MidiHostDriver> next;
    int result = load(pack, size, bank, list, next);
    if (result) return result;
    result = next->prepare(config);
    if (result) return result;
    output = std::move(next);
    return RECVX_SOUND_SEQUENCE_OK;
}

int MidiHostDriver::validate_record(unsigned bank, unsigned list, int *independent)
{
    return recvx_midi_host_check_record(session_.get(),bank,list,independent);
}

int MidiHostDriver::submit(const unsigned char *bytes, size_t length)
{
    if (!bytes || !length) return RECVX_SOUND_SEQUENCE_INVALID;
    if (!prepared_) return RECVX_SOUND_SEQUENCE_REQUIRED;
    if (phase_ != Phase::Idle) return Waiting;
    if (completed_ == UINT64_MAX) return RECVX_SOUND_SEQUENCE_INVALID;
    const unsigned command = bytes[0];
    const size_t expected = command == 0x20 ? 5 : command == 0x21 ? 2 : command == 0x27 ? 8 : 0;
    if (!expected) return RECVX_SOUND_SEQUENCE_REQUIRED;
    if (length != expected) return RECVX_SOUND_SEQUENCE_INVALID;
    if (bytes[1] != port_) return RECVX_SOUND_SEQUENCE_REQUIRED;
    if (command == 0x20) {
        if (bytes[2] != bank_) return RECVX_SOUND_SEQUENCE_REQUIRED;
        if (bytes[3] > 127) return RECVX_SOUND_SEQUENCE_INVALID;
        const int result = recvx_midi_host_validate_record(session_.get(), bank_, bytes[4]);
        if (result) return result;
        requested_list_ = bytes[4];
        volume_ = bytes[3]; phase_ = Phase::StopForStart;
    } else if (command == 0x21) {
        phase_ = Phase::Stop;
    } else {
        if (bytes[2] || bytes[3] || bytes[4] > 127) return RECVX_SOUND_SEQUENCE_INVALID;
        if (bytes[6] > 127 || bytes[7] > 127) return RECVX_SOUND_SEQUENCE_INVALID;
        if (bytes[5] > 127) return RECVX_SOUND_SEQUENCE_INVALID;
        pan_ = bytes[5];
        pitch_ = bytes[6] + (unsigned)bytes[7]*128;
        volume_ = bytes[4]; phase_ = Phase::Change;
    }
    return RECVX_SOUND_SEQUENCE_OK;
}

int MidiHostDriver::submit_start_change(const unsigned char *start, size_t start_length,
    const unsigned char *change, size_t change_length)
{
    if (!start || start_length != 5 || start[0] != 0x20 || !change ||
        change_length != start_change_.size() || change[0] != 0x27 ||
        change[2] || change[3] || change[4] > 127 || change[5] > 127 ||
        change[6] > 127 || change[7] > 127)
        return RECVX_SOUND_SEQUENCE_INVALID;
    if (change[1] != port_) return RECVX_SOUND_SEQUENCE_REQUIRED;
    if (completed_ >= UINT64_MAX - 1) return RECVX_SOUND_SEQUENCE_INVALID;
    const int accepted = submit(start, start_length);
    if (accepted) return accepted;
    std::copy_n(change, start_change_.size(), start_change_.begin());
    start_change_pending_ = true;
    return RECVX_SOUND_SEQUENCE_OK;
}

void MidiHostDriver::arm_wait(unsigned count, Phase phase)
{
    // TSNDDRV2d3c ClearEventFlag(~8) before each WaitEventFlag(8,1).
    worker_event_ = false; waits_ = count; phase_ = phase;
}

int MidiHostDriver::advance(uint32_t cleanup_budget)
{
    if (!prepared_) return RECVX_SOUND_SEQUENCE_REQUIRED;
    if (phase_ == Phase::Idle) return RECVX_SOUND_SEQUENCE_OK;
    for (;;) {
        const auto state = snapshot().session;
        if (state.workers > UINT64_MAX/200 || state.sample > state.workers*200)
            return RECVX_SOUND_SEQUENCE_INVALID;
        // Preserve register/PCM ordering even when a worker event is already
        // set. A device-rejected render cannot let subsequent commands pass.
        if (state.sample != state.workers*200) return Waiting;
        int result = RECVX_SOUND_SEQUENCE_OK;
        switch (phase_) {
        case Phase::StopForStart:
            if (!state.selected && !state.stopped && !state.ended) {
                result = recvx_midi_host_stop(session_.get(), cleanup_budget);
                if (result) return result;
                arm_wait(2, Phase::WaitStopped);
                return Waiting;
            }
            phase_ = Phase::Select;
            break;
        case Phase::WaitStopped: case Phase::WaitStart: case Phase::WaitStop:
            if (!worker_event_) return Waiting;
            worker_event_ = false;
            if (--waits_) return Waiting;
            if (phase_ == Phase::WaitStopped) phase_ = Phase::Select;
            else if (phase_ == Phase::WaitStart) phase_ = Phase::Play;
            else { phase_ = Phase::Idle; ++completed_; return RECVX_SOUND_SEQUENCE_OK; }
            break;
        case Phase::Select:
            if (!state.selected || requested_list_ != list_) {
                result = recvx_midi_host_select_record(session_.get(), bank_, requested_list_);
                if (result) return result;
                list_ = requested_list_;
            }
            // Driver MidiSetLocation(0) after fresh Select has no parser work:
            // source1bf0 sees tick==0. All owned records start at this position.
            phase_ = Phase::Volume;
            break;
        case Phase::Volume:
            result = recvx_midi_host_set_volume(session_.get(), 255, volume_);
            if (result) return result;
            arm_wait(1, Phase::WaitStart);
            return Waiting;
        case Phase::Play:
            result = recvx_midi_host_play_selected(session_.get());
            if (result) return result;
            stored_volume_ = volume_;
            phase_ = Phase::Idle; ++completed_;
            if (start_change_pending_) {
                const int changed = submit(start_change_.data(), start_change_.size());
                if (changed) return changed;
                start_change_pending_ = false;
                break; // Same published PCM boundary; Change has no worker wait.
            }
            return RECVX_SOUND_SEQUENCE_OK;
        case Phase::Stop:
            result = recvx_midi_host_stop(session_.get(), cleanup_budget);
            if (result) return result;
            pitch_enabled_ = false;
            pan_enabled_ = false;
            arm_wait(1, Phase::WaitStop);
            return Waiting;
        case Phase::Change:
            // Source5d1c gates changes on driver active, then5d3c compares
            // semidi volume. Equal repeats clear the dirty bit. Worker2768
            // applies it after both ATicks, not on command reception.
            if (!state.selected && !state.stopped && !state.ended) {
                volume_dirty_ = stored_volume_ != volume_;
                stored_volume_ = volume_;
                stored_pitch_ = pitch_;
                stored_pan_ = pan_;
                // Center disables future FD01 without resetting live voices.
                // A message already queued at the prior tail still runs.
                pan_enabled_ = pan_ != 64;
                // Source00/20 disables periodic FD02 injection; it does not
                // send a reset bend. Previously queued messages still run.
                pitch_enabled_ = pitch_ != 4096;
            }
            phase_ = Phase::Idle; ++completed_;
            return RECVX_SOUND_SEQUENCE_OK;
        case Phase::Idle:
            return RECVX_SOUND_SEQUENCE_OK;
        }
    }
}

int MidiHostDriver::worker(uint32_t budget)
{
    const int result = recvx_midi_host_worker_controls_pan(session_.get(), budget,
        volume_dirty_ ? stored_volume_ : 256, queued_pitch_, queued_pan_);
    if (!result) {
        worker_event_ = true; volume_dirty_ = false;
        const auto state = snapshot().session;
        if (state.stopped || state.ended) { pitch_enabled_ = false; pan_enabled_ = false; }
        queued_pitch_ = pitch_enabled_ ? stored_pitch_ : 16384;
        queued_pan_ = pan_enabled_ ? stored_pan_ : 128;
    }
    return result;
}

int MidiHostDriver::render_submit(unsigned frames, RecvxMidiHostSink sink, void *context)
{
    return recvx_midi_host_render_submit(session_.get(), frames, sink, context);
}

MidiHostDriver::Snapshot MidiHostDriver::snapshot() const
{
    Snapshot result{};
    recvx_midi_host_snapshot(session_.get(), &result.session);
    result.phase = phase_; result.completed = completed_;
    result.waits = waits_; result.worker_event = worker_event_;
    result.volume_dirty = volume_dirty_;
    result.queued_pitch = queued_pitch_;
    result.queued_pan = queued_pan_;
    result.prepared = prepared_;
    return result;
}
}
