#pragma once
#include "versions/ps2/content/sound_sequence.h"
#include "versions/ps2/content/sound_driver_groups.h"
#include "versions/ps2/content/sound_clock.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef struct RecvxMidiHostSession RecvxMidiHostSession;
typedef struct RecvxMidiHostConfig {
    RecvxSoundClock clock; /* Verified nominal profile, fresh phase only. */
    RecvxSoundDriverGroups groups;
    uint32_t interval_us; /* MODHSYN/MODMIDI initialization argument. */
    unsigned port, master, pan, pitch;
} RecvxMidiHostConfig;
typedef struct RecvxMidiHostBuses {
    int32_t dry_left[2], dry_right[2], wet_left[2], wet_right[2];
} RecvxMidiHostBuses;
typedef struct RecvxMidiHostSnapshot {
    uint64_t sample, workers;
    uint32_t offset, tick, events, pending, active, releasing, owned_bytes, residual;
    uint16_t channel_volume, gain, pitch;
    uint8_t started, ended, selected, stopped, master;
    uint32_t sequence_bytes, program_bytes, program_generation;
    uint8_t split_bank1;
} RecvxMidiHostSnapshot;

/* Results use RECVX_SOUND_SEQUENCE_{OK,INVALID,REQUIRED,BUDGET}. Owned SPQ
 * bytes outlive the caller. Creation does not start a sequence or reserve a
 * voice; non-null *output is INVALID to avoid replacing a live session. */
int recvx_midi_host_create(const unsigned char *pack, size_t size,
    unsigned bank, unsigned list, RecvxMidiHostSession **output);
/* Concrete COMMON sequence/DOOR program bank1 binding. Inputs are separate
 * IECS sequence and MIDI_PRG_BANK payloads, copied before publication. No
 * synthesized SPQ, file I/O, device, worker or source request is accepted.
 * Every retained list must parse; the selected list's authored note resources
 * must be supported. Other lists are checked when selected. An absent program
 * index outside the supplied table is INVALID, never a silent note fallback.
 * Empty/missing payloads are REQUIRED. */
int recvx_midi_host_create_bank1(const unsigned char *sequence, size_t sequence_size,
    const unsigned char *program, size_t program_size, unsigned list,
    RecvxMidiHostSession **output);
/* Serialized CPU owner only: caller must exclude workers/rendering. Replace
 * only while idle at a fully rendered worker boundary with no pending/active
 * voices or key-off masks. The selected list is preflighted before commit;
 * failure preserves bank, cache, cursor and synth state. EOT/Stop alone is
 * insufficient. This is not a live device or source bank-download contract. */
int recvx_midi_host_replace_bank1_program(RecvxMidiHostSession *session,
    const unsigned char *program, size_t size);
void recvx_midi_host_destroy(RecvxMidiHostSession *session);
/* Fresh single-port sampled session only. Group/cadence/controls are explicit.
 * Non-neutral port pan/pitch and non-nominal clocks remain REQUIRED. */
int recvx_midi_host_begin(RecvxMidiHostSession *session, const RecvxMidiHostConfig *config);
/* Configure fresh selected work without Play, for the driver's initial
 * Select/volume/wait/Play sequence. No event or voice is started. */
int recvx_midi_host_prepare(RecvxMidiHostSession *session, const RecvxMidiHostConfig *config);
/* Narrow MODMIDI ordinal14/15 lifecycle for the same record after accepted
 * EOT cleanup. Select resets parser/tempo/authored volume only; synth voices,
 * controls, master/trim, worker/sample origins and external DSP remain live.
 * Play is explicit. While selected, workers still service synth release tails.
 * Caller owns the TSNDDRV wait between selection/volume and Play; no implicit
 * loop, command delivery, timer phase or active-sequence interruption. */
int recvx_midi_host_select_ended(RecvxMidiHostSession *session);
/* Same-record Select after either EOT or explicit Stop. Does not implement
 * Play-resume of an interrupted parser; select again before restarting. */
