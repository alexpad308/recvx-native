#pragma once
#include "host/disc/disc.h"
#include "versions/ps2/audio/midi_host_driver_c.h"
#include "versions/ps2/audio/midi_effect_bus.h"
#ifdef __cplusplus
extern "C"
{
#endif
    // Pointer-free original request view, verified as 24 bytes on the host.
    typedef struct
    {
        unsigned int SlotNo;
        short PanDelayTime, VolumeDelayTime, Pitch, PitchDelayTime, Speed, SpeedDelayTime;
        char BankNo, ListNo, Priority, Pan, Volume, FxInput, FxLevel;
    } SND_REQ;
    extern SND_REQ RequestInfo;
    extern int SystemSeSlotSwitch;
    /* Monotonic diagnostics only. Never drives source or device scheduling. */
    uint64_t recvx_system_sound_time_us(void);
    /* Process-wide opt-in for detailed inspection and PCM diagnostics. */
    int recvx_system_midi_trace_enabled(void);
    /* Shared pre-DSP bus output with synthetic zero DSP history. Session
     * voice allocators remain independent; source IOP phase is unverified. */
    /* Prepare with the accepted DSP controls before its clock/worker starts.
     * Empty intervals progress even before the first driver joins. Invalid or
     * unsupported controls publish no new output owner or prepared port. */
    int recvx_system_midi_output_prepare(unsigned port,
        const RecvxMidiEffectBusOpaque *bus);
    int recvx_system_midi_output_period(RecvxMidiHostDriver *driver, unsigned port,
        const RecvxMidiEffectBusOpaque *bus);
    /* Bind/update the independent serial service with a copied bus snapshot.
     * reset stops and joins borrowers before any driver may be destroyed.
     * The PC common period service owns thread/clock/synchronization; this
     * adapter retains ports, driver borrows, DSP and device state. Lifecycle
     * prepare/reset/detach calls are owner-serialized.
     * WAITING8 means a pending group PCM interval prevented a new borrow;
     * no driver/bus publication occurs and the caller must retain its request.
     * Background failure remains latched and is returned on the next call. */
    int recvx_system_midi_output_drain(RecvxMidiHostDriver *driver, unsigned port,
        const RecvxMidiEffectBusOpaque *bus);
    /* One immutable prefix of the Game FIFO. The audio thread borrows only
     * drivers and wire bytes. The producer keeps the original requests
     * until the corresponding ordered snapshots have been collected. */
    enum { RECVX_MIDI_BATCH_CAPACITY = 8 };
    typedef struct RecvxMidiOutputCommand {
        RecvxMidiHostDriver *driver;
        unsigned port, length, change_length;
        uint8_t bytes[9], change[9];
    } RecvxMidiOutputCommand;
    int recvx_system_midi_output_submit(const RecvxMidiOutputCommand *commands, unsigned count,
        const RecvxMidiEffectBusOpaque *bus);
    /* A terminal failure can follow a successful prefix. Consume returned
     * snapshots first. Only slot 2 bank 2 supplies a nonzero budget. */
    int recvx_system_midi_output_collect(RecvxMidiHostDriverSnapshot *snapshots,
        unsigned capacity, unsigned *count, unsigned wait_us);
    /* Release one driver borrow while the shared period service remains alive
     * for other ports. The selected driver must be idle at a stopped, ended or
     * selected session boundary with no pending/active/releasing voices. This
     * only detaches the service borrow; device buffer drain is independent. */
    int recvx_system_midi_output_detach(RecvxMidiHostDriver *driver, unsigned port);
    typedef struct RecvxMidiOutputBorrow {
        RecvxMidiHostDriver *driver;
        unsigned port;
    } RecvxMidiOutputBorrow;
    /* Refresh existing borrowers with one serialized control snapshot. Never
     * attaches absent/prepared-only ports and never advances the PCM clock.
     * Rejection preserves bus, borrows and output mask. */
    int recvx_system_midi_output_refresh(const RecvxMidiOutputBorrow *borrows,
        unsigned count, const RecvxMidiEffectBusOpaque *bus, unsigned *borrowed_mask);
    /* Atomically release several service borrows. Every entry is preflighted
     * before any entry is changed; a pending group delivery or one non-idle
     * driver preserves the complete borrow set. Pending delivery may yield the
     * service lock for up to 6 ms to observe real audio-worker publication;
     * timeout remains WAITING, without rendering or dropping an interval. */
    int recvx_system_midi_output_detach_batch(const RecvxMidiOutputBorrow *borrows,
        unsigned count);
    /* Serialized room-bank retirement query:1=this driver borrowed,0=absent,
     * negative=conflicting/failed owner. Does not attach, detach or reset. */
    int recvx_system_midi_output_borrowed(RecvxMidiHostDriver *driver, unsigned port);
    typedef struct RecvxMidiOutputSnapshot {
        uint64_t generation, periods, accepted_frames, nonzero_frames, due_periods;
        unsigned borrowed_mask, prepared_mask;
        int failure;
    } RecvxMidiOutputSnapshot;
    /* Serialized diagnostics for room replacement. Generation changes only
     * when a new device/service owner is created, not when borrows retire. */
    int recvx_system_midi_output_snapshot(RecvxMidiOutputSnapshot *snapshot);
    void recvx_system_midi_output_reset(void);
    void CallSystemSeBasic(int number, int volume, int fx);
    void CallSystemSe(int parameter, int number);
    void ExPlaySe(SND_REQ *request);
    void ExPlayMidi(SND_REQ *request);
    void StopFadeMidi(int channel);
    int recvx_system_sound_open(RecvxDisc *disc);
    void recvx_system_sound_close(void);
    void recvx_system_sound_stop(void);
    int recvx_system_sound_wait(void);
    int recvx_system_sound_healthy(void);
    /* Existing menu PCM delivery; slot switch publishes only after device acceptance. */
    int recvx_system_sound_play_menu(unsigned program);
    enum { RECVX_CONTACT_BODY, RECVX_CONTACT_HEAD, RECVX_CONTACT_LEFT, RECVX_CONTACT_RIGHT };
    void recvx_contact_sound_play(RecvxDisc *disc,unsigned cue);
    void recvx_contact_sound_discharge(void);
    void recvx_contact_sound_stop(void);
    /* Source AllStopEnemySe semantics: active enemy slots use source timer 200
     * (30 fade updates plus the terminal update at the current 30 Hz cadence),
     * idle slots stop immediately, enemy identities clear, and vibration
     * stops. Returns -1 when an active fade cannot be accepted, -2 for invalid
     * or unopened ownership. No side effects on preflight failure. */
    int recvx_system_sound_stop_enemies(void);
    typedef struct RecvxSePortSnapshot
    {
        unsigned registered_ports, owned_voices;
        unsigned long long stop_deliveries[20];
    } RecvxSePortSnapshot;
    int recvx_system_sound_snapshot(RecvxSePortSnapshot *snapshot);
    /* Command2 preflights every selected source SE owner before requesting
     * fades. Vsync delivery commits each slot only after its device accepts;
     * a rejected slot retains its complete source step for retry. */
    int recvx_system_sound_prepare_fade_out(unsigned mask);
    void recvx_system_sound_commit_fade_out(unsigned mask, short timer);
    /* Isolated SE sweep compatibility; production uses the complete shared
     * game-sound fade/pan schedule. */
    int recvx_system_sound_tick_fades(void);
    typedef struct RecvxSoundControlFailure {
        int result;
        unsigned phase, lane, slot, service;
        uint64_t source_session, room_generation, bank_generation, se_port_generation, vsync_tick;
        unsigned room_key, route, archive, key;
        unsigned pending_count, queue_head, queue_count, delivery_stage, delivery_port;
        uintptr_t driver_identity, disc_identity;
        char source_sha256[65], adapted_sha256[65];
    } RecvxSoundControlFailure;
    /* One first-refusal receipt for both managers and MIDI/SE lanes. Diagnostic
     * identities do not own gameplay controls or resource borrows. Ordinary Stop,
     * room/bank replacement and game reopen never clear this session receipt. */
    int recvx_system_sound_control_status(void);
    int recvx_system_sound_control_reject(const RecvxSoundControlFailure *failure);
    int recvx_system_sound_control_snapshot(RecvxSoundControlFailure *failure);
    /* Called only after a terminal close. Clears the receipt only when both
     * MIDI and SE owners are cold-closed, after their device borrowers joined. */
    void recvx_system_sound_control_retire(void);
    /* Native SHOT_BANK1..4 resource registration, not voice playback. Returns
     * 0 installed, -1 required, -2 malformed. Failure preserves old bank. */
    int recvx_system_sound_install_shot(unsigned bank, const unsigned char *data, size_t size);
    typedef struct RecvxShotBankStage RecvxShotBankStage;
    /* Stage copied room SHOT bytes before retiring MIDI borrowers. Commit
     * cannot fail; discard a stage when another room owner rejects. */
    int recvx_system_sound_stage_shot(unsigned bank, const unsigned char *data, size_t size,
        RecvxShotBankStage **output);
    void recvx_system_sound_commit_shot(RecvxShotBankStage *stage);
    void recvx_system_sound_discard_shot(RecvxShotBankStage *stage);
    /* Read-only source SPQ admission for an already committed SHOT bank.
     * This proves native resource ownership only; it does not claim PS2 IOP
     * DMA or device playback completion. */
    int recvx_system_sound_shot_bank_ready(unsigned bank);
    /* Exact committed native download identity; no voice submission. */
    int recvx_system_sound_shot_bank_matches(unsigned bank, const unsigned char *data, size_t size);
    /* Validates that a room/weapon/enemy/player-voice SHOT program is installed and addressable.
     * This is a preflight only; it does not claim audible voice delivery. */
    int recvx_system_sound_prepare_shot(unsigned bank, unsigned program);
    /* 1: validated authored-empty slot, 0: populated, -1: missing owner,
     * -2: invalid bank/index. Does not submit or substitute audio. The
     * CallYakkyouSe adapter uses MODHSYN's null-program note-on semantics. */
    int recvx_system_sound_shot_authored_empty(unsigned bank, unsigned program);
    /* Bounded native SHOT delivery. Renders one accepted program to PCM and
     * submits it to the host device; this is not a PS2 timing-equivalent path. */
    int recvx_system_sound_play_shot(unsigned bank, unsigned program, unsigned slot,
        uint8_t pan, uint8_t volume, uint16_t pitch);
    typedef struct RecvxShotSubmission {
        unsigned bank, program, slot;
        uint8_t pan, volume;
        uint16_t pitch;
    } RecvxShotSubmission;
    /* Concrete same-frame knife impact/swing pair. Prepare every paused voice
     * before starting any; failure destroys staging and retains old slots. */
    int recvx_system_sound_play_shot_batch(const RecvxShotSubmission *requests, unsigned count);
    /* Retire bounded SHOT voices only after the device buffer-end callback.
     * This does not retire source SPU owner slots or infer envelope completion. */
    int recvx_system_sound_tick_shot(void);
    /* Returns whether a native SE port still owns audible playback. Completed
     * bounded SHOT voices report inactive before their retirement tick. */
    int recvx_system_sound_slot_active(unsigned slot);
    /* Checked enemy ports0..5. Status writes playing only on success:
     * 0 idle/completed, 1 active. Return -1 for missing/unhealthy ownership,
     * -2 for invalid input. Completion is bounded PCM, not PS2 SPU timing. */
    int recvx_system_sound_enemy_status(unsigned slot, int *playing);
    /* Stop the real registered port, including idle, without clearing fades. */
    int recvx_system_sound_enemy_stop(unsigned slot);
    typedef struct RecvxShotControls {
        uint8_t pan, volume;
        uint16_t pitch;
    } RecvxShotControls;
    int recvx_system_sound_prepare_shot_controls(const SND_REQ *request,
        RecvxShotControls *controls);
    int recvx_system_sound_resolve_shot_controls(const SND_REQ *request,
        const RecvxShotControls *previous, int default_volume, RecvxShotControls *controls);
    typedef struct RecvxShotAllocation {
        uint16_t used[3], pending[3], active[3];
        int32_t channel; /* -1 unopened channel, otherwise0..15. */
        uint8_t bank, program, priority, request;
    } RecvxShotAllocation;
    /* Prepares source sdShotPlay state; cancellation must be delivered before
     * caller commits. Cross-bank reuse remains REQUIRED pending ELF audit. */
    int recvx_system_sound_allocate_shot(const RecvxShotAllocation *previous,
        unsigned bank, unsigned program, unsigned priority,
        RecvxShotAllocation *output, int *cancel_channel);
    int recvx_system_sound_encode_shot(const RecvxShotAllocation *allocation,
        const RecvxShotControls *controls, int cancel, uint8_t *bytes,
        size_t capacity, unsigned *length);
    /* One complete request, excluding ff terminator. Defaults reflect fresh
     * TSNDDRV work; cancellation/change commands belong to separate owners. */
    int recvx_system_sound_decode_shot(const uint8_t *bytes, size_t length,
        RecvxShotAllocation *allocation, RecvxShotControls *controls);
    /* Event bhCallSysSe host callback. */
    int recvx_system_sound_call_sys_se(void *context, unsigned short sound_number);
    int recvx_system_sound_prepare_sys_se(unsigned short sound_number);
    int recvx_system_sound_prepare_game_vibration(int attribute, int pattern);
    int recvx_system_sound_start_game_vibration(int attribute, int pattern);
#ifdef __cplusplus
}
#endif
