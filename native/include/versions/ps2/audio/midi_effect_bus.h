#pragma once

#include "versions/ps2/audio/midi_host_session.h"
#include <stdint.h>

#ifdef __cplusplus
#include "versions/ps2/audio/spu2_reverb.h"
namespace recvx
{
class MidiHostDriver;
/* Host-owned boundary for the PCSX2/SPU2 ordering:
 * wet voice buses -> effect input -> effect output -> dry mix.
 * This is deliberately a transport contract, not a guessed PS2 reverb
 * implementation. Until the source-backed SPU2 register/buffer profile is
 * supplied, configured effects remain REQUIRED. */
struct MidiEffectBusState
{
    int16_t depth[2]{};
    uint8_t mode[2]{};
    uint8_t wet_gate[2]{};
    int16_t effect_volume[2][2]{};
    uint32_t effect_start[2]{};
    uint32_t effect_end[2]{};
    uint8_t configured = 0;
    uint8_t registers_bound = 0;
    /* 1 means the fixed-width US v2.6.3 serialized profile supplied the
     * effect window/FxVol fields. It does not mean the DSP algorithm ran. */
    uint8_t source_profile = 0;
    int16_t master_volume[2][2]{};
    int16_t ext_volume[2][2]{};
    int32_t dry_gate[2][6]{};
    int32_t wet_gate_signed[2][6]{};
    uint8_t mixer_profile = 0;
};

int midi_effect_bus_init(MidiEffectBusState *state);
/* In the bound mode5 profile, set also stages both signed effect volumes.
 * Rendering applies them without resetting DSP history; sink rejection keeps
 * the prior DSP volume/history for retry. Other modes remain unimplemented. */
int midi_effect_bus_set(MidiEffectBusState *state, unsigned core,
    int16_t depth, uint8_t mode);
/* Apply the PCSX2/SPU2 register snapshot for both cores atomically. This binds
 * routing and buffer geometry only; it does not implement DoReverb. */
int midi_effect_bus_bind_registers(MidiEffectBusState *state,
    const uint8_t wet_gate[2], const int16_t effect_volume[2][2],
    const uint32_t effect_start[2], const uint32_t effect_end[2]);
/* Bind the fixed US v2.6.3 snapshot metadata. Mixer profile 1 means
 * PlayMode=1, Mute=0, fixed master Reg_VOL=0x3fff (no sweep), and the captured
 * gates/volumes. It supplies neither live ADMA input nor DSP memory/history. */
int midi_effect_bus_bind_us_v263_profile(MidiEffectBusState *state);
int midi_effect_bus_process(const MidiEffectBusState *state,
    const RecvxMidiHostBuses *input, RecvxMidiHostBuses *output,
    unsigned count);
// Read-only admission before starting continuous output. Uses the same
// routing/mode/geometry checks as rendering; never steps or resets the DSP.
int midi_effect_bus_validate_reverb(const MidiEffectBusState *state,
    const Spu2ReverbState *reverb);
/* Process a caller-owned pre-DSP block through the validated US v2.6.3
 * profile. Both the reverb delay state and output block commit atomically. */
int midi_effect_bus_process_reverb(const MidiEffectBusState *state,
    Spu2ReverbState *reverb, const RecvxMidiHostBuses *input,
    RecvxMidiHostBuses *output, unsigned count);
// One private DSP snapshot through reverb/mixer and an atomic accepting sink.
int midi_effect_bus_process_submit(const MidiEffectBusState *state,
    Spu2ReverbState *reverb, const RecvxMidiHostBuses *input, unsigned count,
    RecvxMidiHostSink sink, void *context);
/* Retain register controls when the device rejects a rendered interval.
 * Source updates apply to the next interval after successful delivery.
 * The input owner must independently retain the same pre-DSP PCM on retry. */
class MidiEffectBusDelivery
{
public:
    int submit(const MidiEffectBusState *state, Spu2ReverbState *reverb,
        const RecvxMidiHostBuses *input, unsigned count,
        RecvxMidiHostSink sink, void *context);
    bool pending() const { return pending_count_ != 0; }
private:
    // Private staging only. Always refresh from the published DSP on retry.
    Spu2ReverbState scratch_{};
    MidiEffectBusState pending_state_{};
    unsigned pending_count_ = 0;
};
/* Voice-only core0 -> core1 output, before PCSX2's emulator gain/DCFilter.
 * Input dry fields carry each core's dry + scaled reverb sum; wet must be
 * consumed. Core1 external wet routing is disabled in this fixed profile.
 * Output stereo uses core0 dry as a carrier; all other buses are cleared.
 * Unknown profiles/routes are REQUIRED and leave the entire output intact. */
int midi_effect_bus_mix_output(const MidiEffectBusState *state,
    const RecvxMidiHostBuses *input, RecvxMidiHostBuses *output,
    unsigned count);
/* Compose the existing session transaction with DSP and an accepting sink.
 * Rejection preserves both sampled and delay state. The caller owns the DSP
 * initial condition/clock origin and must provide an atomic sink: nonzero
 * means no frames accepted. This does not establish production IOP timing. */
int midi_effect_bus_render_submit(RecvxMidiHostSession *session,
    const MidiEffectBusState *state, Spu2ReverbState *reverb, unsigned count,
    RecvxMidiHostSink sink, void *context);
/* Same transaction through the command driver's owned session. Command waits
 * cannot advance past rejected PCM; no session extraction or replacement. */
int midi_effect_bus_render_driver_submit(MidiHostDriver *driver,
    const MidiEffectBusState *state, Spu2ReverbState *reverb, unsigned count,
    RecvxMidiHostSink sink, void *context);
}
#endif

#ifdef __cplusplus
extern "C" {
#endif
typedef struct RecvxMidiEffectBusOpaque {
    unsigned char bytes[160];
} RecvxMidiEffectBusOpaque;
int recvx_midi_effect_bus_init(RecvxMidiEffectBusOpaque *state);
int recvx_midi_effect_bus_set(RecvxMidiEffectBusOpaque *state, unsigned core,
    int16_t depth, uint8_t mode);
int recvx_midi_effect_bus_bind_registers(RecvxMidiEffectBusOpaque *state,
    const uint8_t wet_gate[2], const int16_t effect_volume[2][2],
    const uint32_t effect_start[2], const uint32_t effect_end[2]);
int recvx_midi_effect_bus_bind_us_v263_profile(RecvxMidiEffectBusOpaque *state);
#ifdef __cplusplus
}
#endif