int recvx_midi_host_select_stopped(RecvxMidiHostSession *session);
/* Validate an owned record and its authored note bindings without changing
 * playback. Sparse absent programs remain REQUIRED; no fallback is selected.
 * This admission check does not reserve synth voices or guarantee later DSP,
 * allocation or device acceptance. Select accepts idle selected work too,
 * preserving synth state and worker/sample origins. */
int recvx_midi_host_validate_record(RecvxMidiHostSession *session, unsigned bank, unsigned list);
/* A prepared embedded record can reuse admission only when no note reads
 * an inherited program. Split banks can replace their program and never qualify. */
int recvx_midi_host_check_record(RecvxMidiHostSession *session, unsigned bank, unsigned list,
    int *independent);
int recvx_midi_host_select_record(RecvxMidiHostSession *session, unsigned bank, unsigned list);
int recvx_midi_host_play_selected(RecvxMidiHostSession *session);
/* MODMIDI PlaySwitch(mode0): CC64/123 for used channels, then clear playing.
 * Cursor/tick/residual survive; Stop is not EOT. Synth key-off flush remains
 * at the next worker. budget counts cleanup messages; failure is atomic. */
int recvx_midi_host_stop(RecvxMidiHostSession *session, uint32_t budget);
/* MODMIDI MidiSetVolume: selector255 master or0..15 trim, byte value0..255.
 * Running work dispatches effective CC7; idle work only stores the setting.
 * Owner controls update now; synth register writes stay at the next worker. */
int recvx_midi_host_set_volume(RecvxMidiHostSession *session, unsigned selector, unsigned value);
/* Modeled worker at sample0 then every200 samples (48kHz / verified240Hz).
 * This relative phase is a host contract, not observed IOP wakeup latency.
 * REQUIRED until the preceding 200-frame interval is fully rendered; device
 * completion is independent. No register write may overtake unrendered PCM.
 * Source parser -> owner messages -> key-off -> pending -> active sweep.
 * All worker changes roll back on required/invalid/budget, including parser
 * and backend reservations. EOT applies source CC64 then CC123 cleanup;
 * sequence-ended and voice-retired are distinct lifecycle observations. */
int recvx_midi_host_worker(RecvxMidiHostSession *session, uint32_t budget);
/* TSNDDRV worker applies a dirty semidi volume after MIDI and synth ATick.
 * value0..127, or256 for no update. EOT suppresses the update. The complete
 * worker plus deferred control update commits atomically. */
int recvx_midi_host_worker_volume(RecvxMidiHostSession *session, uint32_t budget, unsigned value);
/* FD02 messages queued at the preceding driver tail enter MODHSYN before
 * current authored MIDI messages. pitch0..16383 or16384 for absent; volume
 * retains worker_volume's256 sentinel. This service does not mark MIDI used
 * channels: MODMSIN input is separate from MODMIDI's parser/dispatch. */
int recvx_midi_host_worker_controls(RecvxMidiHostSession *session, uint32_t budget,
    unsigned volume, unsigned pitch);
/* FD01 before FD02 and authored messages, from the preceding driver tail.
 * pan0..127 or128 for absent. Existing voices only; no CC10/override change. */
int recvx_midi_host_worker_controls_pan(RecvxMidiHostSession *session, uint32_t budget,
    unsigned volume, unsigned pitch, unsigned pan);
/* Four pre-DSP buses per core. No clipping, master/reverb or device acceptance.
 * Cannot cross the next worker boundary. Failure changes neither output nor
 * session. Maximum block200; capacity is in frames, not bytes. */
int recvx_midi_host_render(RecvxMidiHostSession *session, unsigned frames,
    RecvxMidiHostBuses *output, unsigned capacity);
typedef int (*RecvxMidiHostSink)(void *context,
    const RecvxMidiHostBuses *frames, unsigned count);
/* Render a bounded block and submit it to a caller-owned sink. The sampled
 * backend advances only after the sink accepts the complete block. A missing
 * sink or rejected block leaves the session unchanged. */
int recvx_midi_host_render_submit(RecvxMidiHostSession *session, unsigned frames,
    RecvxMidiHostSink sink, void *context);
int recvx_midi_host_snapshot(const RecvxMidiHostSession *session,
    RecvxMidiHostSnapshot *output);
#ifdef __cplusplus
}
#endif
