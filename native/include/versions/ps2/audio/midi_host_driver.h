#pragma once
#include "versions/ps2/audio/midi_host_session.h"
#include <memory>
#include <array>

namespace recvx
{
/* One owned loaded bank and port, with selectable sequence records. Serial host scheduling, not an IOP
 * kernel simulation. Worker completions are latched; repeated polling cannot
 * manufacture wakeups, and coalesced completions count as a single event.
 * No implicit wall-clock phase, device, DSP initialization or production ACK. */
class MidiHostDriver
{
public:
    enum { Waiting = 8 }; // Distinct from REQUIRED/INVALID/BUDGET and OK.
    enum class Phase { Idle, StopForStart, WaitStopped, Select, Volume,
                       WaitStart, Play, Stop, WaitStop, Change };
    struct Snapshot {
        RecvxMidiHostSnapshot session{};
        Phase phase = Phase::Idle;
        uint64_t completed = 0;
        unsigned waits = 0;
        bool worker_event = false;
        bool volume_dirty = false;
        unsigned queued_pitch = 16384;
        unsigned queued_pan = 128;
        bool prepared = false;
    };
    // Resource ownership only. No clock phase, port, Play or worker implied.
    static int load(const unsigned char *pack, size_t size, unsigned bank, unsigned list,
        std::unique_ptr<MidiHostDriver> &output);
    // Concrete retained COMMON sequence / replaceable DOOR program bank1.
    // Same command state machine and owned session; no inferred port/device.
    static int load_bank1(const unsigned char *sequence, size_t sequence_size,
        const unsigned char *program, size_t program_size, unsigned list,
        std::unique_ptr<MidiHostDriver> &output);
    // Serialized CPU access only. A queued command blocks replacement before
    // the session checks quiescence. Rejection preserves command and resources.
    int replace_bank1_program(const unsigned char *program, size_t size);
    int prepare(const RecvxMidiHostConfig &config);
    static int create(const unsigned char *pack, size_t size, unsigned bank, unsigned list,
        const RecvxMidiHostConfig &config, std::unique_ptr<MidiHostDriver> &output);
    // Exact source wire commands20/21/27. OK here means queued only. At most
    // one command (or the explicit Start/Change pair below) is owned;
    // Waiting leaves an existing command untouched.
    // Other banks/unknown commands remain REQUIRED; invalid
    // records are rejected before ownership. Pitch
    // uses source FD02 messages for existing voices, with one-worker latency.
    int submit(const unsigned char *bytes, size_t length);
    // Own both source commands before Start runs. The audio clock consumes
    // Change at Start's accepted completion boundary, without a Game poll.
    int submit_start_change(const unsigned char *start, size_t start_length,
        const unsigned char *change, size_t change_length);
    // Inspect authored note bindings without command/resource/playback mutation.
    int validate_record(unsigned bank, unsigned list, int *independent = nullptr);
    // Advances accepted services until completion, a wait, or failure. A
    // failed service retains its phase; earlier successful services survive.
    // The caller retries advance, never resubmits a partially accepted command.
    int advance(uint32_t cleanup_budget);
    int worker(uint32_t budget);
    int render_submit(unsigned frames, RecvxMidiHostSink sink, void *context);
    Snapshot snapshot() const;

private:
    MidiHostDriver() = default;
    std::unique_ptr<RecvxMidiHostSession, decltype(&recvx_midi_host_destroy)>
        session_{nullptr, recvx_midi_host_destroy};
    unsigned bank_ = 0, list_ = 0, requested_list_ = 0, port_ = 0, volume_ = 0, waits_ = 0, stored_volume_ = 0;
    uint64_t completed_ = 0;
    Phase phase_ = Phase::Idle;
    bool worker_event_ = false;
    bool volume_dirty_ = false;
    unsigned pitch_ = 4096, stored_pitch_ = 4096, queued_pitch_ = 16384;
    unsigned pan_ = 64, stored_pan_ = 64, queued_pan_ = 128;
    bool pan_enabled_ = false;
    bool pitch_enabled_ = false;
    bool prepared_ = false;
    std::array<unsigned char,8> start_change_{};
    bool start_change_pending_ = false;
    void arm_wait(unsigned count, Phase phase);
};
}
